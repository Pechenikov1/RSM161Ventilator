#include "menu.h"

#include <algorithm>
#include <cstdio>

#include "settings.h"

namespace {

const char* const AXIS_NAMES[AXIS_COUNT] = {"+X", "-X", "+Y", "-Y"};
const char* const YES_NO[2] = {"Не", "Да"};

// Стойности на активната култура
int32_t* profileGainUp() { return &activeProfile().gainUpRpmPerDeg; }
int32_t* profileGainDown() { return &activeProfile().gainDownRpmPerDeg; }
int32_t* profileDeadband() { return &activeProfile().angleDeadbandTenths; }
int32_t* profileGainSide() { return &activeProfile().gainSideRpmPerDeg; }
int32_t* profileSideDeadband() { return &activeProfile().sideDeadbandTenths; }
int32_t* profileMaxCorrection() { return &activeProfile().maxCorrectionRpm; }
int32_t* profileMinRpm() { return &activeProfile().minRpm; }
int32_t* profileMaxRpm() { return &activeProfile().maxRpm; }
// Общи
int32_t* activeIndex() { return &settings.activeProfile; }
int32_t* tolerance() { return &settings.rpmToleranceRpm; }
int32_t* baseStep() { return &settings.baseStepRpm; }
int32_t* pressMs() { return &settings.pressMs; }
int32_t* settleMs() { return &settings.settleMs; }
int32_t* filterTenths() { return &settings.filterTenthsS; }
int32_t* forwardAxis() { return &settings.forwardAxis; }
int32_t* pulsesPerRev() { return &settings.pulsesPerRev; }
int32_t* returnToBase() { return &settings.returnToBase; }
int32_t* brightness() { return &settings.brightnessPct; }

const MenuItem MENU_ITEMS[] = {
    {"Култура", activeIndex, 0, PROFILE_COUNT - 1, 1, 0, "", PROFILE_NAMES, MenuAction::Saved},
    {"Нагоре: намали", profileGainUp, 0, 100, 1, 0, "об/°", nullptr, MenuAction::Saved},
    {"Надолу: увеличи", profileGainDown, 0, 100, 1, 0, "об/°", nullptr, MenuAction::Saved},
    {"Мъртва зона наклон", profileDeadband, 0, 100, 5, 1, "°", nullptr, MenuAction::Saved},
    {"Странично: намали", profileGainSide, 0, 100, 1, 0, "об/°", nullptr, MenuAction::Saved},
    {"Странично: праг", profileSideDeadband, 0, 150, 5, 1, "°", nullptr, MenuAction::Saved},
    {"Макс. корекция", profileMaxCorrection, 0, 500, 10, 0, "об", nullptr, MenuAction::Saved},
    {"Мин. обороти", profileMinRpm, 0, 2000, 10, 0, "об", nullptr, MenuAction::Saved},
    {"Макс. обороти", profileMaxRpm, 0, 2000, 10, 0, "об", nullptr, MenuAction::Saved},
    {"Култура: начални", nullptr, 0, 0, 0, 0, "", nullptr, MenuAction::ProfileReset},
    {"Връщане на базата", returnToBase, 0, 1, 1, 0, "", YES_NO, MenuAction::Saved},
    {"Яркост на дисплея", brightness, 10, 100, 10, 0, "%", nullptr, MenuAction::Saved},
    {"Толеранс", tolerance, 5, 200, 5, 0, "об", nullptr, MenuAction::Saved},
    {"Стъпка на базата", baseStep, 5, 200, 5, 0, "об", nullptr, MenuAction::Saved},
    {"Натискане", pressMs, 50, 1000, 10, 0, "ms", nullptr, MenuAction::Saved},
    {"Изчакване", settleMs, 300, 10000, 100, 0, "ms", nullptr, MenuAction::Saved},
    {"Филтър наклон", filterTenths, 0, 100, 1, 1, "s", nullptr, MenuAction::Saved},
    {"Импулси/оборот", pulsesPerRev, 1, 100, 1, 0, "", nullptr, MenuAction::Saved},
    {"Калибр. импулси", nullptr, 0, 0, 0, 0, "", nullptr, MenuAction::CalibratePulses},
    {"Ос напред", forwardAxis, 0, AXIS_COUNT - 1, 1, 0, "", AXIS_NAMES, MenuAction::AxisChanged},
    {"Нула (равно място)", nullptr, 0, 0, 0, 0, "", nullptr, MenuAction::ZeroLevel},
    {"Нула с обръщане", nullptr, 0, 0, 0, 0, "", nullptr, MenuAction::CalibrateFirst},
    {"Фабрични настройки", nullptr, 0, 0, 0, 0, "", nullptr, MenuAction::FactoryReset},
    {"Изход", nullptr, 0, 0, 0, 0, "", nullptr, MenuAction::Exit},
};

constexpr int ITEM_COUNT = sizeof(MENU_ITEMS) / sizeof(MENU_ITEMS[0]);

}  // namespace

