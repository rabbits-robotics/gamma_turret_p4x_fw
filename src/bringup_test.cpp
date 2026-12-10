// CoreP4X の立ち上げ確認アプリ（設計書 docs/superpowers/specs/2026-12-07-corep4x-bringup-design.md）
//
// 通常の app_main の代わりに動く。起動のたびに、時刻と電源の初期化の結果を NVS に記録し、
// USB コンソールからの 1 行のコマンドで、記録の読み出し、I2C の走査、電源の状態、IMU の読み出しを行う。
// USB をつながずに 5V だけで起動した回も、あとから USB をつないで b で読める。

#ifdef GAMMA_BRINGUP_TEST

#include <cstdio>

#include <driver/gpio.h>
#include <driver/i2c_master.h>
#include <driver/usb_serial_jtag.h>
#include <driver/usb_serial_jtag_vfs.h>
#include <esp_chip_info.h>
#include <esp_rtc_time.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs.h>
#include <nvs_flash.h>

#include "board.hpp"
#include "board_power.hpp"
#include "bringup_imu.hpp"

namespace
{

constexpr const char * NVS_NAMESPACE = "bringup";
constexpr const char * NVS_KEY_SEQ = "seq";
constexpr uint32_t RECORD_SLOTS = 16;  // 残す起動の記録の数。古いものから上書きする
constexpr int I2C_PROBE_TIMEOUT_MS = 20;
constexpr long IMU_STATS_MAX_S = 3600;
constexpr long IMU_RAW_MAX_S = 10;

// 起動 1 回ぶんの記録。NVS に blob で置くので、項目を変えたら古い記録は大きさが合わずに読み飛ばされる
struct BootRecord
{
  uint32_t seq;               // 通し番号（1 から）
  int32_t reset_reason;       // esp_reset_reason()
  uint32_t chip_revision;     // esp_chip_info の revision（300 = v3.0、301 = v3.1）
  int64_t rtc_us_at_entry;    // app_main の入口での esp_rtc_get_time_us()
  int64_t timer_us_at_entry;  // app_main の入口での esp_timer_get_time()
  BoardPowerReport power;
  int32_t vin_mv;             // M5PM1::readVin。読めなければ -1
  int32_t v5inout_mv;         // M5PM1::read5VInOut。読めなければ -1
  int32_t power_source;       // M5PM1::getPowerSource。読めなければ -1
  int32_t power_config;       // M5PM1::getPowerConfig（bit3 が 5V の昇圧出力）。読めなければ -1
  int32_t wake_source;        // M5PM1::getWakeSource（bit1 入力の挿入、bit2 電源ボタン、bit6 5V の入出力の挿入）。読めなければ -1
};

BoardPower power;

void SlotKey(uint32_t seq, char * key, size_t size)
{
  snprintf(key, size, "r%lu", static_cast<unsigned long>(seq % RECORD_SLOTS));
}

// 通し番号を 1 進めて、記録を NVS に書く。失敗しても落とさず、戻り値で返す
esp_err_t SaveBootRecord(BootRecord & record)
{
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    err = nvs_flash_erase();
    if (err == ESP_OK) {
      err = nvs_flash_init();
    }
  }
  if (err != ESP_OK) {
    return err;
  }
  nvs_handle_t handle = 0;
  err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
  if (err != ESP_OK) {
    return err;
  }
  uint32_t seq = 0;
  nvs_get_u32(handle, NVS_KEY_SEQ, &seq);  // 無ければ 0 のまま
  record.seq = seq + 1;
  char key[8];
  SlotKey(record.seq, key, sizeof(key));
  err = nvs_set_blob(handle, key, &record, sizeof(record));
  if (err == ESP_OK) {
    err = nvs_set_u32(handle, NVS_KEY_SEQ, record.seq);
  }
  if (err == ESP_OK) {
    err = nvs_commit(handle);
  }
  nvs_close(handle);
  return err;
}

void PrintRecordHeader()
{
  printf(
    "B,seq,reset_reason,chip_rev,rtc_us,timer_us,i2c_err,ioe1_err,ioe1_attempts,pm1_err,"
    "ioe1_mode_before,ioe1_output_before,l3b_on_us,init_done_us,vin_mv,v5inout_mv,power_source,"
    "power_config,wake_source\n");
}

