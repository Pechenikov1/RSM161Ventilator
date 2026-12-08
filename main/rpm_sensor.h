#pragma once

#include <cstdint>

// Реални обороти от индуктивния датчик на вентилатора (паралелно на комбайна).
// Компараторът на платката дава правоъгълни импулси; тук се мери периодът им.
class RpmSensor {
 public:
  bool begin(int pin);
  void update(uint32_t nowMs, int pulsesPerRev);

  bool seenSignal() const { return seen_; }      // имало ли е импулси от включването
  int rpm() const { return rpm_; }
  float frequencyHz() const { return frequencyHz_; }

 private:
  bool started_ = false;
  bool seen_ = false;
  bool havePrevious_ = false;
  uint32_t lastUpdateMs_ = 0;
  uint32_t previousCount_ = 0;
  int64_t previousEdgeUs_ = 0;
  int64_t lastActivityUs_ = 0;
  float frequencyHz_ = 0.0f;
  int rpm_ = 0;
};
