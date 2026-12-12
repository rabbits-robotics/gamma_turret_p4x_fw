# CoreP4X の操作画面 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** CoreP4X の液晶とタッチで、起動のあと触らなくても内部状態が見えるホームと、モータを止めてから入る整備のページ（設定、調整）を出す。音量、明るさ、調整の値は、電源を切っても残る。

**Architecture:** LVGL（`esp_lvgl_port`）を、いまの `Display` が作ったパネルの上で動かす。LVGL と ESP-IDF を知らない 3 つの部分（設定の値 `settings`、モデルの形 `robot_view`、ページの移り変わり `ui_flow`）を先に作り、ホストの gtest で確かめる。その上に、LVGL の画面（`ui_home`、`ui_maint`、`ui_dialog`）を載せる。制御とは、`UiConfig` の関数の口と `HomeData` でつなぐ。ピン、`BoardPower`、`SoundPlayer`、`Display` を口につなぐのは `ui_table.hpp`。

**Tech Stack:** PlatformIO、pioarduino 55.03.312（ESP-IDF 5.5.5）、C++17、LVGL 9.5.0、`espressif/esp_lvgl_port` 2.x、`espressif/esp_lcd_touch` 1.x、`esp_lcd_touch_cst3xx`（出荷時ファームウェアの同梱品の写し）、NVS、gtest 1.15.2（ホスト。cmake、ninja、g++）、ffmpeg。

**Spec:** [docs/superpowers/specs/2026-12-12-corep4x-operation-screen-design.md](../specs/2026-12-12-corep4x-operation-screen-design.md)

## Global Constraints

- `pio run` は PowerShell から実行する（Git Bash からだと ESP-IDF が止まる）。2 つのビルドを同時に走らせない。pio は `~/.platformio/penv/Scripts/pio.exe`
- ファームウェアの確認は、`pio run -e corep4x` と `pio run -e bringup_test` が両方 `[SUCCESS]` で終わること、`src/` から警告が出ないこと、そのタスクに書いた台上の確認
- 単体テストは、ホストでビルドする。cmake と C++ のコンパイラがあればよい。リポジトリの直下から: `cmake -S test -B build -G Ninja && cmake --build build && ctest --test-dir build --output-on-failure`。cmake と ninja は、PlatformIO が入れたもの（`~/.platformio/packages/tool-cmake/bin`、`~/.platformio/packages/tool-ninja`）を PATH に足して使う。コンパイラは、PC に入っている g++（MinGW）。Docker は使わない
- `settings`、`robot_view`、`robot_shape`、`ui_flow`、`home_data`、`demo_home`、`ui_colors` は、ESP-IDF、FreeRTOS、LVGL のヘッダを `#include` しない
- 台上の確認は、CoreP4X の単体と USB で行う。書き込みは `pio run -e bringup_test -t upload`。コンソールからコマンドを送って、出力を読む。画面に何が出たか、どこを押したかは、ユーザーが見て、押して確かめる
- USB と、M5-Bus の 28 番への外部の 5V を、同時につながない
- アプリの大きさの上限は 1,530,000 バイト（`board_upload.maximum_size`）。超えるとビルドが止まる
- `sdkconfig.defaults` を変えたら、`sdkconfig.corep4x` と `sdkconfig.bringup_test` を消してからビルドする
- `ESP_ERROR_CHECK` と `abort` を、画面とタッチの処理に使わない。失敗はログと状態で返す。再起動しない
- LVGL の関数は、LVGL のタスクの中（部品の出来事、LVGL のタイマー）か、`UiPort::Lock` を取った中からだけ呼ぶ
- `UiConfig` の口（`on_maintenance_enter` / `on_maintenance_exit`）は、確認の YES のときだけ呼ぶ
- 通常のファームウェアの `read_home` は、初期値の `HomeData` を返す。見本の値は、立ち上げ確認アプリだけ
- 画面の文字は英字。フォントに無い記号は使わない（µs は `us`、→ は `->`）
- `components/esp_lcd_touch_cst3xx/` は、`CMakeLists.txt` から書き換えの部分を外す以外、中身を書き換えない
- `ui*.hpp/.cpp`、`touch.hpp/.cpp`、`settings*.hpp/.cpp` は、`board.hpp`、`board_power.hpp`、`sound_player.hpp`、`display.hpp` を `#include` しない（つなぐのは `ui_table.hpp`）
- C++ の書き方: 定数は `UPPER_SNAKE_CASE`、関数は `PascalCase`、変数は `snake_case`、メンバ変数は末尾に `_`。関数とクラスの `{` は次の行、`Type & name`、インデント 2。名前空間の別名（`namespace x = a::b;`）は使わない
- `#include` は、外部が `<...>`、このリポジトリのヘッダが `"..."`。C++ 標準 → ESP-IDF / FreeRTOS → 他リポジトリ（LVGL、M5IOE1、esp_lcd_touch など）→ 自分の順で、グループを空行で分ける。`.cpp` は対応するヘッダを先頭に置く
- 改行コードは LF
- ファイルに入れないもの: メールアドレス、PC のユーザー名、ホスト名、ローカルの絶対パス、シリアルポートの番号、タスク管理のリポジトリ名と Issue 番号
- コミットは、Task 3、Task 5、Task 7 の終わりの 3 回。どれも、ユーザーに見せて、承認のあとで行う。メッセージは 1 行。作業は `main` で行う。プッシュは、指示があってから
- `managed_components/` と `dependencies.lock` は `.gitignore` に入っている。コミットしない

## Review Focus

テストが通っても、使う人が困りやすい点。それぞれ、確かめる Step を書いてある。

