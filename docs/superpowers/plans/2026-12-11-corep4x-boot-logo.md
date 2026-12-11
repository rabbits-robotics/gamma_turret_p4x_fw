# CoreP4X で起動のロゴを出す Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 電源を入れると、CoreP4X の液晶（480 × 480）にロゴが出るようにする。microSD が無くても出て、電源の初期化と IMU の読み出しを遅らせない。

**Architecture:** 画面は `Display` のタスク 1 つが初期化する。タスクの中で、液晶の電源とリセット（IO エキスパンダ）、MIPI の PHY の LDO、DSI のバス、ST7102 のパネルを順に立ち上げ、ファームウェアに埋め込んだ絵（RGB565）を描いてから、バックライトを入れる。LVGL は使わない。`Display` は、電源の扱いを関数で受け取り、`BoardPower` を知らない形で書く。ピンと絵と `BoardPower` をつなぐのは `display_table.hpp`。

**Tech Stack:** PlatformIO、pioarduino 55.03.312（ESP-IDF 5.5.5）、C++17、ESP-IDF の `esp_lcd`（MIPI DSI）、`esp_lcd_st7102` 1.0.0（出荷時ファームウェアの同梱品の写し）、M5IOE1 1.0.9、ffmpeg（絵の変換）。

**Spec:** [docs/superpowers/specs/2026-12-11-corep4x-boot-logo-design.md](../specs/2026-12-11-corep4x-boot-logo-design.md)

## Global Constraints

- `pio run` は PowerShell から実行する（Git Bash からだと ESP-IDF が止まる）。2 つのビルドを同時に走らせない。pio は `~/.platformio/penv/Scripts/pio.exe`
- 単体テストは無い。各タスクの確認は、`pio run -e corep4x` と `pio run -e bringup_test` が両方 `[SUCCESS]` で終わること、このリポジトリのソース（`src/`）から警告が出ないこと、そのタスクに書いた台上の確認
- 台上の確認は、CoreP4X の単体と USB で行う。書き込みは `pio run -e bringup_test -t upload`。コンソールからコマンドを送って、出力を読む。画面に何が出たかは、ユーザーが見て確かめる
- USB と、M5-Bus の 28 番への外部の 5V を、同時につながない
- 画面の大きさは 480 × 480、色は RGB565（リトルエンディアン）。パネルの設定の値は、設計書の「設定の値」の表のとおり
- アプリの大きさは 1,536,000 バイト（`partitions_singleapp_large.csv` の 1,500 KB）より小さいこと。ビルドは確かめてくれないので、ビルドの出力の `Flash:` の数字を毎回見る
- `sdkconfig.defaults` を変えたら、`sdkconfig.corep4x` と `sdkconfig.bringup_test` を消してからビルドする
- `ESP_ERROR_CHECK` と `abort` を、画面の処理に使わない。失敗はログと状態で返す
- `display.hpp/.cpp` は、`board.hpp`、`board_power.hpp`、`display_table.hpp` を `#include` しない。設定は構造体で受け取る。コンストラクタはハードウェアに触らず、`Start()` でタスクを作って `esp_err_t` を返す
- `components/esp_lcd_st7102/` の中身は書き換えない
- C++ の書き方: 定数は `UPPER_SNAKE_CASE`、関数は `PascalCase`、変数は `snake_case`、メンバ変数は末尾に `_`。関数とクラスの `{` は次の行、`Type & name`、インデント 2。名前空間の別名（`namespace x = a::b;`）は使わない
- `#include` は、外部が `<...>`、このリポジトリのヘッダが `"..."`。C++ 標準 → ESP-IDF / FreeRTOS → 他リポジトリ（M5PM1、M5IOE1、esp_lcd_st7102）→ 自分の順で、グループを空行で分ける。`.cpp` は対応するヘッダを先頭に置く
- 改行コードは LF
- ファイルに入れないもの: メールアドレス、PC のユーザー名、ホスト名、ローカルの絶対パス、シリアルポートの番号、タスク管理のリポジトリ名と Issue 番号、使用機体の名前
- コミットは、タスクの途中ではしない。全タスクが終わってからユーザーに見せ、承認のあとで Task 5 のとおりにコミットする。作業は `main` で行う
- `managed_components/` と `dependencies.lock` は `.gitignore` に入っている。コミットしない

## Review Focus

この計画のタスクには自動テストが無い。使う人が困りやすい順に、レビューで見る点を並べる。それぞれ、台上の確認を持つタスクを書いてある。

