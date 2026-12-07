# CoreP4X のビルド環境と立ち上げ確認アプリ Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** CoreP4X（ESP32-P4、チップの版 v3.x）向けに PlatformIO でビルドが通り、電源の初期化と立ち上げ確認アプリが入った状態にする。

**Architecture:** `gamma_turret_fw` と同じ PlatformIO + ESP-IDF の構成。電源 IC と IO エキスパンダは M5Stack の公式ライブラリ（git submodule）で初期化し、`BoardPower` にまとめる。立ち上げ確認アプリは、`-DGAMMA_BRINGUP_TEST` で通常の `app_main` と差し替わる別の環境にする。

**Tech Stack:** PlatformIO、pioarduino 55.03.312（ESP-IDF 5.5.5）、C++17、M5PM1 1.0.7、M5IOE1 1.0.9。

**Spec:** [docs/superpowers/specs/2026-12-07-corep4x-bringup-design.md](../specs/2026-12-07-corep4x-bringup-design.md)

## Global Constraints

- `pio run` は PowerShell から実行する（Git Bash からだと ESP-IDF が止まる）。2 つのビルドを同時に走らせない。pio は `~/.platformio/penv/Scripts/pio.exe`
- 単体テストは無い。各タスクの確認は `pio run` が `[SUCCESS]` で終わることと、このリポジトリのソース（`src/`）から警告が出ないこと
- 実機は無い。書き込みと台上の確認は、この計画に入れない
- C++ の書き方: 定数は `UPPER_SNAKE_CASE`、関数は `PascalCase`、変数は `snake_case`、メンバ変数は末尾に `_`。関数とクラスの `{` は次の行、`Type & name`、インデント 2。名前空間の別名（`namespace x = a::b;`）は使わない
- `#include` は、外部が `<...>`、このリポジトリのヘッダが `"..."`。C++ 標準 → ESP-IDF / FreeRTOS → 他リポジトリ（M5PM1、M5IOE1）→ 自分の順で、グループを空行で分ける。`.cpp` は対応するヘッダを先頭に置く
- 改行コードは LF
- ファイルに入れないもの: メールアドレス、PC のユーザー名、ホスト名、ローカルの絶対パス、タスク管理のリポジトリ名と Issue 番号、使用機体の名前
- コミットは、タスクの途中ではしない。全タスクが終わってからユーザーに見せ、承認のあとで Task 6 のとおりにコミットする。作業は `main` で行う（`gamma_turret_fw` と同じ）
- `gamma_turret_fw` のファイルは変えない（読むだけ）

## Review Focus

この計画のタスクには自動テストが無い。実機が届いたときに困りやすい順に、レビューで見る点を並べる。

1. I2C が応答しない（IC が居ない、アドレスが違う）ときに、`BoardPower::Init` が止まらずに戻り、起動の記録に失敗が残るか
2. `i` の 1 kHz の読み出し中に I2C のエラーが続いても、タスクが固まらずに終わり、エラーの回数が集計に出るか
3. NVS が空、または壊れている（記録の大きさが違う）ときに、`b` と起動時の記録が落ちないか
4. コマンドの引数が無い、範囲の外（`i 0`、`r 100`、`l 2`）のときに、何もせずに使い方を出すか
5. `r` のバッファが確保できないときに、落ちずにエラーを出してやめるか

---

### Task 1: ビルド環境

**Files:**
- Create: `.gitignore`、`LICENSE`、`platformio.ini`、`CMakeLists.txt`、`sdkconfig.defaults`、`boards/m5stack-corep4x.json`、`src/CMakeLists.txt`、`src/board.hpp`、`src/main.cpp`
- Create: `.gitmodules`、`components/M5PM1`、`components/M5IOE1`（`git submodule add`）

**Interfaces:**
- Produces: 環境 `corep4x` と `bringup_test`。`src/board.hpp` の名前空間 `board` の定数（下の表）。マクロ `GAMMA_BRINGUP_TEST`

