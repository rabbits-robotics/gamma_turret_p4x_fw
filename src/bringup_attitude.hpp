// 立ち上げ確認アプリの、姿勢の推定の確認。通常のファームウェアと同じ ImuTask を動かして、値を出す
#ifndef GAMMA_TURRET_P4X_FW__BRINGUP_ATTITUDE_HPP_
#define GAMMA_TURRET_P4X_FW__BRINGUP_ATTITUDE_HPP_

#ifdef GAMMA_BRINGUP_TEST

#include <driver/i2c_master.h>

namespace bringup
{

// ImuTask を seconds 秒動かし、100 ms ごとに姿勢と角速度を 1 行ずつ、終わったら集計を、標準出力に出す。
// time_constant_s は、加速度へ引き寄せる時定数 [s]。0 は引き寄せをしない。負なら robot::IMU_TIME_CONSTANT_S。
// キーが押されたら、そこでやめる。on_key を渡すと、押されたキーをまず on_key に渡し、真が返ったキーではやめない
void RunAttitude(
  i2c_master_bus_handle_t bus, int seconds, float time_constant_s, bool (* on_key)(char key) = nullptr);

}  // namespace bringup

#endif  // GAMMA_BRINGUP_TEST

#endif  // GAMMA_TURRET_P4X_FW__BRINGUP_ATTITUDE_HPP_
