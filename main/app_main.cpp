// Автоматично управление на вентилатора на комбайна според надлъжния наклон.
//
//   Нагоре  -> по-малко обороти (да не се издухва зърно)
//   Надолу  -> повече обороти   (да не се задръстят ситата)
//
// Оборотите се четат от CAN (0x18FFB5F6), а се променят чрез натискане на
// бутоните +/- на клавиатурата на комбайна през PhotoMOS оптрони.
//
// Управление:
//   енкодер, кратко натискане  - АВТОМАТИК вкл./изкл.
//   енкодер, задържане         - меню
//   въртене на енкодера / +/-  - в АВТОМАТИК: променя базата (обороти на равно)
//                                в РЪЧЕН: +/- натискат бутоните на комбайна

#include <cmath>
#include <cstdio>

#include "can_rpm.h"
#include "config.h"
#include "fan_control.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "imu_rvc.h"
#include "input.h"
#include "menu.h"
#include "settings.h"
#include "ui.h"

namespace {

constexpr uint32_t LOOP_PERIOD_MS = 5;
constexpr uint32_t UI_PERIOD_MS = 200;
constexpr uint32_t LOG_PERIOD_MS = 1000;

CanRpm canRpm;
ImuRvc imu;
FanController fan;
Menu menu;

Button encoderButton;
Button plusButton;
Button minusButton;

uint32_t lastUiMs = 0;
uint32_t lastLogMs = 0;
uint32_t baseSaveRequestedMs = 0;
bool baseSavePending = false;
bool fullRedraw = true;
float calibrationFirstDeg = 0.0f;
int lastProfile = 0;

void requestBaseSave(uint32_t now) {
  baseSavePending = true;
  baseSaveRequestedMs = now;
}

void toggleAuto(uint32_t now, bool rpmValid, bool pitchValid) {
  if (fan.isAuto()) {
    fan.disableAuto();
    return;
  }
  if (fan.enableAuto(imu.pitchDeg(), pitchValid, canRpm.rpm(), rpmValid)) {
    requestBaseSave(now);
  }
}

void changeBaseOrPress(int direction, uint32_t now) {
  if (fan.isAuto()) {
    fan.adjustBase(direction * settings.baseStepRpm);
    requestBaseSave(now);
  } else {
    fan.requestManualPress(direction);
  }
}

void handleMenuAction(MenuAction action, bool pitchValid) {
  switch (action) {
    case MenuAction::Saved:
      settingsSave();
      break;

    case MenuAction::AxisChanged:
      settings.pitchZeroHundredths = 0;
      settingsSave();
      break;

    case MenuAction::ZeroLevel:
      if (pitchValid) {
        settings.pitchZeroHundredths = std::lround(imu.rawFilteredDeg() * 100.0f);
        settingsSave();
        menu.showResult("OK");
      } else {
        menu.showResult("няма IMU");
      }
      break;

    case MenuAction::CalibrateFirst:
      if (pitchValid) {
        calibrationFirstDeg = imu.rawFilteredDeg();
      } else {
        menu.resetStages();
        menu.showResult("няма IMU");
      }
      break;

    case MenuAction::CalibrateSecond:
      if (pitchValid) {
        const float zeroDeg = (calibrationFirstDeg + imu.rawFilteredDeg()) / 2.0f;
        settings.pitchZeroHundredths = std::lround(zeroDeg * 100.0f);
        settingsSave();
        menu.showResult("OK");
      } else {
        menu.showResult("няма IMU");
      }
      break;

    case MenuAction::FactoryReset:
      settingsDefaults(settings);
      settingsSave();
      lastProfile = settings.activeProfile;
      fan.setBase(activeProfile().baseRpm);
      menu.showResult("OK");
      break;

    case MenuAction::ProfileReset:
      profileDefaults(settings.activeProfile);
      fan.setBase(activeProfile().baseRpm);
      settingsSave();
      menu.showResult("OK");
      break;

    case MenuAction::Exit:
      menu.close();
      fullRedraw = true;
      break;

    case MenuAction::None:
      break;
  }
}

const char* directionText(float pitchDeg, bool pitchValid) {
  if (!pitchValid) {
    return "няма сензор";
  }
  const float deadband = activeProfile().angleDeadbandTenths / 10.0f;
  if (pitchDeg > deadband) {
    return "нагоре - по-слабо";
  }
  if (pitchDeg < -deadband) {
    return "надолу - по-силно";
  }
  return "равно";
}

// Смяна на културата: старата пази последната си база, новата зарежда своята
void followProfileChange() {
  if (settings.activeProfile == lastProfile) {
    return;
  }
  if (lastProfile >= 0 && lastProfile < PROFILE_COUNT) {
    settings.profiles[lastProfile].baseRpm = fan.baseRpm();
  }
  lastProfile = settings.activeProfile;
  fan.setBase(activeProfile().baseRpm);
}

void loopOnce() {
  const uint32_t now = nowMs();

  canRpm.update(now);
  imu.update(now,
             settings.filterTenthsS / 10.0f,
             settings.pitchZeroHundredths / 100.0f,
             settings.forwardAxis);

  encoderButton.update(now);
  plusButton.update(now);
  minusButton.update(now);

  const int encoderDelta = Encoder::readDetents();
  const bool encoderClick = encoderButton.clicked();
  const bool encoderHold = encoderButton.longPressed();
  const bool plusPressed = plusButton.pressed();
  const bool minusPressed = minusButton.pressed();
  plusButton.clicked();
  plusButton.longPressed();
  minusButton.clicked();
  minusButton.longPressed();
  encoderButton.pressed();

  const bool rpmValid = canRpm.isValid(now);
  const bool pitchValid = imu.isValid(now);

  if (menu.isOpen()) {
    handleMenuAction(menu.handle(encoderDelta, encoderClick, encoderHold), pitchValid);
    followProfileChange();
  } else {
    if (encoderHold) {
      menu.open();
      fullRedraw = true;
    } else if (encoderClick) {
      toggleAuto(now, rpmValid, pitchValid);
    }
    if (encoderDelta != 0 && fan.isAuto()) {
      fan.adjustBase(encoderDelta * settings.baseStepRpm);
      requestBaseSave(now);
    }
    if (plusPressed) {
      changeBaseOrPress(1, now);
    }
    if (minusPressed) {
      changeBaseOrPress(-1, now);
    }
  }

  // Автоматиката работи и докато менюто е отворено
  fan.update(now, imu.pitchDeg(), pitchValid, canRpm.rpm(), rpmValid);

  if (baseSavePending && now - baseSaveRequestedMs >= BASE_SAVE_DELAY_MS) {
    activeProfile().baseRpm = fan.baseRpm();
    settingsSave();
    baseSavePending = false;
  }

  if (fullRedraw || now - lastUiMs >= UI_PERIOD_MS) {
    lastUiMs = now;
    if (menu.isOpen()) {
      Ui::showMenu(menu, fullRedraw);
    } else {
      MainScreenData data;
      data.autoMode = fan.isAuto();
      data.fault = fan.hasFault();
      data.canOk = rpmValid;
      data.imuOk = pitchValid;
      data.rpm = canRpm.rpm();
      data.targetRpm = fan.targetRpm();
      data.baseRpm = fan.baseRpm();
      data.correctionRpm = fan.correctionRpm();
      data.pitchDeg = imu.pitchDeg();
      data.directionText = directionText(imu.pitchDeg(), pitchValid);
      data.statusText = fan.statusText();
      data.profileName = activeProfileName();
      Ui::showMain(data, fullRedraw);
    }
    fullRedraw = false;
  }

  if (now - lastLogMs >= LOG_PERIOD_MS) {
    lastLogMs = now;
    printf("rpm=%d (%s, %lu fr) pitch=%.2f (%s, %lu fr, %lu err) target=%d base=%d corr=%d auto=%d | %s\n",
           canRpm.rpm(), rpmValid ? "ok" : "--", static_cast<unsigned long>(canRpm.frameCount()),
           static_cast<double>(imu.pitchDeg()), pitchValid ? "ok" : "--",
           static_cast<unsigned long>(imu.frameCount()), static_cast<unsigned long>(imu.errorCount()),
           fan.targetRpm(), fan.baseRpm(), fan.correctionRpm(),
           fan.isAuto() ? 1 : 0, fan.statusText());
  }
}

}  // namespace

extern "C" void app_main() {
  settingsLoad();
  lastProfile = settings.activeProfile;
  fan.begin();  // изходите към оптроните - веднага в LOW

  const bool displayStarted = Ui::begin();
  if (displayStarted) {
    Ui::showMessage("Вентилатор - автоматик", "стартиране...");
  }

  Encoder::begin();
  encoderButton.begin(PIN_ENC_SW, true);
  plusButton.begin(PIN_BTN_PLUS, true);
  minusButton.begin(PIN_BTN_MINUS, false);

  const bool canStarted = canRpm.begin();
  const bool imuStarted = imu.begin();
  printf("Display: %s, CAN: %s, BNO085 UART: %s\n",
         displayStarted ? "OK" : "ГРЕШКА",
         canStarted ? "OK" : "ГРЕШКА",
         imuStarted ? "OK" : "ГРЕШКА");

  fullRedraw = true;
  for (;;) {
    loopOnce();
    vTaskDelay(pdMS_TO_TICKS(LOOP_PERIOD_MS));
  }
}
