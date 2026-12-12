#include "ui_flow.hpp"

UiFlow::UiFlow(const UiFlowHooks & hooks)
: hooks_(hooks)
{
}

Screen UiFlow::screen() const
{
  return screen_;
}

Screen UiFlow::tab() const
{
  return tab_;
}

bool UiFlow::maintenance() const
{
  return screen_ == Screen::SETUP || screen_ == Screen::TUNE || screen_ == Screen::PC ||
         screen_ == Screen::HOME_CONFIRM;
}

void UiFlow::Play(UiSound sound)
{
  if (hooks_.play_sound) {
    hooks_.play_sound(sound);
  }
}

void UiFlow::SelectTab(Screen tab)
{
  if (tab_ == tab) {
    return;
  }
  tab_ = tab;
  screen_ = tab;
  Play(UiSound::CURSOR);
}

void UiFlow::Handle(UiEvent event, uint32_t now_ms)
{
  switch (screen_) {
    case Screen::BOOT:
      if (event == UiEvent::BOOT_DONE) {
        screen_ = Screen::HOME;
      }
      break;

    case Screen::HOME:
      if (event == UiEvent::MENU) {
        menu_opened_ms_ = now_ms;
        screen_ = Screen::MENU_CONFIRM;
        Play(UiSound::CURSOR);
      }
      break;

    case Screen::MENU_CONFIRM:
      if (event == UiEvent::YES) {
        // 先に画面を進める（口の中から続けて YES が来ても、2 回呼ばない）
        tab_ = Screen::SETUP;
        screen_ = Screen::SETUP;
        if (hooks_.on_maintenance_enter) {
          hooks_.on_maintenance_enter();
        }
        Play(UiSound::OPEN);
      } else if (event == UiEvent::NO) {
        screen_ = Screen::HOME;
        Play(UiSound::CLOSE);
      }
      break;

    case Screen::SETUP:
    case Screen::TUNE:
    case Screen::PC:
      if (event == UiEvent::TAB_SETUP) {
        SelectTab(Screen::SETUP);
      } else if (event == UiEvent::TAB_TUNE) {
        SelectTab(Screen::TUNE);
      } else if (event == UiEvent::TAB_PC) {
        SelectTab(Screen::PC);
      } else if (event == UiEvent::HOME) {
        screen_ = Screen::HOME_CONFIRM;
        Play(UiSound::CURSOR);
      } else if (event == UiEvent::VALUE_STEP) {
        Play(UiSound::CURSOR);
      }
      break;

    case Screen::HOME_CONFIRM:
      if (event == UiEvent::YES) {
        screen_ = Screen::HOME;
        const bool saved = !hooks_.save || hooks_.save();
        // 保存に失敗しても、運転へ戻す（モータを止めたままにしない）
        if (hooks_.on_maintenance_exit) {
          hooks_.on_maintenance_exit();
        }
        // 保存できなかったときは、決定の音を鳴らさない（保存できたと思わせない）
        if (saved) {
          Play(UiSound::DECIDE);
        }
      } else if (event == UiEvent::NO) {
        screen_ = tab_;
        Play(UiSound::CLOSE);
      }
      break;
  }
}

void UiFlow::Tick(uint32_t now_ms)
{
  // 引き算で比べる（時計が一周しても正しい）
  if (screen_ == Screen::MENU_CONFIRM && now_ms - menu_opened_ms_ >= MENU_CONFIRM_TIMEOUT_MS) {
    screen_ = Screen::HOME;
  }
}
