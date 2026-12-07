#pragma once

#include <cstdint>

// Коя ос на BNO085 сочи напред по посоката на движение (сензорът е хоризонтално)
enum ForwardAxis : int32_t {
  AXIS_POS_X = 0,
  AXIS_NEG_X,
  AXIS_POS_Y,
  AXIS_NEG_Y,
  AXIS_COUNT
};

constexpr int PROFILE_COUNT = 6;
extern const char* const PROFILE_NAMES[PROFILE_COUNT];

// Настройки, които зависят от културата
struct CropProfile {
  int32_t baseRpm;              // обороти на равно място (последна стойност за тази култура)
  int32_t minRpm;               // долна граница на целта
  int32_t maxRpm;               // горна граница на целта
  int32_t gainUpRpmPerDeg;      // с колко RPM се намалява за 1 градус нагоре
  int32_t gainDownRpmPerDeg;    // с колко RPM се увеличава за 1 градус надолу
  int32_t angleDeadbandTenths;  // мъртва зона на наклона, 0.1 градуса
  int32_t maxCorrectionRpm;     // максимална корекция спрямо базата
};

struct Settings {
  int32_t version;
  int32_t activeProfile;        // индекс в profiles / PROFILE_NAMES
  CropProfile profiles[PROFILE_COUNT];
  // Общи за машината
  int32_t rpmToleranceRpm;      // допустимо отклонение (~ половин стъпка на бутона)
  int32_t baseStepRpm;          // стъпка на базата с енкодера и бутоните +/-
  int32_t pressMs;              // продължителност на натискането
  int32_t settleMs;             // изчакване след автоматично натискане
  int32_t filterTenthsS;        // времеконстанта на филтъра за наклона, 0.1 s
  int32_t forwardAxis;          // ForwardAxis
  int32_t pitchZeroHundredths;  // нула на наклона, 0.01 градуса
};

extern Settings settings;

CropProfile& activeProfile();
const char* activeProfileName();
void profileDefaults(int index);   // връща една култура към началните ѝ стойности

void settingsDefaults(Settings& target);
void settingsLoad();
void settingsSave();
