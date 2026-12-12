#include "ui_flow.hpp"

#include <string>
#include <vector>

#include <gtest/gtest.h>

namespace
{

// 口を呼んだ順番を記録する偽物
struct Recorder
{
  std::vector<std::string> calls;
  bool save_ok = true;

  UiFlowHooks Make()
  {
    UiFlowHooks hooks;
    hooks.on_maintenance_enter = [this]() {calls.push_back("enter");};
    hooks.save = [this]() {
        calls.push_back("save");
        return save_ok;
      };
    hooks.on_maintenance_exit = [this]() {calls.push_back("exit");};
    hooks.play_sound = [this](UiSound sound) {
        switch (sound) {
          case UiSound::OPEN:
            calls.push_back("sound OPEN");
            break;
          case UiSound::CURSOR:
            calls.push_back("sound CURSOR");
            break;
          case UiSound::DECIDE:
            calls.push_back("sound DECIDE");
            break;
          case UiSound::CLOSE:
            calls.push_back("sound CLOSE");
            break;
        }
      };
    return hooks;
  }
};

using Calls = std::vector<std::string>;

// ホームから整備（SETUP）まで進める。記録は消す
void EnterMaintenance(UiFlow & flow, Recorder & recorder)
{
  flow.Handle(UiEvent::BOOT_DONE, 0);
  flow.Handle(UiEvent::MENU, 100);
  flow.Handle(UiEvent::YES, 200);
  recorder.calls.clear();
}

}  // namespace

TEST(UiFlow, BootToHome)
{
  Recorder recorder;
  UiFlow flow(recorder.Make());
  EXPECT_EQ(flow.screen(), Screen::BOOT);
  EXPECT_FALSE(flow.maintenance());
  flow.Handle(UiEvent::MENU, 0);
  flow.Handle(UiEvent::YES, 0);
  flow.Handle(UiEvent::HOME, 0);
  EXPECT_EQ(flow.screen(), Screen::BOOT);
  flow.Tick(10000);
  EXPECT_EQ(flow.screen(), Screen::BOOT);
  flow.Handle(UiEvent::BOOT_DONE, 0);
  EXPECT_EQ(flow.screen(), Screen::HOME);
  EXPECT_TRUE(recorder.calls.empty());
}

TEST(UiFlow, MenuNo)
{
  Recorder recorder;
  UiFlow flow(recorder.Make());
  flow.Handle(UiEvent::BOOT_DONE, 0);
  flow.Handle(UiEvent::MENU, 1000);
  EXPECT_EQ(flow.screen(), Screen::MENU_CONFIRM);
  EXPECT_FALSE(flow.maintenance());
  // MENU を押したときに、確認が開く音が鳴る
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR"}));
  flow.Handle(UiEvent::NO, 1500);
  EXPECT_EQ(flow.screen(), Screen::HOME);
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR", "sound CLOSE"}));
}

TEST(UiFlow, MenuTimeout)
{
  Recorder recorder;
  UiFlow flow(recorder.Make());
  flow.Handle(UiEvent::BOOT_DONE, 0);
  flow.Handle(UiEvent::MENU, 1000);
  flow.Tick(5999);
  EXPECT_EQ(flow.screen(), Screen::MENU_CONFIRM);
  flow.Tick(6000);
  EXPECT_EQ(flow.screen(), Screen::HOME);
  // 時間で閉じるときは、音を鳴らさない（鳴ったのは、開いたときの 1 回だけ）
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR"}));

  // もう一度開くと、そこから 5 秒
  flow.Handle(UiEvent::MENU, 8000);
  flow.Tick(12999);
  EXPECT_EQ(flow.screen(), Screen::MENU_CONFIRM);
  flow.Tick(13000);
  EXPECT_EQ(flow.screen(), Screen::HOME);
}