1. 画面を触っている間、タッチの読み出しが IMU と同じ I2C のバスを使う。IMU の 1 kHz の読み出しが飛ばないか（Task 5 の Step 8）
2. タッチや LVGL の初期化に失敗したとき（I2C に応答が無い、メモリが足りない）に、再起動せず、ロゴかホームが出たまま、音とコンソールが動き続けるか（Task 4 の Step 8、Task 7 の Step 4）
3. YES を続けて 2 回押した、確認が出ている間に後ろのボタンを押した、ときに、口が 2 回呼ばれたり、確認なしで状態が変わったりしないか（Task 3 のテスト、Task 6 の Step 6）
4. 保存した値が、古い版の値、範囲の外、刻みに乗らない値、読めない、のときに、止まらずに既定の値で動くか。整備の途中で電源が切れても、変える前の値で起動するか（Task 1 のテスト、Task 6 の Step 7）
5. 制御のタスクが調整の値を読んでいる最中に、UI のタスクが保存しても、壊れた値を読まないか（Task 1 の Step 3 の `std::atomic`。コードを読んで確かめる）

---

### Task 1: テストの土台と、設定の値（`settings`）

**Files:**
- Create: `test/CMakeLists.txt`、`test/test_settings.cpp`、`src/settings.hpp`、`src/settings.cpp`
- Modify: `src/CMakeLists.txt`、`.gitignore`（`build/` を足す）、設計書（保存する値の形の 1 行）

**Interfaces:**
- Produces:

```cpp
// settings.hpp
enum class SettingId : uint8_t
{
  VOLUME, BRIGHTNESS, FIRE_PULSE, FIRE_PERIOD, LEG_KP, LEG_KD, SPIN_SPEED, MAX_SPEED, MAX_TURN, COUNT
};

// 値は、小数の桁ぶん 10 倍した整数（raw）で持つ。LEG KP 2.0 は 20、FIRE PULSE 1450 は 1450
struct SettingItem
{
  SettingId id;
  const char * key;     // 保存の鍵
  const char * name;    // 画面の名前（例: "LEG KP"）
  const char * tag;     // 名前の横の札（例: "SPRING"）。無ければ nullptr
  const char * unit;    // 単位（例: "us"）。無ければ ""
  int32_t default_raw, min_raw, max_raw, step_raw;
  uint8_t decimals;
  bool tune;            // TUNE のページに並べる
};

struct SettingsStore
{
  std::function<bool(const char * key, int32_t & raw)> read;   // 鍵が無い、読めないは false
  std::function<bool(const char * key, int32_t raw)> write;
};

class Settings
{
public:
  explicit Settings(const SettingsStore & store);
  void Load();                                    // 鍵が無い、範囲の外、刻みに乗らない、読めないは既定
  static const SettingItem & Item(SettingId id);
  int32_t edit_raw(SettingId id) const;           // 画面の上の値
  int32_t applied_raw(SettingId id) const;        // 効いている値（保存してある値）
  float applied(SettingId id) const;              // 制御が読む。別のタスクから呼んでよい
  bool Step(SettingId id, int direction);         // +1 / -1。範囲で止まる。変わったら true
  void ResetTuneToDefaults();                     // tune の項目の edit を既定に戻す
  size_t Changed(SettingId * out, size_t max) const;   // edit と applied が違う項目
  bool Save();                                    // 違う鍵だけを書き、applied を edit に合わせる。全部書けたら true
  static void Format(SettingId id, int32_t raw, char * buf, size_t size);   // "2.0"、"1450"
};
```

- [ ] **Step 1: 設計書を、この計画の形に合わせる**

「制御とつなぐ口」の `settings.value(TuneItem::LEG_KP)` を `settings.applied(SettingId::LEG_KP)` に直す。「保存」は、「値は、刻みの何倍かを整数（`int32`）で入れる（例: LEG KP 2.0 は 20）」を、「値は、小数の桁ぶん 10 倍した整数（`int32`）で入れる（例: LEG KP 2.0 は 20、SPIN SPEED 4.0 は 40）。刻みを変えても、保存した値の意味が変わらない。刻みに乗らない値は既定にする」に直す。「起動時に読む。鍵が無い、範囲の外、読めない」に「刻みに乗らない」を足す。

- [ ] **Step 2: テストの土台と、失敗するテストを書く**

`test/CMakeLists.txt` は、rabcl_esp32 の `test/CMakeLists.txt` と同じ作り（CMake 3.16、C++17、`-Wall -Wextra -Wpedantic`、FetchContent で googletest v1.15.2、`gtest_discover_tests`）。実行ファイルは `gamma_turret_p4x_fw_test`、インクルードは `../src`。

`test/test_settings.cpp`（保存先は、`std::map<std::string, int32_t>` と書いた回数を持つ偽物）:

```cpp
TEST(Settings, Defaults)          // applied: VOLUME 70, BRIGHTNESS 100, FIRE_PULSE 1450, FIRE_PERIOD 100,
                                  // LEG_KP 3.0f, LEG_KD 0.15f, SPIN_SPEED 4.0f, MAX_SPEED 1.0f, MAX_TURN 3.0f
TEST(Settings, Table)             // Item(LEG_KP): key "leg_kp", tag "SPRING", min 0, max 100, step 1, decimals 1, tune true
                                  // Item(LEG_KD): tag "DAMPER", max 100, step 1, decimals 2
                                  // Item(FIRE_PULSE): key "fire_pw", unit "us", min 1000, max 2000, step 10
                                  // Item(SPIN_SPEED): key "spin", min 0, max 80, step 5, decimals 1
                                  // Item(VOLUME): key "vol", step 5, tune false。Item(BRIGHTNESS): key "bl", min 10, step 10
TEST(Settings, StepStopsAtRange)  // LEG_KP を +200 回 → edit_raw 100、最後の Step は false。BRIGHTNESS を -20 回 → 10
TEST(Settings, NoDrift)           // LEG_KD を -15 回 → 0、+100 回 → 100。Format は "1.00"
TEST(Settings, Format)            // (FIRE_PULSE, 1450) "1450"、(LEG_KP, 30) "3.0"、(LEG_KD, 15) "0.15"、(LEG_KD, 5) "0.05"
TEST(Settings, ChangedAndSave)    // LEG_KP を -10 回 → Changed は {LEG_KP} だけ、applied(LEG_KP) は 3.0f のまま
                                  // Save() true → applied 2.0f、Changed 0 個、保存先は leg_kp = 20 の 1 回だけ書かれている
TEST(Settings, Load)              // leg_kp = 20 → 2.0f。fire_pw = 5000（範囲の外）→ 1450。spin = 42（刻みに乗らない）→ 4.0f
                                  // read が全部 false → 全部既定。Load のあと Changed は 0 個
TEST(Settings, ResetTune)         // VOLUME と LEG_KP と MAX_TURN を動かしてから ResetTuneToDefaults → LEG_KP 30、MAX_TURN 30、VOLUME は動かしたまま
TEST(Settings, SaveFails)         // write が false → Save() false、applied は変わらない、Changed に残る
```

