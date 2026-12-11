# CoreP4X で音を鳴らす Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** CoreP4X のスピーカーで、microSD の WAV（音声と警告音）と、代わりのブザー音を鳴らせるようにする。起動で音声が 1 回鳴り、立ち上げ確認アプリのコマンドで全部の音を確かめられる。

**Architecture:** 音は `SoundPlayer` のタスク 1 つが受け持つ。タスクの中で、コーデック（ES8311、`esp_codec_dev`）と microSD（SPI、FAT）を初期化し、音声のキューと警告の状態を見ながら、10 ms ずつ PCM を書く。出来事と音声のファイルの対応は `sound_table.hpp` の表 1 つで持つ。IO エキスパンダへの書き込みは `BoardPower` のミューテックスで排他にする。`SoundPlayer`、`AudioOut`、`SdCard`、`wav_file`、`beep` は、のちに共通ライブラリへ移すので、`BoardPower` と `Sound` を知らない形で書く（設計書の「クラスの構成」）。

**Tech Stack:** PlatformIO、pioarduino 55.03.312（ESP-IDF 5.5.5）、C++17、`espressif/esp_codec_dev` `^1.5.10`、ESP-IDF の `esp_driver_i2s`、`esp_driver_spi`、`fatfs`、`sdmmc`。

**Spec:** [docs/superpowers/specs/2026-12-10-corep4x-sound-design.md](../specs/2026-12-10-corep4x-sound-design.md)

## Global Constraints

- `pio run` は PowerShell から実行する（Git Bash からだと ESP-IDF が止まる）。2 つのビルドを同時に走らせない。pio は `~/.platformio/penv/Scripts/pio.exe`
- 単体テストは無い。各タスクの確認は、`pio run -e corep4x` と `pio run -e bringup_test` が両方 `[SUCCESS]` で終わること、このリポジトリのソース（`src/`）から警告が出ないこと、そのタスクに書いた台上の確認
- 台上の確認は、CoreP4X の単体と USB で行う。書き込みは `pio run -e bringup_test -t upload`。コンソールからコマンドを送って、出力を読む。音が鳴ったかどうかは、ユーザーが聞いて確かめる
- USB と、M5-Bus の 28 番への外部の 5V を、同時につながない
- 再生する形式は、48 kHz、16 ビット、モノラルの PCM だけ
- 音の素材（WAV）は、リポジトリに入れない。台上で使う microSD の中身は、リポジトリの外で用意する
- C++ の書き方: 定数は `UPPER_SNAKE_CASE`、関数は `PascalCase`、変数は `snake_case`、メンバ変数は末尾に `_`。関数とクラスの `{` は次の行、`Type & name`、インデント 2。名前空間の別名（`namespace x = a::b;`）は使わない
- `#include` は、外部が `<...>`、このリポジトリのヘッダが `"..."`。C++ 標準 → ESP-IDF / FreeRTOS → 他リポジトリ（M5PM1、M5IOE1、esp_codec_dev）→ 自分の順で、グループを空行で分ける。`.cpp` は対応するヘッダを先頭に置く
- 改行コードは LF
- `sound_player`、`audio_out`、`sd_card`、`wav_file`、`beep` は、`board.hpp`、`board_power.hpp`、`sound_table.hpp` を `#include` しない。ピン、アドレス、音量、フォルダの名前は、設定の構造体で受け取る。コンストラクタはハードウェアに触らず、`Start()` で初期化して `esp_err_t` を返す
- ファイルに入れないもの: メールアドレス、PC のユーザー名、ホスト名、ローカルの絶対パス、シリアルポートの番号、タスク管理のリポジトリ名と Issue 番号、使用機体の名前、素材の出どころ
- コミットは、タスクの途中ではしない。全タスクが終わってからユーザーに見せ、承認のあとで Task 6 のとおりにコミットする。作業は `main` で行う
- `managed_components/` と `dependencies.lock` は `.gitignore` に入っている。コミットしない

## Review Focus

この計画のタスクには自動テストが無い。使う人が困りやすい順に、レビューで見る点を並べる。それぞれ、台上の確認を持つタスクを書いてある。