TEST(UiFlow, MenuTimeoutAcrossWrap)
{
  // 時計が一周しても、5 秒で閉じる
  Recorder recorder;
  UiFlow flow(recorder.Make());
  flow.Handle(UiEvent::BOOT_DONE, 0);
  flow.Handle(UiEvent::MENU, 0xFFFFF000u);
  flow.Tick(0xFFFFF000u + 4999u);
  EXPECT_EQ(flow.screen(), Screen::MENU_CONFIRM);
  flow.Tick(0xFFFFF000u + 5000u);   // 一周して小さい値になる
  EXPECT_EQ(flow.screen(), Screen::HOME);
}

TEST(UiFlow, MenuYes)
{
  Recorder recorder;
  UiFlow flow(recorder.Make());
  flow.Handle(UiEvent::BOOT_DONE, 0);
  flow.Handle(UiEvent::MENU, 1000);
  flow.Handle(UiEvent::YES, 1200);
  EXPECT_EQ(flow.screen(), Screen::SETUP);
  EXPECT_EQ(flow.tab(), Screen::SETUP);
  EXPECT_TRUE(flow.maintenance());
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR", "enter", "sound OPEN"}));
  // 整備に入ったら、時間では戻らない
  flow.Tick(100000);
  EXPECT_EQ(flow.screen(), Screen::SETUP);
}

TEST(UiFlow, DoubleYes)
{
  Recorder recorder;
  UiFlow flow(recorder.Make());
  flow.Handle(UiEvent::BOOT_DONE, 0);
  flow.Handle(UiEvent::MENU, 1000);
  flow.Handle(UiEvent::YES, 1200);
  flow.Handle(UiEvent::YES, 1201);
  flow.Handle(UiEvent::NO, 1202);
  EXPECT_EQ(flow.screen(), Screen::SETUP);
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR", "enter", "sound OPEN"}));
}

TEST(UiFlow, Tabs)
{
  Recorder recorder;
  UiFlow flow(recorder.Make());
  EnterMaintenance(flow, recorder);

  flow.Handle(UiEvent::TAB_TUNE, 300);
  EXPECT_EQ(flow.screen(), Screen::TUNE);
  EXPECT_EQ(flow.tab(), Screen::TUNE);
  flow.Handle(UiEvent::TAB_PC, 400);
  EXPECT_EQ(flow.screen(), Screen::PC);
  flow.Handle(UiEvent::TAB_SETUP, 500);
  EXPECT_EQ(flow.screen(), Screen::SETUP);
  EXPECT_TRUE(flow.maintenance());
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR", "sound CURSOR", "sound CURSOR"}));

  // 同じタブは、鳴らない
  recorder.calls.clear();
  flow.Handle(UiEvent::TAB_SETUP, 600);
  EXPECT_EQ(flow.screen(), Screen::SETUP);
  EXPECT_TRUE(recorder.calls.empty());
}

TEST(UiFlow, TabsIgnoredOutsideMaintenance)
{
  Recorder recorder;
  UiFlow flow(recorder.Make());
  flow.Handle(UiEvent::BOOT_DONE, 0);
  flow.Handle(UiEvent::TAB_TUNE, 10);
  EXPECT_EQ(flow.screen(), Screen::HOME);
  flow.Handle(UiEvent::MENU, 20);
  flow.Handle(UiEvent::TAB_TUNE, 30);
  flow.Handle(UiEvent::TAB_PC, 40);
  EXPECT_EQ(flow.screen(), Screen::MENU_CONFIRM);
  // 鳴るのは、MENU を押したときの 1 回だけ。タブでは鳴らない
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR"}));
}

TEST(UiFlow, ValueStepSound)
{
  Recorder recorder;
  UiFlow flow(recorder.Make());
  flow.Handle(UiEvent::BOOT_DONE, 0);
  flow.Handle(UiEvent::VALUE_STEP, 10);
  EXPECT_TRUE(recorder.calls.empty());

  EnterMaintenance(flow, recorder);
  flow.Handle(UiEvent::VALUE_STEP, 300);
  flow.Handle(UiEvent::TAB_TUNE, 400);
  recorder.calls.clear();
  flow.Handle(UiEvent::VALUE_STEP, 500);
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR"}));
  EXPECT_EQ(flow.screen(), Screen::TUNE);
}

