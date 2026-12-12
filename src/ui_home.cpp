#include "ui_home.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "robot_view.hpp"
#include "ui_instrument.hpp"
#include "ui_model.hpp"
#include "ui_theme.hpp"

namespace
{

using ui_theme::TagLook;

// 配置（480 × 480）
constexpr int32_t LOGO_SIZE = 58;
constexpr int32_t TOP_TAG_Y = 4;
constexpr int32_t TOP_TAG_H = 26;
constexpr int32_t INSTRUMENT_X = 150;
constexpr int32_t INSTRUMENT_Y = 40;
constexpr int32_t INSTRUMENT_W = 180;
constexpr int32_t INSTRUMENT_H = 72;
constexpr int32_t MODEL_Y = 34;            // モデルと引き出し線を描く範囲。上の札の下から、下の帯の上まで
constexpr int32_t FOOTER_Y = 426;
constexpr int32_t CHIP_W = 100;
constexpr int32_t CHIP_H = 38;
constexpr int32_t CHIP_LEFT_X = 4;
constexpr int32_t CHIP_RIGHT_X = 376;
constexpr int32_t CHIP_CUT = 8;
constexpr int32_t SWATCH_SIZE = 9;
constexpr int32_t DRIVE_Y = 378;
constexpr int32_t DRIVE_TAG_H = 26;
constexpr int32_t MENU_W = 110;
constexpr int32_t MENU_H = 42;
constexpr uint32_t BLINK_HALF_MS = 500;    // 異常のチップは、1 秒周期で点滅する
constexpr lv_opa_t CHIP_BACKING_OPA = 217;
constexpr lv_opa_t CHIP_WARN_TINT = 50;
constexpr lv_opa_t BLINK_DIM = 90;

struct ChipSpec
{
  Motor motor;
  const char * name;
  bool left;
  int32_t y;
  uint8_t swatch;   // 0: なし、1: 白（前）、2: 黒（後ろ）
};

// 並びは Motor の順。前脚の組、頭の組、後ろ脚の組にまとめてある
constexpr ChipSpec CHIPS[MOTOR_VIEW_COUNT] = {
  {Motor::W_FL, "W-FL", true, 66, 1},
  {Motor::W_FR, "W-FR", false, 66, 1},
  {Motor::L_FL, "L-FL", true, 108, 1},
  {Motor::L_FR, "L-FR", false, 108, 1},
  {Motor::YAW, "YAW", true, 184, 0},
  {Motor::LOAD, "LOAD", false, 163, 0},
  {Motor::PITCH, "PITCH", false, 205, 0},
  {Motor::L_BL, "L-BL", true, 260, 2},
  {Motor::L_BR, "L-BR", false, 260, 2},
  {Motor::W_BL, "W-BL", true, 302, 2},
  {Motor::W_BR, "W-BR", false, 302, 2},
};

struct Chip
{
  lv_obj_t * frame = nullptr;
  lv_obj_t * name = nullptr;
  lv_obj_t * temp = nullptr;
  lv_obj_t * load = nullptr;
};

struct HomeView
{
  bool created = false;
  std::function<void()> on_menu;
  lv_image_dsc_t logo = {};
  lv_obj_t * tag_pc = nullptr;
  lv_obj_t * tag_load = nullptr;
  lv_obj_t * tag_fire = nullptr;
  lv_obj_t * instrument = nullptr;
  lv_obj_t * model = nullptr;
  Chip chips[MOTOR_VIEW_COUNT];
  ModelLeader leaders[MOTOR_VIEW_COUNT];
  lv_obj_t * tag_drive = nullptr;
  lv_obj_t * tag_spin = nullptr;
  lv_obj_t * alert = nullptr;
  lv_obj_t * alert_label = nullptr;
  HomeData shown;          // いま画面に出ている値
  bool has_shown = false;
  bool blink_bright = true;
};

HomeView view;

void FormatTemp(const MotorView & motor, char * buf, size_t size)
{
  if (motor.state == PartState::NONE || motor.state == PartState::ERROR) {
    snprintf(buf, size, "--");
  } else {
    snprintf(buf, size, "%d\xC2\xB0""C", static_cast<int>(motor.temp_c));
  }
}

// トルク [Nm]。YAW は電流 [A]、LOAD は負荷 [%]
void FormatLoad(Motor which, const MotorView & motor, char * buf, size_t size)
{
  if (motor.state == PartState::NONE || motor.state == PartState::ERROR) {
    snprintf(buf, size, "--");
  } else if (which == Motor::LOAD) {
    snprintf(buf, size, "%d%%", static_cast<int>(std::lround(motor.load)));
  } else if (which == Motor::YAW) {
    snprintf(buf, size, "%.2fA", static_cast<double>(motor.load));
  } else if (std::fabs(motor.load) < 0.995f) {
    snprintf(buf, size, "%.2f", static_cast<double>(motor.load));
  } else {
    snprintf(buf, size, "%.1f", static_cast<double>(motor.load));
  }
}

void ApplyChipLook(const Chip & chip, PartState state, bool bright)
{
  lv_color_t color = ui_theme::StateColor(state);
  lv_color_t fill = ui_theme::Background();
  if (state == PartState::WARN) {
    fill = lv_color_mix(ui_theme::Warn(), ui_theme::Background(), CHIP_WARN_TINT);
  } else if (state == PartState::ERROR && !bright) {
    color = lv_color_mix(ui_theme::Error(), ui_theme::Background(), BLINK_DIM);
  }
  ui_theme::SetFrameLook(chip.frame, ui_theme::FrameLook{color, LV_OPA_COVER, fill, CHIP_BACKING_OPA});
  lv_obj_set_style_text_color(chip.name, color, 0);
  lv_obj_set_style_text_color(chip.temp, color, 0);
  lv_obj_set_style_text_color(chip.load, color, 0);
}

void UpdateChip(size_t index, const MotorView & motor, bool force)
{
  const Chip & chip = view.chips[index];
  const MotorView & shown = view.shown.motors[index];
  char buf[16];
  if (force || shown.state != motor.state || shown.temp_c != motor.temp_c) {
    FormatTemp(motor, buf, sizeof(buf));
    lv_label_set_text(chip.temp, buf);
  }
  if (force || shown.state != motor.state || shown.load != motor.load) {
    FormatLoad(CHIPS[index].motor, motor, buf, sizeof(buf));
    lv_label_set_text(chip.load, buf);
  }
  if (force || shown.state != motor.state) {
    ApplyChipLook(chip, motor.state, view.blink_bright);
  }
}

void UpdateTags(const HomeData & data, bool force)
{
  const HomeData & shown = view.shown;
  if (force || shown.pc_link != data.pc_link) {
    ui_theme::SetTag(view.tag_pc, "PC LINK", data.pc_link ? TagLook::ON : TagLook::ERROR);
  }
  if (force || shown.load != data.load) {
    switch (data.load) {
      case LoadState::READY:
        ui_theme::SetTag(view.tag_load, "LOAD RDY", TagLook::ON);
        break;
      case LoadState::FEED:
        ui_theme::SetTag(view.tag_load, "LOAD FEED", TagLook::ON);
        break;
      case LoadState::REVERSE:
        ui_theme::SetTag(view.tag_load, "LOAD REV", TagLook::ON);
        break;
      case LoadState::RECOVER:
        ui_theme::SetTag(view.tag_load, "LOAD RCV", TagLook::WARN);
        break;
      case LoadState::JAM:
        ui_theme::SetTag(view.tag_load, "LOAD JAM", TagLook::ERROR);
        break;
      case LoadState::NONE:
      default:
        ui_theme::SetTag(view.tag_load, "LOAD ---", TagLook::OFF);
        break;
    }
  }
  const bool fire = data.mode_valid && data.fire;
  if (force || (shown.mode_valid && shown.fire) != fire) {
    ui_theme::SetTag(view.tag_fire, "FIRE", fire ? TagLook::WARN : TagLook::OFF);
  }
  if (force || shown.mode_valid != data.mode_valid || shown.run != data.run) {
    if (data.mode_valid) {
      ui_theme::SetTag(view.tag_drive, data.run ? "RUN" : "WALK", TagLook::ON);
    } else {
      ui_theme::SetTag(view.tag_drive, "---", TagLook::OFF);
    }
  }
  const bool spin = data.mode_valid && data.spin;
  if (force || (shown.mode_valid && shown.spin) != spin) {
    ui_theme::SetTag(view.tag_spin, "SPIN", spin ? TagLook::ON : TagLook::OFF);
  }
  if (force || strncmp(shown.alert, data.alert, sizeof(data.alert)) != 0) {
    if (data.alert[0] == '\0') {
      lv_obj_add_flag(view.alert, LV_OBJ_FLAG_HIDDEN);
    } else {
      // 終端が無くても、はみ出して読まない
      char text[sizeof(data.alert) + 1];
      memcpy(text, data.alert, sizeof(data.alert));
      text[sizeof(data.alert)] = '\0';
      lv_label_set_text(view.alert_label, text);
      lv_obj_remove_flag(view.alert, LV_OBJ_FLAG_HIDDEN);
    }
  }
}

void OnBlink(lv_timer_t * /*timer*/)
{
  view.blink_bright = !view.blink_bright;
  if (!view.has_shown) {
    return;
  }
  for (size_t i = 0; i < MOTOR_VIEW_COUNT; ++i) {
    if (view.shown.motors[i].state == PartState::ERROR) {
      ApplyChipLook(view.chips[i], PartState::ERROR, view.blink_bright);
    }
  }
}

void OnMenuClicked(lv_event_t * /*event*/)
{
  if (view.on_menu) {
    view.on_menu();
  }
}

void CreateNameplate(lv_obj_t * screen, const uint8_t * logo_argb8888)
{
  if (logo_argb8888 != nullptr) {
    view.logo.header.magic = LV_IMAGE_HEADER_MAGIC;
    view.logo.header.cf = LV_COLOR_FORMAT_ARGB8888;
    view.logo.header.w = LOGO_SIZE;
    view.logo.header.h = LOGO_SIZE;
    view.logo.header.stride = LOGO_SIZE * 4;
    view.logo.data_size = LOGO_SIZE * LOGO_SIZE * 4;
    view.logo.data = logo_argb8888;
    lv_obj_t * image = lv_image_create(screen);
    lv_image_set_src(image, &view.logo);
    lv_obj_set_pos(image, 4, 4);
  }
  lv_obj_t * team1 = ui_theme::CreateLabel(screen, ui_theme::FontTiny(), ui_theme::Main(), "RABBITS");
  lv_obj_set_pos(team1, 68, 5);
  lv_obj_t * team2 = ui_theme::CreateLabel(screen, ui_theme::FontTiny(), ui_theme::Main(), "ROBOTICS");
  lv_obj_set_pos(team2, 68, 18);
  // 20 px だと幅が 83 px になって、右の計器の枠（x 150）に掛かる。16 px なら 66 px
  lv_obj_t * robot = ui_theme::CreateLabel(screen, ui_theme::FontMid(), ui_theme::White(), "GAMMA");
  lv_obj_set_pos(robot, 68, 36);
}

void CreateChip(lv_obj_t * screen, size_t index)
{
  const ChipSpec & spec = CHIPS[index];
  Chip & chip = view.chips[index];
  const int32_t x = spec.left ? CHIP_LEFT_X : CHIP_RIGHT_X;
  chip.frame = ui_theme::CreateFrame(screen, x, spec.y, CHIP_W, CHIP_H, CHIP_CUT);
  int32_t name_x = 10;
  if (spec.swatch != 0) {
    // 前は白、後ろは黒（実機の車輪のカバーの色）
    lv_obj_t * swatch = ui_theme::CreatePlain(chip.frame, 10, 4, SWATCH_SIZE, SWATCH_SIZE);
    lv_obj_set_style_bg_color(swatch, spec.swatch == 1 ? ui_theme::White() : lv_color_black(), 0);
    lv_obj_set_style_bg_opa(swatch, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(swatch, ui_theme::Main(), 0);
    lv_obj_set_style_border_width(swatch, 1, 0);
    lv_obj_set_style_border_opa(swatch, LV_OPA_COVER, 0);
    name_x += SWATCH_SIZE + 4;
  }
  chip.name = ui_theme::CreateLabel(chip.frame, ui_theme::FontSmall(), ui_theme::Dim(), spec.name);
  lv_obj_set_pos(chip.name, name_x, 2);
  chip.temp = ui_theme::CreateLabel(chip.frame, ui_theme::FontLarge(), ui_theme::Dim(), "--");
  lv_obj_set_pos(chip.temp, 6, 15);
  chip.load = ui_theme::CreateLabel(chip.frame, ui_theme::FontBody(), ui_theme::Dim(), "--");
  lv_obj_align(chip.load, LV_ALIGN_BOTTOM_RIGHT, -6, -2);

  // 引き出し線は、チップの、モデルの側の横から出る
  view.leaders[index] = ModelLeader{spec.motor, spec.left ? x + CHIP_W : x, spec.y + CHIP_H / 2, spec.left};
}

}  // namespace

void CreateHome(lv_obj_t * screen, const uint8_t * logo_argb8888, std::function<void()> on_menu)
{
  if (view.created || screen == nullptr) {
    return;
  }
  view.created = true;
  view.on_menu = std::move(on_menu);
  ui_theme::SetupScreen(screen);

  // モデルを先に作る（ほかの部品の後ろに描く）。引き出し線の始まりは、チップを作るときに埋める
  view.model = CreateModel(screen, 0, MODEL_Y, 480, FOOTER_Y - MODEL_Y, view.leaders, MOTOR_VIEW_COUNT);

  CreateNameplate(screen, logo_argb8888);

  // 上の札。x 154〜476 を 3 つに分ける
  view.tag_pc = ui_theme::CreateTag(screen, 154, TOP_TAG_Y, 105, TOP_TAG_H, ui_theme::FontSmall());
  view.tag_load = ui_theme::CreateTag(screen, 263, TOP_TAG_Y, 105, TOP_TAG_H, ui_theme::FontSmall());
  view.tag_fire = ui_theme::CreateTag(screen, 372, TOP_TAG_Y, 104, TOP_TAG_H, ui_theme::FontSmall());

  view.instrument = CreateInstrument(screen, INSTRUMENT_X, INSTRUMENT_Y, INSTRUMENT_W, INSTRUMENT_H);

  for (size_t i = 0; i < MOTOR_VIEW_COUNT; ++i) {
    CreateChip(screen, i);
  }

  lv_obj_t * drive = ui_theme::CreateLabel(screen, ui_theme::FontTiny(), ui_theme::Main(), "DRIVE");
  lv_obj_set_pos(drive, 6, DRIVE_Y);
  view.tag_drive = ui_theme::CreateTag(screen, 4, DRIVE_Y + 16, 71, DRIVE_TAG_H, ui_theme::FontSmall());
  view.tag_spin = ui_theme::CreateTag(screen, 79, DRIVE_Y + 16, 71, DRIVE_TAG_H, ui_theme::FontSmall());

  // 下の帯。区切りの線、エラーの帯、MENU
  lv_obj_t * footer = ui_theme::CreatePlain(screen, 0, FOOTER_Y, 480, 480 - FOOTER_Y);
  lv_obj_set_style_bg_color(footer, ui_theme::Background(), 0);
  lv_obj_set_style_bg_opa(footer, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(footer, ui_theme::Dim(), 0);
  lv_obj_set_style_border_width(footer, 1, 0);
  lv_obj_set_style_border_side(footer, LV_BORDER_SIDE_TOP, 0);
  lv_obj_set_style_border_opa(footer, LV_OPA_COVER, 0);

  view.alert = ui_theme::CreateFrame(footer, 4, 6, 354, MENU_H, 8);
  ui_theme::SetFrameLook(
    view.alert, ui_theme::FrameLook{
      ui_theme::Error(), LV_OPA_COVER, lv_color_mix(ui_theme::Error(), ui_theme::Background(), 50), LV_OPA_COVER});
  lv_obj_t * stripe = ui_theme::CreatePlain(view.alert, 10, 8, 8, MENU_H - 16);
  lv_obj_set_style_bg_color(stripe, ui_theme::Error(), 0);
  lv_obj_set_style_bg_opa(stripe, LV_OPA_COVER, 0);
  view.alert_label = ui_theme::CreateLabel(view.alert, ui_theme::FontMid(), ui_theme::Error(), "");
  lv_obj_align(view.alert_label, LV_ALIGN_LEFT_MID, 28, 0);
  lv_obj_add_flag(view.alert, LV_OBJ_FLAG_HIDDEN);

  lv_obj_t * menu = ui_theme::CreateButton(
    footer, 480 - 4 - MENU_W, 6, MENU_W, MENU_H, "MENU", ui_theme::FontMid(), ui_theme::Main());
  lv_obj_add_event_cb(menu, OnMenuClicked, LV_EVENT_CLICKED, nullptr);

  lv_timer_create(OnBlink, BLINK_HALF_MS, nullptr);

  // 最初は、全部「データなし」で出す
  UpdateHome(HomeData{});
}

void UpdateHome(const HomeData & data)
{
  if (!view.created) {
    return;
  }
  const bool force = !view.has_shown;
  for (size_t i = 0; i < MOTOR_VIEW_COUNT; ++i) {
    UpdateChip(i, data.motors[i], force);
  }
  UpdateTags(data, force);
  SetInstrument(view.instrument, data.attitude_valid, data.roll_deg, data.pitch_deg, data.yaw_deg);

  robot_view::Input input;
  input.neck_valid = data.neck_valid;
  input.neck_yaw_rad = data.neck_yaw_rad;
  for (size_t i = 0; i < MOTOR_VIEW_COUNT; ++i) {
    input.states[i] = data.motors[i].state;
  }
  SetModel(view.model, input);

  view.shown = data;
  view.has_shown = true;
}

uint32_t TakeHomeDrawMsMax()
{
  return view.created ? TakeModelDrawMsMax(view.model) : 0;
}
