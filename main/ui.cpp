#include "ui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "display.h"
#include "font.h"
#include "menu.h"

using namespace Display;

namespace {

constexpr uint16_t COLOR_BG = BLACK;
constexpr uint16_t COLOR_TEXT = WHITE;
constexpr uint16_t COLOR_LABEL = LIGHTGREY;
constexpr uint16_t COLOR_ACCENT = CYAN;
constexpr uint16_t COLOR_LINE = DARKGREY;

enum class Align { Left, Center, Right };

// Рисува текст в правоъгълник с фон. Връща x на края на текста.
int drawTextBox(int x, int y, int width, int height, const char* text, const Font& font,
                uint16_t foreground, uint16_t background, Align align = Align::Left) {
  const int textHeight = font.ascent() - font.descent();
  const int baseline = y + (height - textHeight) / 2 + font.ascent();
  const int textWidth = font.textWidth(text);

  int textX = x + 6;
  if (align == Align::Center) {
    textX = x + (width - textWidth) / 2;
  } else if (align == Align::Right) {
    textX = x + width - textWidth - 6;
  }

  render(x, y, width, height, background, [&](Canvas& canvas) {
    font.drawText(canvas, textX, baseline, text, foreground);
  });
  return textX + textWidth;
}

// Число с градуси (кръгче след текста), центрирано в правоъгълника
void drawAngleBox(int x, int y, int width, int height, float value, bool valid, const Font& font,
                  uint16_t foreground) {
  char text[16];
  if (valid) {
    snprintf(text, sizeof(text), "%+.1f", static_cast<double>(value));
  } else {
    snprintf(text, sizeof(text), "--.-");
  }
  const int textHeight = font.ascent() - font.descent();
  const int baseline = y + (height - textHeight) / 2 + font.ascent();
  const int textWidth = font.textWidth(text);
  const int textX = x + (width - textWidth) / 2 - 6;
  const int ringRadius = font.ascent() > 30 ? 6 : 4;

  render(x, y, width, height, COLOR_BG, [&](Canvas& canvas) {
    font.drawText(canvas, textX, baseline, text, foreground);
    if (valid) {
      canvas.ring(textX + textWidth + ringRadius + 3, baseline - font.ascent() + ringRadius,
                  ringRadius, ringRadius / 2, foreground);
    }
  });
}

// ------------------------------ Главен екран ------------------------------
// Ляво: зададени (CAN) и реални (датчик) обороти, цел.
// Дясно: тангаж, крен, силует на комбайна.

constexpr int LEFT_W = 239;
constexpr int RIGHT_X = 241;
constexpr int RIGHT_W = 239;

struct MainCache {
  bool valid = false;
  bool autoMode = false;
  bool returning = false;
  bool fault = false;
  bool canOk = false;
  bool imuOk = false;
  bool sideStrong = false;
  int setRpm = 0;
  int actualRpm = 0;
  int targetRpm = 0;
  int baseRpm = 0;
  int correctionRpm = 0;
  int pitchTenths = 0;
  int rollTenths = 0;
  int tiltHalfDegrees = 0;
  char direction[40] = "";
  char status[64] = "";
  char profile[32] = "";
};

MainCache cache;

void drawMainStatic() {
  fillScreen(COLOR_BG);
  drawTextBox(0, 44, LEFT_W, 22, "Зададени (CAN)", fontSmall, COLOR_LABEL, COLOR_BG);
  drawTextBox(0, 116, LEFT_W, 22, "Реални (датчик)", fontSmall, COLOR_LABEL, COLOR_BG);
  fillRect(240, 44, 1, 204, COLOR_LINE);
  fillRect(0, 250, WIDTH, 1, COLOR_LINE);
}

void drawHeader(const MainScreenData& data) {
  const char* modeText = "РЪЧЕН";
  uint16_t modeForeground = COLOR_TEXT;
  uint16_t modeBackground = DARKGREY;
  if (data.fault) {
    modeText = "ГРЕШКА";
    modeBackground = RED;
  } else if (data.autoMode) {
    modeText = "АВТОМАТИК";
    modeForeground = BLACK;
    modeBackground = GREEN;
  } else if (data.returning) {
    modeText = "КЪМ БАЗА";
    modeForeground = BLACK;
    modeBackground = YELLOW;
  }
  drawTextBox(0, 0, 170, 40, modeText, fontMedium, modeForeground, modeBackground, Align::Center);
  drawTextBox(170, 0, 128, 40, data.profileName, fontSmall, YELLOW, COLOR_BG, Align::Center);
  drawTextBox(300, 0, 88, 40, "CAN", fontMedium, COLOR_TEXT,
              data.canOk ? DARKGREEN : RED, Align::Center);
  drawTextBox(392, 0, 88, 40, "IMU", fontMedium, COLOR_TEXT,
              data.imuOk ? DARKGREEN : RED, Align::Center);
}

// Силует на комбайна, завъртян с тангажа (x2 за видимост). Напред = надясно.
void drawTilt(float pitchDeg) {
  constexpr int areaX = RIGHT_X;
  constexpr int areaY = 174;
  constexpr int areaW = RIGHT_W;
  constexpr int areaH = 74;
  constexpr float scale = 0.8f;
  const int centerX = areaX + areaW / 2;
  const int centerY = areaY + 50;

  const float shownDeg = std::clamp(pitchDeg * 2.0f, -30.0f, 30.0f);
  const float angle = shownDeg * 0.01745329f;
  const float cosine = std::cos(angle);
  const float sine = std::sin(angle);

  const auto toScreenX = [&](float dx, float dy) {
    return centerX + static_cast<int>(std::lround((dx * cosine - dy * sine) * scale));
  };
  const auto toScreenY = [&](float dx, float dy) {
    return centerY - static_cast<int>(std::lround((dx * sine + dy * cosine) * scale));
  };

  render(areaX, areaY, areaW, areaH, COLOR_BG, [&](Canvas& canvas) {
    for (int dashX = areaX + 8; dashX < areaX + areaW - 8; dashX += 16) {
      canvas.hline(dashX, centerY + 10, 8, COLOR_LINE);
    }

    const auto fillQuad = [&](float x0, float y0, float x1, float y1, uint16_t color) {
      const int ax = toScreenX(x0, y0);
      const int ay = toScreenY(x0, y0);
      const int bx = toScreenX(x1, y0);
      const int by = toScreenY(x1, y0);
      const int cx = toScreenX(x1, y1);
      const int cy = toScreenY(x1, y1);
      const int dx = toScreenX(x0, y1);
      const int dy = toScreenY(x0, y1);
      canvas.fillTriangle(ax, ay, bx, by, cx, cy, color);
      canvas.fillTriangle(ax, ay, cx, cy, dx, dy, color);
    };

    fillQuad(-70.0f, 0.0f, 60.0f, 30.0f, ORANGE);  // корпус
    fillQuad(25.0f, 30.0f, 55.0f, 52.0f, ORANGE);  // кабина
    fillQuad(60.0f, 4.0f, 80.0f, 14.0f, YELLOW);   // хедер

    canvas.fillCircle(toScreenX(35.0f, -2.0f), toScreenY(35.0f, -2.0f), 11, LIGHTGREY);
    canvas.fillCircle(toScreenX(-50.0f, -6.0f), toScreenY(-50.0f, -6.0f), 7, LIGHTGREY);
  });
}

}  // namespace