1. 液晶の初期化が途中で失敗したとき（PSRAM が無い、LDO が取れない、パネルが作れない）に、再起動せず、液晶の電源を切って、音とコンソールが動き続けるか（Task 2 の Step 8）
2. アプリがパーティションより大きくなったときに、気づかずに書き込んで起動しなくなる（Task 1 の Step 5、Task 3 の Step 4）
3. 起動の直後に、音のタスク（アンプの入り切り）と画面のタスク（電源、リセット、バックライト）が同時に IO エキスパンダへ書いても、L3B が切れず、音も絵も出るか（Task 3 の Step 6）
4. 初期化が終わる前、失敗したあとに `Draw` / `Fill` / `SetBacklight` を呼んでも、止まらずにエラーを返すか（Task 2 の Step 7）
5. リセットや電源の入れ直しを繰り返したときに、毎回ロゴが出るか。前の絵や乱れた絵が見えないか（Task 3 の Step 7）

---

### Task 1: PSRAM、パーティション、ST7102 のドライバの取り込み

画面のコードを書く前に、設定だけを変えて、起動の時間への影響を単独で測る。

**Files:**
- Create: `components/esp_lcd_st7102/`（`esp_lcd_st7102.c`、`include/esp_lcd_st7102.h`、`CMakeLists.txt`、`idf_component.yml`、`license.txt`）
- Modify: `sdkconfig.defaults`、`platformio.ini`、`src/CMakeLists.txt`

**Interfaces:**
- Produces: コンポーネント `esp_lcd_st7102`（`#include <esp_lcd_st7102.h>`。`esp_lcd_new_panel_st7102`、`st7102_vendor_config_t`、`st7102_init_cmds`）。PSRAM（`MALLOC_CAP_SPIRAM` での確保）。1,500 KB のアプリのパーティション

- [ ] **Step 1: 入れる前の値を記録する**

いまの立ち上げ確認アプリを書き込み、リセットを 3 回行って `b` を読む。`l3b_on_us` と `init_done_us` の 3 回分を控える（入れる前の基準。約 110,000 と 165,000 のはず）。

- [ ] **Step 2: ドライバを写す**

出荷時ファームウェア（M5CoreP4X-UserDemo）の `components/m5_corep4_component/third_party_component/esp_lcd_st7102/` から、上の 5 つのファイルを `components/esp_lcd_st7102/` に写す。`test_apps/`、`README.md`、`CHANGELOG.md` は写さない。中身は書き換えない。

- [ ] **Step 3: 設定を足す**

`sdkconfig.defaults` に、設計書の「設定」の 5 行（`CONFIG_SPIRAM=y`、`CONFIG_SPIRAM_MEMTEST=n`、`CONFIG_SPIRAM_USE_CAPS_ALLOC=y`、`CONFIG_SPIRAM_IGNORE_NOTFOUND=y`、`CONFIG_PARTITION_TABLE_SINGLE_APP_LARGE=y`）を、理由のコメントと一緒に足す。`platformio.ini` の `[env:corep4x]` に `board_build.partitions = partitions_singleapp_large.csv` を足す。`src/CMakeLists.txt` の `REQUIRES` に `esp_lcd` と `esp_lcd_st7102` を足す。

- [ ] **Step 4: ビルドする**

`sdkconfig.corep4x` と `sdkconfig.bringup_test` を消す。

Run（PowerShell）: `& "$HOME\.platformio\penv\Scripts\pio.exe" run -e corep4x`、終わってから `& "$HOME\.platformio\penv\Scripts\pio.exe" run -e bringup_test`
Expected: 両方 `[SUCCESS]`。`src/` からの警告なし。作り直された `sdkconfig.corep4x` と `sdkconfig.bringup_test` に、上の 5 つの値が入っている。`esp_lcd_st7102` がビルドに入っている（ドライバが `cmake_utilities` を要求して取得に失敗したときは、止めて報告する。ドライバの中身は書き換えない）

- [ ] **Step 5: パーティションと大きさを確かめる**

`.pio/build/bringup_test/partitions.bin` を ESP-IDF の `gen_esp32part.py` で読み戻す（または書き込みのログを見る）。
Expected: `factory` の大きさが 1500K。`Flash:` の数字が 1,536,000 より小さい。

- [ ] **Step 6: 台上で、起動の時間と PSRAM を確かめる**

