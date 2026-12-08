#include "display.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "config.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// 3.5" MSP3521: ILI9488 по 4-жичен SPI, 480x320.
// По SPI ILI9488 приема само 18-битов цвят (RGB666, 3 байта на пиксел).

namespace Display {

namespace {

constexpr int BAND_ROWS = 16;
constexpr size_t BAND_PIXELS = WIDTH * BAND_ROWS;
constexpr size_t BAND_BYTES = BAND_PIXELS * 3;
constexpr spi_host_device_t LCD_HOST = SPI2_HOST;
constexpr const char* TAG = "display";

constexpr uint8_t MAD_MY = 0x80;
constexpr uint8_t MAD_MX = 0x40;
constexpr uint8_t MAD_MV = 0x20;
constexpr uint8_t MAD_BGR = 0x08;

constexpr ledc_mode_t BACKLIGHT_MODE = LEDC_LOW_SPEED_MODE;
constexpr ledc_channel_t BACKLIGHT_CHANNEL = LEDC_CHANNEL_0;
constexpr ledc_timer_t BACKLIGHT_TIMER = LEDC_TIMER_0;

esp_lcd_panel_io_handle_t io = nullptr;
uint16_t* bandBuffer = nullptr;      // RGB565 за рисуване
uint8_t* wireBuffers[2] = {};        // RGB666 за SPI (DMA), редуват се
int nextWireBuffer = 0;
bool backlightReady = false;

void delayMs(uint32_t ms) {
  vTaskDelay(pdMS_TO_TICKS(ms));
}

void command(uint8_t cmd, std::initializer_list<uint8_t> params = {}) {
  const uint8_t* data = params.size() > 0 ? params.begin() : nullptr;
  esp_lcd_panel_io_tx_param(io, cmd, data, params.size());
}

// Последователността е от TFT_eSPI (ILI9488_Init.h), 18-битов цвят за SPI
void initIli9488() {
  command(0x01);  // софтуерен reset
  delayMs(120);
  command(0xE0, {0x00, 0x03, 0x09, 0x08, 0x16, 0x0A, 0x3F, 0x78, 0x4C, 0x09, 0x0A, 0x08, 0x16, 0x1A, 0x0F});
  command(0xE1, {0x00, 0x16, 0x19, 0x03, 0x0F, 0x05, 0x32, 0x45, 0x46, 0x04, 0x0E, 0x0D, 0x35, 0x37, 0x0F});
  command(0xC0, {0x17, 0x15});
  command(0xC1, {0x41});
  command(0xC5, {0x00, 0x12, 0x80});
  command(0x3A, {0x66});  // 18 бита на пиксел
  command(0xB0, {0x00});
  command(0xB1, {0xA0});
  command(0xB4, {0x02});
  command(0xB6, {0x02, 0x02, 0x3B});
  command(0xB7, {0xC6});
  command(0xF7, {0xA9, 0x51, 0x2C, 0x82});
  command(0x11);  // изход от sleep
  delayMs(120);
}

void setWindow(int x0, int y0, int x1, int y1) {
  const uint8_t columns[4] = {
      static_cast<uint8_t>(x0 >> 8), static_cast<uint8_t>(x0 & 0xFF),
      static_cast<uint8_t>(x1 >> 8), static_cast<uint8_t>(x1 & 0xFF),
  };
  const uint8_t rows[4] = {
      static_cast<uint8_t>(y0 >> 8), static_cast<uint8_t>(y0 & 0xFF),
      static_cast<uint8_t>(y1 >> 8), static_cast<uint8_t>(y1 & 0xFF),
  };
  // tx_param изчаква и предишния пренос на цветове
  esp_lcd_panel_io_tx_param(io, 0x2A, columns, sizeof(columns));
  esp_lcd_panel_io_tx_param(io, 0x2B, rows, sizeof(rows));
}

int edgeFunction(int ax, int ay, int bx, int by, int px, int py) {
  return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
}

void initBacklight() {
  ledc_timer_config_t timer = {};
  timer.speed_mode = BACKLIGHT_MODE;
  timer.duty_resolution = LEDC_TIMER_8_BIT;
  timer.timer_num = BACKLIGHT_TIMER;
  timer.freq_hz = 5000;
  timer.clk_cfg = LEDC_AUTO_CLK;
  ledc_channel_config_t channel = {};
  channel.gpio_num = PIN_LCD_LED;
  channel.speed_mode = BACKLIGHT_MODE;
  channel.channel = BACKLIGHT_CHANNEL;
  channel.timer_sel = BACKLIGHT_TIMER;
  channel.duty = 255;
  backlightReady = ledc_timer_config(&timer) == ESP_OK && ledc_channel_config(&channel) == ESP_OK;
}

}  // namespace

// ------------------------------- Canvas -------------------------------

void Canvas::bind(uint16_t* buffer, int x, int y, int width, int height) {
  buffer_ = buffer;
  x_ = x;
  y_ = y;
  width_ = width;
  height_ = height;
}

void Canvas::hline(int x, int y, int length, uint16_t color) {
  if (y < y_ || y >= y_ + height_ || length <= 0) {
    return;
  }
  const int start = std::max(x, x_);
  const int end = std::min(x + length, x_ + width_);
  if (start >= end) {
    return;
  }
  uint16_t* row = buffer_ + (y - y_) * width_;
  std::fill(row + (start - x_), row + (end - x_), color);
}

void Canvas::fillRect(int x, int y, int width, int height, uint16_t color) {
  const int firstRow = std::max(y, y_);
  const int lastRow = std::min(y + height, y_ + height_);
  for (int row = firstRow; row < lastRow; ++row) {
    hline(x, row, width, color);
  }
}

void Canvas::fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color) {
  const int minX = std::max(std::min({x0, x1, x2}), x_);
  const int maxX = std::min(std::max({x0, x1, x2}), x_ + width_ - 1);
  const int minY = std::max(std::min({y0, y1, y2}), y_);
  const int maxY = std::min(std::max({y0, y1, y2}), y_ + height_ - 1);

  for (int py = minY; py <= maxY; ++py) {
    uint16_t* row = buffer_ + (py - y_) * width_;
    for (int px = minX; px <= maxX; ++px) {
      const int e0 = edgeFunction(x0, y0, x1, y1, px, py);
      const int e1 = edgeFunction(x1, y1, x2, y2, px, py);
      const int e2 = edgeFunction(x2, y2, x0, y0, px, py);
      const bool inside = (e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0);
      if (inside) {
        row[px - x_] = color;
      }
    }
  }
}

