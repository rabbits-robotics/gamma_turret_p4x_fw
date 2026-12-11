# CoreP4X で音を鳴らす（設計）

2026-12-10。

## 意図

CoreP4X にはスピーカーと microSD のスロットが載っているが、いまのファームウェアは使っていない。機体のそばにいる人が、起動したこと、モードが変わったこと、危険な状態を、耳で分かるようにしたい。

鳴らすのは 2 種類。

| 種類 | 中身 | 素材 |
|---|---|---|
| 音声 | 出来事が起きたときに 1 回鳴らす（起動、モードの切り替えなど） | microSD の WAV |
| 警告音 | 危険な状態が続いている間、繰り返し鳴らす | microSD の WAV。無いときは、ファームウェアが作るブザー音で代わりに鳴らす |

素材は使う人が用意する。権利の都合で、このリポジトリには入れない。

ベース基板が届く前に、CoreP4X の単体と USB で作って確かめる。画面（ロゴ）は、音のあとに別の設計書で作る。

## ゴール / 非ゴール

- ゴール: 起動すると、起動の音声が 1 回鳴る
- ゴール: ファームウェアのどこからでも、関数を 1 つ呼べば音声が鳴る。出来事と音声のファイルの対応は、1 つの表で持つ
- ゴール: 警告は「入」「切」の状態で持ち、入っている間、警告音を繰り返す。microSD が無くても鳴る。入れたときに再生中の音声があれば、止めて割り込む
- ゴール: microSD が無い、ファイルが無い、形式が違う、コーデックが応答しない、のどれでも止まらずに動き続ける
- ゴール: 音の処理が、電源の初期化（M5-Bus の 3.3V を入れるまで）を遅らせない
- ゴール: 立ち上げ確認アプリのコマンドで、音声と警告音を鳴らし、microSD に入れた全部の音を順に聞けて、音量を変えられる
- 非ゴール: 起動のほかの出来事を、実際のきっかけにつなぐこと。射出モードの切り替えやモータの温度は、制御を移すときにつなぐ。ここでは、表に登録して、コマンドで鳴らせるところまで
- 非ゴール: 上位（Pi）やゲームモジュールの情報が要る音声（被弾、残弾、試合の終了など）。素材は microSD に置けるが、表には登録しない
- 非ゴール: 音量を画面から変えること（ユーザーの希望）。画面の設計で扱う。`SoundPlayer::SetVolume` は用意してある。電源を切っても残すには、保存先が要る
- 非ゴール: 上位（Pi）からの指示で鳴らす経路
- 非ゴール: 液晶、タッチ、マイク（録音）、MP3 などの圧縮形式
- 非ゴール: 複数の音を重ねて鳴らすこと

## 制約

- ビルド環境は今のまま（pioarduino 55.03.312、ESP-IDF 5.5.5、`framework = espidf`）
- I2C のバス（G11 / G9）は、電源 IC、IO エキスパンダ、IMU、コーデックで共有する。IMU は 1 kHz で読む予定なので、音の処理がバスを長く占有してはいけない
- IO エキスパンダ（M5IOE1）のピンは、M5-Bus の 3.3V（L3B）と、音の電源で共有する。別々のタスクから同時に書くと、出力レジスタの読み書きが競合しうる
- 復電のあとは、待たずに動き出す。起動の音声は、制御と並行して鳴らす
- 権利のある音声は、リポジトリにもビルドの成果物にも入れない

## 案と選択

**コーデックの動かし方**

| 案 | 中身 | 判断 |
|---|---|---|
| 1 | Espressif の `esp_codec_dev` を使い、WAV の読み取りとブザー音の生成だけを自分で書く | 採用。ES8311 のドライバが入っていて、出荷時ファームウェアも同じものを使っている |
| 2 | 出荷時ファームウェアの音声ライブラリ（`otool_audio`）を丸ごと持ってくる | 不採用。録音と音声認識まで入った約 8,000 行で、要るのはその一部 |
| 3 | I2S と ES8311 のレジスタを全部自分で書く | 不採用。書く量が増えるだけで、得るものが無い |

**素材の置き場所**

| 案 | 中身 | 判断 |
|---|---|---|
| A | microSD（FAT）に置く | 採用（ユーザーが決めた）。ファームウェアを書き直さずに音を差し替えられる。権利のある音声がビルドの成果物に入らない |
| B | 内蔵フラッシュに専用のパーティションを作って書き込む | 不採用。カードが抜ける心配は無いが、差し替えのたびに書き込みが要る |

素材の容量は、48 kHz の WAV で 29 本、約 5.3 MB。どちらの案にも入るので、容量では決まらない。A の弱点は、振動でカードの接触が切れると音声が鳴らなくなること。警告音は、ファイルが読めなければブザー音に切り替わるので、鳴らなくなることは無い。

**警告音の作り方**

| 案 | 中身 | 判断 |
|---|---|---|
| ア | microSD の警告音のファイルを繰り返す。読めないときだけ、ファームウェアが作るブザー音にする | 採用（ユーザーの希望: 用意した警告音を繰り返して使う） |
| イ | いつもファームウェアが作るブザー音を鳴らす | 不採用。カードに依らず同じ音になるが、用意した音を使えない |

