#include "home_imu.hpp"

namespace
{

constexpr float RAD_TO_DEG = 180.0f / 3.14159265358979323846f;

}  // namespace

void FillAttitude(const ImuState & imu, HomeData & out)
{
  out.attitude_valid = imu.valid;
  out.roll_deg = imu.valid ? imu.attitude.roll * RAD_TO_DEG : 0.0f;
  out.pitch_deg = imu.valid ? imu.attitude.pitch * RAD_TO_DEG : 0.0f;
  out.yaw_deg = imu.valid ? imu.attitude.yaw * RAD_TO_DEG : 0.0f;
}