1. WAV のヘッダが素直でないとき（`data` の前に `LIST` チャンクがある、チャンクの大きさが奇数で詰め物が 1 バイト入る、`data` の大きさがファイルの残りより大きい、ファイルが途中で切れている）に、雑音を鳴らしたり止まったりしないか（Task 3）
2. microSD が無い、ファイルが無い、形式が違うときに、タスクが止まらずに次の要求を受けるか。警告がブザー音に切り替わるか（Task 3）
3. 警告の入り切りを短い間隔で繰り返したとき、初期化が終わる前に入れたときに、固まったり、アンプが入ったままになったりしないか（Task 2、Task 3）
4. コーデックが I2C に応答しないときに、`Start()` を呼んだ側が待たされず、要求を捨てて動き続けるか（Task 2）
5. 音のタスクと別のタスクが同時に IO エキスパンダへ書いても、L3B（M5-Bus の 3.3V）が意図せず切れないか（Task 1）

---

### Task 1: ピンの定義と、音の電源（`BoardPower`）

**Files:**
- Modify: `src/board.hpp`、`src/board_power.hpp`、`src/board_power.cpp`

**Interfaces:**
- Produces（`namespace board`）: `IOE1_AUDIO_PWR_EN_PIN`（`M5IOE1_PIN_1`）、`IOE1_SPK_PWR_EN_PIN`（`M5IOE1_PIN_3`）、`I2S_MCLK_PIN`（`GPIO_NUM_2`）、`I2S_BCLK_PIN`（`GPIO_NUM_6`）、`I2S_WS_PIN`（`GPIO_NUM_4`）、`I2S_DOUT_PIN`（`GPIO_NUM_5`）、`I2S_DIN_PIN`（`GPIO_NUM_3`）、`SD_SPI_HOST`（`SPI3_HOST`）、`SD_SPI_CS_PIN`（`GPIO_NUM_50`）、`SD_SPI_MOSI_PIN`（`GPIO_NUM_7`）、`SD_SPI_MISO_PIN`（`GPIO_NUM_8`）、`SD_SPI_CLK_PIN`（`GPIO_NUM_10`）、`SD_SPI_MAX_KHZ`（`20000`）、`CODEC_I2C_ADDR`（`0x18`）
- Produces（`BoardPower`）: `bool SetAudioPower(bool on);`、`bool SetSpeakerAmp(bool on);`

- [ ] **Step 1: `src/board.hpp` に上の定数を足す**

IOE1 のピンは、既にある `IOE1_L3B_EN_PIN` と同じ型（`uint8_t`）にする。SPI のホストと周波数は、出荷時ファームウェアの `otool_sd/sd_tools.cpp` の値（`SPI3_HOST`、SPI のときは 20 MHz まで）。

- [ ] **Step 2: `BoardPower` に、ピンを 1 本書く共通の関数とミューテックスを入れる**

`private: bool WritePin(uint8_t pin, bool on);` に、いまの `SetL3b` の中身（値を先に書く → 出力にする → 出力レジスタを読み戻して確かめる）を移す。`SetL3b`、`SetAudioPower`、`SetSpeakerAmp` は、それぞれのピンで `WritePin` を呼ぶだけにする。

`WritePin` は、`SemaphoreHandle_t ioe1_mutex_` を取ってから書く。ミューテックスは `Init()` の中で、IO エキスパンダに最初に触る前に作る。作れなかったときは、排他なしで続ける（起動を止めない）。`ioe1_ok_` が偽のときは、今までどおり `false` を返す。

`Init()` の中では、音の電源のピンに触らない。

- [ ] **Step 3: ビルド**

Run（PowerShell）: `& "$HOME\.platformio\penv\Scripts\pio.exe" run -e corep4x`、終わってから `& "$HOME\.platformio\penv\Scripts\pio.exe" run -e bringup_test`
Expected: 両方 `[SUCCESS]`。`src/` からの警告なし

- [ ] **Step 4: 台上で、起動の時間と L3B が変わっていないことを確かめる**

書き込んで、コンソールから `b`、`l 0`、`p`、`l 1`、`p` を送る。
Expected: `b` の最新の行の `l3b_on_us` と `done_us` が、変更の前の値（設計メモの実測と同じ程度）と変わらない。`l 0` のあとの `p` で出力レジスタの L3B のビット（ビット 11）が 0、`l 1` のあとで 1

---

### Task 2: コーデック、ブザー音、警告（`AudioOut`、`Beep`、`SoundPlayer` の警告の部分）

最初の音を出す。microSD は使わず、警告をブザー音で鳴らすところまで。

