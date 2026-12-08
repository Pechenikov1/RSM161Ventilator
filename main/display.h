#pragma once

#include <cstdint>
#include <functional>

// Дисплей 480x320 по 8-битова паралелна шина (esp_lcd i80).
// Рисува се на хоризонтални ленти в RAM и всяка лента се праща наведнъж -
// няма трептене и не е нужен буфер за целия екран.
namespace Display {

constexpr int WIDTH = 480;
constexpr int HEIGHT = 320;

// Цветове RGB565
constexpr uint16_t BLACK = 0x0000;
constexpr uint16_t WHITE = 0xFFFF;
constexpr uint16_t RED = 0xF800;
constexpr uint16_t GREEN = 0x07E0;
constexpr uint16_t DARKGREEN = 0x03E0;
constexpr uint16_t NAVY = 0x000F;
constexpr uint16_t CYAN = 0x07FF;
constexpr uint16_t ORANGE = 0xFDA0;
constexpr uint16_t YELLOW = 0xFFE0;
constexpr uint16_t DARKGREY = 0x7BEF;
constexpr uint16_t LIGHTGREY = 0xD69A;

// Байтовете на пиксела в реда, в който отиват към дисплея (старшият първи)
inline uint16_t toWire(uint16_t color) {
  return static_cast<uint16_t>((color >> 8) | (color << 8));
}

// Платно за една лента; координатите са на екрана, всичко извън лентата се изрязва
class Canvas {
 public:
  void bind(uint16_t* buffer, int x, int y, int width, int height);

  void hline(int x, int y, int length, uint16_t color);
  void fillRect(int x, int y, int width, int height, uint16_t color);
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color);
  void fillCircle(int centerX, int centerY, int radius, uint16_t color);
  void ring(int centerX, int centerY, int outerRadius, int innerRadius, uint16_t color);

 private:
  uint16_t* buffer_ = nullptr;
  int x_ = 0;
  int y_ = 0;
  int width_ = 0;
  int height_ = 0;
};

using Painter = std::function<void(Canvas&)>;

bool begin();
void setBrightness(int percent);   // подсветка 5..100 %
void render(int x, int y, int width, int height, uint16_t background, const Painter& painter);
void fillRect(int x, int y, int width, int height, uint16_t color);
void fillScreen(uint16_t color);

}  // namespace Display