TEST(UiFlow, HomeNo)
{
  Recorder recorder;
  UiFlow flow(recorder.Make());
  EnterMaintenance(flow, recorder);
  flow.Handle(UiEvent::TAB_TUNE, 300);
  recorder.calls.clear();

  flow.Handle(UiEvent::HOME, 400);
  EXPECT_EQ(flow.screen(), Screen::HOME_CONFIRM);
  EXPECT_EQ(flow.tab(), Screen::TUNE);
  EXPECT_TRUE(flow.maintenance());
  // HOME を押したときに、確認が開く音が鳴る
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR"}));

  flow.Handle(UiEvent::NO, 500);
  EXPECT_EQ(flow.screen(), Screen::TUNE);
  EXPECT_TRUE(flow.maintenance());
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR", "sound CLOSE"}));
}

TEST(UiFlow, HomeConfirmNoTimeout)
{
  Recorder recorder;
  UiFlow flow(recorder.Make());
  EnterMaintenance(flow, recorder);
  flow.Handle(UiEvent::HOME, 1000);
  for (uint32_t t = 1000; t <= 61000; t += 500) {
    flow.Tick(t);
  }
  EXPECT_EQ(flow.screen(), Screen::HOME_CONFIRM);
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR"}));
}

TEST(UiFlow, HomeYes)
{
  Recorder recorder;
  UiFlow flow(recorder.Make());
  EnterMaintenance(flow, recorder);
  flow.Handle(UiEvent::TAB_PC, 300);
  recorder.calls.clear();
  flow.Handle(UiEvent::HOME, 400);
  flow.Handle(UiEvent::YES, 500);
  EXPECT_EQ(flow.screen(), Screen::HOME);
  EXPECT_FALSE(flow.maintenance());
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR", "save", "exit", "sound DECIDE"}));

  // 続けて YES が来ても、もう呼ばない
  flow.Handle(UiEvent::YES, 501);
  EXPECT_EQ(recorder.calls.size(), 4u);
  EXPECT_EQ(flow.screen(), Screen::HOME);
}

TEST(UiFlow, HomeYesSaveFails)
{
  // 保存に失敗しても、モータを止めたままにしない。決定の音は鳴らさない（保存できたと思わせない）
  Recorder recorder;
  recorder.save_ok = false;
  UiFlow flow(recorder.Make());
  EnterMaintenance(flow, recorder);
  flow.Handle(UiEvent::HOME, 400);
  flow.Handle(UiEvent::YES, 500);
  EXPECT_EQ(flow.screen(), Screen::HOME);
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR", "save", "exit"}));
}

TEST(UiFlow, ReenterStartsAtSetup)
{
  Recorder recorder;
  UiFlow flow(recorder.Make());
  EnterMaintenance(flow, recorder);
  flow.Handle(UiEvent::TAB_TUNE, 300);
  flow.Handle(UiEvent::HOME, 400);
  flow.Handle(UiEvent::YES, 500);
  recorder.calls.clear();
  flow.Handle(UiEvent::MENU, 600);
  flow.Handle(UiEvent::YES, 700);
  EXPECT_EQ(flow.screen(), Screen::SETUP);
  EXPECT_EQ(flow.tab(), Screen::SETUP);
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR", "enter", "sound OPEN"}));
}

