#include "touch.hpp"

#include <esp_lcd_panel_io.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <esp_lcd_touch_cst3xx.h>

namespace
{

constexpr const char * TAG = "touch";

}  // namespace

Touch::Touch(const TouchConfig & config)
: config_(config)
{
}

esp_err_t Touch::Init()
{
  if (handle_ != nullptr) {
    return ESP_ERR_INVALID_STATE;
  }
  if (config_.bus == nullptr) {
    return ESP_ERR_INVALID_ARG;
  }

  // リセット。LOW にして待ち、離してから、IC が立ち上がるのを待つ
  if (config_.set_reset) {
    if (!config_.set_reset(true)) {
      ESP_LOGE(TAG, "assert reset failed");
      return ESP_FAIL;
    }
    vTaskDelay(pdMS_TO_TICKS(config_.reset_low_ms));
    if (!config_.set_reset(false)) {
      ESP_LOGE(TAG, "release reset failed");
      return ESP_FAIL;
    }
    vTaskDelay(pdMS_TO_TICKS(config_.reset_settle_ms));
  }

  // I2C の口。設定の値は、出荷時ファームウェアと同じ
  esp_lcd_panel_io_i2c_config_t io_config = {};
  io_config.dev_addr = config_.i2c_addr;
  io_config.control_phase_bytes = 1;
  io_config.dc_bit_offset = 0;
  io_config.lcd_cmd_bits = 8;
  io_config.lcd_param_bits = 8;
  io_config.flags.disable_control_phase = 1;
  io_config.scl_speed_hz = config_.i2c_hz;
  esp_err_t err = esp_lcd_new_panel_io_i2c(config_.bus, &io_config, &io_);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "create I2C IO failed (%s)", esp_err_to_name(err));
    io_ = nullptr;
    return err;
  }

  // リセットのピンは渡さない（リセットは上で掛けてある）
  esp_lcd_touch_config_t touch_config = {};
  touch_config.x_max = config_.x_max;
  touch_config.y_max = config_.y_max;
  touch_config.rst_gpio_num = GPIO_NUM_NC;
  touch_config.int_gpio_num = config_.int_pin;
  touch_config.levels.reset = 0;
  touch_config.levels.interrupt = 0;
  touch_config.flags.swap_xy = config_.swap_xy ? 1 : 0;
  touch_config.flags.mirror_x = config_.mirror_x ? 1 : 0;
  touch_config.flags.mirror_y = config_.mirror_y ? 1 : 0;
  // ドライバは、IC の設定を読めなければ失敗を返す（I2C に応答が無いときなど）
  err = esp_lcd_touch_new_i2c_cst3xx(io_, &touch_config, &handle_);
  if (err != ESP_OK || handle_ == nullptr) {
    ESP_LOGE(TAG, "create touch driver failed (%s)", esp_err_to_name(err));
    esp_lcd_panel_io_del(io_);
    io_ = nullptr;
    handle_ = nullptr;
    return err != ESP_OK ? err : ESP_FAIL;
  }
  ESP_LOGI(TAG, "ready");
  return ESP_OK;
}

esp_lcd_touch_handle_t Touch::handle() const
{
  return handle_;
}
