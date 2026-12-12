#ifndef GAMMA_TURRET_P4X_FW__ROBOT_VIEW_HPP_
#define GAMMA_TURRET_P4X_FW__ROBOT_VIEW_HPP_

#include <cstdint>
#include <vector>

#include "home_data.hpp"

// ホームのモデルの形を決める段。足回りを回し、画面に投影し、裏の面を捨て、描く順に並べる。
// LVGL も ESP-IDF も知らない。画面に描く段は、ここが返す列をそのまま描く。

namespace robot_view
{

constexpr uint8_t PART_BODY = 0xFE;    // 胴体。状態を持たない
constexpr uint8_t PART_PANEL = 0xFD;   // ヒットパネル。状態を持たない
// それ以外の part は、Motor の値

constexpr uint8_t POLYGON_MAX_POINTS = 16;

struct Point
{
  float x;
  float y;
};

struct Rgba
{
  uint8_t r;
  uint8_t g;
  uint8_t b;
  uint8_t a;
};

struct Polygon
{
  Point pts[POLYGON_MAX_POINTS];
  uint8_t count;
  uint8_t part;
  Rgba fill;
  Rgba line;      // a は、奥ほど小さい
  bool dashed;    // 異常の部品
  float depth;    // 奥行きの平均。大きいほど遠い
};

struct Segment
{
  Point a;
  Point b;
  bool dashed;
};

struct Label
{
  Point center;
  const char * text;
  bool front;        // 前輪（白の地）か、後輪（黒の地）か
  PartState state;   // その車輪の状態
};

struct Input
{
  bool neck_valid = false;   // 偽なら、足回りを回さず、前を示す三角を出さない
  float neck_yaw_rad = 0.0f;
  PartState states[MOTOR_VIEW_COUNT] = {};
};

struct Scene
{
  std::vector<Polygon> polygons;       // 描く順
  std::vector<Segment> ground;         // 地面の輪と十字
  bool arrow = false;                  // 前を示す三角を描くか
  Point arrow_pts[3] = {};             // [0] が先
  Point anchors[MOTOR_VIEW_COUNT] = {};   // 引き出し線が指す点
  Label labels[4] = {};                // FL、FR、BL、BR
};

// 絵の中の点（x 前、y 左、z 上）を、画面の位置にする
Point Project(float x, float y, float z);

// out の中身は、毎回作り直す（vector は使い回すので、続けて呼んでも確保が増えない）
void Build(const Input & in, Scene & out);

// 首の角度が数でない（NaN、無限大）ときは、「首の角度なし」に直して返す。
// 数でない値を覚えると、前の値との差が取れず、モデルを描き直せなくなる
Input Sanitize(const Input & in);

}  // namespace robot_view

#endif  // GAMMA_TURRET_P4X_FW__ROBOT_VIEW_HPP_
