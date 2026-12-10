// gamma_turret_p4x_fw: 通常のファームウェア
//
// いまは電源を初期化して、結果を 1 回ログに出すだけ。制御は、ベース基板ができてから移す。
// 立ち上げ確認アプリ（bringup_test.cpp）のときは、この app_main を外す。

#ifndef GAMMA_BRINGUP_TEST

#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "board_power.hpp"

namespace
{

constexpr const char * TAG = "main";

}  // namespace

extern "C" void app_main(void)
{
  static BoardPower power;
  const BoardPowerReport report = power.Init();
  ESP_LOGI(TAG, "board power: i2c=%d ioe1=%d (attempts %lu) pm1=%d mode_before=0x%04X output_before=0x%04X",
    static_cast<int>(report.i2c_err), report.ioe1_err, static_cast<unsigned long>(report.ioe1_attempts),
    report.pm1_err,
    static_cast<unsigned>(report.ioe1_mode_before), static_cast<unsigned>(report.ioe1_output_before));
  ESP_LOGI(TAG, "board power: l3b_on=%lld us, done=%lld us",
    static_cast<long long>(report.l3b_on_us), static_cast<long long>(report.done_us));

  while (true) {
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

#endif  // GAMMA_BRINGUP_TEST
