// CoreP4X の立ち上げ確認アプリ（設計書 docs/superpowers/specs/2026-12-07-corep4x-bringup-design.md）
//
// 通常の app_main の代わりに動く。起動のたびに、時刻と電源の初期化の結果を NVS に記録し、
// USB コンソールからの 1 行のコマンドで、記録の読み出し、I2C の走査、電源の状態、IMU の読み出し、音の再生、
// 画面の確認を行う。
// USB をつながずに 5V だけで起動した回も、あとから USB をつないで b で読める。

#ifdef GAMMA_BRINGUP_TEST

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include <dirent.h>
#include <driver/gpio.h>
#include <driver/i2c_master.h>
#include <driver/usb_serial_jtag.h>
#include <driver/usb_serial_jtag_vfs.h>
#include <esp_chip_info.h>
#include <esp_heap_caps.h>
#include <esp_rtc_time.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs.h>
#include <nvs_flash.h>
#include <strings.h>

#include <rabcl_esp32/sound_player.hpp>
#include <rabcl_m5/corep4x/board_power.hpp>
#include <rabcl_m5/corep4x/display.hpp>
#include <rabcl_m5/corep4x/pins.hpp>

#include "board.hpp"
#include "bringup_attitude.hpp"
#include "bringup_imu.hpp"
#include "demo_home.hpp"
#include "display_table.hpp"
#include "home_data.hpp"
#include "settings.hpp"
#include "settings_nvs.hpp"
#include "sound_table.hpp"
#include "ui.hpp"
#include "ui_table.hpp"

