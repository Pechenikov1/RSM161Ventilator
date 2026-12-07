#pragma once

#include <cstdint>

// Чете оборотите на вентилатора от CAN (ID 0x18FFB5F6) в режим само слушане.
class CanRpm {
 public:
  bool begin();
  void update(uint32_t nowMs);
  bool isValid(uint32_t nowMs) const;
  int rpm() const { return rpm_; }
  uint32_t frameCount() const { return frameCount_; }

 private:
  bool started_ = false;
  bool haveValue_ = false;
  int rpm_ = 0;
  uint32_t lastFrameMs_ = 0;
  uint32_t frameCount_ = 0;
};
