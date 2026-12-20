# CoreP4X の本体の IMU で姿勢を推定する Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** CoreP4X の本体の IMU（LSM6DS3TR-C）を 1 kHz で読み、相補フィルタで Roll / Pitch / Yaw を推定して、`ImuState` の形で出し、ホームの計器に出す。

**Architecture:** マイコンに依らない 3 つ（軸の対応 `AxisMap`、センサの換算と初期化の手順 `LSM6DS3TRC` / `LSM6DS3TRCDriver`、姿勢の推定 `AttitudeFilter`）を rabcl に gtest 付きで足す。gamma_turret_p4x_fw は、rabcl をサブモジュールで取り込み、I2C の口と 1 kHz のタスク（`ImuTask`）でそれらをつないで `ImuStore` に出す。ホームは `ImuStore` を読む。

**Tech Stack:** C++17、rabcl（ament_cmake、gtest、`ros:jazzy-ros-base` の colcon）、PlatformIO、pioarduino 55.03.312（ESP-IDF 5.5.5）、esp_timer、FreeRTOS、I2C master ドライバ、gtest 1.15.2（ファームウェアのホストのテスト。cmake、ninja、g++）。

**Spec:** [docs/superpowers/specs/2026-12-20-imu-attitude-design.md](../specs/2026-12-20-imu-attitude-design.md)

## Global Constraints

- rabcl に、基板や機体に固有の値（I2C のアドレス、軸の対応、時定数）を入れない。rabcl のヘッダから、使う側のリポジトリや設計書を参照しない。式と約束は、ヘッダのコメントに書く
- rabcl は、ESP-IDF、FreeRTOS のヘッダを `#include` しない
- 起動の順番に待ちを入れない。1 kHz のタスクの中で、自分のコードから保存やログの出力をしない
- rabcl のテストは、ビルド用のコンテナの中で回す: `colcon build --packages-select rabcl` → `colcon test --packages-select rabcl` → `colcon test-result --test-result-base build/rabcl --verbose`。1 つだけ回すときは `colcon test --packages-select rabcl --ctest-args -R <テスト名>`。リンター（uncrustify、cppcheck、lint_cmake、xmllint）も `colcon test` に入っている
- ファームウェアのホストのテストは、リポジトリの直下から: `cmake -S test -B build -G Ninja && cmake --build build && ctest --test-dir build --output-on-failure`。cmake と ninja は PlatformIO が入れたもの、コンパイラは PC の g++（MinGW）。Docker は使わない
- `pio run` は PowerShell から実行する。2 つのビルドを同時に走らせない。pio は `~/.platformio/penv/Scripts/pio.exe`。`pio run -e corep4x` と `pio run -e bringup_test` が両方 `[SUCCESS]` で、`src/` と rabcl から警告が出ないこと
- 台上の確認は、ベース基板に載せた CoreP4X を USB で給電して行う。書き込みは `pio run -e bringup_test -t upload`。ポートは、スクリプトの引数で渡す（ファイルに書かない）
- 座標は、x が前、y が左、z が上。姿勢は REP-103（Yaw は左回りが正、Pitch は前が下がると正、Roll は右が下がると正）。加速度は、止まっているとき上向きに +1 g
- 1 g ＝ 9.80665 m/s²。ジャイロ 0.070 °/s/LSB、加速度 0.000244 g/LSB、温度 = 生の値 / 256 + 25 ℃
- C++ の書き方: 定数は `UPPER_SNAKE_CASE`、関数は `PascalCase`、変数は `snake_case`、メンバ変数は末尾に `_`。関数とクラスの `{` は次の行、`Type & name`、インデント 2。名前空間の別名は使わない
- `#include` は、外部が `<...>`、そのリポジトリ自身のヘッダが `"..."`。C++ 標準 → ESP-IDF / FreeRTOS → 他リポジトリ → 自分の順で、グループを空行で分ける。`.cpp` は対応するヘッダを先頭に置く。rabcl の中は、いまあるファイルの書き方に合わせる
- 改行コードは LF（rabcl も gamma_turret_p4x_fw も）
- ファイルに入れないもの: メールアドレス、PC のユーザー名、ホスト名、ローカルの絶対パス、シリアルポートの番号、タスク管理のリポジトリ名と Issue 番号
- コミットは、Task 3 の終わり（rabcl）と Task 6 の終わり（gamma_turret_p4x_fw）。どちらも、ユーザーに見せて、承認のあとで行う。メッセージは 1 行。作業は `main` で行う。プッシュは、指示があってから
- gamma_turret_p4x_fw のサブモジュールが指すコミットは、rabcl をプッシュしたあとのものにする。プッシュの前に進めるときは、`components/rabcl` の中で手元の rabcl から fetch して確かめ、ファームウェアのコミットは rabcl のプッシュのあとにする
- gamma_turret_p4x_fw には、立ち上げ確認アプリの温度の出力（`src/bringup_imu.cpp`、`README.md` の `i` の行）が未コミットで残っている。この計画のコミットに混ぜない

