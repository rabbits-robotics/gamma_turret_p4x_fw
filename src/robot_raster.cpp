#include "robot_raster.hpp"

#include <algorithm>
#include <cmath>

namespace robot_raster
{

namespace
{

// 描く色を、RGB565 の成分に分けたもの
struct Ink
{
  uint16_t packed;
  uint32_t r5;
  uint32_t g6;
  uint32_t b5;
  uint32_t alpha;   // 0〜255
};

Ink ToInk(const robot_view::Rgba & color)
{
  Ink ink;
  ink.r5 = color.r >> 3;
  ink.g6 = color.g >> 2;
  ink.b5 = color.b >> 3;
  ink.packed = static_cast<uint16_t>((ink.r5 << 11) | (ink.g6 << 5) | ink.b5);
  ink.alpha = color.a;
  return ink;
}

bool Usable(const Canvas & canvas)
{
  return canvas.pixels != nullptr && canvas.width > 0 && canvas.height > 0;
}

bool Finite(const robot_view::Point & p)
{
  return std::isfinite(p.x) && std::isfinite(p.y);
}

// 下の色に、ink を alpha（0〜255）の割合で重ねる
inline void Blend(uint16_t & pixel, const Ink & ink, uint32_t alpha)
{
  if (alpha >= 255) {
    pixel = ink.packed;
    return;
  }
  if (alpha == 0) {
    return;
  }
  const uint32_t under = pixel;
  const uint32_t rest = 255 - alpha;
  const uint32_t r = ((under >> 11) * rest + ink.r5 * alpha + 127) / 255;
  const uint32_t g = (((under >> 5) & 0x3F) * rest + ink.g6 * alpha + 127) / 255;
  const uint32_t b = ((under & 0x1F) * rest + ink.b5 * alpha + 127) / 255;
  pixel = static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

// バッファの中の位置で、1 行のうちの x1〜x2（両端を含む。範囲の中であること）を塗る
void FillSpan(const Canvas & canvas, int32_t y, int32_t x1, int32_t x2, const Ink & ink)
{
  uint16_t * row = canvas.pixels + static_cast<ptrdiff_t>(y) * canvas.width;
  if (ink.alpha >= 255) {
    std::fill(row + x1, row + x2 + 1, ink.packed);
    return;
  }
  for (int32_t x = x1; x <= x2; ++x) {
    Blend(row[x], ink, ink.alpha);
  }
}

// 画面の上の位置の画素に重ねる。バッファの外なら、何もしない
inline void Plot(const Canvas & canvas, int32_t x, int32_t y, const Ink & ink, uint32_t alpha)
{
  const int32_t local_x = x - canvas.origin_x;
  const int32_t local_y = y - canvas.origin_y;
  if (local_x < 0 || local_x >= canvas.width || local_y < 0 || local_y >= canvas.height) {
    return;
  }
  Blend(canvas.pixels[static_cast<ptrdiff_t>(local_y) * canvas.width + local_x], ink, alpha);
}

}  // namespace

uint16_t ToRgb565(const ui_colors::Rgb & color)
{
  return static_cast<uint16_t>(((color.r >> 3) << 11) | ((color.g >> 2) << 5) | (color.b >> 3));
}

void Clear(const Canvas & canvas, const ui_colors::Rgb & background, const ui_colors::Rgb & grid, int32_t grid_step)
{
  if (!Usable(canvas)) {
    return;
  }
  const size_t count = static_cast<size_t>(canvas.width) * static_cast<size_t>(canvas.height);
  std::fill(canvas.pixels, canvas.pixels + count, ToRgb565(background));
  if (grid_step <= 0) {
    return;
  }
  const uint16_t line = ToRgb565(grid);
  for (int32_t x = 0; x < canvas.width; ++x) {
    const int32_t screen_x = canvas.origin_x + x;
    if (screen_x <= 0 || screen_x % grid_step != 0) {
      continue;
    }
    for (int32_t y = 0; y < canvas.height; ++y) {
      canvas.pixels[static_cast<ptrdiff_t>(y) * canvas.width + x] = line;
    }
  }
  for (int32_t y = 0; y < canvas.height; ++y) {
    const int32_t screen_y = canvas.origin_y + y;
    if (screen_y <= 0 || screen_y % grid_step != 0) {
      continue;
    }
    uint16_t * row = canvas.pixels + static_cast<ptrdiff_t>(y) * canvas.width;
    std::fill(row, row + canvas.width, line);
  }
}

void FillPolygon(const Canvas & canvas, const robot_view::Point * pts, int count, const robot_view::Rgba & color)
{
  if (!Usable(canvas) || pts == nullptr || count < 3 || color.a == 0) {
    return;
  }
  float min_y = pts[0].y;
  float max_y = pts[0].y;
  for (int i = 0; i < count; ++i) {
    if (!Finite(pts[i])) {
      return;
    }
    min_y = std::min(min_y, pts[i].y);
    max_y = std::max(max_y, pts[i].y);
  }
  // 範囲をバッファに切ってから、整数にする（大きすぎる値を整数にしない）
  const float top = static_cast<float>(canvas.origin_y);
  const float bottom = static_cast<float>(canvas.origin_y + canvas.height - 1);
  const float left = static_cast<float>(canvas.origin_x);
  const float right = static_cast<float>(canvas.origin_x + canvas.width - 1);
  if (max_y < top || min_y > bottom) {
    return;
  }
  const int32_t y_start = static_cast<int32_t>(std::ceil(std::max(min_y, top)));
  const int32_t y_end = static_cast<int32_t>(std::floor(std::min(max_y, bottom)));
  const Ink ink = ToInk(color);

  for (int32_t y = y_start; y <= y_end; ++y) {
    // 凸なので、この行を横切る辺の、いちばん左といちばん右の間を塗る
    const float line_y = static_cast<float>(y);
    float x_left = 0.0f;
    float x_right = 0.0f;
    bool found = false;
    for (int i = 0; i < count; ++i) {
      const robot_view::Point & p = pts[i];
      const robot_view::Point & q = pts[(i + 1) % count];
      if (p.y == q.y || line_y < std::min(p.y, q.y) || line_y > std::max(p.y, q.y)) {
        continue;
      }
      // 端の点では、その点の値をそのまま使う（割り算の誤差で、端の画素が欠けないように）
      float x;
      if (line_y == p.y) {
        x = p.x;
      } else if (line_y == q.y) {
        x = q.x;
      } else {
        x = p.x + (line_y - p.y) * (q.x - p.x) / (q.y - p.y);
      }
      if (!found) {
        x_left = x;
        x_right = x;
        found = true;
      } else {
        x_left = std::min(x_left, x);
        x_right = std::max(x_right, x);
      }
    }
    if (!found || x_right < left || x_left > right) {
      continue;
    }
    const int32_t x_start = static_cast<int32_t>(std::ceil(std::max(x_left, left)));
    const int32_t x_end = static_cast<int32_t>(std::floor(std::min(x_right, right)));
    if (x_start > x_end) {
      continue;
    }
    FillSpan(canvas, y - canvas.origin_y, x_start - canvas.origin_x, x_end - canvas.origin_x, ink);
  }
}

void DrawLine(
  const Canvas & canvas, const robot_view::Point & a, const robot_view::Point & b, const robot_view::Rgba & color,
  bool dashed)
{
  if (!Usable(canvas) || !Finite(a) || !Finite(b) || color.a == 0) {
    return;
  }
  const float dx = b.x - a.x;
  const float dy = b.y - a.y;
  // 変化の大きい軸（主）に沿って 1 画素ずつ進み、もう片方（副）の位置を計算する
  const bool steep = std::fabs(dy) > std::fabs(dx);
  float major0 = steep ? a.y : a.x;
  float major1 = steep ? b.y : b.x;
  float minor0 = steep ? a.x : a.y;
  float minor1 = steep ? b.x : b.y;
  const bool swapped = major0 > major1;
  if (swapped) {
    std::swap(major0, major1);
    std::swap(minor0, minor1);
  }
  const float span = major1 - major0;
  const float slope = span > 1.0e-6f ? (minor1 - minor0) / span : 0.0f;
  const float step_length = std::sqrt(1.0f + slope * slope);
  const float length = span * step_length;

  // 進む範囲をバッファに切ってから、整数にする
  const float major_min = static_cast<float>(steep ? canvas.origin_y : canvas.origin_x);
  const float major_max = major_min + static_cast<float>((steep ? canvas.height : canvas.width) - 1);
  const float minor_min = static_cast<float>(steep ? canvas.origin_x : canvas.origin_y);
  const float minor_max = minor_min + static_cast<float>((steep ? canvas.width : canvas.height) - 1);
  const float first = std::max(std::round(major0), major_min);
  const float last = std::min(std::round(major1), major_max);
  if (first > last) {
    return;
  }
  const int32_t m_start = static_cast<int32_t>(first);
  const int32_t m_end = static_cast<int32_t>(last);
  const Ink ink = ToInk(color);
  const float period = DASH_ON_PX + DASH_OFF_PX;

  for (int32_t m = m_start; m <= m_end; ++m) {
    const float along = static_cast<float>(m) - major0;
    if (dashed) {
      // a からの長さで、描くか空けるかを決める
      float distance = (swapped ? length - along * step_length : along * step_length);
      distance = distance < 0.0f ? 0.0f : distance;
      if (std::fmod(distance, period) >= DASH_ON_PX) {
        continue;
      }
    }
    const float minor = minor0 + slope * along;
    if (minor < minor_min - 1.0f || minor > minor_max + 1.0f) {
      continue;
    }
    // 画素の間を通るところは、両側の画素に、近さの割合で分ける
    const float base = std::floor(minor);
    const float fraction = minor - base;
    const int32_t n = static_cast<int32_t>(base);
    const uint32_t near_alpha = static_cast<uint32_t>(std::lround(static_cast<float>(ink.alpha) * (1.0f - fraction)));
    const uint32_t far_alpha = static_cast<uint32_t>(std::lround(static_cast<float>(ink.alpha) * fraction));
    if (steep) {
      Plot(canvas, n, m, ink, near_alpha);
      Plot(canvas, n + 1, m, ink, far_alpha);
    } else {
      Plot(canvas, m, n, ink, near_alpha);
      Plot(canvas, m, n + 1, ink, far_alpha);
    }
  }
}

void FillRect(const Canvas & canvas, int32_t x1, int32_t y1, int32_t x2, int32_t y2, const robot_view::Rgba & color)
{
  if (!Usable(canvas) || color.a == 0) {
    return;
  }
  // 引き算で溢れないように、先に画面の位置のまま切る
  const int32_t left = std::max(x1, canvas.origin_x);
  const int32_t right = std::min(x2, canvas.origin_x + canvas.width - 1);
  const int32_t top = std::max(y1, canvas.origin_y);
  const int32_t bottom = std::min(y2, canvas.origin_y + canvas.height - 1);
  if (left > right || top > bottom) {
    return;
  }
  const Ink ink = ToInk(color);
  for (int32_t y = top; y <= bottom; ++y) {
    FillSpan(canvas, y - canvas.origin_y, left - canvas.origin_x, right - canvas.origin_x, ink);
  }
}

void DrawScene(const Canvas & canvas, const robot_view::Scene & scene, const SceneLook & look)
{
  for (const robot_view::Segment & segment : scene.ground) {
    DrawLine(canvas, segment.a, segment.b, look.ground, segment.dashed);
  }
  if (scene.arrow) {
    FillPolygon(canvas, scene.arrow_pts, 3, look.arrow);
  }
  for (const robot_view::Polygon & polygon : scene.polygons) {
    FillPolygon(canvas, polygon.pts, polygon.count, polygon.fill);
    for (uint8_t k = 0; k < polygon.count; ++k) {
      DrawLine(canvas, polygon.pts[k], polygon.pts[(k + 1) % polygon.count], polygon.line, polygon.dashed);
    }
  }
}

}  // namespace robot_raster
