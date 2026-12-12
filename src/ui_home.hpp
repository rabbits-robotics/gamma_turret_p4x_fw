// ホーム（運転中に出しておく画面）
//
// 名札、上の札（PC LINK / LOAD / FIRE）、計器、モデル、モータごとのチップ、DRIVE、エラーの帯、MENU。
// 押せるのは MENU だけ。値は HomeData で受け取り、変わったところだけ描き直す。
// ここの関数は、LVGL の排他を取った中（または LVGL のタスクの中）から呼ぶこと。
#ifndef GAMMA_TURRET_P4X_FW__UI_HOME_HPP_
#define GAMMA_TURRET_P4X_FW__UI_HOME_HPP_

#include <cstdint>
#include <functional>

#include <lvgl.h>

#include "home_data.hpp"

// screen に、ホームの部品を作る。logo_argb8888 は 58 × 58（nullptr なら、ロゴを出さない）。
// on_menu は、MENU を押したときに呼ぶ。ホームは 1 つだけ作れる
void CreateHome(lv_obj_t * screen, const uint8_t * logo_argb8888, std::function<void()> on_menu);

// 値を渡す。変わったところだけ描き直す
void UpdateHome(const HomeData & data);

// モデルの描画 1 回の時間 [ms] の最大。読むと 0 に戻る
uint32_t TakeHomeDrawMsMax();

#endif  // GAMMA_TURRET_P4X_FW__UI_HOME_HPP_