## Review Focus

テストが通っても、使う人が困りやすい点。それぞれ、確かめる Step を書いてある。

1. 走っている途中で I2C が失敗し続けたとき（センサが応答しない、バスが乱れた）に、止まらず、`valid` が偽になり、読めるようになったら自分で戻るか（Task 2 のドライバのテスト、Task 5 の Step 2 でコードを読む）
2. 機体が動いている最中、または加速度が 1 g から外れている最中に起動したとき、でたらめな傾きで有効にならないか（Task 3 の初期化のテスト、Task 5 の台上 9）
3. 読み出しの周期が飛んだとき（画面の描き直しで 1 ms 以上遅れる）に、姿勢が飛んだり NaN になったりしないか（Task 3 の「周期」「dt が大きい」のテスト、Task 5 の Step 2 の dt の切り方、台上 8b）
4. 真上、真下、真逆さまの近く（Pitch ±90°、Roll 180°）で、値が有限で、戻したら元に戻るか（Task 3 のテスト、Task 5 の台上 4b）
5. 軸の対応を、右手系でない組み合わせ（1 本だけ反転）で書いてしまったとき、ビルドで気づけるか（Task 1 のテスト、Task 4 の `static_assert`）

---

### Task 1: 軸の対応（rabcl `AxisMap`）

**Files:**
- Create: `include/rabcl/utils/axis_map.hpp`、`test/test_axis_map.cpp`
- Modify: `CMakeLists.txt`（`ament_add_gtest(test_axis_map …)`）

**Interfaces:**
- Produces（ヘッダだけ。`constexpr` にして、使う側が `static_assert` で確かめられるようにする）:

```cpp
namespace rabcl
{
// out[i] = sign[i] * in[index[i]]
struct AxisMap
{
  int index[3];
  float sign[3];

  constexpr void Apply(const float in[3], float out[3]) const;   // in と out は別の配列
  // index が 0, 1, 2 の並べ替えで、sign が ±1 で、右手系のまま（並べ替えの符号 × sign の積 ＝ +1）なら true
  constexpr bool IsValid() const;
};
}  // namespace rabcl
```

- [ ] **Step 1: 失敗するテストを書く**（`test/test_axis_map.cpp`）

| テスト | 入力 | 期待 |
|---|---|---|
| `Apply.PermutesAndSigns` | `{{1, 0, 2}, {-1, 1, 1}}`、in ＝ (1, 2, 3) | out ＝ (−2, 1, 3) |
| `IsValid.Identity` | `{{0, 1, 2}, {1, 1, 1}}` | 真 |
| `IsValid.OneFlipIsMirror` | `{{0, 1, 2}, {-1, 1, 1}}` | 偽 |
| `IsValid.TwoFlips` | `{{0, 1, 2}, {-1, -1, 1}}` | 真 |
| `IsValid.SwapOnlyIsMirror` | `{{1, 0, 2}, {1, 1, 1}}` | 偽 |
| `IsValid.SwapAndFlip` | `{{1, 0, 2}, {-1, 1, 1}}` | 真 |
| `IsValid.Cyclic` | `{{1, 2, 0}, {1, 1, 1}}` | 真 |
| `IsValid.DuplicateIndex` | `{{0, 0, 2}, {1, 1, 1}}` | 偽 |
| `IsValid.IndexOutOfRange` | `{{0, 1, 3}, …}`、`{{-1, 1, 2}, …}` | 偽 |
| `IsValid.SignNotUnit` | `{{0, 1, 2}, {1, 0.5f, 1}}`、`{…, {1, 0, 1}}` | 偽 |
| `IsValid.Constexpr` | `static_assert(AxisMap{{0, 1, 2}, {1, 1, 1}}.IsValid())` | コンパイルが通る |

