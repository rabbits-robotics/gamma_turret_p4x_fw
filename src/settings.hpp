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

  // 保存先から読む。鍵が無い、範囲の外、刻みに乗らない、読めないは、既定の値にする。
  // 戻り値は、入っていたのに使えなかった（範囲の外、刻みに乗らない）項目の数。rejected に、max 個まで入れる。
  // 鍵が無い、読めないは、数えない（1 回も保存していなければ、鍵は無い）。
  // 制御が値を読み始める前と、Ui::Start の前に、1 回呼ぶ
  size_t Load(SettingId * rejected = nullptr, size_t max = 0);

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

constexpr size_t SETTING_CHANGE_LINES = 4;                         // 並べる項目の上限
constexpr size_t SETTING_CHANGE_ROWS = SETTING_CHANGE_LINES + 1;   // 越えたぶんを知らせる 1 行を足した数
constexpr size_t SETTING_CHANGE_TEXT = 32;

// 値に単位を付けて文字にする（"1450 us"、"3.0"）
void FormatSettingValue(SettingId id, int32_t raw, char * buf, size_t size);

// 画面の上の値が、効いている値と違う項目を、"LEG KP 3.0 -> 2.0" の形（効いている値 -> 画面の上の値）で並べる。
// 項目は SETTING_CHANGE_LINES 個まで。越えたぶんは、最後の行を "+ 3 MORE" の形にする。戻り値は、行の数
size_t FormatSettingChanges(const Settings & settings, char lines[][SETTING_CHANGE_TEXT]);

#endif  // GAMMA_TURRET_P4X_FW__SETTINGS_HPP_
