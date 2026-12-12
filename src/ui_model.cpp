#include "ui_model.hpp"

#include <cmath>

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>

#include "robot_raster.hpp"
#include "ui_colors.hpp"
#include "ui_theme.hpp"

namespace
{

constexpr const char * TAG = "ui_model";

constexpr float REDRAW_NECK_RAD = 0.5f * 3.14159265f / 180.0f;   // これ以上変わったら描き直す
constexpr uint8_t GROUND_ALPHA = 200;
constexpr int32_t LEADER_OUT_PX = 12;      // チップの横から水平に出る長さ
constexpr int32_t MARKER_HALF = 2;         // 部品の印は 5 × 5
constexpr uint8_t LEADER_ALPHA = 180;
constexpr int32_t LABEL_W = 26;
constexpr int32_t LABEL_H = 16;
constexpr size_t BUFFER_ALIGN = 64;        // LVGL の画像のバッファの揃え（CONFIG_LV_DRAW_BUF_ALIGN）

struct ModelData
{
  const ModelLeader * leaders = nullptr;
  size_t leader_count = 0;
  robot_view::Input input;
  robot_view::Scene scene;
  bool built = false;
  uint32_t draw_ms_max = 0;
  uint16_t * pixels = nullptr;        // 絵のバッファ。確保できなければ nullptr
  robot_raster::Canvas canvas = {};
};

ModelData * DataOf(lv_obj_t * obj)
{
  return static_cast<ModelData *>(lv_obj_get_user_data(obj));
}

lv_point_precise_t ToPoint(const robot_view::Point & p)
{
  return lv_point_precise_t{
    static_cast<lv_value_precise_t>(std::lround(p.x)), static_cast<lv_value_precise_t>(std::lround(p.y))};
}

robot_view::Rgba WithAlpha(const ui_colors::Rgb & color, uint8_t alpha)
{
  return robot_view::Rgba{color.r, color.g, color.b, alpha};
}

// チップから部品への引き出し線と、部品の印
void DrawLeaders(const ModelData & data)
{
  for (size_t i = 0; i < data.leader_count; ++i) {
    const ModelLeader & leader = data.leaders[i];
    const size_t index = static_cast<size_t>(leader.motor);
    const ui_colors::Rgb color = ui_theme::StateRgb(data.input.states[index]);
    const robot_view::Point start{static_cast<float>(leader.x), static_cast<float>(leader.y)};
    const robot_view::Point elbow{
      static_cast<float>(leader.x + (leader.to_right ? LEADER_OUT_PX : -LEADER_OUT_PX)), static_cast<float>(leader.y)};
    const robot_view::Point & anchor = data.scene.anchors[index];
    robot_raster::DrawLine(data.canvas, start, elbow, WithAlpha(color, LEADER_ALPHA), false);
    robot_raster::DrawLine(data.canvas, elbow, anchor, WithAlpha(color, LEADER_ALPHA), false);
    const int32_t center_x = static_cast<int32_t>(std::lround(anchor.x));
    const int32_t center_y = static_cast<int32_t>(std::lround(anchor.y));
    robot_raster::FillRect(
      data.canvas, center_x - MARKER_HALF, center_y - MARKER_HALF, center_x + MARKER_HALF, center_y + MARKER_HALF,
      WithAlpha(color, 0xFF));
  }
}

// バッファを描き直す
void Render(const ModelData & data)
{
  robot_raster::Clear(data.canvas, ui_colors::BACKGROUND, ui_colors::GRID, ui_colors::GRID_STEP_PX);
  if (!data.built) {
    return;
  }
  robot_raster::SceneLook look;
  look.ground = WithAlpha(ui_colors::DIM, GROUND_ALPHA);
  look.arrow = WithAlpha(ui_colors::DIM, 0xFF);
  robot_raster::DrawScene(data.canvas, data.scene, look);
  DrawLeaders(data);
}

// 車輪の名札。前は白の地に黒い字、後ろは黒の地に主の色の字
void DrawLabels(lv_layer_t * layer, const robot_view::Scene & scene)
{
  lv_draw_rect_dsc_t box;
  lv_draw_rect_dsc_init(&box);
  box.bg_opa = LV_OPA_COVER;
  box.border_width = 1;
  box.border_opa = LV_OPA_COVER;
  lv_draw_label_dsc_t text;
  lv_draw_label_dsc_init(&text);
  text.font = ui_theme::FontSmall();
  text.align = LV_TEXT_ALIGN_CENTER;
  const int32_t text_h = lv_font_get_line_height(text.font);
  for (const robot_view::Label & label : scene.labels) {
    if (label.text == nullptr) {
      continue;
    }
    const lv_point_precise_t center = ToPoint(label.center);
    lv_area_t area = {
      static_cast<int32_t>(center.x) - LABEL_W / 2, static_cast<int32_t>(center.y) - LABEL_H / 2,
      static_cast<int32_t>(center.x) - LABEL_W / 2 + LABEL_W - 1, static_cast<int32_t>(center.y) - LABEL_H / 2 + LABEL_H - 1};
    box.bg_color = label.front ? ui_theme::White() : lv_color_black();
    box.border_color = ui_theme::StateColor(label.state);
    lv_draw_rect(layer, &box, &area);
    text.text = label.text;
    text.color = label.front ? lv_color_black() : ui_theme::Main();
    lv_area_t text_area = area;
    text_area.y1 = area.y1 + (LABEL_H - text_h) / 2;
    text_area.y2 = text_area.y1 + text_h;
    lv_draw_label(layer, &text, &text_area);
  }
}

// 絵の上に、車輪の名札を描く
void OnDrawEnd(lv_event_t * event)
{
  lv_obj_t * model = static_cast<lv_obj_t *>(lv_event_get_target(event));
  ModelData * data = DataOf(model);
  if (data == nullptr || !data->built || data->pixels == nullptr) {
    return;
  }
  DrawLabels(lv_event_get_layer(event), data->scene);
}

void OnDelete(lv_event_t * event)
{
  lv_obj_t * model = static_cast<lv_obj_t *>(lv_event_get_target(event));
  ModelData * data = DataOf(model);
  if (data != nullptr) {
    heap_caps_free(data->pixels);
    delete data;
  }
  lv_obj_set_user_data(model, nullptr);
}

bool NeedsRebuild(const ModelData & data, const robot_view::Input & input)
{
  if (!data.built || data.input.neck_valid != input.neck_valid) {
    return true;
  }
  if (input.neck_valid && std::fabs(input.neck_yaw_rad - data.input.neck_yaw_rad) >= REDRAW_NECK_RAD) {
    return true;
  }
  for (size_t i = 0; i < MOTOR_VIEW_COUNT; ++i) {
    if (data.input.states[i] != input.states[i]) {
      return true;
    }
  }
  return false;
}

}  // namespace

