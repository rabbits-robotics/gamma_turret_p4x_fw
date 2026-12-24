#include "ui.hpp"

#include <esp_log.h>
#include <esp_timer.h>

#include "ui_dialog.hpp"
#include "ui_home.hpp"
#include "ui_maint.hpp"
#include "ui_theme.hpp"

namespace
{

constexpr const char * TAG = "ui";
constexpr const char * SAVE_FAILED_ALERT = "SETTINGS NOT SAVED";   // 保存に失敗したとき、ホームのエラーの帯に出す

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
      [this]() {return Save();},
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
  status.touch = display_ui_.touch();
  status.failed = failed_;
  status.screen = screen_;
  status.fps = fps_;
  status.draw_ms_max = draw_ms_max_.exchange(0);
  status.render_ms_max = render_ms_max_.exchange(0);
  status.stack_free_bytes = started_ ? display_ui_.stack_free_bytes() : 0;
  return status;
}

void Ui::TaskEntry(void * arg)
{
  static_cast<Ui *>(arg)->Run();
  vTaskDelete(nullptr);
}

void Ui::Run()
{
  // 保存してあった音量を渡す。画面を待つ前に済ませる（設定は、Start の前に読んである）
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
  rabcl_m5::corep4x::DisplayUiConfig display_ui_config;
  display_ui_config.panel = panel;
  display_ui_config.touch = touch_.handle();
  display_ui_config.h_res = config_.touch.x_max;
  display_ui_config.v_res = config_.touch.y_max;
  const esp_err_t err = display_ui_.Start(display_ui_config, [this]() {Build();});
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
  CreateHome(home_screen_, config_.logo_argb8888, [this]() {Send(UiEvent::MENU);});

  // 整備のページは、別の画面に作っておいて、入るときに切り替える
  maint_screen_ = lv_obj_create(nullptr);
  ui_theme::SetupScreen(maint_screen_);
  MaintCallbacks callbacks;
  callbacks.on_tab = [this](Screen tab) {
      Send(tab == Screen::TUNE ? UiEvent::TAB_TUNE : tab == Screen::PC ? UiEvent::TAB_PC : UiEvent::TAB_SETUP);
    };
  callbacks.on_step = [this](SettingId id, int direction) {OnStep(id, direction);};
  callbacks.on_defaults = [this]() {OnDefaults();};
  callbacks.on_home = [this]() {Send(UiEvent::HOME);};
  CreateMaint(maint_screen_, callbacks);

  Send(UiEvent::BOOT_DONE);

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
  flow_.Tick(now_ms);   // MENU の確認の時間切れ
  Sync();

  // 整備の間は、ホームが出ていないので、値を読まない
  if (!flow_.maintenance()) {
    home_data_ = HomeData{};
    if (config_.read_home) {
      config_.read_home(home_data_);
    }
    // 保存に失敗したままなら、エラーの帯で知らせる（制御が出したエラーがあれば、そちらを出す）
    if (save_failed_) {
      SetAlertIfEmpty(home_data_, SAVE_FAILED_ALERT);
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

// HOME の確認の YES で呼ばれる。保存できなかった値は、画面の上に残り、次の YES でもう一度書く
bool Ui::Save()
{
  save_failed_ = !settings_.Save();
  if (save_failed_) {
    ESP_LOGW(TAG, "settings were not saved. the changed values stay on the screen and are tried again at the next save");
  }
  return !save_failed_;
}

// 画面の出来事を、ページの移り変わりに渡して、画面を合わせる
void Ui::Send(UiEvent event)
{
  flow_.Handle(event, lv_tick_get());
  Sync();
}

// 出ている画面を、ページの移り変わり（flow_）に合わせる
void Ui::Sync()
{
  const Screen screen = flow_.screen();
  if (screen == shown_) {
    return;
  }
  shown_ = screen;
  screen_ = screen;
  switch (screen) {
    case Screen::BOOT:
      break;
    case Screen::HOME:
      CloseConfirm();
      if (lv_screen_active() != home_screen_) {
        lv_screen_load(home_screen_);
      }
      break;
    case Screen::MENU_CONFIRM:
      ShowConfirm(
        "MENU", "MOTORS WILL BE", "TURNED OFF.", nullptr, 0, [this]() {Send(UiEvent::YES);},
        [this]() {Send(UiEvent::NO);});
      break;
    case Screen::SETUP:
    case Screen::TUNE:
    case Screen::PC:
      CloseConfirm();
      RefreshMaint();
      if (lv_screen_active() != maint_screen_) {
        lv_screen_load(maint_screen_);
      }
      break;
    case Screen::HOME_CONFIRM: {
        // 変えた値を並べる。YES で保存される
        char lines[SETTING_CHANGE_ROWS][SETTING_CHANGE_TEXT];
        const char * line_ptrs[SETTING_CHANGE_ROWS];
        const size_t count = FormatSettingChanges(settings_, lines);
        for (size_t i = 0; i < count; ++i) {
          line_ptrs[i] = lines[i];
        }
        ShowConfirm(
          "HOME", "MOTORS WILL BE", "TURNED ON.", line_ptrs, count, [this]() {Send(UiEvent::YES);},
          [this]() {Send(UiEvent::NO);});
        break;
      }
  }
}

// 整備のページの値を、いまの設定で描き直す
void Ui::RefreshMaint()
{
  SetupInfo info;
  if (config_.read_info) {
    config_.read_info(info);
  }
  ShowMaintTab(flow_.tab(), settings_, info, home_data_.pc_link);
}

void Ui::OnStep(SettingId id, int direction)
{
  if (!settings_.Step(id, direction)) {
    return;   // 範囲の端。音も鳴らさない
  }
  // 音量と明るさは、その場で効かせる（音量は、効果音の前に変えて、新しい大きさで鳴らす）
  if (id == SettingId::VOLUME && config_.set_volume) {
    config_.set_volume(static_cast<int>(settings_.edit_raw(id)));
  } else if (id == SettingId::BRIGHTNESS && config_.set_backlight) {
    config_.set_backlight(static_cast<uint8_t>(settings_.edit_raw(id)));
  }
  flow_.Handle(UiEvent::VALUE_STEP, lv_tick_get());
  RefreshMaint();
}

void Ui::OnDefaults()
{
  settings_.ResetTuneToDefaults();
  flow_.Handle(UiEvent::VALUE_STEP, lv_tick_get());
  RefreshMaint();
}
