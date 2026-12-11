// 鳴らす音の形式。1 つに固定する（48 kHz、16 ビット、モノラルの PCM）
#ifndef GAMMA_TURRET_P4X_FW__SOUND_FORMAT_HPP_
#define GAMMA_TURRET_P4X_FW__SOUND_FORMAT_HPP_

#include <cstdint>

constexpr uint32_t AUDIO_SAMPLE_RATE_HZ = 48000;
constexpr uint16_t AUDIO_BITS_PER_SAMPLE = 16;
constexpr uint16_t AUDIO_CHANNELS = 1;

#endif  // GAMMA_TURRET_P4X_FW__SOUND_FORMAT_HPP_
