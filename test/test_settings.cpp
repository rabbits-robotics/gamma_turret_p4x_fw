#include "settings.hpp"

#include <map>
#include <string>

#include <gtest/gtest.h>

namespace
{

// 保存先の偽物。書いた回数と、失敗させるかを持つ
struct FakeStore
{
  std::map<std::string, int32_t> values;
  int writes = 0;
  bool read_ok = true;
  bool write_ok = true;

  SettingsStore Make()
  {
    SettingsStore store;
    store.read = [this](const char * key, int32_t & raw) {
        if (!read_ok) {
          return false;
        }
        auto it = values.find(key);
        if (it == values.end()) {
          return false;
        }
        raw = it->second;
        return true;
      };
    store.write = [this](const char * key, int32_t raw) {
        if (!write_ok) {
          return false;
        }
        values[key] = raw;
        ++writes;
        return true;
      };
    return store;
  }
};

void StepTimes(Settings & settings, SettingId id, int direction, int times)
{
  for (int i = 0; i < times; ++i) {
    settings.Step(id, direction);
  }
}

}  // namespace

TEST(Settings, Defaults)
{
  FakeStore fake;
  Settings settings(fake.Make());
  settings.Load();
  EXPECT_FLOAT_EQ(settings.applied(SettingId::VOLUME), 70.0f);
  EXPECT_FLOAT_EQ(settings.applied(SettingId::BRIGHTNESS), 100.0f);
  EXPECT_FLOAT_EQ(settings.applied(SettingId::FIRE_PULSE), 1450.0f);
  EXPECT_FLOAT_EQ(settings.applied(SettingId::FIRE_PERIOD), 100.0f);
  EXPECT_FLOAT_EQ(settings.applied(SettingId::LEG_KP), 3.0f);
  EXPECT_FLOAT_EQ(settings.applied(SettingId::LEG_KD), 0.15f);
  EXPECT_FLOAT_EQ(settings.applied(SettingId::SPIN_SPEED), 4.0f);
  EXPECT_FLOAT_EQ(settings.applied(SettingId::MAX_SPEED), 1.0f);
  EXPECT_FLOAT_EQ(settings.applied(SettingId::MAX_TURN), 3.0f);
}

TEST(Settings, DefaultsBeforeLoad)
{
  // Load を呼ぶ前でも、既定の値で読める（制御が先に読んでも壊れない）
  FakeStore fake;
  Settings settings(fake.Make());
  EXPECT_FLOAT_EQ(settings.applied(SettingId::LEG_KP), 3.0f);
  EXPECT_EQ(settings.edit_raw(SettingId::VOLUME), 70);
}

TEST(Settings, Table)
{
  const SettingItem & kp = Settings::Item(SettingId::LEG_KP);
  EXPECT_STREQ(kp.key, "leg_kp");
  EXPECT_STREQ(kp.name, "LEG KP");
  EXPECT_STREQ(kp.tag, "SPRING");
  EXPECT_EQ(kp.min_raw, 0);
  EXPECT_EQ(kp.max_raw, 100);
  EXPECT_EQ(kp.step_raw, 1);
  EXPECT_EQ(kp.decimals, 1);
  EXPECT_TRUE(kp.tune);

  const SettingItem & kd = Settings::Item(SettingId::LEG_KD);
  EXPECT_STREQ(kd.key, "leg_kd");
  EXPECT_STREQ(kd.tag, "DAMPER");
  EXPECT_EQ(kd.max_raw, 100);
  EXPECT_EQ(kd.step_raw, 1);
  EXPECT_EQ(kd.decimals, 2);

  const SettingItem & pulse = Settings::Item(SettingId::FIRE_PULSE);
  EXPECT_STREQ(pulse.key, "fire_pw");
  EXPECT_STREQ(pulse.unit, "us");
  EXPECT_EQ(pulse.tag, nullptr);
  EXPECT_EQ(pulse.min_raw, 1000);
  EXPECT_EQ(pulse.max_raw, 2000);
  EXPECT_EQ(pulse.step_raw, 10);

  const SettingItem & period = Settings::Item(SettingId::FIRE_PERIOD);
  EXPECT_STREQ(period.key, "fire_per");
  EXPECT_STREQ(period.unit, "ms");
  EXPECT_EQ(period.min_raw, 50);
  EXPECT_EQ(period.max_raw, 1000);
  EXPECT_EQ(period.step_raw, 10);

  const SettingItem & spin = Settings::Item(SettingId::SPIN_SPEED);
  EXPECT_STREQ(spin.key, "spin");
  EXPECT_STREQ(spin.unit, "rad/s");
  EXPECT_EQ(spin.min_raw, 0);
  EXPECT_EQ(spin.max_raw, 80);
  EXPECT_EQ(spin.step_raw, 5);
  EXPECT_EQ(spin.decimals, 1);

  const SettingItem & max_v = Settings::Item(SettingId::MAX_SPEED);
  EXPECT_STREQ(max_v.key, "max_v");
  EXPECT_STREQ(max_v.unit, "m/s");
  EXPECT_EQ(max_v.min_raw, 1);
  EXPECT_EQ(max_v.max_raw, 20);
  EXPECT_EQ(max_v.step_raw, 1);

  const SettingItem & max_w = Settings::Item(SettingId::MAX_TURN);
  EXPECT_STREQ(max_w.key, "max_w");
  EXPECT_EQ(max_w.min_raw, 5);
  EXPECT_EQ(max_w.max_raw, 60);
  EXPECT_EQ(max_w.step_raw, 5);

  const SettingItem & volume = Settings::Item(SettingId::VOLUME);
  EXPECT_STREQ(volume.key, "vol");
  EXPECT_EQ(volume.min_raw, 0);
  EXPECT_EQ(volume.max_raw, 100);
  EXPECT_EQ(volume.step_raw, 5);
  EXPECT_FALSE(volume.tune);

  const SettingItem & brightness = Settings::Item(SettingId::BRIGHTNESS);
  EXPECT_STREQ(brightness.key, "bl");
  EXPECT_EQ(brightness.min_raw, 10);
  EXPECT_EQ(brightness.step_raw, 10);
  EXPECT_FALSE(brightness.tune);

  // 表の並びが SettingId の順と合っている
  for (size_t i = 0; i < static_cast<size_t>(SettingId::COUNT); ++i) {
    EXPECT_EQ(static_cast<size_t>(Settings::Item(static_cast<SettingId>(i)).id), i);
  }
}

