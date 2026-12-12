#include "settings.hpp"

#include <cstdio>

namespace
{

// 既定の値は、制御の側の定数と同じ。範囲と刻みは仮
constexpr SettingItem ITEMS[SETTING_COUNT] = {
  {SettingId::VOLUME, "vol", "VOLUME", nullptr, "%", 70, 0, 100, 5, 0, false},
  {SettingId::BRIGHTNESS, "bl", "BRIGHTNESS", nullptr, "%", 100, 10, 100, 10, 0, false},
  {SettingId::FIRE_PULSE, "fire_pw", "FIRE PULSE", nullptr, "us", 1450, 1000, 2000, 10, 0, true},
  {SettingId::FIRE_PERIOD, "fire_per", "FIRE PERIOD", nullptr, "ms", 100, 50, 1000, 10, 0, true},
  {SettingId::LEG_KP, "leg_kp", "LEG KP", "SPRING", "", 30, 0, 100, 1, 1, true},
  {SettingId::LEG_KD, "leg_kd", "LEG KD", "DAMPER", "", 15, 0, 100, 1, 2, true},
  {SettingId::SPIN_SPEED, "spin", "SPIN SPEED", nullptr, "rad/s", 40, 0, 80, 5, 1, true},
  {SettingId::MAX_SPEED, "max_v", "MAX SPEED", nullptr, "m/s", 10, 1, 20, 1, 1, true},
  {SettingId::MAX_TURN, "max_w", "MAX TURN", nullptr, "rad/s", 30, 5, 60, 5, 1, true},
};

size_t Index(SettingId id)
{
  const size_t index = static_cast<size_t>(id);
  return index < SETTING_COUNT ? index : 0;
}

int32_t Scale(uint8_t decimals)
{
  int32_t scale = 1;
  for (uint8_t i = 0; i < decimals; ++i) {
    scale *= 10;
  }
  return scale;
}

bool Valid(const SettingItem & item, int32_t raw)
{
  return raw >= item.min_raw && raw <= item.max_raw && (raw - item.min_raw) % item.step_raw == 0;
}

}  // namespace

Settings::Settings(const SettingsStore & store)
: store_(store)
{
  for (size_t i = 0; i < SETTING_COUNT; ++i) {
    edit_[i] = ITEMS[i].default_raw;
    applied_[i].store(ITEMS[i].default_raw);
  }
}

size_t Settings::Load(SettingId * rejected, size_t max)
{
  size_t count = 0;
  for (size_t i = 0; i < SETTING_COUNT; ++i) {
    int32_t raw = 0;
    const bool found = store_.read && store_.read(ITEMS[i].key, raw);
    if (found && !Valid(ITEMS[i], raw)) {
      // 入っていた値が使えない（範囲の外、刻みに乗らない）。呼んだ側がログに出せるように、数えて返す
      if (rejected != nullptr && count < max) {
        rejected[count] = ITEMS[i].id;
      }
      ++count;
    }
    if (!found || !Valid(ITEMS[i], raw)) {
      raw = ITEMS[i].default_raw;
    }
    edit_[i] = raw;
    applied_[i].store(raw);
  }
  return count;
}

const SettingItem & Settings::Item(SettingId id)
{
  return ITEMS[Index(id)];
}

int32_t Settings::edit_raw(SettingId id) const
{
  return edit_[Index(id)];
}

int32_t Settings::applied_raw(SettingId id) const
{
  return applied_[Index(id)].load();
}

float Settings::applied(SettingId id) const
{
  const size_t index = Index(id);
  return static_cast<float>(applied_[index].load()) / static_cast<float>(Scale(ITEMS[index].decimals));
}

bool Settings::Step(SettingId id, int direction)
{
  const size_t index = Index(id);
  const SettingItem & item = ITEMS[index];
  int32_t next = edit_[index];
  if (direction > 0) {
    next += item.step_raw;
  } else if (direction < 0) {
    next -= item.step_raw;
  }
  if (next < item.min_raw || next > item.max_raw || next == edit_[index]) {
    return false;
  }
  edit_[index] = next;
  return true;
}

void Settings::ResetTuneToDefaults()
{
  for (size_t i = 0; i < SETTING_COUNT; ++i) {
    if (ITEMS[i].tune) {
      edit_[i] = ITEMS[i].default_raw;
    }
  }
}

size_t Settings::Changed(SettingId * out, size_t max) const
{
  size_t count = 0;
  for (size_t i = 0; i < SETTING_COUNT; ++i) {
    if (edit_[i] == applied_[i].load()) {
      continue;
    }
    if (out != nullptr && count < max) {
      out[count] = ITEMS[i].id;
    }
    ++count;
  }
  return count;
}

bool Settings::Save()
{
  bool all_ok = true;
  for (size_t i = 0; i < SETTING_COUNT; ++i) {
    if (edit_[i] == applied_[i].load()) {
      continue;
    }
    if (store_.write && store_.write(ITEMS[i].key, edit_[i])) {
      applied_[i].store(edit_[i]);
    } else {
      all_ok = false;
    }
  }
  return all_ok;
}

void Settings::Format(SettingId id, int32_t raw, char * buf, size_t size)
{
  const SettingItem & item = ITEMS[Index(id)];
  if (item.decimals == 0) {
    snprintf(buf, size, "%ld", static_cast<long>(raw));
    return;
  }
  // 小数を通さずに、整数の割り算と余りで作る
  const int32_t scale = Scale(item.decimals);
  const long whole = static_cast<long>(raw / scale);
  const long frac = static_cast<long>(raw % scale);
  snprintf(buf, size, "%ld.%0*ld", whole, static_cast<int>(item.decimals), frac);
}

void FormatSettingValue(SettingId id, int32_t raw, char * buf, size_t size)
{
  char value[16];
  Settings::Format(id, raw, value, sizeof(value));
  const char * unit = Settings::Item(id).unit;
  if (unit != nullptr && unit[0] != '\0') {
    snprintf(buf, size, "%s %s", value, unit);
  } else {
    snprintf(buf, size, "%s", value);
  }
}

size_t FormatSettingChanges(const Settings & settings, char lines[][SETTING_CHANGE_TEXT])
{
  SettingId changed[SETTING_COUNT];
  const size_t total = settings.Changed(changed, SETTING_COUNT);
  const size_t shown = total < SETTING_CHANGE_LINES ? total : SETTING_CHANGE_LINES;
  for (size_t i = 0; i < shown; ++i) {
    char before[16];
    char after[16];
    Settings::Format(changed[i], settings.applied_raw(changed[i]), before, sizeof(before));
    Settings::Format(changed[i], settings.edit_raw(changed[i]), after, sizeof(after));
    snprintf(lines[i], SETTING_CHANGE_TEXT, "%s %s -> %s", Settings::Item(changed[i]).name, before, after);
  }
  if (total <= SETTING_CHANGE_LINES) {
    return shown;
  }
  snprintf(lines[shown], SETTING_CHANGE_TEXT, "+ %u MORE", static_cast<unsigned>(total - SETTING_CHANGE_LINES));
  return shown + 1;
}
