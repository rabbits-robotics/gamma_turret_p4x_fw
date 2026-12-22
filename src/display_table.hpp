// このファームウェアでの画面の設定値。rabcl_m5 の Display の設定に、起動の絵を足す
//
// 起動の絵は assets/logo_480x480.rgb565（RGB565、480 × 480）。ビルドでファームウェアに埋め込まれる。
// 埋め込んだ絵を参照するのは、このファイルだけにする。
#ifndef GAMMA_TURRET_P4X_FW__DISPLAY_TABLE_HPP_
#define GAMMA_TURRET_P4X_FW__DISPLAY_TABLE_HPP_

#include <cstddef>
#include <cstdint>

#include <rabcl_m5/corep4x/board_power.hpp>
#include <rabcl_m5/corep4x/display.hpp>

// 埋め込んだ起動の絵の、先頭と末尾の次（リンカが付ける名前）
extern const uint8_t BOOT_IMAGE_START[] asm("_binary_logo_480x480_rgb565_start");
extern const uint8_t BOOT_IMAGE_END[] asm("_binary_logo_480x480_rgb565_end");

// 液晶のピンと、電源、リセット、バックライトは、rabcl_m5 が設定する。power は、Display より長く生きていること
inline rabcl_m5::corep4x::DisplayConfig MakeDisplayConfigWithBootImage(rabcl_m5::corep4x::BoardPower & power)
{
  rabcl_m5::corep4x::DisplayConfig config = rabcl_m5::corep4x::MakeDisplayConfig(power);
  // 大きさが画面と合わないときは、Display が警告を出して、黒のままにする
  config.boot_image = BOOT_IMAGE_START;
  config.boot_image_bytes = static_cast<size_t>(BOOT_IMAGE_END - BOOT_IMAGE_START);
  return config;
}

#endif  // GAMMA_TURRET_P4X_FW__DISPLAY_TABLE_HPP_
