// このファームウェアでの操作画面の設定値。画面の口を、電源、音、画面、基板のピンにつなぐ
//
// 名札のロゴは assets/logo_58x58.argb8888（ARGB8888、58 × 58）。ビルドでファームウェアに埋め込まれる。
// 画面のコード（ui*.cpp、touch.cpp）は、電源、音、基板のピンを参照しない。参照するのは、このファイルだけにする。
#ifndef GAMMA_TURRET_P4X_FW__UI_TABLE_HPP_
#define GAMMA_TURRET_P4X_FW__UI_TABLE_HPP_

#include <cstdint>
#include <cstdio>
#include <functional>

#include <esp_app_desc.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <rabcl_esp32/sound_player.hpp>
#include <rabcl_m5/corep4x/board_power.hpp>
#include <rabcl_m5/corep4x/pins.hpp>

#include "display.hpp"
#include "home_data.hpp"
#include "settings.hpp"
#include "sound_table.hpp"
#include "ui.hpp"

// 埋め込んだ名札のロゴの先頭（リンカが付ける名前）
extern const uint8_t UI_LOGO_START[] asm("_binary_logo_58x58_argb8888_start");

constexpr uint32_t UI_PANEL_POLL_MS = 20;   // 画面の初期化が終わったかを見る間隔

// 保存してある設定を読む。入っていたのに使えなかった値（範囲の外、刻みに乗らない）は、既定にして、ログに出す。
// 制御が値を読み始める前と、Ui::Start の前に呼ぶ
inline void LoadSettings(Settings & settings)
{
  SettingId rejected[SETTING_COUNT] = {};
  const size_t count = settings.Load(rejected, SETTING_COUNT);
  for (size_t i = 0; i < count && i < SETTING_COUNT; ++i) {
    ESP_LOGW("ui", "stored value of %s is out of range or off the step. the default is used",
      Settings::Item(rejected[i]).key);
  }
  ESP_LOGI("ui", "settings loaded (vol=%ld bl=%ld)",
    static_cast<long>(settings.applied_raw(SettingId::VOLUME)),
    static_cast<long>(settings.applied_raw(SettingId::BRIGHTNESS)));
}

// power、sound、display は、Ui より長く生きていること。
// read_home は、ホームに出す値を埋める関数（制御を移すまでは、何もしない関数を渡す）
inline UiConfig MakeUiConfig(
  rabcl_m5::corep4x::BoardPower & power, rabcl_esp32::SoundPlayer & sound, Display & display, std::function<void(HomeData &)> read_home)
{
  UiConfig config;
  config.read_home = std::move(read_home);
  // いまは、整備に出入りしたことをログに出すだけ。制御を移したら、モータを止める側につなぐ
  config.on_maintenance_enter = []() {ESP_LOGI("ui", "maintenance enter");};
  config.on_maintenance_exit = []() {ESP_LOGI("ui", "maintenance exit");};
  config.set_volume = [&sound](int percent) {sound.SetVolume(percent);};
  config.set_backlight = [&display](uint8_t percent) {return display.SetBacklight(percent) == ESP_OK;};
  config.play_sound = [&sound](UiSound ui_sound) {
      switch (ui_sound) {
        case UiSound::OPEN:
          PlaySound(sound, Sound::MENU_OPEN);
          break;
        case UiSound::CURSOR:
          PlaySound(sound, Sound::MENU_CURSOR);
          break;
        case UiSound::DECIDE:
          PlaySound(sound, Sound::MENU_DECIDE);
          break;
        case UiSound::CLOSE:
          PlaySound(sound, Sound::MENU_CLOSE);
          break;
      }
    };
  config.read_info = [&sound](SetupInfo & info) {
      // 版は、ビルドのときにアプリに入る文字列（git のタグかコミット）。長ければ 16 文字で切る
      snprintf(info.version, sizeof(info.version), "%.16s", esp_app_get_description()->version);
      const rabcl_esp32::SoundStatus status = sound.status();
      // 音のクラスは「読めるようにできたか」しか返さないので、ERROR は使わない
      info.microsd = status.sd_mounted ? MicroSdState::OK : MicroSdState::NONE;
      info.sound_ok = status.codec_ok;
    };
  config.take_panel = [&display](int64_t & shown_us) -> esp_lcd_panel_handle_t {
      while (true) {
        const DisplayStatus status = display.status();
        if (status.ok) {
          shown_us = status.shown_us;
          return display.TakePanel();
        }
        if (status.failed) {
          return nullptr;
        }
        vTaskDelay(pdMS_TO_TICKS(UI_PANEL_POLL_MS));
      }
    };
  config.touch.bus = power.bus();
  config.touch.i2c_addr = rabcl_m5::corep4x::TOUCH_I2C_ADDR;
  config.touch.i2c_hz = rabcl_m5::corep4x::TOUCH_I2C_HZ;
  config.touch.int_pin = rabcl_m5::corep4x::TOUCH_INT_PIN;
  config.touch.x_max = rabcl_m5::corep4x::LCD_H_RES;
  config.touch.y_max = rabcl_m5::corep4x::LCD_V_RES;
  config.touch.reset_low_ms = rabcl_m5::corep4x::TOUCH_RESET_LOW_MS;
  config.touch.reset_settle_ms = rabcl_m5::corep4x::TOUCH_RESET_SETTLE_MS;
  config.touch.set_reset = [&power](bool asserted) {return power.SetTouchReset(asserted);};
  config.logo_argb8888 = UI_LOGO_START;
  return config;
}

#endif  // GAMMA_TURRET_P4X_FW__UI_TABLE_HPP_