## 決めたこと

### 音の形式

再生する形式を 1 つに固定する。

| 項目 | 値 |
|---|---|
| サンプリング周波数 | 48 kHz |
| 量子化 | 16 ビット、符号付き、リトルエンディアン（PCM） |
| チャンネル | モノラル |

- WAV のヘッダがこの形式と違うファイルは、鳴らさずにログを出す。再生のたびに I2S の設定を変えない
- ブザー音も同じ形式で作る
- 16 kHz に落とす案は取らない。容量は 1/3 になるが、microSD では容量が問題にならず、効果音の高い音が削れる

### microSD の中身

```
/sound/voice/*.wav   音声
/sound/se/*.wav      効果音と警告音
```

- カードは FAT32 でフォーマットする
- 長いファイル名を読めるようにする（`sdkconfig.defaults` に `CONFIG_FATFS_LFN_HEAP=y`）。ESP-IDF の FAT は、既定では 8.3 形式の名前しか読めない。ファイル名は英数字と `_` だけにする
- 表に登録していないファイルを置いてもよい。立ち上げ確認アプリで聞ける
- 音声を鳴らしたくない場では、ファイルを消すか、カードを抜く

### 出来事と音の対応（`src/sound_table.hpp`）

```cpp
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
```

| `Sound` | 出来事 | ファイル | つなぐとき |
|---|---|---|---|
| `BOOT` | 起動した | `voice/main_system_combat_mode.wav` | 今回 |
| `FIRE_MODE_ON` | 射出モードに入った | `voice/system_combat_mode.wav` | 制御を移すとき |
| `FIRE_MODE_OFF` | 射出モードを抜けた | `voice/system_scan_mode.wav` | 制御を移すとき |
| `SPIN_ON` | 無限回転を始めた | `voice/evade.wav` | 制御を移すとき |
| `MOTOR_TEMP_NEAR_LIMIT` | モータの温度が上限に近い | `voice/limit_near.wav` | 制御を移すとき |
| `MENU_OPEN` | 設定の画面に入った | `se/se_menu_open.wav` | 画面を作るとき |
| `MENU_CLOSE` | 設定の画面を出た | `se/se_back.wav` | 画面を作るとき |
| `MENU_CURSOR` | 設定の画面で項目を選んだ | `se/se_cursor.wav` | 画面を作るとき |
| `MENU_DECIDE` | 設定の画面で値を決めた | `se/se_decide.wav` | 画面を作るとき |

警告音のファイルは `se/se_warning.wav`（定数 `WARNING_FILE`）。警告を入れる出来事は、制御を移すときにつなぐ。

| 警告を入れる出来事 | つなぐとき |
|---|---|
| モータの温度が上限を超えた | 制御を移すとき |

無限回転をやめたとき、温度が下がって警告が切れたときは、何も鳴らさない（ユーザーが決めた）。

温度の境目は、低めの値から始める（ユーザーの方針。値は出発点で、制御を移して温度の上がり方を見てから決め直す）。どのモータを見るかは、制御を移すときに決める。

| 定数 | 値 | 意味 |
|---|---|---|
| `MOTOR_TEMP_NEAR_LIMIT_C` | 50 | これを超えたら `MOTOR_TEMP_NEAR_LIMIT` を 1 回鳴らす [℃] |
| `MOTOR_TEMP_WARNING_C` | 60 | これを超えたら警告を入れる [℃] |
| `MOTOR_TEMP_HYSTERESIS_C` | 5 | 境目からこれだけ下がったら、戻ったとみなす [℃] |

設定の画面が出ている間は、モータを動かさない仕様にする（ユーザーの方針）。このための音声は鳴らさない。中身は、画面を作るときの設計書で決める。

出来事を足すときは、`Sound` に 1 つ足して、表に 1 行足す。

### ファイルの構成

| ファイル（`src/`） | 中身 | 行き先 |
|---|---|---|
| `main.cpp` | 起動の音声を鳴らす | このリポジトリ |
| `bringup_test.cpp` | コマンドを足す | このリポジトリ |
| `board.hpp` | ピンとアドレスを足す | このリポジトリ |
| `sound_table.hpp` | 出来事と音の対応、音の設定値 | このリポジトリ |
| `board_power.hpp/.cpp` | 音の電源のピンを足す。IO エキスパンダへの書き込みを排他にする | のちに rabcl_m5 |
| `sound_player.hpp/.cpp` | 再生のタスクとキュー | のちに rabcl_esp32 |
| `audio_out.hpp/.cpp` | コーデックと I2S。PCM を書き込む口 | のちに rabcl_esp32 |
| `sd_card.hpp/.cpp` | microSD のマウント | のちに rabcl_esp32 |
| `wav_file.hpp/.cpp` | WAV のヘッダの解釈 | のちに rabcl_esp32 |
| `beep.hpp/.cpp` | ブザー音の波形の生成 | のちに rabcl_esp32 |
| `sound_format.hpp` | 鳴らす音の形式（48 kHz、16 ビット、モノラル）の定数 | のちに rabcl_esp32 |
| `idf_component.yml` | `esp_codec_dev` への依存 | このリポジトリ |