- [ ] **Step 2: 回して、失敗を見る**（`axis_map.hpp` が無いので、ビルドが失敗する）
- [ ] **Step 3: `AxisMap` を書く**
- [ ] **Step 4: 回して、通るのを見る**（`--ctest-args -R test_axis_map`）

### Task 2: LSM6DS3TR-C（rabcl `LSM6DS3TRC`、`LSM6DS3TRCDriver`）

**Files:**
- Create: `include/rabcl/component/lsm6ds3tr_c.hpp`、`src/component/lsm6ds3tr_c.cpp`、`test/test_lsm6ds3tr_c.cpp`
- Modify: `CMakeLists.txt`（`RABCL_SRCS` と `ament_add_gtest`）

**Interfaces:**
- Produces: 設計書の「センサ」の節のとおり（`LSM6DS3TRCSample`、`LSM6DS3TRC`、`LSM6DS3TRCBus`、`LSM6DS3TRCConfig`、`LSM6DS3TRCDriver`）。設計書に無い決めごと:
  - `running()` が真になるのは、`settle_ms` が明けてから（最初に `Tick` が true を返す回から）。初期化の途中と `settle_ms` の間は偽
  - `settle_ms` の間も、`Tick` のたびに 12 バイトを読む（値は捨てる）。この間の失敗も数える
  - `error_count()` は、バスの `Read` / `Write` が false を返した回数。`WHO_AM_I` の値がちがうのは、数えない
  - `reinit_count()` は、リセットを書いたあと（手順 2 以降）から手順 1 に戻った回数。`WHO_AM_I` の読み直しは、数えない
  - 続けて失敗して手順 1 に戻るときは、待たずに、次の `Tick` で `WHO_AM_I` を読む
  - 待ちは `now_ms` の引き算（符号なし）で数える

- [ ] **Step 1: 失敗するテストを書く**（`test/test_lsm6ds3tr_c.cpp`）

偽のバス `FakeBus : public LSM6DS3TRCBus` を、テストのファイルの中に置く。操作を順に記録し（読み / 書き、レジスタ、値または長さ）、`WHO_AM_I` の値、12 バイトの中身、失敗させる操作を差し替えられるようにする。

