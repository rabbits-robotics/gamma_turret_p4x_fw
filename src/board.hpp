// M5Stack CoreP4X のピンと I2C アドレス
// 出どころは CoreP4X の回路図と、出荷時ファームウェア（M5CoreP4X-UserDemo）のピン定義
#ifndef GAMMA_TURRET_P4X_FW__BOARD_HPP_
#define GAMMA_TURRET_P4X_FW__BOARD_HPP_

#include <cstdint>

#include <driver/gpio.h>
#include <driver/i2c_types.h>

#include <M5IOE1.h>

namespace board
{

// 本体の I2C。電源 IC、IO エキスパンダ、IMU、タッチ、RTC、音の IC が同じ線につながっている
constexpr i2c_port_num_t I2C_PORT = I2C_NUM_0;
constexpr gpio_num_t I2C_SDA_PIN = GPIO_NUM_11;
constexpr gpio_num_t I2C_SCL_PIN = GPIO_NUM_9;

// 電源 IC（M5PM1）
constexpr uint8_t PM1_I2C_ADDR = 0x6E;
constexpr uint32_t PM1_I2C_HZ = 100000;

// IO エキスパンダ（M5IOE1）。0xFF はライブラリの自動検出（0x4F、0x6F、0x70〜0x76、0x50 の順に試す）
constexpr uint8_t IOE1_I2C_ADDR = 0xFF;
constexpr uint32_t IOE1_I2C_HZ = 400000;

// IMU（LSM6DS3TR-C）
constexpr uint8_t IMU_I2C_ADDR = 0x6A;
constexpr uint32_t IMU_I2C_HZ = 400000;

// 周辺回路の 3.3V（L3B）のスイッチ。M5-Bus の 3.3V（12 番）はここを通る
constexpr uint8_t IOE1_L3B_EN_PIN = M5IOE1_PIN_12;

// M5-Bus の 21 番（G39）。ベース基板では装填サーボの TX。立ち上げ確認アプリで起動の目印に使う
constexpr gpio_num_t MARKER_PIN = GPIO_NUM_39;

}  // namespace board

#endif  // GAMMA_TURRET_P4X_FW__BOARD_HPP_
