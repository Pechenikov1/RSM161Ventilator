#pragma once

#include <cstddef>
#include <cstdint>

// BNO085 в режим UART-RVC: 100 пъти в секунда изпраща yaw/pitch/roll от вградената
// фузия (акселерометър + жироскоп). Не е нужна библиотека и няма проблеми с I2C.
// Резултатът е надлъжният наклон: положителен = носът е вдигнат = нагоре.
class ImuRvc {
 public:
  bool begin();
  void update(uint32_t nowMs, float filterTauS, float zeroDeg, int forwardAxis);
  bool isValid(uint32_t nowMs) const;

  float pitchDeg() const { return pitchDeg_; }              // филтриран, с отчетена нула
  float rawFilteredDeg() const { return rawFilteredDeg_; }  // филтриран, без нула (за калибриране)
  uint32_t frameCount() const { return frameCount_; }
  uint32_t errorCount() const { return errorCount_; }

 private:
  static constexpr size_t FRAME_SIZE = 19;

  void feed(uint8_t byte, uint32_t nowMs, float filterTauS, float zeroDeg, int forwardAxis);
  void processFrame(uint32_t nowMs, float filterTauS, float zeroDeg, int forwardAxis);

  bool started_ = false;
  bool haveSample_ = false;
  uint8_t frame_[FRAME_SIZE] = {};
  size_t frameLength_ = 0;
  uint32_t lastSampleMs_ = 0;
  uint32_t frameCount_ = 0;
  uint32_t errorCount_ = 0;
  float rawFilteredDeg_ = 0.0f;
  float pitchDeg_ = 0.0f;
};