**Files:**
- Create: `src/idf_component.yml`、`src/audio_out.hpp`、`src/audio_out.cpp`、`src/beep.hpp`、`src/beep.cpp`、`src/sound_player.hpp`、`src/sound_player.cpp`、`src/sound_table.hpp`
- Modify: `src/CMakeLists.txt`、`src/bringup_test.cpp`

**Interfaces:**
- Consumes: Task 1 の定数、`BoardPower::bus()`、`BoardPower::SetAudioPower`、`BoardPower::SetSpeakerAmp`
- Produces:

```cpp
// audio_out.hpp
constexpr uint32_t AUDIO_SAMPLE_RATE_HZ = 48000;

struct AudioOutConfig
{
  i2c_master_bus_handle_t i2c_bus = nullptr;
  uint8_t i2c_addr = 0;          // 7 ビット
  gpio_num_t mclk = GPIO_NUM_NC;
  gpio_num_t bclk = GPIO_NUM_NC;
  gpio_num_t ws = GPIO_NUM_NC;
  gpio_num_t dout = GPIO_NUM_NC;
  int volume_percent = 70;
};

class AudioOut
{
public:
  explicit AudioOut(const AudioOutConfig & config);
  esp_err_t Start();
  esp_err_t Write(const int16_t * samples, size_t count);
  esp_err_t SetVolume(int percent);
  bool ok() const;
};

// beep.hpp
constexpr uint32_t BEEP_RAMP_MS = 5;

struct WarningBeepConfig
{
  uint32_t freq_hz = 2000;
  uint32_t on_ms = 150;
  uint32_t period_ms = 500;
  int16_t amplitude = 16000;
};

void FillTone(int16_t * out, size_t count, uint32_t freq_hz, int16_t amplitude, uint32_t * phase);

// 警告のブザー音の、周期の中の位置 position（サンプル数、0 から period_ms ぶんまで）から
// count サンプルを作る。鳴らす区間の両端に BEEP_RAMP_MS の傾きを付け、残りは無音にする
void FillWarningBeep(
  int16_t * out, size_t count, uint32_t position, uint32_t * phase, const WarningBeepConfig & config);

// sound_player.hpp（このタスクでは、警告と音量と状態だけ。sd は Task 3 で足す）
struct SoundStatus
{
  bool sd_mounted;
  bool codec_ok;
  bool warning_on;
  bool warning_from_file;
  uint32_t files_played;
  uint32_t files_failed;
};

struct SoundPlayerConfig
{
  AudioOutConfig audio;
  const char * sound_dir = "/sdcard/sound";
  const char * warning_file = nullptr;
  WarningBeepConfig beep;
  std::function<void(bool on)> set_amp;
};

class SoundPlayer
{
public:
  explicit SoundPlayer(const SoundPlayerConfig & config);
  esp_err_t Start();
  void SetWarning(bool on);
  void SetVolume(int percent);
  SoundStatus status() const;
};

// sound_table.hpp（このタスクでは、設定を作る関数と値だけ。Sound は Task 3 で足す）
constexpr const char * SOUND_DIR = "/sdcard/sound";
constexpr const char * WARNING_FILE = "se/se_warning.wav";
constexpr int DEFAULT_VOLUME_PERCENT = 70;

SoundPlayerConfig MakeSoundPlayerConfig(BoardPower & power);   // inline
```

- [ ] **Step 1: `esp_codec_dev` を依存に足す**

`src/idf_component.yml` に `espressif/esp_codec_dev: "^1.5.10"` を書く。`src/CMakeLists.txt` の `SRCS` に新しい `.cpp` を、`REQUIRES` に `esp_driver_i2s` と `esp_codec_dev` を足す。

ビルドして、`managed_components/` に `espressif__esp_codec_dev` が入ることを確かめる。コンポーネントマネージャから取れないときは、git のサブモジュールで `components/esp_codec_dev` に置く（Ruling として記録する）。

- [ ] **Step 2: ライブラリのヘッダで、分かっていない点を確かめる**

`managed_components/espressif__esp_codec_dev/` のヘッダを読んで、次の 2 つを確かめ、設計書の「分かっていないこと」を結果で書き換える。

- `ES8311_CODEC_DEFAULT_ADDR` の値と、`audio_codec_i2c_cfg_t::addr` に渡す形（7 ビットか、1 ビットずらした値か）。実機で応答するのは 7 ビットで `0x18`
- `audio_codec_i2c_cfg_t` に、I2C のバスのハンドル（`bus_handle`）を渡せること

- [ ] **Step 3: `AudioOut` を書く**