namespace
{

using rabcl_esp32::SOUND_PATH_MAX;

constexpr const char * NVS_NAMESPACE = "bringup";
constexpr const char * NVS_KEY_SEQ = "seq";
constexpr uint32_t RECORD_SLOTS = 16;  // 残す起動の記録の数。古いものから上書きする
constexpr int I2C_PROBE_TIMEOUT_MS = 20;
constexpr long IMU_STATS_MAX_S = 3600;
constexpr long ATTITUDE_TIME_CONSTANT_MAX_MS = 10000;
constexpr long IMU_RAW_MAX_S = 10;
constexpr size_t SOUND_LIST_MAX = 64;  // n で順に鳴らすファイルの数の上限

// 起動 1 回ぶんの記録。NVS に blob で置くので、項目を変えたら古い記録は大きさが合わずに読み飛ばされる
struct BootRecord
{
  uint32_t seq;               // 通し番号（1 から）
  int32_t reset_reason;       // esp_reset_reason()
  uint32_t chip_revision;     // esp_chip_info の revision（300 = v3.0、301 = v3.1）
  int64_t rtc_us_at_entry;    // app_main の入口での esp_rtc_get_time_us()
  int64_t timer_us_at_entry;  // app_main の入口での esp_timer_get_time()
  rabcl_m5::corep4x::BoardPowerReport power;
  int32_t vin_mv;             // M5PM1::readVin。読めなければ -1
  int32_t v5inout_mv;         // M5PM1::read5VInOut。読めなければ -1
  int32_t power_source;       // M5PM1::getPowerSource。読めなければ -1
  int32_t power_config;       // M5PM1::getPowerConfig（bit3 が 5V の昇圧出力）。読めなければ -1
  int32_t wake_source;        // M5PM1::getWakeSource（bit1 入力の挿入、bit2 電源ボタン、bit6 5V の入出力の挿入）。読めなければ -1
};

rabcl_m5::corep4x::BoardPower power;
rabcl_esp32::SoundPlayer * sound = nullptr;  // app_main で作る。作れなければ nullptr のまま
rabcl_m5::corep4x::Display * display = nullptr;    // app_main で作る。作れなければ nullptr のまま
const uint8_t * boot_image = nullptr;  // 起動の絵。無ければ nullptr
Settings settings(MakeNvsSettingsStore("ui"));  // 起動の記録とは別の名前空間に保存する
Ui * ui = nullptr;              // u で作る。始めたあとは、画面を LVGL が描く
std::atomic<int> ui_demo{0};    // 1 ならホームに試しの値を出す。0 なら何も入れない（データが来ていないときの見え方）

// n で順に鳴らすファイルの一覧（SOUND_DIR からの相対パス）
char sound_list[SOUND_LIST_MAX][SOUND_PATH_MAX];
size_t sound_list_count = 0;
size_t sound_list_next = 0;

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
    err = static_cast<int>(ioe1.getInputReg(&reg));
    PrintHex("IOE1 input", err, reg);
    err = static_cast<int>(ioe1.getDriveReg(&reg));
    PrintHex("IOE1 drive", err, reg);
    bool inserted = false;
    if (power.ReadSdDetect(&inserted)) {
      printf("microSD detect: %d (1: card inserted)\n", inserted ? 1 : 0);
    } else {
      printf("microSD detect: read failed\n");
    }
  } else {
    printf("IOE1: not initialized\n");
  }

  if (sound != nullptr) {
    const rabcl_esp32::SoundStatus status = sound->status();
    printf("sound: codec=%d sd=%d warning=%d from_file=%d played=%lu failed=%lu stack_free=%lu\n",
      status.codec_ok ? 1 : 0, status.sd_mounted ? 1 : 0, status.warning_on ? 1 : 0,
      status.warning_from_file ? 1 : 0, static_cast<unsigned long>(status.files_played),
      static_cast<unsigned long>(status.files_failed), static_cast<unsigned long>(status.stack_free_bytes));
  } else {
    printf("sound: not started\n");
  }

  if (display != nullptr) {
    const rabcl_m5::corep4x::DisplayStatus status = display->status();
    printf("display: ok=%d failed=%d shown_ms=%ld stack_free=%lu\n", status.ok ? 1 : 0, status.failed ? 1 : 0,
      status.shown_us < 0 ? -1L : static_cast<long>(status.shown_us / 1000),
      static_cast<unsigned long>(status.stack_free_bytes));
  } else {
    printf("display: not started\n");
  }

  if (ui != nullptr) {
    const UiStatus status = ui->status();
    printf("ui: started=%d touch=%d failed=%d screen=%d fps=%lu draw_ms=%lu render_ms=%lu stack_free=%lu\n",
      status.started ? 1 : 0, status.touch ? 1 : 0, status.failed ? 1 : 0, static_cast<int>(status.screen),
      static_cast<unsigned long>(status.fps),
      static_cast<unsigned long>(status.draw_ms_max), static_cast<unsigned long>(status.render_ms_max),
      static_cast<unsigned long>(status.stack_free_bytes));
  } else {
    printf("ui: not started\n");
  }

  // 効いている設定の値（保存の鍵 = 小数の桁ぶん 10 倍した整数）。u の前は、既定の値
  printf("settings:");
  for (size_t i = 0; i < SETTING_COUNT; ++i) {
    const SettingId id = static_cast<SettingId>(i);
    printf(" %s=%ld", Settings::Item(id).key, static_cast<long>(settings.applied_raw(id)));
  }
  printf("\n");

  // 空きメモリ。min は、起動してからの最小
  printf("heap: internal=%lu (min %lu) spiram=%lu (min %lu)\n",
    static_cast<unsigned long>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
    static_cast<unsigned long>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
    static_cast<unsigned long>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
    static_cast<unsigned long>(heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM)));
}

