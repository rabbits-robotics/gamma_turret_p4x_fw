#include "demo_home.hpp"

#include <cmath>
#include <cstdio>

namespace
{

constexpr uint32_t PHASE_MS = 2400;   // 札を切り替える間隔

void Set(HomeData & data, Motor motor, PartState state, int16_t temp_c, float load)
{
  MotorView & view = data.motors[static_cast<size_t>(motor)];
  view.state = state;
  view.temp_c = temp_c;
  view.load = load;
}

}  // namespace

void FillDemoHome(uint32_t t_ms, HomeData & out)
{
  out = HomeData{};
  const float t = static_cast<float>(t_ms);

  Set(out, Motor::W_FL, PartState::OK, 36, 0.10f);
  Set(out, Motor::W_FR, PartState::OK, 35, 0.12f);
  Set(out, Motor::L_FL, PartState::OK, 43, 1.0f);
  Set(out, Motor::L_FR, PartState::OK, 44, 1.1f);
  Set(out, Motor::YAW, PartState::OK, 41, 0.60f);
  Set(out, Motor::PITCH, PartState::OK, 38, 0.09f);
  Set(out, Motor::LOAD, PartState::OK, 33, 12.0f);
  Set(out, Motor::L_BL, PartState::ERROR, 0, 0.0f);
  Set(out, Motor::W_BL, PartState::WARN, 62, 0.48f);
  Set(out, Motor::L_BR, PartState::OK, 45, 1.2f);
  Set(out, Motor::W_BR, PartState::OK, 35, 0.11f);

  out.attitude_valid = true;
  out.roll_deg = 6.0f * std::sin(t / 1700.0f);
  out.pitch_deg = 3.0f * std::sin(t / 2300.0f);
  out.yaw_deg = 12.0f + 28.0f * std::sin(t / 2900.0f);
  out.neck_valid = true;
  out.neck_yaw_rad = 0.5f + 0.9f * std::sin(t / 1800.0f);
  out.pc_link = true;

  // 4 つの段を回す: RDY / WALK → FEED / FIRE / RUN → RDY / RUN / SPIN → JAM / WALK
  const uint32_t phase = (t_ms / PHASE_MS) % 4;
  out.mode_valid = true;
  out.load = phase == 1 ? LoadState::FEED : (phase == 3 ? LoadState::JAM : LoadState::READY);
  out.fire = phase == 1;
  out.run = phase == 1 || phase == 2;
  out.spin = phase == 2;

  snprintf(out.alert, sizeof(out.alert), "L-BL NO FEEDBACK");
}
