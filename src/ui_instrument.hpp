// ホームの計器: 上に Yaw のテープ、下に水平儀
//
// 水平儀は、戦闘機の計器の見せ方。白い印（機体）は動かず、後ろの水平線が、傾きと逆に動く。
// ここの関数は、LVGL の排他を取った中（または LVGL のタスクの中）から呼ぶこと。
#ifndef GAMMA_TURRET_P4X_FW__UI_INSTRUMENT_HPP_
#define GAMMA_TURRET_P4X_FW__UI_INSTRUMENT_HPP_

#include <cstdint>

#include <lvgl.h>

lv_obj_t * CreateInstrument(lv_obj_t * parent, int32_t x, int32_t y, int32_t w, int32_t h);

// 姿勢を渡す（度。REP-103 の符号: Roll は右が下がると正、Pitch は前が下がると正、Yaw は左回りが正）。
// valid が偽なら、枠と NO DATA だけを出す。0.2° 以上変わったときだけ描き直す
void SetInstrument(lv_obj_t * instrument, bool valid, float roll_deg, float pitch_deg, float yaw_deg);

#endif  // GAMMA_TURRET_P4X_FW__UI_INSTRUMENT_HPP_