void Canvas::fillCircle(int centerX, int centerY, int radius, uint16_t color) {
  const int firstRow = std::max(centerY - radius, y_);
  const int lastRow = std::min(centerY + radius, y_ + height_ - 1);
  for (int row = firstRow; row <= lastRow; ++row) {
    const int dy = row - centerY;
    const int half = static_cast<int>(std::sqrt(static_cast<float>(radius * radius - dy * dy)));
    hline(centerX - half, row, 2 * half + 1, color);
  }
}

void Canvas::ring(int centerX, int centerY, int outerRadius, int innerRadius, uint16_t color) {
  const int outerSquared = outerRadius * outerRadius;
  const int innerSquared = innerRadius * innerRadius;
  const int firstRow = std::max(centerY - outerRadius, y_);
  const int lastRow = std::min(centerY + outerRadius, y_ + height_ - 1);
  const int firstColumn = std::max(centerX - outerRadius, x_);
  const int lastColumn = std::min(centerX + outerRadius, x_ + width_ - 1);

  for (int row = firstRow; row <= lastRow; ++row) {
    uint16_t* line = buffer_ + (row - y_) * width_;
    for (int column = firstColumn; column <= lastColumn; ++column) {
      const int dx = column - centerX;
      const int dy = row - centerY;
      const int distanceSquared = dx * dx + dy * dy;
      if (distanceSquared <= outerSquared && distanceSquared > innerSquared) {
        line[column - x_] = color;
      }
    }
  }
}

// ------------------------------- Display -------------------------------