- [ ] **Step 1: `.gitignore` と `LICENSE` を置く**

`gamma_turret_fw` の `.gitignore` と `LICENSE` と同じ内容にする（`LICENSE` は MIT、`Copyright (c) 2026 Rabbits Robotics`）。

- [ ] **Step 2: submodule を足す**

```bash
git submodule add https://github.com/m5stack/M5PM1.git components/M5PM1
git -C components/M5PM1 checkout be9a5456c007c333e7ac963f33bfde1ffa5d82ee
git submodule add https://github.com/m5stack/M5IOE1.git components/M5IOE1
git -C components/M5IOE1 checkout 846eec7d05e25c09013be2acdb8804487f48a62e
git add components/M5PM1 components/M5IOE1
```

Expected: `git submodule status` が `be9a545...` と `846eec7...` を出す。

- [ ] **Step 3: `platformio.ini`**

冒頭のコメントは `gamma_turret_fw/platformio.ini` の 1〜5 行目と同じ趣旨で書く（pioarduino を使う理由、55.03.312 = ESP-IDF 5.5.5、platform と Core の版は対で使う）。

```ini
[platformio]
default_envs = corep4x
boards_dir = boards

[env:corep4x]
platform = https://github.com/pioarduino/platform-espressif32/releases/download/55.03.312/platform-espressif32.zip
board = m5stack-corep4x
framework = espidf
monitor_speed = 115200
build_flags =
    -std=gnu++17

; 立ち上げ確認アプリ。通常の app_main は起動せず、USB コンソールから電源と IMU を確かめる
; pio run -e bringup_test -t upload → pio device monitor。コマンドは h
[env:bringup_test]
extends = env:corep4x
build_flags =
    ${env:corep4x.build_flags}
    -DGAMMA_BRINGUP_TEST
```

- [ ] **Step 4: `CMakeLists.txt`、`sdkconfig.defaults`、ボード定義**

`CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.16.0)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(gamma_turret_p4x_fw)
```

`sdkconfig.defaults`: 設計書の「ビルド環境」の表にある 6 つの設定を書く。設定の上に、表の「理由」をコメントで付ける。

```
CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y
CONFIG_ESPTOOLPY_HEADER_FLASHSIZE_UPDATE=y
CONFIG_ESP32P4_REV_MIN_300=y
CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y
CONFIG_ESP_CONSOLE_SECONDARY_NONE=y
CONFIG_ESP_MAIN_TASK_STACK_SIZE=8192
```

`boards/m5stack-corep4x.json`: `~/.platformio/platforms/espressif32/boards/esp32-p4_r3.json` を写し、次だけ変える。

| キー | 値 |
|---|---|
| `frameworks` | `["espidf", "arduino"]` |
| `name` | `M5Stack CoreP4X (ESP32-P4NRW32X, 16MB Flash / 32MB PSRAM)` |
| `url` | `https://docs.m5stack.com/en/core/CoreP4X` |
| `vendor` | `M5STACK` |

`build.chip_variant` は `esp32p4` のまま。

- [ ] **Step 5: `src/board.hpp`**

インクルードガードは `GAMMA_TURRET_P4X_FW__BOARD_HPP_`。名前空間 `board`。各定数に、設計書の表の「内容」をコメントで付ける。

| 定数 | 型 | 値 |
|---|---|---|
| `I2C_PORT` | `i2c_port_num_t` | `I2C_NUM_0` |
| `I2C_SDA_PIN` | `gpio_num_t` | `GPIO_NUM_11` |
| `I2C_SCL_PIN` | `gpio_num_t` | `GPIO_NUM_9` |
| `PM1_I2C_ADDR` | `uint8_t` | `0x6E` |
| `PM1_I2C_HZ` | `uint32_t` | `100000` |
| `IOE1_I2C_ADDR` | `uint8_t` | `0xFF` |
| `IOE1_I2C_HZ` | `uint32_t` | `400000` |
| `IMU_I2C_ADDR` | `uint8_t` | `0x6A` |
| `IMU_I2C_HZ` | `uint32_t` | `400000` |
| `IOE1_L3B_EN_PIN` | `uint8_t` | `M5IOE1_PIN_12` |
| `MARKER_PIN` | `gpio_num_t` | `GPIO_NUM_39` |

