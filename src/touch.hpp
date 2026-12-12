// タッチ（CST3xx、I2C）のリセットと、ドライバを作ること
//
// リセットの線は IO エキスパンダの先にあるので、動かし方は関数で受け取る。電源の扱いと基板のピンを知らない。
// 失敗したら、作ったものを放して、エラーを返す。止まらない（タッチなしで続けるかは、呼ぶ側が決める）。
#ifndef GAMMA_TURRET_P4X_FW__TOUCH_HPP_
#define GAMMA_TURRET_P4X_FW__TOUCH_HPP_

#include <cstdint>
#include <functional>

#include <driver/gpio.h>
#include <driver/i2c_master.h>
#include <esp_err.h>
#include <esp_lcd_types.h>

#include <esp_lcd_touch.h>

struct TouchConfig
{
  i2c_master_bus_handle_t bus = nullptr;
  uint8_t i2c_addr = 0x58;
  uint32_t i2c_hz = 400000;
  gpio_num_t int_pin = GPIO_NUM_NC;   // 割り込み。LOW で有効
  uint16_t x_max = 480;
  uint16_t y_max = 480;
  bool swap_xy = false;
  bool mirror_x = true;
  bool mirror_y = true;
  uint32_t reset_low_ms = 100;        // リセットを LOW にしておく時間
  uint32_t reset_settle_ms = 100;     // リセットを離してから、読み書きを始めるまでの時間

  // 真でリセットを掛ける。成功なら true。空なら、リセットを掛けない
  std::function<bool(bool asserted)> set_reset;
};

// コンストラクタはハードを触らない
class Touch
{
public:
  explicit Touch(const TouchConfig & config);

  // リセットを掛けて、ドライバを作る。待ちがあるので、タスクから呼ぶ。2 回目は ESP_ERR_INVALID_STATE
  esp_err_t Init();

  // ドライバ。Init が成功していなければ nullptr
  esp_lcd_touch_handle_t handle() const;

private:
  TouchConfig config_;
  esp_lcd_panel_io_handle_t io_ = nullptr;
  esp_lcd_touch_handle_t handle_ = nullptr;
};

#endif  // GAMMA_TURRET_P4X_FW__TOUCH_HPP_
