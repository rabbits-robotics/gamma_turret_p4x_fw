#ifndef GAMMA_TURRET_P4X_FW__DEMO_HOME_HPP_
#define GAMMA_TURRET_P4X_FW__DEMO_HOME_HPP_

#include <cstdint>

#include "home_data.hpp"

// ホームの見本の値（立ち上げ確認アプリ用）。t_ms は、見本を始めてからの時間
void FillDemoHome(uint32_t t_ms, HomeData & out);

#endif  // GAMMA_TURRET_P4X_FW__DEMO_HOME_HPP_