TEST(Settings, StepStopsAtRange)
{
  FakeStore fake;
  Settings settings(fake.Make());
  settings.Load();
  StepTimes(settings, SettingId::LEG_KP, +1, 199);
  EXPECT_EQ(settings.edit_raw(SettingId::LEG_KP), 100);
  EXPECT_FALSE(settings.Step(SettingId::LEG_KP, +1));
  EXPECT_EQ(settings.edit_raw(SettingId::LEG_KP), 100);

  StepTimes(settings, SettingId::BRIGHTNESS, -1, 20);
  EXPECT_EQ(settings.edit_raw(SettingId::BRIGHTNESS), 10);
  EXPECT_TRUE(settings.Step(SettingId::BRIGHTNESS, +1));
  EXPECT_EQ(settings.edit_raw(SettingId::BRIGHTNESS), 20);
}

TEST(Settings, NoDrift)
{
  FakeStore fake;
  Settings settings(fake.Make());
  settings.Load();
  StepTimes(settings, SettingId::LEG_KD, -1, 15);
  EXPECT_EQ(settings.edit_raw(SettingId::LEG_KD), 0);
  StepTimes(settings, SettingId::LEG_KD, +1, 100);
  EXPECT_EQ(settings.edit_raw(SettingId::LEG_KD), 100);
  char buf[16];
  Settings::Format(SettingId::LEG_KD, settings.edit_raw(SettingId::LEG_KD), buf, sizeof(buf));
  EXPECT_STREQ(buf, "1.00");
}

TEST(Settings, Format)
{
  char buf[16];
  Settings::Format(SettingId::FIRE_PULSE, 1450, buf, sizeof(buf));
  EXPECT_STREQ(buf, "1450");
  Settings::Format(SettingId::LEG_KP, 30, buf, sizeof(buf));
  EXPECT_STREQ(buf, "3.0");
  Settings::Format(SettingId::LEG_KD, 15, buf, sizeof(buf));
  EXPECT_STREQ(buf, "0.15");
  Settings::Format(SettingId::LEG_KD, 5, buf, sizeof(buf));
  EXPECT_STREQ(buf, "0.05");
  Settings::Format(SettingId::VOLUME, 0, buf, sizeof(buf));
  EXPECT_STREQ(buf, "0");
}

TEST(Settings, ChangedAndSave)
{
  FakeStore fake;
  Settings settings(fake.Make());
  settings.Load();
  StepTimes(settings, SettingId::LEG_KP, -1, 10);

  SettingId changed[static_cast<size_t>(SettingId::COUNT)];
  ASSERT_EQ(settings.Changed(changed, 9), 1u);
  EXPECT_EQ(changed[0], SettingId::LEG_KP);
  EXPECT_FLOAT_EQ(settings.applied(SettingId::LEG_KP), 3.0f);
  EXPECT_EQ(settings.applied_raw(SettingId::LEG_KP), 30);

  EXPECT_TRUE(settings.Save());
  EXPECT_FLOAT_EQ(settings.applied(SettingId::LEG_KP), 2.0f);
  EXPECT_EQ(settings.Changed(changed, 9), 0u);
  EXPECT_EQ(fake.writes, 1);
  EXPECT_EQ(fake.values.at("leg_kp"), 20);
  EXPECT_EQ(fake.values.size(), 1u);
}

