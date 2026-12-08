#include "rpm_sensor.h"

#include <cmath>

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

namespace {
constexpr int64_t MIN_PERIOD_US = 100;        // по-къси импулси са смущение (над 10 kHz)
constexpr uint32_t UPDATE_PERIOD_MS = 500;
constexpr int64_t STOPPED_AFTER_US = 2000000; // 2 s без импулс = спрял
constexpr const char* TAG = "rpm";

portMUX_TYPE edgeLock = portMUX_INITIALIZER_UNLOCKED;
volatile uint32_t edgeCount = 0;
volatile int64_t lastEdgeUs = 0;

void IRAM_ATTR onEdge(void*) {
  const int64_t now = esp_timer_get_time();
  portENTER_CRITICAL_ISR(&edgeLock);
  if (now - lastEdgeUs >= MIN_PERIOD_US) {
    lastEdgeUs = now;
    edgeCount = edgeCount + 1;
  }
  portEXIT_CRITICAL_ISR(&edgeLock);
}
}  // namespace

bool RpmSensor::begin(int pin) {
  gpio_config_t config = {};
  config.pin_bit_mask = 1ULL << pin;
  config.mode = GPIO_MODE_INPUT;
  config.pull_up_en = GPIO_PULLUP_DISABLE;     // външен pull-up 10k на платката
  config.intr_type = GPIO_INTR_POSEDGE;
  if (gpio_config(&config) != ESP_OK) {
    return false;
  }
  const esp_err_t service = gpio_install_isr_service(0);
  if (service != ESP_OK && service != ESP_ERR_INVALID_STATE) {
    ESP_LOGE(TAG, "gpio_install_isr_service failed");
    return false;
  }
  if (gpio_isr_handler_add(static_cast<gpio_num_t>(pin), onEdge, nullptr) != ESP_OK) {
    return false;
  }
  started_ = true;
  return true;
}

void RpmSensor::update(uint32_t nowMs, int pulsesPerRev) {
  if (!started_ || nowMs - lastUpdateMs_ < UPDATE_PERIOD_MS) {
    return;
  }
  lastUpdateMs_ = nowMs;

  portENTER_CRITICAL(&edgeLock);
  const uint32_t count = edgeCount;
  const int64_t edgeUs = lastEdgeUs;
  portEXIT_CRITICAL(&edgeLock);

  const int64_t nowUs = esp_timer_get_time();
  const uint32_t pulses = count - previousCount_;
  if (pulses > 0) {
    seen_ = true;
    lastActivityUs_ = edgeUs;
    if (havePrevious_ && edgeUs > previousEdgeUs_) {
      // Импулси между последния фронт на предишния прозорец и последния фронт сега
      const float measured = pulses * 1e6f / static_cast<float>(edgeUs - previousEdgeUs_);
      frequencyHz_ = (frequencyHz_ <= 0.0f) ? measured : frequencyHz_ + 0.5f * (measured - frequencyHz_);
    }
    previousCount_ = count;
    previousEdgeUs_ = edgeUs;
    havePrevious_ = true;
  } else if (nowUs - lastActivityUs_ > STOPPED_AFTER_US) {
    frequencyHz_ = 0.0f;
    previousCount_ = count;
    havePrevious_ = false;
  }

  const int ppr = pulsesPerRev < 1 ? 1 : pulsesPerRev;
  rpm_ = static_cast<int>(std::lround(frequencyHz_ * 60.0f / ppr));
}
