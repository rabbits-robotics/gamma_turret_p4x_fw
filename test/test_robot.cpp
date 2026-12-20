#include "robot.hpp"

#include <gtest/gtest.h>

TEST(Robot, ImuAxisMapIsValid)
{
  EXPECT_TRUE(robot::IMU_AXIS_MAP.IsValid());
}

// 機体に付ける向きに立てると、センサの X 軸が鉛直で、加速度が −1 g と出る。機体の上は、センサの −X
TEST(Robot, ImuAxisMapUpIsSensorMinusX)
{
  const float sensor[3] = {-1.0f, 0.0f, 0.0f};
  float body[3] = {};
  robot::IMU_AXIS_MAP.Apply(sensor, body);
  EXPECT_FLOAT_EQ(body[0], 0.0f);
  EXPECT_FLOAT_EQ(body[1], 0.0f);
  EXPECT_FLOAT_EQ(body[2], 1.0f);
}

TEST(Robot, ImuTimeConstantIsPositive)
{
  EXPECT_GT(robot::IMU_TIME_CONSTANT_S, 0.0f);
}
