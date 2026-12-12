#include "ui_theme.hpp"

#include <cstring>

namespace ui_theme
{

namespace
{

constexpr int32_t GRID_STEP = ui_colors::GRID_STEP_PX;
constexpr int32_t TAG_CUT = 6;
constexpr int32_t STRIPE_STEP = 14;        // 縞の間隔
constexpr int32_t STRIPE_LINE_W = 5;
constexpr lv_opa_t STRIPE_FILL_OPA = 40;
constexpr lv_opa_t STRIPE_LINE_OPA = 150;
constexpr int32_t STRIPE_TEXT_PAD = 10;
constexpr int32_t BUTTON_CUT = 8;
constexpr lv_opa_t BACKING_OPA = 217;      // 枠の地（背景の色）。後ろのモデルを少し透かす
constexpr lv_opa_t TINT_OPA = 36;          // 点灯している札の、色の薄い重ね
constexpr lv_opa_t PRESSED_OPA = 90;

// 枠が持つ値。部品と一緒に消える
struct FrameData
{
  int32_t cut;
  FrameLook look;
  FrameLook released;   // ボタンの、押していないときの見た目
};

FrameData * DataOf(lv_obj_t * obj)
{
  return static_cast<FrameData *>(lv_obj_get_user_data(obj));
}

void OnScreenDraw(lv_event_t * event)
{
  lv_obj_t * screen = static_cast<lv_obj_t *>(lv_event_get_target(event));
  lv_layer_t * layer = lv_event_get_layer(event);
  lv_area_t area;
  lv_obj_get_coords(screen, &area);
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  // 重ねずに、決まった色で引く（モデルの絵の中の格子と、同じ色になるように）
  line.color = ToColor(ui_colors::GRID);
  line.opa = LV_OPA_COVER;
  line.width = 1;
  // 描き直す範囲に掛かる線だけを描く
  const lv_area_t & clip = layer->_clip_area;
  for (int32_t x = area.x1 + GRID_STEP; x < area.x2; x += GRID_STEP) {
    if (x < clip.x1 || x > clip.x2) {
      continue;
    }
    line.p1.x = x;
    line.p1.y = clip.y1;
    line.p2.x = x;
    line.p2.y = clip.y2;
    lv_draw_line(layer, &line);
  }
  for (int32_t y = area.y1 + GRID_STEP; y < area.y2; y += GRID_STEP) {
    if (y < clip.y1 || y > clip.y2) {
      continue;
    }
    line.p1.x = clip.x1;
    line.p1.y = y;
    line.p2.x = clip.x2;
    line.p2.y = y;
    lv_draw_line(layer, &line);
  }
}

void OnFrameDraw(lv_event_t * event)
{
  lv_obj_t * frame = static_cast<lv_obj_t *>(lv_event_get_target(event));
  const FrameData * data = DataOf(frame);
  if (data == nullptr) {
    return;
  }
  lv_area_t area;
  lv_obj_get_coords(frame, &area);
  DrawCutFrame(lv_event_get_layer(event), area, data->cut, data->look);
}

void OnFrameDelete(lv_event_t * event)
{
  lv_obj_t * frame = static_cast<lv_obj_t *>(lv_event_get_target(event));
  delete DataOf(frame);
  lv_obj_set_user_data(frame, nullptr);
}

void OnButtonPressed(lv_event_t * event)
{
  lv_obj_t * button = static_cast<lv_obj_t *>(lv_event_get_target(event));
  FrameData * data = DataOf(button);
  if (data == nullptr) {
    return;
  }
  data->look = data->released;
  data->look.fill = data->released.line;
  data->look.fill_opa = PRESSED_OPA;
  lv_obj_invalidate(button);
}

void OnButtonReleased(lv_event_t * event)
{
  lv_obj_t * button = static_cast<lv_obj_t *>(lv_event_get_target(event));
  FrameData * data = DataOf(button);
  if (data == nullptr) {
    return;
  }
  data->look = data->released;
  lv_obj_invalidate(button);
}

void FillRect(lv_layer_t * layer, lv_draw_rect_dsc_t & dsc, int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
  if (x2 < x1 || y2 < y1) {
    return;
  }
  lv_area_t area = {x1, y1, x2, y2};
  lv_draw_rect(layer, &dsc, &area);
}

// 警告の色の斜めの縞。帯の高さぶん右へ傾けた線を、決まった間隔で引く
void OnStripeDraw(lv_event_t * event)
{
  lv_obj_t * band = static_cast<lv_obj_t *>(lv_event_get_target(event));
  lv_layer_t * layer = lv_event_get_layer(event);
  lv_area_t area;
  lv_obj_get_coords(band, &area);
  lv_area_t saved_clip;
  if (!NarrowClip(layer, area, saved_clip)) {
    return;
  }
  lv_draw_rect_dsc_t rect;
  lv_draw_rect_dsc_init(&rect);
  rect.bg_color = Warn();
  rect.bg_opa = STRIPE_FILL_OPA;
  lv_draw_rect(layer, &rect, &area);
  const int32_t height = area.y2 - area.y1 + 1;
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.color = Warn();
  line.opa = STRIPE_LINE_OPA;
  line.width = STRIPE_LINE_W;
  for (int32_t x = area.x1 - height; x <= area.x2; x += STRIPE_STEP) {
    line.p1.x = x;
    line.p1.y = area.y2;
    line.p2.x = x + height;
    line.p2.y = area.y1;
    lv_draw_line(layer, &line);
  }
  layer->_clip_area = saved_clip;
}

}  // namespace

lv_color_t ToColor(const ui_colors::Rgb & rgb)
{
  return lv_color_make(rgb.r, rgb.g, rgb.b);
}

lv_color_t Background() {return ToColor(ui_colors::BACKGROUND);}
lv_color_t Main() {return ToColor(ui_colors::MAIN);}
lv_color_t Dim() {return ToColor(ui_colors::DIM);}
lv_color_t Warn() {return ToColor(ui_colors::WARN);}
lv_color_t Error() {return ToColor(ui_colors::ERROR_COLOR);}
lv_color_t White() {return ToColor(ui_colors::WHITE);}

ui_colors::Rgb StateRgb(PartState state)
{
  switch (state) {
    case PartState::OK:
      return ui_colors::MAIN;
    case PartState::WARN:
      return ui_colors::WARN;
    case PartState::ERROR:
      return ui_colors::ERROR_COLOR;
    case PartState::NONE:
    default:
      return ui_colors::DIM;
  }
}

lv_color_t StateColor(PartState state)
{
  return ToColor(StateRgb(state));
}

const lv_font_t * FontTiny() {return &lv_font_montserrat_10;}
const lv_font_t * FontSmall() {return &lv_font_montserrat_12;}
const lv_font_t * FontBody() {return &lv_font_montserrat_14;}
const lv_font_t * FontMid() {return &lv_font_montserrat_16;}
const lv_font_t * FontLarge() {return &lv_font_montserrat_20;}
const lv_font_t * FontHuge() {return &lv_font_montserrat_26;}

void SetupScreen(lv_obj_t * screen)
{
  lv_obj_remove_style_all(screen);
  lv_obj_set_style_bg_color(screen, Background(), 0);
  lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
  lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(screen, OnScreenDraw, LV_EVENT_DRAW_MAIN, nullptr);
}

lv_obj_t * CreatePlain(lv_obj_t * parent, int32_t x, int32_t y, int32_t w, int32_t h)
{
  lv_obj_t * obj = lv_obj_create(parent);
  lv_obj_remove_style_all(obj);
  lv_obj_set_pos(obj, x, y);
  lv_obj_set_size(obj, w, h);
  lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
  return obj;
}

lv_obj_t * CreateLabel(lv_obj_t * parent, const lv_font_t * font, lv_color_t color, const char * text)
{
  lv_obj_t * label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, color, 0);
  lv_label_set_text(label, text);
  return label;
}