### クラスの構成

まずこのリポジトリに書いて、鳴るのを確かめてから、共通ライブラリへ移す（ユーザーが決めた）。移すときにファイルを動かすだけで済むように、最初から 3 つに分けて書く。

- **このファームウェアだけのもの**: どの出来事でどの音を鳴らすか、ピン、音量などの値
- **M5Stack の製品に特有のもの**: 電源の入り切り（IO エキスパンダ経由）。`BoardPower` が持つ
- **ESP32 なら使い回せるもの**: 再生、コーデック、microSD、WAV、ブザー音。`BoardPower` も、出来事の表（`Sound`）も知らない

どこが何を使うか:

```mermaid
flowchart TB
  subgraph FW["このファームウェアだけのもの"]
    MAIN["main.cpp / bringup_test.cpp"]
    TABLE["sound_table.hpp<br>Sound、SoundPath()、PlaySound()、設定値"]
    BOARD["board.hpp<br>ピンとアドレス"]
  end
  subgraph M5["M5Stack の製品に特有（のちに rabcl_m5）"]
    POWER["BoardPower"]
  end
  subgraph LIB["ESP32 なら使い回せる（のちに rabcl_esp32）"]
    PLAYER["SoundPlayer"]
    AUDIO["AudioOut"]
    SD["SdCard"]
    WAV["wav_file"]
    BEEP["beep"]
  end
  subgraph EXT["外から持ってくるもの"]
    CODEC["esp_codec_dev"]
    IDF["ESP-IDF（I2S、SPI、FAT）"]
    M5LIB["M5IOE1 / M5PM1"]
  end
  MAIN --> TABLE
  MAIN --> BOARD
  MAIN --> POWER
  MAIN --> PLAYER
  PLAYER --> AUDIO
  PLAYER --> SD
  PLAYER --> WAV
  PLAYER --> BEEP
  PLAYER -. "アンプの入り切り（関数で受け取る）" .-> POWER
  AUDIO --> CODEC
  AUDIO --> IDF
  SD --> IDF
  POWER --> M5LIB
```

制御などのコードが触るのは、`SoundPlayer` と `sound_table.hpp` だけ。`AudioOut`、`SdCard`、`wav_file`、`beep` は、`SoundPlayer` の中だけで使う。

クラスと関数:

```mermaid
classDiagram
  class SoundPlayer {
    +SoundPlayer(config)
    +Start() esp_err_t
    +Play(path) bool
    +SetWarning(on)
    +SetVolume(percent)
    +status() SoundStatus
  }
  class SoundPlayerConfig {
    audio : AudioOutConfig
    sd : SdCardConfig
    sound_dir
    warning_file
    beep : WarningBeepConfig
    set_amp : function
  }
  class AudioOut {
    +AudioOut(config)
    +Start() esp_err_t
    +Write(samples, count) esp_err_t
    +SetVolume(percent) esp_err_t
    +ok() bool
  }
  class SdCard {
    +SdCard(config)
    +Start() esp_err_t
    +mounted() bool
  }
  class wav_file {
    <<関数>>
    +ParseWavHeader(file, info) bool
    +IsPlayable(info) bool
  }
  class beep {
    <<関数>>
    +FillTone(...)
    +FillWarningBeep(...)
  }
  class BoardPower {
    +Init() BoardPowerReport
    +SetL3b(on) bool
    +SetAudioPower(on) bool
    +SetSpeakerAmp(on) bool
    +bus() i2c_master_bus_handle_t
  }
  class sound_table {
    <<このファームウェア>>
    Sound
    +SoundPath(sound) path
    +PlaySound(player, sound) bool
    +MakeSoundPlayerConfig(power) SoundPlayerConfig
  }
  SoundPlayer *-- AudioOut : 持つ
  SoundPlayer *-- SdCard : 持つ
  SoundPlayer ..> wav_file : 使う
  SoundPlayer ..> beep : 使う
  SoundPlayer --> SoundPlayerConfig : 受け取る
  sound_table ..> SoundPlayerConfig : 作る
  sound_table ..> SoundPlayer : Play を呼ぶ
  sound_table ..> BoardPower : bus と SetSpeakerAmp を設定に入れる
```

| クラス / 関数 | 役割 | 使う場所 |
|---|---|---|
| `SoundPlayer` | 音の窓口。タスクを 1 つ持ち、音声のキューと警告の状態を見て鳴らす | `main.cpp`、`bringup_test.cpp`、のちに制御と画面 |
| `Sound`、`SoundPath`、`PlaySound` | 出来事の名前と、ファイルへの対応 | `SoundPlayer` を呼ぶ側 |
| `MakeSoundPlayerConfig` | ピン、I2C のバス、アンプの入り切りを、`SoundPlayer` の設定にまとめる | `main.cpp`、`bringup_test.cpp`（起動のときに 1 回） |
| `BoardPower` | コーデックとアンプの電源 | 起動のとき（コーデックの電源）と、`SoundPlayer` から関数ごし（アンプ） |
| `AudioOut` | コーデック（ES8311）と I2S。PCM を書き込む口 | `SoundPlayer` の中だけ |
| `SdCard` | microSD のマウント | `SoundPlayer` の中だけ |
| `ParseWavHeader`、`IsPlayable` | WAV のヘッダの解釈 | `SoundPlayer` の中だけ |
| `FillTone`、`FillWarningBeep` | ブザー音の波形の生成 | `SoundPlayer` の中だけ |

