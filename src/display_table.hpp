// このファームウェアでの画面の設定値。CoreP4X のピン、起動の絵、電源を、Display の設定にまとめる
//
// 起動の絵は assets/logo_480x480.rgb565（RGB565、480 × 480）。ビルドでファームウェアに埋め込まれる。
// 埋め込んだ絵を参照するのは、このファイルだけにする。
#ifndef GAMMA_TURRET_P4X_FW__DISPLAY_TABLE_HPP_
#define GAMMA_TURRET_P4X_FW__DISPLAY_TABLE_HPP_

#include <cstddef>
#include <cstdint>

#include "board.hpp"
#include "board_power.hpp"
#include "display.hpp"

// 埋め込んだ起動の絵の、先頭と末尾の次（リンカが付ける名前）
extern const uint8_t BOOT_IMAGE_START[] asm("_binary_logo_480x480_rgb565_start");
extern const uint8_t BOOT_IMAGE_END[] asm("_binary_logo_480x480_rgb565_end");

// power は、Display より長く生きていること
inline DisplayConfig MakeDisplayConfig(BoardPower & power)
{
  DisplayConfig config;
  config.h_res = board::LCD_H_RES;
  config.v_res = board::LCD_V_RES;
  config.dsi_lanes = board::LCD_DSI_LANES;
  config.dsi_lane_mbps = board::LCD_DSI_LANE_MBPS;
  config.dpi_clock_mhz = board::LCD_DPI_CLOCK_MHZ;
  config.hsync_pulse = board::LCD_HSYNC_PULSE;
  config.hsync_back = board::LCD_HSYNC_BACK;
  config.hsync_front = board::LCD_HSYNC_FRONT;
  config.vsync_pulse = board::LCD_VSYNC_PULSE;
  config.vsync_back = board::LCD_VSYNC_BACK;
  config.vsync_front = board::LCD_VSYNC_FRONT;
  config.phy_ldo_channel = board::LCD_PHY_LDO_CHANNEL;
  config.phy_ldo_mv = board::LCD_PHY_LDO_MV;
  config.reset_low_ms = board::LCD_RESET_LOW_MS;
  config.reset_settle_ms = board::LCD_RESET_SETTLE_MS;
  config.backlight_percent = board::LCD_DEFAULT_BACKLIGHT_PERCENT;
  // 大きさが画面と合わないときは、Display が警告を出して、黒のままにする
  config.boot_image = BOOT_IMAGE_START;
  config.boot_image_bytes = static_cast<size_t>(BOOT_IMAGE_END - BOOT_IMAGE_START);
  config.set_power = [&power](bool on) {return power.SetLcdPower(on);};
  config.set_reset = [&power](bool asserted) {return power.SetLcdReset(asserted);};
  config.set_backlight = [&power](uint8_t percent) {return power.SetBacklight(percent);};
  return config;
}

#endif  // GAMMA_TURRET_P4X_FW__DISPLAY_TABLE_HPP_