コンストラクタは設定を覚えるだけ。`Start` の順番: I2S の送信チャンネルを作る（マスター、ピンは設定の値、MCLK を出す）→ `audio_codec_new_i2s_data` → `audio_codec_new_i2c_ctrl`（設定の `i2c_bus` と `i2c_addr` を渡す）→ `audio_codec_new_gpio` → `es8311_codec_new`（`codec_mode` は DAC だけ、`pa_pin = -1`、`use_mclk = true`、`pa_reverted = false`）→ `esp_codec_dev_new`（`ESP_CODEC_DEV_TYPE_OUT`）→ `esp_codec_dev_open`（48 kHz、16 ビット、1 チャンネル）→ `SetVolume(config.volume_percent)`。設定の手本は、出荷時ファームウェアの `otool_audio/audio_chip_device/audio_es_es8311/audio_es_es8311.cpp`。

コーデックの電源は、呼ぶ側が先に入れておく。`AudioOut` は `BoardPower` を知らない。`i2c_bus` が `nullptr` のときは `ESP_ERR_INVALID_ARG`、2 回目の `Start` は `ESP_ERR_INVALID_STATE`。

コーデックが I2C に応答しないときは、10 ms おきに最大 1 秒やり直す（IO エキスパンダと同じ考え方）。だめなら、作ったものを片付けて、エラーを返し、`ok()` を偽のままにする。

- [ ] **Step 4: `FillTone` と `FillWarningBeep` を書く**

`phase` は、1 周を 2^32 とした位相。`FillTone` は `sinf` で計算する（表は作らない）。

- [ ] **Step 5: `SoundPlayer` の、タスクと警告の部分を書く**

定数: `SOUND_TASK_STACK = 8192`、`SOUND_TASK_PRIORITY = 1`、`SOUND_CHUNK_SAMPLES = 480`（10 ms）、`WARNING_FADE_MS = 10`。

`SoundPlayer` は `AudioOut` をメンバとして持つ（設定の `audio` で作る）。`Start` はタスクを作ってすぐ戻る。タスクが作れなければ `ESP_ERR_NO_MEM`、2 回目は `ESP_ERR_INVALID_STATE`。タスクは `AudioOut::Start` を呼び、そのあとループに入る。警告の状態と音量の要求は `std::atomic` で渡し、タスクは FreeRTOS の通知で起こす。

アンプ: 入れるときは、`config.set_amp(true)` のあとに無音を 20 ms 書く。切るときは、無音を 20 ms 書いてから `config.set_amp(false)`。`set_amp` が空なら、無音だけ書く。

ループ: 警告が入っていれば、アンプを入れて、`FillWarningBeep` を 10 ms ずつ書き続ける。1 つ書くたびに警告の状態を見る。切られたら、`WARNING_FADE_MS` かけて音量を 0 まで下げた PCM を書き、アンプを切る。何も鳴らすものが無いときは、通知を待って眠る。コーデックが使えないときは、要求を受け取って捨てる（眠って待つだけ）。

`status()` の `sd_mounted`、`files_played`、`files_failed` は、このタスクでは 0 のまま。`warning_from_file` は偽。

- [ ] **Step 6: `sound_table.hpp` に、設定を作る関数を書く**

`MakeSoundPlayerConfig(power)` は、`audio` に `power.bus()`、`board::CODEC_I2C_ADDR`、`board::I2S_*_PIN`、`DEFAULT_VOLUME_PERCENT` を、`sound_dir` に `SOUND_DIR`、`warning_file` に `WARNING_FILE` を入れ、`set_amp` に `[&power](bool on) {power.SetSpeakerAmp(on);}` を入れて返す。`power` は `static` なので、参照は切れない。

- [ ] **Step 7: 立ち上げ確認アプリに `w`、`v` を足し、`p` に状態を出す**

`src/bringup_test.cpp` で、`power.Init()` と起動の記録の保存のあとに（起動の時間に入れない）、`power.SetAudioPower(true)` → `static SoundPlayer player(MakeSoundPlayerConfig(power));` → `player.Start()` の順に呼ぶ。`Dispatch` から使えるように、ファイルの中の `static SoundPlayer * sound = nullptr;` に `&player` を入れる。`sound` が `nullptr` の間に音のコマンドが来たら、何もしない。

| キー | 動作 |
|---|---|
| `w <0\|1>` | `sound->SetWarning(arg == 1)` |
| `v <0-100>` | `sound->SetVolume(arg)` |