lv_obj_t * CreateModel(
  lv_obj_t * parent, int32_t x, int32_t y, int32_t w, int32_t h, const ModelLeader * leaders, size_t leader_count)
{
  lv_obj_t * model = lv_canvas_create(parent);
  lv_obj_remove_style_all(model);
  lv_obj_set_pos(model, x, y);
  lv_obj_remove_flag(model, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(model, LV_OBJ_FLAG_CLICKABLE);

  ModelData * data = new ModelData{};
  data->leaders = leaders;
  data->leader_count = leader_count;
  data->scene.polygons.reserve(256);
  data->scene.ground.reserve(160);
  lv_obj_set_user_data(model, data);
  lv_obj_add_event_cb(model, OnDrawEnd, LV_EVENT_DRAW_MAIN_END, nullptr);
  lv_obj_add_event_cb(model, OnDelete, LV_EVENT_DELETE, nullptr);

  // 絵のバッファは大きい（480 × 392 で 376 KB）ので、PSRAM に置く
  const size_t bytes = static_cast<size_t>(w) * static_cast<size_t>(h) * sizeof(uint16_t);
  uint16_t * pixels = static_cast<uint16_t *>(heap_caps_aligned_alloc(BUFFER_ALIGN, bytes, MALLOC_CAP_SPIRAM));
  if (pixels == nullptr) {
    ESP_LOGE(TAG, "no memory for the picture of the model (%u bytes)", static_cast<unsigned>(bytes));
    lv_obj_set_size(model, w, h);
    return model;
  }
  data->canvas = robot_raster::Canvas{pixels, w, h, x, y};
  Render(*data);
  lv_canvas_set_buffer(model, pixels, w, h, LV_COLOR_FORMAT_RGB565);
  // 自前の描画は、1 行が w 個ちょうどで並ぶ前提。LVGL の行の長さが違う設定なら、絵が崩れるので使わない
  const lv_draw_buf_t * draw_buf = lv_canvas_get_draw_buf(model);
  if (draw_buf == nullptr || draw_buf->header.stride != static_cast<uint32_t>(w) * sizeof(uint16_t)) {
    ESP_LOGE(TAG, "the stride of the picture does not match. the model is not drawn");
    data->canvas = robot_raster::Canvas{};
    return model;
  }
  data->pixels = pixels;
  return model;
}

void SetModel(lv_obj_t * model, const robot_view::Input & raw_input)
{
  // 数でない角度は「首の角度なし」に直してから比べる（覚えた値が数でないと、描き直せなくなる）
  const robot_view::Input input = robot_view::Sanitize(raw_input);
  ModelData * data = DataOf(model);
  if (data == nullptr || data->pixels == nullptr || !NeedsRebuild(*data, input)) {
    return;
  }
  const int64_t start_us = esp_timer_get_time();
  data->input = input;
  robot_view::Build(input, data->scene);
  data->built = true;
  Render(*data);
  const uint32_t ms = static_cast<uint32_t>((esp_timer_get_time() - start_us + 500) / 1000);
  if (ms > data->draw_ms_max) {
    data->draw_ms_max = ms;
  }
  lv_obj_invalidate(model);
}

uint32_t TakeModelDrawMsMax(lv_obj_t * model)
{
  ModelData * data = DataOf(model);
  if (data == nullptr) {
    return 0;
  }
  const uint32_t value = data->draw_ms_max;
  data->draw_ms_max = 0;
  return value;
}