- [ ] **Step 6: `src/CMakeLists.txt` と `src/main.cpp`**

```cmake
idf_component_register(SRCS "main.cpp"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_usb_serial_jtag esp_hw_support
                                esp_timer nvs_flash M5PM1 M5IOE1)
```

`src/main.cpp`: 全体を `#ifndef GAMMA_BRINGUP_TEST` で囲む。`extern "C" void app_main(void)` は、`ESP_LOGI` で 1 行出して、`vTaskDelay(pdMS_TO_TICKS(1000))` のループに入る。

- [ ] **Step 7: ビルドして確かめる**

Run（PowerShell）: `& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e corep4x`
Expected: `[SUCCESS]`

Run: `Select-String -Path sdkconfig.corep4x -Pattern "CONFIG_ESP32P4_REV_MIN_300=y","CONFIG_ESP32P4_SELECTS_REV_LESS_V3","CONFIG_ESPTOOLPY_FLASHSIZE=","CONFIG_FREERTOS_UNICORE"`
Expected: `CONFIG_ESP32P4_REV_MIN_300=y`、`# CONFIG_ESP32P4_SELECTS_REV_LESS_V3 is not set`、`CONFIG_ESPTOOLPY_FLASHSIZE="16MB"`、`# CONFIG_FREERTOS_UNICORE is not set`

Run: `git status --short`
Expected: `managed_components/`、`dependencies.lock`、`sdkconfig.corep4x`、`.pio/` が出ない（`.gitignore` が効いている）

### Task 2: 電源の初期化（`BoardPower`）

**Files:**
- Create: `src/board_power.hpp`、`src/board_power.cpp`
- Modify: `src/CMakeLists.txt`（`SRCS` に `board_power.cpp`）、`src/main.cpp`

**Interfaces:**
- Consumes: `board::` の定数（Task 1）
- Produces:

```cpp
struct BoardPowerReport
{
  esp_err_t i2c_err;            // I2C バスの生成
  int ioe1_err;                 // M5IOE1::begin の戻り値（0 が成功）
  int pm1_err;                  // M5PM1::begin の戻り値（0 が成功）
  uint16_t ioe1_mode_before;    // 触る前の方向レジスタ。読めなければ 0xFFFF
  uint16_t ioe1_output_before;  // 触る前の出力レジスタ。読めなければ 0xFFFF
  int64_t l3b_on_us;            // L3B を入れ終えた時刻（esp_timer_get_time）。入れられなければ -1
  int64_t done_us;              // Init を抜ける時刻
};

class BoardPower
{
public:
  BoardPowerReport Init();
  bool SetL3b(bool on);  // 書いたあと出力レジスタを読み戻し、そのとおりなら true
  i2c_master_bus_handle_t bus() const;  // Init が失敗していれば nullptr
  M5PM1 & pm1();
  M5IOE1 & ioe1();
};
```

- [ ] **Step 1: `src/board_power.hpp` と `.cpp` を書く**

`Init` の順番は設計書の「電源の初期化」の 1〜5。

