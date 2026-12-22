#ifdef GAMMA_BRINGUP_TEST

#include "bringup_attitude.hpp"

#include <cstdio>

#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <rabcl_m5/corep4x/pins.hpp>

#include "bringup_imu.hpp"
#include "imu_store.hpp"
#include "imu_task.hpp"
#include "robot.hpp"

namespace bringup
{

namespace
{

constexpr float RAD_TO_DEG = 180.0f / 3.14159265358979323846f;
constexpr uint32_t PRINT_PERIOD_MS = 100;

void PrintStats(const ImuTaskStats & stats)
{
  printf("S,samples,%lu\n", static_cast<unsigned long>(stats.samples));
  printf("S,i2c_errors,%lu\n", static_cast<unsigned long>(stats.i2c_errors));
  printf("S,timer_misses,%lu\n", static_cast<unsigned long>(stats.timer_misses));
  printf("S,reinit_count,%lu\n", static_cast<unsigned long>(stats.reinit_count));
  printf("S,period_off_by_over_200us,%lu\n", static_cast<unsigned long>(stats.period_off));
  printf("S,period_over_1500us,%lu\n", static_cast<unsigned long>(stats.period_missed));
  if (stats.period_max_us > 0) {
    printf("S,period_us(min/max),%lld,%lld\n", static_cast<long long>(stats.period_min_us),
      static_cast<long long>(stats.period_max_us));
  }
  if (stats.samples > 0) {
    printf("S,read_us(mean/max),%.1f,%lld\n", static_cast<double>(stats.read_sum_us) / stats.samples,
      static_cast<long long>(stats.read_max_us));
  }
}

}  // namespace

void RunAttitude(i2c_master_bus_handle_t bus, int seconds, float time_constant_s, bool (* on_key)(char key))
{
  if (bus == nullptr) {
    printf("I2C is not available\n");
    return;
  }
  ImuTaskConfig config;
  config.bus = bus;
  config.i2c_addr = rabcl_m5::corep4x::IMU_I2C_ADDR;
  config.i2c_hz = rabcl_m5::corep4x::IMU_I2C_HZ;
  config.axis_map = robot::IMU_AXIS_MAP;
  config.time_constant_s = time_constant_s < 0.0f ? robot::IMU_TIME_CONSTANT_S : time_constant_s;

  // Stop はタスクが終わるまで戻らないので、スタックに置いてよい
  ImuStore store;
  ImuTask task(config, store);
  const esp_err_t err = task.Start();
  if (err != ESP_OK) {
    printf("IMU: failed to start: %s\n", esp_err_to_name(err));
    return;
  }

  printf("estimating attitude for %d s (time constant %.3f s) ...\n", seconds,
    static_cast<double>(config.time_constant_s));
  printf("E,t_ms,roll_deg,pitch_deg,yaw_deg,gx_dps,gy_dps,gz_dps,valid\n");
  fflush(stdout);
  // 動かしている間は、I2C ドライバのエラーのログを止める（1 行ずつの出力が埋もれる）
  const esp_log_level_t log_level = esp_log_level_get(I2C_LOG_TAG);
  esp_log_level_set(I2C_LOG_TAG, ESP_LOG_NONE);

  const int64_t begin_us = esp_timer_get_time();
  const int64_t duration_us = static_cast<int64_t>(seconds) * 1000000;
  TickType_t wake = xTaskGetTickCount();
  bool stop = false;
  while (!stop) {
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(PRINT_PERIOD_MS));
    const int64_t elapsed_us = esp_timer_get_time() - begin_us;
    const ImuState state = store.Get();
    printf("E,%lld,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%d\n", static_cast<long long>(elapsed_us / 1000),
      static_cast<double>(state.attitude.roll * RAD_TO_DEG), static_cast<double>(state.attitude.pitch * RAD_TO_DEG),
      static_cast<double>(state.attitude.yaw * RAD_TO_DEG), static_cast<double>(state.gyro[0] * RAD_TO_DEG),
      static_cast<double>(state.gyro[1] * RAD_TO_DEG), static_cast<double>(state.gyro[2] * RAD_TO_DEG),
      state.valid ? 1 : 0);
    const char key = PollKey();
    if (key != 0 && (on_key == nullptr || !on_key(key))) {
      stop = true;
    }
    if (elapsed_us >= duration_us) {
      stop = true;
    }
  }

  const ImuTaskStats stats = task.stats();
  task.Stop();
  esp_log_level_set(I2C_LOG_TAG, log_level);
  PrintStats(stats);
}

}  // namespace bringup

#endif  // GAMMA_BRINGUP_TEST