bool Ui::begin() {
  if (!Display::begin()) {
    return false;
  }
  fillScreen(COLOR_BG);
  return true;
}

void Ui::showMessage(const char* line1, const char* line2) {
  fillScreen(COLOR_BG);
  drawTextBox(0, 110, WIDTH, 50, line1, fontMedium, COLOR_TEXT, COLOR_BG, Align::Center);
  drawTextBox(0, 165, WIDTH, 40, line2, fontSmall, COLOR_LABEL, COLOR_BG, Align::Center);
  cache.valid = false;
}

void Ui::showMain(const MainScreenData& data, bool forceFull) {
  const bool full = forceFull || !cache.valid;
  if (full) {
    drawMainStatic();
  }

  if (full || data.autoMode != cache.autoMode || data.fault != cache.fault ||
      data.returning != cache.returning || data.canOk != cache.canOk ||
      data.imuOk != cache.imuOk || std::strcmp(data.profileName, cache.profile) != 0) {
    drawHeader(data);
    snprintf(cache.profile, sizeof(cache.profile), "%s", data.profileName);
  }

  char text[64];

  // Зададени обороти (CAN)
  const int shownSet = data.canOk ? data.setRpm : -1;
  if (full || shownSet != cache.setRpm) {
    if (data.canOk) {
      snprintf(text, sizeof(text), "%d", data.setRpm);
    } else {
      snprintf(text, sizeof(text), "----");
    }
    drawTextBox(0, 66, LEFT_W, 48, text, fontLarge, COLOR_TEXT, COLOR_BG, Align::Center);
  }

  // Реални обороти (индуктивен датчик)
  const int shownActual = data.actualOk ? data.actualRpm : -1;
  if (full || shownActual != cache.actualRpm) {
    if (data.actualOk) {
      snprintf(text, sizeof(text), "%d", data.actualRpm);
    } else {
      snprintf(text, sizeof(text), "----");
    }
    drawTextBox(0, 138, LEFT_W, 48, text, fontLarge, GREEN, COLOR_BG, Align::Center);
  }

  const int shownTarget = (data.autoMode || data.returning) ? data.targetRpm : -1;
  if (full || shownTarget != cache.targetRpm) {
    if (shownTarget >= 0) {
      snprintf(text, sizeof(text), "Цел %d", data.targetRpm);
    } else {
      snprintf(text, sizeof(text), "Цел ---");
    }
    drawTextBox(0, 196, LEFT_W, 46, text, fontMedium, COLOR_ACCENT, COLOR_BG, Align::Center);
  }

  // Тангаж
  if (full || std::strcmp(data.directionText, cache.direction) != 0) {
    snprintf(text, sizeof(text), "Тангаж - %s", data.directionText);
    drawTextBox(RIGHT_X, 44, RIGHT_W, 22, text, fontSmall, COLOR_LABEL, COLOR_BG);
    snprintf(cache.direction, sizeof(cache.direction), "%s", data.directionText);
  }
  const int pitchTenths = data.imuOk ? static_cast<int>(std::lround(data.pitchDeg * 10.0f)) : 99999;
  if (full || pitchTenths != cache.pitchTenths) {
    drawAngleBox(RIGHT_X, 66, RIGHT_W, 48, data.pitchDeg, data.imuOk, fontLarge, COLOR_TEXT);
  }

  // Крен
  if (full || data.sideStrong != cache.sideStrong) {
    drawTextBox(RIGHT_X, 116, RIGHT_W, 22, data.sideStrong ? "Крен - силен, по-слабо" : "Крен (встрани)",
                fontSmall, data.sideStrong ? ORANGE : COLOR_LABEL, COLOR_BG);
  }
  const int rollTenths = data.imuOk ? static_cast<int>(std::lround(data.rollDeg * 10.0f)) : 99999;
  if (full || rollTenths != cache.rollTenths || data.sideStrong != cache.sideStrong) {
    drawAngleBox(RIGHT_X, 138, RIGHT_W, 36, data.rollDeg, data.imuOk, fontMedium,
                 data.sideStrong ? ORANGE : COLOR_TEXT);
  }

  const int tiltHalfDegrees = data.imuOk ? static_cast<int>(std::lround(data.pitchDeg * 2.0f)) : 0;
  if (full || tiltHalfDegrees != cache.tiltHalfDegrees) {
    drawTilt(data.imuOk ? data.pitchDeg : 0.0f);
  }

  if (full || data.baseRpm != cache.baseRpm || data.correctionRpm != cache.correctionRpm ||
      data.autoMode != cache.autoMode) {
    if (data.autoMode) {
      snprintf(text, sizeof(text), "База %d   Корекция %+d", data.baseRpm, data.correctionRpm);
    } else {
      snprintf(text, sizeof(text), "База %d   +/- натиска бутоните", data.baseRpm);
    }
    drawTextBox(0, 254, WIDTH, 32, text, fontSmall, COLOR_TEXT, COLOR_BG, Align::Center);
  }

  if (full || std::strcmp(data.statusText, cache.status) != 0 || data.fault != cache.fault) {
    drawTextBox(0, 288, WIDTH, 32, data.statusText, fontSmall, COLOR_TEXT,
                data.fault ? RED : NAVY, Align::Center);
    snprintf(cache.status, sizeof(cache.status), "%s", data.statusText);
  }

  cache.valid = true;
  cache.autoMode = data.autoMode;
  cache.returning = data.returning;
  cache.fault = data.fault;
  cache.canOk = data.canOk;
  cache.imuOk = data.imuOk;
  cache.sideStrong = data.sideStrong;
  cache.setRpm = shownSet;
  cache.actualRpm = shownActual;
  cache.targetRpm = shownTarget;
  cache.baseRpm = data.baseRpm;
  cache.correctionRpm = data.correctionRpm;
  cache.pitchTenths = pitchTenths;
  cache.rollTenths = rollTenths;
  cache.tiltHalfDegrees = tiltHalfDegrees;
}

