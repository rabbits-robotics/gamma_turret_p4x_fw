// 立ち上げ確認アプリの IMU（LSM6DS3TR-C）の読み出し
//
// I2C で 1 kHz で読めるか（周期のばらつき、取りこぼし）と、静止時のノイズを確かめるための最小の読み出し。
// 本番のドライバではない。
#ifndef GAMMA_TURRET_P4X_FW__BRINGUP_IMU_HPP_
#define GAMMA_TURRET_P4X_FW__BRINGUP_IMU_HPP_

#ifdef GAMMA_BRINGUP_TEST

#include <driver/i2c_master.h>

namespace bringup
{

// IMU を 1 kHz で seconds 秒読み、集計を標準出力に出す。キーが押されたら、そこまでの集計を出してやめる
void RunImuStats(i2c_master_bus_handle_t bus, int seconds);

// IMU を 1 kHz で seconds 秒読んでメモリにため、終わってから CSV を標準出力に出す
void RunImuRaw(i2c_master_bus_handle_t bus, int seconds);

}  // namespace bringup

#endif  // GAMMA_BRINGUP_TEST

#endif  // GAMMA_TURRET_P4X_FW__BRINGUP_IMU_HPP_