`p` の出力の最後に、`sound: codec=%d sd=%d warning=%d from_file=%d played=%lu failed=%lu` を 1 行足す。`PrintHelp` に 2 行足す。引数が無い、範囲の外のときは、ほかのコマンドと同じく使い方を出す。

- [ ] **Step 8: ビルド**

Run: Task 1 の Step 3 と同じ 2 つ
Expected: 両方 `[SUCCESS]`。`src/` からの警告なし

- [ ] **Step 9: 台上で、ブザー音を確かめる**

書き込んで、`p`、`w 1`、（2 秒待つ）、`v 40`、`v 100`、`w 0`、`p` を送る。続けて、`w 1` と `w 0` を 50 ms おきに 20 回送り、最後に `w 0`、`p`。
Expected: 最初の `p` で `codec=1`。`w 1` で 0.5 秒おきのブザー音が鳴り続け、`v` で大きさが変わり、`w 0` で止まる（ユーザーが聞く）。鳴り始めと鳴り終わりに、大きなプチッという音が無い。連打のあと、コンソールが応答し、最後の `p` で `warning=0`、音は止まっている

- [ ] **Step 10: 台上で、起動の時間が変わっていないことを確かめる**

`b` を送る。
Expected: 最新の行の `l3b_on_us` と `done_us` が、Task 1 の Step 4 の値と変わらない

- [ ] **Step 11: 共通ライブラリへ移す側が、ファームウェアの側を知らないことを確かめる**

`audio_out`、`beep`、`sound_player` の `.hpp` と `.cpp` を、`board.hpp`、`board_power.hpp`、`sound_table.hpp`、`BoardPower`、`board::` で検索する。
Expected: 1 つも当たらない

---

### Task 3: microSD、WAV、音声と警告音のファイル再生

**Files:**
- Create: `src/sd_card.hpp`、`src/sd_card.cpp`、`src/wav_file.hpp`、`src/wav_file.cpp`
- Modify: `src/sound_player.hpp`、`src/sound_player.cpp`、`src/sound_table.hpp`、`src/CMakeLists.txt`、`sdkconfig.defaults`、`src/bringup_test.cpp`

**Interfaces:**
- Consumes: Task 2 の `AudioOut`、`FillWarningBeep`、`SoundPlayer`、`SoundPlayerConfig`、`MakeSoundPlayerConfig`
- Produces:

```cpp
// sd_card.hpp
struct SdCardConfig
{
  spi_host_device_t host = SPI2_HOST;
  gpio_num_t cs = GPIO_NUM_NC;
  gpio_num_t mosi = GPIO_NUM_NC;
  gpio_num_t miso = GPIO_NUM_NC;
  gpio_num_t clk = GPIO_NUM_NC;
  int max_freq_khz = 20000;
  const char * mount_point = "/sdcard";
};

class SdCard
{
public:
  explicit SdCard(const SdCardConfig & config);
  esp_err_t Start();     // マウントする。やり直さない。フォーマットしない
  bool mounted() const;
};

// wav_file.hpp
struct WavInfo
{
  uint16_t format;
  uint16_t channels;
  uint32_t sample_rate;
  uint16_t bits_per_sample;
  uint32_t data_offset;
  uint32_t data_bytes;
};

bool ParseWavHeader(FILE * file, WavInfo * info);
bool IsPlayable(const WavInfo & info);

// sound_table.hpp に足す
enum class Sound : uint8_t
{
  BOOT,
  FIRE_MODE_ON,
  FIRE_MODE_OFF,
  SPIN_ON,
  MOTOR_TEMP_NEAR_LIMIT,
  MENU_OPEN,
  MENU_CLOSE,
  MENU_CURSOR,
  MENU_DECIDE,
  SOUND_COUNT
};

constexpr float MOTOR_TEMP_NEAR_LIMIT_C = 50.0f;
constexpr float MOTOR_TEMP_WARNING_C = 60.0f;
constexpr float MOTOR_TEMP_HYSTERESIS_C = 5.0f;

const char * SoundPath(Sound sound);                    // SOUND_DIR からの相対パス。範囲の外は nullptr
bool PlaySound(SoundPlayer & player, Sound sound);      // player.Play(SoundPath(sound))。範囲の外は false

// sound_player.hpp に足す
constexpr size_t SOUND_QUEUE_DEPTH = 4;
constexpr size_t SOUND_PATH_MAX = 64;

// SoundPlayerConfig に足す
SdCardConfig sd;

// SoundPlayer に足す
bool Play(const char * path);          // config.sound_dir からの相対パス。nullptr と、長すぎるパスは false
```

