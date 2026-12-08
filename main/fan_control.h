#pragma once

#include <cstdint>

enum class FanState : uint8_t { Idle, Pressing, Settling };

// Натиска бутоните +/- на клавиатурата (през оптроните), докато зададените
// обороти (CAN) стигнат целта: цел = база + корекция(тангаж, крен).
class FanController {
 public:
  void begin();
  void update(uint32_t nowMs, float pitchDeg, float rollDeg, bool imuValid, int rpm, bool rpmValid);

  bool enableAuto(float pitchDeg, float rollDeg, bool imuValid, int rpm, bool rpmValid);
  void disableAuto(bool returnToBase, bool rpmValid);
  bool isAuto() const { return auto_; }
  bool isReturning() const { return returning_; }
  bool hasFault() const { return fault_; }

  void adjustBase(int deltaRpm);
  void setBase(int rpm);
  void requestManualPress(int direction);

  int baseRpm() const { return base_; }
  int targetRpm() const { return target_; }
  int correctionRpm() const { return correction_; }
  FanState state() const { return state_; }
  const char* statusText() const { return status_; }

  int correctionFor(float pitchDeg, float rollDeg) const;

 private:
  int clampRpm(int rpm) const;
  void startPress(int direction, uint32_t nowMs, int rpm, bool automatic);
  void releaseOutputs();
  void checkResponse(int rpm, bool rpmValid);
  void stepTowards(int target, int rpm, uint32_t nowMs, const char* inRangeText);

  bool auto_ = false;
  bool returning_ = false;
  bool fault_ = false;
  FanState state_ = FanState::Idle;
  int base_ = 0;
  int target_ = 0;
  int correction_ = 0;
  int pressDirection_ = 0;
  int pendingManual_ = 0;
  int rpmBeforePress_ = 0;
  int noResponseCount_ = 0;
  bool pressAutomatic_ = false;
  uint32_t stateStartMs_ = 0;
  uint32_t settleDurationMs_ = 0;
  const char* status_ = "Ръчен режим";
};