- [ ] **Step 3: テストが失敗することを確かめる**

Run: Global Constraints のテストのコマンド
Expected: `settings.hpp` が無い、または未定義でビルドが失敗する

- [ ] **Step 4: `Settings` を書く**

項目の表は、設計書の「SETUP」と「TUNE」の表のとおり（`.cpp` の中の `constexpr` の配列）。`applied` の値は `std::atomic<int32_t>` の配列で持つ（制御のタスクが読む）。`edit` は UI のタスクだけが触る。`Format` は整数の割り算と余りで作り、`float` を通さない。

- [ ] **Step 5: テストが通ることを確かめる**

Run: 同じコマンド
Expected: 9 個とも PASS

- [ ] **Step 6: ファームウェアのビルドに入れる**

`src/CMakeLists.txt` の `SRCS` に `settings.cpp` を足す。
Run（PowerShell）: `& "$HOME\.platformio\penv\Scripts\pio.exe" run -e corep4x`
Expected: `[SUCCESS]`

---

### Task 2: ホームの値と、モデルの形（`home_data`、`demo_home`、`robot_shape`、`robot_view`）

**Files:**
- Create: `src/home_data.hpp`、`src/ui_colors.hpp`、`src/demo_home.hpp`、`src/demo_home.cpp`、`src/robot_shape.hpp`、`src/robot_view.hpp`、`src/robot_view.cpp`、`test/test_robot_view.cpp`、`test/test_demo_home.cpp`
- Modify: `test/CMakeLists.txt`、`src/CMakeLists.txt`

**Interfaces:**
- Produces:

```cpp
// home_data.hpp。PartState、LoadState、MotorView、HomeData は設計書の「ホームに渡す値」のとおり
enum class Motor : uint8_t {W_FL, W_FR, L_FL, L_FR, YAW, LOAD, PITCH, L_BL, L_BR, W_BL, W_BR, COUNT};
constexpr size_t MOTOR_VIEW_COUNT = static_cast<size_t>(Motor::COUNT);

// ui_colors.hpp（namespace ui_colors）。設計書の「色と文字」の表
struct Rgb {uint8_t r, g, b;};
constexpr Rgb BACKGROUND{0x04, 0x09, 0x0B}, MAIN{0x6F, 0xF0, 0xD2}, DIM{0x2B, 0x5D, 0x55},
  WARN{0xFF, 0xB0, 0x20}, ERROR_COLOR{0xFF, 0x4A, 0x3D}, WHITE{0xEA, 0xFF, 0xF9};

// demo_home.hpp。設計書の「見本の値」の表
void FillDemoHome(uint32_t t_ms, HomeData & out);

// robot_view.hpp（namespace robot_view）
constexpr uint8_t PART_BODY = 0xFE, PART_PANEL = 0xFD;   // それ以外の part は Motor の値
struct Point {float x, y;};
struct Rgba {uint8_t r, g, b, a;};
struct Polygon {Point pts[16]; uint8_t count; uint8_t part; Rgba fill; Rgba line; bool dashed;};
struct Segment {Point a, b; bool dashed;};
struct Label {Point center; const char * text; bool front; PartState state;};
struct Input {bool neck_valid; float neck_yaw_rad; PartState states[MOTOR_VIEW_COUNT];};
struct Scene
{
  std::vector<Polygon> polygons;       // 描く順
  std::vector<Segment> ground;         // 地面の輪と十字。DIM で描く
  bool arrow;                          // 前を示す三角を描くか
  Point arrow_pts[3];
  Point anchors[MOTOR_VIEW_COUNT];     // 引き出し線が指す点
  Label labels[4];                     // FL, FR, BL, BR
};
Point Project(float x, float y, float z);
void Build(const Input & in, Scene & out);   // out の vector は使い回す（毎回 clear して詰める）
```

- [ ] **Step 1: 失敗するテストを書く**

```cpp
// test_robot_view.cpp
TEST(RobotView, Project)            // (0, 0, 150) → (240, 244)。(0, 100, 150) → (174, 244)。(0, 0, 0) → (240, 322.15)。誤差 0.05
TEST(RobotView, HeadDoesNotRotate)  // neck 0 と 1.0 で、part が PITCH / LOAD の多角形の点が全部同じ
TEST(RobotView, ChassisRotates)     // φ = π/2 の anchors[W_FL] が、φ = 0 の anchors[W_FR] と同じ（誤差 0.05）
                                    // φ = 0 の anchors[W_FL] が Project(184·cos45°, 184·sin45°, 38)
TEST(RobotView, NeckInvalid)        // neck_valid = false、neck_yaw = 1.0 → φ = 0 のときと多角形が同じ。arrow は false
TEST(RobotView, Culling)            // φ を 0〜2π で 16 等分。多角形の数は毎回 0 より大きく、最小は最大の 60 % 以上。
                                    // どの多角形も count が 3〜16
TEST(RobotView, GroupOrder)         // φ = 0 で、L_FL の最後 < BODY の最初、BODY の最後 < PITCH の最初、PITCH の最後 < L_BL の最初
TEST(RobotView, StateColors)        // states[L_BL] = ERROR → part L_BL の線は全部 (255, 74, 61) で dashed。
                                    // WARN → (255, 176, 32)、dashed でない。NONE → (43, 93, 85)。OK → (111, 240, 210)
                                    // BODY と PANEL の線は、いつも (111, 240, 210)
TEST(RobotView, WheelFill)          // W_FL / W_FR の塗りは (234, 255, 249, 219)。W_BL / W_BR は (0, 0, 0, 235)
TEST(RobotView, LineFade)           // どの多角形も、線の a が 128〜255
TEST(RobotView, Labels)             // φ を 16 等分。labels は 4 個、text は "FL" "FR" "BL" "BR"、center.x は 120〜360
// test_demo_home.cpp
TEST(DemoHome, Values)              // t = 0: motors[W_BL] は WARN / 62 / 0.48f、motors[L_BL] は ERROR、pc_link、alert "L-BL NO FEEDBACK"、
                                    // neck_valid、neck_yaw 0.5f、load READY、fire false、run false、spin false、mode_valid
TEST(DemoHome, Phases)              // t = 2400: load FEED、fire、run。t = 4800: spin、run、load READY。t = 7200: load JAM、run false
```

