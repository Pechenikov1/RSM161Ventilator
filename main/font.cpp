// Декодерът е адаптиран от U8g2 (https://github.com/olikraus/u8g2)
// Copyright (c) 2016, olikraus@gmail.com - BSD 2-Clause License

#include "font.h"

extern "C" {
extern const uint8_t u8g2_font_10x20_t_cyrillic[];
extern const uint8_t u8g2_font_inr24_t_cyrillic[];
extern const uint8_t u8g2_font_inr38_t_cyrillic[];
extern const uint8_t u8g2_font_inr53_t_cyrillic[];
}

namespace {

constexpr int HEADER_SIZE = 23;

uint16_t readWord(const uint8_t* data, int offset) {
  return static_cast<uint16_t>((data[offset] << 8) | data[offset + 1]);
}

// Чете битове от компресираните данни на глифа (младшият бит първи)
struct BitReader {
  const uint8_t* ptr;
  uint8_t bitPos;

  uint8_t getUnsigned(uint8_t count) {
    uint8_t value = static_cast<uint8_t>(*ptr >> bitPos);
    uint8_t end = static_cast<uint8_t>(bitPos + count);
    if (end >= 8) {
      const uint8_t shift = static_cast<uint8_t>(8 - bitPos);
      ptr++;
      value = static_cast<uint8_t>(value | (*ptr << shift));
      end = static_cast<uint8_t>(end - 8);
    }
    value = static_cast<uint8_t>(value & ((1U << count) - 1));
    bitPos = end;
    return value;
  }

  int8_t getSigned(uint8_t count) {
    return static_cast<int8_t>(getUnsigned(count) - (1 << (count - 1)));
  }
};

uint16_t nextCodepoint(const char*& text) {
  const uint8_t first = static_cast<uint8_t>(*text++);
  if (first < 0x80) {
    return first;
  }
  if ((first & 0xE0) == 0xC0) {
    const uint8_t second = static_cast<uint8_t>(*text);
    if ((second & 0xC0) != 0x80) {
      return '?';
    }
    text++;
    return static_cast<uint16_t>(((first & 0x1F) << 6) | (second & 0x3F));
  }
  if ((first & 0xF0) == 0xE0) {
    const uint8_t second = static_cast<uint8_t>(text[0]);
    if ((second & 0xC0) != 0x80) {
      return '?';
    }
    const uint8_t third = static_cast<uint8_t>(text[1]);
    if ((third & 0xC0) != 0x80) {
      return '?';
    }
    text += 2;
    return static_cast<uint16_t>(((first & 0x0F) << 12) | ((second & 0x3F) << 6) | (third & 0x3F));
  }
  return '?';
}

}  // namespace

Font::Font(const uint8_t* data)
    : data_(data),
      bitsPer0_(data[2]),
      bitsPer1_(data[3]),
      bitsPerWidth_(data[4]),
      bitsPerHeight_(data[5]),
      bitsPerX_(data[6]),
      bitsPerY_(data[7]),
      bitsPerDelta_(data[8]),
      ascent_(static_cast<int8_t>(data[13])),
      descent_(static_cast<int8_t>(data[14])),
      startUpperA_(readWord(data, 17)),
      startLowerA_(readWord(data, 19)),
      startUnicode_(readWord(data, 21)) {}

const uint8_t* Font::findGlyph(uint16_t encoding) const {
  const uint8_t* font = data_ + HEADER_SIZE;

  if (encoding <= 255) {
    if (encoding >= 'a') {
      font += startLowerA_;
    } else if (encoding >= 'A') {
      font += startUpperA_;
    }
    for (;;) {
      if (font[1] == 0) {
        break;
      }
      if (font[0] == encoding) {
        return font + 2;
      }
      font += font[1];
    }
    return nullptr;
  }

  font += startUnicode_;
  const uint8_t* lookup = font;
  uint16_t entryEncoding = 0;
  do {
    font += readWord(lookup, 0);
    entryEncoding = readWord(lookup, 2);
    lookup += 4;
  } while (entryEncoding < encoding);

  for (;;) {
    const uint16_t glyphEncoding = readWord(font, 0);
    if (glyphEncoding == 0) {
      break;
    }
    if (glyphEncoding == encoding) {
      return font + 3;
    }
    font += font[2];
  }
  return nullptr;
}

int Font::glyphAdvance(uint16_t encoding) const {
  const uint8_t* glyph = findGlyph(encoding);
  if (glyph == nullptr) {
    return 0;
  }
  BitReader reader{glyph, 0};
  reader.getUnsigned(bitsPerWidth_);
  reader.getUnsigned(bitsPerHeight_);
  reader.getSigned(bitsPerX_);
  reader.getSigned(bitsPerY_);
  return reader.getSigned(bitsPerDelta_);
}