共通ライブラリへ移す側の書き方（rabcl_esp32 の決まりに合わせる）:

- コンストラクタは設定の構造体を受け取り、ハードウェアに触らない。`Start()` で初期化して `esp_err_t` を返す
- ピン、アドレス、音量、フォルダの名前などの値を持たない。設定で受け取る
- `BoardPower` と `Sound` を `#include` しない

移すときに足すもの（今回は書かない）: 名前空間、gtest と偽のヘッダ（I2S、`esp_codec_dev`、SPI、FAT）、実機で確かめる `examples/`。

### ピンとアドレス（`src/board.hpp`）

出荷時ファームウェアのピン定義（`m5_corep4_pinmap.h`）から取った。

| 名前 | 値 | 用途 |
|---|---|---|
| `IOE1_AUDIO_PWR_EN_PIN` | `M5IOE1_PIN_1` | コーデックの電源 |
| `IOE1_SPK_PWR_EN_PIN` | `M5IOE1_PIN_3` | スピーカーのアンプの電源 |
| `I2S_MCLK_PIN` | `GPIO_NUM_2` | |
| `I2S_BCLK_PIN` | `GPIO_NUM_6` | |
| `I2S_WS_PIN` | `GPIO_NUM_4` | |
| `I2S_DOUT_PIN` | `GPIO_NUM_3` | CoreP4X → コーデック。出荷時ファームウェアのピンの表の名前（`DATA_IN`）とは逆 |
| `I2S_DIN_PIN` | `GPIO_NUM_5` | 使わない。定義だけ置く |
| `SD_SPI_CS_PIN` | `GPIO_NUM_50` | |
| `SD_SPI_MOSI_PIN` | `GPIO_NUM_7` | |
| `SD_SPI_MISO_PIN` | `GPIO_NUM_8` | |
| `SD_SPI_CLK_PIN` | `GPIO_NUM_10` | |
| `CODEC_I2C_ADDR` | `0x18` | ES8311。実機の I2C スキャンで応答を確かめてある |

### 電源のピン（`BoardPower`）

```cpp
bool SetAudioPower(bool on);   // コーデックの電源
bool SetSpeakerAmp(bool on);   // スピーカーのアンプの電源
```

- `SetL3b` と同じ手順（出力の値を先に書いてから、ピンを出力にする）で書く。`SetSpeakerAmp` だけは、出力への切り替えを最初の 1 回だけにする（鳴らすたびに呼ばれるので、I2C のやり取りを減らす。理由は「測り方」の結果）
- IO エキスパンダへの書き込み（`SetL3b`、`SetAudioPower`、`SetSpeakerAmp`）を、`BoardPower` の中のミューテックスで排他にする。音のタスクと制御のタスクから同時に呼ばれても、出力レジスタが壊れないようにする
- `Init()` の中では音の電源を入れない。3.3V を入れるまでの時間を変えない

### 音の出力（`AudioOut`）

```cpp
struct AudioOutConfig
{
  i2c_master_bus_handle_t i2c_bus = nullptr;   // コーデックの制御に使う、既にあるバス
  uint8_t i2c_addr = 0;                        // 7 ビット
  i2s_port_t i2s_port = I2S_NUM_0;
  gpio_num_t mclk = GPIO_NUM_NC;
  gpio_num_t bclk = GPIO_NUM_NC;
  gpio_num_t ws = GPIO_NUM_NC;
  gpio_num_t dout = GPIO_NUM_NC;
  int volume_percent = 70;                     // Start() の直後の音量
};

class AudioOut
{
public:
  explicit AudioOut(const AudioOutConfig & config);
  esp_err_t Start();                           // I2S とコーデック。最大で約 1 秒かかる
  esp_err_t Write(const int16_t * samples, size_t count);   // ブロックする
  esp_err_t SetVolume(int percent);            // 0〜100
  bool ok() const;
};
```

- I2S はマスター、標準（Philips）形式、48 kHz、16 ビット。MCLK を出す
- コーデックの制御は、設定で受け取った I2C のバスのハンドルを `esp_codec_dev` に渡して共有する。バスを新しく作らない
- コーデックの電源は、`Start()` の前に、呼ぶ側が入れておく。`AudioOut` は電源とアンプを知らない
- コーデックが I2C に応答しないときは、短い間隔で最大 1 秒やり直す。時間がかかるので、`Start()` は `SoundPlayer` のタスクの中で呼ぶ

### microSD（`SdCard`）

```cpp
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
  esp_err_t Start();     // マウントする
  bool mounted() const;
};
```