| テスト | やること | 期待 |
|---|---|---|
| `Parse.LittleEndianSigned` | raw ＝ `{0x01, 0x00, 0xFF, 0xFF, 0x00, 0x80, 0x00, 0x10, 0x00, 0xF0, 0xFF, 0x7F}` | gyro ＝ (1, −1, −32768) × 0.070 °/s を rad/s に。accel ＝ (4096, −4096, 32767) × 0.000244 × 9.80665 m/s²。相対誤差 1e-5 |
| `TemperatureC.Scale` | `{0x00, 0x00}`、`{0x00, 0x01}`、`{0x00, 0xFF}` | 25、26、24 ℃ |
| `Driver.InitSequence` | `WHO_AM_I` ＝ 0x6A、`Tick` を 1 ms ごと | 操作の順: 読み 0x0F（1 バイト）→ 書き 0x12 ＝ 0x01 →（`reset_wait_ms` の間は操作なし）→ 書き 0x12 ＝ 0x44、0x13 ＝ 0x02、0x15 ＝ 0x00、0x10 ＝ 0x8C、0x11 ＝ 0x8C → 読み 0x22（12 バイト）が続く |
| `Driver.OneBusOperationPerTick` | 上と同じ流れで、`Tick` ごとに操作の数を数える | どの `Tick` でも 0 か 1 |
| `Driver.SettleThenRunning` | 設定の最後の書き込みから `settle_ms` の間 | `Tick` は false、`running()` は偽。明けた回から true、`running()` は真で、sample が偽のバスの中身と合う |
| `Driver.WrongIdWritesNothing` | `WHO_AM_I` ＝ 0x69 | 書き込みが 1 つも無い。`retry_ms` たつまで読み直さず、たったら 0x0F を読み直す。`error_count()` は 0 |
| `Driver.IdReadFailureRetries` | 0x0F の読みを失敗させる | 書き込みなし、`retry_ms` 後に読み直す。`error_count()` は 1 |
| `Driver.ConfigWriteFailureRestarts` | 0x13 の書き込みを 1 回失敗させる | `retry_ms` 後に 0x0F から始め直し、こんどは走り出す。`reinit_count()` は 1 |
| `Driver.ReinitAfterConsecutiveErrors` | 走っている状態で、読みを `max_consecutive_errors`（テストでは 5）回続けて失敗させる | 5 回めで `running()` が偽。次の `Tick` で 0x0F を読む。`reinit_count()` は 1、`error_count()` は 5。失敗をやめると、もういちど走り出す |
| `Driver.SuccessResetsConsecutiveCount` | 4 回失敗、1 回成功、4 回失敗 | `running()` は真のまま。失敗した `Tick` は false を返す |
| `Driver.TickWraparound` | `now_ms` を `0xFFFFFFF0` から始める | `reset_wait_ms` と `settle_ms` が、一周をまたいでも同じ回数で明ける |

- [ ] **Step 2: 回して、失敗を見る**
- [ ] **Step 3: 換算とドライバを書く**（設計書の「`LSM6DS3TRCDriver` の動き」の 1〜5 と、上の決めごと）
- [ ] **Step 4: 回して、通るのを見る**（`--ctest-args -R test_lsm6ds3tr_c`）

### Task 3: 姿勢の推定（rabcl `AttitudeFilter`）、README、rabcl の全体の確認

**Files:**
- Create: `include/rabcl/controller/attitude_filter.hpp`、`src/controller/attitude_filter.cpp`、`test/test_attitude_filter.cpp`
- Modify: `CMakeLists.txt`、`README.md`（「構成」の表の 3 行）

**Interfaces:**
- Consumes: `rabcl::Attitude`（`rabcl/controller/body_attitude.hpp`。`{yaw, pitch, roll}` の順）
- Produces: 設計書の「姿勢の推定」の節のとおり。式も設計書のとおり（初期化、更新、`Get`）

- [ ] **Step 1: 失敗するテストを書く**（`test/test_attitude_filter.cpp`）

テストの中の助け: `Up(roll, pitch)` ＝ その傾きで止まっているときの加速度 ＝ 9.80665 ×（−sin(pitch), sin(roll) cos(pitch), cos(roll) cos(pitch)）。`Run(filter, gyro, accel, dt, 秒)` ＝ 同じ入力で `Update` を繰り返す。ことわりが無ければ dt ＝ 0.001。

