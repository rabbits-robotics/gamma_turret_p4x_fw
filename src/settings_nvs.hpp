// 設定の保存先を NVS にする
//
// 値は int32 で、鍵ごとに読み書きする。NVS の初期化（nvs_flash_init）は、最初の読み書きのときに行う
// （この関数自体は、起動の途中の、どこから呼んでもよい）。
#ifndef GAMMA_TURRET_P4X_FW__SETTINGS_NVS_HPP_
#define GAMMA_TURRET_P4X_FW__SETTINGS_NVS_HPP_

#include "settings.hpp"

// name_space は NVS の名前空間（15 文字まで）。文字列は中に写すので、呼んだあとに消えてよい
SettingsStore MakeNvsSettingsStore(const char * name_space);

#endif  // GAMMA_TURRET_P4X_FW__SETTINGS_NVS_HPP_
