#pragma once

class Menu;

struct MainScreenData {
  bool autoMode;
  bool returning;
  bool fault;
  bool canOk;
  bool imuOk;
  bool actualOk;         // има ли сигнал от индуктивния датчик
  int setRpm;            // зададени обороти (CAN)
  int actualRpm;         // реални обороти (датчик)
  int targetRpm;
  int baseRpm;
  int correctionRpm;
  float pitchDeg;
  float rollDeg;
  bool sideStrong;       // крен над прага -> намаляване
  const char* directionText;
  const char* statusText;
  const char* profileName;
};

namespace Ui {
bool begin();
void showMessage(const char* line1, const char* line2);
void showMain(const MainScreenData& data, bool forceFull);
void showMenu(Menu& menu, bool forceFull);
}  // namespace Ui
