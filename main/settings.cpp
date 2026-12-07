#include "settings.h"

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

namespace {
constexpr int32_t SETTINGS_VERSION = 2;
constexpr const char* NVS_NAMESPACE = "fanctl";
constexpr const char* NVS_KEY = "cfg";
constexpr const char* TAG = "settings";
}  // namespace

Settings settings;

// Началните стойности са ПРЕДПОЛОЖЕНИЯ - настройват се на място от менюто.
void settingsDefaults(Settings& target) {
  target.version = SETTINGS_VERSION;
  target.gainUpRpmPerDeg = 15;
  target.gainDownRpmPerDeg = 15;
  target.angleDeadbandTenths = 10;  // 1.0 градус
  target.maxCorrectionRpm = 150;
  target.minRpm = 300;
  target.maxRpm = 1300;
  target.rpmToleranceRpm = 20;
  target.baseStepRpm = 10;
  target.pressMs = 150;
  target.settleMs = 2000;
  target.filterTenthsS = 20;  // 2.0 s
  target.forwardAxis = AXIS_POS_X;
  target.pitchZeroHundredths = 0;
  target.baseRpm = 800;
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
