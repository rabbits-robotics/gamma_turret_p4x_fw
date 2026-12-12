#include "ui.hpp"

#include <esp_log.h>
#include <esp_timer.h>

#include "ui_home.hpp"

namespace
{

constexpr const char * TAG = "ui";

constexpr uint32_t UI_TASK_STACK = 8192;
constexpr UBaseType_t UI_TASK_PRIORITY = 1;
constexpr uint32_t PERIODIC_MS = 100;       // ホームの値を読む間隔（1 秒に 10 回）
constexpr uint32_t FPS_WINDOW_MS = 1000;

void StoreMax(std::atomic<uint32_t> & target, uint32_t value)
{
  if (value > target.load()) {
    target.store(value);
  }
}

}  // namespace

Ui::Ui(const UiConfig & config, Settings & settings)
: config_(config),
  settings_(settings),
  flow_(UiFlowHooks{
      config.on_maintenance_enter,
      [&settings]() {return settings.Save();},
      config.on_maintenance_exit,
      config.play_sound}),
  touch_(config.touch)
{
}

esp_err_t Ui::Start()
{
  if (task_ != nullptr) {
    return ESP_ERR_INVALID_STATE;
  }
  if (xTaskCreate(TaskEntry, "ui", UI_TASK_STACK, this, UI_TASK_PRIORITY, &task_) != pdPASS) {
    task_ = nullptr;
    return ESP_ERR_NO_MEM;
  }
  return ESP_OK;
}

UiStatus Ui::status()
{
  UiStatus status = {};
  status.started = started_;
  status.touch = port_.touch();
  status.failed = failed_;
  status.fps = fps_;
  status.draw_ms_max = draw_ms_max_.exchange(0);
  status.render_ms_max = render_ms_max_.exchange(0);
  status.stack_free_bytes = started_ ? port_.stack_free_bytes() : 0;
  return status;
}

void Ui::TaskEntry(void * arg)
{
  static_cast<Ui *>(arg)->Run();
  vTaskDelete(nullptr);
}

void Ui::Run()
{
  // 設定を読んで、音量を渡す。画面を待つ前に済ませる
  settings_.Load();
  if (config_.set_volume) {
    config_.set_volume(static_cast<int>(settings_.applied_raw(SettingId::VOLUME)));
  }

  // 画面の初期化が終わるのを待って、パネルを受け取る
  int64_t shown_us = -1;
  esp_lcd_panel_handle_t panel = config_.take_panel ? config_.take_panel(shown_us) : nullptr;
  if (panel == nullptr) {
    ESP_LOGW(TAG, "no panel. the UI does not start");
    failed_ = true;
    return;
  }
  if (config_.set_backlight) {
    config_.set_backlight(static_cast<uint8_t>(settings_.applied_raw(SettingId::BRIGHTNESS)));
  }

  // タッチ。失敗したら、タッチなしで続ける（ホームは見られる。MENU は押せない）
  const esp_err_t touch_err = touch_.Init();
  if (touch_err != ESP_OK) {
    ESP_LOGW(TAG, "touch init failed (%s). continue without touch", esp_err_to_name(touch_err));
  }

  // ロゴが一瞬で消えないように、出してから決まった時間がたつまで待つ
  if (shown_us >= 0) {
    const int64_t shown_ms = (esp_timer_get_time() - shown_us) / 1000;
    if (shown_ms < static_cast<int64_t>(config_.logo_min_ms)) {
      vTaskDelay(pdMS_TO_TICKS(static_cast<uint32_t>(static_cast<int64_t>(config_.logo_min_ms) - shown_ms)));
    }
  }

  // LVGL を始めて、ホームを出す。ここから先は、LVGL のタスクの中で動く
  UiPortConfig port_config;
  port_config.panel = panel;
  port_config.touch = touch_.handle();
  port_config.h_res = config_.touch.x_max;
  port_config.v_res = config_.touch.y_max;
  const esp_err_t err = port_.Start(port_config, [this]() {Build();});
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "LVGL did not start (%s). the logo stays", esp_err_to_name(err));
    failed_ = true;
    return;
  }
  started_ = true;
  ESP_LOGI(TAG, "home is shown at %lld ms", static_cast<long long>(esp_timer_get_time() / 1000));
}

// LVGL の排他を取ったまま呼ばれる
void Ui::Build()
{
  home_screen_ = lv_screen_active();
  CreateHome(home_screen_, config_.logo_argb8888, [this]() {OnMenu();});
  flow_.Handle(UiEvent::BOOT_DONE, lv_tick_get());

  lv_display_t * display = lv_display_get_default();
  lv_display_add_event_cb(display, OnRenderStart, LV_EVENT_RENDER_START, this);
  lv_display_add_event_cb(display, OnRenderReady, LV_EVENT_RENDER_READY, this);
  fps_window_start_ms_ = lv_tick_get();
  lv_timer_create(OnPeriodic, PERIODIC_MS, this);
}

void Ui::OnPeriodic(lv_timer_t * timer)
{
  static_cast<Ui *>(lv_timer_get_user_data(timer))->Periodic();
}

void Ui::OnRenderStart(lv_event_t * event)
{
  static_cast<Ui *>(lv_event_get_user_data(event))->render_start_us_ = esp_timer_get_time();
}

void Ui::OnRenderReady(lv_event_t * event)
{
  Ui * self = static_cast<Ui *>(lv_event_get_user_data(event));
  ++self->frames_;
  StoreMax(self->render_ms_max_, static_cast<uint32_t>((esp_timer_get_time() - self->render_start_us_ + 500) / 1000));
}

void Ui::Periodic()
{
  const uint32_t now_ms = lv_tick_get();
  flow_.Tick(now_ms);

  // 整備の間は、ホームが出ていないので、値を読まない
  if (!flow_.maintenance()) {
    if (config_.read_home) {
      home_data_ = HomeData{};
      config_.read_home(home_data_);
    }
    UpdateHome(home_data_);
  }

  StoreMax(draw_ms_max_, TakeHomeDrawMsMax());
  if (now_ms - fps_window_start_ms_ >= FPS_WINDOW_MS) {
    fps_ = frames_ * 1000 / (now_ms - fps_window_start_ms_);
    frames_ = 0;
    fps_window_start_ms_ = now_ms;
  }
}

void Ui::OnMenu()
{
  // 確認と整備のページは、まだ無い。MENU を受けて、すぐ NO を返す
  const uint32_t now_ms = lv_tick_get();
  flow_.Handle(UiEvent::MENU, now_ms);
  ESP_LOGI(TAG, "MENU pressed (the maintenance pages are not built yet)");
  flow_.Handle(UiEvent::NO, now_ms);
}