bool NarrowClip(lv_layer_t * layer, const lv_area_t & area, lv_area_t & saved)
{
  saved = layer->_clip_area;
  lv_area_t narrowed;
  narrowed.x1 = saved.x1 > area.x1 ? saved.x1 : area.x1;
  narrowed.y1 = saved.y1 > area.y1 ? saved.y1 : area.y1;
  narrowed.x2 = saved.x2 < area.x2 ? saved.x2 : area.x2;
  narrowed.y2 = saved.y2 < area.y2 ? saved.y2 : area.y2;
  if (narrowed.x1 > narrowed.x2 || narrowed.y1 > narrowed.y2) {
    return false;
  }
  layer->_clip_area = narrowed;
  return true;
}

void DrawCutFrame(lv_layer_t * layer, const lv_area_t & area, int32_t cut, const FrameLook & look)
{
  const int32_t x1 = area.x1;
  const int32_t y1 = area.y1;
  const int32_t x2 = area.x2;
  const int32_t y2 = area.y2;

  // 地。四角 3 つと、切った角の三角 2 つ
  if (look.fill_opa > LV_OPA_MIN) {
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = look.fill;
    rect.bg_opa = look.fill_opa;
    FillRect(layer, rect, x1 + cut, y1, x2, y1 + cut - 1);
    FillRect(layer, rect, x1, y1 + cut, x2, y2 - cut);
    FillRect(layer, rect, x1, y2 - cut + 1, x2 - cut, y2);
    if (cut > 1) {
      lv_draw_triangle_dsc_t triangle;
      lv_draw_triangle_dsc_init(&triangle);
      triangle.color = look.fill;
      triangle.opa = look.fill_opa;
      triangle.p[0] = {x1 + cut, y1};
      triangle.p[1] = {x1 + cut, y1 + cut};
      triangle.p[2] = {x1, y1 + cut};
      lv_draw_triangle(layer, &triangle);
      triangle.p[0] = {x2 - cut, y2};
      triangle.p[1] = {x2 - cut, y2 - cut};
      triangle.p[2] = {x2, y2 - cut};
      lv_draw_triangle(layer, &triangle);
    }
  }

  // 線
  if (look.line_opa > LV_OPA_MIN) {
    const lv_point_precise_t points[6] = {
      {x1 + cut, y1}, {x2, y1}, {x2, y2 - cut}, {x2 - cut, y2}, {x1, y2}, {x1, y1 + cut}};
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = look.line;
    line.opa = look.line_opa;
    line.width = 1;
    for (int i = 0; i < 6; ++i) {
      line.p1 = points[i];
      line.p2 = points[(i + 1) % 6];
      lv_draw_line(layer, &line);
    }
  }
}

