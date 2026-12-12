#ifndef GAMMA_TURRET_P4X_FW__SETTINGS_HPP_
#define GAMMA_TURRET_P4X_FW__SETTINGS_HPP_

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>

// 画面から変える値（設定と調整）。項目の表、値、範囲と刻み、変わった項目の一覧を持つ。
// 保存先は、読み書きの関数の組で受け取る（ESP-IDF を知らない）。

enum class SettingId : uint8_t
{
  VOLUME,
  BRIGHTNESS,
  FIRE_PULSE,
  FIRE_PERIOD,
  LEG_KP,
  LEG_KD,
  SPIN_SPEED,
  MAX_SPEED,
  MAX_TURN,
  COUNT
};

constexpr size_t SETTING_COUNT = static_cast<size_t>(SettingId::COUNT);

// 値は、小数の桁ぶん 10 倍した整数（raw）で持つ。LEG KP 2.0 は 20、FIRE PULSE 1450 は 1450
struct SettingItem
{
  SettingId id;
  const char * key;     // 保存の鍵
  const char * name;    // 画面の名前
  const char * tag;     // 名前の横の札。無ければ nullptr
  const char * unit;    // 単位。無ければ ""
  int32_t default_raw;
  int32_t min_raw;
  int32_t max_raw;
  int32_t step_raw;
  uint8_t decimals;
  bool tune;            // TUNE のページに並べる
};

struct SettingsStore
{
  std::function<bool(const char * key, int32_t & raw)> read;   // 鍵が無い、読めないは false
  std::function<bool(const char * key, int32_t raw)> write;
};

class Settings
{
public:
  explicit Settings(const SettingsStore & store);

  // 保存先から読む。鍵が無い、範囲の外、刻みに乗らない、読めないは、既定の値にする
  void Load();

  static const SettingItem & Item(SettingId id);

  int32_t edit_raw(SettingId id) const;      // 画面の上の値
  int32_t applied_raw(SettingId id) const;   // 効いている値（保存してある値）
  float applied(SettingId id) const;         // 制御が読む。別のタスクから呼んでよい

  // direction が正なら 1 刻み増やし、負なら減らす。範囲で止まる。変わったら true
  bool Step(SettingId id, int direction);

  // 調整（tune）の項目の、画面の上の値を既定に戻す
  void ResetTuneToDefaults();

  // 画面の上の値と、効いている値が違う項目。out には max 個まで入れる。戻り値は全部の数
  size_t Changed(SettingId * out, size_t max) const;

  // 違う項目だけを書き、書けたものは効いている値にする。全部書けたら true
  bool Save();

  // 値を文字にする（"2.0"、"1450"）。単位は付けない
  static void Format(SettingId id, int32_t raw, char * buf, size_t size);

private:
  SettingsStore store_;
  int32_t edit_[SETTING_COUNT];
  std::atomic<int32_t> applied_[SETTING_COUNT];
};

#endif  // GAMMA_TURRET_P4X_FW__SETTINGS_HPP_