// --------------------------------- Меню ---------------------------------

void Ui::showMenu(Menu& menu, bool forceFull) {
  const bool dirty = menu.takeDirty();
  if (!dirty && !forceFull) {
    return;
  }

  constexpr int TOP = 40;
  constexpr int ROW_H = 35;
  constexpr int ROWS = 8;
  constexpr int VALUE_X = 320;

  drawTextBox(0, 0, WIDTH, 38, "НАСТРОЙКИ   (задръж = изход)", fontSmall,
              BLACK, COLOR_ACCENT, Align::Center);

  const int count = menu.itemCount();
  const int selected = menu.selected();
  const int first = std::clamp(selected - ROWS / 2, 0, std::max(0, count - ROWS));

  for (int row = 0; row < ROWS; ++row) {
    const int index = first + row;
    const int y = TOP + row * ROW_H;
    if (index >= count) {
      fillRect(0, y, WIDTH, ROW_H, COLOR_BG);
      continue;
    }

    const bool isSelected = (index == selected);
    const bool isEditing = isSelected && menu.editing();
    const uint16_t rowBackground = isSelected ? NAVY : COLOR_BG;

    char value[32];
    menu.formatValue(index, value, sizeof(value));

    drawTextBox(0, y, VALUE_X, ROW_H - 1, menu.label(index), fontSmall, COLOR_TEXT, rowBackground);
    drawTextBox(VALUE_X, y, WIDTH - VALUE_X, ROW_H - 1, value, fontSmall,
                isEditing ? BLACK : COLOR_ACCENT,
                isEditing ? ORANGE : rowBackground, Align::Right);
    fillRect(0, y + ROW_H - 1, WIDTH, 1, COLOR_BG);
  }
  fillRect(0, TOP + ROWS * ROW_H, WIDTH, HEIGHT - (TOP + ROWS * ROW_H), COLOR_BG);
  cache.valid = false;
}
