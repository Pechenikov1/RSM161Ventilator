#include "can_rpm.h"

#include "config.h"
#include "driver/twai.h"
#include "esp_log.h"

namespace {
constexpr const char* TAG = "can";
}

bool CanRpm::begin() {
  twai_general_config_t general = TWAI_GENERAL_CONFIG_DEFAULT(
      static_cast<gpio_num_t>(PIN_CAN_TX),
      static_cast<gpio_num_t>(PIN_CAN_RX),
      TWAI_MODE_LISTEN_ONLY);
  general.rx_queue_len = 32;

  // J1939 обикновено е 250 kbit/s - провери в Cangaroo
  twai_timing_config_t timing = TWAI_TIMING_CONFIG_250KBITS();

  // Хардуерен филтър: само 29-битовото ID на оборотите
  twai_filter_config_t filter = {};
  filter.acceptance_code = CAN_ID_FAN_RPM << 3;
  filter.acceptance_mask = 0x7;  // RTR и неизползваните битове - без значение
  filter.single_filter = true;

  if (twai_driver_install(&general, &timing, &filter) != ESP_OK) {
    ESP_LOGE(TAG, "twai_driver_install failed");
    return false;
  }
  if (twai_start() != ESP_OK) {
    ESP_LOGE(TAG, "twai_start failed");
    twai_driver_uninstall();
    return false;
  }
  started_ = true;
  return true;
}

void CanRpm::update(uint32_t nowMs) {
  if (!started_) {
    return;
  }

  twai_message_t message;
  while (twai_receive(&message, 0) == ESP_OK) {
    if (!message.extd || message.rtr) {
      continue;
    }
    if (message.identifier != CAN_ID_FAN_RPM || message.data_length_code < 2) {
      continue;
    }
    rpm_ = message.data[0] | (message.data[1] << 8);  // little endian
    lastFrameMs_ = nowMs;
    haveValue_ = true;
    frameCount_++;
  }
}

bool CanRpm::isValid(uint32_t nowMs) const {
  return haveValue_ && (nowMs - lastFrameMs_ < CAN_TIMEOUT_MS);
}