bool begin() {
  gpio_config_t resetConfig = {};
  resetConfig.pin_bit_mask = 1ULL << PIN_LCD_RST;
  resetConfig.mode = GPIO_MODE_OUTPUT;
  gpio_config(&resetConfig);
  gpio_set_level(static_cast<gpio_num_t>(PIN_LCD_RST), 0);
  delayMs(20);
  gpio_set_level(static_cast<gpio_num_t>(PIN_LCD_RST), 1);
  delayMs(150);

  spi_bus_config_t busConfig = {};
  busConfig.mosi_io_num = PIN_LCD_MOSI;
  busConfig.miso_io_num = -1;   // MISO на ILI9488 не се свързва
  busConfig.sclk_io_num = PIN_LCD_SCK;
  busConfig.quadwp_io_num = -1;
  busConfig.quadhd_io_num = -1;
  busConfig.max_transfer_sz = BAND_BYTES + 16;
  if (spi_bus_initialize(LCD_HOST, &busConfig, SPI_DMA_CH_AUTO) != ESP_OK) {
    ESP_LOGE(TAG, "spi_bus_initialize failed");
    return false;
  }

  esp_lcd_panel_io_spi_config_t ioConfig = {};
  ioConfig.cs_gpio_num = PIN_LCD_CS;
  ioConfig.dc_gpio_num = PIN_LCD_DC;
  ioConfig.spi_mode = 0;
  ioConfig.pclk_hz = DISPLAY_SPI_HZ;
  ioConfig.trans_queue_depth = 4;
  ioConfig.lcd_cmd_bits = 8;
  ioConfig.lcd_param_bits = 8;
  if (esp_lcd_new_panel_io_spi(static_cast<esp_lcd_spi_bus_handle_t>(LCD_HOST), &ioConfig, &io) != ESP_OK) {
    ESP_LOGE(TAG, "esp_lcd_new_panel_io_spi failed");
    return false;
  }

  bandBuffer = static_cast<uint16_t*>(heap_caps_malloc(BAND_PIXELS * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  wireBuffers[0] = static_cast<uint8_t*>(heap_caps_malloc(BAND_BYTES, MALLOC_CAP_DMA));
  wireBuffers[1] = static_cast<uint8_t*>(heap_caps_malloc(BAND_BYTES, MALLOC_CAP_DMA));
  if (bandBuffer == nullptr || wireBuffers[0] == nullptr || wireBuffers[1] == nullptr) {
    ESP_LOGE(TAG, "no memory for band buffers");
    return false;
  }

  initIli9488();

  // Хоризонтално 480x320
  uint8_t madctl = DISPLAY_FLIP_180 ? (MAD_MV | MAD_MX | MAD_MY) : MAD_MV;
  if (DISPLAY_BGR) {
    madctl |= MAD_BGR;
  }
  command(0x36, {madctl});
  command(DISPLAY_INVERT ? 0x21 : 0x20);
  command(0x29);  // дисплеят - включен
  delayMs(25);

  initBacklight();
  return true;
}

void setBrightness(int percent) {
  if (!backlightReady) {
    return;
  }
  const int clamped = std::clamp(percent, 5, 100);
  ledc_set_duty(BACKLIGHT_MODE, BACKLIGHT_CHANNEL, static_cast<uint32_t>(clamped * 255 / 100));
  ledc_update_duty(BACKLIGHT_MODE, BACKLIGHT_CHANNEL);
}

void render(int x, int y, int width, int height, uint16_t background, const Painter& painter) {
  if (io == nullptr) {
    return;
  }
  const int left = std::max(x, 0);
  const int top = std::max(y, 0);
  const int right = std::min(x + width, WIDTH);
  const int bottom = std::min(y + height, HEIGHT);
  if (left >= right || top >= bottom) {
    return;
  }
  const int clippedWidth = right - left;
  const int rowsPerBand = std::min<int>(BAND_ROWS, static_cast<int>(BAND_PIXELS / clippedWidth));

  Canvas canvas;
  for (int bandTop = top; bandTop < bottom; bandTop += rowsPerBand) {
    const int rows = std::min(rowsPerBand, bottom - bandTop);
    const size_t pixels = static_cast<size_t>(clippedWidth) * rows;
    std::fill(bandBuffer, bandBuffer + pixels, background);

    canvas.bind(bandBuffer, left, bandTop, clippedWidth, rows);
    if (painter) {
      painter(canvas);
    }

    // setWindow чака предишния пренос; буферът, който пълним, е от преди два преноса -> свободен
    setWindow(left, bandTop, right - 1, bandTop + rows - 1);
    uint8_t* wire = wireBuffers[nextWireBuffer];
    nextWireBuffer ^= 1;
    for (size_t i = 0; i < pixels; ++i) {
      const uint16_t color = bandBuffer[i];
      wire[3 * i + 0] = static_cast<uint8_t>((color >> 8) & 0xF8);         // R
      wire[3 * i + 1] = static_cast<uint8_t>((color >> 3) & 0xFC);         // G
      wire[3 * i + 2] = static_cast<uint8_t>((color << 3) & 0xF8);         // B
    }
    esp_lcd_panel_io_tx_color(io, 0x2C, wire, pixels * 3);
  }
}

void fillRect(int x, int y, int width, int height, uint16_t color) {
  render(x, y, width, height, color, nullptr);
}

void fillScreen(uint16_t color) {
  fillRect(0, 0, WIDTH, HEIGHT, color);
}

}  // namespace Display