- SPI でマウントする（出荷時ファームウェアと同じ方式）
- マウントに失敗したら、エラーを返して終わる。やり直さない。カードの抜き差しは検出しない（起動したときに 1 回だけ見る）
- フォーマットはしない（`format_if_mount_failed = false`）

### WAV（`WavFile`）

```cpp
struct WavInfo
{
  uint16_t format;          // 1 = PCM
  uint16_t channels;
  uint32_t sample_rate;
  uint16_t bits_per_sample;
  uint32_t data_offset;     // PCM の先頭の位置 [バイト]
  uint32_t data_bytes;
};

// ヘッダを読んで info を埋める。RIFF / WAVE でない、fmt か data が無い場合は false
bool ParseWavHeader(FILE * file, WavInfo * info);

// 再生する形式（48 kHz、16 ビット、モノラル、PCM）かどうか
bool IsPlayable(const WavInfo & info);
```

- `fmt ` と `data` のほかのチャンク（`LIST` など）は読み飛ばす
- `data` の大きさがファイルの残りより大きいときは、ファイルの残りまでを鳴らす

### ブザー音（`Beep`）

```cpp
struct WarningBeepConfig
{
  uint32_t freq_hz = 2000;     // 音の高さ
  uint32_t on_ms = 150;        // 鳴らす長さ
  uint32_t period_ms = 500;    // 繰り返しの周期
  int16_t amplitude = 16000;
};

// 正弦波を count サンプル作って out に書く。phase は呼び出しをまたいで続ける
void FillTone(int16_t * out, size_t count, uint32_t freq_hz, int16_t amplitude, uint32_t * phase);

// 警告のブザー音の、周期の中の位置 position（サンプル数）から count サンプルを作る
void FillWarningBeep(
  int16_t * out, size_t count, uint32_t position, uint32_t * phase, const WarningBeepConfig & config);
```

警告音のファイルが読めないときの、代わりの音。形は設定で決める。既定の値は出発点で、台上で聞いて決め直す。周期の 500 ms は、用意した警告音の間隔に合わせた。

鳴り始めと鳴り終わりには、`BEEP_RAMP_MS = 5` の音量の傾きを付ける。プチッという音を避ける。

### 再生（`SoundPlayer`）

```cpp
struct SoundStatus
{
  bool sd_mounted;
  bool codec_ok;
  bool warning_on;
  bool warning_from_file;      // false のときは、ブザー音で代わりに鳴らしている
  uint32_t files_played;
  uint32_t files_failed;
  uint32_t stack_free_bytes;   // 再生のタスクのスタックの、いままでの最小の空き
};

struct SoundPlayerConfig
{
  AudioOutConfig audio;
  SdCardConfig sd;
  const char * sound_dir = "/sdcard/sound";   // Play と warning_file のパスの起点
  const char * warning_file = nullptr;        // 警告音のファイル。nullptr ならブザー音だけ
  WarningBeepConfig beep;
  std::function<bool(bool on)> set_amp;       // スピーカーのアンプの入り切り。切り替えられたら true。空なら何もしない
};

class SoundPlayer
{
public:
  explicit SoundPlayer(const SoundPlayerConfig & config);
  esp_err_t Start();                        // タスクを作って、すぐ戻る
  bool Play(const char * path);             // sound_dir からの相対パスのファイルを 1 回鳴らす
  void SetWarning(bool on);                 // 入っている間、警告音を繰り返す
  void SetVolume(int percent);
  SoundStatus status() const;
};
```

`SoundPlayer` は、`AudioOut` と `SdCard` をメンバとして持つ。出来事の表（`Sound`）は知らない。ファームウェアの側は、`sound_table.hpp` の `PlaySound(player, Sound::BOOT)` で鳴らす（中身は `player.Play(SoundPath(sound))`）。

タスク:

- タスクは 1 つ。優先度は低く（アイドルの 1 つ上）、スタックは 8192 B
- タスクの中で、`AudioOut::Start()` → `SdCard::Start()` の順に呼ぶ。`SoundPlayer::Start()` を呼んだ側は待たない
- `Play`、`SetWarning` は、初期化が終わる前に呼んでもよい。初期化が終わってから鳴る。タスクから呼ぶ。割り込みハンドラからは呼ばない
- 音は 10 ms（480 サンプル）ずつ書く。1 つ書くたびに、警告の状態が変わっていないかを見る

アンプ:

- スピーカーのアンプは、鳴らす間だけ入れる（`set_amp` を呼ぶ）。鳴らしていないときの雑音と消費電力を避ける
- 入れた直後と切る直前に、無音を 20 ms 出す。切るときは、I2S の送信バッファ（約 21 ms）に残っている音が出終わるぶんも待つ。警告が入っている間は、入れたままにする
- タスクの最初に、アンプを 1 回切る。IO エキスパンダはリセットをまたいで出力を保つので、リセットの前に入っていたら、入ったまま残るため

音声:

- 要求はキュー（深さ 4）に入れる。再生中に来た要求は、いまの音声のあとに鳴らす。キューがいっぱいなら捨てて `false` を返す
- いま鳴っている音声と同じもの、キューに入っている音声と同じものが来たら、捨てる。同じ出来事が続けて起きても、音声が積み上がらないようにする

警告:

- 警告の状態は、キューとは別の変数で渡す。キューがいっぱいでも、警告は効く
- 警告を入れると、再生中の音声を止めて、警告音を鳴らし始める。止めた音声は、続きを鳴らさない
- 警告が入っている間、警告音のファイルを隙間なく繰り返す。ファイルは最初に 1 回だけ開いて形式を確かめ、読めなければブザー音に切り替える
- 繰り返しの切れ目ごとにキューを見て、音声が入っていれば 1 つ鳴らしてから、警告音に戻る
- 警告を切ると、10 ms かけて音量を下げて止める。キューに残っている音声は、そのあとに鳴らす

異常:

- コーデックが使えないときは、要求を受け取って捨てる
- microSD が使えないときは、音声を失敗として数える。警告はブザー音で鳴らす
- 音量は保存しない。起動のたびに初期値に戻る

### 通常のファームウェア（`src/main.cpp`）

1. `power.Init()`（今のまま）
2. `power.SetAudioPower(true)`（コーデックの電源）
3. `static SoundPlayer sound(MakeSoundPlayerConfig(power));`
4. `sound.Start()`
5. `PlaySound(sound, Sound::BOOT)`

`SoundPlayer` は、`power.Init()` のあとに作る。設定に、I2C のバスのハンドルが要るため。

`MakeSoundPlayerConfig`（`sound_table.hpp`）は、`board.hpp` のピンとアドレス、`power.bus()`、`SOUND_DIR`、`WARNING_FILE`、`DEFAULT_VOLUME_PERCENT = 70` を設定に入れ、`set_amp` に `power.SetSpeakerAmp` を呼ぶ関数を入れる。音量の 70 は出発点で、台上で聞いて決め直す。

復電のたびに起動の音声が鳴る。制御は並行して動く。

### 立ち上げ確認アプリ（`src/bringup_test.cpp`）

起動したときには鳴らさない。コマンドを 4 つ足す。

| キー | 動作 |
|---|---|
| `a` | 起動の音声（`Sound::BOOT`）を鳴らす |
| `w <0\|1>` | 警告を切る / 入れる |
| `n` | microSD の `sound/voice/` と `sound/se/` のファイルを、押すたびに 1 つずつ順に鳴らす。ファイル名をコンソールに出す |
| `v <0-100>` | 音量を変える |

`p`（電源の状態の表示）に、`SoundStatus` の中身を足す。

IMU の統計（`i`）の実行中は、いまはどのキーでも止まる。これを変えて、`a`（起動の音声）と `w`（警告の入り切りを反転）だけは止めずに音を鳴らすようにする。鳴らしながら IMU の周期を測るため。ほかのキーは今までどおり止める。

### README

README の章立ては決まっているので、章は足さない。次の場所に書く（推奨案。ユーザーの確認待ち）。

| 書くこと | 場所 |
|---|---|
| スピーカー（I2S と I2C、ES8311）と microSD（SPI）の行 | 「I/O」の表 |
| `esp_codec_dev` | 「依存ライブラリ」の表 |
| コマンド `a`、`w`、`n`、`v` と、`p` に足す項目 | 「立ち上げ確認アプリ」のコマンドの表 |
| microSD の用意のしかた（FAT32、フォルダ、形式）と、出来事と音の対応の表 | 「運用上の注意」 |
| 警告音がカードに依らず鳴る理由、アンプを鳴らす間だけ入れる理由 | 「設計方針」 |

素材の出どころは書かない。

### 単体テスト

書かない。このリポジトリにはテストの環境が無く、確認は台上で行う（立ち上げ確認アプリと同じ扱い）。共通ライブラリへ移すときに、gtest とセットにする。

## 測り方

- 起動の記録（`b`）の `l3b_on_us` と `done_us` を、音を入れる前と後で比べる。変わらないこと
- IMU の統計（`i`）を取りながら `a` と `w` を鳴らし、周期のばらつきと取りこぼしを、鳴らさないときと比べる

### 結果（2026-12-11、CoreP4X の単体と USB、microSD なし）

起動の記録（リセットでの起動）:

| | `l3b_on_us` | `done_us` |
|---|---|---|
| 音を入れる前 | 109,649 | 165,144 |
| 音を入れたあと | 110,107 | 164,831 |

IMU を 1 kHz で 20 秒（約 20,000 回）読んだときの数字:

| 条件 | 周期を飛ばした回数 | 新しいデータが無かった回数 | 周期の最小 / 最大 [µs] | 読み出しの時間の最大 [µs] |
|---|---|---|---|---|
| 鳴らさない | 0 | 0 | 999 / 1003 | 522 |
| 警告のブザー音を鳴らし続ける（アンプの入り切りなし） | 0 | 0 | 999 / 1003 | 522 |
| 警告を 4 回入り切り（直す前） | 5 | 4 | 532 / 1180 | 1167 |
| 警告を 6 回入り切り（直したあと） | 0 | 2 | 914 / 1085 | 1070 |
| microSD から音声 3 回と警告音 1 回（アンプの入り切り 8 回、スピーカーから音が出ている状態） | 0 | 4 | 959 / 1041 | 1029 |