lv_obj_t * CreateFrame(lv_obj_t * parent, int32_t x, int32_t y, int32_t w, int32_t h, int32_t cut)
{
  lv_obj_t * frame = CreatePlain(parent, x, y, w, h);
  FrameData * data = new FrameData{};
  data->cut = cut;
  data->look = FrameLook{Main(), LV_OPA_COVER, Background(), BACKING_OPA};
  data->released = data->look;
  lv_obj_set_user_data(frame, data);
  lv_obj_add_event_cb(frame, OnFrameDraw, LV_EVENT_DRAW_MAIN, nullptr);
  lv_obj_add_event_cb(frame, OnFrameDelete, LV_EVENT_DELETE, nullptr);
  return frame;
}

void SetFrameLook(lv_obj_t * frame, const FrameLook & look)
{
  FrameData * data = DataOf(frame);
  if (data == nullptr) {
    return;
  }
  // 同じ見た目なら、描き直さない
  const FrameLook & now = data->released;
  if (lv_color_eq(now.line, look.line) && now.line_opa == look.line_opa && lv_color_eq(now.fill, look.fill) &&
    now.fill_opa == look.fill_opa)
  {
    return;
  }
  data->look = look;
  data->released = look;
  lv_obj_invalidate(frame);
}

lv_obj_t * CreateTag(lv_obj_t * parent, int32_t x, int32_t y, int32_t w, int32_t h, const lv_font_t * font)
{
  lv_obj_t * tag = CreateFrame(parent, x, y, w, h, TAG_CUT);
  lv_obj_t * label = CreateLabel(tag, font, Dim(), "");
  lv_obj_center(label);
  return tag;
}

void SetTag(lv_obj_t * tag, const char * text, TagLook look)
{
  lv_color_t color = Dim();
  lv_opa_t tint = LV_OPA_TRANSP;
  switch (look) {
    case TagLook::ON:
      color = Main();
      tint = TINT_OPA;
      break;
    case TagLook::WARN:
      color = Warn();
      tint = TINT_OPA;
      break;
    case TagLook::ERROR:
      color = Error();
      tint = TINT_OPA;
      break;
    case TagLook::OFF:
    default:
      break;
  }
  // 地は、背景の色に、札の色を薄く混ぜた色
  SetFrameLook(tag, FrameLook{color, LV_OPA_COVER, lv_color_mix(color, Background(), tint), BACKING_OPA});
  lv_obj_t * label = lv_obj_get_child(tag, 0);
  if (label != nullptr) {
    lv_obj_set_style_text_color(label, color, 0);
    SetLabelText(label, text);
  }
}

lv_obj_t * CreateButton(
  lv_obj_t * parent, int32_t x, int32_t y, int32_t w, int32_t h, const char * text, const lv_font_t * font,
  lv_color_t color)
{
  lv_obj_t * button = CreateFrame(parent, x, y, w, h, BUTTON_CUT);
  FrameData * data = DataOf(button);
  data->look = FrameLook{color, LV_OPA_COVER, lv_color_mix(color, Background(), TINT_OPA), LV_OPA_COVER};
  data->released = data->look;
  lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(button, OnButtonPressed, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(button, OnButtonReleased, LV_EVENT_RELEASED, nullptr);
  lv_obj_add_event_cb(button, OnButtonReleased, LV_EVENT_PRESS_LOST, nullptr);
  lv_obj_t * label = CreateLabel(button, font, color, text);
  lv_obj_center(label);
  return button;
}

lv_obj_t * CreateStripeBand(
  lv_obj_t * parent, int32_t x, int32_t y, int32_t w, int32_t h, const char * text, const lv_font_t * font)
{
  lv_obj_t * band = CreatePlain(parent, x, y, w, h);
  lv_obj_add_event_cb(band, OnStripeDraw, LV_EVENT_DRAW_MAIN, nullptr);
  // 文字は、縞に埋もれないように、地の色の札の上に置く
  lv_obj_t * label = CreateLabel(band, font, Warn(), text);
  lv_obj_set_style_bg_color(label, Background(), 0);
  lv_obj_set_style_bg_opa(label, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(label, STRIPE_TEXT_PAD, 0);
  lv_obj_center(label);
  return band;
}

void SetLabelText(lv_obj_t * label, const char * text)
{
  if (label == nullptr || text == nullptr) {
    return;
  }
  const char * shown = lv_label_get_text(label);
  if (shown != nullptr && strcmp(shown, text) == 0) {
    return;
  }
  lv_label_set_text(label, text);
}

}  // namespace ui_theme