立ち上げ確認アプリを書き込み、起動のログを読む。リセットを 3 回行って `b` を読む。`p`、`a`（起動の音声）、`i 5` を送る。
Expected: ログに PSRAM の容量が出る（容量を控える）。`l3b_on_us` の延びが、Step 1 の値から 10 ms 以内。音が鳴る。IMU の `i2c_errors` と `timer_misses` が 0。起動の記録（`b`）に、Step 1 より前の記録が残っている（NVS の場所が変わっていない）

`l3b_on_us` が 10 ms を超えて延びたら、設計書の案 b（`CONFIG_SPIRAM_BOOT_INIT=n` にして、画面のタスクで `esp_psram_init()` を呼ぶ）に切り替え、Ruling として記録して、この Step をやり直す。

（実行の結果: `l3b_on_us` では起動の延びが見えず、起動のログの時刻で約 160 ms の延びが見つかった。案 b では戻せないと分かり、案 a のまま進めた。経緯と数字は、設計書の「案と選択」と「結果」にある。Task 3 の Step 6 の基準も、同じ理由で満たせていない）

---

### Task 2: 液晶の電源、`Display`、確認用の絵

**Files:**
- Create: `src/display.hpp`、`src/display.cpp`、`src/display_table.hpp`
- Modify: `src/board.hpp`、`src/board_power.hpp`、`src/board_power.cpp`、`src/bringup_test.cpp`、`src/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 1 の `esp_lcd_st7102` と PSRAM
- Produces:

```cpp
// board.hpp（namespace board）。値は設計書の「設定の値」の表
IOE1_LCD_PWR_EN_PIN, IOE1_LCD_RST_PIN, IOE1_LCD_BL_PWM_PIN, IOE1_LCD_BL_PWM_CH, LCD_BL_PWM_HZ,
LCD_H_RES, LCD_V_RES, LCD_DSI_LANES, LCD_DSI_LANE_MBPS, LCD_DPI_CLOCK_MHZ,
LCD_HSYNC_PULSE, LCD_HSYNC_BACK, LCD_HSYNC_FRONT, LCD_VSYNC_PULSE, LCD_VSYNC_BACK, LCD_VSYNC_FRONT,
LCD_PHY_LDO_CHANNEL, LCD_PHY_LDO_MV, LCD_RESET_LOW_MS, LCD_RESET_SETTLE_MS, LCD_DEFAULT_BACKLIGHT_PERCENT

// board_power.hpp（BoardPower）
bool SetLcdPower(bool on);
bool SetLcdReset(bool asserted);
bool SetBacklight(uint8_t percent);

// display.hpp。DisplayConfig と DisplayStatus は、設計書の「画面」のとおり
class Display
{
public:
  explicit Display(const DisplayConfig & config);
  esp_err_t Start();
  esp_err_t Draw(const uint8_t * rgb565);
  esp_err_t Fill(uint16_t rgb565);
  esp_err_t SetBacklight(uint8_t percent);
  DisplayStatus status() const;
};

