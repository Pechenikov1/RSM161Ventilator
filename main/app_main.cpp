// Автоматично управление на вентилатора на комбайна според наклона.
//
//   Нагоре          -> по-малко обороти (да не се издухва зърно)
//   Надолу          -> повече обороти   (да не се задръстят ситата)
//   Силен крен      -> по-малко обороти (материалът се събира на едната страна)
//
// Зададените обороти се четат от CAN (0x18FFB5F6) и се променят чрез натискане на
// бутоните +/- на клавиатурата на комбайна през PhotoMOS оптрони. Реалните обороти
// се следят паралелно от индуктивния датчик на вентилатора.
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
#include "display.h"
#include "fan_control.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "imu_rvc.h"
#include "input.h"
#include "menu.h"
#include "rpm_sensor.h"
#include "settings.h"
#include "ui.h"

namespace {

constexpr uint32_t LOOP_PERIOD_MS = 5;
constexpr uint32_t UI_PERIOD_MS = 200;
constexpr uint32_t LOG_PERIOD_MS = 1000;

CanRpm canRpm;
ImuRvc imu;
RpmSensor rpmSensor;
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
float calibrationFirstPitch = 0.0f;
float calibrationFirstRoll = 0.0f;
int lastProfile = 0;
int lastBrightness = -1;
char resultText[24] = "";

void requestBaseSave(uint32_t now) {
  baseSavePending = true;
  baseSaveRequestedMs = now;
}

// При включване: текущите зададени обороти (CAN), преизчислени към равно място,
// стават база на културата и се записват във флаша.
void toggleAuto(bool rpmValid, bool imuValid) {
  if (fan.isAuto()) {
    fan.disableAuto(settings.returnToBase != 0, rpmValid);
    return;
  }
  if (fan.enableAuto(imu.pitchDeg(), imu.rollDeg(), imuValid, canRpm.rpm(), rpmValid)) {
    activeProfile().baseRpm = fan.baseRpm();
    settingsSave();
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

void storeZero(float pitchDeg, float rollDeg) {
  settings.pitchZeroHundredths = std::lround(pitchDeg * 100.0f);
  settings.rollZeroHundredths = std::lround(rollDeg * 100.0f);
  settingsSave();
}

void handleMenuAction(MenuAction action, bool imuValid, bool rpmValid) {
  switch (action) {
    case MenuAction::Saved:
      settingsSave();
      break;

    case MenuAction::AxisChanged:
      settings.pitchZeroHundredths = 0;
      settings.rollZeroHundredths = 0;
      settingsSave();
      break;

    case MenuAction::ZeroLevel:
      if (imuValid) {
        storeZero(imu.rawPitchDeg(), imu.rawRollDeg());
        menu.showResult("OK");
      } else {
        menu.showResult("няма IMU");
      }
      break;

    case MenuAction::CalibrateFirst:
      if (imuValid) {
        calibrationFirstPitch = imu.rawPitchDeg();
        calibrationFirstRoll = imu.rawRollDeg();
      } else {
        menu.resetStages();
        menu.showResult("няма IMU");
      }
      break;

    case MenuAction::CalibrateSecond:
      if (imuValid) {
        storeZero((calibrationFirstPitch + imu.rawPitchDeg()) / 2.0f,
                  (calibrationFirstRoll + imu.rawRollDeg()) / 2.0f);
        menu.showResult("OK");
      } else {
        menu.showResult("няма IMU");
      }
      break;

    case MenuAction::CalibratePulses:
      // Вентилаторът трябва да работи стабилно: импулси/оборот = f * 60 / зададени обороти
      if (rpmValid && canRpm.rpm() >= FAN_STOPPED_RPM && rpmSensor.frequencyHz() > 0.5f) {
        const int pulses = static_cast<int>(std::lround(rpmSensor.frequencyHz() * 60.0f / canRpm.rpm()));
        if (pulses >= 1 && pulses <= 100) {
          settings.pulsesPerRev = pulses;
          settingsSave();
          snprintf(resultText, sizeof(resultText), "OK: %d", pulses);
          menu.showResult(resultText);
        } else {
          menu.showResult("извън 1..100");
        }
      } else {
        menu.showResult("няма сигнал");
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

const char* directionText(float pitchDeg, bool imuValid) {
  if (!imuValid) {
    return "няма сензор";
  }
  const float deadband = activeProfile().angleDeadbandTenths / 10.0f;
  if (pitchDeg > deadband) {
    return "нагоре";
  }
  if (pitchDeg < -deadband) {
    return "надолу";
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
             settings.rollZeroHundredths / 100.0f,
             settings.forwardAxis);
  rpmSensor.update(now, settings.pulsesPerRev);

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
  const bool imuValid = imu.isValid(now);

  if (menu.isOpen()) {
    handleMenuAction(menu.handle(encoderDelta, encoderClick, encoderHold), imuValid, rpmValid);
    followProfileChange();
  } else {
    if (encoderHold) {
      menu.open();
      fullRedraw = true;
    } else if (encoderClick) {
      toggleAuto(rpmValid, imuValid);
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
  fan.update(now, imu.pitchDeg(), imu.rollDeg(), imuValid, canRpm.rpm(), rpmValid);

  // Яркостта се прилага веднага, докато се върти енкодерът в менюто
  if (settings.brightnessPct != lastBrightness) {
    lastBrightness = settings.brightnessPct;
    Display::setBrightness(lastBrightness);
  }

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
      data.returning = fan.isReturning();
      data.fault = fan.hasFault();
      data.canOk = rpmValid;
      data.imuOk = imuValid;
      data.actualOk = rpmSensor.seenSignal();
      data.setRpm = canRpm.rpm();
      data.actualRpm = rpmSensor.rpm();
      data.targetRpm = fan.targetRpm();
      data.baseRpm = fan.baseRpm();
      data.correctionRpm = fan.correctionRpm();
      data.pitchDeg = imu.pitchDeg();
      data.rollDeg = imu.rollDeg();
      data.sideStrong = imuValid &&
                        std::fabs(imu.rollDeg()) > activeProfile().sideDeadbandTenths / 10.0f &&
                        activeProfile().gainSideRpmPerDeg > 0;
      data.directionText = directionText(imu.pitchDeg(), imuValid);
      data.statusText = fan.statusText();
      data.profileName = activeProfileName();
      Ui::showMain(data, fullRedraw);
    }
    fullRedraw = false;
  }

  if (now - lastLogMs >= LOG_PERIOD_MS) {
    lastLogMs = now;
    printf("set=%d (%s) actual=%d (%.1f Hz) pitch=%.2f roll=%.2f (%s, %lu err) target=%d base=%d corr=%d auto=%d | %s\n",
           canRpm.rpm(), rpmValid ? "ok" : "--", rpmSensor.rpm(), static_cast<double>(rpmSensor.frequencyHz()),
           static_cast<double>(imu.pitchDeg()), static_cast<double>(imu.rollDeg()), imuValid ? "ok" : "--",
           static_cast<unsigned long>(imu.errorCount()),
           fan.targetRpm(), fan.baseRpm(), fan.correctionRpm(), fan.isAuto() ? 1 : 0, fan.statusText());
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
  const bool sensorStarted = rpmSensor.begin(PIN_RPM_SENSOR);
  printf("Display: %s, CAN: %s, BNO085 UART: %s, RPM sensor: %s\n",
         displayStarted ? "OK" : "ГРЕШКА",
         canStarted ? "OK" : "ГРЕШКА",
         imuStarted ? "OK" : "ГРЕШКА",
         sensorStarted ? "OK" : "ГРЕШКА");

  fullRedraw = true;
  for (;;) {
    loopOnce();
    vTaskDelay(pdMS_TO_TICKS(LOOP_PERIOD_MS));
  }
}