| テスト | やること | 期待 |
|---|---|---|
| `Init.FromFirstAccel` | 時定数 0.5。`Update`（gyro 0、`Up(20°, 0)`）を 1 回 | `initialized()` 真、Roll 20° ± 0.01°、Pitch 0、Yaw 0。`Up(0, 20°)` なら Pitch 20° |
| `Init.BeforeInitReturnsZero` | 作った直後 | `initialized()` 偽、`Get` は全部 0 |
| `Init.WaitsForPlausibleAccel` | accel の大きさを 0.4 g、1.6 g、0 にして `Update` | 偽のまま。1.0 g にした回で真 |
| `Init.IgnoresDt` | dt ＝ 0 で `Update`（`Up(20°, 0)`） | 真になり、Roll 20° |
| `Sign.Accel` | `Up(+10°, 0)`、`Up(0, +10°)` で初期化 | accel の y が正のとき Roll が正。accel の x が負のとき Pitch が正 |
| `Sign.Gyro` | 時定数 0。水平で初期化して、x / y / z まわりに +1 rad/s を 0.1 秒 | それぞれ Roll / Pitch / Yaw が +0.1 rad ± 1e-3。ほかの 2 つは 0 ± 1e-3 |
| `Integrate.Yaw` | 時定数 0.5、水平。z まわり 1 rad/s を 0.5 秒 | Yaw 0.5 rad ± 1e-3。Roll、Pitch は 0 ± 1e-3 |
| `TimeConstant.Decay` | 時定数 0.5。水平で初期化、gyro 0、accel ＝ `Up(10°, 0)` で 0.5 秒 | Roll ＝ 10° ×（1 − 1/e）＝ 6.32° ± 0.19°（残りのずれ 3.68° の ± 5 %） |
| `TimeConstant.Set` | 上と同じで、`SetTimeConstant(1.0f)` にして 1.0 秒 | 同じ Roll（± 0.19°） |
| `Bias.SteadyOffset` | 時定数 0.5、水平。gyro ＝ (0.05, 0, 0)、accel ＝ `Up(0, 0)` で 5 秒 | Roll ＝ asin(0.05 × 0.5) ＝ 1.43° ± 0.14°。Pitch、Yaw は 0 ± 0.01° |
| `Bias.SetGyroBiasCancels` | 上と同じで、`SetGyroBias({0.05, 0, 0})` | Roll 0 ± 0.01° |
| `Bias.YawDrifts` | 時定数 0.5、水平。gyro ＝ (0, 0, 0.01) で 10 秒 | Yaw 0.1 rad ± 1e-3。Roll、Pitch は 0 ± 0.01° |
| `Yaw.NotPulledBySingleAxisTilt` | 水平で初期化、gyro 0、accel ＝ `Up(10°, 0)` で 5 秒。`Up(0, 10°)` でも | Yaw の大きさが 0.01° 以内 |
| `Yaw.TwoAxisTilt` | 水平で初期化、gyro 0、accel ＝ `Up(10°, 10°)` で 10 秒 | Roll、Pitch が 10° ± 0.1°。Yaw の大きさが 2° 以内 |
| `GetRate.BiasRemoved` | gyro ＝ (0.1, 0.2, 0.3)、bias ＝ (0.01, 0.02, 0.03) で `Update` | (0.09, 0.18, 0.27) ± 1e-6。初期化の前は 0 |
| `Guard.ZeroAccelAfterInit` | 時定数 0.5、水平で初期化。accel ＝ 0、gyro ＝ (0, 0, 1) で 0.1 秒 | 値が有限。Yaw 0.1 rad ± 1e-3（ジャイロだけで進む） |
| `Guard.NonPositiveTimeConstant` | 時定数 0 と −1。水平で初期化、accel ＝ `Up(10°, 0)` で 1 秒 | Roll 0 ± 0.01°（引き寄せない）、値が有限 |
| `Guard.NonPositiveDt` | 初期化のあと、dt ＝ 0、−0.001 で gyro ＝ (1, 1, 1) | `Get` が変わらない |
| `Guard.LargeDt` | 時定数 0.5、水平。gyro ＝ (0, 0, 1)、dt ＝ 0.01 で 1 秒 | 値が有限。Yaw 1 rad ± 1e-3 |
| `Period.SameAngleAt1kHzAnd100Hz` | 時定数 0。z まわり 1 rad/s を 1 秒、dt ＝ 0.001 と 0.01 | Yaw の差が 0.1 % 以内 |
| `Long.StaysNormalized` | 時定数 0。gyro ＝ (0.3, −0.2, 0.5) を 1 kHz で 1000 秒。そのあと `Reset` せずに、時定数 0.5、gyro 0、accel ＝ `Up(0, 0)` で 20 秒 | 途中の値が有限。最後は Roll、Pitch が 0 ± 0.1° |
| `Wrap.FullTurn` | 時定数 0。z まわり 1 rad/s を 2π 秒 | Yaw が −π 〜 π の中で、0 ± 0.02 rad |
| `Singular.PitchNear90` | `Up(0, +90°)` と `Up(0, −90°)` で初期化し、gyro ＝ (0.5, 0.5, 0.5) で 1 秒 | 値が有限。初期化の直後の Pitch は ±90° ± 0.1° |
| `Reset.KeepsSettings` | 時定数 0.5、bias を入れ、初期化して回したあと `Reset` | `initialized()` 偽、`Get` は 0。もういちど初期化して同じ入力を入れると、`Reset` の前と同じ動き（時定数とバイアスが残っている） |

