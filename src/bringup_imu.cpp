#ifdef GAMMA_BRINGUP_TEST

#include "bringup_imu.hpp"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include <driver/usb_serial_jtag.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "board.hpp"

namespace bringup
{

namespace
{

// LSM6DS3TR-C のレジスタ（ST のデータシート DocID030071 Rev 3）
constexpr uint8_t REG_WHO_AM_I = 0x0F;
constexpr uint8_t REG_CTRL1_XL = 0x10;
constexpr uint8_t REG_CTRL2_G = 0x11;
constexpr uint8_t REG_CTRL3_C = 0x12;
constexpr uint8_t REG_STATUS = 0x1E;
constexpr uint8_t REG_OUT_TEMP_L = 0x20;  // ここから 2 バイトが温度（下位が先、2 の補数）
constexpr uint8_t REG_OUTX_L_G = 0x22;  // ここから 12 バイトが、ジャイロ X、Y、Z、加速度 X、Y、Z（下位が先）

constexpr uint8_t WHO_AM_I_VALUE = 0x6A;
constexpr uint8_t CTRL1_XL_VALUE = 0x8C;  // ODR_XL = 1000b（1.66 kHz）、FS_XL = 11b（±8 g）
constexpr uint8_t CTRL2_G_VALUE = 0x8C;   // ODR_G = 1000b（1.66 kHz）、FS_G = 11b（±2000 dps）
constexpr uint8_t CTRL3_C_VALUE = 0x44;   // BDU（bit6）、IF_INC（bit2）
constexpr uint8_t CTRL3_C_SW_RESET = 0x01;
// ジャイロのローパスフィルタ（LPF1）。1.66 kHz でフィルタを入れないと、500 Hz より上のノイズがそのまま乗る
// （実機の静置で、フィルタなし 0.7〜1.4 dps、帯域 315 Hz で 0.13〜0.16 dps）
constexpr uint8_t REG_CTRL4_C = 0x13;
constexpr uint8_t REG_CTRL6_C = 0x15;
constexpr uint8_t CTRL4_C_VALUE = 0x02;  // LPF1_SEL_G（bit1）
constexpr uint8_t CTRL6_C_VALUE = 0x00;  // FTYPE = 00b。出力レート 1.66 kHz のとき、帯域 315 Hz

// c コマンドで差し替えられる設定。既定は上の値。CTRL1_XL と CTRL2_G の前に、extra_writes を順に書く
constexpr int EXTRA_WRITES_MAX = 4;
struct ExtraWrite
{
  uint8_t reg;
  uint8_t value;
};
uint8_t ctrl1_xl_value = CTRL1_XL_VALUE;
uint8_t ctrl2_g_value = CTRL2_G_VALUE;
ExtraWrite extra_writes[EXTRA_WRITES_MAX] = {{REG_CTRL4_C, CTRL4_C_VALUE}, {REG_CTRL6_C, CTRL6_C_VALUE}};
int extra_count = 2;
constexpr uint8_t STATUS_GDA = 0x02;      // ジャイロの新しいデータあり

constexpr float GYRO_DPS_PER_LSB = 0.070f;    // ±2000 dps のとき 70 mdps/LSB
constexpr float ACCEL_G_PER_LSB = 0.000244f;  // ±8 g のとき 0.244 mg/LSB
// 温度は 256 LSB/℃ で、0 が 25 ℃（ST のドライバ lsm6ds3tr-c-pid の lsm6ds3tr_c_from_lsb_to_celsius）
constexpr float TEMP_LSB_PER_DEG_C = 256.0f;
constexpr float TEMP_OFFSET_DEG_C = 25.0f;

constexpr int AXES = 6;
constexpr const char * AXIS_NAMES[AXES] = {"gx_dps", "gy_dps", "gz_dps", "ax_g", "ay_g", "az_g"};
constexpr int DATA_BYTES = 12;

constexpr uint64_t PERIOD_US = 1000;           // 読む周期（1 kHz）
constexpr int64_t PERIOD_TOLERANCE_US = 200;   // これを超えたら「周期が外れた」
constexpr int64_t PERIOD_MISSED_US = 1500;     // これを超えたら「取りこぼし」
constexpr uint32_t WARMUP_CYCLES = 100;        // センサの立ち上がり。集計に入れない
constexpr uint32_t DECIMATION = 10;            // 10 回ぶんを平均して 100 Hz にする
constexpr uint32_t CONSECUTIVE_ERROR_LIMIT = 100;  // I2C のエラーがこれだけ続いたら打ち切る
// I2C の転送のタイムアウト。FreeRTOS の tick が 10 ms なので、10 ms 未満にすると 0 tick になり、転送が必ず失敗する
constexpr int XFER_TIMEOUT_MS = 20;
constexpr uint32_t TASK_STACK = 8192;  // I2C が失敗すると、ドライバがこのタスクの中で ESP_LOGE を呼ぶ
constexpr const char * I2C_LOG_TAG = "i2c.master";
constexpr UBaseType_t TASK_PRIORITY = 10;  // コンソール（main タスク、優先度 1）より高くする

struct RawSample
{
  uint32_t t_us;  // 最初の件の読み始めからの時間
  int16_t v[AXES];
};

struct Stats
{
  uint32_t reads = 0;
  uint32_t i2c_errors = 0;
  uint32_t timer_misses = 0;
  uint32_t no_new_data = 0;
  uint32_t period_count = 0;
  double period_sum = 0.0;
  int64_t period_min = INT64_MAX;
  int64_t period_max = 0;
  uint32_t period_off = 0;
  uint32_t period_missed = 0;
  double read_sum = 0.0;
  int64_t read_max = 0;
  double sum[AXES] = {};
  double sum_sq[AXES] = {};
  uint32_t block_fill = 0;
  double block_acc[AXES] = {};
  uint32_t block_count = 0;
  double block_sum[AXES] = {};
  bool temp_valid = false;  // 読み終わったあとに 1 回だけ読む（1 kHz の読み出しの時間を変えない）
  int16_t temp_raw = 0;
  double block_sum_sq[AXES] = {};
};

struct Session
{
  i2c_master_dev_handle_t dev = nullptr;
  int64_t duration_us = 0;
  TaskHandle_t task = nullptr;
  std::atomic<bool> stop{false};
  std::atomic<bool> done{false};
  bool timer_fault = false;
  bool i2c_fault = false;
  Stats stats;
  RawSample * raw = nullptr;  // nullptr なら集計だけ
  uint32_t raw_capacity = 0;
  uint32_t raw_count = 0;
  bool (* on_key)(char key) = nullptr;  // 真を返したキーでは止めない。nullptr なら、どのキーでも止める
};

bool ReadRegs(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t * data, size_t size)
{
  return i2c_master_transmit_receive(dev, &reg, 1, data, size, XFER_TIMEOUT_MS) == ESP_OK;
}

bool WriteReg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t value)
{
  const uint8_t buf[2] = {reg, value};
  return i2c_master_transmit(dev, buf, sizeof(buf), XFER_TIMEOUT_MS) == ESP_OK;
}

void Accumulate(Stats & stats, const int16_t * v)
{
  for (int i = 0; i < AXES; ++i) {
    const double x = static_cast<double>(v[i]);
    stats.sum[i] += x;
    stats.sum_sq[i] += x * x;
    stats.block_acc[i] += x;
  }
  if (++stats.block_fill == DECIMATION) {
    for (int i = 0; i < AXES; ++i) {
      const double mean = stats.block_acc[i] / DECIMATION;
      stats.block_sum[i] += mean;
      stats.block_sum_sq[i] += mean * mean;
      stats.block_acc[i] = 0.0;
    }
    stats.block_fill = 0;
    ++stats.block_count;
  }
}

// 設定を書く。前の測定の設定が残らないよう、ソフトウェアリセットから始める。
// 測定の前に、CTRL1_XL〜CTRL10_C（0x10〜0x19）を読み戻して 1 行出す
bool Configure(i2c_master_dev_handle_t dev)
{
  if (!WriteReg(dev, REG_CTRL3_C, CTRL3_C_SW_RESET)) {
    return false;
  }
  vTaskDelay(1);
  if (!WriteReg(dev, REG_CTRL3_C, CTRL3_C_VALUE)) {
    return false;
  }
  for (int i = 0; i < extra_count; ++i) {
    if (!WriteReg(dev, extra_writes[i].reg, extra_writes[i].value)) {
      return false;
    }
  }
  if (!WriteReg(dev, REG_CTRL1_XL, ctrl1_xl_value) || !WriteReg(dev, REG_CTRL2_G, ctrl2_g_value)) {
    return false;
  }
  uint8_t regs[10] = {};
  if (ReadRegs(dev, REG_CTRL1_XL, regs, sizeof(regs))) {
    printf("X,ctrl1..ctrl10");
    for (uint8_t value : regs) {
      printf(",%02X", static_cast<unsigned>(value));
    }
    printf("\n");
  }
  return true;
}

// USB コンソールに来ているキーを 1 つ返す。来ていなければ 0（ブロックしない）。改行は無視する
// （CRLF で送られた行の LF が、コマンドを読んだあとに残っている）
char PollKey()
{
  uint8_t b = 0;
  while (usb_serial_jtag_read_bytes(&b, 1, 0) > 0) {
    if (b != '\r' && b != '\n') {
      return static_cast<char>(b);
    }
  }
  return 0;
}

void OnTimer(void * arg)
{
  xTaskNotifyGive(static_cast<Session *>(arg)->task);
}

// 1 kHz の読み出し。終わったら done を立てて止まる（消すのは呼んだ側。タイマを止めてから消す）
void SamplerTask(void * arg)
{
  Session & s = *static_cast<Session *>(arg);
  Stats & stats = s.stats;
  uint32_t cycle = 0;
  uint32_t consecutive_errors = 0;
  int64_t prev_start = 0;
  int64_t first_start = 0;

  while (!s.stop.load()) {
    const uint32_t notified = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));
    if (notified == 0) {
      s.timer_fault = true;
      break;
    }
    const int64_t start = esp_timer_get_time();
    uint8_t status = 0;
    uint8_t data[DATA_BYTES] = {};
    const bool ok = ReadRegs(s.dev, REG_STATUS, &status, 1) && ReadRegs(s.dev, REG_OUTX_L_G, data, sizeof(data));
    const int64_t end = esp_timer_get_time();