// SOUND_DIR の下のフォルダ sub にある .wav を、一覧に足す
void AddSoundFiles(const char * sub)
{
  char dir_path[96];
  snprintf(dir_path, sizeof(dir_path), "%s/%s", SOUND_DIR, sub);
  DIR * dir = opendir(dir_path);
  if (dir == nullptr) {
    return;
  }
  while (sound_list_count < SOUND_LIST_MAX) {
    const struct dirent * entry = readdir(dir);
    if (entry == nullptr) {
      break;
    }
    const size_t length = strlen(entry->d_name);
    if (entry->d_name[0] == '.' || length < 5 || strcasecmp(entry->d_name + length - 4, ".wav") != 0) {
      continue;
    }
    const int written = snprintf(sound_list[sound_list_count], SOUND_PATH_MAX, "%s/%s", sub, entry->d_name);
    if (written > 0 && static_cast<size_t>(written) < SOUND_PATH_MAX) {
      ++sound_list_count;
    } else {
      printf("skipped (path is longer than %u characters): %s/%s\n", static_cast<unsigned>(SOUND_PATH_MAX - 1), sub,
        entry->d_name);
    }
  }
  if (sound_list_count >= SOUND_LIST_MAX && readdir(dir) != nullptr) {
    printf("more than %u files, the rest are skipped\n", static_cast<unsigned>(SOUND_LIST_MAX));
  }
  closedir(dir);
}

// microSD の音を、押すたびに 1 つずつ順に鳴らす。一覧は、最初に見つかったときに 1 回だけ作る
void PlayNextFile()
{
  if (sound == nullptr) {
    printf("sound: not started\n");
    return;
  }
  if (sound_list_count == 0) {
    AddSoundFiles("voice");
    AddSoundFiles("se");
    qsort(sound_list, sound_list_count, SOUND_PATH_MAX, [](const void * a, const void * b) {
        return strcmp(static_cast<const char *>(a), static_cast<const char *>(b));
      });
    sound_list_next = 0;
  }
  if (sound_list_count == 0) {
    printf("no .wav files in %s/voice and %s/se\n", SOUND_DIR, SOUND_DIR);
    return;
  }
  const char * path = sound_list[sound_list_next];
  if (!sound->Play(path)) {
    // 次へ進めない。もう一度 n を押すと、同じファイルを試す
    printf("[%u/%u] %s (busy or duplicated)\n", static_cast<unsigned>(sound_list_next + 1),
      static_cast<unsigned>(sound_list_count), path);
    return;
  }
  printf("[%u/%u] %s\n", static_cast<unsigned>(sound_list_next + 1), static_cast<unsigned>(sound_list_count), path);
  sound_list_next = (sound_list_next + 1) % sound_list_count;
}

// 画面に確認用の絵を出す。0 起動の絵（無ければ黒）、1 色の帯、2 白、3 黒
esp_err_t ShowTestPattern(long id)
{
  if (display == nullptr) {
    return ESP_ERR_INVALID_STATE;
  }
  switch (id) {
    case 0:
      return boot_image != nullptr ? display->Draw(boot_image) : display->Fill(0x0000);
    case 2:
      return display->Fill(0xFFFF);
    case 3:
      return display->Fill(0x0000);
    default:
      break;
  }
  // 色の帯。バッファの左から、幅 96 ずつ 赤、緑、青、白、黒。色の順番とバイトの順番を見る。
  // バッファの左上に 48 × 48 の白い四角を置く。画面のどの角に出るかで、向きを見る
  constexpr uint16_t BAR_COLORS[] = {0xF800, 0x07E0, 0x001F, 0xFFFF, 0x0000};
  constexpr size_t BAR_COUNT = sizeof(BAR_COLORS) / sizeof(BAR_COLORS[0]);
  constexpr size_t MARK_SIZE = 48;
  const size_t width = rabcl_m5::corep4x::LCD_H_RES;
  const size_t height = rabcl_m5::corep4x::LCD_V_RES;
  const size_t bar_width = width / BAR_COUNT;
  uint16_t * pixels = static_cast<uint16_t *>(
    heap_caps_malloc(width * height * sizeof(uint16_t), MALLOC_CAP_SPIRAM));
  if (pixels == nullptr) {
    return ESP_ERR_NO_MEM;
  }
  for (size_t y = 0; y < height; ++y) {
    for (size_t x = 0; x < width; ++x) {
      const size_t bar = x / bar_width < BAR_COUNT ? x / bar_width : BAR_COUNT - 1;
      const bool mark = x < MARK_SIZE && y < MARK_SIZE;
      pixels[y * width + x] = mark ? 0xFFFF : BAR_COLORS[bar];
    }
  }
  const esp_err_t err = display->Draw(reinterpret_cast<const uint8_t *>(pixels));
  heap_caps_free(pixels);
  return err;
}

