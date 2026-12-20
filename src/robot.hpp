// 機体への付け方と、機体での調整で決まる値
#ifndef GAMMA_TURRET_P4X_FW__ROBOT_HPP_
#define GAMMA_TURRET_P4X_FW__ROBOT_HPP_

#include <rabcl/utils/axis_map.hpp>

namespace robot
{

// IMU の軸の対応。機体の軸（x 前、y 左、z 上）[i] = sign[i] * センサの軸[index[i]]
// 分かっているのは、機体に付ける向きに立てると、センサの X 軸が鉛直で下を向くこと（上 ＝ センサの −X）。
// 前と左は仮の値（液晶の面が向いている側を「後ろ」とした）。機体に載せたあと、測り直して確定する
constexpr rabcl::AxisMap IMU_AXIS_MAP = {{2, 1, 0}, {1.0f, 1.0f, -1.0f}};
static_assert(IMU_AXIS_MAP.IsValid(), "IMU_AXIS_MAP must be a proper rotation (right-handed)");

// 加速度から分かる傾きへ引き寄せる時定数 [s]。ジャイロのバイアスを引かない間は、長くすると傾きのずれが増える
constexpr float IMU_TIME_CONSTANT_S = 0.5f;

}  // namespace robot

#endif  // GAMMA_TURRET_P4X_FW__ROBOT_HPP_