TEST(Settings, ChangedRespectsMax)
{
  FakeStore fake;
  Settings settings(fake.Make());
  settings.Load();
  settings.Step(SettingId::VOLUME, -1);
  settings.Step(SettingId::LEG_KP, -1);
  settings.Step(SettingId::MAX_TURN, +1);
  SettingId changed[2] = {SettingId::COUNT, SettingId::COUNT};
  // 戻り値は全部の数。配列には max 個までしか書かない
  EXPECT_EQ(settings.Changed(changed, 2), 3u);
  EXPECT_EQ(changed[0], SettingId::VOLUME);
  EXPECT_EQ(changed[1], SettingId::LEG_KP);
  EXPECT_EQ(settings.Changed(nullptr, 0), 3u);
}

TEST(Settings, Load)
{
  FakeStore fake;
  fake.values["leg_kp"] = 20;
  fake.values["fire_pw"] = 5000;   // 範囲の外
  fake.values["spin"] = 42;        // 刻みに乗らない
  fake.values["max_v"] = -3;       // 範囲の外（下）
  Settings settings(fake.Make());
  settings.Load();
  EXPECT_FLOAT_EQ(settings.applied(SettingId::LEG_KP), 2.0f);
  EXPECT_EQ(settings.edit_raw(SettingId::LEG_KP), 20);
  EXPECT_FLOAT_EQ(settings.applied(SettingId::FIRE_PULSE), 1450.0f);
  EXPECT_FLOAT_EQ(settings.applied(SettingId::SPIN_SPEED), 4.0f);
  EXPECT_FLOAT_EQ(settings.applied(SettingId::MAX_SPEED), 1.0f);
  SettingId changed[9];
  EXPECT_EQ(settings.Changed(changed, 9), 0u);
  EXPECT_EQ(fake.writes, 0);
}

TEST(Settings, LoadUnreadable)
{
  FakeStore fake;
  fake.values["leg_kp"] = 20;
  fake.read_ok = false;
  Settings settings(fake.Make());
  settings.Load();
  EXPECT_FLOAT_EQ(settings.applied(SettingId::LEG_KP), 3.0f);
  EXPECT_FLOAT_EQ(settings.applied(SettingId::VOLUME), 70.0f);
}

TEST(Settings, EmptyStore)
{
  // 読み書きの関数が空でも落ちない。保存は失敗を返す
  Settings settings(SettingsStore{});
  settings.Load();
  EXPECT_FLOAT_EQ(settings.applied(SettingId::LEG_KP), 3.0f);
  settings.Step(SettingId::LEG_KP, +1);
  EXPECT_FALSE(settings.Save());
  EXPECT_FLOAT_EQ(settings.applied(SettingId::LEG_KP), 3.0f);
}

TEST(Settings, ResetTune)
{
  FakeStore fake;
  Settings settings(fake.Make());
  settings.Load();
  settings.Step(SettingId::VOLUME, -1);
  StepTimes(settings, SettingId::LEG_KP, -1, 4);
  settings.Step(SettingId::MAX_TURN, +1);
  settings.ResetTuneToDefaults();
  EXPECT_EQ(settings.edit_raw(SettingId::LEG_KP), 30);
  EXPECT_EQ(settings.edit_raw(SettingId::MAX_TURN), 30);
  EXPECT_EQ(settings.edit_raw(SettingId::VOLUME), 65);
}

TEST(Settings, SaveFails)
{
  FakeStore fake;
  Settings settings(fake.Make());
  settings.Load();
  settings.Step(SettingId::LEG_KP, -1);
  fake.write_ok = false;
  EXPECT_FALSE(settings.Save());
  EXPECT_FLOAT_EQ(settings.applied(SettingId::LEG_KP), 3.0f);
  SettingId changed[9];
  EXPECT_EQ(settings.Changed(changed, 9), 1u);

  // 書けるようになったら、残っていた変更が保存される
  fake.write_ok = true;
  EXPECT_TRUE(settings.Save());
  EXPECT_FLOAT_EQ(settings.applied(SettingId::LEG_KP), 2.9f);
  EXPECT_EQ(fake.values.at("leg_kp"), 29);
}
