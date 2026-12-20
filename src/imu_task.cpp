#include "imu_task.hpp"

#include <rabcl/component/lsm6ds3tr_c.hpp>
#include <rabcl/controller/attitude_filter.hpp>

namespace
{

constexpr uint64_t PERIOD_US = 1000;           // 1 kHz
constexpr int64_t PERIOD_TOLERANCE_US = 200;   // これを超えたら「周期が外れた」
constexpr int64_t PERIOD_MISSED_US = 1500;     // これを超えたら「取りこぼし」
constexpr uint32_t WARMUP_CYCLES = 100;        // 走り出した直後。周期の集計に入れない
constexpr float DT_MAX_S = 0.010f;             // これより長く止まっていた間の回転は、分からないので捨てる
// I2C の転送のタイムアウト。FreeRTOS の tick が 10 ms なので、10 ms 未満にすると 0 tick になり、転送が必ず失敗する
constexpr int XFER_TIMEOUT_MS = 20;
// I2C が失敗すると、ドライバがこのタスクの中でエラーのログを出す。その分を見込む
constexpr uint32_t TASK_STACK = 8192;

class I2cBus : public rabcl::LSM6DS3TRCBus
{
public:
  explicit I2cBus(i2c_master_dev_handle_t dev)
  : dev_(dev)
  {
  }

  bool Read(uint8_t reg, uint8_t * data, uint8_t len) override
  {
    return i2c_master_transmit_receive(dev_, &reg, 1, data, len, XFER_TIMEOUT_MS) == ESP_OK;
  }

  bool Write(uint8_t reg, uint8_t value) override
  {
    const uint8_t buf[2] = {reg, value};
    return i2c_master_transmit(dev_, buf, sizeof(buf), XFER_TIMEOUT_MS) == ESP_OK;
  }

private:
  i2c_master_dev_handle_t dev_;
};

}  // namespace

ImuTask::ImuTask(const ImuTaskConfig & config, ImuStore & store)
: config_(config), store_(store), time_constant_s_(config.time_constant_s)
{
}

esp_err_t ImuTask::Start()
{
  if (task_ != nullptr) {
    return ESP_ERR_INVALID_STATE;
  }
  if (config_.bus == nullptr || !config_.axis_map.IsValid()) {
    return ESP_ERR_INVALID_ARG;
  }
  i2c_device_config_t dev_config = {};
  dev_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  dev_config.device_address = config_.i2c_addr;
  dev_config.scl_speed_hz = config_.i2c_hz;
  esp_err_t err = i2c_master_bus_add_device(config_.bus, &dev_config, &dev_);
  if (err != ESP_OK) {
    dev_ = nullptr;
    return err;
  }

  stop_.store(false);
  done_.store(false);
  if (xTaskCreate(TaskEntry, "imu", TASK_STACK, this, config_.priority, &task_) != pdPASS) {
    task_ = nullptr;
    i2c_master_bus_rm_device(dev_);
    dev_ = nullptr;
    return ESP_ERR_NO_MEM;
  }

  esp_timer_create_args_t timer_args = {};
  timer_args.callback = OnTimer;
  timer_args.arg = this;
  timer_args.name = "imu_1khz";
  err = esp_timer_create(&timer_args, &timer_);
  if (err == ESP_OK) {
    err = esp_timer_start_periodic(timer_, PERIOD_US);
  }
  if (err != ESP_OK) {
    Stop();
  }
  return err;
}