- [ ] **Step 2: テストが失敗することを確かめる**

Run: テストのコマンド
Expected: ヘッダが無くてビルドが失敗する

- [ ] **Step 3: `home_data.hpp`、`ui_colors.hpp`、`demo_home` を書く**

- [ ] **Step 4: `robot_shape.hpp` と `robot_view` を書く**

形、見る向きの式、足回りの回し方、描く順、色、線の薄さ、引き出し線の点、名札の位置は、設計書の「モデル」のとおり。`robot_shape.hpp` は形の表（多角柱、押し出し、箱を、種類と数字の列で持つ）、`robot_view.cpp` は表から面を起こす処理。面の向きは、形の中心から見て外向きに決める。データなし（`NONE`）の部品の線は DIM。塗りの不透明度は、0〜255 に四捨五入する。

- [ ] **Step 5: テストが通ることを確かめる**

Run: テストのコマンド
Expected: Task 1 のぶんと合わせて全部 PASS

- [ ] **Step 6: ファームウェアのビルドに入れる**

`src/CMakeLists.txt` の `SRCS` に `demo_home.cpp` と `robot_view.cpp` を足す。
Run: `pio run -e corep4x`
Expected: `[SUCCESS]`

---

### Task 3: ページの移り変わり（`ui_flow`）

**Files:**
- Create: `src/ui_flow.hpp`、`src/ui_flow.cpp`、`test/test_ui_flow.cpp`
- Modify: `test/CMakeLists.txt`、`src/CMakeLists.txt`

**Interfaces:**
- Produces:

```cpp
// ui_flow.hpp
enum class Screen : uint8_t {BOOT, HOME, MENU_CONFIRM, SETUP, TUNE, PC, HOME_CONFIRM};
enum class UiEvent : uint8_t {BOOT_DONE, MENU, YES, NO, TAB_SETUP, TAB_TUNE, TAB_PC, HOME, VALUE_STEP};
enum class UiSound : uint8_t {OPEN, CURSOR, DECIDE, CLOSE};
constexpr uint32_t MENU_CONFIRM_TIMEOUT_MS = 5000;

struct UiFlowHooks
{
  std::function<void()> on_maintenance_enter;
  std::function<bool()> save;                    // 設定を保存する
  std::function<void()> on_maintenance_exit;     // save のあとに呼ぶ
  std::function<void(UiSound)> play_sound;
};

class UiFlow
{
public:
  explicit UiFlow(const UiFlowHooks & hooks);
  Screen screen() const;
  Screen tab() const;            // 整備で出ているタブ（SETUP / TUNE / PC）。HOME_CONFIRM の後ろにも使う
  bool maintenance() const;      // SETUP / TUNE / PC / HOME_CONFIRM
  void Handle(UiEvent event, uint32_t now_ms);
  void Tick(uint32_t now_ms);    // MENU_CONFIRM を開いてから 5 秒で HOME へ
};
```

- [ ] **Step 1: 失敗するテストを書く**

口を呼んだ順番を、文字列の列に記録する偽物を使う。

```cpp
TEST(UiFlow, BootToHome)            // 初めは BOOT。BOOT_DONE → HOME。BOOT で MENU を送っても BOOT のまま
TEST(UiFlow, MenuNo)                // HOME → MENU → MENU_CONFIRM → NO → HOME。記録は {"sound CLOSE"} だけ
TEST(UiFlow, MenuTimeout)           // MENU を t = 1000 で。Tick(5999) は MENU_CONFIRM のまま、Tick(6000) で HOME。口は呼ばれない
TEST(UiFlow, MenuYes)               // YES → SETUP、maintenance() true。記録は {"enter", "sound OPEN"}
TEST(UiFlow, DoubleYes)             // MENU_CONFIRM で YES を 2 回 → "enter" は 1 回
TEST(UiFlow, Tabs)                  // SETUP → TAB_TUNE → TUNE → TAB_PC → PC → TAB_SETUP → SETUP。切り替えるたびに "sound CURSOR"。
                                    // 同じタブを送っても鳴らない。HOME と MENU_CONFIRM では TAB_* を無視する
TEST(UiFlow, ValueStepSound)        // SETUP / TUNE で VALUE_STEP → "sound CURSOR"。HOME では鳴らない
TEST(UiFlow, HomeNo)                // TUNE → HOME → HOME_CONFIRM（tab() は TUNE）→ NO → TUNE。記録は {"sound CLOSE"}。save は呼ばれない
TEST(UiFlow, HomeConfirmNoTimeout)  // HOME_CONFIRM で Tick を 60 秒ぶん → HOME_CONFIRM のまま
TEST(UiFlow, HomeYes)               // YES → HOME、maintenance() false。記録は {"save", "exit", "sound DECIDE"} の順
TEST(UiFlow, HomeYesSaveFails)      // save が false でも、"exit" を呼んで HOME へ戻る（モータを止めたままにしない）
TEST(UiFlow, IgnoredEvents)         // MENU_CONFIRM / HOME_CONFIRM で MENU、HOME、TAB_*、VALUE_STEP を無視する。HOME で YES / NO を無視する
TEST(UiFlow, EmptyHooks)            // 口が全部空でも、落ちずに移り変わる
```

