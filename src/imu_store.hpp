// IMU の状態の受け渡し。別のタスクから Set と Get を呼んでよい
#ifndef GAMMA_TURRET_P4X_FW__IMU_STORE_HPP_
#define GAMMA_TURRET_P4X_FW__IMU_STORE_HPP_

#include <freertos/FreeRTOS.h>

#include "imu_state.hpp"

class ImuStore
{
public:
  void Set(const ImuState & state)
  {
    taskENTER_CRITICAL(&lock_);
    state_ = state;
    taskEXIT_CRITICAL(&lock_);
  }

  ImuState Get() const
  {
    taskENTER_CRITICAL(&lock_);
    const ImuState copy = state_;
    taskEXIT_CRITICAL(&lock_);
    return copy;
  }

private:
  mutable portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
  ImuState state_;
};

#endif  // GAMMA_TURRET_P4X_FW__IMU_STORE_HPP_