    consecutive_errors = ok ? 0 : consecutive_errors + 1;
    if (consecutive_errors >= CONSECUTIVE_ERROR_LIMIT) {
      s.i2c_fault = true;
      break;
    }
    if (cycle < WARMUP_CYCLES) {
      ++cycle;
      prev_start = start;
      first_start = start;
      continue;
    }
    ++cycle;
    if (start - first_start >= s.duration_us) {
      break;
    }

    stats.timer_misses += notified - 1;
    const int64_t period = start - prev_start;
    prev_start = start;
    ++stats.period_count;
    stats.period_sum += static_cast<double>(period);
    stats.period_min = period < stats.period_min ? period : stats.period_min;
    stats.period_max = period > stats.period_max ? period : stats.period_max;
    if (period > PERIOD_MISSED_US) {
      ++stats.period_missed;
    } else if (period > static_cast<int64_t>(PERIOD_US) + PERIOD_TOLERANCE_US ||
      period < static_cast<int64_t>(PERIOD_US) - PERIOD_TOLERANCE_US)
    {
      ++stats.period_off;
    }

    if (!ok) {
      ++stats.i2c_errors;
      continue;
    }
    ++stats.reads;
    const int64_t read_time = end - start;
    stats.read_sum += static_cast<double>(read_time);
    stats.read_max = read_time > stats.read_max ? read_time : stats.read_max;
    if ((status & STATUS_GDA) == 0) {
      ++stats.no_new_data;
    }
    int16_t v[AXES];
    for (int i = 0; i < AXES; ++i) {
      v[i] = static_cast<int16_t>(static_cast<uint16_t>(data[2 * i]) | (static_cast<uint16_t>(data[2 * i + 1]) << 8));
    }
    Accumulate(stats, v);
    if (s.raw != nullptr) {
      if (s.raw_count >= s.raw_capacity) {
        break;
      }
      RawSample & sample = s.raw[s.raw_count++];
      sample.t_us = static_cast<uint32_t>(start - first_start);
      for (int i = 0; i < AXES; ++i) {
        sample.v[i] = v[i];
      }
    }
  }

  s.done.store(true);
  vTaskSuspend(nullptr);
}

