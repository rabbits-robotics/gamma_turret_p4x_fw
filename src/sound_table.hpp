// 出来事と音の対応と、このファームウェアでの音の設定値
//
// 出来事を足すときは、Sound に 1 つ足して、SoundPath に 1 行足す。
// ファイルは microSD の SOUND_DIR の下に置く（48 kHz、16 ビット、モノラルの WAV）。
#ifndef GAMMA_TURRET_P4X_FW__SOUND_TABLE_HPP_
#define GAMMA_TURRET_P4X_FW__SOUND_TABLE_HPP_

#include <cstdint>

#include <rabcl_esp32/sound_player.hpp>
#include <rabcl_m5/corep4x/board_power.hpp>
#include <rabcl_m5/corep4x/pins.hpp>


enum class Sound : uint8_t
{
  BOOT,                   // 起動した
  FIRE_MODE_ON,           // 射出モードに入った
  FIRE_MODE_OFF,          // 射出モードを抜けた
  SPIN_ON,                // 無限回転を始めた
  MOTOR_TEMP_NEAR_LIMIT,  // モータの温度が上限に近い
  MENU_OPEN,              // 設定の画面に入った
  MENU_CLOSE,             // 設定の画面を出た
  MENU_CURSOR,            // 設定の画面で項目を選んだ
  MENU_DECIDE,            // 設定の画面で値を決めた
  SOUND_COUNT
};

constexpr const char * SOUND_DIR = "/sdcard/sound";
constexpr const char * WARNING_FILE = "se/se_warning.wav";  // 警告が入っている間、繰り返す
constexpr int DEFAULT_VOLUME_PERCENT = 70;

// モータの温度の境目 [℃]。低めの値から始める。制御を移して、温度の上がり方を見てから決め直す
constexpr float MOTOR_TEMP_NEAR_LIMIT_C = 50.0f;  // これを超えたら MOTOR_TEMP_NEAR_LIMIT を 1 回鳴らす
constexpr float MOTOR_TEMP_WARNING_C = 60.0f;     // これを超えたら警告を入れる
constexpr float MOTOR_TEMP_HYSTERESIS_C = 5.0f;   // 境目からこれだけ下がったら、戻ったとみなす

// SOUND_DIR からの相対パス。範囲の外は nullptr
inline const char * SoundPath(Sound sound)
{
  switch (sound) {
    case Sound::BOOT:
      return "voice/main_system_combat_mode.wav";
    case Sound::FIRE_MODE_ON:
      return "voice/system_combat_mode.wav";
    case Sound::FIRE_MODE_OFF:
      return "voice/system_scan_mode.wav";
    case Sound::SPIN_ON:
      return "voice/evade.wav";
    case Sound::MOTOR_TEMP_NEAR_LIMIT:
      return "voice/limit_near.wav";
    case Sound::MENU_OPEN:
      return "se/se_menu_open.wav";
    case Sound::MENU_CLOSE:
      return "se/se_back.wav";
    case Sound::MENU_CURSOR:
      return "se/se_cursor.wav";
    case Sound::MENU_DECIDE:
      return "se/se_decide.wav";
    default:
      return nullptr;
  }
}

// 出来事の音声を 1 回鳴らす。戻り値は rabcl_esp32::SoundPlayer::Play と同じ
inline bool PlaySound(rabcl_esp32::SoundPlayer & player, Sound sound)
{
  return player.Play(SoundPath(sound));
}

// CoreP4X のピンと電源を、SoundPlayer の設定にまとめる。power は、SoundPlayer より長く生きていること
inline rabcl_esp32::SoundPlayerConfig MakeSoundPlayerConfig(rabcl_m5::corep4x::BoardPower & power)
{
  rabcl_esp32::SoundPlayerConfig config;
  config.audio.i2c_bus = power.bus();
  config.audio.i2c_addr = rabcl_m5::corep4x::CODEC_I2C_ADDR;
  config.audio.mclk = rabcl_m5::corep4x::I2S_MCLK_PIN;
  config.audio.bclk = rabcl_m5::corep4x::I2S_BCLK_PIN;
  config.audio.ws = rabcl_m5::corep4x::I2S_WS_PIN;
  config.audio.dout = rabcl_m5::corep4x::I2S_DOUT_PIN;
  config.audio.volume_percent = DEFAULT_VOLUME_PERCENT;
  config.sd.host = rabcl_m5::corep4x::SD_SPI_HOST;
  config.sd.cs = rabcl_m5::corep4x::SD_SPI_CS_PIN;
  config.sd.mosi = rabcl_m5::corep4x::SD_SPI_MOSI_PIN;
  config.sd.miso = rabcl_m5::corep4x::SD_SPI_MISO_PIN;
  config.sd.clk = rabcl_m5::corep4x::SD_SPI_CLK_PIN;
  config.sd.max_freq_khz = rabcl_m5::corep4x::SD_SPI_MAX_KHZ;
  config.sound_dir = SOUND_DIR;
  config.warning_file = WARNING_FILE;
  config.set_amp = [&power](bool on) {return power.SetSpeakerAmp(on);};
  return config;
}

#endif  // GAMMA_TURRET_P4X_FW__SOUND_TABLE_HPP_