void ImuTask::Stop()
{
  if (task_ == nullptr) {
    return;
  }
  // タイマーが止まっていても、タスクは 100 ms ごとに stop_ を見る
  stop_.store(true);
  while (!done_.load()) {
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  if (timer_ != nullptr) {
    esp_timer_stop(timer_);
    esp_timer_delete(timer_);
    timer_ = nullptr;
  }
  vTaskDelete(task_);
  task_ = nullptr;
  i2c_master_bus_rm_device(dev_);
  dev_ = nullptr;
  store_.Set(ImuState());
}

void ImuTask::SetTimeConstant(float time_constant_s)
{
  time_constant_s_.store(time_constant_s);
}

ImuTaskStats ImuTask::stats() const
{
  taskENTER_CRITICAL(&stats_lock_);
  const ImuTaskStats copy = stats_;
  taskEXIT_CRITICAL(&stats_lock_);
  return copy;
}

void ImuTask::ResetStats()
{
  taskENTER_CRITICAL(&stats_lock_);
  stats_ = ImuTaskStats();
  taskEXIT_CRITICAL(&stats_lock_);
}

void ImuTask::OnTimer(void * arg)
{
  xTaskNotifyGive(static_cast<ImuTask *>(arg)->task_);
}

void ImuTask::TaskEntry(void * arg)
{
  static_cast<ImuTask *>(arg)->Run();
}

// 終わったら done_ を立てて止まる（消すのは Stop）
void ImuTask::Run()
{
  I2cBus bus(dev_);
  rabcl::LSM6DS3TRCDriver driver(bus, rabcl::LSM6DS3TRCConfig());
  float time_constant_s = time_constant_s_.load();
  rabcl::AttitudeFilter filter(time_constant_s);

  bool was_running = false;
  uint32_t running_cycles = 0;     // 走り出してからの回数（周期の集計を始めるまで）
  int64_t prev_start = 0;          // 前の回の読み始め（周期の集計）
  bool has_prev_sample = false;
  int64_t prev_sample_start = 0;   // 前のサンプルの読み始め（積分の dt）

  while (!stop_.load()) {
    const uint32_t notified = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));
    if (notified == 0) {
      continue;
    }
    const float wanted = time_constant_s_.load();
    if (wanted != time_constant_s) {
      time_constant_s = wanted;
      filter.SetTimeConstant(time_constant_s);
    }

    const int64_t start = esp_timer_get_time();
    const uint32_t errors_before = driver.error_count();
    rabcl::LSM6DS3TRCSample sample = {};
    const bool sampled = driver.Tick(static_cast<uint32_t>(start / 1000), sample);
    const int64_t end = esp_timer_get_time();
    const bool running = driver.running();

    if (was_running && !running) {
      // 読めなくなった。無効にして、姿勢を捨てる。読めるようになったら、傾きを決め直す
      store_.Set(ImuState());
      filter.Reset();
      has_prev_sample = false;
    }
    if (!running) {
      running_cycles = 0;
    }
    was_running = running;

    if (sampled) {
      float gyro[3] = {};
      float accel[3] = {};
      config_.axis_map.Apply(sample.gyro, gyro);
      config_.axis_map.Apply(sample.accel, accel);
      // 最初のサンプルは、傾きを決めるのに使われる（dt は要らない）
      float dt = has_prev_sample ? static_cast<float>(start - prev_sample_start) * 1e-6f : 0.0f;
      if (dt > DT_MAX_S) {
        dt = DT_MAX_S;
      }
      filter.Update(gyro, accel, dt);
      has_prev_sample = true;
      prev_sample_start = start;

      ImuState state;
      state.attitude = filter.Get();
      filter.GetRate(state.gyro);
      state.valid = running && filter.initialized();
      state.time_us = start;
      store_.Set(state);
    }

    const bool count_period = running && running_cycles >= WARMUP_CYCLES;
    const int64_t period = start - prev_start;
    prev_start = start;
    if (running && running_cycles < WARMUP_CYCLES) {
      ++running_cycles;
    }

    taskENTER_CRITICAL(&stats_lock_);
    stats_.i2c_errors += driver.error_count() - errors_before;
    stats_.reinit_count = driver.reinit_count();
    if (sampled) {
      ++stats_.samples;
      stats_.read_sum_us += end - start;
      stats_.read_max_us = end - start > stats_.read_max_us ? end - start : stats_.read_max_us;
    }
    if (count_period) {
      stats_.timer_misses += notified - 1;
      stats_.period_min_us = period < stats_.period_min_us ? period : stats_.period_min_us;
      stats_.period_max_us = period > stats_.period_max_us ? period : stats_.period_max_us;
      if (period > PERIOD_MISSED_US) {
        ++stats_.period_missed;
      } else if (period > static_cast<int64_t>(PERIOD_US) + PERIOD_TOLERANCE_US ||
        period < static_cast<int64_t>(PERIOD_US) - PERIOD_TOLERANCE_US)
      {
        ++stats_.period_off;
      }
    }
    taskEXIT_CRITICAL(&stats_lock_);
  }

  done_.store(true);
  vTaskSuspend(nullptr);
}
