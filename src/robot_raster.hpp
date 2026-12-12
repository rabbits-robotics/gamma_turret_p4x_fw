// ホームのモデルを画面に描く段（自前の描画）
//
// 形を決める段（robot_view）が返す列を、RGB565 の画像のバッファに描く。LVGL も ESP-IDF も知らない。
// LVGL の三角形と線で描くと、面と線の 1 個ごとの手間が大きくて遅い（約 2,000 個で 130 ms）ので、
// モデルだけはここで描いて、LVGL には絵として渡す。
// 位置は、どれも画面の上の位置。整数の位置が、画素の中心。バッファの外は描かない。
#ifndef GAMMA_TURRET_P4X_FW__ROBOT_RASTER_HPP_
#define GAMMA_TURRET_P4X_FW__ROBOT_RASTER_HPP_

#include <cstdint>

#include "robot_view.hpp"
#include "ui_colors.hpp"

namespace robot_raster
{

constexpr float DASH_ON_PX = 4.0f;    // 破線の、描く長さ
constexpr float DASH_OFF_PX = 3.0f;   // 破線の、空ける長さ

struct Canvas
{
  uint16_t * pixels;   // RGB565。左上から、行ごとに width 個
  int32_t width;
  int32_t height;
  int32_t origin_x;    // バッファの左上の、画面の上での位置
  int32_t origin_y;
};

// 形のほかに決める色
struct SceneLook
{
  robot_view::Rgba ground;   // 地面の輪と十字
  robot_view::Rgba arrow;    // 前を示す三角
};

// 下の桁を切り捨てる（LVGL と同じ）
uint16_t ToRgb565(const ui_colors::Rgb & color);

// 全体を地の色で塗って、格子を引く。格子は、画面の上で grid_step の倍数の位置（0 には引かない）。
// grid_step が 0 以下なら、格子を引かない
void Clear(const Canvas & canvas, const ui_colors::Rgb & background, const ui_colors::Rgb & grid, int32_t grid_step);

// 凸の多角形を塗る。中心が中に入る画素を塗る。点の向きは、どちらでもよい
void FillPolygon(const Canvas & canvas, const robot_view::Point * pts, int count, const robot_view::Rgba & color);

// 太さ 1 の線。画素の間を通るところは、両側の画素に分けて描く。
// dashed なら、a から数えて DASH_ON_PX 描いて DASH_OFF_PX 空ける
void DrawLine(
  const Canvas & canvas, const robot_view::Point & a, const robot_view::Point & b, const robot_view::Rgba & color,
  bool dashed);

// 四角を塗る。両端を含む
void FillRect(const Canvas & canvas, int32_t x1, int32_t y1, int32_t x2, int32_t y2, const robot_view::Rgba & color);

// 地面、前を示す三角、面（列の順に、塗ってから輪郭）の順に描く
void DrawScene(const Canvas & canvas, const robot_view::Scene & scene, const SceneLook & look);

}  // namespace robot_raster

#endif  // GAMMA_TURRET_P4X_FW__ROBOT_RASTER_HPP_
