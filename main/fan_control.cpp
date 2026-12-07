#include "fan_control.h"

#include <algorithm>
#include <cmath>

#include "config.h"
#include "driver/gpio.h"
#include "settings.h"

void FanController::begin() {
  gpio_config_t config = {};
  config.pin_bit_mask = (1ULL << PIN_FAN_UP) | (1ULL << PIN_FAN_DOWN);
  config.mode = GPIO_MODE_OUTPUT;
  config.pull_down_en = GPIO_PULLDOWN_ENABLE;
  releaseOutputs();
  gpio_config(&config);
  releaseOutputs();
  base_ = activeProfile().baseRpm;
}

void FanController::releaseOutputs() {
  gpio_set_level(static_cast<gpio_num_t>(PIN_FAN_UP), 0);
  gpio_set_level(static_cast<gpio_num_t>(PIN_FAN_DOWN), 0);
}

int FanController::clampRpm(int rpm) const {
  const CropProfile& profile = activeProfile();
  const int low = std::min<int>(profile.minRpm, profile.maxRpm);
  const int high = std::max<int>(profile.minRpm, profile.maxRpm);
  return std::clamp(rpm, low, high);
}

// Нагоре (pitch > 0) -> по-малко въздух, за да не се издухва зърно.
// Надолу (pitch < 0) -> повече въздух, за да не се задръстят ситата.
int FanController::correctionFor(float pitchDeg) const {
  const CropProfile& profile = activeProfile();
  const float deadband = profile.angleDeadbandTenths / 10.0f;
  float correction = 0.0f;

  if (pitchDeg > deadband) {
    correction = -(pitchDeg - deadband) * profile.gainUpRpmPerDeg;
  } else if (pitchDeg < -deadband) {
    correction = (-pitchDeg - deadband) * profile.gainDownRpmPerDeg;
  }

  const int limit = profile.maxCorrectionRpm;
  return std::clamp(static_cast<int>(std::lround(correction)), -limit, limit);
}

bool FanController::enableAuto(float pitchDeg, bool pitchValid, int rpm, bool rpmValid) {
  if (!rpmValid) {
    status_ = "Няма обороти по CAN";
    return false;
  }
  if (!pitchValid) {
    status_ = "Няма данни от BNO085";
    return false;
  }
  // Базата е "какви биха били оборотите на равно" при текущия наклон
  base_ = clampRpm(rpm - correctionFor(pitchDeg));
  auto_ = true;
  fault_ = false;
  noResponseCount_ = 0;
  status_ = "Автоматик включен";
  return true;
}

void FanController::disableAuto() {
  auto_ = false;
  status_ = "Ръчен режим";
}

void FanController::adjustBase(int deltaRpm) {
  base_ = clampRpm(base_ + deltaRpm);
}

void FanController::setBase(int rpm) {
  base_ = clampRpm(rpm);
}

void FanController::requestManualPress(int direction) {
  if (auto_ || pendingManual_ != 0) {
    return;
  }
  pendingManual_ = (direction > 0) ? 1 : -1;
}

void FanController::startPress(int direction, uint32_t nowMs, int rpm, bool automatic) {
  pressDirection_ = direction;
  rpmBeforePress_ = rpm;
  pressAutomatic_ = automatic;
  settleDurationMs_ = automatic ? static_cast<uint32_t>(settings.settleMs) : MANUAL_GAP_MS;
  const int pin = (direction > 0) ? PIN_FAN_UP : PIN_FAN_DOWN;
  gpio_set_level(static_cast<gpio_num_t>(pin), 1);
  state_ = FanState::Pressing;
  stateStartMs_ = nowMs;
}

void FanController::checkResponse(int rpm, bool rpmValid) {
  if (!rpmValid) {
    return;
  }
  const int minimumChange = std::max(2, static_cast<int>(settings.rpmToleranceRpm / 4));
  const int change = rpm - rpmBeforePress_;
  const bool moved = (pressDirection_ > 0) ? (change >= minimumChange)
                                           : (change <= -minimumChange);
  if (moved) {
    noResponseCount_ = 0;
    return;
  }
  noResponseCount_++;
  if (noResponseCount_ >= NO_RESPONSE_LIMIT) {
    auto_ = false;
    fault_ = true;
    status_ = "ГРЕШКА: няма реакция на бутоните";
  }
}

void FanController::update(uint32_t nowMs, float pitchDeg, bool pitchValid, int rpm, bool rpmValid) {
  correction_ = pitchValid ? correctionFor(pitchDeg) : 0;
  target_ = clampRpm(base_ + correction_);

  if (state_ == FanState::Pressing) {
    if (nowMs - stateStartMs_ < static_cast<uint32_t>(settings.pressMs)) {
      return;
    }
    releaseOutputs();
    state_ = FanState::Settling;
    stateStartMs_ = nowMs;
    return;
  }

  if (state_ == FanState::Settling) {
    if (nowMs - stateStartMs_ < settleDurationMs_) {
      return;
    }
    state_ = FanState::Idle;
    if (pressAutomatic_ && auto_) {
      checkResponse(rpm, rpmValid);
    }
  }

  if (pendingManual_ != 0) {
    const int direction = pendingManual_;
    pendingManual_ = 0;
    fault_ = false;
    startPress(direction, nowMs, rpm, false);
    status_ = (direction > 0) ? "Ръчно +" : "Ръчно -";
    return;
  }

  if (!auto_) {
    if (!fault_) {
      status_ = "Ръчен режим";
    }
    return;
  }
  if (!rpmValid) {
    status_ = "Пауза: няма обороти по CAN";
    return;
  }
  if (!pitchValid) {
    status_ = "Пауза: няма данни от BNO085";
    return;
  }
  if (rpm < FAN_STOPPED_RPM) {
    status_ = "Пауза: вентилаторът е спрян";
    return;
  }

  const int error = target_ - rpm;
  const int tolerance = settings.rpmToleranceRpm;
  if (error > tolerance) {
    startPress(1, nowMs, rpm, true);
    status_ = "Увеличавам";
  } else if (error < -tolerance) {
    startPress(-1, nowMs, rpm, true);
    status_ = "Намалявам";
  } else {
    status_ = "В норма";
  }
}
