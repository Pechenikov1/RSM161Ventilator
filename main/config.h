#pragma once

#include <cstdint>

#include "esp_timer.h"

inline uint32_t nowMs() {
  return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

// ======================= Дисплей 3.5" UNO shield (8-бит паралелно) =======================
enum class DisplayController { ILI9486, ST7796 };

constexpr DisplayController DISPLAY_CONTROLLER = DisplayController::ILI9486;
constexpr bool DISPLAY_FLIP_180 = false;          // обърни картината на 180 градуса
constexpr bool DISPLAY_BGR = true;                // false ако червено и синьо са разменени
constexpr bool DISPLAY_INVERT = false;            // true ако цветовете са инвертирани
constexpr bool DISPLAY_SWAP_COLOR_BYTES = false;  // true ако цветовете са "на шум"
constexpr uint32_t DISPLAY_PCLK_HZ = 8 * 1000 * 1000;

// Съответства на платката hardware/rsm161_fan (IO2 и IO12 не се ползват за дисплея - strap пинове)
constexpr int PIN_LCD_DC = 15;   // LCD_RS
constexpr int PIN_LCD_WR = 4;    // LCD_WR
constexpr int PIN_LCD_CS = 5;    // LCD_CS
constexpr int PIN_LCD_RST = 22;  // LCD_RST   (LCD_RD -> 3.3V на платката)
constexpr int PIN_LCD_DATA[8] = {23, 13, 26, 25, 17, 16, 27, 14};  // LCD_D0..LCD_D7

// ======================= BNO085 в режим UART-RVC =======================
// P0 (PS0) -> 3.3V, P1 (PS1) -> GND. Изводът SDA на BNO085 става TX в този режим.
constexpr int PIN_IMU_RX = 21;

// ======================= CAN (SN65HVD230, само слушане) =======================
constexpr int PIN_CAN_RX = 34;  // R (CRX) на трансивъра
constexpr int PIN_CAN_TX = 2;   // НЕ се свързва. Драйверът иска изход; CTX на модула -> 3.3V на платката
constexpr uint32_t CAN_ID_FAN_RPM = 0x18FFB5F6;  // байт 0-1 = обороти, little endian
constexpr uint32_t CAN_TIMEOUT_MS = 1000;

// ======================= Оптрони към бутоните на клавиатурата =======================
constexpr int PIN_FAN_UP = 12;   // strap MTDI: pull-down 10k на платката го държи LOW при старт
constexpr int PIN_FAN_DOWN = 33;

// ======================= Индуктивен датчик на вентилатора (през компаратор) =======================
constexpr int PIN_RPM_SENSOR = 32;  // импулси от LM393 (open collector, pull-up 10k към 3.3V)

// ======================= Енкодер и бутони =======================
constexpr int PIN_ENC_A = 35;   // CLK (KY-040 има собствени pull-up, захрани го от 3.3V)
constexpr int PIN_ENC_B = 39;   // DT
constexpr int PIN_ENC_SW = 18;  // вътрешен pull-up
constexpr int ENC_COUNTS_PER_DETENT = 4;
constexpr int ENC_DIRECTION = 1;  // -1 ако посоката е обърната

constexpr int PIN_BTN_PLUS = 19;   // вътрешен pull-up
constexpr int PIN_BTN_MINUS = 36;  // само вход - ЗАДЪЛЖИТЕЛНО външен 10k към 3.3V

// ======================= Логика =======================
constexpr uint32_t IMU_TIMEOUT_MS = 500;
constexpr int FAN_STOPPED_RPM = 150;      // под това вентилаторът се счита за спрян
constexpr int NO_RESPONSE_LIMIT = 3;      // поредни натискания без реакция -> грешка
constexpr uint32_t MANUAL_GAP_MS = 300;   // пауза след ръчно натискане
constexpr uint32_t LONG_PRESS_MS = 800;
constexpr uint32_t BASE_SAVE_DELAY_MS = 5000;
