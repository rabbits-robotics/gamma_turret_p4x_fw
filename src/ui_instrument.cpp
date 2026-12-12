#include "ui_instrument.hpp"

#include <cmath>
#include <cstdio>

#include "ui_theme.hpp"

namespace
{

constexpr float PI = 3.14159265f;
constexpr float REDRAW_DEG = 0.2f;        // これ以上変わったら描き直す
constexpr int32_t FRAME_CUT = 8;
constexpr int32_t TAPE_H = 20;            // 上の Yaw のテープの高さ
constexpr float TAPE_PX_PER_DEG = 2.2f;   // 10° = 22 px
constexpr int32_t TAPE_TICK_H = 5;
constexpr int32_t TAPE_BOX_W = 36;
constexpr int32_t TAPE_BOX_H = 16;
constexpr float PITCH_PX_PER_DEG = 4.0f;
constexpr lv_opa_t GROUND_OPA = 41;       // 主の色の 16 %
constexpr float DASH_ON_PX = 3.0f;
constexpr float DASH_OFF_PX = 3.0f;

struct InstrumentData
{
  bool valid = false;
  float roll_deg = 0.0f;
  float pitch_deg = 0.0f;
  float yaw_deg = 0.0f;
  bool drawn = false;
};

InstrumentData * DataOf(lv_obj_t * obj)
{
  return static_cast<InstrumentData *>(lv_obj_get_user_data(obj));
}

struct Vec2
{
  float x;
  float y;
};

lv_point_precise_t ToPoint(const Vec2 & v)
{
  return lv_point_precise_t{
    static_cast<lv_value_precise_t>(std::lround(v.x)), static_cast<lv_value_precise_t>(std::lround(v.y))};
}

void DrawSegment(lv_layer_t * layer, lv_draw_line_dsc_t & dsc, const Vec2 & a, const Vec2 & b, bool dashed)
{
  if (!dashed) {
    dsc.p1 = ToPoint(a);
    dsc.p2 = ToPoint(b);
    lv_draw_line(layer, &dsc);
    return;
  }
  const float dx = b.x - a.x;
  const float dy = b.y - a.y;
  const float length = std::sqrt(dx * dx + dy * dy);
  if (length < 0.5f) {
    return;
  }
  for (float t = 0.0f; t < length; t += DASH_ON_PX + DASH_OFF_PX) {
    const float end = t + DASH_ON_PX < length ? t + DASH_ON_PX : length;
    dsc.p1 = ToPoint(Vec2{a.x + dx * t / length, a.y + dy * t / length});
    dsc.p2 = ToPoint(Vec2{a.x + dx * end / length, a.y + dy * end / length});
    lv_draw_line(layer, &dsc);
  }
}

void DrawText(
  lv_layer_t * layer, const char * text, const lv_font_t * font, lv_color_t color, int32_t center_x, int32_t top_y,
  int32_t width)
{
  lv_draw_label_dsc_t dsc;
  lv_draw_label_dsc_init(&dsc);
  dsc.text = text;
  dsc.text_local = 1;   // text は、この関数を出ると消える。LVGL に写しを持たせる
  dsc.font = font;
  dsc.color = color;
  dsc.align = LV_TEXT_ALIGN_CENTER;
  lv_area_t area = {center_x - width / 2, top_y, center_x + width / 2, top_y + lv_font_get_line_height(font)};
  lv_draw_label(layer, &dsc, &area);
}

// 0 以上 360 未満にする
float WrapDeg(float deg)
{
  float wrapped = std::fmod(deg, 360.0f);
  if (wrapped < 0.0f) {
    wrapped += 360.0f;
  }
  return wrapped;
}

// Yaw のテープ。右へ回ると数字が増える（方位計の流儀）ので、360 − Yaw を出す
void DrawTape(lv_layer_t * layer, const lv_area_t & area, float yaw_deg)
{
  const float heading = WrapDeg(360.0f - yaw_deg);
  const int32_t center_x = (area.x1 + area.x2) / 2;
  const int32_t bottom = area.y1 + TAPE_H;

  const lv_area_t tape_area = {area.x1 + 2, area.y1 + 1, area.x2 - 2, bottom};
  lv_area_t saved_clip;
  if (!ui_theme::NarrowClip(layer, tape_area, saved_clip)) {
    return;
  }

  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.color = ui_theme::Main();
  line.width = 1;
  const float half_span_deg = static_cast<float>(area.x2 - area.x1) / 2.0f / TAPE_PX_PER_DEG + 10.0f;
  const int first = static_cast<int>(std::floor((heading - half_span_deg) / 10.0f)) * 10;
  const int last = static_cast<int>(std::ceil((heading + half_span_deg) / 10.0f)) * 10;
  for (int deg = first; deg <= last; deg += 10) {
    const float x = static_cast<float>(center_x) + (static_cast<float>(deg) - heading) * TAPE_PX_PER_DEG;
    const bool major = ((deg % 30) + 30) % 30 == 0;
    line.opa = major ? LV_OPA_COVER : LV_OPA_60;
    DrawSegment(
      layer, line, Vec2{x, static_cast<float>(bottom - (major ? TAPE_TICK_H + 2 : TAPE_TICK_H))},
      Vec2{x, static_cast<float>(bottom)}, false);
    // 30° ごとに数字。真ん中の箱に隠れるものは出さない
    if (major && std::fabs(x - static_cast<float>(center_x)) > static_cast<float>(TAPE_BOX_W) / 2.0f + 10.0f) {
      char text[8];
      snprintf(text, sizeof(text), "%03d", ((deg % 360) + 360) % 360);
      DrawText(layer, text, ui_theme::FontTiny(), ui_theme::Main(), static_cast<int32_t>(std::lround(x)), area.y1 + 2, 30);
    }
  }

  // 真ん中に、今の値の箱と、三角の印
  lv_draw_rect_dsc_t box;
  lv_draw_rect_dsc_init(&box);
  box.bg_color = ui_theme::Background();
  box.bg_opa = LV_OPA_COVER;
  box.border_color = ui_theme::Main();
  box.border_width = 1;
  box.border_opa = LV_OPA_COVER;
  lv_area_t box_area = {center_x - TAPE_BOX_W / 2, area.y1 + 1, center_x + TAPE_BOX_W / 2 - 1, area.y1 + TAPE_BOX_H};
  lv_draw_rect(layer, &box, &box_area);
  char text[8];
  snprintf(text, sizeof(text), "%03d", static_cast<int>(std::lround(heading)) % 360);
  DrawText(layer, text, ui_theme::FontSmall(), ui_theme::White(), center_x, area.y1 + 2, TAPE_BOX_W);

  layer->_clip_area = saved_clip;

  lv_draw_triangle_dsc_t marker;
  lv_draw_triangle_dsc_init(&marker);
  marker.color = ui_theme::Main();
  marker.opa = LV_OPA_COVER;
  marker.p[0] = {center_x - 4, area.y1 + TAPE_BOX_H + 1};
  marker.p[1] = {center_x + 4, area.y1 + TAPE_BOX_H + 1};
  marker.p[2] = {center_x, area.y1 + TAPE_BOX_H + 5};
  lv_draw_triangle(layer, &marker);

  // テープと水平儀の間の線
  line.color = ui_theme::Dim();
  line.opa = LV_OPA_COVER;
  DrawSegment(
    layer, line, Vec2{static_cast<float>(area.x1), static_cast<float>(bottom)},
    Vec2{static_cast<float>(area.x2), static_cast<float>(bottom)}, false);
}

// 四角を、半平面 (p − origin)·normal >= 0 で切り取った多角形を返す。戻り値は点の数（最大 5）
int ClipRect(const lv_area_t & rect, const Vec2 & origin, const Vec2 & normal, Vec2 * out)
{
  const Vec2 corners[4] = {
    {static_cast<float>(rect.x1), static_cast<float>(rect.y1)}, {static_cast<float>(rect.x2), static_cast<float>(rect.y1)},
    {static_cast<float>(rect.x2), static_cast<float>(rect.y2)}, {static_cast<float>(rect.x1), static_cast<float>(rect.y2)}};
  int count = 0;
  for (int i = 0; i < 4; ++i) {
    const Vec2 & a = corners[i];
    const Vec2 & b = corners[(i + 1) % 4];
    const float da = (a.x - origin.x) * normal.x + (a.y - origin.y) * normal.y;
    const float db = (b.x - origin.x) * normal.x + (b.y - origin.y) * normal.y;
    if (da >= 0.0f) {
      out[count++] = a;
    }
    if ((da >= 0.0f) != (db >= 0.0f)) {
      const float t = da / (da - db);
      out[count++] = Vec2{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
    }
  }
  return count;
}

void DrawHorizon(lv_layer_t * layer, const lv_area_t & area, float roll_deg, float pitch_deg)
{
  const lv_area_t window = {area.x1 + 1, area.y1 + TAPE_H + 1, area.x2 - 1, area.y2 - 1};
  lv_area_t saved_clip;
  if (!ui_theme::NarrowClip(layer, window, saved_clip)) {
    return;
  }
  const float center_x = static_cast<float>(window.x1 + window.x2) / 2.0f;
  const float center_y = static_cast<float>(window.y1 + window.y2) / 2.0f;

  // 右が下がる（Roll が正）と、水平線は画面の上で左回りに傾く。along は水平線の向き、down は地面の側の向き
  const float roll = roll_deg * PI / 180.0f;
  const Vec2 along{std::cos(roll), -std::sin(roll)};
  const Vec2 down{std::sin(roll), std::cos(roll)};
  // 前が下がる（Pitch が正）と、水平線は上へ動く
  const Vec2 horizon{
    center_x - down.x * pitch_deg * PITCH_PX_PER_DEG, center_y - down.y * pitch_deg * PITCH_PX_PER_DEG};

  // 地面の側を薄く塗る
  Vec2 ground[5];
  const int ground_count = ClipRect(window, horizon, down, ground);
  if (ground_count >= 3) {
    lv_draw_triangle_dsc_t triangle;
    lv_draw_triangle_dsc_init(&triangle);
    triangle.color = ui_theme::Main();
    triangle.opa = GROUND_OPA;
    triangle.p[0] = ToPoint(ground[0]);
    for (int k = 1; k + 1 < ground_count; ++k) {
      triangle.p[1] = ToPoint(ground[k]);
      triangle.p[2] = ToPoint(ground[k + 1]);
      lv_draw_triangle(layer, &triangle);
    }
  }

  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.color = ui_theme::Main();
  line.width = 1;
  line.opa = LV_OPA_COVER;
  const float reach = static_cast<float>(window.x2 - window.x1);
  DrawSegment(
    layer, line, Vec2{horizon.x - along.x * reach, horizon.y - along.y * reach},
    Vec2{horizon.x + along.x * reach, horizon.y + along.y * reach}, false);

  // ±5° と ±10° の目盛り。下向きの側は破線
  line.opa = LV_OPA_70;
  constexpr int LADDER_DEG[4] = {-10, -5, 5, 10};
  for (int deg : LADDER_DEG) {
    const float half = (deg == 10 || deg == -10) ? 16.0f : 10.0f;
    const float offset = -static_cast<float>(deg) * PITCH_PX_PER_DEG;   // 上向きの目盛りは、空の側
    const Vec2 middle{horizon.x + down.x * offset, horizon.y + down.y * offset};
    DrawSegment(
      layer, line, Vec2{middle.x - along.x * half, middle.y - along.y * half},
      Vec2{middle.x + along.x * half, middle.y + along.y * half}, deg < 0);
  }

  // 機体の印（動かない）
  line.color = ui_theme::White();
  line.opa = LV_OPA_COVER;
  line.width = 2;
  DrawSegment(layer, line, Vec2{center_x - 30.0f, center_y}, Vec2{center_x - 10.0f, center_y}, false);
  DrawSegment(layer, line, Vec2{center_x + 10.0f, center_y}, Vec2{center_x + 30.0f, center_y}, false);
  lv_draw_rect_dsc_t dot;
  lv_draw_rect_dsc_init(&dot);
  dot.bg_color = ui_theme::White();
  dot.bg_opa = LV_OPA_COVER;
  lv_area_t dot_area = {
    static_cast<int32_t>(center_x) - 1, static_cast<int32_t>(center_y) - 1, static_cast<int32_t>(center_x) + 1,
    static_cast<int32_t>(center_y) + 1};
  lv_draw_rect(layer, &dot, &dot_area);

  layer->_clip_area = saved_clip;
}

void OnDraw(lv_event_t * event)
{
  lv_obj_t * instrument = static_cast<lv_obj_t *>(lv_event_get_target(event));
  InstrumentData * data = DataOf(instrument);
  if (data == nullptr) {
    return;
  }
  lv_layer_t * layer = lv_event_get_layer(event);
  lv_area_t area;
  lv_obj_get_coords(instrument, &area);

  // 地を塗ってから中身を描き、最後に枠の線を描く
  ui_theme::DrawCutFrame(
    layer, area, FRAME_CUT, ui_theme::FrameLook{ui_theme::Main(), LV_OPA_TRANSP, ui_theme::Background(), LV_OPA_COVER});
  if (data->valid) {
    DrawHorizon(layer, area, data->roll_deg, data->pitch_deg);
    DrawTape(layer, area, data->yaw_deg);
  } else {
    const lv_font_t * font = ui_theme::FontMid();
    DrawText(
      layer, "NO DATA", font, ui_theme::Dim(), (area.x1 + area.x2) / 2,
      (area.y1 + area.y2 - lv_font_get_line_height(font)) / 2, area.x2 - area.x1);
  }
  ui_theme::DrawCutFrame(
    layer, area, FRAME_CUT,
    ui_theme::FrameLook{data->valid ? ui_theme::Main() : ui_theme::Dim(), LV_OPA_COVER, ui_theme::Background(), LV_OPA_TRANSP});
  data->drawn = true;
}

void OnDelete(lv_event_t * event)
{
  lv_obj_t * instrument = static_cast<lv_obj_t *>(lv_event_get_target(event));
  delete DataOf(instrument);
  lv_obj_set_user_data(instrument, nullptr);
}

}  // namespace

lv_obj_t * CreateInstrument(lv_obj_t * parent, int32_t x, int32_t y, int32_t w, int32_t h)
{
  lv_obj_t * instrument = ui_theme::CreatePlain(parent, x, y, w, h);
  lv_obj_set_user_data(instrument, new InstrumentData{});
  lv_obj_add_event_cb(instrument, OnDraw, LV_EVENT_DRAW_MAIN, nullptr);
  lv_obj_add_event_cb(instrument, OnDelete, LV_EVENT_DELETE, nullptr);
  return instrument;
}

void SetInstrument(lv_obj_t * instrument, bool valid, float roll_deg, float pitch_deg, float yaw_deg)
{
  InstrumentData * data = DataOf(instrument);
  if (data == nullptr) {
    return;
  }
  const bool changed =
    !data->drawn || data->valid != valid ||
    (valid && (std::fabs(roll_deg - data->roll_deg) >= REDRAW_DEG || std::fabs(pitch_deg - data->pitch_deg) >= REDRAW_DEG ||
    std::fabs(yaw_deg - data->yaw_deg) >= REDRAW_DEG));
  if (!changed) {
    return;
  }
  data->valid = valid;
  data->roll_deg = roll_deg;
  data->pitch_deg = pitch_deg;
  data->yaw_deg = yaw_deg;
  lv_obj_invalidate(instrument);
}