// IMU を設定して 1 kHz で読み、終わるまで待つ。読めたら true（集計は s.stats、生の値は s.raw）
bool Run(i2c_master_bus_handle_t bus, int seconds, Session & s)
{
  if (bus == nullptr) {
    printf("I2C is not available\n");
    return false;
  }
  i2c_device_config_t dev_config = {};
  dev_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  dev_config.device_address = board::IMU_I2C_ADDR;
  dev_config.scl_speed_hz = board::IMU_I2C_HZ;
  if (i2c_master_bus_add_device(bus, &dev_config, &s.dev) != ESP_OK) {
    printf("IMU: failed to add I2C device\n");
    return false;
  }

  bool started = false;
  uint8_t who = 0;
  const bool responded = ReadRegs(s.dev, REG_WHO_AM_I, &who, 1);
  const bool identified = responded && who == WHO_AM_I_VALUE;  // 合わない相手には何も書かない
  if (!responded) {
    printf("IMU: no response at 0x%02X\n", static_cast<unsigned>(board::IMU_I2C_ADDR));
  } else if (!identified) {
    printf("IMU: WHO_AM_I is 0x%02X (expected 0x%02X)\n", static_cast<unsigned>(who),
      static_cast<unsigned>(WHO_AM_I_VALUE));
  } else if (!Configure(s.dev)) {
    printf("IMU: failed to write the configuration\n");
  } else {
    s.duration_us = static_cast<int64_t>(seconds) * 1000000;
    esp_timer_create_args_t timer_args = {};
    timer_args.callback = OnTimer;
    timer_args.arg = &s;
    timer_args.name = "imu_1khz";
    esp_timer_handle_t timer = nullptr;
    if (xTaskCreate(SamplerTask, "imu_read", TASK_STACK, &s, TASK_PRIORITY, &s.task) != pdPASS) {
      printf("IMU: failed to create the task\n");
    } else if (esp_timer_create(&timer_args, &timer) != ESP_OK ||
      esp_timer_start_periodic(timer, PERIOD_US) != ESP_OK)
    {
      printf("IMU: failed to start the timer\n");
      s.stop.store(true);  // タイマが来ないので、タスクは 100 ms 後に抜ける
      while (!s.done.load()) {
        vTaskDelay(pdMS_TO_TICKS(10));
      }
      if (timer != nullptr) {
        esp_timer_delete(timer);
      }
      vTaskDelete(s.task);
    } else {
      printf("reading IMU at 1 kHz for %d s ...\n", seconds);
      fflush(stdout);
      uint8_t temp[2] = {};
      if (ReadRegs(s.dev, REG_OUT_TEMP_L, temp, sizeof(temp))) {
        s.stats.temp_raw = static_cast<int16_t>(static_cast<uint16_t>(temp[0]) | (static_cast<uint16_t>(temp[1]) << 8));
        s.stats.temp_valid = true;
      }
      // 読んでいる間は何も出さない（I2C ドライバのエラーのログも止める）。キーが来たら止める（on_key が受け取ったキーを除く）
      const esp_log_level_t log_level = esp_log_level_get(I2C_LOG_TAG);
      esp_log_level_set(I2C_LOG_TAG, ESP_LOG_NONE);
      while (!s.done.load()) {
        vTaskDelay(pdMS_TO_TICKS(100));
        const char key = PollKey();
        if (key != 0 && (s.on_key == nullptr || !s.on_key(key))) {
          s.stop.store(true);
        }
      }
      esp_timer_stop(timer);
      esp_timer_delete(timer);
      vTaskDelete(s.task);
      esp_log_level_set(I2C_LOG_TAG, log_level);
      started = true;
    }
  }

  // 止めてから外す
  if (identified) {
    WriteReg(s.dev, REG_CTRL1_XL, 0);
    WriteReg(s.dev, REG_CTRL2_G, 0);
  }
  i2c_master_bus_rm_device(s.dev);
  s.dev = nullptr;

  if (s.timer_fault) {
    printf("IMU: the 1 kHz timer stopped\n");
  }
  if (s.i2c_fault) {
    printf("IMU: aborted, %lu I2C errors in a row\n", static_cast<unsigned long>(CONSECUTIVE_ERROR_LIMIT));
  }
  return started;
}

