#pragma once

#include <cstdint>

#include "esp_timer.h"

inline uint32_t nowMs() {
  return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

// ======================= Дисплей 3.5" MSP3521 (ILI9488, SPI, 480x320) =======================
constexpr bool DISPLAY_FLIP_180 = false;          // обърни картината на 180 градуса
constexpr bool DISPLAY_BGR = true;                // false ако червено и синьо са разменени
constexpr bool DISPLAY_INVERT = false;            // true ако цветовете са инвертирани
constexpr uint32_t DISPLAY_SPI_HZ = 26 * 1000 * 1000;  // ILI9488 обикновено работи и на 40 MHz

// SPI2 (HSPI) - родните изводи 13/14/15 позволяват висока честота
constexpr int PIN_LCD_MOSI = 13;  // SDI(MOSI), извод 6 на дисплея
constexpr int PIN_LCD_SCK = 14;   // SCK, извод 7
constexpr int PIN_LCD_CS = 15;    // CS, извод 3
constexpr int PIN_LCD_DC = 27;    // DC/RS, извод 5
constexpr int PIN_LCD_RST = 26;   // RESET, извод 4
constexpr int PIN_LCD_LED = 25;   // LED (подсветка, PWM), извод 8

// Тъч XPT2046 (само при MSP3520 с тъч; в този проект не се ползва).
// T_CLK (извод 10) и T_DIN (извод 12) са на общата шина SCK/MOSI;
// при обмен с тъча честотата на SPI трябва да е <= 2 MHz.
constexpr int PIN_TOUCH_CS = 22;   // T_CS, извод 11
constexpr int PIN_TOUCH_DO = 23;   // T_DO (MISO на тъча), извод 13
constexpr int PIN_TOUCH_IRQ = 4;   // T_IRQ, извод 14 (активно ниско при докосване)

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