`SoundPath` の対応は、設計書の「出来事と音の対応」の表のとおり。`SoundPath` と `PlaySound` は `inline` でヘッダに書く。`MakeSoundPlayerConfig` に、`sd`（`board::SD_SPI_HOST`、`board::SD_SPI_*_PIN`、`board::SD_SPI_MAX_KHZ`）を足す。

- [ ] **Step 1: 長いファイル名を読めるようにする**

`sdkconfig.defaults` に `CONFIG_FATFS_LFN_HEAP=y` を、理由のコメントと一緒に足す。`sdkconfig.corep4x` と `sdkconfig.bringup_test` を消してからビルドし、作り直された 2 つに `CONFIG_FATFS_LFN_HEAP=y` が入っていることを確かめる。

- [ ] **Step 2: `SdCard` を書く**

コンストラクタは設定を覚えるだけ。`Start`: `spi_bus_initialize(config.host, ...)`（`max_transfer_sz = 2048`）→ `esp_vfs_fat_sdspi_mount`（`config.mount_point`、`format_if_mount_failed = false`、`max_files = 4`、`max_freq_khz = config.max_freq_khz`）。失敗したら、バスを解放して、そのエラーを返す。2 回目の `Start` は `ESP_ERR_INVALID_STATE`。`src/CMakeLists.txt` の `REQUIRES` に `esp_driver_spi`、`fatfs`、`sdmmc` を足す。

- [ ] **Step 3: `ParseWavHeader` と `IsPlayable` を書く**

`RIFF` と `WAVE` を確かめ、チャンクを順に読む。`fmt ` から形式を取り、`data` で `data_offset` と `data_bytes` を決めて終わる。ほかのチャンクは読み飛ばす。チャンクの大きさが奇数のときは、詰め物の 1 バイトも飛ばす。`fmt ` が 16 バイトより短い、`fmt ` の前に `data` が来た、ファイルが途中で終わった、のときは `false`。`data_bytes` がファイルの残りより大きいときは、残りの大きさに直す。`data_bytes` が奇数のときは、1 バイト切り捨てる。

`IsPlayable`: `format == 1`、`channels == 1`、`sample_rate == 48000`、`bits_per_sample == 16`、`data_bytes > 0`。

- [ ] **Step 4: `SoundPlayer` に、音声のキューとファイルの再生を足す**

`SoundPlayer` に `SdCard` のメンバを足す（設定の `sd` で作る）。タスクの初期化を、`AudioOut::Start` → `SdCard::Start` の順にする。

音声: `Play` は、パス（`SOUND_PATH_MAX` まで）を FreeRTOS のキュー（深さ `SOUND_QUEUE_DEPTH`）に入れる。開くファイルは、`config.sound_dir` とパスを `/` でつないだもの。いま鳴っているパス、キューに入っているパスと同じものは、入れずに `false`。キューがいっぱいのときも `false`。

再生: ファイルを開いて `ParseWavHeader` と `IsPlayable` を通し、480 サンプルずつ読んで書く。開けない、形式が違う、途中で読めなくなったときは、ログを 1 行出して `files_failed` を 1 つ増やし、次へ進む。最後まで鳴らしたら `files_played` を 1 つ増やす。1 つ書くたびに警告の状態を見て、入っていたら再生をやめる（続きは鳴らさない）。

警告: 入ったときに `config.warning_file` を開いて確かめ（`nullptr` なら開かない）、鳴らせるなら `warning_from_file` を真にして、ファイルの PCM を隙間なく繰り返す。鳴らせないときは、Task 2 のブザー音にする。microSD がマウントできていないときも、ブザー音にする。ファイルの終わり（ブザー音のときは周期の終わり）ごとにキューを見て、音声が入っていれば 1 つ鳴らしてから、警告音に戻る。警告を切ったときの動きは Task 2 のまま。キューに残っている音声は、そのあとに鳴らす。

アンプは、鳴らすものがある間だけ入れる。音声が続けてキューに入っているときは、間で切らない。

- [ ] **Step 5: 立ち上げ確認アプリに `a`、`n` を足す**

