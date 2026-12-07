#include "imu_rvc.h"

#include <cmath>

#include "config.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "settings.h"

namespace {
constexpr uart_port_t IMU_UART = UART_NUM_2;
constexpr int IMU_BAUD = 115200;
constexpr float DEG_PER_LSB = 0.01f;
constexpr float RAD_TO_DEG = 57.29578f;
constexpr float DEG_TO_RAD = 0.01745329f;
constexpr const char* TAG = "imu";
}  // namespace

bool ImuRvc::begin() {
  uart_config_t config = {};
  config.baud_rate = IMU_BAUD;
  config.data_bits = UART_DATA_8_BITS;
  config.parity = UART_PARITY_DISABLE;
  config.stop_bits = UART_STOP_BITS_1;
  config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  config.source_clk = UART_SCLK_DEFAULT;

  if (uart_driver_install(IMU_UART, 1024, 0, 0, nullptr, 0) != ESP_OK ||
      uart_param_config(IMU_UART, &config) != ESP_OK ||
      uart_set_pin(IMU_UART, UART_PIN_NO_CHANGE, PIN_IMU_RX,
                   UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) {
    ESP_LOGE(TAG, "UART init failed");
    return false;
  }
  started_ = true;
  return true;
}

void ImuRvc::update(uint32_t nowMs, float filterTauS, float zeroDeg, int forwardAxis) {
  if (!started_) {
    return;
  }
  uint8_t chunk[64];
  int count = 0;
  while ((count = uart_read_bytes(IMU_UART, chunk, sizeof(chunk), 0)) > 0) {
    for (int i = 0; i < count; ++i) {
      feed(chunk[i], nowMs, filterTauS, zeroDeg, forwardAxis);
    }
  }
}

// Кадър: AA AA | индекс | yaw | pitch | roll | ax | ay | az (int16 LE) | MI | MR | резерв | сума
void ImuRvc::feed(uint8_t byte, uint32_t nowMs, float filterTauS, float zeroDeg, int forwardAxis) {
  if (frameLength_ < 2) {
    if (byte == 0xAA) {
      frame_[frameLength_++] = byte;
    } else {
      frameLength_ = 0;
    }
    return;
  }

  frame_[frameLength_++] = byte;
  if (frameLength_ < FRAME_SIZE) {
    return;
  }
  frameLength_ = 0;

  uint8_t sum = 0;
  for (size_t i = 2; i < FRAME_SIZE - 1; ++i) {
    sum = static_cast<uint8_t>(sum + frame_[i]);
  }
  if (sum != frame_[FRAME_SIZE - 1]) {
    errorCount_++;
    return;
  }
  processFrame(nowMs, filterTauS, zeroDeg, forwardAxis);
}

void ImuRvc::processFrame(uint32_t nowMs, float filterTauS, float zeroDeg, int forwardAxis) {
  const auto readInt16 = [this](size_t index) {
    return static_cast<int16_t>(frame_[index] | (frame_[index + 1] << 8));
  };
  const float pitch = readInt16(5) * DEG_PER_LSB;
  const float roll = readInt16(7) * DEG_PER_LSB;

  // Ъгъл на оста "напред" спрямо хоризонта
  float elevationDeg = 0.0f;
  switch (forwardAxis) {
    case AXIS_POS_X:
      elevationDeg = -pitch;
      break;
    case AXIS_NEG_X:
      elevationDeg = pitch;
      break;
    case AXIS_POS_Y:
      elevationDeg = RAD_TO_DEG * std::asin(std::cos(pitch * DEG_TO_RAD) * std::sin(roll * DEG_TO_RAD));
      break;
    default:
      elevationDeg = -RAD_TO_DEG * std::asin(std::cos(pitch * DEG_TO_RAD) * std::sin(roll * DEG_TO_RAD));
      break;
  }

  const float dt = (nowMs - lastSampleMs_) / 1000.0f;
  if (!haveSample_ || dt > 1.0f || filterTauS <= 0.0f) {
    rawFilteredDeg_ = elevationDeg;
  } else {
    const float alpha = dt / (filterTauS + dt);
    rawFilteredDeg_ += alpha * (elevationDeg - rawFilteredDeg_);
  }

  pitchDeg_ = rawFilteredDeg_ - zeroDeg;
  lastSampleMs_ = nowMs;
  haveSample_ = true;
  frameCount_++;
}

bool ImuRvc::isValid(uint32_t nowMs) const {
  return haveSample_ && (nowMs - lastSampleMs_ < IMU_TIMEOUT_MS);
}