double StdDev(double sum, double sum_sq, uint32_t n)
{
  if (n == 0) {
    return 0.0;
  }
  const double mean = sum / n;
  const double var = sum_sq / n - mean * mean;
  return var > 0.0 ? std::sqrt(var) : 0.0;
}

void PrintStats(const Stats & stats)
{
  printf("I,reads,%lu\n", static_cast<unsigned long>(stats.reads));
  printf("I,i2c_errors,%lu\n", static_cast<unsigned long>(stats.i2c_errors));
  printf("I,timer_misses,%lu\n", static_cast<unsigned long>(stats.timer_misses));
  printf("I,no_new_data,%lu\n", static_cast<unsigned long>(stats.no_new_data));
  if (stats.period_count > 0) {
    printf("I,period_us(mean/min/max),%.1f,%lld,%lld\n", stats.period_sum / stats.period_count,
  if (stats.temp_valid) {
    printf("I,temp_c,%.2f\n", static_cast<double>(stats.temp_raw) / TEMP_LSB_PER_DEG_C + TEMP_OFFSET_DEG_C);
  }
      static_cast<long long>(stats.period_min), static_cast<long long>(stats.period_max));
  }
  printf("I,period_off_by_over_200us,%lu\n", static_cast<unsigned long>(stats.period_off));
  printf("I,period_over_1500us,%lu\n", static_cast<unsigned long>(stats.period_missed));
  if (stats.reads == 0) {
    return;
  }
  printf("I,read_us(mean/max),%.1f,%lld\n", stats.read_sum / stats.reads, static_cast<long long>(stats.read_max));
  for (int i = 0; i < AXES; ++i) {
    const double scale = i < 3 ? GYRO_DPS_PER_LSB : ACCEL_G_PER_LSB;
    printf("I,%s(mean/std_1khz/std_100hz),%.5f,%.5f,%.5f\n", AXIS_NAMES[i], stats.sum[i] / stats.reads * scale,
      StdDev(stats.sum[i], stats.sum_sq[i], stats.reads) * scale,
      StdDev(stats.block_sum[i], stats.block_sum_sq[i], stats.block_count) * scale);
  }
}

}  // namespace

