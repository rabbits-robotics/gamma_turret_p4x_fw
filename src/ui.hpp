// 操作画面のタスク。起動の順番と、ページの移り変わり（ui_flow）と LVGL の画面をつなぐ
//
// Start() はタスクを作って、すぐ戻る。タスクの中で、設定を読み、画面の初期化を待ち、タッチと LVGL を始めて、
// ロゴを決まった時間だけ出してから、ホームを出す。そのあとは、LVGL のタスクの中で動く。
// 途中で失敗しても、止まらない（タッチが無ければタッチなしで続け、LVGL が始まらなければロゴのまま）。
// 制御とは、UiConfig の関数の口と HomeData でつなぐ。電源、音、基板のピンを知らない。
#ifndef GAMMA_TURRET_P4X_FW__UI_HPP_
#define GAMMA_TURRET_P4X_FW__UI_HPP_

#include <atomic>
#include <cstdint>
#include <functional>

#include <esp_err.h>
#include <esp_lcd_types.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <lvgl.h>
#include <rabcl_m5/corep4x/display_ui.hpp>
#include <rabcl_m5/corep4x/touch.hpp>

#include "home_data.hpp"
#include "settings.hpp"
#include "ui_flow.hpp"

enum class MicroSdState : uint8_t {OK, NONE, ERROR};

// SETUP の、見るだけの行
struct SetupInfo
{
  char version[17] = "";                       // ファームウェアの版。16 文字まで
  MicroSdState microsd = MicroSdState::NONE;
  bool sound_ok = false;
};

// 空の口は、呼ばない
struct UiConfig
{
  std::function<void(HomeData &)> read_home;        // ホームに出す値。1 秒に 10 回、LVGL のタスクから呼ぶ
  std::function<void()> on_maintenance_enter;       // MENU の確認で YES。モータを止める側が受ける
  std::function<void()> on_maintenance_exit;        // HOME の確認で YES。値を保存したあとに呼ぶ
  std::function<void(int percent)> set_volume;
  std::function<bool(uint8_t percent)> set_backlight;
  std::function<void(UiSound sound)> play_sound;
  std::function<void(SetupInfo &)> read_info;

  // 画面が使えるようになるまで待って、パネルを受け取る。失敗なら nullptr。
  // shown_us には、ロゴを出した時刻（esp_timer_get_time）を入れる
  std::function<esp_lcd_panel_handle_t(int64_t & shown_us)> take_panel;
  rabcl_m5::corep4x::TouchConfig touch;
  const uint8_t * logo_argb8888 = nullptr;   // 名札のロゴ。58 × 58
  uint32_t logo_min_ms = 1500;               // 起動のロゴを出しておく最短の時間
};

struct UiStatus
{
  bool started;              // LVGL が始まって、ホームが出た
  bool touch;                // タッチが使える
  bool failed;               // 画面を始められなかった（ロゴのまま、または画面なし）
  Screen screen;             // いま出ているページ
  uint32_t fps;              // 直近 1 秒に、画面を描いた回数
  uint32_t draw_ms_max;      // モデルの描画 1 回の時間の最大。読むと 0 に戻る
  uint32_t render_ms_max;    // 画面の描き直し 1 回の時間の最大。読むと 0 に戻る
  uint32_t stack_free_bytes; // LVGL のタスクのスタックの、最小の空き
};

// コンストラクタはハードを触らない。settings は、Ui より長く生きていること。
// settings は、Start の前に Load を済ませておく（Ui は読まない。制御が値を読む時点を、画面の都合で決めないため）
class Ui
{
public:
  Ui(const UiConfig & config, Settings & settings);

  // タスクを作って、すぐ戻る。作れなければ ESP_ERR_NO_MEM、2 回目は ESP_ERR_INVALID_STATE
  esp_err_t Start();

  // 別のタスクから呼んでよい
  UiStatus status();

private:
  static void TaskEntry(void * arg);
  static void OnPeriodic(lv_timer_t * timer);
  static void OnRenderStart(lv_event_t * event);
  static void OnRenderReady(lv_event_t * event);
  void Run();
  void Build();
  void Periodic();
  void Send(UiEvent event);
  void Sync();
  bool Save();
  void RefreshMaint();
  void OnStep(SettingId id, int direction);
  void OnDefaults();

  UiConfig config_;
  Settings & settings_;
  UiFlow flow_;
  rabcl_m5::corep4x::Touch touch_;
  rabcl_m5::corep4x::DisplayUi display_ui_;
  TaskHandle_t task_ = nullptr;

  // ここから下は、LVGL のタスクだけが触る
  lv_obj_t * home_screen_ = nullptr;
  lv_obj_t * maint_screen_ = nullptr;
  Screen shown_ = Screen::BOOT;   // 画面に出してあるページ
  HomeData home_data_;
  bool save_failed_ = false;      // 最後の保存に失敗した。次に保存できるまで、ホームのエラーの帯で知らせる
  uint32_t frames_ = 0;
  uint32_t fps_window_start_ms_ = 0;
  int64_t render_start_us_ = 0;

  std::atomic<bool> started_{false};
  std::atomic<bool> failed_{false};
  std::atomic<Screen> screen_{Screen::BOOT};
  std::atomic<uint32_t> fps_{0};
  std::atomic<uint32_t> draw_ms_max_{0};
  std::atomic<uint32_t> render_ms_max_{0};
};

#endif  // GAMMA_TURRET_P4X_FW__UI_HPP_
