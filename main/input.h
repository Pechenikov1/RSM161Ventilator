#pragma once

#include <cstdint>

// Бутон към GND с филтриране на трептенето
class Button {
 public:
  void begin(int pin, bool internalPullup);
  void update(uint32_t nowMs);

  bool pressed();      // в момента на натискане
  bool clicked();      // кратко натискане (при отпускане)
  bool longPressed();  // задържане по-дълго от LONG_PRESS_MS

 private:
  bool readDown() const;

  int pin_ = -1;
  bool lastRawDown_ = false;
  bool stableDown_ = false;
  bool longFired_ = false;
  bool pressedEvent_ = false;
  bool clickEvent_ = false;
  bool longEvent_ = false;
  uint32_t lastChangeMs_ = 0;
  uint32_t downSinceMs_ = 0;
};

// Енкодер чрез хардуерния брояч PCNT (квадратурно декодиране с филтър)
namespace Encoder {
bool begin();
int readDetents();  // стъпки от последното четене (+ по часовниковата стрелка)
}  // namespace Encoder
