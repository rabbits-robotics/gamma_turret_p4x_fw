// 画面の見た目の共通部品: 色、フォント、角を切った枠、札、ボタン
//
// ここの関数は、LVGL の排他を取った中（または LVGL のタスクの中）から呼ぶこと。
#ifndef GAMMA_TURRET_P4X_FW__UI_THEME_HPP_
#define GAMMA_TURRET_P4X_FW__UI_THEME_HPP_

#include <cstdint>

#include <lvgl.h>

#include "home_data.hpp"
#include "ui_colors.hpp"

namespace ui_theme
{

lv_color_t ToColor(const ui_colors::Rgb & rgb);
lv_color_t Background();
lv_color_t Main();
lv_color_t Dim();
lv_color_t Warn();
lv_color_t Error();
lv_color_t White();
lv_color_t StateColor(PartState state);   // NONE は暗、OK は主、WARN は警告、ERROR は異常
ui_colors::Rgb StateRgb(PartState state);   // 同じ色を、LVGL を知らない描画に渡す形で

// フォント（Montserrat）。設計の 11 / 13 / 14 / 17 / 21 / 27 px に近い大きさ
const lv_font_t * FontTiny();    // 10
const lv_font_t * FontSmall();   // 12
const lv_font_t * FontBody();    // 14
const lv_font_t * FontMid();     // 16
const lv_font_t * FontLarge();   // 20
const lv_font_t * FontHuge();    // 26

// 画面の地。色を塗り、24 px の薄い格子を描く
void SetupScreen(lv_obj_t * screen);

// 見た目を何も持たない入れ物。押せない、送れない
lv_obj_t * CreatePlain(lv_obj_t * parent, int32_t x, int32_t y, int32_t w, int32_t h);
lv_obj_t * CreateLabel(lv_obj_t * parent, const lv_font_t * font, lv_color_t color, const char * text);

// 角を切った枠（左上と右下を斜めに切る）
struct FrameLook
{
  lv_color_t line;
  lv_opa_t line_opa;
  lv_color_t fill;
  lv_opa_t fill_opa;
};
lv_obj_t * CreateFrame(lv_obj_t * parent, int32_t x, int32_t y, int32_t w, int32_t h, int32_t cut);
void SetFrameLook(lv_obj_t * frame, const FrameLook & look);
// 枠だけを、描画の出来事の中から描く
void DrawCutFrame(lv_layer_t * layer, const lv_area_t & area, int32_t cut, const FrameLook & look);

// 描く範囲を、いまの範囲と area の重なりに絞る。重なりが無ければ false（範囲は変えない）。
// 描き終えたら、戻り値の前の範囲（saved）を layer->_clip_area に戻す
bool NarrowClip(lv_layer_t * layer, const lv_area_t & area, lv_area_t & saved);

// 札（枠 + 真ん中の文字）
enum class TagLook : uint8_t {OFF, ON, WARN, ERROR};
lv_obj_t * CreateTag(lv_obj_t * parent, int32_t x, int32_t y, int32_t w, int32_t h, const lv_font_t * font);
void SetTag(lv_obj_t * tag, const char * text, TagLook look);

// ボタン（枠 + 真ん中の文字）。押している間は地が明るくなる。出来事は、呼ぶ側が lv_obj_add_event_cb で付ける
lv_obj_t * CreateButton(
  lv_obj_t * parent, int32_t x, int32_t y, int32_t w, int32_t h, const char * text, const lv_font_t * font,
  lv_color_t color);

// 警告の色の斜めの縞の帯（整備の帯、確認の題）。真ん中に文字を置く。文字の部品は、帯の最初の子
lv_obj_t * CreateStripeBand(
  lv_obj_t * parent, int32_t x, int32_t y, int32_t w, int32_t h, const char * text, const lv_font_t * font);

// 文字が同じなら、何もしない（同じ文字を入れ直して、描き直させない）
void SetLabelText(lv_obj_t * label, const char * text);

}  // namespace ui_theme

#endif  // GAMMA_TURRET_P4X_FW__UI_THEME_HPP_