- [ ] **Step 2: 回して、失敗を見る**
- [ ] **Step 3: `AttitudeFilter` を書く**
- [ ] **Step 4: 回して、通るのを見る**（`--ctest-args -R test_attitude_filter`）
- [ ] **Step 5: README の「構成」の表に足す**: `component/` に LSM6DS3TR-C（IMU）、`controller/` に姿勢の推定（ジャイロと加速度の相補フィルタ）、`utils/` に軸の対応
- [ ] **Step 6: rabcl の全部のテストとリンターを回す**: `colcon build --packages-select rabcl && colcon test --packages-select rabcl && colcon test-result --test-result-base build/rabcl --verbose`。Expected: 失敗 0、エラー 0。前からあるテストも通る
- [ ] **Step 7: ユーザーに見せる**。承認のあとでコミット（`LSM6DS3TR-C、軸の対応、姿勢の推定（相補フィルタ）を追加` の 1 行）。プッシュは指示のあと。プッシュしたら、CI が通るのを見る

### Task 4: rabcl の取り込みと、IMU の値の形（gamma_turret_p4x_fw）

**Files:**
- Create: `src/imu_state.hpp`、`src/imu_store.hpp`、`src/robot.hpp`、`src/home_imu.hpp`、`src/home_imu.cpp`、`test/test_home_imu.cpp`、`test/test_robot.cpp`
- Modify: `.gitmodules` と `components/rabcl`（`git submodule add https://github.com/rabbits-robotics/rabcl.git components/rabcl`）、`src/CMakeLists.txt`（`home_imu.cpp`、`REQUIRES rabcl`）、`test/CMakeLists.txt`（`${FW_DIR}/components/rabcl/include` と、足したファイル）

**Interfaces:**
- Consumes: `rabcl::Attitude`、`rabcl::AxisMap`
- Produces:

```cpp
// imu_state.hpp（FreeRTOS を知らない）。中身は、設計書の「ImuState と受け渡し」のとおり
struct ImuState
{
  rabcl::Attitude attitude = {0.0f, 0.0f, 0.0f};  // [rad] yaw, pitch, roll
  float gyro[3] = {0.0f, 0.0f, 0.0f};             // [rad/s] 機体の軸 x, y, z
  bool valid = false;
  int64_t time_us = 0;
  float neck_yaw = 0.0f;
  float neck_pitch = 0.0f;
};

// imu_store.hpp
class ImuStore { public: void Set(const ImuState & state); ImuState Get() const; };

// robot.hpp
namespace robot
{
constexpr rabcl::AxisMap IMU_AXIS_MAP = {…};   // 仮の値。機体の z ＝ センサの −X。液晶の面を「後ろ」とする
static_assert(IMU_AXIS_MAP.IsValid(), "IMU_AXIS_MAP must be a proper rotation");
constexpr float IMU_TIME_CONSTANT_S = 0.5f;
}  // namespace robot

// home_imu.hpp
void FillAttitude(const ImuState & imu, HomeData & out);
```