| キー | 動作 |
|---|---|
| `a` | `PlaySound(*sound, Sound::BOOT)` |
| `n` | `sound/voice/` と `sound/se/` の `.wav` を、名前の順に並べた一覧の、次の 1 つを `sound->Play` で鳴らす。相対パスをコンソールに出す。最後まで行ったら最初に戻る。一覧は、最初に `n` を押したときに 1 回だけ作る。ファイルが 1 つも無いときは、その旨を出す |

`PrintHelp` に 2 行足す。`PlaySound` や `Play` が `false` を返したときは、`busy or duplicated` と出す。

- [ ] **Step 6: ビルド**

Run: Task 1 の Step 3 と同じ 2 つ
Expected: 両方 `[SUCCESS]`。`src/` からの警告なし

- [ ] **Step 7: 台上の確認に使う microSD の中身を、リポジトリの外に用意する**

FAT32 のカードに、`sound/voice/` と `sound/se/` を置く（中身はユーザーの素材）。確認のために、`sound/se/` に次の 3 つを足す。素材の 1 つから `ffmpeg` で作る。

| ファイル | 中身 |
|---|---|
| `zz_bad_rate.wav` | 44.1 kHz、ステレオ |
| `zz_truncated.wav` | 正しい形式のファイルを、後ろ半分で切ったもの |
| `zz_empty.wav` | 大きさ 0 バイト |

- [ ] **Step 8: 台上で、ファイルの再生を確かめる**

カードを入れて書き込み、次を順に送る。

1. `p` → `codec=1 sd=1`
2. `a` → 起動の音声が最後まで鳴る
3. `n` を、一覧を 1 周するまで → 全部のファイルが、名前と一緒に順に鳴る。`zz_bad_rate.wav` と `zz_empty.wav` は鳴らずにログが出る。`zz_truncated.wav` は、切れたところまで鳴って止まる。雑音が出ない。そのあとの `n` も鳴る
4. `a`、すぐ `a`、すぐ `a` → 1 回だけ鳴る。2 回目と 3 回目に `busy or duplicated`
5. `w 1` → 警告音のファイルが、切れ目に隙間や雑音なく繰り返す。`p` で `from_file=1`
6. 警告が入ったまま `a` → 繰り返しの切れ目で音声が鳴り、警告音に戻る
7. `w 0` → 止まる
8. `a`、すぐ `w 1` → 音声が止まり、警告音が鳴る。`w 0`
9. `p` → `played` と `failed` が、鳴らした数と失敗した数に合う

Expected: 上のとおり（聞こえ方はユーザーが確かめる）

- [ ] **Step 9: 台上で、microSD が無いときを確かめる**

カードを抜いて、リセットする。`p`、`a`、`n`、`w 1`、`p`、`w 0` を送る。
Expected: 止まらない。`p` で `sd=0`。`a` は鳴らず、`failed` が増える。`n` はファイルが無い旨を出す。`w 1` でブザー音が繰り返し鳴り、`from_file=0`

- [ ] **Step 10: 共通ライブラリへ移す側が、ファームウェアの側を知らないことを確かめる**

`audio_out`、`beep`、`sound_player`、`sd_card`、`wav_file` の `.hpp` と `.cpp` を、Task 2 の Step 11 と同じ言葉に `Sound::` を足して検索する。
Expected: 1 つも当たらない

---

### Task 4: 通常のファームウェアの起動の音声と、IMU を読みながらの再生

**Files:**
- Modify: `src/main.cpp`、`src/bringup_imu.hpp`、`src/bringup_imu.cpp`、`src/bringup_test.cpp`

**Interfaces:**
- Consumes: `MakeSoundPlayerConfig`、`SoundPlayer::Start`、`SetWarning`、`status`、`PlaySound`、`BoardPower::SetAudioPower`
- Produces: `void RunImuStats(i2c_master_bus_handle_t bus, int seconds, bool (* on_key)(char key) = nullptr);`。`on_key` が真を返したキーでは止めない

- [ ] **Step 1: `src/main.cpp` で起動の音声を鳴らす**

`power.Init()` と、その結果のログのあとに、`power.SetAudioPower(true)` → `static SoundPlayer sound(MakeSoundPlayerConfig(power));` → `sound.Start()` → `PlaySound(sound, Sound::BOOT)` の順に呼ぶ。`SetAudioPower` と `Start` が失敗したときは、ログを 1 行出して続ける。ファイルの先頭のコメントを、いまの中身に合わせて直す。

- [ ] **Step 2: `i` の実行中に、`a` と `w` で音を鳴らせるようにする**