// display_table.hpp。この Task では、boot_image は nullptr（黒）のまま
DisplayConfig MakeDisplayConfig(BoardPower & power);
```

- [ ] **Step 1: `board.hpp` に定数を足す**

- [ ] **Step 2: `BoardPower` に 3 つの関数を足す**

どれも `ioe1_mutex_` を取って書く。待ちは入れない。
- `SetLcdPower(true)`: 電源のピンを HIGH にして出力にする。`SetLcdPower(false)`: 先にリセットのピンを LOW にしてから、電源のピンを LOW にする
- `SetLcdReset`: ピンをオープンドレイン（`setDriveMode(pin, M5IOE1_DRIVE_OPENDRAIN)`）にしてから、`asserted` なら LOW、そうでなければ HIGH を書いて、出力にする
- `SetBacklight`: `setPwmFrequency(LCD_BL_PWM_HZ)` → `setPwmDuty(IOE1_LCD_BL_PWM_CH, percent, false, percent > 0)` → `setDriveMode(IOE1_LCD_BL_PWM_PIN, M5IOE1_DRIVE_PUSHPULL)`。100 を超える値は 100 にする

- [ ] **Step 3: `Display` を書く**

タスクの中の順番、失敗したときの片付け、パネルの設定の値は、設計書の「画面」のとおり。タスクはスタック 4096、優先度 1。`Draw` と `Fill` と `SetBacklight` は、`ok` になる前と `failed` のあとは `ESP_ERR_INVALID_STATE`、`Draw(nullptr)` は `ESP_ERR_INVALID_ARG` を返す。`Draw` と `Fill` はミューテックスで排他にする。`shown_us` は、バックライトを入れた時点の `esp_timer_get_time()`。

- [ ] **Step 4: `display_table.hpp` を書く**

`MakeDisplayConfig(BoardPower & power)`: `board.hpp` の値を `DisplayConfig` に入れ、`set_power`、`set_reset`、`set_backlight` を `power` の 3 つの関数につなぐ。`boot_image` は `nullptr`。

- [ ] **Step 5: 立ち上げ確認アプリにコマンドを足す**

起動で `Display` を始める（音を始めるところの次）。
- `k <0-100>`: `Display::SetBacklight`
- `t <0-3>`: 0 起動の絵（無ければ黒）、1 色の帯（バッファの左から、幅 96 ずつ 赤 `0xF800`、緑 `0x07E0`、青 `0x001F`、白 `0xFFFF`、黒 `0x0000`。バッファの左上に 48 × 48 の白い四角）、2 白、3 黒。色の帯は、PSRAM に 480 × 480 × 2 バイトを確保して作り、描いたら解放する
- `p`: `display: ok=%d failed=%d shown_ms=%ld stack_free=%lu` の行を足す
- `h` の一覧に `k` と `t` を足す。エラーのときは、エラーの名前を出す

- [ ] **Step 6: ビルドして、台上で絵を確かめる**

Run: Task 1 の Step 4 と同じ 2 つのビルド
Expected: 両方 `[SUCCESS]`、`src/` からの警告なし、`Flash:` が 1,536,000 より小さい

立ち上げ確認アプリを書き込み、`p` → `t 1` → `t 2` → `t 3` → `k 30` → `k 0` → `k 100` → `p`。
Expected: `display: ok=1 failed=0`、`shown_ms` が出る（値を控える）。ユーザーが見て、`t 1` で 5 色の帯がその色で出る（色が違えば、色の順番かバイトの順番を直してやり直す）。白い四角が画面のどの角に出たかを控える。`t 2` で白、`t 3` で黒。`k` で明るさが変わり、`k 0` で消える

- [ ] **Step 7: 台上で、呼ぶ順番の誤りを確かめる**

リセットの直後（1 秒以内）に `t 1` と `k 50` を送る。
Expected: 止まらない。初期化の前なら、エラーの名前（`ESP_ERR_INVALID_STATE`）が出る。そのあと `p` で `ok=1`

- [ ] **Step 8: 台上で、初期化の失敗を確かめる**

`sdkconfig.defaults` の `CONFIG_SPIRAM=y` を一時的に `n` にし、`sdkconfig.bringup_test` を消して、立ち上げ確認アプリをビルドして書き込む。`p` → `a` → `t 1`。
Expected: 再起動を繰り返さない。`display: ok=0 failed=1`。IO エキスパンダの出力レジスタで、液晶の電源のビット（bit 9）が 0。音が鳴る。`t 1` はエラーの名前を出す
終わったら `CONFIG_SPIRAM=y` に戻し、`sdkconfig.bringup_test` を消して、ビルドし直して書き込む。`p` で `ok=1` に戻ったことを確かめる。

- [ ] **Step 9: 台上で、IMU を測る**

`t 1` を出したまま `i 20`。続けて、`i 20` の途中で `a` と `w` を送る（音の設計書の測り方と同じ）。
Expected: `i2c_errors` と `timer_misses` が 0。周期の最小と最大、`no_new_data` を、画面を入れる前の値（音の設計書の結果の表）と並べて控える

- [ ] **Step 10: 共通ライブラリへ移せる形になっていることを確かめる**

`src/display.hpp` と `src/display.cpp` を、`board.hpp`、`board_power.hpp`、`display_table.hpp`、`BoardPower`、`board::` で検索する。
Expected: 当たらない

---

### Task 3: ロゴの絵と、通常のファームウェア

**Files:**
- Create: `assets/logo.png`、`assets/logo_480x480.rgb565`
- Modify: `src/display_table.hpp`、`src/main.cpp`、`src/CMakeLists.txt`（埋め込み。通らなければ `platformio.ini` も）

**Interfaces:**
- Consumes: Task 2 の `Display`、`MakeDisplayConfig`
- Produces: `MakeDisplayConfig` が、埋め込んだロゴを `boot_image` に入れて返す

- [ ] **Step 1: 絵を置いて、変換する**

ユーザーが用意した PNG（800 × 800、背景は透明）を `assets/logo.png` に置く。設計書の「ロゴの絵」のコマンドで `assets/logo_480x480.rgb565` を作る。Task 2 の Step 6 で、白い四角が出荷時の画面の向きの左上以外に出ていたら、コマンドのフィルターの最後に向きの補正（右下なら `hflip,vflip`）を足し、設計書のコマンドも同じに直す。
Expected: ファイルの大きさが 460,800 バイト

- [ ] **Step 2: 埋め込む**

`src/CMakeLists.txt` の `idf_component_register` に `EMBED_FILES "../assets/logo_480x480.rgb565"` を足す。`display_table.hpp` で、埋め込みのシンボル（`_binary_logo_480x480_rgb565_start` と `_end`）を `boot_image` と `boot_image_bytes` に入れる。大きさが `h_res × v_res × 2` と違うときは、`boot_image` を `nullptr` にして警告を出す。
ビルドでシンボルが見つからないときは、`platformio.ini` の `[env:corep4x]` に `board_build.embed_files = assets/logo_480x480.rgb565` を足す。どちらで通ったかを Ruling として記録する。

- [ ] **Step 3: 通常のファームウェアで画面を始める**

`src/main.cpp`: 音を始めたあとに、`static Display display(MakeDisplayConfig(power));` → `display.Start()`（失敗したら警告を出すだけ）。冒頭のコメントを、いまの中身に合わせる。

- [ ] **Step 4: ビルドする**

Run: 2 つのビルド
Expected: 両方 `[SUCCESS]`、`src/` からの警告なし。`Flash:` が、Task 2 より約 460,000 増えて、1,536,000 より小さい（数字を控える）

- [ ] **Step 5: 台上で、立ち上げ確認アプリのロゴを確かめる**

書き込んで、`p` → `t 1` → `t 0`。
Expected: 起動でロゴが出る。ユーザーが見て、向きが正しく、色が元の絵と同じで、上下左右が合っていて、切れていない。`t 0` でロゴに戻る。`shown_ms` を控える

- [ ] **Step 6: 台上で、通常のファームウェアを確かめる**

`pio run -e corep4x -t upload`。リセットして、起動のログを読む。
Expected: ロゴが出て、起動の音声も鳴る。ログの `l3b_on` が、Task 1 の Step 1 の値から 10 ms 以内。エラーのログが無い

- [ ] **Step 7: 台上で、繰り返しと、カード無しを確かめる**

リセットを 10 回繰り返す。ユーザーが USB を抜き差しして、電源の入れ直しを 3 回行う。microSD を抜いて、電源を入れる。
Expected: 毎回ロゴが出る。乱れた絵や前の絵が、目に付く長さで見えない。カードが無くてもロゴが出て、止まらない（音声は鳴らない）
終わったら、カードを戻し、立ち上げ確認アプリを書き込んでおく。

---

### Task 4: README と設計書

**Files:**
- Modify: `README.md`、`docs/superpowers/specs/2026-12-11-corep4x-boot-logo-design.md`

- [ ] **Step 1: README を直す**

設計書の「README」の表のとおり。章は足さない。使用機体は書かない。

- [ ] **Step 2: 設計書に結果を書く**

「測り方」に結果の節を足す（起動の記録の前後、PSRAM の容量、ロゴが出るまでの時間、アプリの大きさ、IMU の数字）。「確認」の表に結果の列を足す。「分かっていないこと」のうち、分かったものを「実装のときに分かったこと」に移す。設計から変えた点（Ruling）を、決めたことの節に反映する。

- [ ] **Step 3: 入れてはいけないものを検索する**

`src`、`components/esp_lcd_st7102`、`README.md`、設計書、この計画、`sdkconfig.defaults`、`platformio.ini` を、Global Constraints の「ファイルに入れないもの」で検索する。
Expected: 当たらない

---

### Task 5: ユーザーの確認とコミット

- [ ] **Step 1: 変えたファイルの一覧と、確認の結果、Ruling、残した点を、ユーザーに見せる**

- [ ] **Step 2: 承認を待つ**

- [ ] **Step 3: 承認のあと、ステージした差分を、ワークスペースの決まりの検査にかけてからコミットする**

コミットは 3 つ。メッセージは 1 行で、何をしたかだけを書く。

1. `docs: 起動のロゴの設計書と計画を追加` — `docs/superpowers/` の 2 つ
2. `ST7102 のドライバを追加` — `components/esp_lcd_st7102/`
3. `起動時に液晶へロゴを出す` — 残り全部
