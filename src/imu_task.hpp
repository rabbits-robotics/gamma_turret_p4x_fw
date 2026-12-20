// 本体の IMU（LSM6DS3TR-C）を 1 kHz で読み、姿勢を推定して、ImuStore に出すタスク。
//
// - 周期は esp_timer の 1 kHz のタイマーで作る（IMU の割り込みの線は、P4 に来ていない）
// - 初期化は、タスクの中で進む。Start は待たない。最初のサンプルで傾きが決まった時点から、有効になる
// - 読み出しが続けて失敗したら、無効にして、センサの初期化からやり直す。読めるようになったら、自分で戻る
//   （Yaw は 0 から始まる）
// - 周期が飛んだときは、その分の時間で積分する（10 ms を超えた分は捨てる）
#ifndef GAMMA_TURRET_P4X_FW__IMU_TASK_HPP_
#define GAMMA_TURRET_P4X_FW__IMU_TASK_HPP_

#include <atomic>
#include <cstdint>

#include <driver/i2c_master.h>
#include <esp_err.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <rabcl/utils/axis_map.hpp>

#include "imu_store.hpp"

struct ImuTaskConfig
{
  i2c_master_bus_handle_t bus = nullptr;   // ほかの IC と共用のバス。ImuTask より長く生きていること
  uint8_t i2c_addr = 0;
  uint32_t i2c_hz = 0;
  rabcl::AxisMap axis_map = {};            // センサの軸 → 機体の軸（x 前、y 左、z 上）
  float time_constant_s = 0.0f;            // 加速度から分かる傾きへ引き寄せる時定数 [s]。0 以下は、引き寄せをしない
  UBaseType_t priority = 10;
};

// 周期の値は、読み出しが続いている間の、読み始めの時刻の差。走り出してから 100 回ぶんは入れない
struct ImuTaskStats
{
  uint32_t samples = 0;            // 推定に使ったサンプルの数
  uint32_t i2c_errors = 0;
  uint32_t timer_misses = 0;       // タイマーの通知を、まとめて受けた回数の合計
  uint32_t reinit_count = 0;       // センサの初期化をやり直した回数
  uint32_t period_off = 0;         // 周期が 1000 ± 200 µs を外れた回数（1500 µs を超えたものは、下に数える）
  uint32_t period_missed = 0;      // 周期が 1500 µs を超えた回数
  int64_t period_min_us = INT64_MAX;
  int64_t period_max_us = 0;
  int64_t read_sum_us = 0;         // 読み出しにかかった時間の合計（samples で割ると平均）
  int64_t read_max_us = 0;
};

class ImuTask
{
public:
  // store は、ImuTask より長く生きていること
  ImuTask(const ImuTaskConfig & config, ImuStore & store);

  // タスクとタイマーを作って、すぐ戻る
  esp_err_t Start();
  // タイマーを止め、タスクを消し、I2C のデバイスを外す。ImuStore には、無効の状態を残す
  void Stop();
  void SetTimeConstant(float time_constant_s);
  ImuTaskStats stats() const;
  void ResetStats();

private:
  static void OnTimer(void * arg);
  static void TaskEntry(void * arg);
  void Run();

  ImuTaskConfig config_;
  ImuStore & store_;
  i2c_master_dev_handle_t dev_ = nullptr;
  esp_timer_handle_t timer_ = nullptr;
  TaskHandle_t task_ = nullptr;
  std::atomic<bool> stop_{false};
  std::atomic<bool> done_{false};
  std::atomic<float> time_constant_s_;
  mutable portMUX_TYPE stats_lock_ = portMUX_INITIALIZER_UNLOCKED;
  ImuTaskStats stats_;
};

#endif  // GAMMA_TURRET_P4X_FW__IMU_TASK_HPP_