- [ ] **Step 2: テストが失敗することを確かめる**

- [ ] **Step 3: `UiFlow` を書く**

移り変わりは、設計書の「状態とページ」の図のとおり。

- [ ] **Step 4: テストが通ることを確かめる**

Run: テストのコマンド
Expected: Task 1、2 のぶんと合わせて全部 PASS

- [ ] **Step 5: ファームウェアのビルドに入れる**

`SRCS` に `ui_flow.cpp` を足す。`pio run -e corep4x` と `pio run -e bringup_test` が `[SUCCESS]`。

- [ ] **Step 6: ユーザーに見せて、承認のあとでコミットする**

個人情報の検査を、ステージした差分に掛けてから。メッセージの案: `設定の値、モデルの形、ページの移り変わりと、その単体テストを追加`

---

### Task 4: LVGL とタッチを入れる

画面を作る前に、LVGL とタッチだけを入れて、向き、アプリの大きさ、起動の時間を見る。

**Files:**
- Create: `components/esp_lcd_touch_cst3xx/`（`esp_lcd_touch_cst3xx.c`、`include/esp_lcd_touch_cst3xx.h`、`CMakeLists.txt`、`idf_component.yml`、`license.txt`、`README.md`）、`src/touch.hpp`、`src/touch.cpp`、`src/ui_port.hpp`、`src/ui_port.cpp`
- Modify: `src/board.hpp`、`src/board_power.hpp/.cpp`、`src/display.hpp/.cpp`、`src/bringup_test.cpp`、`src/idf_component.yml`、`src/CMakeLists.txt`、`sdkconfig.defaults`

**Interfaces:**
- Produces:

```cpp
// board.hpp（namespace board）
constexpr uint8_t TOUCH_I2C_ADDR = 0x58;
constexpr uint32_t TOUCH_I2C_HZ = 400000;
constexpr gpio_num_t TOUCH_INT_PIN = GPIO_NUM_1;
constexpr uint8_t IOE1_TOUCH_RST_PIN = M5IOE1_PIN_8;   // LOW でリセット。オープンドレイン
constexpr uint32_t TOUCH_RESET_LOW_MS = 100;

// board_power.hpp（BoardPower）
bool SetTouchReset(bool asserted);   // SetLcdReset と同じ作り

// display.hpp（Display）
esp_lcd_panel_handle_t TakePanel();  // ok でなければ nullptr。呼んだあとは、Draw と Fill が ESP_ERR_INVALID_STATE を返す

// touch.hpp
struct TouchConfig
{
  i2c_master_bus_handle_t bus = nullptr;
  uint8_t i2c_addr = 0x58;
  uint32_t i2c_hz = 400000;
  gpio_num_t int_pin = GPIO_NUM_NC;
  uint16_t x_max = 480, y_max = 480;
  bool swap_xy = false, mirror_x = true, mirror_y = true;
  uint32_t reset_low_ms = 100;
  std::function<bool(bool asserted)> set_reset;
};
class Touch
{
public:
  explicit Touch(const TouchConfig & config);
  esp_err_t Init();                      // リセットして、ドライバを作る。タスクから呼ぶ（待ちがある）
  esp_lcd_touch_handle_t handle() const; // 失敗していれば nullptr
};

// ui_port.hpp
struct UiPortConfig
{
  esp_lcd_panel_handle_t panel = nullptr;
  esp_lcd_touch_handle_t touch = nullptr;   // nullptr なら、タッチなし
  uint16_t h_res = 480, v_res = 480;
  int task_priority = 1;
  int task_core = 1;
  uint32_t task_stack = 16384;
};
class UiPort
{
public:
  esp_err_t Start(const UiPortConfig & config);   // LVGL を始め、画面とタッチを登録して、180° 回す
  bool Lock(uint32_t timeout_ms);
  void Unlock();
  uint32_t stack_free_bytes() const;              // LVGL のタスクのスタックの、最小の空き
};
```

- [ ] **Step 1: 入れる前の値を記録する**

いまの立ち上げ確認アプリを書き込む。起動のログの「3.3V が入る」時刻（ロゴの設計書の「測り方」）を 3 回、`i 20` の集計、ビルドの `Flash:` の数字（2 つのアプリ）、内蔵の RAM と PSRAM の空き（`heap_caps_get_free_size`。`p` に `heap: internal=… spiram=…` の行を足して読む）を控える。

- [ ] **Step 2: タッチのドライバを写す**

出荷時ファームウェア（M5CoreP4X-UserDemo。立ち上げの設計書に書いたコミット）の `components/m5_corep4_component/third_party_component/esp_lcd_touch_cst3xx/` から、Files の 6 つを写す。`cst3530_update/` は写さない。`CMakeLists.txt` は、`SRCS "esp_lcd_touch_cst3xx.c"`、`INCLUDE_DIRS "include"`、`REQUIRES "esp_lcd" "esp_driver_i2c"` に直す。

- [ ] **Step 3: 依存と設定を足す**

`src/idf_component.yml` に `lvgl/lvgl: "9.5.0"`、`espressif/esp_lvgl_port: "^2.7.2"`、`espressif/esp_lcd_touch: "^1.1.0"`。`src/CMakeLists.txt` の `REQUIRES` に `esp_lcd_touch_cst3xx`、`esp_lcd_touch`、`esp_lvgl_port`、`lvgl`。`sdkconfig.defaults` に、設計書の「LVGL の設定」の `sdkconfig` の行と、Montserrat の 10、12、14、16、20、26 を、理由のコメントと一緒に足す。

- [ ] **Step 4: `board.hpp`、`BoardPower::SetTouchReset`、`Display::TakePanel` を書く**

- [ ] **Step 5: `Touch` と `UiPort` を書く**

タッチの I2C の口の設定、`esp_lcd_touch_config_t` の値、LVGL のタスクとバッファの値は、設計書の「LVGL の設定」の 2 つの表のとおり。リセットのあと、ドライバを作るまでの順番と待ちは、出荷時ファームウェアの初期化の順番を読んで、同じにする。失敗したら、作ったものを放して、エラーを返す。

