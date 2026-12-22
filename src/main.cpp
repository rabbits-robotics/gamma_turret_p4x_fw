// gamma_turret_p4x_fw: 通常のファームウェア
//
// いまは電源を初期化して、結果を 1 回ログに出し、IMU を読み始め、起動の音声を鳴らして、液晶にロゴと操作画面を出すだけ。
// 制御は、これから移す。それまで、ホームに出るのは IMU の姿勢だけで、ほかは「データが来ていない」見え方のまま。
// 立ち上げ確認アプリ（bringup_test.cpp）のときは、この app_main を外す。

#ifndef GAMMA_BRINGUP_TEST

#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <rabcl_esp32/sound_player.hpp>
#include <rabcl_m5/corep4x/board_power.hpp>
#include <rabcl_m5/corep4x/display.hpp>
#include <rabcl_m5/corep4x/pins.hpp>

#include "display_table.hpp"
#include "home_data.hpp"
#include "home_imu.hpp"
#include "imu_store.hpp"
#include "imu_task.hpp"
#include "robot.hpp"
#include "settings.hpp"
#include "settings_nvs.hpp"
#include "sound_table.hpp"
#include "ui.hpp"
#include "ui_table.hpp"

namespace
{

constexpr const char * TAG = "main";

}  // namespace

extern "C" void app_main(void)
{
  static rabcl_m5::corep4x::BoardPower power;
  const rabcl_m5::corep4x::BoardPowerReport report = power.Init();
  ESP_LOGI(TAG, "board power: i2c=%d ioe1=%d (attempts %lu) pm1=%d mode_before=0x%04X output_before=0x%04X",
    static_cast<int>(report.i2c_err), report.ioe1_err, static_cast<unsigned long>(report.ioe1_attempts),
    report.pm1_err,
    static_cast<unsigned>(report.ioe1_mode_before), static_cast<unsigned>(report.ioe1_output_before));
  ESP_LOGI(TAG, "board power: l3b_on=%lld us, done=%lld us",
    static_cast<long long>(report.l3b_on_us), static_cast<long long>(report.done_us));

  // IMU。センサの初期化と姿勢の推定は、タスクの中で進む。ここでは待たない（静止も待たない）
  static ImuStore imu_store;
  ImuTaskConfig imu_config;
  imu_config.bus = power.bus();
  imu_config.i2c_addr = rabcl_m5::corep4x::IMU_I2C_ADDR;
  imu_config.i2c_hz = rabcl_m5::corep4x::IMU_I2C_HZ;
  imu_config.axis_map = robot::IMU_AXIS_MAP;
  imu_config.time_constant_s = robot::IMU_TIME_CONSTANT_S;
  static ImuTask imu_task(imu_config, imu_store);
  const esp_err_t imu_err = imu_task.Start();
  if (imu_err != ESP_OK) {
    ESP_LOGW(TAG, "imu task did not start: %s", esp_err_to_name(imu_err));
  }

  // 音。コーデックの電源を入れて、再生のタスクを始める。初期化はタスクの中で進むので、ここでは待たない
  if (!power.SetAudioPower(true)) {
    ESP_LOGW(TAG, "audio power was not turned on");
  }
  static rabcl_esp32::SoundPlayer sound(MakeSoundPlayerConfig(power));
  const esp_err_t sound_err = sound.Start();
  if (sound_err != ESP_OK) {
    ESP_LOGW(TAG, "sound player did not start: %s", esp_err_to_name(sound_err));
  }
  PlaySound(sound, Sound::BOOT);

  // 画面。液晶の初期化と、ロゴを出すところまでを、タスクの中で進める。ここでは待たない
  static rabcl_m5::corep4x::Display display(MakeDisplayConfigWithBootImage(power));
  const esp_err_t display_err = display.Start();
  if (display_err != ESP_OK) {
    ESP_LOGW(TAG, "display did not start: %s", esp_err_to_name(display_err));
  }

  // 保存してある設定（音量、明るさ、調整の値）を読む。制御が値を読み始める前に、ここで済ませる（画面の都合で遅らせない）
  static Settings settings(MakeNvsSettingsStore("ui"));
  LoadSettings(settings);

  // 操作画面。ロゴのあとにホームを出すところまでを、タスクの中で進める。ここでは待たない。
  // ホームに出す値は、いまは IMU の姿勢だけ。ほかは、制御を移すまで無い（「データが来ていない」見え方になる）
  static Ui ui(
    MakeUiConfig(power, sound, display, [](HomeData & data) {FillAttitude(imu_store.Get(), data);}), settings);
  const esp_err_t ui_err = ui.Start();
  if (ui_err != ESP_OK) {
    ESP_LOGW(TAG, "ui did not start: %s", esp_err_to_name(ui_err));
  }

  while (true) {
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

#endif  // GAMMA_BRINGUP_TEST
