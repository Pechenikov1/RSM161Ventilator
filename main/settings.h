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
  int32_t gainUpRpmPerDeg;      // нагоре: с колко RPM се НАМАЛЯВА за 1 градус (0..100)
  int32_t gainDownRpmPerDeg;    // надолу: с колко RPM се УВЕЛИЧАВА за 1 градус (0..100)
  int32_t angleDeadbandTenths;  // мъртва зона: наклон в ±този диапазон се игнорира, 0.1 градуса
  int32_t gainSideRpmPerDeg;    // страничен наклон: с колко RPM се НАМАЛЯВА за 1 градус над прага
  int32_t sideDeadbandTenths;   // праг на страничния наклон, 0.1 градуса
  int32_t maxCorrectionRpm;     // максимална обща корекция спрямо базата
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
  int32_t pitchZeroHundredths;  // нула на тангажа, 0.01 градуса
  int32_t rollZeroHundredths;   // нула на крена, 0.01 градуса
  int32_t pulsesPerRev;         // импулси на оборот от индуктивния датчик
  int32_t returnToBase;         // 1 = при изключване на АВТОМАТИК върни на базовите обороти
  int32_t brightnessPct;        // подсветка на дисплея, %
};

extern Settings settings;

CropProfile& activeProfile();
const char* activeProfileName();
void profileDefaults(int index);   // връща една култура към началните ѝ стойности

void settingsDefaults(Settings& target);
void settingsLoad();
void settingsSave();
