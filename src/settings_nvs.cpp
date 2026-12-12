#include "settings_nvs.hpp"

#include <string>

#include <esp_err.h>
#include <esp_log.h>
#include <nvs.h>
#include <nvs_flash.h>

namespace
{

constexpr const char * TAG = "settings_nvs";

// NVS を使えるようにする。済んでいれば、何もしない
bool InitNvs()
{
  static bool ready = false;
  if (ready) {
    return true;
  }
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    // 領域がいっぱいか、形式が古い。消して作り直す（保存してあった値は、既定に戻る）
    ESP_LOGW(TAG, "NVS is erased (%s)", esp_err_to_name(err));
    err = nvs_flash_erase();
    if (err == ESP_OK) {
      err = nvs_flash_init();
    }
  }
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "nvs_flash_init: %s", esp_err_to_name(err));
    return false;
  }
  ready = true;
  return true;
}

}  // namespace

SettingsStore MakeNvsSettingsStore(const char * name_space)
{
  const std::string space = name_space != nullptr ? name_space : "";
  SettingsStore store;
  store.read = [space](const char * key, int32_t & raw) {
      if (!InitNvs()) {
        return false;
      }
      nvs_handle_t handle = 0;
      // 1 回も書いていなければ、名前空間が無い（ESP_ERR_NVS_NOT_FOUND）。鍵が無いのと同じに扱う
      if (nvs_open(space.c_str(), NVS_READONLY, &handle) != ESP_OK) {
        return false;
      }
      int32_t value = 0;
      const esp_err_t err = nvs_get_i32(handle, key, &value);
      nvs_close(handle);
      if (err != ESP_OK) {
        return false;
      }
      raw = value;
      return true;
    };
  store.write = [space](const char * key, int32_t raw) {
      if (!InitNvs()) {
        return false;
      }
      nvs_handle_t handle = 0;
      esp_err_t err = nvs_open(space.c_str(), NVS_READWRITE, &handle);
      if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs_open: %s", esp_err_to_name(err));
        return false;
      }
      err = nvs_set_i32(handle, key, raw);
      if (err == ESP_OK) {
        err = nvs_commit(handle);
      }
      nvs_close(handle);
      if (err != ESP_OK) {
        ESP_LOGW(TAG, "write %s: %s", key, esp_err_to_name(err));
        return false;
      }
      return true;
    };
  return store;
}
