#include "ui_port.hpp"

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <esp_lvgl_port.h>

namespace
{

constexpr const char * TAG = "ui_port";

// esp_lvgl_port が作るタスクの名前。スタックの空きを読むのに使う
constexpr const char * LVGL_TASK_NAME = "taskLVGL";

// 出荷時ファームウェアと同じ値
constexpr int LVGL_TASK_MAX_SLEEP_MS = 500;
constexpr int LVGL_TIMER_PERIOD_MS = 5;

}  // namespace

esp_err_t UiPort::Start(const UiPortConfig & config, const std::function<void()> & build)
{
  if (started_) {
    return ESP_ERR_INVALID_STATE;
  }
  if (config.panel == nullptr) {
    return ESP_ERR_INVALID_ARG;
  }

  lvgl_port_cfg_t port_config = {};
  port_config.task_priority = config.task_priority;
  port_config.task_stack = static_cast<int>(config.task_stack);
  port_config.task_affinity = config.task_core;
  port_config.task_max_sleep_ms = LVGL_TASK_MAX_SLEEP_MS;
  port_config.task_stack_caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_DEFAULT;
  port_config.timer_period_ms = LVGL_TIMER_PERIOD_MS;
  esp_err_t err = lvgl_port_init(&port_config);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "lvgl_port_init failed (%s)", esp_err_to_name(err));
    return err;
  }

  // 画面を登録してから最初の画面を作るまで、排他を取ったままにする（LVGL が空の画面を描かないように）
  if (!lvgl_port_lock(0)) {
    lvgl_port_deinit();
    return ESP_ERR_TIMEOUT;
  }

  // 描画のバッファは、画面 1 枚ぶんを 2 枚、PSRAM に置く。回転は、ソフトウェアで行う
  lvgl_port_display_cfg_t display_config = {};
  display_config.panel_handle = config.panel;
  display_config.buffer_size = static_cast<uint32_t>(config.h_res) * config.v_res;
  display_config.double_buffer = true;
  display_config.hres = config.h_res;
  display_config.vres = config.v_res;
  display_config.color_format = LV_COLOR_FORMAT_RGB565;
  display_config.flags.buff_dma = 1;
  display_config.flags.buff_spiram = 1;
  display_config.flags.sw_rotate = 1;
  lvgl_port_display_dsi_cfg_t dsi_config = {};
  dsi_config.flags.avoid_tearing = 0;
  display_ = lvgl_port_add_disp_dsi(&display_config, &dsi_config);
  if (display_ == nullptr) {
    ESP_LOGE(TAG, "add display failed");
    lvgl_port_unlock();
    lvgl_port_deinit();
    return ESP_FAIL;
  }
  lv_display_set_rotation(display_, LV_DISPLAY_ROTATION_180);

  // タッチ。登録できなくても、画面は出す
  if (config.touch != nullptr) {
    lvgl_port_touch_cfg_t touch_config = {};
    touch_config.disp = display_;
    touch_config.handle = config.touch;
    touch_config.scale.x = 1.0f;
    touch_config.scale.y = 1.0f;
    indev_ = lvgl_port_add_touch(&touch_config);
    if (indev_ == nullptr) {
      ESP_LOGW(TAG, "add touch failed. continue without touch");
    }
  }

  if (build) {
    build();
  }
  lvgl_port_unlock();
  started_ = true;
  ESP_LOGI(TAG, "started (touch %d)", indev_ != nullptr ? 1 : 0);
  return ESP_OK;
}

bool UiPort::Lock(uint32_t timeout_ms)
{
  return started_ && lvgl_port_lock(timeout_ms);
}

void UiPort::Unlock()
{
  lvgl_port_unlock();
}

bool UiPort::started() const
{
  return started_;
}

bool UiPort::touch() const
{
  return indev_ != nullptr;
}

uint32_t UiPort::stack_free_bytes() const
{
  if (!started_) {
    return 0;
  }
  const TaskHandle_t task = xTaskGetHandle(LVGL_TASK_NAME);
  return task != nullptr ? static_cast<uint32_t>(uxTaskGetStackHighWaterMark(task)) : 0;
}
