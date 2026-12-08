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

// Тангаж: нагоре (pitch > 0) -> по-малко въздух; надолу -> ВИНАГИ повече въздух
// (ъгълът на ситата се увеличава). В мъртвата зона наклонът се игнорира.
// Крен: при силен страничен наклон (в която и да е посока) -> по-малко въздух.
// Усилванията са само положителни - посоката на корекцията е фиксирана.
int FanController::correctionFor(float pitchDeg, float rollDeg) const {
  const CropProfile& profile = activeProfile();
  const float pitchDeadband = std::max(0, static_cast<int>(profile.angleDeadbandTenths)) / 10.0f;
  const float sideDeadband = std::max(0, static_cast<int>(profile.sideDeadbandTenths)) / 10.0f;
  const int gainUp = std::max(0, static_cast<int>(profile.gainUpRpmPerDeg));
  const int gainDown = std::max(0, static_cast<int>(profile.gainDownRpmPerDeg));
  const int gainSide = std::max(0, static_cast<int>(profile.gainSideRpmPerDeg));
  float correction = 0.0f;

  if (pitchDeg > pitchDeadband) {
    correction -= (pitchDeg - pitchDeadband) * gainUp;
  } else if (pitchDeg < -pitchDeadband) {
    correction += (-pitchDeg - pitchDeadband) * gainDown;
  }

  const float side = std::fabs(rollDeg);
  if (side > sideDeadband) {
    correction -= (side - sideDeadband) * gainSide;
  }

  const int limit = profile.maxCorrectionRpm;
  return std::clamp(static_cast<int>(std::lround(correction)), -limit, limit);
}

bool FanController::enableAuto(float pitchDeg, float rollDeg, bool imuValid, int rpm, bool rpmValid) {
  if (!rpmValid) {
    status_ = "Няма обороти по CAN";
    return false;
  }
  if (!imuValid) {
    status_ = "Няма данни от BNO085";
    return false;
  }
  // Базата е "какви биха били оборотите на равно" при текущия наклон
  base_ = clampRpm(rpm - correctionFor(pitchDeg, rollDeg));
  auto_ = true;
  returning_ = false;
  fault_ = false;
  noResponseCount_ = 0;
  status_ = "Автоматик включен";
  return true;
}

void FanController::disableAuto(bool returnToBase, bool rpmValid) {
  auto_ = false;
  returning_ = returnToBase && rpmValid && !fault_;
  noResponseCount_ = 0;
  status_ = returning_ ? "Връщане към базата" : "Ръчен режим";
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
  returning_ = false;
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
    returning_ = false;
    fault_ = true;
    status_ = "ГРЕШКА: няма реакция на бутоните";
  }
}

void FanController::stepTowards(int target, int rpm, uint32_t nowMs, const char* inRangeText) {
  const int error = target - rpm;
  const int tolerance = settings.rpmToleranceRpm;
  if (error > tolerance) {
    startPress(1, nowMs, rpm, true);
    status_ = "Увеличавам";
  } else if (error < -tolerance) {
    startPress(-1, nowMs, rpm, true);
    status_ = "Намалявам";
  } else {
    status_ = inRangeText;
    if (returning_) {
      returning_ = false;
    }
  }
}

void FanController::update(uint32_t nowMs, float pitchDeg, float rollDeg, bool imuValid, int rpm, bool rpmValid) {
  correction_ = imuValid ? correctionFor(pitchDeg, rollDeg) : 0;
  target_ = clampRpm(base_ + (auto_ ? correction_ : 0));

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
    if (pressAutomatic_ && (auto_ || returning_)) {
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

  if (returning_) {
    if (!rpmValid) {
      status_ = "Връщане: няма обороти по CAN";
      return;
    }
    stepTowards(clampRpm(base_), rpm, nowMs, "Върнато на базата");
    return;
  }

  if (!auto_) {
    return;  // ръчен режим: остава последният текст на състоянието
  }
  if (!rpmValid) {
    status_ = "Пауза: няма обороти по CAN";
    return;
  }
  if (!imuValid) {
    status_ = "Пауза: няма данни от BNO085";
    return;
  }
  if (rpm < FAN_STOPPED_RPM) {
    status_ = "Пауза: вентилаторът е спрян";
    return;
  }
  stepTowards(target_, rpm, nowMs, "В норма");
}