- [ ] **Step 6: 立ち上げ確認アプリに `u 1` を足す**

`u 1`: `Display` が `ok` なら、`Touch::Init` → `Display::TakePanel` → `UiPort::Start` の順に呼び、試しの画面を出す。試しの画面は、地の色の上に、四隅に 60 × 60 の四角（左上だけ白、ほかは主の色）、真ん中に `TOUCH x y`（最後に押した場所）の文字。`p` に `ui: started=%d touch=%d stack_free=%lu` の行を足す。UI を始めたあとの `t` は、エラーを表示する。

- [ ] **Step 7: ビルドして、大きさを見る**

`sdkconfig.corep4x` と `sdkconfig.bringup_test` を消してから、2 つのアプリをビルドする。
Expected: 両方 `[SUCCESS]`。`Flash:` の数字を控える。上限（1,530,000）を超えてビルドが止まったら、ESP-IDF の `partitions_singleapp_large.csv` を写した自前の表（`factory` だけ 3M にする。`nvs` と `phy_init` の場所は変えない）を置き、`platformio.ini` の `board_build.partitions` と `board_upload.maximum_size`、`sdkconfig.defaults` を直して、Ruling として記録する

- [ ] **Step 8: 台上で確かめる**

立ち上げ確認アプリを書き込む。

| すること | Expected |
|---|---|
| 起動して `u 1` | 試しの画面が出る。白い四角が、画面の左上（出荷時ファームウェアと同じ向きで見て）にある。文字が正しい向きで読める |
| 四隅と真ん中を押す（ユーザー） | `TOUCH x y` が、押した場所に合う（左上が 0 0 の近く、右下が 479 479 の近く）。合わなければ `mirror_x` / `mirror_y` を直して、設計書の表も直す |
| `p` | `ui: started=1 touch=1`、`stack_free` が 2,000 以上 |
| `t 1` | エラーの表示。画面は変わらない |
| リセットして、起動のログの時刻を 3 回 | 「3.3V が入る」時刻の延びを控える（見込みは、アプリが増えたぶん × 0.15 ms / KB） |
| `board.hpp` の `TOUCH_I2C_ADDR` を 0x59 にしてビルドしたもので `u 1` | 再起動しない。試しの画面は出る。`touch=0`。音（`a`）が鳴る。確かめたら 0x58 に戻す |
| `u 1` のあと `i 20` | エラーと、周期を飛ばした回数が 0 |

---

### Task 5: ホームを出して、測る

**Files:**
- Create: `assets/logo_58x58.argb8888`、`src/ui_theme.hpp`、`src/ui_theme.cpp`、`src/ui_home.hpp`、`src/ui_home.cpp`、`src/ui.hpp`、`src/ui.cpp`、`src/ui_table.hpp`
- Modify: `src/bringup_test.cpp`、`src/CMakeLists.txt`、設計書（「制御とつなぐ口」に足した口、「結果」の章）

**Interfaces:**
- Consumes: Task 1 の `Settings`。Task 2 の `HomeData`、`FillDemoHome`、`robot_view::Build`。Task 3 の `UiFlow`、`UiSound`。Task 4 の `Touch`、`TouchConfig`、`UiPort`、`Display::TakePanel`、`BoardPower::SetTouchReset`
- Produces:

```cpp
// ui.hpp
enum class MicroSdState : uint8_t {OK, NONE, ERROR};
struct SetupInfo {char version[17]; MicroSdState microsd; bool sound_ok;};

// 設計書の「制御とつなぐ口」に、画面とタッチを受け取る口を足したもの
struct UiConfig
{
  std::function<void(HomeData &)> read_home;
  std::function<void()> on_maintenance_enter;
  std::function<void()> on_maintenance_exit;
  std::function<void(int percent)> set_volume;
  std::function<bool(uint8_t percent)> set_backlight;
  std::function<void(UiSound sound)> play_sound;
  std::function<void(SetupInfo &)> read_info;
  // 画面が使えるようになるまで待って、パネルを受け取る。失敗なら nullptr。shown_us は、ロゴを出した時刻
  std::function<esp_lcd_panel_handle_t(int64_t & shown_us)> take_panel;
  TouchConfig touch;
  const uint8_t * logo_argb8888 = nullptr;   // 58 × 58
  uint32_t logo_min_ms = 1500;               // ロゴを出しておく最短の時間
};

struct UiStatus
{
  bool started, touch, failed;
  uint32_t fps;              // 直近 1 秒に、LVGL が画面へ流した回数
  uint32_t draw_ms_max;      // モデルの描画 1 回の時間の最大。読むと 0 に戻る
  uint32_t stack_free_bytes;
};

class Ui
{
public:
  Ui(const UiConfig & config, Settings & settings);
  esp_err_t Start();          // タスクを作って、すぐ戻る。起動の順番は設計書のとおり
  UiStatus status() const;
};

// ui_theme.hpp: 色（ui_colors から lv_color_t へ）、フォント（大きさ 5 段）、角を切った枠、札、ボタンを作る関数
// ui_home.hpp:
lv_obj_t * CreateHome(lv_obj_t * parent, const uint8_t * logo_argb8888, std::function<void()> on_menu);
void UpdateHome(const HomeData & data);   // 変わったところだけ描き直す
uint32_t TakeHomeDrawMsMax();

// ui_table.hpp
// power、sound、display は、Ui より長く生きていること
UiConfig MakeUiConfig(BoardPower & power, SoundPlayer & sound, Display & display, std::function<void(HomeData &)> read_home);
```

- [ ] **Step 1: 名札のロゴを作る**

Run（リポジトリの直下）: `ffmpeg -i assets/logo.png -vf "scale=58:58:flags=lanczos" -frames:v 1 -f rawvideo -pix_fmt bgra assets/logo_58x58.argb8888`
Expected: 13,456 バイト。`src/CMakeLists.txt` の `EMBED_FILES` に足す

- [ ] **Step 2: `ui_theme` を書く**