`PollKey` を、押されたキーを返す形に変える（改行は今までどおり無視。来ていなければ 0）。`Run` は、キーが来たら `on_key` を呼び、偽が返ったとき（または `on_key` が無いとき）だけ止める。`RunImuRaw` は変えない。

`bringup_test.cpp` の `i` は、`a` で `PlaySound(*sound, Sound::BOOT)`、`w` で警告の入り切りを反転して真を返すハンドラを渡す。`i` を抜けるときに、警告が入ったままなら切る。`PrintHelp` の `i` の説明を直す。

- [ ] **Step 3: ビルド**

Run: Task 1 の Step 3 と同じ 2 つ
Expected: 両方 `[SUCCESS]`。`src/` からの警告なし

- [ ] **Step 4: 台上で、鳴らしながらの IMU の読み取りを測る**

立ち上げ確認アプリを書き込み、カードを入れた状態で、次の 2 回を取る。

1. `i 20`（何も鳴らさない）
2. `i 20` を送り、2 秒後に `a`、6 秒後に `w`、12 秒後に `w`、14 秒後に `a`

Expected: 2 回とも、エラーと取りこぼしが 0。周期の最小と最大、読み出しの時間の最大を、2 回で比べて記録する。2 回目で、音声と警告音が鳴る

- [ ] **Step 5: 台上で、通常のファームウェアの起動の音声を確かめる**

`pio run -e corep4x -t upload` で書き込む。カードを入れてリセット、カードを抜いてリセット、の 2 回。
Expected: カードがあるときは、起動の音声が 1 回、最後まで鳴る。無いときは鳴らず、ログに失敗が 1 行出て、動き続ける

確認が終わったら、立ち上げ確認アプリに書き戻す。

---

### Task 5: README と設計書

**Files:**
- Modify: `README.md`、`docs/superpowers/specs/2026-12-10-corep4x-sound-design.md`

- [ ] **Step 1: README を直す**

章は足さない。設計書の「README」の表のとおりに書く。

| 書くこと | 場所 |
|---|---|
| スピーカー（I2S と I2C、ES8311）と microSD（SPI）の行 | 「I/O」の表 |
| `esp_codec_dev` と版 | 「依存ライブラリ」の表 |
| コマンド `a`、`w`、`n`、`v`、`p` に足した項目、`i` の実行中の `a` と `w` | 「立ち上げ確認アプリ」のコマンドの表 |
| microSD の用意のしかた（FAT32、`sound/voice/` と `sound/se/`、形式、ファイル名は英数字と `_`）と、出来事と音の対応の表 | 「運用上の注意」 |
| 警告音がカードに依らず鳴る理由、アンプを鳴らす間だけ入れる理由、同じ音声を積み上げない理由 | 「設計方針」 |

README には現在の結論だけを書く。素材の出どころ、経緯は書かない。「システム構成」の説明に画面や音が無いことを書いた文があれば、いまの中身に直す。

- [ ] **Step 2: 設計書に、台上の結果を書く**

「分かっていないこと」の各項目を、確かめた結果で書き換える（ライブラリのアドレスの形、コンポーネントの取り方、アンプの雑音、決めた音量とブザー音の高さ、繰り返しの切れ目、コーデックの応答までの時間）。機体に載せてから見る項目は残す。「確認」の表に、結果の列を足して埋める。Task 4 の Step 4 の数字を「測り方」の下に書く。

- [ ] **Step 3: 入れてはいけないものが無いことを確かめる**

`git status` と `git diff` を見て、WAV、`managed_components/`、`dependencies.lock`、`sdkconfig.corep4x`、`sdkconfig.bringup_test` の扱いが今までと同じであること、Global Constraints の「ファイルに入れないもの」が入っていないことを確かめる。

---

### Task 6: ユーザーの確認とコミット

- [ ] **Step 1: 全体のレビュー（別のレビュー役）を受けて、指摘を直す**

- [ ] **Step 2: ユーザーに、変えたファイルの一覧、台上の結果、判断した点を見せる**

- [ ] **Step 3: 承認のあと、ステージした差分を、ワークスペースの決まりの検査にかけてからコミットする**

コミットは 2 つ。メッセージは 1 行で、何をしたかだけを書く。

1. `docs: 音の設計書と計画を追加`（`docs/superpowers/` の 2 つ）
2. `スピーカーで音声と警告音を鳴らす`（残り全部）

push は、ユーザーの指示があってから。