- I2C バス: `i2c_new_master_bus`。`clk_source = I2C_CLK_SRC_DEFAULT`、`glitch_ignore_cnt = 7`、`flags.enable_internal_pullup = true`（出荷時ファームウェアが内部プルアップを有効にしている）
- `ioe1_.begin(bus_, board::IOE1_I2C_ADDR, board::IOE1_I2C_HZ, M5IOE1_INT_MODE_DISABLED)`
- `getModeReg` と `getOutputReg` で、触る前の値を読む
- `SetL3b(true)`。成功したら `l3b_on_us` に時刻を入れる
- `pm1_.begin(bus_, board::PM1_I2C_ADDR, board::PM1_I2C_HZ)`、成功したら `pm1_.wdtSet(0)`
- バスの生成が失敗したら、残りを全部飛ばす。`ioe1_err` と `pm1_err` には `-1` を入れる。M5IOE1 の `begin` が失敗したら、レジスタの読み出しと `SetL3b` を飛ばして M5PM1 へ進む
- `vTaskDelay` を入れない。`ESP_ERROR_CHECK` と `abort` を使わない
- `SetL3b`: `pinMode(board::IOE1_L3B_EN_PIN, OUTPUT)` → `digitalWrite` → `getOutputReg` のビット `board::IOE1_L3B_EN_PIN` が指定どおりかを返す。M5IOE1 の `begin` が成功していなければ `false`

- [ ] **Step 2: `src/main.cpp` から呼ぶ**

`app_main` で、`static BoardPower power;` の `Init` を呼び、`BoardPowerReport` の全部の項目を `ESP_LOGI` で 1 回出す。

- [ ] **Step 3: ビルドして確かめる**

Run: `& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e corep4x`
Expected: `[SUCCESS]`。出力に `src\board_power.cpp` と `src\main.cpp` 由来の `warning` が無い

### Task 3: 立ち上げ確認アプリ（起動の記録とコマンド）

**Files:**
- Create: `src/bringup_test.cpp`
- Modify: `src/CMakeLists.txt`（`SRCS` に `bringup_test.cpp`）

**Interfaces:**
- Consumes: `BoardPower`、`BoardPowerReport`（Task 2）、`board::MARKER_PIN`
- Produces: `bringup_test.cpp` の無名名前空間の中の `BoardPower power;`（Task 4 が `power.bus()` を使う）と、コマンドの振り分け `void Dispatch(const char * line)`

ファイル全体を `#ifdef GAMMA_BRINGUP_TEST` で囲む。コンソールの初期化と行の読み方は、`gamma_turret_fw/src/leg_friction_test.cpp` の `app_main`（`usb_serial_jtag_driver_install` → `usb_serial_jtag_vfs_use_driver` → `setvbuf` → `fgets` のループ）と同じにする。

- [ ] **Step 1: 起動の流れを書く**

`app_main` の順番:

1. 最初の文で `gpio_set_direction(board::MARKER_PIN, GPIO_MODE_OUTPUT)` と `gpio_set_level(board::MARKER_PIN, 1)`
2. `esp_rtc_get_time_us()`（`esp_rtc_time.h`）と `esp_timer_get_time()` を読む
3. `power.Init()`
4. NVS を開いて、起動の記録を書く
5. コンソールを初期化し、今回の記録を出し、`PrintHelp()` を呼んで、コマンドを待つ

起動の記録:

```cpp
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
};
```

NVS の持ち方:

- 名前空間 `bringup`。キー `seq` に通し番号（`uint32_t`）、キー `r0`〜`r15` に `BootRecord` を blob で 1 つずつ。書く場所は `seq % 16`
- `nvs_flash_init` が `ESP_ERR_NVS_NO_FREE_PAGES` か `ESP_ERR_NVS_NEW_VERSION_FOUND` を返したら、`nvs_flash_erase` してやり直す
- NVS のどの操作が失敗しても落ちない。失敗は、コンソールの初期化のあとに 1 行出す
- 読むとき、blob の大きさが `sizeof(BootRecord)` と違う記録は飛ばす

- [ ] **Step 2: コマンドを書く**

`Dispatch` は `sscanf(line, " %c %ld", &cmd, &arg)` で読む。引数が要るコマンドで引数が無い、または範囲の外のときは、何もせずに `PrintHelp()` を呼ぶ。