void PrintRecord(const BootRecord & r)
{
  printf(
    "B,%lu,%ld,%lu,%lld,%lld,%d,%d,%lu,%d,0x%04X,0x%04X,%lld,%lld,%ld,%ld,%ld,",
    static_cast<unsigned long>(r.seq), static_cast<long>(r.reset_reason),
    static_cast<unsigned long>(r.chip_revision), static_cast<long long>(r.rtc_us_at_entry),
    static_cast<long long>(r.timer_us_at_entry), static_cast<int>(r.power.i2c_err), r.power.ioe1_err,
    static_cast<unsigned long>(r.power.ioe1_attempts), r.power.pm1_err,
    static_cast<unsigned>(r.power.ioe1_mode_before), static_cast<unsigned>(r.power.ioe1_output_before),
    static_cast<long long>(r.power.l3b_on_us), static_cast<long long>(r.power.done_us),
    static_cast<long>(r.vin_mv), static_cast<long>(r.v5inout_mv), static_cast<long>(r.power_source));
  // 電源の設定と起動の理由は、ビットで読むので 16 進で出す
  if (r.power_config >= 0) {
    printf("0x%02lX,", static_cast<unsigned long>(r.power_config));
  } else {
    printf("-1,");
  }
  if (r.wake_source >= 0) {
    printf("0x%02lX\n", static_cast<unsigned long>(r.wake_source));
  } else {
    printf("-1\n");
  }
}

// 起動の記録を、新しい順に出す
void ShowHistory()
{
  nvs_handle_t handle = 0;
  const esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
  if (err != ESP_OK) {
    printf("no boot record (nvs_open: %s)\n", esp_err_to_name(err));
    return;
  }
  uint32_t seq = 0;
  nvs_get_u32(handle, NVS_KEY_SEQ, &seq);
  PrintRecordHeader();
  for (uint32_t i = 0; i < RECORD_SLOTS && i < seq; ++i) {
    const uint32_t target = seq - i;
    char key[8];
    SlotKey(target, key, sizeof(key));
    BootRecord record = {};
    size_t size = sizeof(record);
    // 大きさが違う記録（項目を変える前のもの）と、番号が合わない記録は飛ばす
    if (nvs_get_blob(handle, key, &record, &size) != ESP_OK || size != sizeof(record) || record.seq != target) {
      continue;
    }
    PrintRecord(record);
  }
  nvs_close(handle);
}

void ClearHistory()
{
  nvs_handle_t handle = 0;
  esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
  if (err == ESP_OK) {
    err = nvs_erase_all(handle);
    if (err == ESP_OK) {
      err = nvs_commit(handle);
    }
    nvs_close(handle);
  }
  printf("clear boot records: %s\n", esp_err_to_name(err));
}

void ScanI2c()
{
  if (power.bus() == nullptr) {
    printf("I2C is not available\n");
    return;
  }
  printf("I2C devices:");
  int found = 0;
  for (uint16_t addr = 0x08; addr <= 0x77; ++addr) {
    if (i2c_master_probe(power.bus(), addr, I2C_PROBE_TIMEOUT_MS) == ESP_OK) {
      printf(" 0x%02X", static_cast<unsigned>(addr));
      ++found;
    }
  }
  printf(" (%d found)\n", found);
}

void PrintValue(const char * name, int err, long value, const char * unit)
{
  if (err == 0) {
    printf("%s: %ld %s\n", name, value, unit);
  } else {
    printf("%s: ERR %d\n", name, err);
  }
}

void PrintHex(const char * name, int err, unsigned value)
{
  if (err == 0) {
    printf("%s: 0x%04X\n", name, value);
  } else {
    printf("%s: ERR %d\n", name, err);
  }
}

