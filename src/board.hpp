// ベース基板の側のピン。CoreP4X の中のピンと I2C アドレスは、rabcl_m5 の corep4x/pins.hpp にある
#ifndef GAMMA_TURRET_P4X_FW__BOARD_HPP_
#define GAMMA_TURRET_P4X_FW__BOARD_HPP_

#include <driver/gpio.h>

namespace board
{

// M5-Bus の 21 番（G39）。ベース基板では装填サーボの TX。立ち上げ確認アプリで起動の目印に使う
constexpr gpio_num_t MARKER_PIN = GPIO_NUM_39;

}  // namespace board

#endif  // GAMMA_TURRET_P4X_FW__BOARD_HPP_
