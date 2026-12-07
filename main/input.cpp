#include "input.h"

#include <cstdlib>

#include "config.h"
#include "driver/gpio.h"
#include "driver/pulse_cnt.h"
#include "esp_log.h"

namespace {
constexpr uint32_t DEBOUNCE_MS = 30;
constexpr const char* TAG = "input";
}  // namespace

void Button::begin(int pin, bool internalPullup) {
  pin_ = pin;
  gpio_config_t config = {};
  config.pin_bit_mask = 1ULL << pin;
  config.mode = GPIO_MODE_INPUT;
  config.pull_up_en = internalPullup ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE;
  gpio_config(&config);

  lastRawDown_ = readDown();
  stableDown_ = lastRawDown_;
  longFired_ = stableDown_;  // натиснат при старт -> игнорира се до отпускане
  lastChangeMs_ = nowMs();
}

bool Button::readDown() const {
  return gpio_get_level(static_cast<gpio_num_t>(pin_)) == 0;
}

void Button::update(uint32_t now) {
  const bool rawDown = readDown();
  if (rawDown != lastRawDown_) {
    lastRawDown_ = rawDown;
    lastChangeMs_ = now;
  }
  if (now - lastChangeMs_ < DEBOUNCE_MS) {
    return;
  }

  if (rawDown != stableDown_) {
    stableDown_ = rawDown;
    if (stableDown_) {
      downSinceMs_ = now;
      longFired_ = false;
      pressedEvent_ = true;
    } else if (!longFired_) {
      clickEvent_ = true;
    }
  }

  if (stableDown_ && !longFired_ && now - downSinceMs_ >= LONG_PRESS_MS) {
    longFired_ = true;
    longEvent_ = true;
  }
}

bool Button::pressed() {
  const bool event = pressedEvent_;
  pressedEvent_ = false;
  return event;
}

bool Button::clicked() {
  const bool event = clickEvent_;
  clickEvent_ = false;
  return event;
}

bool Button::longPressed() {
  const bool event = longEvent_;
  longEvent_ = false;
  return event;
}

// ------------------------------ Енкодер ------------------------------

namespace {
pcnt_unit_handle_t encoderUnit = nullptr;
int encoderConsumed = 0;
constexpr int ENCODER_LIMIT = 10000;
}  // namespace

bool Encoder::begin() {
  pcnt_unit_config_t unitConfig = {};
  unitConfig.low_limit = -ENCODER_LIMIT;
  unitConfig.high_limit = ENCODER_LIMIT;
  if (pcnt_new_unit(&unitConfig, &encoderUnit) != ESP_OK) {
    ESP_LOGE(TAG, "pcnt_new_unit failed");
    return false;
  }

  pcnt_glitch_filter_config_t filterConfig = {};
  filterConfig.max_glitch_ns = 1000;
  pcnt_unit_set_glitch_filter(encoderUnit, &filterConfig);

  pcnt_chan_config_t channelAConfig = {};
  channelAConfig.edge_gpio_num = PIN_ENC_A;
  channelAConfig.level_gpio_num = PIN_ENC_B;
  pcnt_channel_handle_t channelA = nullptr;
  pcnt_new_channel(encoderUnit, &channelAConfig, &channelA);

  pcnt_chan_config_t channelBConfig = {};
  channelBConfig.edge_gpio_num = PIN_ENC_B;
  channelBConfig.level_gpio_num = PIN_ENC_A;
  pcnt_channel_handle_t channelB = nullptr;
  pcnt_new_channel(encoderUnit, &channelBConfig, &channelB);

  pcnt_channel_set_edge_action(channelA, PCNT_CHANNEL_EDGE_ACTION_DECREASE,
                               PCNT_CHANNEL_EDGE_ACTION_INCREASE);
  pcnt_channel_set_level_action(channelA, PCNT_CHANNEL_LEVEL_ACTION_KEEP,
                                PCNT_CHANNEL_LEVEL_ACTION_INVERSE);
  pcnt_channel_set_edge_action(channelB, PCNT_CHANNEL_EDGE_ACTION_INCREASE,
                               PCNT_CHANNEL_EDGE_ACTION_DECREASE);
  pcnt_channel_set_level_action(channelB, PCNT_CHANNEL_LEVEL_ACTION_KEEP,
                                PCNT_CHANNEL_LEVEL_ACTION_INVERSE);

  pcnt_unit_enable(encoderUnit);
  pcnt_unit_clear_count(encoderUnit);
  pcnt_unit_start(encoderUnit);
  return true;
}

int Encoder::readDetents() {
  if (encoderUnit == nullptr) {
    return 0;
  }
  int count = 0;
  pcnt_unit_get_count(encoderUnit, &count);

  const int detents = (count - encoderConsumed) / ENC_COUNTS_PER_DETENT;
  encoderConsumed += detents * ENC_COUNTS_PER_DETENT;

  if (std::abs(encoderConsumed) > ENCODER_LIMIT / 2) {
    pcnt_unit_clear_count(encoderUnit);
    encoderConsumed = 0;
  }
  return detents * ENC_DIRECTION;
}