void PrintPower()
{
  esp_chip_info_t chip = {};
  esp_chip_info(&chip);
  printf("chip revision: v%u.%u\n", static_cast<unsigned>(chip.revision / 100),
    static_cast<unsigned>(chip.revision % 100));

  if (power.pm1_ok()) {
    M5PM1 & pm1 = power.pm1();
    uint16_t mv = 0;
    int err = static_cast<int>(pm1.readVin(&mv));
    PrintValue("PM1 VIN", err, mv, "mV");
    err = static_cast<int>(pm1.read5VInOut(&mv));
    PrintValue("PM1 5V in/out", err, mv, "mV");
    err = static_cast<int>(pm1.readVbat(&mv));
    PrintValue("PM1 VBAT", err, mv, "mV");
    m5pm1_pwr_src_t source = M5PM1_PWR_SRC_UNKNOWN;
    err = static_cast<int>(pm1.getPowerSource(&source));
    PrintValue("PM1 power source", err, static_cast<long>(source), "(0: 5V in, 1: 5V in/out, 2: battery, 3: unknown)");
    uint8_t config = 0;
    err = static_cast<int>(pm1.getPowerConfig(&config));
    PrintHex("PM1 power config", err, config);
    bool disabled = false;
    err = static_cast<int>(pm1.getDoubleOffDisable(&disabled));
    PrintValue("PM1 double-click power-off disabled", err, disabled ? 1 : 0, "");
  } else {
    printf("PM1: not initialized\n");
  }

  if (power.ioe1_ok()) {
    M5IOE1 & ioe1 = power.ioe1();
    uint16_t reg = 0;
    int err = static_cast<int>(ioe1.getModeReg(&reg));
    PrintHex("IOE1 mode", err, reg);
    err = static_cast<int>(ioe1.getOutputReg(&reg));
    PrintHex("IOE1 output", err, reg);
  } else {
    printf("IOE1: not initialized\n");
  }
}

void SetDoubleOffDisable(bool disable)
{
  if (!power.pm1_ok()) {
    printf("PM1: not initialized\n");
    return;
  }
  const int err = static_cast<int>(power.pm1().setDoubleOffDisable(disable));
  bool disabled = false;
  const int read_err = static_cast<int>(power.pm1().getDoubleOffDisable(&disabled));
  printf("set: %d, ", err);
  PrintValue("PM1 double-click power-off disabled", read_err, disabled ? 1 : 0, "");
}

void SetBoost(bool enable)
{
  if (!power.pm1_ok()) {
    printf("PM1: not initialized\n");
    return;
  }
  const int err = static_cast<int>(power.pm1().setBoostEnable(enable));
  uint8_t config = 0;
  const int read_err = static_cast<int>(power.pm1().getPowerConfig(&config));
  printf("set: %d, ", err);
  PrintHex("PM1 power config", read_err, config);
}

void PrintHelp()
{
  printf(
    "commands:\n"
    "  b          boot records, newest first (ioe1_err / pm1_err %d = not run)\n"
    "  B          clear boot records\n"
    "  s          scan I2C (0x08-0x77)\n"
    "  p          power status (PM1, IOE1, chip revision)\n"
    "  l <0|1>    L3B (M5-Bus 3.3V) off / on\n"
    "  g <0|1>    G39 (M5-Bus pin 21) low / high\n"
    "  d <0|1>    double-click power-off: enable / disable\n"
    "  o <0|1>    PM1 5V boost output off / on\n"
    "  i <sec>    read IMU at 1 kHz and print statistics (1-%ld s, any key to stop)\n"
    "  r <sec>    read IMU at 1 kHz and print raw CSV (1-%ld s)\n"
    "  c <ctrl1_xl> <ctrl2_g> [<reg> <val>]...  IMU registers for the next i / r (hex)\n"
    "  h          this help\n",
    BoardPowerReport::NOT_RUN, IMU_STATS_MAX_S, IMU_RAW_MAX_S);
}

