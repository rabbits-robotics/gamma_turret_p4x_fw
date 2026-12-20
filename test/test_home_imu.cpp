#include "home_imu.hpp"

#include <gtest/gtest.h>

#include "home_data.hpp"
#include "imu_state.hpp"

TEST(FillAttitude, ValidConvertsToDegrees)
{
  ImuState imu;
  imu.valid = true;
  imu.attitude.yaw = 0.5f;
  imu.attitude.pitch = -0.25f;
  imu.attitude.roll = 0.1f;
  HomeData out;
  FillAttitude(imu, out);
  EXPECT_TRUE(out.attitude_valid);
  EXPECT_NEAR(out.yaw_deg, 28.648f, 0.001f);
  EXPECT_NEAR(out.pitch_deg, -14.324f, 0.001f);
  EXPECT_NEAR(out.roll_deg, 5.730f, 0.001f);
}

TEST(FillAttitude, InvalidClears)
{
  ImuState imu;
  imu.valid = false;
  imu.attitude.yaw = 0.5f;
  imu.attitude.pitch = -0.25f;
  imu.attitude.roll = 0.1f;
  HomeData out;
  out.attitude_valid = true;
  out.yaw_deg = 1.0f;
  out.pitch_deg = 2.0f;
  out.roll_deg = 3.0f;
  FillAttitude(imu, out);
  EXPECT_FALSE(out.attitude_valid);
  EXPECT_FLOAT_EQ(out.yaw_deg, 0.0f);
  EXPECT_FLOAT_EQ(out.pitch_deg, 0.0f);
  EXPECT_FLOAT_EQ(out.roll_deg, 0.0f);
}

TEST(FillAttitude, LeavesOtherFields)
{
  ImuState imu;
  imu.valid = true;
  HomeData out;
  out.pc_link = true;
  out.neck_valid = true;
  out.neck_yaw_rad = 0.7f;
  FillAttitude(imu, out);
  EXPECT_TRUE(out.pc_link);
  EXPECT_TRUE(out.neck_valid);
  EXPECT_FLOAT_EQ(out.neck_yaw_rad, 0.7f);
}
