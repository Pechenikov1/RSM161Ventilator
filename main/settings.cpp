#include "settings.h"

#include <algorithm>

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

namespace {
constexpr int32_t SETTINGS_VERSION = 5;
constexpr const char* NVS_NAMESPACE = "fanctl";
constexpr const char* NVS_KEY = "cfg";
constexpr const char* TAG = "settings";

// Начални стойности по култури - ОРИЕНТИРОВЪЧНИ, настройват се на място.
// {база, мин, макс, нагоре, надолу, мъртва зона 0.1гр, странично, праг страничен 0.1гр, макс. корекция}
constexpr CropProfile DEFAULT_PROFILES[PROFILE_COUNT] = {
    {900, 500, 1200, 15, 15, 10, 10, 30, 150},   // Пшеница
    {850, 500, 1150, 15, 15, 10, 10, 30, 150},   // Ечемик
    {750, 400, 1050, 12, 12, 10, 8, 30, 120},    // Слънчоглед
    {1000, 600, 1250, 15, 15, 10, 10, 30, 150},  // Царевица
    {600, 350, 900, 10, 10, 10, 8, 30, 100},     // Рапица
    {850, 500, 1100, 12, 12, 10, 8, 30, 120},    // Соя
};
}  // namespace

const char* const PROFILE_NAMES[PROFILE_COUNT] = {
    "Пшеница", "Ечемик", "Слънчоглед", "Царевица", "Рапица", "Соя",
};

Settings settings;

CropProfile& activeProfile() {
  settings.activeProfile = std::clamp<int32_t>(settings.activeProfile, 0, PROFILE_COUNT - 1);
  return settings.profiles[settings.activeProfile];
}

const char* activeProfileName() {
  return PROFILE_NAMES[std::clamp<int32_t>(settings.activeProfile, 0, PROFILE_COUNT - 1)];
}

void profileDefaults(int index) {
  if (index >= 0 && index < PROFILE_COUNT) {
    settings.profiles[index] = DEFAULT_PROFILES[index];
  }
}

void settingsDefaults(Settings& target) {
  target.version = SETTINGS_VERSION;
  target.activeProfile = 0;
  for (int i = 0; i < PROFILE_COUNT; ++i) {
    target.profiles[i] = DEFAULT_PROFILES[i];
  }
  target.rpmToleranceRpm = 20;
  target.baseStepRpm = 10;
  target.pressMs = 150;
  target.settleMs = 2000;
  target.filterTenthsS = 20;  // 2.0 s
  target.forwardAxis = AXIS_POS_X;
  target.pitchZeroHundredths = 0;
  target.rollZeroHundredths = 0;
  target.pulsesPerRev = 1;
  target.returnToBase = 1;
  target.brightnessPct = 100;
}

void settingsLoad() {
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    err = nvs_flash_init();
  }

  bool loaded = false;
  nvs_handle_t handle;
  if (err == ESP_OK && nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle) == ESP_OK) {
    Settings stored;
    size_t length = sizeof(stored);
    if (nvs_get_blob(handle, NVS_KEY, &stored, &length) == ESP_OK &&
        length == sizeof(stored) && stored.version == SETTINGS_VERSION) {
      settings = stored;
      loaded = true;
    }
    nvs_close(handle);
  }

  if (!loaded) {
    settingsDefaults(settings);
    ESP_LOGI(TAG, "Фабрични настройки");
  }
  activeProfile();  // проверява индекса
  settings.pulsesPerRev = std::clamp<int32_t>(settings.pulsesPerRev, 1, 100);
  settings.brightnessPct = std::clamp<int32_t>(settings.brightnessPct, 10, 100);
}

void settingsSave() {
  nvs_handle_t handle;
  if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) {
    ESP_LOGE(TAG, "nvs_open failed");
    return;
  }
  nvs_set_blob(handle, NVS_KEY, &settings, sizeof(settings));
  nvs_commit(handle);
  nvs_close(handle);
}
