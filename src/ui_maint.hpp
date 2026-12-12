// 整備のページ（SETUP / TUNE / PC）
//
// 上に「MOTOR OFF」の帯、その下にタブ、下の帯に HOME を置く。値は Settings から読んで出すだけで、
// 変えるのは口の先（ui.cpp）。TUNE の行は、Settings の表の、調整の項目から作る。
// ここの関数は、LVGL の排他を取った中（または LVGL のタスクの中）から呼ぶこと。
#ifndef GAMMA_TURRET_P4X_FW__UI_MAINT_HPP_
#define GAMMA_TURRET_P4X_FW__UI_MAINT_HPP_

#include <functional>

#include <lvgl.h>

#include "settings.hpp"
#include "ui.hpp"
#include "ui_flow.hpp"

// 空の口は、呼ばない
struct MaintCallbacks
{
  std::function<void(Screen tab)> on_tab;                      // タブを押した（SETUP / TUNE / PC）
  std::function<void(SettingId id, int direction)> on_step;    // − / + を押した。押し続けると繰り返す
  std::function<void()> on_defaults;                           // TUNE の DEFAULTS
  std::function<void()> on_home;                               // HOME
};

// parent（整備の画面）の上に、部品を作る。1 回だけ呼ぶ。戻り値は parent
lv_obj_t * CreateMaint(lv_obj_t * parent, const MaintCallbacks & callbacks);

// タブを切り替えて、値と色を描き直す。tab は SETUP / TUNE / PC
void ShowMaintTab(Screen tab, const Settings & settings, const SetupInfo & info, bool pc_link);

#endif  // GAMMA_TURRET_P4X_FW__UI_MAINT_HPP_