int Font::drawGlyph(Display::Canvas& canvas, int x, int baseline, uint16_t encoding, uint16_t color) const {
  const uint8_t* glyph = findGlyph(encoding);
  if (glyph == nullptr) {
    return 0;
  }

  BitReader reader{glyph, 0};
  const int glyphWidth = reader.getUnsigned(bitsPerWidth_);
  const int glyphHeight = reader.getUnsigned(bitsPerHeight_);
  const int offsetX = reader.getSigned(bitsPerX_);
  const int offsetY = reader.getSigned(bitsPerY_);
  const int advance = reader.getSigned(bitsPerDelta_);

  if (glyphWidth <= 0) {
    return advance;
  }

  const int originX = x + offsetX;
  const int originY = baseline - (glyphHeight + offsetY);
  int localX = 0;
  int localY = 0;

  // Run-length: последователно "a" празни и "b" запълнени пиксела
  const auto drawRun = [&](int length, bool foreground) {
    int remaining = length;
    for (;;) {
      const int toEdge = glyphWidth - localX;
      const int current = (remaining < toEdge) ? remaining : toEdge;
      if (current > 0 && foreground) {
        canvas.hline(originX + localX, originY + localY, current, color);
      }
      if (remaining < toEdge) {
        break;
      }
      remaining -= toEdge;
      localX = 0;
      localY++;
    }
    localX += remaining;
  };

  for (;;) {
    const int empty = reader.getUnsigned(bitsPer0_);
    const int filled = reader.getUnsigned(bitsPer1_);
    do {
      drawRun(empty, false);
      drawRun(filled, true);
    } while (reader.getUnsigned(1) != 0);

    if (localY >= glyphHeight) {
      break;
    }
  }
  return advance;
}

int Font::textWidth(const char* utf8) const {
  int width = 0;
  while (*utf8 != '\0') {
    const uint16_t codepoint = nextCodepoint(utf8);
    width += isDrawnSymbol(codepoint) ? drawSymbol(nullptr, 0, 0, codepoint, 0) : glyphAdvance(codepoint);
  }
  return width;
}

int Font::drawText(Display::Canvas& canvas, int x, int baseline, const char* utf8, uint16_t color) const {
  int cursor = x;
  while (*utf8 != '\0') {
    const uint16_t codepoint = nextCodepoint(utf8);
    cursor += isDrawnSymbol(codepoint) ? drawSymbol(&canvas, cursor, baseline, codepoint, color)
                                       : drawGlyph(canvas, cursor, baseline, codepoint, color);
  }
  return cursor;
}

bool Font::isDrawnSymbol(uint16_t encoding) {
  return encoding == 0x00B1 || encoding == 0x00B0;  // ± и °
}

// Рисува "±" или "°" в размера на цифрите на шрифта. Връща ширината на знака.
int Font::drawSymbol(Display::Canvas* canvas, int x, int baseline, uint16_t encoding, uint16_t color) const {
  const int height = ascent_ > 0 ? ascent_ : 10;          // височина на главна буква
  const int stroke = height >= 30 ? 3 : (height >= 18 ? 2 : 1);

  if (encoding == 0x00B0) {                               // ° - пръстен горе
    const int radius = height >= 30 ? 6 : (height >= 18 ? 4 : 3);
    const int advance = 2 * radius + 3 * stroke;
    if (canvas != nullptr) {
      canvas->ring(x + stroke + radius, baseline - height + radius, radius, radius - stroke, color);
    }
    return advance;
  }

  // ± - широк колкото цифра
  const int advance = glyphAdvance('0') > 0 ? glyphAdvance('0') : height * 6 / 10;
  if (canvas != nullptr) {
    const int width = advance * 7 / 10;
    const int left = x + (advance - width) / 2;
    const int top = baseline - height * 9 / 10;
    const int minusY = baseline - stroke;                 // долната черта
    const int plusBottom = minusY - stroke * 2;
    const int plusCenter = (top + plusBottom) / 2;
    canvas->fillRect(left, plusCenter - stroke / 2, width, stroke, color);                 // хоризонтала на +
    canvas->fillRect(left + (width - stroke) / 2, top, stroke, plusBottom - top, color);    // вертикала на +
    canvas->fillRect(left, minusY - stroke / 2, width, stroke, color);                     // -
  }
  return advance;
}

const Font fontSmall(u8g2_font_10x20_t_cyrillic);
const Font fontMedium(u8g2_font_inr24_t_cyrillic);
const Font fontLarge(u8g2_font_inr38_t_cyrillic);
const Font fontHuge(u8g2_font_inr53_t_cyrillic);