void Menu::open() {
  open_ = true;
  editing_ = false;
  selected_ = 0;
  resultIndex_ = -1;
  resetStages();
  dirty_ = true;
}

void Menu::close() {
  open_ = false;
  editing_ = false;
  resetStages();
}

int Menu::itemCount() const {
  return ITEM_COUNT;
}

void Menu::resetStages() {
  calibrationStage_ = 0;
  resetConfirm_ = false;
  profileResetConfirm_ = false;
  dirty_ = true;
}

void Menu::showResult(const char* text) {
  resultIndex_ = selected_;
  resultText_ = text;
  dirty_ = true;
}

bool Menu::takeDirty() {
  const bool wasDirty = dirty_;
  dirty_ = false;
  return wasDirty;
}

const char* Menu::label(int index) const {
  const MenuItem& item = MENU_ITEMS[index];
  if (item.action == MenuAction::CalibrateFirst && calibrationStage_ == 1) {
    return "Обърни 180 и натисни";
  }
  if (item.action == MenuAction::FactoryReset && resetConfirm_) {
    return "Натисни пак за нулиране";
  }
  if (item.action == MenuAction::ProfileReset && profileResetConfirm_) {
    return "Натисни пак за култура";
  }
  return item.label;
}

void Menu::formatValue(int index, char* buffer, size_t length) const {
  const MenuItem& item = MENU_ITEMS[index];
  if (index == resultIndex_) {
    snprintf(buffer, length, "%s", resultText_);
    return;
  }
  if (item.value == nullptr) {
    if (item.action == MenuAction::ProfileReset) {
      snprintf(buffer, length, "%s", activeProfileName());
    } else {
      snprintf(buffer, length, "%s", "");
    }
    return;
  }

  const int32_t value = *item.value();
  if (item.choices != nullptr) {
    const int32_t choice = std::clamp<int32_t>(value, item.minValue, item.maxValue);
    snprintf(buffer, length, "%s", item.choices[choice]);
  } else if (item.decimals == 1) {
    if (item.unit[0] == '\xC2' && item.unit[1] == '\xB0') {       // градуси: "±1.0°"
      snprintf(buffer, length, "±%.1f%s", value / 10.0, item.unit);
    } else {
      snprintf(buffer, length, "%.1f %s", value / 10.0, item.unit);
    }
  } else {
    snprintf(buffer, length, "%ld %s", static_cast<long>(value), item.unit);
  }
}

MenuAction Menu::handle(int encoderDelta, bool click, bool longPress) {
  if (!open_) {
    return MenuAction::None;
  }

  const MenuItem& item = MENU_ITEMS[selected_];

  if (editing_) {
    if (encoderDelta != 0) {
      int32_t* value = item.value();
      const int32_t next = *value + encoderDelta * item.step;
      *value = std::clamp<int32_t>(next, item.minValue, item.maxValue);
      dirty_ = true;
    }
    if (click || longPress) {
      editing_ = false;
      dirty_ = true;
      return item.action;  // Saved или AxisChanged
    }
    return MenuAction::None;
  }

  if (longPress) {
    return MenuAction::Exit;
  }

  if (encoderDelta != 0) {
    selected_ = std::clamp(selected_ + encoderDelta, 0, ITEM_COUNT - 1);
    resultIndex_ = -1;
    resetStages();
  }

  if (!click) {
    return MenuAction::None;
  }

  resultIndex_ = -1;
  dirty_ = true;

  if (item.value != nullptr) {
    editing_ = true;
    return MenuAction::None;
  }

  switch (item.action) {
    case MenuAction::CalibrateFirst:
      if (calibrationStage_ == 0) {
        calibrationStage_ = 1;
        return MenuAction::CalibrateFirst;
      }
      calibrationStage_ = 0;
      return MenuAction::CalibrateSecond;

    case MenuAction::FactoryReset:
      if (!resetConfirm_) {
        resetConfirm_ = true;
        return MenuAction::None;
      }
      resetConfirm_ = false;
      return MenuAction::FactoryReset;

    case MenuAction::ProfileReset:
      if (!profileResetConfirm_) {
        profileResetConfirm_ = true;
        return MenuAction::None;
      }
      profileResetConfirm_ = false;
      return MenuAction::ProfileReset;

    default:
      return item.action;
  }
}
