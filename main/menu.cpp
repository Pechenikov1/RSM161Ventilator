#include "menu.h"

#include <algorithm>
#include <cstdio>

#include "settings.h"

namespace {

const char* const AXIS_NAMES[AXIS_COUNT] = {"+X", "-X", "+Y", "-Y"};

const MenuItem MENU_ITEMS[] = {
    {"Нагоре: намали", &settings.gainUpRpmPerDeg, 0, 100, 1, 0, "об/гр", nullptr, MenuAction::Saved},
    {"Надолу: увеличи", &settings.gainDownRpmPerDeg, 0, 100, 1, 0, "об/гр", nullptr, MenuAction::Saved},
    {"Мъртва зона", &settings.angleDeadbandTenths, 0, 50, 1, 1, "гр", nullptr, MenuAction::Saved},
    {"Макс. корекция", &settings.maxCorrectionRpm, 0, 500, 10, 0, "об", nullptr, MenuAction::Saved},
    {"Мин. обороти", &settings.minRpm, 0, 2000, 10, 0, "об", nullptr, MenuAction::Saved},
    {"Макс. обороти", &settings.maxRpm, 0, 2000, 10, 0, "об", nullptr, MenuAction::Saved},
    {"Толеранс", &settings.rpmToleranceRpm, 5, 200, 5, 0, "об", nullptr, MenuAction::Saved},
    {"Стъпка на базата", &settings.baseStepRpm, 5, 200, 5, 0, "об", nullptr, MenuAction::Saved},
    {"Натискане", &settings.pressMs, 50, 1000, 10, 0, "ms", nullptr, MenuAction::Saved},
    {"Изчакване", &settings.settleMs, 300, 10000, 100, 0, "ms", nullptr, MenuAction::Saved},
    {"Филтър наклон", &settings.filterTenthsS, 0, 100, 1, 1, "s", nullptr, MenuAction::Saved},
    {"Ос напред", &settings.forwardAxis, 0, AXIS_COUNT - 1, 1, 0, "", AXIS_NAMES, MenuAction::AxisChanged},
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
  return item.label;
}

void Menu::formatValue(int index, char* buffer, size_t length) const {
  const MenuItem& item = MENU_ITEMS[index];
  if (index == resultIndex_) {
    snprintf(buffer, length, "%s", resultText_);
    return;
  }
  if (item.value == nullptr) {
    snprintf(buffer, length, "%s", "");
    return;
  }

  const int32_t value = *item.value;
  if (item.choices != nullptr) {
    const int32_t choice = std::clamp<int32_t>(value, item.minValue, item.maxValue);
    snprintf(buffer, length, "%s", item.choices[choice]);
  } else if (item.decimals == 1) {
    snprintf(buffer, length, "%.1f %s", value / 10.0, item.unit);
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
      const int32_t next = *item.value + encoderDelta * item.step;
      *item.value = std::clamp<int32_t>(next, item.minValue, item.maxValue);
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

    default:
      return item.action;
  }
}