void SetImuConfig(uint8_t ctrl1_xl, uint8_t ctrl2_g, const uint8_t * extra, int extra_pairs)
{
  ctrl1_xl_value = ctrl1_xl;
  ctrl2_g_value = ctrl2_g;
  extra_count = extra_pairs < EXTRA_WRITES_MAX ? extra_pairs : EXTRA_WRITES_MAX;
  for (int i = 0; i < extra_count; ++i) {
    extra_writes[i].reg = extra[2 * i];
    extra_writes[i].value = extra[2 * i + 1];
  }
  printf("IMU config: CTRL1_XL=0x%02X CTRL2_G=0x%02X, %d extra write(s)\n", static_cast<unsigned>(ctrl1_xl_value),
    static_cast<unsigned>(ctrl2_g_value), extra_count);
}

void RunImuStats(i2c_master_bus_handle_t bus, int seconds, bool (* on_key)(char key))
{
  Session session;  // Run はタスクが終わるまで戻らないので、スタックに置いてよい
  session.on_key = on_key;
  if (Run(bus, seconds, session)) {
    PrintStats(session.stats);
  }
}

void RunImuRaw(i2c_master_bus_handle_t bus, int seconds)
{
  Session session;
  session.raw_capacity = static_cast<uint32_t>(seconds) * 1000;
  session.raw = static_cast<RawSample *>(
    heap_caps_malloc(sizeof(RawSample) * session.raw_capacity, MALLOC_CAP_DEFAULT));
  if (session.raw == nullptr) {
    printf("IMU: not enough memory for %lu samples\n", static_cast<unsigned long>(session.raw_capacity));
    return;
  }
  if (Run(bus, seconds, session)) {
    printf("R,t_us,gx,gy,gz,ax,ay,az\n");
    for (uint32_t i = 0; i < session.raw_count; ++i) {
      const RawSample & sample = session.raw[i];
      printf("R,%lu,%d,%d,%d,%d,%d,%d\n", static_cast<unsigned long>(sample.t_us), sample.v[0], sample.v[1],
        sample.v[2], sample.v[3], sample.v[4], sample.v[5]);
    }
  }
  heap_caps_free(session.raw);
  session.raw = nullptr;
}

}  // namespace bringup

#endif  // GAMMA_BRINGUP_TEST
