# CoreP4X のビルド環境と立ち上げ確認アプリ（設計）

2026-12-07。

## 意図

M5Stack CoreP4X（ESP32-P4NRW32X、チップの版 v3.x）を載せるベース基板を発注する前に、CoreP4X の単体で確かめることがある（ベース基板の設計メモ [2026-12-06-corep4x-base-design.md](https://github.com/rabbits-robotics/gamma_turret_p4x_pcb/blob/main/docs/2026-12-06-corep4x-base-design.md) の 8 節）。そのうち、ファームウェアが要るのは次の項目。

| 8 節の番号 | 確かめること |
|---|---|
| 1、2、9 | 5V を入れてからファームウェアが動くまでの時間。入れ直しても毎回起動するか。4.4 V でも起動するか |
| 4 | M5-Bus の 3.3V の既定の状態と、ファームウェアが入れるまでの時間 |
| 5 | いまのビルド環境で、v3.x 向けにビルドして書き込めるか |
| 6 | 本体の IMU を I2C で 1 kHz で読めるか（周期のばらつき、取りこぼし）。静止時のノイズ |
| 10 | G39 の出力の電圧が 3.3V か |

CoreP4X が届く前に、ビルドが通るところまでを済ませる。届いた日は、書き込んで測るだけにする。

このリポジトリは、新しい基板の本番のファームウェアになる。最初に入れるのは、ビルド環境、ボードの電源の初期化、立ち上げ確認アプリの 3 つ。制御は、基板ができてから `gamma_turret_fw` から移す。

## ゴール / 非ゴール

- ゴール: PlatformIO で、チップの版 v3.x 向けのビルドが通る（通常のビルドと、立ち上げ確認アプリの 2 つ）
- ゴール: 起動時に、電源 IC（M5PM1）と IO エキスパンダ（M5IOE1）を初期化して、M5-Bus の 3.3V を入れる。この部分は本番でもそのまま使う
- ゴール: 立ち上げ確認アプリで、上の表の項目を、USB のコンソール、テスター、LED で確かめられる（オシロスコープは使わない）
- ゴール: USB をつながずに 5V だけで起動した回も、あとから USB をつないで結果を読める
- 非ゴール: 制御の移植（CAN、ESC、装填サーボ、上位との通信）。rabcl と rabcl_esp32 は、移すときに足す
- 非ゴール: 液晶、タッチ、音、microSD、Wi-Fi
- 非ゴール: IMU の本番のドライバと姿勢の推定。本番のドライバは rabcl 系に gtest とセットで書く（別の作業）。ここでは、読めるかと周期を測るための最小の読み出しだけを、立ち上げ確認アプリの中に書く
- 非ゴール: 射撃時の IMU のノイズの記録。PC をつながずに記録する仕組みが要るので、静止時の結果を見てから別に設計する
- 非ゴール: 消費電流の測定（8 節の 7）。液晶を最大輝度にする必要があるので、書き込む前に出荷時ファームウェアで測る
- 非ゴール: 起動時間を縮める調整（ログの量、ブートローダの設定）。まず既定の設定で測り、1 秒を超えたら別に手を入れる

## 制約

- ビルド環境は `gamma_turret_fw` と同じ PlatformIO + pioarduino 55.03.312（ESP-IDF 5.5.5）。`pio run` は PowerShell から、1 つずつ実行する
- 実装は C++。書き方は `gamma_turret_fw` に合わせる（定数は `UPPER_SNAKE_CASE`、`.hpp` / `.cpp`、関数とクラスの `{` は次の行、インデント 2、include の順番）
- 単体テスト無し。届く前の確認は `pio run`、届いてからは台上
- 実機が無い間は、I2C のアドレスやレジスタの既定値を確かめられない。分からない値は、決め打ちにせず、起動時に読んで記録する
- 起動時に待ちを入れない。初期化の途中で失敗しても止まらず、結果を記録して先へ進む
- README は handbook のテンプレートの章立てで書く。使用機体は書かない
- 個人情報（ユーザー名、ローカルの絶対パスなど）を入れない

## 案と選択

ボードの電源の初期化の作り方。

- A. M5Stack の公式ライブラリ（M5PM1、M5IOE1）を使う ← 採用（ユーザーの決定）。出荷時ファームウェアが使っているものと同じで、実機で動くことが分かっている。届いた日に測定まで進める見込みが高い。悪い点は、2 つで約 17,000 行あることと、使わない `espressif/i2c_bus` をビルドに含むこと
- B. 必要なレジスタだけを自前で書く ← 不採用。小さく、中身を全部把握できるが、実機が無いと合っているか確かめられない。A で測って起動が遅すぎると分かったら、置き換える
- C. Arduino と M5Unified にする ← 不採用。M5Unified の対応機種の一覧に CoreP4X がまだ無い。`gamma_turret_fw` は ESP-IDF なので、制御を移すときに書き直しが増える

A が PlatformIO で成り立つことは、使い捨てのプロジェクトで確かめた（2026-12-07）。

- 両ライブラリを `components/` に置き、`esp32-p4_r3` のボード定義でビルドが通った。警告は 0 件
- `espressif/i2c_bus` は、ライブラリの `idf_component.yml` を見て、ビルド時に自動で取得された（1.5.2、`managed_components/` に入る）
- できた `sdkconfig` は `CONFIG_ESP32P4_REV_MIN_301=y` で、`CONFIG_ESP32P4_SELECTS_REV_LESS_V3` は無効。何も指定しないと v3.1 以上向けになる
- 両ライブラリには、ESP-IDF 標準の I2C マスタのハンドル（`i2c_master_bus_handle_t`）を渡す `begin` がある。IMU は同じハンドルで直接読めるので、`i2c_bus` を通さない

## 決めたこと

「自分の判断」と書いた項目は、ユーザーが決めたものではなく、設計を書いた側の判断。

### リポジトリの構成

```
gamma_turret_p4x_fw/
├── platformio.ini
├── CMakeLists.txt
├── sdkconfig.defaults
├── .gitignore
├── LICENSE
├── README.md
├── boards/
│   └── m5stack-corep4x.json
├── components/
│   ├── M5PM1/     git submodule（https://github.com/m5stack/M5PM1.git）
│   └── M5IOE1/    git submodule（https://github.com/m5stack/M5IOE1.git）
├── src/
│   ├── CMakeLists.txt
│   ├── board.hpp           ピンと I2C アドレス
│   ├── board_power.hpp     電源の初期化
│   ├── board_power.cpp
│   ├── main.cpp            通常の app_main
│   ├── bringup_test.cpp    立ち上げ確認アプリ（起動の記録とコマンド）
│   ├── bringup_imu.hpp     立ち上げ確認アプリの IMU の読み出し
│   └── bringup_imu.cpp
└── docs/
```

- submodule のコミットは、出荷時ファームウェア（M5CoreP4X-UserDemo の 2bd4c44）が固定しているものに合わせる。M5PM1 は `be9a545`、M5IOE1 は `846eec7`。実機で動いている組み合わせだから（自分の判断）。ライブラリの版は M5PM1 が 1.0.7、M5IOE1 が 1.0.9。試しビルドに使った最新のコミット（`315d289`、`8401119`）との差は CI の設定ファイル 1 つだけで、ソースは同じ
- `.gitignore` は `gamma_turret_fw` と同じにする。`managed_components/` と `dependencies.lock` は git に入れない。`i2c_bus` の版は固定されないが、このファームウェアは `i2c_bus` の関数を呼ばない（自分の判断）
- `LICENSE` は MIT、著作権表示は `Rabbits Robotics`

### ビルド環境

- `platformio.ini`: 冒頭のコメントに、pioarduino を使う理由と版の組み合わせを `gamma_turret_fw` と同じように書く

| 環境 | 中身 |
|---|---|
| `corep4x`（既定） | 通常のファームウェア。`board = m5stack-corep4x`、`framework = espidf`、`-std=gnu++17` |
| `bringup_test` | 立ち上げ確認アプリ。`corep4x` を継承し、`-DGAMMA_BRINGUP_TEST` を足す |

- `boards/m5stack-corep4x.json`: platform に入っている `esp32-p4_r3.json` を元にする。変えるのは名前（`M5Stack CoreP4X (ESP32-P4NRW32X, 16MB Flash / 32MB PSRAM)`）、`vendor`（`M5STACK`）、`url`（`https://docs.m5stack.com/en/core/CoreP4X`）、`frameworks`（`espidf` を先に）。`chip_variant` は `esp32p4` のまま（`esp32p4_es` にすると v3 未満向けになる）
- `sdkconfig.defaults`: 各行に理由のコメントを付ける

| 設定 | 理由 |
|---|---|
| `CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y`、`CONFIG_ESPTOOLPY_HEADER_FLASHSIZE_UPDATE=y` | フラッシュは 16 MB |
| `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`、`CONFIG_ESP_CONSOLE_SECONDARY_NONE=y` | コンソールは側面の USB-C。G37（UART0 TX）は M5-Bus に出ているストラップピンなので、ログを出さない |
| `CONFIG_ESP_MAIN_TASK_STACK_SIZE=8192` | `gamma_turret_fw` で、既定の 3584 B では `ESP_LOGI` で溢れた |
| `CONFIG_ESP32P4_REV_MIN_300=y` | 起動できるチップの版の下限を v3.0 にする。ESP-IDF の既定は v3.1 で、そのままだと v3.0 のチップでは起動を拒否する。出荷時ファームウェアも v3.0 にしている |

- `CONFIG_ESP32P4_SELECTS_REV_LESS_V3` は書かない（v3 未満向けにしない）
- `CONFIG_FREERTOS_UNICORE` は書かない（デュアルコアで動かす）。`gamma_turret_fw` はデュアルコアのハング（esp-idf #18899）を避けてシングルコアにしている。この報告は v1.3 のチップのもので、v3.x で起きるかは分かっていない。出荷時ファームウェアはデュアルコアで動いている。IMU の 10 分の読み出しで固まらないかを見る。固まったら `CONFIG_FREERTOS_UNICORE=y` を足す（自分の判断）
- PSRAM は有効にしない。液晶を使うときに足す

### ピンとアドレス（`src/board.hpp`）

名前空間は `board`。出どころは CoreP4X の回路図と、出荷時ファームウェアのピン定義（`m5_corep4_pinmap.h`）。

| 定数 | 値 | 内容 |
|---|---|---|
| `I2C_PORT` | `I2C_NUM_0` | 本体の I2C |
| `I2C_SDA_PIN` / `I2C_SCL_PIN` | G11 / G9 | |
| `PM1_I2C_ADDR` | `0x6E` | 電源 IC。100 kHz で話す |
| `IOE1_I2C_ADDR` | `0x4F` | IO エキスパンダ。実機の I2C の走査で確かめたアドレス（2026-12-10）。400 kHz で話す |
| `IMU_I2C_ADDR` | `0x6A` | LSM6DS3TR-C。400 kHz で話す |
| `IOE1_L3B_EN_PIN` | `M5IOE1_PIN_12` | 周辺回路の 3.3V（L3B）のスイッチ。M5-Bus の 3.3V はここを通る |
| `MARKER_PIN` | G39 | M5-Bus の 21 番。ベース基板では SRV_TX。立ち上げ確認アプリで起動の目印に使う |

- `IOE1_I2C_ADDR` は、最初はライブラリの自動検出（`0xFF`。0x4F、0x6F、0x70〜0x76、0x50 の順に試す）にしていた。実機で 0x4F と分かったので、固定した

### 電源の初期化（`src/board_power.hpp` / `.cpp`）

クラス `BoardPower`。通常のファームウェアと立ち上げ確認アプリの両方が使う。

```cpp
struct BoardPowerReport
{
  esp_err_t i2c_err;            // I2C バスの生成
  int ioe1_err;                 // M5IOE1::begin の最後の戻り値
  uint32_t ioe1_attempts;       // M5IOE1::begin を呼んだ回数
  int pm1_err;                  // M5PM1::begin の戻り値
  uint16_t ioe1_mode_before;    // 触る前の方向レジスタ（getModeReg）
  uint16_t ioe1_output_before;  // 触る前の出力レジスタ（getOutputReg）
  int64_t l3b_on_us;            // L3B を入れ終えた時刻（esp_timer_get_time）。入れられなければ -1
  int64_t done_us;              // Init を抜ける時刻
};

class BoardPower
{
public:
  BoardPowerReport Init();
  bool SetL3b(bool on);  // 書いたあと出力レジスタを読み戻し、そのとおりなら true
  i2c_master_bus_handle_t bus() const;
  M5PM1 & pm1();
  M5IOE1 & ioe1();
};
```

`Init` の順番。出荷時ファームウェアの初期化（`m5_corep4_tool::init`）から、L3B を入れるのに要る部分だけを取った。

1. I2C マスタのバスを作る（`i2c_new_master_bus`、`I2C_NUM_0`、G11 / G9）
2. M5IOE1 を `begin`（400 kHz、`M5IOE1_INT_MODE_DISABLED`）。失敗したら、1 tick 待ってやり直す。1 秒たっても成功しなければ打ち切る。実機で、電源を入れた直後の起動（リセットの解除から約 0.1 秒）に IO エキスパンダが I2C に応答せず、3.3V が入らないことがあったため（2026-12-10）
3. 方向レジスタと出力レジスタを読んで、`BoardPowerReport` に入れる。L3B の既定の状態（8 節の 4）は、電源を入れ直した直後のこの値で分かる
4. L3B を入れる（12 番を出力にして High）。時刻を記録する
5. M5PM1 を `begin`（100 kHz）。ウォッチドッグを止める（`wdtSet(0)`）

- どの段で失敗しても、戻り値を `BoardPowerReport` に入れて次へ進む。M5IOE1 の `begin` が失敗したときは 3 と 4 を飛ばす
- 成功する経路には待ち（`vTaskDelay`）を入れない。待つのは、IO エキスパンダの初期化をやり直すときだけ。出荷時ファームウェアは L3B のあとに 50 ms 待つが、これは周辺の IC の初期化のためで、L3B を入れるだけなら要らない（自分の判断）。公式ライブラリの中の待ちは残る（電源 IC と IO エキスパンダの初期化でそれぞれ 10 ms、I2C の転送ごとに 0.5 ms。電源 IC が応答しないときは 0.8 秒待ってやり直す）
- 液晶とタッチのリセット線、液晶の電源、音の電源、USB の給電には触らない
- 電源ボタンの 2 回押しでの電源断は、`Init` では変えない。無効にできるかは、立ち上げ確認アプリのコマンドで確かめる（ライブラリに `setDoubleOffDisable` がある）

### 通常のファームウェア（`src/main.cpp`）

`BoardPower::Init` を呼び、結果を 1 回ログに出して、あとは何もしない。制御を移すときの土台にする。`GAMMA_BRINGUP_TEST` が定義されているときは、`app_main` を外す（`gamma_turret_fw` の試験モードと同じ形）。

### 立ち上げ確認アプリ（`src/bringup_test.cpp`）

`#ifdef GAMMA_BRINGUP_TEST` の中に自分の `app_main` を持つ。USB のコンソールから 1 行のコマンドで操作する。コンソールの読み方は `gamma_turret_fw` の `src/leg_friction_test.cpp` と同じにする。

起動のたびに、次の順で動く。

1. `app_main` の最初で、G39 を出力にして High にする。LED をつなげば「ファームウェアが動いた」目印になり、テスターで出力の電圧（8 節の 10）を測れる
2. 時刻を 2 つ読む。`esp_rtc_get_time_us()`（リセットからの時間。ROM とブートローダの時間を含む見込み。ソフトのリセットでは 0 に戻らない見込みなので、リセットの理由と一緒に記録する）と、`esp_timer_get_time()`
3. `BoardPower::Init` を呼ぶ
4. 起動の記録を NVS に書く。3.3V を入れたあとに書くので、起動の時間には入らない
5. コンソールのコマンドを待つ

起動の記録（1 回ぶん）:

| 項目 | 内容 |
|---|---|
| 通し番号 | NVS に持つ起動の回数 |
| リセットの理由 | `esp_reset_reason()` |
| `app_main` に入った時刻 | 上の 2 つの時刻 [µs] |
| 3.3V を入れ終えた時刻 | `l3b_on_us` |
| 初期化の結果 | `BoardPowerReport` の戻り値 3 つと、触る前のレジスタ 2 つ |
| 電源 IC が見ている電圧 | `readVin`（入力）と `read5VInOut`（5V の入出力）の両方 [mV] と、電源の種類（`getPowerSource`）。M5-Bus の 28 番は、出荷時ファームウェアでは `5V_INOUT` と呼ばれている。どちらの値に出るかは実機で確かめる。4.4 V の試験（8 節の 9）で、本体が見ている電圧が分かる |
| チップの版 | v3.0 か v3.1 か |
| 電源の設定 | `M5PM1::getPowerConfig`。bit3 が 5V の昇圧出力。USB なしで起動した回の、昇圧出力の状態が分かる |
| 起動の理由 | `M5PM1::getWakeSource`（bit1 入力の挿入、bit2 電源ボタン、bit6 5V の入出力の挿入）。読んだら消す |

- 直近の 16 回ぶんを NVS に残す。古いものから上書きする
- 入れ直しの試験（8 節の 2）は、10 回入れ直したあとに USB をつなぎ、通し番号が 10 増えていることと、どの回も初期化が成功していることを見る

コマンド:

| コマンド | 動き |
|---|---|
| `b` | 起動の記録を、新しい順に出す |
| `B` | 起動の記録と通し番号を消す |
| `s` | I2C のアドレス 0x08〜0x77 を走査して、応答したアドレスを出す |
| `p` | 電源の状態を出す。M5PM1 の入力電圧、5V の入出力の電圧、バッテリー電圧、電源の種類、電源の設定。M5IOE1 の方向と出力のレジスタ。チップの版 |
| `l <0\|1>` | L3B（M5-Bus の 3.3V）を切る / 入れる |
| `g <0\|1>` | G39 を Low / High にする |
| `d <0\|1>` | 電源ボタンの 2 回押しでの電源断を、有効 / 無効にする。変えたあとの設定を読み戻して出す |
| `o <0\|1>` | 電源 IC の 5V の昇圧出力（`setBoostEnable`）を切る / 入れる。変えたあとの電源の設定を読み戻して出す。設計メモ 8 節には「昇圧出力が切のときは、5V の挿入も起動の条件になる」とあるので、5V だけで起動しないときに試す |
| `i <秒>` | IMU を 1 kHz で読み、終わったら集計を出す。秒は 1〜3600。途中でキーを押すと、そこまでの集計を出してやめる |
| `r <秒>` | IMU を 1 kHz で読んでメモリにため、終わってから CSV で出す。秒は 1〜10 |
| `c <CTRL1_XL> <CTRL2_G> [<レジスタ> <値>]...` | 次の `i` / `r` から使う IMU の設定を差し替える（16 進）。追加のレジスタは 4 組まで |
| `h` | コマンドの一覧 |

IMU の読み出し:

- LSM6DS3TR-C。最初に `WHO_AM_I`（0x0F）が 0x6A であることを見る。違えば、読んだ値を出してやめる
- 設定: `CTRL3_C`（0x12）に BDU と IF_INC。ジャイロと加速度の出力レートは 1.66 kHz（1 kHz ちょうどの設定は無い。833 Hz の次が 1.66 kHz）。レンジはジャイロ ±2000 dps、加速度 ±8 g（自分の判断。機体で要るレンジは、姿勢の推定を作るときに決め直す）
- ジャイロのローパスフィルタ（LPF1）を入れる。`CTRL4_C`（0x13）の LPF1_SEL_G と、`CTRL6_C`（0x15）の FTYPE = 00b（1.66 kHz のとき帯域 315 Hz）。実機で、フィルタなしだと静置のノイズが 0.7〜1.4 dps あり、帯域 315 Hz で 0.13〜0.16 dps になった（2026-12-10）。機体で使う帯域は、制御を動かしてから決める
- 測定のたびに、ソフトウェアリセットをかけてから設定を書く。書いたあと、`CTRL1_XL`〜`CTRL10_C` を読み戻して 1 行出す
- `c` コマンドで、次の測定から使う `CTRL1_XL` と `CTRL2_G` の値と、その前に書くレジスタ（4 組まで）を差し替えられる。レンジ、出力レート、フィルタを、書き換えなしで比べるため
- レジスタのビットの値は、ST のデータシート（DocID030071 Rev 3）で確かめた。値は計画に書く
- 周期: `esp_timer` の 1000 µs の周期タイマでタスクを起こす（FreeRTOS の tick は 100 Hz なので、`vTaskDelayUntil` では 1 kHz にならない）。タスクの優先度は、コンソールのタスクより高くする
- 1 回の読み出し: `STATUS_REG`（0x1E）の 1 バイトと、`OUTX_L_G`（0x22）からの 12 バイトを、2 回の転送で読む。間の 0x1F が予約のレジスタなので、続けては読まない
- 読んでいる間は、コンソールに何も出さない

`i` の集計:

| 項目 | 内容 |
|---|---|
| 読んだ回数、I2C のエラーの回数 | |
| 新しいデータが無かった回数 | `STATUS_REG` の GDA が 0 だった回 |
| 周期 | 読み始めの時刻の差の、平均、最小、最大 [µs] |
| 周期が外れた回数 | 1000 µs から ±200 µs を超えた回。1500 µs を超えた回（取りこぼし）は別に数える |
| 1 回の読み出しにかかった時間 | 平均、最大 [µs] |
| ジャイロ 3 軸、加速度 3 軸 | 平均と標準偏差（dps、g）。標準偏差は、1 kHz の生の値と、10 回ぶんを平均して 100 Hz にした値の 2 通りを出す。BNO055 は 100 Hz で読んでいるので、比べるのは 100 Hz のほう（自分の判断）。IMU の中のフィルタは既定のまま |

- `r` の CSV: 1 行が `R,時刻 [µs],gx,gy,gz,ax,ay,az`（生の整数値）。行の頭の `R,` で、ほかの出力と分けられる

### README

handbook のテンプレートの章立てで書く。いま無いもの（CAN ID 一覧など）は、表の見出しだけを置く（自分の判断）。「ビルド・書き込み」に、立ち上げ確認アプリの節を作り、コマンドの表を載せる。「依存ライブラリ」に M5PM1 と M5IOE1（git submodule）、`i2c_bus`（ESP-IDF のコンポーネント管理が自動で取得）を書く。

## 測り方

実機が届いた日の順番。

1. 書き込む前: 設計メモ 8 節の 3、7、8 を、出荷時ファームウェアのまま確かめる。出荷時ファームウェアを `esptool` で読み出して手元に残す（戻せるようにする。git には入れない）
2. `bringup_test` を書き込む（8 節の 5）。`s` と `p` で、I2C のアドレスと電源の状態を見る
3. USB を抜き、M5-Bus の 28 番に 5V を入れて起動する。28 番（5V）、21 番（G39）、12 番（3.3V）のそれぞれと GND の間に、LED と 1 kΩ をつないでおき、5V の LED が点いてから、G39 と 3.3V の LED が点くまでの遅れを目で見る（8 節の 1、4）。テスターで 21 番の電圧を測る（8 節の 10）
4. 10 回入れ直す。電源ボタンの 2 回押しで切ったあとも試す（8 節の 2）。5V を 4.4 V に下げて同じことをする（8 節の 9）
5. USB をつなぎ、`b` で記録を読む
6. `i 600` で、IMU を 10 分読む（8 節の 6）。静止させておく

オシロスコープは使えない。起動の記録で分かるのは、チップのリセットが外れてから `app_main` に入るまでと、3.3V を入れ終えるまでの時間。5V を入れてからリセットが外れるまでの時間（電源 IC の中の時間）は、起動の記録には出ないので、LED を目で見て判断する（ユーザーの決定）。合否の線は 1 秒なので、ほぼ同時に点いて見えれば合格とする。遅れが見えて 1 秒に近いときだけ、スマートフォンで撮影して、コマ数から時間を出す（30 コマ/秒で 1 コマが約 33 ms）。

USB をつながずに起動すると、ログの出力先が無い。ESP-IDF の説明では、USB Serial/JTAG は、ホストが読まないとき最初の 1 回だけ 50 ms 待つ。起動の記録の時刻に、この待ちが入っているかを見る。

## 確認

届く前:

- PowerShell から `pio run -e corep4x` と `pio run -e bringup_test` が通る。このリポジトリのソースから警告が出ない
- できた `sdkconfig.corep4x` に `CONFIG_ESP32P4_REV_MIN_300=y` があり、`CONFIG_ESP32P4_SELECTS_REV_LESS_V3` が無効になっている
- 新しく clone して `git submodule update --init` をしたフォルダでも、同じようにビルドが通る

届いてから（台上）:

- 書き込めて、コンソールにコマンドの一覧が出る
- `s` で、0x6A（IMU）と 0x6E（電源 IC）を含むアドレスが出る
- `p` で、入力か 5V の入出力のどちらかの電圧が、5 V 前後の値で出る
- `l 0` と `l 1` で、M5-Bus の 12 番の電圧が 0 V と 3.3 V に変わる
- `g 0` と `g 1` で、M5-Bus の 21 番の電圧が変わる
- 電源を入れ直すと、`b` の通し番号が 1 増える
- `i 10` で、読んだ回数が 10,000 前後、I2C のエラーが 0 になる

## 分かっていないこと

設計を書いた時点で分かっていなかったことと、実機で分かったこと（2026-12-10、USB で給電）。

| 分かっていなかったこと | 実機での結果 |
|---|---|
| M5IOE1 の I2C アドレス | 0x4F |
| L3B の既定の状態 | 切。電源を入れた直後は、IO エキスパンダの方向と出力のレジスタが 0x0000 |
| 実機のチップの版 | v3.2 |
| 電源 IC の設定が、電源を切ったあとも残るか | 残らない。出荷時ファームウェアが入にしていた 5V の昇圧出力は、USB を挿し直すと切（電源の設定 0x17）に戻った |
| `esp_rtc_get_time_us()` が、電源を入れてからの時間を返すか | 電源を入れた直後の起動で 53 ms、PC からのリセットのあとは通電してからの時間が続く。リセットの解除からの時間として使える |
| デュアルコアのハングが v3.x で起きるか | IMU の 1 kHz 読み出しを 10 分続けて、起きなかった |
| ESP-IDF 5.5.5 で動くか | 動いた |

まだ分かっていないこと:

- M5-Bus の 5V を入れただけで電源 IC が起動するか（USB を挿しただけでは、ボタンなしで起動した）。基板を組んでから確かめる

## 根拠

- [M5CoreP4X-UserDemo](https://github.com/m5stack/M5CoreP4X-UserDemo)（出荷時ファームウェア、2bd4c44）。`components/m5_corep4_component/m5_corep4_pinmap.h`、`m5_corep4_component.cpp` の `m5_corep4_tool::init`
- [M5PM1](https://github.com/m5stack/M5PM1)、[M5IOE1](https://github.com/m5stack/M5IOE1)（MIT）
- [CoreP4X の回路図](https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/1302/CoreP4X_SCH_20261112.pdf)
- [ESP32-P4 Chip Revision v3.x User Guide](https://documentation.espressif.com/esp32-p4-chip-revision-v3.x_user_guide_en.html)