void Dispatch(const char * line)
{
  char cmd = 0;
  long arg = 0;
  const int n = sscanf(line, " %c %ld", &cmd, &arg);
  if (n < 1) {
    return;
  }
  const bool has_switch = n == 2 && (arg == 0 || arg == 1);
  switch (cmd) {
    case 'b':
      ShowHistory();
      return;
    case 'B':
      ClearHistory();
      return;
    case 's':
      ScanI2c();
      return;
    case 'p':
      PrintPower();
      return;
    case 'l':
      if (has_switch) {
        printf("L3B %s: %s\n", arg == 1 ? "on" : "off", power.SetL3b(arg == 1) ? "ok" : "FAILED");
        return;
      }
      break;
    case 'g':
      if (has_switch) {
        gpio_set_level(board::MARKER_PIN, static_cast<uint32_t>(arg));
        printf("G39 %s\n", arg == 1 ? "high" : "low");
        return;
      }
      break;
    case 'd':
      if (has_switch) {
        SetDoubleOffDisable(arg == 1);
        return;
      }
      break;
    case 'o':
      if (has_switch) {
        SetBoost(arg == 1);
        return;
      }
      break;
    case 'i':
      if (n == 2 && arg >= 1 && arg <= IMU_STATS_MAX_S) {
        bringup::RunImuStats(power.bus(), static_cast<int>(arg));
        return;
      }
      break;
    case 'r':
      if (n == 2 && arg >= 1 && arg <= IMU_RAW_MAX_S) {
        bringup::RunImuRaw(power.bus(), static_cast<int>(arg));
        return;
      }
      break;
    case 'c': {
        // IMU の設定を差し替える: c <CTRL1_XL> <CTRL2_G> [<レジスタ> <値>]...（16 進）
        unsigned long v[10] = {};
        const int count = sscanf(line, " %*c %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx", &v[0], &v[1], &v[2], &v[3],
            &v[4], &v[5], &v[6], &v[7], &v[8], &v[9]);
        if (count >= 2 && count % 2 == 0) {
          uint8_t extra[8] = {};
          for (int i = 2; i < count; ++i) {
            extra[i - 2] = static_cast<uint8_t>(v[i]);
          }
          bringup::SetImuConfig(static_cast<uint8_t>(v[0]), static_cast<uint8_t>(v[1]), extra, (count - 2) / 2);
          return;
        }
        break;
      }
    default:
      break;
  }
  PrintHelp();
}

}  // namespace

extern "C" void app_main(void)
{
  // 最初に G39 を High にする。LED をつなげば「ファームウェアが動いた」目印になる
  gpio_set_level(board::MARKER_PIN, 1);
  gpio_config_t marker_config = {};
  marker_config.pin_bit_mask = 1ULL << board::MARKER_PIN;
  marker_config.mode = GPIO_MODE_OUTPUT;
  gpio_config(&marker_config);

  BootRecord record = {};
  record.rtc_us_at_entry = static_cast<int64_t>(esp_rtc_get_time_us());
  record.timer_us_at_entry = esp_timer_get_time();

  record.power = power.Init();

  // ここから先は、3.3V を入れたあと。起動の時間には入らない
  record.reset_reason = static_cast<int32_t>(esp_reset_reason());
  esp_chip_info_t chip = {};
  esp_chip_info(&chip);
  record.chip_revision = chip.revision;
  record.vin_mv = -1;
  record.v5inout_mv = -1;
  record.power_source = -1;
  record.power_config = -1;
  record.wake_source = -1;
  if (power.pm1_ok()) {
    uint8_t reg = 0;
    if (power.pm1().getPowerConfig(&reg) == M5PM1_OK) {
      record.power_config = reg;
    }
    // 読んだら消す。消さないと、前の起動の理由が次の記録にも残る
    if (power.pm1().getWakeSource(&reg, M5PM1_CLEAN_ALL) == M5PM1_OK) {
      record.wake_source = reg;
    }
    uint16_t mv = 0;
    if (power.pm1().readVin(&mv) == M5PM1_OK) {
      record.vin_mv = mv;
    }
    if (power.pm1().read5VInOut(&mv) == M5PM1_OK) {
      record.v5inout_mv = mv;
    }
    m5pm1_pwr_src_t source = M5PM1_PWR_SRC_UNKNOWN;
    if (power.pm1().getPowerSource(&source) == M5PM1_OK) {
      record.power_source = static_cast<int32_t>(source);
    }
  }
  const esp_err_t save_err = SaveBootRecord(record);

  usb_serial_jtag_driver_config_t usb_config = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
  usb_config.tx_buffer_size = 4096;  // r の CSV をまとめて出す
  ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb_config));
  usb_serial_jtag_vfs_use_driver();
  setvbuf(stdin, nullptr, _IONBF, 0);

  printf("\nbringup test\n");
  if (save_err != ESP_OK) {
    printf("boot record was not saved: %s\n", esp_err_to_name(save_err));
  }
  PrintRecordHeader();
  PrintRecord(record);
  PrintHelp();

  char line[64];
  bool prompt = true;  // USB をつないでいない間は読み出しが失敗し続けるので、プロンプトは 1 回だけ出す
  while (true) {
    if (prompt) {
      printf("> ");
      fflush(stdout);
      prompt = false;
    }
    if (fgets(line, sizeof(line), stdin) == nullptr) {
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    Dispatch(line);
    prompt = true;
  }
}

#endif  // GAMMA_BRINGUP_TEST
