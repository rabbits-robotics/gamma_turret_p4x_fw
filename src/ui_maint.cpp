#include "ui_maint.hpp"

#include <cstdio>

#include "ui_theme.hpp"

namespace
{

constexpr int32_t SCREEN_W = 480;
constexpr int32_t BAND_H = 30;
constexpr int32_t TAB_Y = 36;
constexpr int32_t TAB_H = 46;
constexpr int32_t TAB_W = 150;
constexpr int32_t TAB_X[3] = {8, 165, 322};
constexpr int32_t PAGE_Y = 88;
constexpr int32_t PAGE_H = 332;
constexpr int32_t FOOTER_LINE_Y = 422;
constexpr int32_t FOOTER_BUTTON_Y = 430;
constexpr int32_t FOOTER_BUTTON_W = 150;
constexpr int32_t FOOTER_BUTTON_H = 44;

// SETUP
constexpr int32_t SETUP_BLOCK_H = 110;      // 音量と明るさの、1 つぶんの高さ
constexpr int32_t SETUP_BUTTON_W = 74;
constexpr int32_t SETUP_BUTTON_H = 58;
constexpr int32_t SETUP_BUTTON_Y = 32;      // かたまりの上からの位置
constexpr int32_t BAR_COUNT = 10;
constexpr int32_t BAR_W = 24;
constexpr int32_t BAR_H = 34;
constexpr int32_t BAR_GAP = 5;
constexpr int32_t BAR_X = 98;
constexpr int32_t INFO_LINE_Y = 230;
constexpr int32_t INFO_Y = 242;
constexpr int32_t INFO_STEP = 28;
constexpr int32_t SIDE_PAD = 12;

// TUNE
constexpr int32_t ROW_H = 62;
constexpr int32_t ROW_STEP = 66;
constexpr int32_t ROW_X = 4;
constexpr int32_t ROW_W = 462;              // 右に、位置を示す棒のぶんを空ける
constexpr int32_t ROW_BUTTON_W = 62;
constexpr int32_t ROW_BUTTON_H = 50;
constexpr int32_t ROW_BUTTON_GAP = 6;
constexpr int32_t ROW_PAD = 8;
constexpr int32_t ROW_CUT = 8;
constexpr int32_t ROW_TAG_W = 66;
constexpr int32_t ROW_TAG_H = 18;
constexpr lv_opa_t ROW_FILL_OPA = 217;
constexpr lv_opa_t ROW_WARN_TINT = 40;

constexpr size_t SETUP_ITEMS = 2;           // VOLUME、BRIGHTNESS
constexpr SettingId SETUP_IDS[SETUP_ITEMS] = {SettingId::VOLUME, SettingId::BRIGHTNESS};

// − / + が、どの項目をどちらへ動かすか
struct StepTarget
{
  SettingId id;
  int direction;
};

struct SetupBlock
{
  lv_obj_t * value = nullptr;
  lv_obj_t * bars[BAR_COUNT] = {};
};

struct TuneRow
{
  SettingId id = SettingId::COUNT;
  lv_obj_t * frame = nullptr;
  lv_obj_t * value = nullptr;
};

struct MaintView
{
  bool created = false;
  MaintCallbacks callbacks;
  lv_obj_t * tabs[3] = {};
  lv_obj_t * pages[3] = {};
  SetupBlock setup[SETUP_ITEMS];
  lv_obj_t * info[3] = {};
  TuneRow rows[SETTING_COUNT];
  size_t row_count = 0;
  lv_obj_t * defaults = nullptr;
  lv_obj_t * pc_title = nullptr;
  lv_obj_t * pc_wait = nullptr;
  lv_obj_t * pc_dot = nullptr;
  lv_obj_t * pc_label = nullptr;
  StepTarget targets[SETTING_COUNT * 2];
  size_t target_count = 0;
};

MaintView view;

const char * const TAB_NAMES[3] = {"SETUP", "TUNE", "PC"};
constexpr Screen TAB_SCREENS[3] = {Screen::SETUP, Screen::TUNE, Screen::PC};

void OnTab(lv_event_t * event)
{
  const size_t index = static_cast<size_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
  if (index < 3 && view.callbacks.on_tab) {
    view.callbacks.on_tab(TAB_SCREENS[index]);
  }
}

void OnStep(lv_event_t * event)
{
  const StepTarget * target = static_cast<const StepTarget *>(lv_event_get_user_data(event));
  if (target != nullptr && view.callbacks.on_step) {
    view.callbacks.on_step(target->id, target->direction);
  }
}

void OnDefaults(lv_event_t *)
{
  if (view.callbacks.on_defaults) {
    view.callbacks.on_defaults();
  }
}

void OnHome(lv_event_t *)
{
  if (view.callbacks.on_home) {
    view.callbacks.on_home();
  }
}

// − か + のボタン。短く押すと 1 回、押し続けると繰り返す
lv_obj_t * CreateStepButton(
  lv_obj_t * parent, int32_t x, int32_t y, int32_t w, int32_t h, SettingId id, int direction)
{
  lv_obj_t * button = ui_theme::CreateButton(
    parent, x, y, w, h, direction > 0 ? "+" : "-", ui_theme::FontHuge(), ui_theme::Main());
  StepTarget * target = &view.targets[view.target_count++];
  target->id = id;
  target->direction = direction;
  lv_obj_add_event_cb(button, OnStep, LV_EVENT_SHORT_CLICKED, target);
  lv_obj_add_event_cb(button, OnStep, LV_EVENT_LONG_PRESSED, target);
  lv_obj_add_event_cb(button, OnStep, LV_EVENT_LONG_PRESSED_REPEAT, target);
  return button;
}

lv_obj_t * CreateRule(lv_obj_t * parent, int32_t y)
{
  lv_obj_t * rule = ui_theme::CreatePlain(parent, SIDE_PAD, y, SCREEN_W - 2 * SIDE_PAD, 1);
  lv_obj_set_style_bg_color(rule, ui_theme::Dim(), 0);
  lv_obj_set_style_bg_opa(rule, LV_OPA_COVER, 0);
  return rule;
}

void CreateSetupPage(lv_obj_t * page)
{
  for (size_t i = 0; i < SETUP_ITEMS; ++i) {
    const SettingId id = SETUP_IDS[i];
    const int32_t top = static_cast<int32_t>(i) * SETUP_BLOCK_H;
    lv_obj_t * name = ui_theme::CreateLabel(page, ui_theme::FontMid(), ui_theme::Main(), Settings::Item(id).name);
    lv_obj_set_pos(name, SIDE_PAD, top + 8);
    view.setup[i].value = ui_theme::CreateLabel(page, ui_theme::FontLarge(), ui_theme::Main(), "");
    lv_obj_align(view.setup[i].value, LV_ALIGN_TOP_RIGHT, -SIDE_PAD, top + 4);
    CreateStepButton(page, 8, top + SETUP_BUTTON_Y, SETUP_BUTTON_W, SETUP_BUTTON_H, id, -1);
    CreateStepButton(
      page, SCREEN_W - 8 - SETUP_BUTTON_W, top + SETUP_BUTTON_Y, SETUP_BUTTON_W, SETUP_BUTTON_H, id, +1);
    for (int32_t k = 0; k < BAR_COUNT; ++k) {
      lv_obj_t * bar = ui_theme::CreatePlain(
        page, BAR_X + k * (BAR_W + BAR_GAP), top + SETUP_BUTTON_Y + (SETUP_BUTTON_H - BAR_H) / 2, BAR_W, BAR_H);
      lv_obj_set_style_border_width(bar, 1, 0);
      lv_obj_set_style_border_color(bar, ui_theme::Dim(), 0);
      lv_obj_set_style_bg_color(bar, ui_theme::Main(), 0);
      lv_obj_set_style_bg_opa(bar, LV_OPA_TRANSP, 0);
      view.setup[i].bars[k] = bar;
    }
  }
  CreateRule(page, INFO_LINE_Y);
  const char * const INFO_NAMES[3] = {"FIRMWARE", "microSD", "SPEAKER"};
  for (int32_t i = 0; i < 3; ++i) {
    lv_obj_t * name = ui_theme::CreateLabel(page, ui_theme::FontMid(), ui_theme::Main(), INFO_NAMES[i]);
    lv_obj_set_pos(name, SIDE_PAD, INFO_Y + i * INFO_STEP);
    view.info[i] = ui_theme::CreateLabel(page, ui_theme::FontMid(), ui_theme::Main(), "");
    lv_obj_align(view.info[i], LV_ALIGN_TOP_RIGHT, -SIDE_PAD, INFO_Y + i * INFO_STEP);
  }
}

void CreateTunePage(lv_obj_t * page)
{
  // 行を並べた入れ物。指でなぞって、上下に送る
  lv_obj_t * list = ui_theme::CreatePlain(page, 0, 0, SCREEN_W, 5 * ROW_STEP);
  lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(list, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ON);
  lv_obj_set_style_bg_color(list, ui_theme::Main(), LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_opa(list, LV_OPA_70, LV_PART_SCROLLBAR);
  lv_obj_set_style_width(list, 4, LV_PART_SCROLLBAR);
  lv_obj_set_style_pad_right(list, 3, LV_PART_SCROLLBAR);

  for (size_t i = 0; i < SETTING_COUNT; ++i) {
    const SettingId id = static_cast<SettingId>(i);
    const SettingItem & item = Settings::Item(id);
    if (!item.tune) {
      continue;
    }
    TuneRow & row = view.rows[view.row_count];
    row.id = id;
    row.frame = ui_theme::CreateFrame(
      list, ROW_X, static_cast<int32_t>(view.row_count) * ROW_STEP, ROW_W, ROW_H, ROW_CUT);
    ++view.row_count;

    lv_obj_t * name = ui_theme::CreateLabel(row.frame, ui_theme::FontMid(), ui_theme::Main(), item.name);
    lv_obj_set_pos(name, SIDE_PAD, 8);
    if (item.tag != nullptr) {
      lv_obj_t * tag = ui_theme::CreateTag(row.frame, 0, 0, ROW_TAG_W, ROW_TAG_H, ui_theme::FontTiny());
      ui_theme::SetTag(tag, item.tag, ui_theme::TagLook::OFF);
      lv_obj_align_to(tag, name, LV_ALIGN_OUT_RIGHT_MID, 8, 0);
    }
    char text[32];
    char value[16];
    Settings::Format(id, item.default_raw, value, sizeof(value));
    snprintf(text, sizeof(text), "DEFAULT %s", value);
    lv_obj_t * def = ui_theme::CreateLabel(row.frame, ui_theme::FontSmall(), ui_theme::Dim(), text);
    lv_obj_set_pos(def, SIDE_PAD, 36);

    const int32_t plus_x = ROW_W - ROW_PAD - ROW_BUTTON_W;
    const int32_t minus_x = plus_x - ROW_BUTTON_GAP - ROW_BUTTON_W;
    const int32_t button_y = (ROW_H - ROW_BUTTON_H) / 2;
    CreateStepButton(row.frame, minus_x, button_y, ROW_BUTTON_W, ROW_BUTTON_H, id, -1);
    CreateStepButton(row.frame, plus_x, button_y, ROW_BUTTON_W, ROW_BUTTON_H, id, +1);
    row.value = ui_theme::CreateLabel(row.frame, ui_theme::FontLarge(), ui_theme::Main(), "");
    lv_obj_align(row.value, LV_ALIGN_RIGHT_MID, -(ROW_W - minus_x + 10), 0);
  }
}

void CreatePcPage(lv_obj_t * page)
{
  view.pc_title = ui_theme::CreateLabel(page, ui_theme::FontHuge(), ui_theme::Error(), "NO PC LINK");
  lv_obj_align(view.pc_title, LV_ALIGN_TOP_MID, 0, 110);
  view.pc_wait = ui_theme::CreateLabel(page, ui_theme::FontMid(), ui_theme::Dim(), "WAITING FOR PC ...");
  lv_obj_align(view.pc_wait, LV_ALIGN_TOP_MID, 0, 156);
}

void SetSetupValues(const Settings & settings, const SetupInfo & info)
{
  for (size_t i = 0; i < SETUP_ITEMS; ++i) {
    const SettingId id = SETUP_IDS[i];
    const int32_t raw = settings.edit_raw(id);
    char text[24];
    FormatSettingValue(id, raw, text, sizeof(text));
    ui_theme::SetLabelText(view.setup[i].value, text);
    // 10 個の四角。0 でなければ、1 個は点く
    const int32_t lit = (raw + 5) / 10;
    for (int32_t k = 0; k < BAR_COUNT; ++k) {
      const bool on = k < lit;
      lv_obj_set_style_bg_opa(view.setup[i].bars[k], on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
      lv_obj_set_style_border_color(view.setup[i].bars[k], on ? ui_theme::Main() : ui_theme::Dim(), 0);
    }
  }
  ui_theme::SetLabelText(view.info[0], info.version);
  const char * sd_text = "ERROR";
  lv_color_t sd_color = ui_theme::Error();
  if (info.microsd == MicroSdState::OK) {
    sd_text = "OK";
    sd_color = ui_theme::Main();
  } else if (info.microsd == MicroSdState::NONE) {
    sd_text = "NONE";
    sd_color = ui_theme::Warn();
  }
  ui_theme::SetLabelText(view.info[1], sd_text);
  lv_obj_set_style_text_color(view.info[1], sd_color, 0);
  ui_theme::SetLabelText(view.info[2], info.sound_ok ? "OK" : "ERROR");
  lv_obj_set_style_text_color(view.info[2], info.sound_ok ? ui_theme::Main() : ui_theme::Error(), 0);
}

void SetTuneValues(const Settings & settings)
{
  for (size_t i = 0; i < view.row_count; ++i) {
    const TuneRow & row = view.rows[i];
    const int32_t raw = settings.edit_raw(row.id);
    char text[24];
    FormatSettingValue(row.id, raw, text, sizeof(text));
    ui_theme::SetLabelText(row.value, text);
    // 既定から変えた行は、枠と値を警告の色にする
    const bool changed = raw != Settings::Item(row.id).default_raw;
    const lv_color_t color = changed ? ui_theme::Warn() : ui_theme::Main();
    const lv_color_t fill =
      changed ? lv_color_mix(ui_theme::Warn(), ui_theme::Background(), ROW_WARN_TINT) : ui_theme::Background();
    ui_theme::SetFrameLook(row.frame, ui_theme::FrameLook{color, LV_OPA_COVER, fill, ROW_FILL_OPA});
    lv_obj_set_style_text_color(row.value, color, 0);
  }
}

void SetPcValues(bool pc_link)
{
  ui_theme::SetLabelText(view.pc_title, pc_link ? "PC LINK OK" : "NO PC LINK");
  lv_obj_set_style_text_color(view.pc_title, pc_link ? ui_theme::Main() : ui_theme::Error(), 0);
  if (pc_link) {
    lv_obj_add_flag(view.pc_wait, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_remove_flag(view.pc_wait, LV_OBJ_FLAG_HIDDEN);
  }
  lv_obj_set_style_bg_color(view.pc_dot, pc_link ? ui_theme::Main() : ui_theme::Error(), 0);
  lv_obj_set_style_text_color(view.pc_label, pc_link ? ui_theme::Main() : ui_theme::Error(), 0);
}

void SetShown(lv_obj_t * obj, bool shown)
{
  if (shown) {
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
  }
}

}  // namespace

lv_obj_t * CreateMaint(lv_obj_t * parent, const MaintCallbacks & callbacks)
{
  if (view.created) {
    return parent;
  }
  view.callbacks = callbacks;

  ui_theme::CreateStripeBand(parent, 0, 0, SCREEN_W, BAND_H, "MOTOR OFF", ui_theme::FontMid());

  for (size_t i = 0; i < 3; ++i) {
    view.tabs[i] = ui_theme::CreateTag(parent, TAB_X[i], TAB_Y, TAB_W, TAB_H, ui_theme::FontLarge());
    ui_theme::SetTag(view.tabs[i], TAB_NAMES[i], ui_theme::TagLook::OFF);
    lv_obj_add_flag(view.tabs[i], LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(view.tabs[i], OnTab, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<uintptr_t>(i)));
    view.pages[i] = ui_theme::CreatePlain(parent, 0, PAGE_Y, SCREEN_W, PAGE_H);
  }
  CreateSetupPage(view.pages[0]);
  CreateTunePage(view.pages[1]);
  CreatePcPage(view.pages[2]);

  // 下の帯
  lv_obj_t * rule = ui_theme::CreatePlain(parent, 0, FOOTER_LINE_Y, SCREEN_W, 1);
  lv_obj_set_style_bg_color(rule, ui_theme::Dim(), 0);
  lv_obj_set_style_bg_opa(rule, LV_OPA_COVER, 0);
  view.defaults = ui_theme::CreateButton(
    parent, 8, FOOTER_BUTTON_Y, FOOTER_BUTTON_W, FOOTER_BUTTON_H, "DEFAULTS", ui_theme::FontMid(), ui_theme::Main());
  lv_obj_add_event_cb(view.defaults, OnDefaults, LV_EVENT_CLICKED, nullptr);
  view.pc_dot = ui_theme::CreatePlain(parent, 14, FOOTER_BUTTON_Y + 17, 10, 10);
  lv_obj_set_style_radius(view.pc_dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(view.pc_dot, LV_OPA_COVER, 0);
  view.pc_label = ui_theme::CreateLabel(parent, ui_theme::FontMid(), ui_theme::Error(), "PC LINK");
  lv_obj_set_pos(view.pc_label, 32, FOOTER_BUTTON_Y + 12);
  lv_obj_t * home = ui_theme::CreateButton(
    parent, SCREEN_W - 8 - FOOTER_BUTTON_W, FOOTER_BUTTON_Y, FOOTER_BUTTON_W, FOOTER_BUTTON_H, "HOME >",
    ui_theme::FontLarge(), ui_theme::Main());
  lv_obj_add_event_cb(home, OnHome, LV_EVENT_CLICKED, nullptr);

  view.created = true;
  return parent;
}

void ShowMaintTab(Screen tab, const Settings & settings, const SetupInfo & info, bool pc_link)
{
  if (!view.created) {
    return;
  }
  for (size_t i = 0; i < 3; ++i) {
    const bool active = TAB_SCREENS[i] == tab;
    ui_theme::SetTag(view.tabs[i], TAB_NAMES[i], active ? ui_theme::TagLook::ON : ui_theme::TagLook::OFF);
    SetShown(view.pages[i], active);
  }
  SetShown(view.defaults, tab == Screen::TUNE);
  SetShown(view.pc_dot, tab == Screen::PC);
  SetShown(view.pc_label, tab == Screen::PC);
  SetSetupValues(settings, info);
  SetTuneValues(settings);
  SetPcValues(pc_link);
}
