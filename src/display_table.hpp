// このファームウェアでの画面の設定値。CoreP4X のピン、起動の絵、電源を、Display の設定にまとめる
//
// 起動の絵は assets/logo_480x480.rgb565（RGB565、480 × 480）。ビルドでファームウェアに埋め込まれる。
// 埋め込んだ絵を参照するのは、このファイルだけにする。
#ifndef GAMMA_TURRET_P4X_FW__DISPLAY_TABLE_HPP_
#define GAMMA_TURRET_P4X_FW__DISPLAY_TABLE_HPP_

#include <cstddef>
#include <cstdint>

#include <rabcl_m5/corep4x/board_power.hpp>
#include <rabcl_m5/corep4x/pins.hpp>

#include "display.hpp"

// 埋め込んだ起動の絵の、先頭と末尾の次（リンカが付ける名前）
extern const uint8_t BOOT_IMAGE_START[] asm("_binary_logo_480x480_rgb565_start");
extern const uint8_t BOOT_IMAGE_END[] asm("_binary_logo_480x480_rgb565_end");

// power は、Display より長く生きていること
inline DisplayConfig MakeDisplayConfig(rabcl_m5::corep4x::BoardPower & power)
{
  DisplayConfig config;
  config.h_res = rabcl_m5::corep4x::LCD_H_RES;
  config.v_res = rabcl_m5::corep4x::LCD_V_RES;
  config.dsi_lanes = rabcl_m5::corep4x::LCD_DSI_LANES;
  config.dsi_lane_mbps = rabcl_m5::corep4x::LCD_DSI_LANE_MBPS;
  config.dpi_clock_mhz = rabcl_m5::corep4x::LCD_DPI_CLOCK_MHZ;
  config.hsync_pulse = rabcl_m5::corep4x::LCD_HSYNC_PULSE;
  config.hsync_back = rabcl_m5::corep4x::LCD_HSYNC_BACK;
  config.hsync_front = rabcl_m5::corep4x::LCD_HSYNC_FRONT;
  config.vsync_pulse = rabcl_m5::corep4x::LCD_VSYNC_PULSE;
  config.vsync_back = rabcl_m5::corep4x::LCD_VSYNC_BACK;
  config.vsync_front = rabcl_m5::corep4x::LCD_VSYNC_FRONT;
  config.phy_ldo_channel = rabcl_m5::corep4x::LCD_PHY_LDO_CHANNEL;
  config.phy_ldo_mv = rabcl_m5::corep4x::LCD_PHY_LDO_MV;
  config.reset_low_ms = rabcl_m5::corep4x::LCD_RESET_LOW_MS;
  config.reset_settle_ms = rabcl_m5::corep4x::LCD_RESET_SETTLE_MS;
  config.backlight_percent = rabcl_m5::corep4x::LCD_DEFAULT_BACKLIGHT_PERCENT;
  // 大きさが画面と合わないときは、Display が警告を出して、黒のままにする
  config.boot_image = BOOT_IMAGE_START;
  config.boot_image_bytes = static_cast<size_t>(BOOT_IMAGE_END - BOOT_IMAGE_START);
  config.set_power = [&power](bool on) {return power.SetLcdPower(on);};
  config.set_reset = [&power](bool asserted) {return power.SetLcdReset(asserted);};
  config.set_backlight = [&power](uint8_t percent) {return power.SetBacklight(percent);};
  return config;
}

#endif  // GAMMA_TURRET_P4X_FW__DISPLAY_TABLE_HPP_
