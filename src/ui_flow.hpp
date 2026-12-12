#ifndef GAMMA_TURRET_P4X_FW__UI_FLOW_HPP_
#define GAMMA_TURRET_P4X_FW__UI_FLOW_HPP_

#include <cstdint>
#include <functional>

// ページの移り変わり。ホーム（運転）と整備（SETUP / TUNE / PC）の間に確認を挟み、
// 口を呼ぶ順番と回数を決める。LVGL も ESP-IDF も知らない。

enum class Screen : uint8_t {BOOT, HOME, MENU_CONFIRM, SETUP, TUNE, PC, HOME_CONFIRM};

enum class UiEvent : uint8_t
{
  BOOT_DONE,    // ロゴを出し終えた
  MENU,         // ホームの MENU
  YES,          // 確認の YES
  NO,           // 確認の NO
  TAB_SETUP,
  TAB_TUNE,
  TAB_PC,
  HOME,         // 整備のページの HOME
  VALUE_STEP    // − / + で値が変わった
};

enum class UiSound : uint8_t {OPEN, CURSOR, DECIDE, CLOSE};

constexpr uint32_t MENU_CONFIRM_TIMEOUT_MS = 5000;

// 空の口は、呼ばない
struct UiFlowHooks
{
  std::function<void()> on_maintenance_enter;   // MENU の確認で YES
  std::function<bool()> save;                   // HOME の確認で YES。設定を保存する。false なら、決定の音を鳴らさない
  std::function<void()> on_maintenance_exit;    // save のあとに呼ぶ。保存に失敗しても呼ぶ
  std::function<void(UiSound)> play_sound;
};

class UiFlow
{
public:
  explicit UiFlow(const UiFlowHooks & hooks);

  Screen screen() const;
  Screen tab() const;           // 整備で出ているタブ（SETUP / TUNE / PC）。HOME の確認の後ろにも使う
  bool maintenance() const;     // SETUP / TUNE / PC / HOME の確認。モータを止めている間

  // その画面で意味のない出来事は、無視する
  void Handle(UiEvent event, uint32_t now_ms);

  // MENU の確認は、開いてから 5 秒で閉じる（ホームへ戻る）
  void Tick(uint32_t now_ms);

private:
  void Play(UiSound sound);
  void SelectTab(Screen tab);

  UiFlowHooks hooks_;
  Screen screen_ = Screen::BOOT;
  Screen tab_ = Screen::SETUP;
  uint32_t menu_opened_ms_ = 0;
};

#endif  // GAMMA_TURRET_P4X_FW__UI_FLOW_HPP_