仮の軸の対応の出し方: センサの軸の向きは、`i` の加速度の平均で確かめる（立てて置くと ax ≒ −1 g。液晶の面を上にして寝かせたとき、右の面を下にして倒したときに、どの軸が ±1 g になるかを読む）。上向きに +1 g と出る軸が、その向きを指している。機体の前 ＝ 液晶の面の反対、左 ＝ 液晶を後ろから見て左、上 ＝ センサの −X。右手系にならなければ、読みまちがい。

- [ ] **Step 1: 失敗するテストを書く**

| テスト | やること | 期待 |
|---|---|---|
| `FillAttitude.ValidConvertsToDegrees` | `valid` 真、attitude ＝ {yaw 0.5, pitch −0.25, roll 0.1} rad | `attitude_valid` 真、`yaw_deg` 28.648、`pitch_deg` −14.324、`roll_deg` 5.730（± 0.001） |
| `FillAttitude.InvalidClears` | `out` に値を入れておき、`valid` 偽の `ImuState` を渡す | `attitude_valid` 偽、3 つの角度が 0 |
| `FillAttitude.LeavesOtherFields` | `out.pc_link` を真にしておく | 真のまま |
| `Robot.ImuAxisMapIsValid` | `robot::IMU_AXIS_MAP.IsValid()` | 真 |
| `Robot.ImuAxisMapUpIsSensorMinusX` | センサの軸で (−1, 0, 0) を `Apply` | (0, 0, +1) |

- [ ] **Step 2: 回して、失敗を見る**（ホストのテスト。ヘッダが無いので、ビルドが失敗する）
- [ ] **Step 3: サブモジュールを足し、ヘッダと `FillAttitude` を書く**。`robot::IMU_AXIS_MAP` の前と左は、ここでは当て推量で入れてよい（Task 5 の Step 4 で実機に合わせて直す）
- [ ] **Step 4: 回して、通るのを見る**。Expected: 前からある 86 個と、足した分が全部通る

### Task 5: IMU を読むタスクと、立ち上げ確認アプリの `e`

**Files:**
- Create: `src/imu_task.hpp`、`src/imu_task.cpp`、`src/bringup_attitude.hpp`、`src/bringup_attitude.cpp`
- Modify: `src/CMakeLists.txt`、`src/bringup_test.cpp`（`e` のコマンドとヘルプ）、`src/bringup_imu.hpp` / `.cpp`（`PollKey` と、I2C のログを止める名前を、`bringup` の名前空間に出して共用する）

**Interfaces:**
- Consumes: `rabcl::LSM6DS3TRCDriver`、`rabcl::LSM6DS3TRCBus`、`rabcl::AxisMap`、`rabcl::AttitudeFilter`、`ImuStore`、`robot::IMU_AXIS_MAP`、`robot::IMU_TIME_CONSTANT_S`、`board::IMU_I2C_ADDR`、`board::IMU_I2C_HZ`、`BoardPower::bus()`
- Produces: 設計書の「IMU を読むタスク」のとおり（`ImuTaskConfig`、`ImuTaskStats`（`read_sum_us` を含む）、`ImuTask`）。それと:

```cpp
// bringup_attitude.hpp（GAMMA_BRINGUP_TEST のときだけ）
namespace bringup
{
// ImuTask を seconds 秒動かし、100 ms ごとに E の行を、終わったら S の行を出す。
// time_constant_s が 0 以下なら robot::IMU_TIME_CONSTANT_S。on_key は RunImuStats と同じ
void RunAttitude(i2c_master_bus_handle_t bus, int seconds, float time_constant_s, bool (* on_key)(char key) = nullptr);
}  // namespace bringup
```

決めごと:

- `ImuTask` のタスクは、タイマーの通知を 100 ms 待っても来なければ、止める合図を見てから待ち直す（`Stop` で抜けられるようにする）。スタックは 8192 バイト
- 周期の集計（`period_off`、`period_missed`、最小、最大）は、`running()` が真の間の、読み始めの時刻の差で取る。最初の 100 回は入れない（立ち上げ確認アプリの `i` と同じ）
- `e` の引数は `e <秒> [時定数 ms]`。`Dispatch` の `sscanf` は 2 つめの数を読まないので、`e` のときだけ行を読み直す。時定数は 0〜10000 ms（0 は、引き寄せをしない）。省いたら既定
- `e` は、動かしている間、I2C のドライバのログを止め、終わったら戻す。`w` で変えた警告も、始める前に戻す（`i` と同じ）

