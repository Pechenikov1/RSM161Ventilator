#pragma once

#include <cstddef>
#include <cstdint>

enum class MenuAction : uint8_t {
  None,
  Saved,            // променена стойност -> запис
  AxisChanged,      // сменена ос -> нулата се изчиства
  ZeroLevel,        // нула на равно място
  CalibrateFirst,   // нула с обръщане: първо измерване
  CalibrateSecond,  // нула с обръщане: второ измерване
  CalibratePulses,  // импулси/оборот от реалните и зададените обороти
  ProfileReset,     // връща текущата култура към началните стойности
  FactoryReset,
  Exit,
};

using ValueGetter = int32_t* (*)();

struct MenuItem {
  const char* label;
  ValueGetter value;  // nullptr = действие; иначе връща адреса на стойността (за културата - в активния профил)
  int32_t minValue;
  int32_t maxValue;
  int32_t step;
  uint8_t decimals;
  const char* unit;
  const char* const* choices;  // текстове за избор от списък
  MenuAction action;
};

class Menu {
 public:
  void open();
  void close();
  bool isOpen() const { return open_; }

  MenuAction handle(int encoderDelta, bool click, bool longPress);

  int itemCount() const;
  int selected() const { return selected_; }
  bool editing() const { return editing_; }
  const char* label(int index) const;
  void formatValue(int index, char* buffer, size_t length) const;

  void showResult(const char* text);
  void resetStages();
  bool takeDirty();

 private:
  bool open_ = false;
  bool editing_ = false;
  bool dirty_ = true;
  int selected_ = 0;
  int calibrationStage_ = 0;
  bool resetConfirm_ = false;
  bool profileResetConfirm_ = false;
  int resultIndex_ = -1;
  const char* resultText_ = "";
};
