#include "demo_home.hpp"

#include <cmath>
#include <cstddef>

#include <gtest/gtest.h>

#include "home_data.hpp"

namespace
{

const MotorView & At(const HomeData & data, Motor motor)
{
  return data.motors[static_cast<size_t>(motor)];
}

}  // namespace

TEST(HomeData, Defaults)
{
  // 初期値は、全部「データなし」
  HomeData data;
  for (const MotorView & motor : data.motors) {
    EXPECT_EQ(motor.state, PartState::NONE);
  }
  EXPECT_FALSE(data.attitude_valid);
  EXPECT_FALSE(data.neck_valid);
  EXPECT_FALSE(data.pc_link);
  EXPECT_FALSE(data.mode_valid);
  EXPECT_EQ(data.load, LoadState::NONE);
  EXPECT_STREQ(data.alert, "");
  EXPECT_EQ(MOTOR_VIEW_COUNT, 11u);
}

TEST(DemoHome, Values)
{
  HomeData data;
  FillDemoHome(0, data);
  EXPECT_EQ(At(data, Motor::W_FL).state, PartState::OK);
  EXPECT_EQ(At(data, Motor::W_FL).temp_c, 36);
  EXPECT_FLOAT_EQ(At(data, Motor::W_FL).load, 0.10f);
  EXPECT_EQ(At(data, Motor::W_FR).temp_c, 35);
  EXPECT_FLOAT_EQ(At(data, Motor::W_FR).load, 0.12f);
  EXPECT_EQ(At(data, Motor::L_FL).temp_c, 43);
  EXPECT_FLOAT_EQ(At(data, Motor::L_FL).load, 1.0f);
  EXPECT_EQ(At(data, Motor::L_FR).temp_c, 44);
  EXPECT_FLOAT_EQ(At(data, Motor::L_FR).load, 1.1f);
  EXPECT_EQ(At(data, Motor::YAW).temp_c, 41);
  EXPECT_FLOAT_EQ(At(data, Motor::YAW).load, 0.60f);
  EXPECT_EQ(At(data, Motor::PITCH).temp_c, 38);
  EXPECT_FLOAT_EQ(At(data, Motor::PITCH).load, 0.09f);
  EXPECT_EQ(At(data, Motor::LOAD).temp_c, 33);
  EXPECT_FLOAT_EQ(At(data, Motor::LOAD).load, 12.0f);
  EXPECT_EQ(At(data, Motor::L_BL).state, PartState::ERROR);
  EXPECT_EQ(At(data, Motor::W_BL).state, PartState::WARN);
  EXPECT_EQ(At(data, Motor::W_BL).temp_c, 62);
  EXPECT_FLOAT_EQ(At(data, Motor::W_BL).load, 0.48f);
  EXPECT_EQ(At(data, Motor::L_BR).temp_c, 45);
  EXPECT_FLOAT_EQ(At(data, Motor::L_BR).load, 1.2f);
  EXPECT_EQ(At(data, Motor::W_BR).temp_c, 35);
  EXPECT_FLOAT_EQ(At(data, Motor::W_BR).load, 0.11f);

  EXPECT_TRUE(data.pc_link);
  EXPECT_STREQ(data.alert, "L-BL NO FEEDBACK");
  EXPECT_TRUE(data.attitude_valid);
  EXPECT_FLOAT_EQ(data.roll_deg, 0.0f);
  EXPECT_FLOAT_EQ(data.pitch_deg, 0.0f);
  EXPECT_FLOAT_EQ(data.yaw_deg, 12.0f);
  EXPECT_TRUE(data.neck_valid);
  EXPECT_FLOAT_EQ(data.neck_yaw_rad, 0.5f);
  EXPECT_TRUE(data.mode_valid);
  EXPECT_EQ(data.load, LoadState::READY);
  EXPECT_FALSE(data.fire);
  EXPECT_FALSE(data.run);
  EXPECT_FALSE(data.spin);
}

TEST(DemoHome, Motion)
{
  HomeData data;
  FillDemoHome(1800, data);
  EXPECT_NEAR(data.neck_yaw_rad, 0.5f + 0.9f * std::sin(1.0f), 1e-4f);
  EXPECT_NEAR(data.roll_deg, 6.0f * std::sin(1800.0f / 1700.0f), 1e-4f);
  EXPECT_NEAR(data.pitch_deg, 3.0f * std::sin(1800.0f / 2300.0f), 1e-4f);
  EXPECT_NEAR(data.yaw_deg, 12.0f + 28.0f * std::sin(1800.0f / 2900.0f), 1e-4f);
}

TEST(DemoHome, Phases)
{
  HomeData data;
  FillDemoHome(2400, data);
  EXPECT_EQ(data.load, LoadState::FEED);
  EXPECT_TRUE(data.fire);
  EXPECT_TRUE(data.run);
  EXPECT_FALSE(data.spin);

  FillDemoHome(4800, data);
  EXPECT_EQ(data.load, LoadState::READY);
  EXPECT_FALSE(data.fire);
  EXPECT_TRUE(data.run);
  EXPECT_TRUE(data.spin);

  FillDemoHome(7200, data);
  EXPECT_EQ(data.load, LoadState::JAM);
  EXPECT_FALSE(data.fire);
  EXPECT_FALSE(data.run);
  EXPECT_FALSE(data.spin);

  // 4 つの段を回ったら、最初に戻る
  FillDemoHome(9600, data);
  EXPECT_EQ(data.load, LoadState::READY);
  EXPECT_FALSE(data.run);
}