| コマンド | 実装 |
|---|---|
| `b` | `seq` から遡って最大 16 件を、新しい順に 1 件 1 行で出す。行の頭は `B,`、項目は `BootRecord` の並び順にカンマ区切り。最初に見出しの行を 1 回出す |
| `B` | 名前空間 `bringup` を `nvs_erase_all` して `nvs_commit` |
| `s` | 0x08〜0x77 を `i2c_master_probe(power.bus(), addr, 20)` で調べ、`ESP_OK` のアドレスを 16 進で並べる |
| `p` | `readVin`、`read5VInOut`、`readVbat`、`getPowerSource`、`getPowerConfig`、`getDoubleOffDisable`、`getModeReg`、`getOutputReg`、チップの版を、名前を付けて 1 行ずつ出す。失敗した項目は `ERR <戻り値>` |
| `l <0\|1>` | `power.SetL3b(arg)` の結果を出す |
| `g <0\|1>` | `gpio_set_level(board::MARKER_PIN, arg)` |
| `d <0\|1>` | `setDoubleOffDisable(arg)` → `getDoubleOffDisable` で読み戻して出す |
| `o <0\|1>` | `setBoostEnable(arg)` → `getPowerConfig` で読み戻して出す |
| `h` | `PrintHelp()`。コマンドと 1 行の説明を出す |

`i` と `r` は Task 4 で足す。`power.bus()` が `nullptr` のとき、`s` は「I2C が使えない」と出してやめる。

- [ ] **Step 3: ビルドして確かめる**

Run: `& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e bringup_test`
Expected: `[SUCCESS]`。`src\bringup_test.cpp` 由来の `warning` が無い

Run: `& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e corep4x`
Expected: `[SUCCESS]`（通常のビルドが壊れていない）

### Task 4: IMU の 1 kHz 読み出し（`i`、`r`）

**Files:**
- Create: `src/bringup_imu.hpp`、`src/bringup_imu.cpp`（設計書のファイルの一覧には無い。`bringup_test.cpp` が長くなるので分ける）
- Modify: `src/CMakeLists.txt`（`SRCS` に `bringup_imu.cpp`）、`src/bringup_test.cpp`（`i`、`r` の振り分けと `PrintHelp`）

**Interfaces:**
- Consumes: `power.bus()`、`board::IMU_I2C_ADDR`、`board::IMU_I2C_HZ`
- Produces（`bringup_imu.hpp`、名前空間 `bringup`。ファイル全体を `#ifdef GAMMA_BRINGUP_TEST` で囲む）:

```cpp
// IMU を 1 kHz で seconds 秒読み、集計を標準出力に出す。キーが押されたら、そこまでの集計を出してやめる
void RunImuStats(i2c_master_bus_handle_t bus, int seconds);

// IMU を 1 kHz で seconds 秒読んでメモリにため、終わってから CSV を標準出力に出す
void RunImuRaw(i2c_master_bus_handle_t bus, int seconds);
```

LSM6DS3TR-C のレジスタ（ST のデータシート DocID030071 Rev 3 で確かめた値）:

| 定数 | 値 | 内容 |
|---|---|---|
| `REG_WHO_AM_I` | `0x0F` | 固定値 `0x6A` |
| `REG_CTRL1_XL` | `0x10` | 書く値 `0x8C`（ODR_XL = 1000b = 1.66 kHz、FS_XL = 11b = ±8 g） |
| `REG_CTRL2_G` | `0x11` | 書く値 `0x8C`（ODR_G = 1000b = 1.66 kHz、FS_G = 11b = ±2000 dps、bit0 は 0） |
| `REG_CTRL3_C` | `0x12` | 書く値 `0x44`（BDU = bit6、IF_INC = bit2） |
| `REG_STATUS` | `0x1E` | GDA = bit1、XLDA = bit0 |
| `REG_OUTX_L_G` | `0x22` | ここから 12 バイトが、ジャイロ X、Y、Z、加速度 X、Y、Z（各 16 ビット、下位が先） |
| `GYRO_DPS_PER_LSB` | `0.070f` | ±2000 dps のとき 70 mdps/LSB |
| `ACCEL_G_PER_LSB` | `0.000244f` | ±8 g のとき 0.244 mg/LSB |