- 音を流すこと（I2S）は、IMU の読み出しに影響しない
- 影響するのは、スピーカーのアンプの入り切り。IO エキスパンダへの I2C のやり取りが、同じバスの IMU の読み出しを待たせる
- 直す前は、入り切り 1 回で I2C のやり取りが 16 回あった（値の書き込みで 3 回、出力への切り替えで 12 回、出力レジスタの読み戻しで 1 回）。出力への切り替えを最初の 1 回だけにし、重複していた読み戻しをやめて、3 回に減らした
- 直したあとも、入り切りのときに、IMU の読み出しが約 0.5 ms 遅れることがある（6 回の入り切りで 2 回）。周期を飛ばすことは無かった
- microSD から読みながら鳴らしても、同じ傾向だった（SPI での読み出しは、IMU の読み出しに影響しない）。遅れは、アンプの入り切りのときだけ
- 上の表の「microSD なし」の 4 行は、I2S のデータのピンを直す前に測ったので、スピーカーからは音が出ていなかった（I2S、I2C、アンプの入り切りの動きは同じ）
- 音が出ている間は、スピーカーの振動がジャイロに乗る。机に置いた単体で、1 kHz の値の標準偏差 [dps] が、鳴らさないとき x 0.18 / y 0.15 / z 0.15 → 鳴らしているとき x 0.30 / y 0.41 / z 0.17（20 秒のうち約 12 秒が音）。100 Hz に平均した値では x 0.14 → 0.10、y 0.05 → 0.10、z 0.04 → 0.05。機体に載せたときの大きさは、載せてから測る
- 完全に無くすには、アンプを入れたままにする（入り切りをしない）。鳴らしていないときの雑音の大きさを聞いてから決める

## 確認

| 確かめること | 合格の基準 | 結果（2026-12-11） |
|---|---|---|
| 通常のビルドと立ち上げ確認アプリのビルド | 両方通る | 合格。このリポジトリのソースからの警告なし |
| 通常のファームウェアで、microSD に素材を入れて電源を入れる | 起動の音声が 1 回、最後まで鳴る | 合格（リセットでの起動で確かめた。リセットから約 0.38 秒で鳴り始め、約 3 秒で鳴り終わる） |
| `n` を押していく | microSD の全部のファイルが、名前と一緒に順に鳴る | 状態は合格（32 個のうち 30 個を最後まで再生。44.1 kHz のステレオと大きさ 0 のファイルは、ログを出して飛ばした。後ろを切ったファイルは、読めるところまで再生）。聞いても問題なし |
| `w 1` で警告を入れる | 警告音が、切れ目に隙間や雑音なく繰り返す。`w 0` で止まる | 状態は合格（`warning=1 from_file=1`、`w 0` でアンプが切れる）。切れ目も、聞いて不自然ではない |
| `a` の直後に `w 1` | 音声が止まり、警告音が鳴る | 状態は合格（止めた音声は、再生した数に入らない）。聞いても問題なし |
| 警告が入っている間に `a` | 繰り返しの切れ目で音声が鳴り、警告音に戻る | 状態は合格（再生した数が 1 増える）。聞いても問題なし |
| `a` を連打する | 音声が積み上がらない。止まらない | 合格（200 ms おきに 6 回で、鳴ったのは 1 回。残りは `busy or duplicated`） |
| microSD を抜いて電源を入れる | 止まらずに動く。`w 1` でブザー音が繰り返し鳴る | 状態は合格（`sd=0`、`a` は失敗として数える、`n` はファイルが無い旨、`w 1` で `warning=1 from_file=0`、アンプのピンが入る）。音は未確認（聞く） |
| 起動の音声のファイルを 44.1 kHz のステレオに差し替える | 鳴らさずにログが出る。止まらない | 合格（差し替えの代わりに、同じ形式の試験用のファイルを `n` で鳴らして確かめた。ログを出して飛ばし、次のファイルが鳴る） |
| 鳴り始めと鳴り終わり | 大きなプチッという音が無い | 合格（聞いて、気になる音は無い） |
| 起動の記録の時間 | 音を入れる前と変わらない | 合格（上の表） |
| 鳴らしながらの IMU の読み取り | エラーと取りこぼしが 0 | 鳴らし続ける間は合格。アンプの入り切りのときに、読み出しの遅れが残る（上の表。microSD からの再生でも同じ）。I2C のエラーと、周期を飛ばした回数は 0 |
| 警告の入り切りを 50 ms おきに 20 回 | 固まらない。アンプが入ったままにならない | 合格（コンソールが応答し、`warning=0`、アンプのピンが切れている） |

聞いての確かめ（2026-12-11、ユーザー、机に置いた単体、音量 70）: 音量、鳴り始めと鳴り終わり、警告音の切れ目、鳴らしていない間の雑音の、どれも問題なし。アンプは、鳴らす間だけ入れる形のままにする。microSD が無いときのブザー音だけは、まだ聞いていない。

