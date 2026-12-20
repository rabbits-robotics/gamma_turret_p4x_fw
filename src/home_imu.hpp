#ifndef GAMMA_TURRET_P4X_FW__HOME_IMU_HPP_
#define GAMMA_TURRET_P4X_FW__HOME_IMU_HPP_

#include "home_data.hpp"
#include "imu_state.hpp"

// IMU の状態を、ホームに出す値（姿勢の 4 つ）に入れる。無効のときは、角度を 0 にする。ほかの値には触らない
void FillAttitude(const ImuState & imu, HomeData & out);

#endif  // GAMMA_TURRET_P4X_FW__HOME_IMU_HPP_
