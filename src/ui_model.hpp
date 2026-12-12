// ホームのモデルを画面に描く段
//
// 形を決める段（robot_view）が返す列を、自前の描画（robot_raster）で画像のバッファ（PSRAM、RGB565）に描いて、
// LVGL には絵として渡す。チップからの引き出し線も、同じバッファに描く。車輪の名札の字だけは、LVGL で上に描く。
// 絵は不透明で、地の色と格子も、このバッファに描く（LVGL の三角形と線で描くと遅かったので、こうした）。
// 描き直すのは、首の角度が 0.5° 以上変わったときと、部品の状態が変わったときだけ。
// ここの関数は、LVGL の排他を取った中（または LVGL のタスクの中）から呼ぶこと。
#ifndef GAMMA_TURRET_P4X_FW__UI_MODEL_HPP_
#define GAMMA_TURRET_P4X_FW__UI_MODEL_HPP_

#include <cstddef>
#include <cstdint>

#include <lvgl.h>

#include "home_data.hpp"
#include "robot_view.hpp"

// 引き出し線の始まり（チップの横）
struct ModelLeader
{
  Motor motor;
  int32_t x;
  int32_t y;
  bool to_right;   // チップから右へ出る（左の列のチップ）
};

// leaders は、部品より長く生きていること。parent は、画面（位置が画面の左上と同じもの）であること。
// バッファを確保できなければ、モデルは出ない（ほかの部品は出る）
lv_obj_t * CreateModel(
  lv_obj_t * parent, int32_t x, int32_t y, int32_t w, int32_t h, const ModelLeader * leaders, size_t leader_count);

// 値を渡す。描き直しが要るときだけ、形を作り直して、描き直しを頼む
void SetModel(lv_obj_t * model, const robot_view::Input & input);

// モデルの描き直し 1 回（形を作り直して、バッファに描く）の時間 [ms] の最大。読むと 0 に戻る
uint32_t TakeModelDrawMsMax(lv_obj_t * model);

#endif  // GAMMA_TURRET_P4X_FW__UI_MODEL_HPP_
