// IMU の状態。IMU を読むタスクが書き、制御と画面が読む。
// 姿勢は REP-103（yaw 左が正、pitch 前が下がると正、roll 右が下がると正）。IMU が付いているリンクの向き
#ifndef GAMMA_TURRET_P4X_FW__IMU_STATE_HPP_
#define GAMMA_TURRET_P4X_FW__IMU_STATE_HPP_

#include <cstdint>

#include <rabcl/controller/body_attitude.hpp>

struct ImuState
{
  rabcl::Attitude attitude = {0.0f, 0.0f, 0.0f};  // [rad] 地面に対する向き。Yaw は、推定を始めた時点が 0
  float gyro[3] = {0.0f, 0.0f, 0.0f};             // [rad/s] 機体の軸 x, y, z
  bool valid = false;                             // センサが生きていて値が使えるか
  int64_t time_us = 0;                            // 計測時刻（esp_timer_get_time）
  float neck_yaw = 0.0f;                          // 計測時の首 Yaw の関節角 [rad]
  float neck_pitch = 0.0f;                        // 計測時の首 Pitch の関節角 [rad]
};

#endif  // GAMMA_TURRET_P4X_FW__IMU_STATE_HPP_