- [ ] **Step 1: `ImuTask` と `RunAttitude` を書く**（設計書のとおり。ホストのテストは無い。実機で確かめる）
- [ ] **Step 2: コードを読んで確かめる**
  - `running()` が真から偽に変わった回に、`valid` 偽を `Set` して、`AttitudeFilter::Reset` を呼んでいる
  - dt は、最初のサンプルと `Reset` のあとの最初のサンプルで 0、10 ms を超えたら 10 ms
  - タスクの中に、`printf`、`ESP_LOG*`、保存が無い
  - `Start` が、待たずに戻る
- [ ] **Step 3: ビルドする**: `pio run -e bringup_test`、`pio run -e corep4x`。Expected: 両方 `[SUCCESS]`、警告なし。大きさを記録する（足す前は、`bringup_test` が 1,598,386 バイト）
- [ ] **Step 4: 書き込んで、仮の軸の対応を実機に合わせる**。`e 10` を動かしながら、前に倒すと Pitch が正、右に倒すと Roll が正、上から見て左に回すと Yaw が増える、を見る。合わなければ `robot::IMU_AXIS_MAP` を直し、ホストのテストを回し直す
- [ ] **Step 5: 台上の確認 1〜9**（設計書の「確認」の表。8b は `i 60` と 3 回ずつ比べる）。結果を記録する
  - ユーザーの手が要るもの: 4、4b、5、6、9 の「動かしながら」、2 の「しばらく電源を切る」
  - 手が要らないもの: 1、3、7、8、8b、9 の「静置」

### Task 6: 通常のファームウェア、README、結果

**Files:**
- Modify: `src/main.cpp`（`ImuStore`、`ImuTask`、`read_home`。先頭のコメント）、`README.md`（「依存ライブラリ」「立ち上げ確認アプリ」「設計方針」）、設計書（「結果」の節）

**Interfaces:**
- Consumes: `ImuTask`、`ImuStore`、`FillAttitude`、`MakeUiConfig(power, sound, display, read_home)`

- [ ] **Step 1: `main.cpp` につなぐ**。`BoardPower::Init` と結果のログのすぐあとに、`ImuStore` と `ImuTask` を `static` で作って `Start`（失敗はログだけ）。`read_home` は `[&imu_store](HomeData & data) {FillAttitude(imu_store.Get(), data);}`
- [ ] **Step 2: ビルドする**（`corep4x`、`bringup_test`）。Expected: 両方 `[SUCCESS]`、警告なし
- [ ] **Step 3: 台上の確認 10、11**。通常のファームウェアを書き込み、ホームの計器が傾きに合って動くのをユーザーが見る。起動の記録は、立ち上げ確認アプリに戻して `b` で読む（足す前の値と比べる）
- [ ] **Step 4: README を直す**
  - 「依存ライブラリ」: rabcl（git submodule）の行
  - 「立ち上げ確認アプリ」: `e <秒> [時定数 ms]` の行
  - 「設計方針」: IMU の読み出しと推定の 1 項目（1 kHz で読む、推定は rabcl の相補フィルタ、起動で待たずに最初のサンプルで有効にする、Yaw は始めた時点が 0）
  - 「開発環境」の、ホストのテストの数など、変わった数字
- [ ] **Step 5: 設計書に「結果」の節を足す**（台上 1〜11 の値、ビルドの大きさ、分かったこと）
- [ ] **Step 6: 全部を回し直す**: ホストのテスト、`pio run -e corep4x`、`pio run -e bringup_test`
- [ ] **Step 7: ユーザーに見せる**。承認のあとでコミット（設計書と計画、コードと README）。ステージした差分に、個人情報の検査をかけてから
