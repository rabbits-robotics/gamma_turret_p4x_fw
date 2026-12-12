#ifndef GAMMA_TURRET_P4X_FW__HOME_DATA_HPP_
#define GAMMA_TURRET_P4X_FW__HOME_DATA_HPP_

#include <cstddef>
#include <cstdint>
#include <cstdio>

// ホームに出す値。制御の側が埋めて、画面が読む。

enum class PartState : uint8_t {NONE, OK, WARN, ERROR};   // NONE = データなし
enum class LoadState : uint8_t {NONE, READY, FEED, REVERSE, RECOVER, JAM};

// 並びは、ホームのチップの順
enum class Motor : uint8_t
{
  W_FL,
  W_FR,
  L_FL,
  L_FR,
  YAW,
  LOAD,
  PITCH,
  L_BL,
  L_BR,
  W_BL,
  W_BR,
  COUNT
};

constexpr size_t MOTOR_VIEW_COUNT = static_cast<size_t>(Motor::COUNT);

struct MotorView
{
  PartState state = PartState::NONE;
  int16_t temp_c = 0;
  float load = 0.0f;       // トルク [Nm]。YAW は電流 [A]、LOAD は負荷 [%]
};

struct HomeData
{
  MotorView motors[MOTOR_VIEW_COUNT];
  bool attitude_valid = false;
  float roll_deg = 0.0f;       // REP-103 の符号
  float pitch_deg = 0.0f;
  float yaw_deg = 0.0f;
  bool neck_valid = false;
  float neck_yaw_rad = 0.0f;   // 胴体に対する頭の向き。左回りが正
  bool pc_link = false;
  LoadState load = LoadState::NONE;
  bool mode_valid = false;     // 偽なら、fire / run / spin を出さない
  bool fire = false;
  bool run = false;            // 偽で WALK
  bool spin = false;
  char alert[32] = "";         // 空なら、エラーの帯を出さない
};

// エラーの帯が空のときだけ、text を入れる（制御が出したエラーを優先する）。入れたら true。長ければ切る
inline bool SetAlertIfEmpty(HomeData & data, const char * text)
{
  if (text == nullptr || data.alert[0] != '\0') {
    return false;
  }
  snprintf(data.alert, sizeof(data.alert), "%s", text);
  return true;
}

#endif  // GAMMA_TURRET_P4X_FW__HOME_DATA_HPP_