色とフォントの大きさは、設計書の「色と文字」。フォントは Montserrat の 10 / 12 / 16 / 20 / 26 を、設計書の 11 / 13 / 17 / 21 / 27 px の代わりに使う。

- [ ] **Step 3: `ui_home` を書く**

名札、上の札、計器、チップ、DRIVE、下の帯の位置と中身、状態ごとの見え方、「データが来ていないとき」の表は、設計書の「ホーム」のとおり。モデルは、LVGL の部品 1 つの描画の出来事の中で、`robot_view::Scene` を三角形（多角形は扇形に割る）と線で描く。淡い光は入れない。描き直すのは、首の角度が 0.5° 以上変わったときと、部品の状態が変わったときだけ（その部品の範囲だけを無効にする）。計器は、値が 0.2° 以上変わったとき。チップと札は、文字や状態が変わったとき。

- [ ] **Step 4: `Ui` を書く**

起動の順番は、設計書の「起動の順番」の 2〜7（`take_panel` で待つ → 明るさ → タッチ → LVGL → ロゴの最短の時間 → ホーム）。`read_home` は、LVGL のタイマー（100 ms）から呼ぶ。この Task では、MENU は `UiFlow` に渡すだけで、確認と整備の画面はまだ出さない（MENU を押すと、ログに 1 行出て、すぐ NO を送ってホームに残る）。

- [ ] **Step 5: `ui_table.hpp` を書く**

- `set_volume` は `SoundPlayer::SetVolume`、`set_backlight` は `Display::SetBacklight`
- `play_sound`: OPEN → `Sound::MENU_OPEN`、CURSOR → `MENU_CURSOR`、DECIDE → `MENU_DECIDE`、CLOSE → `MENU_CLOSE`
- `on_maintenance_enter` / `on_maintenance_exit`: ログに `maintenance enter` / `maintenance exit` を 1 行出すだけ
- `read_info`: 版は `esp_app_get_description()->version` を 16 文字まで。microSD は `SoundStatus::sd_mounted` が真なら `OK`、偽なら `NONE`（`ERROR` は、`SoundPlayer` が区別して返すようになるまで使わない）。音は `SoundStatus::codec_ok`
- `take_panel`: `Display::status()` を 20 ms ごとに見て、`ok` なら `TakePanel()` と `shown_us` を返す。`failed` なら `nullptr`
- `touch`: `board.hpp` の値と `power.SetTouchReset`、`power.bus()`
- `logo_argb8888`: 埋め込んだ `logo_58x58.argb8888`

- [ ] **Step 6: 立ち上げ確認アプリの `u` を、設計書の形にする**

`u 1` は `Ui::Start`（`MakeUiConfig` で作る。`read_home` は初期値）、`u 2` は `read_home` を `FillDemoHome` に切り替える、`u 0` は初期値に戻す。Task 4 の試しの画面は消す。`p` の行は `ui: started=… touch=… fps=… draw_ms=… stack_free=…`。

- [ ] **Step 7: ビルドして、見る**

2 つのアプリをビルドして、立ち上げ確認アプリを書き込む。

| すること | Expected |
|---|---|
| `u 1` | ホームが出る。見え方は「データが来ていないとき」の表のとおり（チップは暗い色で `--`、計器は `NO DATA`、PC LINK は異常の色、DRIVE は `---`） |
| `u 2`（ユーザーが見る） | 足回りが回る。頭は動かない。前輪が白、後輪が黒。W-BL が警告の色、L-BL が異常の色の破線で点滅。札が 2.4 秒ごとに変わる。計器の水平線とテープが動く。車輪の名札が車輪について回る |
| MENU を押す | ログに 1 行。画面は変わらない |

見た目で直すところがあれば、ユーザーに聞いて直す。

- [ ] **Step 8: 測って、作り方を確定する**

`u 2` のまま、設計書の「最初に測ること」の表を全部測る。画面をなぞり続けながらの `i 20` は、ユーザーに頼む。

| 測るもの | Expected |
|---|---|
| `p` の `fps` と `draw_ms`（10 回読む） | モデルが 1 秒に 10 回以上描けている（`draw_ms` が 100 より小さく、足回りが止まって見えない） |
| アプリの大きさ | 上限より小さい |
| 「3.3V が入る」時刻 | 控える |
| `i 20`（触らない、音あり）と `i 20`（なぞり続ける） | エラーと、周期を飛ばした回数が 0 |
| 音（`a`、`w 1`） | 途切れない |
| 内蔵の RAM と PSRAM の空き、`stack_free` | 控える |

届かないものは、設計書の表の「判断」の順に手を打つ（軽くする → 描く段を自前の描画に差し替える、タッチの読み出しの間隔を広げる、音の優先度を上げる）。打った手は Ruling として記録する。それでも届かないもの、受け入れるかをユーザーが決めるもの（起動の時間の延び）は、数字を見せて聞く。

- [ ] **Step 9: 設計書に結果を書く**

「制御とつなぐ口」の `UiConfig` に、足した口（`take_panel`、`touch`、`logo_argb8888`、`logo_min_ms`）を書く。設計書に「結果」の章を足し、Task 4 の Step 1 の値と、この Task の値を表にする。作り方（ア / イ）の確定と、打った手も書く。

- [ ] **Step 10: ユーザーに見せて、承認のあとでコミットする**

コミットは 2 つ。メッセージの案: `タッチのドライバを追加`（`components/esp_lcd_touch_cst3xx/`）、`液晶にホームを出す`（残り）

---

### Task 6: 整備のページ、確認、保存

**Files:**
- Create: `src/ui_maint.hpp`、`src/ui_maint.cpp`、`src/ui_dialog.hpp`、`src/ui_dialog.cpp`、`src/settings_nvs.hpp`、`src/settings_nvs.cpp`
- Modify: `src/ui.cpp`、`src/bringup_test.cpp`、`src/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 1 の `Settings`、`SettingsStore`。Task 3 の `UiFlow`、`Screen`。Task 5 の `Ui`、`SetupInfo`、`ui_theme`、`MakeUiConfig`
- Produces:

```cpp
// settings_nvs.hpp
SettingsStore MakeNvsSettingsStore(const char * name_space);   // "ui"。nvs_flash_init が済んでいなければ行う。int32 で読み書きする