// 操作画面（ホーム）を始める。demo が true なら、試しの値を出す。2 回目からは、値の出し方だけを切り替える。
// 起動の絵を出してから 1.5 秒たつまでは、ホームに切り替わらない
esp_err_t StartUi(bool demo)
{
  ui_demo = demo ? 1 : 0;
  if (ui != nullptr) {
    return ESP_OK;
  }
  if (display == nullptr || sound == nullptr) {
    return ESP_ERR_INVALID_STATE;
  }
  const UiConfig config = MakeUiConfig(power, *sound, *display, [](HomeData & data) {
        if (ui_demo != 0) {
          FillDemoHome(static_cast<uint32_t>(esp_timer_get_time() / 1000), data);
        }
      });
  // 保存してある設定は、ここで読む（u を送るまでは、起動の流れを、操作画面を入れる前と同じにしておく）
  LoadSettings(settings);
  ui = new (std::nothrow) Ui(config, settings);
  if (ui == nullptr) {
    return ESP_ERR_NO_MEM;
  }
  return ui->Start();
}

// i と e の実行中に押されたキー。a と w は、測定を止めずに音を鳴らす（鳴らしながら IMU の周期を測るため）
bool OnImuKey(char key)
{
  if (sound == nullptr) {
    return false;
  }
  if (key == 'a') {
    PlaySound(*sound, Sound::BOOT);
    return true;
  }
  if (key == 'w') {
    sound->SetWarning(!sound->status().warning_on);
    return true;
  }
  return false;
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
    "  p          power status (PM1, IOE1, chip revision), sound status and display status\n"
    "  l <0|1>    L3B (M5-Bus 3.3V) off / on\n"
    "  g <0|1>    G39 (M5-Bus pin 21) low / high\n"
    "  d <0|1>    double-click power-off: enable / disable\n"
    "  o <0|1>    PM1 5V boost output off / on\n"
    "  i <sec>    read IMU at 1 kHz and print statistics (1-%ld s; a / w play sounds, any other key stops)\n"
    "  r <sec>    read IMU at 1 kHz and print raw CSV (1-%ld s)\n"
    "  e <sec> [<ms>]  estimate attitude and print it at 10 Hz (1-%ld s; time constant 0-%ld ms, 0 = gyro only;\n"
    "             a / w play sounds, any other key stops)\n"
    "  c <ctrl1_xl> <ctrl2_g> [<reg> <val>]...  IMU registers for the next i / r (hex)\n"
    "  a          play the boot voice\n"
    "  w <0|1>    warning sound off / on\n"
    "  n          play the next file in sound/voice and sound/se on the microSD\n"
    "  v <0-100>  volume\n"
    "  k <0-100>  LCD backlight\n"
    "  t <0-3>    LCD test picture (0: boot image, 1: color bars, 2: white, 3: black; not after u)\n"
    "  u <1-2>    start the UI (home). 1 = no data, 2 = demo values. the picture commands stop working\n"
    "  h          this help\n",
    rabcl_m5::corep4x::BoardPowerReport::NOT_RUN, IMU_STATS_MAX_S, IMU_RAW_MAX_S, IMU_STATS_MAX_S, ATTITUDE_TIME_CONSTANT_MAX_MS);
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
        // 測定の中の w で警告の入り切りが変わっていたら、始める前の状態に戻して抜ける
        const bool warning_before = sound != nullptr && sound->status().warning_on;
        bringup::RunImuStats(power.bus(), static_cast<int>(arg), OnImuKey);
        if (sound != nullptr && sound->status().warning_on != warning_before) {
          sound->SetWarning(warning_before);
        }
        return;
      }
      break;
    case 'a':
      if (sound == nullptr) {
        printf("sound: not started\n");
      } else if (!PlaySound(*sound, Sound::BOOT)) {
        printf("busy or duplicated\n");
      }
      return;
    case 'w':
      if (has_switch) {
        if (sound == nullptr) {
          printf("sound: not started\n");
        } else {
          sound->SetWarning(arg == 1);
          printf("warning %s\n", arg == 1 ? "on" : "off");
        }
        return;
      }
      break;
    case 'n':
      PlayNextFile();
      return;
    case 'v':
      if (n == 2 && arg >= 0 && arg <= 100) {
        if (sound == nullptr) {
          printf("sound: not started\n");
        } else {
          sound->SetVolume(static_cast<int>(arg));
          printf("volume %ld\n", arg);
        }
        return;
      }
      break;
    case 'k':
      if (n == 2 && arg >= 0 && arg <= 100) {
        if (display == nullptr) {
          printf("display: not started\n");
        } else {
          printf("backlight %ld: %s\n", arg, esp_err_to_name(display->SetBacklight(static_cast<uint8_t>(arg))));
        }
        return;
      }
      break;
    case 't':
      if (n == 2 && arg >= 0 && arg <= 3) {
        printf("picture %ld: %s\n", arg, esp_err_to_name(ShowTestPattern(arg)));
        return;
      }
      break;
    case 'e': {
        // e <秒> [時定数 ms]。時定数を省くと、既定の値
        long seconds = 0;
        long time_constant_ms = -1;
        const int count = sscanf(line, " %*c %ld %ld", &seconds, &time_constant_ms);
        const bool time_constant_ok = count == 1 ||
          (count == 2 && time_constant_ms >= 0 && time_constant_ms <= ATTITUDE_TIME_CONSTANT_MAX_MS);
        if (count >= 1 && seconds >= 1 && seconds <= IMU_STATS_MAX_S && time_constant_ok) {
          // 測定の中の w で警告の入り切りが変わっていたら、始める前の状態に戻して抜ける
          const bool warning_before = sound != nullptr && sound->status().warning_on;
          bringup::RunAttitude(power.bus(), static_cast<int>(seconds),
            count == 2 ? static_cast<float>(time_constant_ms) * 0.001f : -1.0f, OnImuKey);
          if (sound != nullptr && sound->status().warning_on != warning_before) {
            sound->SetWarning(warning_before);
          }
          return;
        }
        break;
      }
    case 'u':
      if (n == 2 && arg >= 1 && arg <= 2) {
        printf("ui %ld: %s\n", arg, esp_err_to_name(StartUi(arg == 2)));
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

  // 音。コーデックの電源を入れて、再生のタスクを始める。初期化はタスクの中で進むので、ここでは待たない
  power.SetAudioPower(true);
  static rabcl_esp32::SoundPlayer player(MakeSoundPlayerConfig(power));
  if (player.Start() == ESP_OK) {
    sound = &player;
  }

  // 画面。初期化はタスクの中で進むので、ここでは待たない
  const rabcl_m5::corep4x::DisplayConfig display_config = MakeDisplayConfigWithBootImage(power);
  static rabcl_m5::corep4x::Display screen(display_config);
  if (screen.Start() == ESP_OK) {
    display = &screen;
    if (display_config.boot_image_bytes == static_cast<size_t>(rabcl_m5::corep4x::LCD_H_RES) * rabcl_m5::corep4x::LCD_V_RES * 2) {
      boot_image = display_config.boot_image;
    }
  }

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