PC 上での確かめ（`wav_file.cpp` と `beep.cpp` を PC のコンパイラでビルドして実行）:

- 用意した 29 本の WAV は、全部が再生できる形式として読めた。`data` の前に `LIST` チャンクがあるファイル（PCM の先頭が 206 バイト目）も読めた
- 44.1 kHz のステレオのファイルは、読めたうえで、再生できない形式と判定した。大きさ 0 のファイルは、読めないと判定した。後ろ半分を切ったファイルは、ファイルの残りの大きさに直して読めた（奇数の 1 バイトは切り捨て）
- ブザー音は、10 ms ずつ作っても 1 回で作っても同じ波形になり、鳴らす区間の両端が 0、無音の区間が全部 0、150 ms の中に 300 周期（2000 Hz）だった

## 分かっていないこと

機体に載せてから、または聞いてから決める。

- スピーカーのアンプを入れた直後の雑音の大きさ。無音 20 ms で足りるか
- スピーカーがきれいに鳴る音の高さと音量。ブザー音の 2000 Hz と音量 70 は、出発点
- 警告音のファイルを繰り返したときの、切れ目の聞こえ方。不自然なら、ファイルの終わりを切り詰める
- アンプを入れたままにしたときの、鳴らしていない間の雑音の大きさ。小さければ、入れたままにして、IMU の読み出しの遅れを無くせる
- 射撃の振動で microSD の接触が切れるか。機体に載せてから見る
- 共通ライブラリへ移したあとの `esp_codec_dev` の扱い。ライブラリの依存に足すと、スピーカーを使わないファームウェアも取得することになる。サブモジュールの中に書いた依存が、pioarduino のビルドで解決されるかも分かっていない。移すときに確かめる

実装のときに分かったこと:

- `esp_codec_dev` の I2C アドレスは、1 ビットずらした形で渡す（`ES8311_CODEC_DEFAULT_ADDR` は `0x30`。ライブラリの中で 1 ビット戻して使う）。`AudioOutConfig` は 7 ビットの `0x18` で受け取り、渡すときにずらす
- `esp_codec_dev` は、pioarduino のビルドで、コンポーネントマネージャから取れた（`^1.5.10` の指定で 1.6.2）
- microSD の SPI は、出荷時ファームウェアと同じ `SPI3_HOST`、20 MHz まで。実機でのマウントは、カードを入れてから確かめる
- コーデックは、電源を入れた直後から I2C に応答した（やり直しなしで初期化できた）。電源は、リセットをまたいで入ったままになる（IO エキスパンダが出力を保つ）
- I2S の送信バッファは、ドライバが 64 バイトの倍数に揃えるので、256 フレーム × 4 個（約 21 ms）にした
- I2S のデータの 2 本は、出荷時ファームウェアのピンの表の名前と逆に使う。表は `DATA_OUT` が G5、`DATA_IN` が G3 だが、出荷時ファームウェアは「基板の配線のため」として 2 本を入れ替え、再生のデータを G3 から出している。最初は表の名前どおり G5 に出していて、状態の表示は全部正常なのに音が出なかった
- microSD は、64 GB のカードを FAT32（クラスタ 32 KB）でフォーマットしたものがマウントできた。カードが奥まで入っていないと、カードが無いときと同じエラー（`sdmmc_card_init failed (0x107)`）になる。IO エキスパンダの 13 番（入っていると LOW）で見分けられる

## 根拠

- 出荷時ファームウェア（M5CoreP4X-UserDemo）の `m5_corep4_pinmap.h`: ピンの割り当て
- 同 `otool_audio/include/audio_tools.h` と `audio_tools.cpp`: I2S のデータの 2 本を入れ替える設定（`i2s_cross_data_pins`）が既定で有効で、送信のデータのピンに `DATA_IN` の側を使うこと
- 同 `otool_audio/audio_chip_device/audio_es_es8311/audio_es_es8311.cpp`: `esp_codec_dev` での ES8311 の設定（I2C のバスのハンドルを渡す、MCLK を使う）
- 同 `otool_esp_component/idf_component.yml`: `espressif/esp_codec_dev` の版（`^1.5.10`）
- 同 `m5_corep4_component.cpp`: microSD を SPI でマウントしていること、音の電源のピンの扱い
- `esp_codec_dev` 1.6.2 の `platform/audio_codec_ctrl_i2c.c`: I2C アドレスを 1 ビット戻して使うこと
- M5IOE1 1.0.9 の `src/M5IOE1.cpp`: ピンへの書き込みが、読む → 書く → 読み戻す、の 3 回のやり取りになること。出力への切り替えが、4 つのレジスタを読む → 書く → 読み戻す、の 12 回になること
- ESP-IDF 5.5.5 の `components/fatfs/Kconfig`: 長いファイル名の設定（`FATFS_LFN_HEAP`）。既定は無効
- 実機の I2C スキャン（2026-12-10）: `0x18` が応答する