// ui_maint.hpp
struct MaintCallbacks
{
  std::function<void(Screen tab)> on_tab;
  std::function<void(SettingId id, int direction)> on_step;
  std::function<void()> on_defaults;
  std::function<void()> on_home;
};
lv_obj_t * CreateMaint(lv_obj_t * parent, const MaintCallbacks & callbacks);
void ShowMaintTab(Screen tab, const Settings & settings, const SetupInfo & info, bool pc_link);   // 値と色を描き直す

// ui_dialog.hpp
// lines は、SAVE CHANGES の下に並べる行（無ければ 0 個）
void ShowConfirm(const char * title, const char * line1, const char * line2, const char * const * lines, size_t line_count,
  std::function<void()> on_yes, std::function<void()> on_no);
void CloseConfirm();
```

- [ ] **Step 1: `settings_nvs` を書く**

- [ ] **Step 2: `ui_dialog` を書く**

見た目は、設計書の「確認」。後ろのページを暗くして、押せなくする。YES / NO は、1 回押したら、閉じるまで押せなくする。

- [ ] **Step 3: `ui_maint` を書く**

MOTOR OFF の帯、タブ、SETUP、TUNE、PC（`NO PC LINK`）の位置と中身は、設計書のとおり。TUNE の行は、`Settings::Item` の `tune` が真の項目から作る。− / + は、押し続けると繰り返す（LVGL の長押しの繰り返し）。既定（`default_raw`）と違う行は、警告の色。

- [ ] **Step 4: `Ui` につなぐ**

- MENU → 確認（`MENU` / `MOTORS WILL BE` / `TURNED OFF.`）。`UiFlow::Tick` を LVGL のタイマーから呼ぶ
- `on_step`: `Settings::Step`。変わったら `UiEvent::VALUE_STEP`。VOLUME は `set_volume`、BRIGHTNESS は `set_backlight` を、その場で呼ぶ
- HOME → 確認（`HOME` / `MOTORS WILL BE` / `TURNED ON.`）。`Settings::Changed` の項目を `LEG KP 3.0 -> 2.0` の形で 4 行まで並べ、越えたら `+ N MORE`
- `UiFlowHooks::save` は `Settings::Save`
- 起動時: `Settings::Load` → `set_volume(applied(VOLUME))`、パネルを受け取ったら `set_backlight(applied(BRIGHTNESS))`

- [ ] **Step 5: ビルドする**

2 つのアプリが `[SUCCESS]`。単体テストも通る。

- [ ] **Step 6: 台上で、操作を確かめる（ユーザーが押す）**

立ち上げ確認アプリで `u 1`。設計書の「確認」の表の、MENU → NO、MENU → 5 秒待つ、MENU → YES、音量、明るさ、TUNE、DEFAULTS、PC のタブ、HOME → NO、HOME → YES の行を、上から順に行う。口が呼ばれた回数は、ログで数える。
Expected: 表の「合格の基準」のとおり。YES を素早く 2 回押しても、ログの `maintenance enter` は 1 行

- [ ] **Step 7: 台上で、保存を確かめる**

| すること | Expected |
|---|---|
| LEG KP を 2.0、音量を 40 にして HOME → YES。リセットして `u 1` → MENU → YES | TUNE の LEG KP が 2.0（警告の色）、音量が 40。起動の音声が小さい |
| LEG KP を 5.0 にして、HOME を押さずにリセット | 2.0 のまま |
| DEFAULTS → HOME → YES → リセット | LEG KP が 3.0 |
| `B`（起動の記録を消す）のあとリセット | 止まらない。設定は残っている（名前空間が別） |

---

### Task 7: 通常のファームウェア、README、全部の確認

**Files:**
- Modify: `src/main.cpp`、`README.md`、設計書（「結果」と「確認」の表）

**Interfaces:**
- Consumes: Task 5 の `MakeUiConfig`、`Ui`。Task 6 の `MakeNvsSettingsStore`。Task 1 の `Settings`

- [ ] **Step 1: `main.cpp` で UI を始める**

画面を始めたあとに、`static Settings settings(MakeNvsSettingsStore("ui"));`、`static Ui ui(MakeUiConfig(power, sound, display, [](HomeData &) {}), settings);`、`ui.Start();`。失敗したら警告を出すだけ。待たない。

- [ ] **Step 2: README を直す**

設計書の「README」の表のとおり。章は足さない。アプリの大きさと、3.3V を入れるまでの時間は、Task 5 で測った値にする。

- [ ] **Step 3: ビルドとテスト**

2 つのアプリが `[SUCCESS]`、単体テストが全部通る。

- [ ] **Step 4: 台上で、通常のファームウェアを確かめる**

通常のファームウェアを書き込む。設計書の「確認」の表のうち、次の行を行う。

| 行 | Expected |
|---|---|
| 通常のファームウェアで電源を入れる | ロゴのあと、触らなくてもホームが出る。「データが来ていないとき」の見え方。起動の音声が鳴る |
| microSD を抜いて電源を入れる | ホームが出る。止まらない。SETUP の microSD が `NONE` |
| MENU → YES → 音量を変える → HOME → YES | 効果音が鳴り、大きさが変わる。電源を入れ直しても残る |
| リセットを繰り返す（10 回） | 毎回ホームが出る（ログの `ui` の行で数える） |
| タッチの初期化の失敗（アドレスを 0x59 にしたビルド） | 再起動しない。ホームが出る。MENU は押せない。確かめたら戻す |

- [ ] **Step 5: 設計書に結果を書く**

「確認」の表に「結果」の列を足して埋める。分かったことを「実装のときに分かったこと」の章に書く。「分かっていないこと」から、分かったものを消す。

- [ ] **Step 6: ユーザーに見せて、承認のあとでコミットする**

メッセージの案: `整備のページと確認を追加し、通常のファームウェアで操作画面を出す`、`docs: 操作画面の計画と結果を追加`
