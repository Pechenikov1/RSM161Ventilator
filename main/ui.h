#pragma once

class Menu;

struct MainScreenData {
  bool autoMode;
  bool fault;
  bool canOk;
  bool imuOk;
  int rpm;
  int targetRpm;
  int baseRpm;
  int correctionRpm;
  float pitchDeg;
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
