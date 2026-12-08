#pragma once

#include <cstdint>

#include "display.h"

// Декодер за шрифтове във формата на U8g2 (UTF-8, включително кирилица)
class Font {
 public:
  explicit Font(const uint8_t* data);

  int ascent() const { return ascent_; }
  int descent() const { return descent_; }  // отрицателно число
  int textWidth(const char* utf8) const;
  int drawText(Display::Canvas& canvas, int x, int baseline, const char* utf8, uint16_t color) const;

 private:
  const uint8_t* findGlyph(uint16_t encoding) const;
  int glyphAdvance(uint16_t encoding) const;
  int drawGlyph(Display::Canvas& canvas, int x, int baseline, uint16_t encoding, uint16_t color) const;
  // "±" и "°" ги няма във вградените шрифтове - рисуват се като графика
  static bool isDrawnSymbol(uint16_t encoding);
  int drawSymbol(Display::Canvas* canvas, int x, int baseline, uint16_t encoding, uint16_t color) const;

  const uint8_t* data_;
  uint8_t bitsPer0_;
  uint8_t bitsPer1_;
  uint8_t bitsPerWidth_;
  uint8_t bitsPerHeight_;
  uint8_t bitsPerX_;
  uint8_t bitsPerY_;
  uint8_t bitsPerDelta_;
  int8_t ascent_;
  int8_t descent_;
  uint16_t startUpperA_;
  uint16_t startLowerA_;
  uint16_t startUnicode_;
};

extern const Font fontSmall;   // 10x20
extern const Font fontMedium;  // Inconsolata 24
extern const Font fontLarge;   // Inconsolata 38
extern const Font fontHuge;    // Inconsolata 53
