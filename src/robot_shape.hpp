#ifndef GAMMA_TURRET_P4X_FW__ROBOT_SHAPE_HPP_
#define GAMMA_TURRET_P4X_FW__ROBOT_SHAPE_HPP_

#include <cstddef>
#include <cstdint>

// ホームに出すモデルの形の表。寸法は、絵の中の値（ほぼ mm）。
// 座標は (a, b, z)。胴体と頭は a = x（前）、b = y（左）。脚とヒットパネルは a = ρ（半径方向）、b = τ（接線方向）。

namespace robot_shape
{

constexpr float PITCH_AXIS_Z = 145.0f;   // Pitch 軸の高さ

enum class Kind : uint8_t
{
  PRISM_Z,   // 多角柱 / 多角錐台。軸は z。c0 / c1 は中心の a / b
  PRISM_A,   // 軸は a。c0 / c1 は中心の b / z
  PRISM_B,   // 軸は b。c0 / c1 は中心の a / z
  EXTRUDE    // 断面 (a, z) を b の向きに押し出す
};

enum class Role : uint8_t {BODY, PANEL, YAW, PITCH, LOAD, LEG, WHEEL};
enum class Paint : uint8_t {STATE, WHEEL, LAMP};

constexpr size_t PROFILE_MAX = 6;

struct Shape
{
  Kind kind;
  Role role;
  Paint paint;
  uint8_t count;       // 多角柱の角数 / 断面の点の数
  float r0;            // 多角柱: 軸の lo の側の半径
  float r1;            // 多角柱: 軸の hi の側の半径
  float lo;            // 多角柱: 軸の範囲 / 押し出し: b の範囲
  float hi;
  float c0;
  float c1;
  float start_deg;     // 多角柱: 最初の頂点の角度
  float profile[PROFILE_MAX][2];
};

constexpr Shape Prism(
  Kind kind, Role role, Paint paint, uint8_t sides, float r0, float r1, float lo, float hi,
  float c0, float c1, float start_deg = 0.0f)
{
  return Shape{kind, role, paint, sides, r0, r1, lo, hi, c0, c1, start_deg, {}};
}

constexpr Shape Extrude(
  Role role, Paint paint, float lo, float hi, uint8_t count,
  float a0, float z0, float a1, float z1, float a2, float z2, float a3, float z3,
  float a4 = 0.0f, float z4 = 0.0f, float a5 = 0.0f, float z5 = 0.0f)
{
  return Shape{
    Kind::EXTRUDE, role, paint, count, 0.0f, 0.0f, lo, hi, 0.0f, 0.0f, 0.0f,
    {{a0, z0}, {a1, z1}, {a2, z2}, {a3, z3}, {a4, z4}, {a5, z5}}};
}

constexpr Shape Box(Role role, float a0, float a1, float b0, float b1, float z0, float z1)
{
  return Extrude(role, Paint::STATE, b0, b1, 4, a0, z0, a1, z0, a1, z1, a0, z1);
}

// 胴体（足回りと一緒に回る）
constexpr Shape BODY[] = {
  Prism(Kind::PRISM_Z, Role::BODY, Paint::STATE, 8, 124.0f, 124.0f, 46.0f, 82.0f, 0.0f, 0.0f, 22.5f),
  Prism(Kind::PRISM_Z, Role::BODY, Paint::STATE, 8, 124.0f, 98.0f, 82.0f, 106.0f, 0.0f, 0.0f, 22.5f),
};

// 首の台（足回りと一緒に回る）
constexpr Shape YAW_BASE[] = {
  Prism(Kind::PRISM_Z, Role::YAW, Paint::STATE, 16, 42.0f, 36.0f, 106.0f, 122.0f, 0.0f, 0.0f),
};

// ヒットパネル 1 枚。方位 0°、90°、180°、270° に置く
constexpr float PANEL_AZIMUTH_DEG[] = {0.0f, 90.0f, 180.0f, 270.0f};
constexpr Shape PANEL[] = {
  Extrude(Role::PANEL, Paint::STATE, -45.0f, 45.0f, 4, 134.0f, 46.0f, 148.0f, 46.0f, 128.0f, 120.0f, 114.0f, 120.0f),
  Extrude(Role::PANEL, Paint::LAMP, -37.0f, 37.0f, 4, 147.0f, 53.7f, 148.9f, 54.2f, 132.9f, 113.4f, 131.0f, 112.9f),
};

// 脚 1 本と車輪。並びは FL、FR、BL、BR
constexpr float LEG_AZIMUTH_DEG[] = {45.0f, -45.0f, 135.0f, -135.0f};
constexpr float WHEEL_CENTER_RHO = 165.0f;
constexpr float WHEEL_CENTER_Z = 38.0f;
constexpr Shape LEG[] = {
  // 肩の装甲
  Extrude(
    Role::LEG, Paint::STATE, -26.0f, 26.0f, 6,
    84.0f, 60.0f, 84.0f, 98.0f, 96.0f, 108.0f, 124.0f, 104.0f, 130.0f, 84.0f, 120.0f, 60.0f),
  // 脚のモータ
  Prism(Kind::PRISM_B, Role::LEG, Paint::STATE, 12, 24.0f, 24.0f, -34.0f, 34.0f, 108.0f, 82.0f),
  // 上のリンク（2 本）
  Extrude(Role::LEG, Paint::STATE, 12.0f, 20.0f, 4, 112.0f, 98.0f, 118.0f, 88.0f, 150.0f, 66.0f, 146.0f, 76.0f),
  Extrude(Role::LEG, Paint::STATE, -20.0f, -12.0f, 4, 112.0f, 98.0f, 118.0f, 88.0f, 150.0f, 66.0f, 146.0f, 76.0f),
  // 下のリンク
  Extrude(Role::LEG, Paint::STATE, -5.0f, 5.0f, 4, 110.0f, 72.0f, 114.0f, 62.0f, 146.0f, 42.0f, 144.0f, 52.0f),
  // 車輪の受け
  Box(Role::LEG, 140.0f, 153.0f, -18.0f, 18.0f, 22.0f, 72.0f),
  // 車輪とハブ
  Prism(Kind::PRISM_A, Role::WHEEL, Paint::WHEEL, 16, 38.0f, 38.0f, 153.0f, 177.0f, 0.0f, WHEEL_CENTER_Z),
  Prism(Kind::PRISM_A, Role::WHEEL, Paint::WHEEL, 8, 17.0f, 13.0f, 177.0f, 184.0f, 0.0f, WHEEL_CENTER_Z),
};

// 頭（回さない）
constexpr float P = PITCH_AXIS_Z;
constexpr Shape HEAD[] = {
  // 首の柱
  Prism(Kind::PRISM_Z, Role::YAW, Paint::STATE, 8, 27.0f, 25.0f, 122.0f, P + 6.0f, 0.0f, 0.0f),
  // Pitch の側板（2 枚）
  Extrude(Role::PITCH, Paint::STATE, 29.0f, 35.0f, 4, -18.0f, P - 20.0f, 18.0f, P - 20.0f, 28.0f, P + 42.0f, -28.0f, P + 42.0f),
  Extrude(Role::PITCH, Paint::STATE, -35.0f, -29.0f, 4, -18.0f, P - 20.0f, 18.0f, P - 20.0f, 28.0f, P + 42.0f, -28.0f, P + 42.0f),
  // Pitch 軸（2 個）
  Prism(Kind::PRISM_B, Role::PITCH, Paint::STATE, 10, 11.0f, 11.0f, 35.0f, 40.0f, 0.0f, P),
  Prism(Kind::PRISM_B, Role::PITCH, Paint::STATE, 10, 11.0f, 11.0f, -40.0f, -35.0f, 0.0f, P),
  // 頭の箱
  Extrude(
    Role::PITCH, Paint::STATE, -35.0f, 35.0f, 5,
    -80.0f, P + 42.0f, -80.0f, P + 108.0f, 20.0f, P + 108.0f, 34.0f, P + 90.0f, 34.0f, P + 42.0f),
  // 鼻先
  Extrude(
    Role::PITCH, Paint::STATE, -35.0f, 35.0f, 6,
    34.0f, P + 42.0f, 34.0f, P + 90.0f, 70.0f, P + 88.0f, 78.0f, P + 78.0f, 78.0f, P + 48.0f, 60.0f, P + 42.0f),
  // 砲身、砲口
  Box(Role::PITCH, 78.0f, 112.0f, -9.0f, 9.0f, P + 54.0f, P + 72.0f),
  Box(Role::PITCH, 112.0f, 122.0f, -13.0f, 13.0f, P + 50.0f, P + 76.0f),
  // カメラとレンズ
  Box(Role::PITCH, 40.0f, 66.0f, -15.0f, 15.0f, P + 88.0f, P + 110.0f),
  Prism(Kind::PRISM_A, Role::PITCH, Paint::STATE, 8, 7.0f, 7.0f, 66.0f, 72.0f, 0.0f, P + 99.0f),
  // 後ろの基板まわり
  Box(Role::PITCH, -80.0f, -62.0f, -35.0f, 35.0f, P + 108.0f, P + 124.0f),
  // 弾倉（位置は仮）
  Prism(Kind::PRISM_Z, Role::LOAD, Paint::STATE, 12, 22.0f, 20.0f, P + 108.0f, P + 124.0f, -20.0f, 0.0f),
};

// 地面の輪の半径と、前を示す三角
constexpr float GROUND_RING[] = {130.0f, 215.0f};
constexpr float GROUND_RING_DASHED = 262.0f;
constexpr float ARROW_TIP = 290.0f;
constexpr float ARROW_BASE = 268.0f;
constexpr float ARROW_HALF_WIDTH = 10.0f;

// 引き出し線が指す点
constexpr float ANCHOR_WHEEL_RHO = 184.0f;
constexpr float ANCHOR_WHEEL_Z = 38.0f;
constexpr float ANCHOR_LEG_RHO = 108.0f;
constexpr float ANCHOR_LEG_Z = 106.0f;
constexpr float ANCHOR_YAW[3] = {0.0f, 38.0f, 114.0f};              // 胴体。足回りと一緒に回る
constexpr float ANCHOR_PITCH[3] = {30.0f, -35.0f, P + 70.0f};        // 頭
constexpr float ANCHOR_LOAD[3] = {-20.0f, -20.0f, P + 118.0f};       // 頭

}  // namespace robot_shape

#endif  // GAMMA_TURRET_P4X_FW__ROBOT_SHAPE_HPP_