TEST(UiFlow, IgnoredEvents)
{
  Recorder recorder;
  UiFlow flow(recorder.Make());
  flow.Handle(UiEvent::BOOT_DONE, 0);

  // ホームでは、YES / NO / HOME を無視する
  flow.Handle(UiEvent::YES, 10);
  flow.Handle(UiEvent::NO, 20);
  flow.Handle(UiEvent::HOME, 30);
  flow.Handle(UiEvent::BOOT_DONE, 40);
  EXPECT_EQ(flow.screen(), Screen::HOME);

  // MENU の確認が出ている間は、後ろのボタンを無視する
  flow.Handle(UiEvent::MENU, 100);
  flow.Handle(UiEvent::MENU, 110);
  flow.Handle(UiEvent::HOME, 120);
  flow.Handle(UiEvent::VALUE_STEP, 130);
  EXPECT_EQ(flow.screen(), Screen::MENU_CONFIRM);
  // 鳴るのは、最初の MENU の 1 回だけ
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR"}));
  // 開き直しで時間が延びていない（最初の MENU から 5 秒）
  flow.Tick(5100);
  EXPECT_EQ(flow.screen(), Screen::HOME);

  // 整備では、MENU と YES / NO を無視する
  EnterMaintenance(flow, recorder);
  flow.Handle(UiEvent::MENU, 6000);
  flow.Handle(UiEvent::YES, 6010);
  flow.Handle(UiEvent::NO, 6020);
  EXPECT_EQ(flow.screen(), Screen::SETUP);
  EXPECT_TRUE(recorder.calls.empty());

  // HOME の確認が出ている間は、後ろのボタンを無視する
  flow.Handle(UiEvent::HOME, 7000);
  flow.Handle(UiEvent::HOME, 7010);
  flow.Handle(UiEvent::MENU, 7020);
  flow.Handle(UiEvent::TAB_TUNE, 7030);
  flow.Handle(UiEvent::VALUE_STEP, 7040);
  EXPECT_EQ(flow.screen(), Screen::HOME_CONFIRM);
  EXPECT_EQ(flow.tab(), Screen::SETUP);
  // 鳴るのは、最初の HOME の 1 回だけ
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR"}));
}

TEST(UiFlow, EmptyHooks)
{
  UiFlow flow(UiFlowHooks{});
  flow.Handle(UiEvent::BOOT_DONE, 0);
  flow.Handle(UiEvent::MENU, 10);
  flow.Handle(UiEvent::YES, 20);
  EXPECT_EQ(flow.screen(), Screen::SETUP);
  flow.Handle(UiEvent::TAB_TUNE, 30);
  flow.Handle(UiEvent::VALUE_STEP, 40);
  flow.Handle(UiEvent::HOME, 50);
  flow.Handle(UiEvent::NO, 60);
  EXPECT_EQ(flow.screen(), Screen::TUNE);
  flow.Handle(UiEvent::HOME, 70);
  flow.Handle(UiEvent::YES, 80);
  EXPECT_EQ(flow.screen(), Screen::HOME);
}

TEST(UiFlow, YesFromInsideAHookIsNotHandledTwice)
{
  // 口の中から、続けて YES が来たとき（押した 2 回目が、口の処理の途中で届いたとき）。口は 1 回しか呼ばない
  Recorder recorder;
  UiFlow * flow_ptr = nullptr;
  int reentered = 0;
  UiFlowHooks hooks = recorder.Make();
  hooks.on_maintenance_enter = [&]() {
      recorder.calls.push_back("enter");
      if (++reentered == 1) {
        flow_ptr->Handle(UiEvent::YES, 1201);
      }
    };
  hooks.save = [&]() {
      recorder.calls.push_back("save");
      if (++reentered == 1) {
        flow_ptr->Handle(UiEvent::YES, 2001);
      }
      return true;
    };
  hooks.on_maintenance_exit = [&]() {
      recorder.calls.push_back("exit");
      if (++reentered == 2) {
        flow_ptr->Handle(UiEvent::YES, 2002);
      }
    };
  UiFlow flow(hooks);
  flow_ptr = &flow;
  flow.Handle(UiEvent::BOOT_DONE, 0);
  flow.Handle(UiEvent::MENU, 1000);
  flow.Handle(UiEvent::YES, 1200);
  EXPECT_EQ(flow.screen(), Screen::SETUP);
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR", "enter", "sound OPEN"}));

  recorder.calls.clear();
  reentered = 0;
  flow.Handle(UiEvent::HOME, 1900);
  flow.Handle(UiEvent::YES, 2000);
  EXPECT_EQ(flow.screen(), Screen::HOME);
  EXPECT_EQ(recorder.calls, (Calls{"sound CURSOR", "save", "exit", "sound DECIDE"}));
}
