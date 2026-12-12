#ifndef GAMMA_TURRET_P4X_FW__UI_COLORS_HPP_
#define GAMMA_TURRET_P4X_FW__UI_COLORS_HPP_

#include <cstdint>

// 画面の色。LVGL を知らない部分（モデルの形）からも使う。

namespace ui_colors
{

struct Rgb
{
  uint8_t r;
  uint8_t g;
  uint8_t b;
};

constexpr Rgb BACKGROUND{0x04, 0x09, 0x0B};   // 地
constexpr Rgb MAIN{0x6F, 0xF0, 0xD2};         // 正常な部品、文字、枠
constexpr Rgb DIM{0x2B, 0x5D, 0x55};          // 消えている札の枠、地面の輪、データなし
constexpr Rgb WARN{0xFF, 0xB0, 0x20};         // 高温、変えた値、整備の帯、確認
constexpr Rgb ERROR_COLOR{0xFF, 0x4A, 0x3D};  // 未接続、JAM、PC LINK なし
constexpr Rgb WHITE{0xEA, 0xFF, 0xF9};        // 前輪、水平儀の機体の印
constexpr Rgb GRID{0x09, 0x13, 0x14};         // 地の格子。主の色を、地に 4.5 % 重ねた色

constexpr int32_t GRID_STEP_PX = 24;          // 地の格子の間隔

}  // namespace ui_colors

#endif  // GAMMA_TURRET_P4X_FW__UI_COLORS_HPP_
