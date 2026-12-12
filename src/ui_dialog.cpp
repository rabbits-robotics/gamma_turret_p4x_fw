#include "ui_dialog.hpp"

#include <cstdint>
#include <utility>

#include <lvgl.h>

#include "ui_theme.hpp"

namespace
{

constexpr int32_t SCREEN_W = 480;
constexpr int32_t SCREEN_H = 480;
constexpr int32_t FRAME_X = 30;
constexpr int32_t FRAME_W = 420;
constexpr int32_t FRAME_CUT = 14;
constexpr int32_t TITLE_H = 34;
constexpr int32_t TEXT_X = 24;
constexpr int32_t TEXT_TOP = TITLE_H + 18;
constexpr int32_t TEXT_LINE_H = 34;
constexpr int32_t CHANGES_GAP = 14;        // 文と「SAVE CHANGES」の間
constexpr int32_t CHANGES_TITLE_H = 20;
constexpr int32_t CHANGES_LINE_H = 20;
constexpr int32_t BUTTON_GAP = 20;         // 文（または並べた行）とボタンの間
constexpr int32_t BUTTON_W = 170;
constexpr int32_t BUTTON_H = 66;
constexpr int32_t BOTTOM_PAD = 20;
constexpr lv_opa_t DIM_OPA = 170;          // 後ろのページを暗くする濃さ

struct DialogView
{
  lv_obj_t * root = nullptr;
  std::function<void()> on_yes;
  std::function<void()> on_no;
  bool answered = false;
};

DialogView view;

void Answer(bool yes)
{
  if (view.root == nullptr || view.answered) {
    return;
  }
  view.answered = true;
  // 口の中から CloseConfirm や ShowConfirm が呼ばれてもよいように、写してから呼ぶ
  const std::function<void()> callback = yes ? view.on_yes : view.on_no;
  if (callback) {
    callback();
  }
}

void OnYes(lv_event_t *)
{
  Answer(true);
}

void OnNo(lv_event_t *)
{
  Answer(false);
}

}  // namespace

void ShowConfirm(
  const char * title, const char * line1, const char * line2, const char * const * lines, size_t line_count,
  std::function<void()> on_yes, std::function<void()> on_no)
{
  CloseConfirm();
  view.on_yes = std::move(on_yes);
  view.on_no = std::move(on_no);
  view.answered = false;

  // 後ろを暗くして、押した手を受け止める入れ物
  view.root = ui_theme::CreatePlain(lv_layer_top(), 0, 0, SCREEN_W, SCREEN_H);
  lv_obj_set_style_bg_color(view.root, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(view.root, DIM_OPA, 0);
  lv_obj_add_flag(view.root, LV_OBJ_FLAG_CLICKABLE);

  const int32_t changes_h =
    line_count > 0 ? CHANGES_GAP + CHANGES_TITLE_H + static_cast<int32_t>(line_count) * CHANGES_LINE_H : 0;
  const int32_t button_y = TEXT_TOP + 2 * TEXT_LINE_H + changes_h + BUTTON_GAP;
  const int32_t frame_h = button_y + BUTTON_H + BOTTOM_PAD;
  lv_obj_t * frame = ui_theme::CreateFrame(view.root, FRAME_X, (SCREEN_H - frame_h) / 2, FRAME_W, frame_h, FRAME_CUT);
  ui_theme::SetFrameLook(
    frame, ui_theme::FrameLook{ui_theme::Warn(), LV_OPA_COVER, ui_theme::Background(), LV_OPA_COVER});

  // 題の帯。枠の切り欠きに掛からないように、少し内側に置く
  lv_obj_t * band = ui_theme::CreateStripeBand(
    frame, FRAME_CUT, 1, FRAME_W - FRAME_CUT - 1, TITLE_H, title, ui_theme::FontMid());
  lv_obj_align(lv_obj_get_child(band, 0), LV_ALIGN_LEFT_MID, TEXT_X, 0);

  lv_obj_t * text1 = ui_theme::CreateLabel(frame, ui_theme::FontHuge(), ui_theme::Main(), line1);
  lv_obj_set_pos(text1, TEXT_X, TEXT_TOP);
  lv_obj_t * text2 = ui_theme::CreateLabel(frame, ui_theme::FontHuge(), ui_theme::Warn(), line2);
  lv_obj_set_pos(text2, TEXT_X, TEXT_TOP + TEXT_LINE_H);

  if (line_count > 0) {
    int32_t y = TEXT_TOP + 2 * TEXT_LINE_H + CHANGES_GAP;
    lv_obj_t * head = ui_theme::CreateLabel(frame, ui_theme::FontSmall(), ui_theme::Dim(), "SAVE CHANGES");
    lv_obj_set_pos(head, TEXT_X, y);
    y += CHANGES_TITLE_H;
    for (size_t i = 0; i < line_count; ++i) {
      lv_obj_t * line = ui_theme::CreateLabel(
        frame, ui_theme::FontBody(), ui_theme::Warn(), lines[i] != nullptr ? lines[i] : "");
      lv_obj_set_pos(line, TEXT_X, y);
      y += CHANGES_LINE_H;
    }
  }

  lv_obj_t * no = ui_theme::CreateButton(
    frame, TEXT_X, button_y, BUTTON_W, BUTTON_H, "NO", ui_theme::FontLarge(), ui_theme::Main());
  lv_obj_add_event_cb(no, OnNo, LV_EVENT_CLICKED, nullptr);
  lv_obj_t * yes = ui_theme::CreateButton(
    frame, FRAME_W - TEXT_X - BUTTON_W, button_y, BUTTON_W, BUTTON_H, "YES", ui_theme::FontLarge(),
    ui_theme::Warn());
  lv_obj_add_event_cb(yes, OnYes, LV_EVENT_CLICKED, nullptr);
}

void CloseConfirm()
{
  if (view.root == nullptr) {
    return;
  }
  // ボタンの出来事の中から呼ばれることがあるので、消すのは、出来事を抜けたあとにする
  lv_obj_add_flag(view.root, LV_OBJ_FLAG_HIDDEN);
  lv_obj_delete_async(view.root);
  view.root = nullptr;
  view.on_yes = nullptr;
  view.on_no = nullptr;
}
