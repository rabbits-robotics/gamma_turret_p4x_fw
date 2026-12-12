// 液晶（MIPI DSI、パネルの IC は ST7102）の初期化と、画面全体の絵を出すこと
//
// タスクを 1 つ作り、その中で、液晶の電源とリセット、MIPI の PHY の電源、DSI のバス、パネルを順に立ち上げ、
// 起動の絵を描いてから、バックライトを入れる。初期化が終わると、タスクは終わる。
// 初期化には約 0.8 秒かかるので、Start() を呼んだ側は待たない。
// 途中で失敗したら、作ったものを放し、液晶の電源を切って、failed にする。止まらない。
// 画面のバッファは PSRAM に確保される（ESP-IDF のドライバの決まり）。PSRAM が無いと失敗する。
// 初期化のあと、TakePanel() でパネルを渡すと、画面を描くのは渡した先になる。
#ifndef GAMMA_TURRET_P4X_FW__DISPLAY_HPP_
#define GAMMA_TURRET_P4X_FW__DISPLAY_HPP_

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>

#include <esp_err.h>
#include <esp_ldo_regulator.h>
#include <esp_lcd_mipi_dsi.h>
#include <esp_lcd_types.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

struct DisplayConfig
{
  uint16_t h_res = 480;
  uint16_t v_res = 480;
  uint8_t dsi_lanes = 2;
  uint32_t dsi_lane_mbps = 700;
  uint32_t dpi_clock_mhz = 24;
  uint16_t hsync_pulse = 2;
  uint16_t hsync_back = 40;
  uint16_t hsync_front = 40;
  uint16_t vsync_pulse = 4;
  uint16_t vsync_back = 8;
  uint16_t vsync_front = 200;
  int phy_ldo_channel = 3;        // MIPI の PHY の電源。チップの中の LDO
  int phy_ldo_mv = 2500;
  uint32_t reset_low_ms = 100;    // リセットを LOW にしておく時間
  uint32_t reset_settle_ms = 120; // リセットを離してから、コマンドを送るまでの時間
  uint8_t backlight_percent = 100;
  // 起動の絵。RGB565（リトルエンディアン）、h_res × v_res、バッファの並びのまま描く。
  // nullptr か、大きさが h_res × v_res × 2 でなければ、黒のまま
  const uint8_t * boot_image = nullptr;
  size_t boot_image_bytes = 0;
  // 液晶の電源、リセット（真で掛ける）、バックライト（0〜100）。できたら true を返す。空なら何もしない
  std::function<bool(bool on)> set_power;
  std::function<bool(bool asserted)> set_reset;
  std::function<bool(uint8_t percent)> set_backlight;
};

struct DisplayStatus
{
  bool ok;                    // 初期化の手順が最後まで通って、絵を出せる（液晶からの応答は確かめていない）
  bool failed;                // 初期化に失敗した
  int64_t shown_us;           // 起動の絵を描いて、バックライトを入れた時刻（esp_timer_get_time）。まだなら -1
  uint32_t stack_free_bytes;  // 初期化のタスクのスタックの、最小の空き。タスクが終わるまでは 0
};

// コンストラクタはハードを触らない。Start() でタスクを作る
class Display
{
public:
  explicit Display(const DisplayConfig & config);

  // タスクを作って、すぐ戻る。作れなければ ESP_ERR_NO_MEM、2 回目は ESP_ERR_INVALID_STATE
  esp_err_t Start();

  // 画面全体を描く。rgb565 は h_res × v_res × 2 バイト。コピーが終わってから戻る。
  // 初期化が終わる前と、失敗したあとは ESP_ERR_INVALID_STATE。タスクから呼ぶ
  esp_err_t Draw(const uint8_t * rgb565);
  // 画面全体を 1 色で塗る。戻り値は Draw と同じ
  esp_err_t Fill(uint16_t rgb565);
  // バックライトの明るさ（0〜100）。戻り値は Draw と同じ。切り替えられなければ ESP_FAIL
  esp_err_t SetBacklight(uint8_t percent);

  // パネルを、画面を描く別の仕組み（LVGL）へ渡す。初期化が終わる前と、失敗したあとは nullptr。
  // 呼んだあとは、Draw と Fill が ESP_ERR_INVALID_STATE を返す（画面は、渡した先が描く）。SetBacklight は使える
  esp_lcd_panel_handle_t TakePanel();

  DisplayStatus status() const;

private:
  static void TaskEntry(void * arg);
  void Run();
  esp_err_t Init();
  void Release();

  DisplayConfig config_;
  TaskHandle_t task_ = nullptr;
  SemaphoreHandle_t mutex_ = nullptr;  // Draw と Fill の排他

  // 初期化のタスクが作り、ok_ を真にしたあとは変えない
  esp_ldo_channel_handle_t ldo_ = nullptr;
  esp_lcd_dsi_bus_handle_t bus_ = nullptr;
  esp_lcd_panel_io_handle_t io_ = nullptr;
  esp_lcd_panel_handle_t panel_ = nullptr;
  uint8_t * frame_buffer_ = nullptr;

  std::atomic<bool> ok_{false};
  std::atomic<bool> failed_{false};
  std::atomic<bool> taken_{false};  // パネルを渡した
  std::atomic<int64_t> shown_us_{-1};
  std::atomic<uint32_t> stack_free_bytes_{0};
};

#endif  // GAMMA_TURRET_P4X_FW__DISPLAY_HPP_