0x1F は予約のレジスタなので、0x1E からの連続読みはしない。1 回の読み出しは、`REG_STATUS` の 1 バイトと、`REG_OUTX_L_G` からの 12 バイトの 2 回の転送にする（設計書が計画に任せた点）。

- [ ] **Step 1: IMU の初期化と後始末を書く**

- `i2c_master_bus_add_device`（アドレス `board::IMU_I2C_ADDR`、`scl_speed_hz = board::IMU_I2C_HZ`）。転送は `i2c_master_transmit_receive` と `i2c_master_transmit`、タイムアウトは 20 ms（FreeRTOS の tick が 10 ms なので、10 ms 未満は 0 tick になって必ず失敗する）
- `WHO_AM_I` を読み、`0x6A` でなければ、読んだ値（または I2C のエラー）を出してやめる
- `CTRL3_C` → `CTRL1_XL` → `CTRL2_G` の順に書く
- 終わるとき（正常、キーでの中断、エラーのどれでも）、`CTRL1_XL` と `CTRL2_G` に 0 を書いて止め、`i2c_master_bus_rm_device` で外す

- [ ] **Step 2: 1 kHz の読み出しのタスクを書く**

- `esp_timer` の周期タイマ（1000 µs）のコールバックで、読み出しのタスクに `xTaskNotifyGive` する
- 読み出しのタスク: 優先度 10、スタック 4096。`ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100))` で待つ。戻り値が 2 以上なら、（戻り値 − 1）を「タイマの取りこぼし」に足す。0（100 ms 来ない）ならタイマの異常として抜ける
- 1 周期: 読み始めの時刻 → `REG_STATUS` → 12 バイト → 読み終わりの時刻。どちらかの転送が失敗したら、I2C のエラーに 1 足して、その周期の値は集計に入れない
- 最初の 100 周期は集計に入れない（センサの立ち上がり）
- 指定の秒数 × 1000 周期で終わる。コンソールのタスクは、100 ms ごとに `usb_serial_jtag_read_bytes(&b, 1, 0)` を見て、キーが来たら止める合図（`std::atomic<bool>`）を立て、タスクの終了を待つ
- 読んでいる間は、どのタスクも標準出力に書かない

- [ ] **Step 3: `RunImuStats` の集計と出力を書く**

集計は `double` の和と二乗和で持つ。出力は 1 項目 1 行で、行の頭は `I,`。

| 項目 | 出し方 |
|---|---|
| 読んだ回数、I2C のエラーの回数、タイマの取りこぼしの回数 | 整数 |
| 新しいデータが無かった回数 | `REG_STATUS` の GDA が 0 だった回 |
| 周期 | 読み始めの時刻の差の、平均、最小、最大 [µs] |
| 周期が外れた回数 | 1000 µs から ±200 µs を超えた回と、1500 µs を超えた回を別々に |
| 1 回の読み出しにかかった時間 | 平均、最大 [µs] |
| ジャイロ 3 軸 [dps]、加速度 3 軸 [g] | 平均、標準偏差（1 kHz の生の値）、標準偏差（続く 10 回を平均して 100 Hz にした値） |

- [ ] **Step 4: `RunImuRaw` を書く**

- 1 件は `uint32_t`（読み始めの時刻、最初の件からの差 [µs]）と `int16_t` × 6。`heap_caps_malloc` で 秒数 × 1000 件を確保する。確保できなければ、エラーを 1 行出してやめる
- 読み終わってから、1 件 1 行で `R,時刻,gx,gy,gz,ax,ay,az`（生の整数値）を出し、バッファを解放する

