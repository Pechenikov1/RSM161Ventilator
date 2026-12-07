#include "display.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "config.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_lcd_io_i80.h"
#include "esp_lcd_panel_io.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace Display {

namespace {

constexpr int BAND_ROWS = 24;
constexpr size_t BAND_PIXELS = WIDTH * BAND_ROWS;
constexpr const char* TAG = "display";

constexpr uint8_t MAD_MY = 0x80;
constexpr uint8_t MAD_MX = 0x40;
constexpr uint8_t MAD_MV = 0x20;
constexpr uint8_t MAD_BGR = 0x08;

esp_lcd_i80_bus_handle_t bus = nullptr;
esp_lcd_panel_io_handle_t io = nullptr;
uint16_t* bandBuffer = nullptr;

void delayMs(uint32_t ms) {
  vTaskDelay(pdMS_TO_TICKS(ms));
}

void command(uint8_t cmd, std::initializer_list<uint8_t> params = {}) {
  const uint8_t* data = params.size() > 0 ? params.begin() : nullptr;
  esp_lcd_panel_io_tx_param(io, cmd, data, params.size());
}

// Последователностите са от TFT_eSPI (ILI9486_Init.h / ST7796_Init.h)
void initIli9486() {
  command(0x01);  // софтуерен reset
  delayMs(120);
  command(0x11);  // изход от sleep
  delayMs(120);
  command(0x3A, {0x55});  // 16 бита на пиксел
  command(0xC0, {0x0E, 0x0E});
  command(0xC1, {0x41, 0x00});
  command(0xC2, {0x55});
  command(0xC5, {0x00, 0x00, 0x00, 0x00});
  command(0xE0, {0x0F, 0x1F, 0x1C, 0x0C, 0x0F, 0x08, 0x48, 0x98,
                 0x37, 0x0A, 0x13, 0x04, 0x11, 0x0D, 0x00});
  command(0xE1, {0x0F, 0x32, 0x2E, 0x0B, 0x0D, 0x05, 0x47, 0x75,
                 0x37, 0x06, 0x10, 0x03, 0x24, 0x20, 0x00});
}

void initSt7796() {
  command(0x01);
  delayMs(120);
  command(0x11);
  delayMs(120);
  command(0xF0, {0xC3});
  command(0xF0, {0x96});
  command(0x3A, {0x55});
  command(0xB4, {0x01});
  command(0xB6, {0x80, 0x02, 0x3B});
  command(0xE8, {0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33});
  command(0xC1, {0x06});
  command(0xC2, {0xA7});
  command(0xC5, {0x18});
  delayMs(120);
  command(0xE0, {0xF0, 0x09, 0x0B, 0x06, 0x04, 0x15, 0x2F, 0x54,
                 0x42, 0x3C, 0x17, 0x14, 0x18, 0x1B});
  command(0xE1, {0xE0, 0x09, 0x0B, 0x06, 0x04, 0x03, 0x2B, 0x43,
                 0x42, 0x3B, 0x16, 0x14, 0x17, 0x1B});
  delayMs(120);
  command(0xF0, {0x3C});
  command(0xF0, {0x69});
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
  esp_lcd_panel_io_tx_param(io, 0x2A, columns, sizeof(columns));
  esp_lcd_panel_io_tx_param(io, 0x2B, rows, sizeof(rows));
}

int edgeFunction(int ax, int ay, int bx, int by, int px, int py) {
  return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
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
  const uint16_t wire = toWire(color);
  uint16_t* row = buffer_ + (y - y_) * width_;
  std::fill(row + (start - x_), row + (end - x_), wire);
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
  const uint16_t wire = toWire(color);

  for (int py = minY; py <= maxY; ++py) {
    uint16_t* row = buffer_ + (py - y_) * width_;
    for (int px = minX; px <= maxX; ++px) {
      const int e0 = edgeFunction(x0, y0, x1, y1, px, py);
      const int e1 = edgeFunction(x1, y1, x2, y2, px, py);
      const int e2 = edgeFunction(x2, y2, x0, y0, px, py);
      const bool inside = (e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0);
      if (inside) {
        row[px - x_] = wire;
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
  const uint16_t wire = toWire(color);

  for (int row = firstRow; row <= lastRow; ++row) {
    uint16_t* line = buffer_ + (row - y_) * width_;
    for (int column = firstColumn; column <= lastColumn; ++column) {
      const int dx = column - centerX;
      const int dy = row - centerY;
      const int distanceSquared = dx * dx + dy * dy;
      if (distanceSquared <= outerSquared && distanceSquared > innerSquared) {
        line[column - x_] = wire;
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

  esp_lcd_i80_bus_config_t busConfig = {};
  busConfig.dc_gpio_num = PIN_LCD_DC;
  busConfig.wr_gpio_num = PIN_LCD_WR;
  busConfig.clk_src = LCD_CLK_SRC_DEFAULT;
  for (int i = 0; i < 8; ++i) {
    busConfig.data_gpio_nums[i] = PIN_LCD_DATA[i];
  }
  busConfig.bus_width = 8;
  // На ESP32 драйверът преформатира данните в буфер с двоен размер
  busConfig.max_transfer_bytes = BAND_PIXELS * sizeof(uint16_t) * 2;
  if (esp_lcd_new_i80_bus(&busConfig, &bus) != ESP_OK) {
    ESP_LOGE(TAG, "esp_lcd_new_i80_bus failed");
    return false;
  }

  esp_lcd_panel_io_i80_config_t ioConfig = {};
  ioConfig.cs_gpio_num = PIN_LCD_CS;
  ioConfig.pclk_hz = DISPLAY_PCLK_HZ;
  ioConfig.trans_queue_depth = 4;
  ioConfig.lcd_cmd_bits = 8;
  ioConfig.lcd_param_bits = 8;
  ioConfig.dc_levels.dc_idle_level = 0;
  ioConfig.dc_levels.dc_cmd_level = 0;
  ioConfig.dc_levels.dc_dummy_level = 0;
  ioConfig.dc_levels.dc_data_level = 1;
  ioConfig.flags.swap_color_bytes = DISPLAY_SWAP_COLOR_BYTES ? 1 : 0;
  if (esp_lcd_new_panel_io_i80(bus, &ioConfig, &io) != ESP_OK) {
    ESP_LOGE(TAG, "esp_lcd_new_panel_io_i80 failed");
    return false;
  }

  bandBuffer = static_cast<uint16_t*>(
      heap_caps_malloc(BAND_PIXELS * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  if (bandBuffer == nullptr) {
    ESP_LOGE(TAG, "no memory for band buffer");
    return false;
  }

  if (DISPLAY_CONTROLLER == DisplayController::ST7796) {
    initSt7796();
  } else {
    initIli9486();
  }

  // Хоризонтално 480x320
  uint8_t madctl = DISPLAY_FLIP_180 ? (MAD_MV | MAD_MX | MAD_MY) : MAD_MV;
  if (DISPLAY_BGR) {
    madctl |= MAD_BGR;
  }
  command(0x36, {madctl});
  command(DISPLAY_INVERT ? 0x21 : 0x20);
  command(0x29);  // дисплеят - включен
  delayMs(50);
  return true;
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
  const uint16_t backgroundWire = toWire(background);
  const int rowsPerBand = std::min<int>(BAND_ROWS, static_cast<int>(BAND_PIXELS / clippedWidth));

  Canvas canvas;
  for (int bandTop = top; bandTop < bottom; bandTop += rowsPerBand) {
    const int rows = std::min(rowsPerBand, bottom - bandTop);
    const size_t pixels = static_cast<size_t>(clippedWidth) * rows;
    std::fill(bandBuffer, bandBuffer + pixels, backgroundWire);

    canvas.bind(bandBuffer, left, bandTop, clippedWidth, rows);
    if (painter) {
      painter(canvas);
    }

    setWindow(left, bandTop, right - 1, bandTop + rows - 1);
    esp_lcd_panel_io_tx_color(io, 0x2C, bandBuffer, pixels * sizeof(uint16_t));
  }
}

void fillRect(int x, int y, int width, int height, uint16_t color) {
  render(x, y, width, height, color, nullptr);
}

void fillScreen(uint16_t color) {
  fillRect(0, 0, WIDTH, HEIGHT, color);
}

}  // namespace Display