- [ ] **Step 5: コマンドをつなぐ**

`bringup_test.cpp` の `Dispatch` に足す。`i <秒>` は 1〜3600、`r <秒>` は 1〜10。範囲の外は `PrintHelp()`。`power.bus()` が `nullptr` なら「I2C が使えない」と出してやめる。

- [ ] **Step 6: ビルドして確かめる**

Run: `& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e bringup_test`
Expected: `[SUCCESS]`。`src\` 由来の `warning` が無い

Run: `& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e corep4x`
Expected: `[SUCCESS]`

### Task 5: README

**Files:**
- Modify: `README.md`

- [ ] **Step 1: handbook のテンプレートで書く**

章立てと順番、表の列は、ワークスペースの `.github/docs/firmware-repo.md` のテンプレートのとおりにする。使用機体は書かない。

| 章 | 書くこと |
|---|---|
| 冒頭 | M5Stack CoreP4X のベース基板用のファームウェア。いま入っているのは、電源の初期化と立ち上げ確認アプリ |
| システム構成 | CoreP4X の中の I2C（電源 IC、IO エキスパンダ、IMU）と、USB のコンソールだけの図 |
| I/O | 本体の I2C（G9 / G11）、USB Serial/JTAG、G39（目印）。ピンは `src/board.hpp` が正 |
| CAN ID 一覧 | 表の見出しだけ |
| 共通仕様 | システムクロック 400 MHz（デュアルコア）、I2C 400 kHz（電源 IC は 100 kHz） |
| 依存ライブラリ | M5PM1 1.0.7 と M5IOE1 1.0.9（git submodule）、`espressif/i2c_bus`（ESP-IDF のコンポーネント管理がビルド時に取得。版は固定していない） |
| 開発環境 | PlatformIO、pioarduino 55.03.312。`pio run` は PowerShell から |
| ビルド・書き込み | 通常のビルドと書き込み。「立ち上げ確認アプリ」の節に、設計書のコマンドの表 |
| 運用上の注意 | 電源ボタンの 2 回押しで電源が切れる。初回のビルドはネットワークが要る |
| 設計方針 | 起動時に待たない。電源の初期化は失敗しても止まらず、結果を残して先へ進む |
| ライセンス | MIT |

- [ ] **Step 2: 個人情報が無いことを確かめる**

`git add -A` のあと、ステージした差分に、ワークスペースの決まりの検査（メールアドレス、ユーザー名、ホスト名、IP アドレス、MAC アドレス、ローカルの絶対パスを探す grep）をかける。
Expected: 何も出ない。出たら、その行を直してからユーザーに見せる

### Task 6: ユーザーの確認、コミット、clone しての確認

- [ ] **Step 1: ユーザーに見せて、承認を待つ**

作ったファイルの一覧と、ビルドの結果を伝える。承認があるまでコミットしない。

- [ ] **Step 2: 承認のあと、3 つに分けてコミットする**

| 順 | 入れるもの | メッセージ |
|---|---|---|
| 1 | `docs/` | `docs: 立ち上げ確認アプリの設計書と計画を追加` |
| 2 | `README.md` 以外の残り全部 | `ビルド環境、電源の初期化、立ち上げ確認アプリを追加` |
| 3 | `README.md` | `docs: README を書く` |

コミットのたびに、Task 5 の Step 2 の検査を、ステージした差分にかける。

- [ ] **Step 3: 新しく clone してビルドが通ることを確かめる**

一時フォルダに `git clone <このリポジトリのフォルダ>` → `git submodule update --init` → `pio run -e corep4x` と `pio run -e bringup_test`。
Expected: どちらも `[SUCCESS]`

- [ ] **Step 4: push はユーザーに確かめてから**
