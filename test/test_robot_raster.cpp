#include "robot_raster.hpp"

#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "robot_view.hpp"
#include "ui_colors.hpp"

namespace
{

constexpr uint16_t GUARD = 0xA5A5;
constexpr uint16_t BLACK = 0x0000;
constexpr uint16_t WHITE = 0xFFFF;
constexpr robot_view::Rgba OPAQUE_WHITE{0xFF, 0xFF, 0xFF, 0xFF};

// 前後に番兵を置いたバッファ。範囲の外に書いたら、番兵が壊れる
class Board
{
public:
  Board(int32_t width, int32_t height, int32_t origin_x = 0, int32_t origin_y = 0)
  : width_(width), height_(height),
    data_(static_cast<size_t>(width * height) + 2 * PAD, GUARD)
  {
    canvas_.pixels = data_.data() + PAD;
    canvas_.width = width;
    canvas_.height = height;
    canvas_.origin_x = origin_x;
    canvas_.origin_y = origin_y;
    for (int32_t i = 0; i < width * height; ++i) {
      canvas_.pixels[i] = BLACK;
    }
  }

  const robot_raster::Canvas & canvas() const {return canvas_;}

  // バッファの中の位置（画面の位置ではない）
  uint16_t at(int32_t x, int32_t y) const {return canvas_.pixels[y * width_ + x];}

  int Count(uint16_t value) const
  {
    int count = 0;
    for (int32_t i = 0; i < width_ * height_; ++i) {
      count += canvas_.pixels[i] == value ? 1 : 0;
    }
    return count;
  }

  int CountNot(uint16_t value) const {return width_ * height_ - Count(value);}

  bool GuardsIntact() const
  {
    for (size_t i = 0; i < PAD; ++i) {
      if (data_[i] != GUARD || data_[data_.size() - 1 - i] != GUARD) {
        return false;
      }
    }
    return true;
  }

private:
  static constexpr size_t PAD = 256;
  int32_t width_;
  int32_t height_;
  std::vector<uint16_t> data_;
  robot_raster::Canvas canvas_;
};

uint16_t Pack(uint32_t r5, uint32_t g6, uint32_t b5)
{
  return static_cast<uint16_t>((r5 << 11) | (g6 << 5) | b5);
}

}  // namespace

TEST(RobotRaster, ToRgb565CutsTheLowBits)
{
  EXPECT_EQ(robot_raster::ToRgb565(ui_colors::Rgb{0xFF, 0xFF, 0xFF}), 0xFFFF);
  EXPECT_EQ(robot_raster::ToRgb565(ui_colors::Rgb{0x00, 0x00, 0x00}), 0x0000);
  EXPECT_EQ(robot_raster::ToRgb565(ui_colors::Rgb{0x6F, 0xF0, 0xD2}), Pack(13, 60, 26));
  EXPECT_EQ(robot_raster::ToRgb565(ui_colors::Rgb{0x07, 0x03, 0x07}), 0x0000);
}

TEST(RobotRaster, ClearPaintsTheBackgroundAndTheGridAtScreenPositions)
{
  Board board(60, 40, 0, 34);
  const ui_colors::Rgb background{0x08, 0x10, 0x18};
  const ui_colors::Rgb grid{0x40, 0x80, 0xC0};
  robot_raster::Clear(board.canvas(), background, grid, 24);
  const uint16_t bg = robot_raster::ToRgb565(background);
  const uint16_t line = robot_raster::ToRgb565(grid);
  // 縦の線は、画面の x = 24、48。x = 0 には引かない
  EXPECT_EQ(board.at(24, 0), line);
  EXPECT_EQ(board.at(48, 5), line);
  EXPECT_EQ(board.at(0, 0), bg);
  EXPECT_EQ(board.at(23, 0), bg);
  EXPECT_EQ(board.at(25, 0), bg);
  // 横の線は、画面の y = 48、72。バッファの上端は画面の y = 34 なので、バッファの 14 行目と 38 行目
  EXPECT_EQ(board.at(1, 14), line);
  EXPECT_EQ(board.at(59, 38), line);
  EXPECT_EQ(board.at(1, 13), bg);
  EXPECT_EQ(board.at(1, 15), bg);
  EXPECT_EQ(board.Count(line), 2 * 40 + 2 * 60 - 4);
  EXPECT_EQ(board.Count(bg) + board.Count(line), 60 * 40);
  EXPECT_TRUE(board.GuardsIntact());
}

TEST(RobotRaster, FillPolygonCoversThePixelsWhoseCenterIsInside)
{
  Board board(32, 32);
  const robot_view::Point square[4] = {{10.0f, 10.0f}, {14.0f, 10.0f}, {14.0f, 14.0f}, {10.0f, 14.0f}};
  robot_raster::FillPolygon(board.canvas(), square, 4, OPAQUE_WHITE);
  EXPECT_EQ(board.Count(WHITE), 25);
  for (int32_t y = 10; y <= 14; ++y) {
    for (int32_t x = 10; x <= 14; ++x) {
      EXPECT_EQ(board.at(x, y), WHITE) << x << "," << y;
    }
  }
  EXPECT_TRUE(board.GuardsIntact());
}

TEST(RobotRaster, FillPolygonDoesNotDependOnTheDirectionOfThePoints)
{
  Board board(32, 32);
  const robot_view::Point square[4] = {{10.0f, 14.0f}, {14.0f, 14.0f}, {14.0f, 10.0f}, {10.0f, 10.0f}};
  robot_raster::FillPolygon(board.canvas(), square, 4, OPAQUE_WHITE);
  EXPECT_EQ(board.Count(WHITE), 25);
}

TEST(RobotRaster, FillPolygonFillsATriangle)
{
  Board board(16, 16);
  const robot_view::Point triangle[3] = {{0.0f, 0.0f}, {12.0f, 0.0f}, {0.0f, 12.0f}};
  robot_raster::FillPolygon(board.canvas(), triangle, 3, OPAQUE_WHITE);
  EXPECT_EQ(board.at(2, 2), WHITE);
  EXPECT_EQ(board.at(1, 9), WHITE);
  EXPECT_EQ(board.at(9, 1), WHITE);
  EXPECT_EQ(board.at(8, 8), BLACK);
  EXPECT_EQ(board.at(11, 11), BLACK);
  EXPECT_TRUE(board.GuardsIntact());
}

TEST(RobotRaster, FillPolygonUsesTheScreenPositionOfTheBuffer)
{
  Board board(16, 16, 5, 34);
  const robot_view::Point square[4] = {{10.0f, 40.0f}, {12.0f, 40.0f}, {12.0f, 42.0f}, {10.0f, 42.0f}};
  robot_raster::FillPolygon(board.canvas(), square, 4, OPAQUE_WHITE);
  EXPECT_EQ(board.Count(WHITE), 9);
  EXPECT_EQ(board.at(5, 6), WHITE);
  EXPECT_EQ(board.at(7, 8), WHITE);
  EXPECT_EQ(board.at(4, 6), BLACK);
  EXPECT_EQ(board.at(8, 8), BLACK);
}

TEST(RobotRaster, FillPolygonBlendsByAlpha)
{
  Board board(8, 8);
  const robot_view::Point square[4] = {{1.0f, 1.0f}, {3.0f, 1.0f}, {3.0f, 3.0f}, {1.0f, 3.0f}};
  robot_raster::FillPolygon(board.canvas(), square, 4, robot_view::Rgba{0xFF, 0xFF, 0xFF, 128});
  // 黒の上に白を 128 / 255 で重ねる。31 × 128 / 255 = 15.6 → 16、63 × 128 / 255 = 31.6 → 32
  EXPECT_EQ(board.at(2, 2), Pack(16, 32, 16));
  EXPECT_EQ(board.at(0, 0), BLACK);
  // 同じ場所にもう 1 回重ねると、さらに明るくなる
  robot_raster::FillPolygon(board.canvas(), square, 4, robot_view::Rgba{0xFF, 0xFF, 0xFF, 128});
  EXPECT_EQ(board.at(2, 2), Pack(24, 48, 24));
}

TEST(RobotRaster, FillPolygonWithZeroAlphaChangesNothing)
{
  Board board(8, 8);
  const robot_view::Point square[4] = {{1.0f, 1.0f}, {3.0f, 1.0f}, {3.0f, 3.0f}, {1.0f, 3.0f}};
  robot_raster::FillPolygon(board.canvas(), square, 4, robot_view::Rgba{0xFF, 0xFF, 0xFF, 0});
  EXPECT_EQ(board.Count(BLACK), 64);
}

TEST(RobotRaster, FillPolygonIsCutAtTheEdgesOfTheBuffer)
{
  Board board(8, 8);
  const robot_view::Point big[4] = {{-50.0f, -50.0f}, {3.0f, -50.0f}, {3.0f, 50.0f}, {-50.0f, 50.0f}};
  robot_raster::FillPolygon(board.canvas(), big, 4, OPAQUE_WHITE);
  EXPECT_EQ(board.Count(WHITE), 4 * 8);
  EXPECT_EQ(board.at(3, 7), WHITE);
  EXPECT_EQ(board.at(4, 0), BLACK);
  EXPECT_TRUE(board.GuardsIntact());

  Board away(8, 8);
  const robot_view::Point outside[4] = {{20.0f, 20.0f}, {30.0f, 20.0f}, {30.0f, 30.0f}, {20.0f, 30.0f}};
  robot_raster::FillPolygon(away.canvas(), outside, 4, OPAQUE_WHITE);
  EXPECT_EQ(away.Count(BLACK), 64);
  EXPECT_TRUE(away.GuardsIntact());
}

TEST(RobotRaster, FillPolygonIgnoresBrokenInput)
{
  Board board(8, 8);
  const robot_view::Point two[2] = {{1.0f, 1.0f}, {5.0f, 5.0f}};
  robot_raster::FillPolygon(board.canvas(), two, 2, OPAQUE_WHITE);
  robot_raster::FillPolygon(board.canvas(), nullptr, 4, OPAQUE_WHITE);
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float inf = std::numeric_limits<float>::infinity();
  const robot_view::Point bad[3] = {{1.0f, 1.0f}, {nan, 5.0f}, {5.0f, inf}};
  robot_raster::FillPolygon(board.canvas(), bad, 3, OPAQUE_WHITE);
  EXPECT_EQ(board.Count(BLACK), 64);
  EXPECT_TRUE(board.GuardsIntact());
}

TEST(RobotRaster, DrawLineHorizontalAndVerticalAreOnePixelWide)
{
  Board board(16, 16);
  robot_raster::DrawLine(board.canvas(), {2.0f, 5.0f}, {9.0f, 5.0f}, OPAQUE_WHITE, false);
  EXPECT_EQ(board.Count(WHITE), 8);
  for (int32_t x = 2; x <= 9; ++x) {
    EXPECT_EQ(board.at(x, 5), WHITE) << x;
  }
  EXPECT_EQ(board.CountNot(BLACK), 8);

  Board vertical(16, 16);
  robot_raster::DrawLine(vertical.canvas(), {7.0f, 12.0f}, {7.0f, 3.0f}, OPAQUE_WHITE, false);
  EXPECT_EQ(vertical.Count(WHITE), 10);
  EXPECT_EQ(vertical.at(7, 3), WHITE);
  EXPECT_EQ(vertical.at(7, 12), WHITE);
  EXPECT_EQ(vertical.CountNot(BLACK), 10);
}

TEST(RobotRaster, DrawLineIsTheSameInBothDirections)
{
  Board forward(24, 24);
  Board backward(24, 24);
  robot_raster::DrawLine(forward.canvas(), {2.0f, 3.0f}, {19.0f, 11.0f}, OPAQUE_WHITE, false);
  robot_raster::DrawLine(backward.canvas(), {19.0f, 11.0f}, {2.0f, 3.0f}, OPAQUE_WHITE, false);
  for (int32_t y = 0; y < 24; ++y) {
    for (int32_t x = 0; x < 24; ++x) {
      EXPECT_EQ(forward.at(x, y), backward.at(x, y)) << x << "," << y;
    }
  }
}

TEST(RobotRaster, DrawLineDiagonalHitsThePixelsOnTheLine)
{
  Board board(16, 16);
  robot_raster::DrawLine(board.canvas(), {1.0f, 1.0f}, {8.0f, 8.0f}, OPAQUE_WHITE, false);
  for (int32_t i = 1; i <= 8; ++i) {
    EXPECT_EQ(board.at(i, i), WHITE) << i;
  }
  EXPECT_EQ(board.CountNot(BLACK), 8);
}

TEST(RobotRaster, DrawLineBetweenTwoRowsIsSharedByBoth)
{
  Board board(16, 8);
  // 傾き 0.5。x = 1 では y = 0.5 なので、上下の画素に半分ずつ
  robot_raster::DrawLine(board.canvas(), {0.0f, 0.0f}, {10.0f, 5.0f}, OPAQUE_WHITE, false);
  EXPECT_EQ(board.at(0, 0), WHITE);
  EXPECT_EQ(board.at(2, 1), WHITE);
  EXPECT_EQ(board.at(10, 5), WHITE);
  EXPECT_EQ(board.at(1, 0), board.at(1, 1));
  EXPECT_NE(board.at(1, 0), BLACK);
  EXPECT_NE(board.at(1, 0), WHITE);
  EXPECT_EQ(board.at(1, 2), BLACK);
}

TEST(RobotRaster, DrawLineDashedIsFourOnThreeOffFromTheStart)
{
  Board board(24, 8);
  robot_raster::DrawLine(board.canvas(), {0.0f, 3.0f}, {20.0f, 3.0f}, OPAQUE_WHITE, true);
  const bool expected[21] = {true, true, true, true, false, false, false, true, true, true, true, false, false, false,
    true, true, true, true, false, false, false};
  for (int32_t x = 0; x <= 20; ++x) {
    EXPECT_EQ(board.at(x, 3), expected[x] ? WHITE : BLACK) << x;
  }

  // 逆向きに引くと、模様は始まりの点（右の端）から数える
  Board reversed(24, 8);
  robot_raster::DrawLine(reversed.canvas(), {20.0f, 3.0f}, {0.0f, 3.0f}, OPAQUE_WHITE, true);
  for (int32_t x = 0; x <= 20; ++x) {
    EXPECT_EQ(reversed.at(x, 3), expected[20 - x] ? WHITE : BLACK) << x;
  }
}

TEST(RobotRaster, DrawLineIsCutAtTheEdgesOfTheBuffer)
{
  Board board(8, 8);
  robot_raster::DrawLine(board.canvas(), {-100.0f, 4.0f}, {100.0f, 4.0f}, OPAQUE_WHITE, false);
  EXPECT_EQ(board.Count(WHITE), 8);
  robot_raster::DrawLine(board.canvas(), {-5.0f, -5.0f}, {-1.0f, 30.0f}, OPAQUE_WHITE, false);
  robot_raster::DrawLine(board.canvas(), {3.0f, -1.0e9f}, {3.0f, 1.0e9f}, OPAQUE_WHITE, true);
  robot_raster::DrawLine(board.canvas(), {20.0f, 20.0f}, {40.0f, 25.0f}, OPAQUE_WHITE, false);
  EXPECT_TRUE(board.GuardsIntact());
}

TEST(RobotRaster, DrawLineIgnoresBrokenInput)
{
  Board board(8, 8);
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float inf = std::numeric_limits<float>::infinity();
  robot_raster::DrawLine(board.canvas(), {nan, 1.0f}, {5.0f, 5.0f}, OPAQUE_WHITE, false);
  robot_raster::DrawLine(board.canvas(), {1.0f, 1.0f}, {inf, 5.0f}, OPAQUE_WHITE, true);
  EXPECT_EQ(board.Count(BLACK), 64);
  EXPECT_TRUE(board.GuardsIntact());
}

TEST(RobotRaster, DrawLineOfNoLengthIsOnePixel)
{
  Board board(8, 8);
  robot_raster::DrawLine(board.canvas(), {3.0f, 4.0f}, {3.0f, 4.0f}, OPAQUE_WHITE, false);
  EXPECT_EQ(board.Count(WHITE), 1);
  EXPECT_EQ(board.at(3, 4), WHITE);
}

TEST(RobotRaster, FillRectIncludesBothEndsAndIsCut)
{
  Board board(16, 16, 0, 10);
  robot_raster::FillRect(board.canvas(), 3, 12, 7, 14, OPAQUE_WHITE);
  EXPECT_EQ(board.Count(WHITE), 5 * 3);
  EXPECT_EQ(board.at(3, 2), WHITE);
  EXPECT_EQ(board.at(7, 4), WHITE);
  EXPECT_EQ(board.at(8, 4), BLACK);

  Board cut(8, 8);
  robot_raster::FillRect(cut.canvas(), -10, -10, 2, 100, OPAQUE_WHITE);
  EXPECT_EQ(cut.Count(WHITE), 3 * 8);
  robot_raster::FillRect(cut.canvas(), 20, 20, 30, 30, OPAQUE_WHITE);
  robot_raster::FillRect(cut.canvas(), 5, 5, 2, 2, OPAQUE_WHITE);
  EXPECT_EQ(cut.Count(WHITE), 3 * 8);
  EXPECT_TRUE(cut.GuardsIntact());
}

TEST(RobotRaster, DrawSceneDrawsInOrderAndOutlinesOverFills)
{
  Board board(40, 40);
  robot_view::Scene scene;
  robot_view::Polygon back = {};
  back.pts[0] = {5.0f, 5.0f};
  back.pts[1] = {25.0f, 5.0f};
  back.pts[2] = {25.0f, 25.0f};
  back.pts[3] = {5.0f, 25.0f};
  back.count = 4;
  back.fill = robot_view::Rgba{0xFF, 0x00, 0x00, 0xFF};
  back.line = robot_view::Rgba{0x00, 0xFF, 0x00, 0xFF};
  robot_view::Polygon front = back;
  for (uint8_t i = 0; i < 4; ++i) {
    front.pts[i].x += 10.0f;
    front.pts[i].y += 10.0f;
  }
  front.fill = robot_view::Rgba{0x00, 0x00, 0xFF, 0xFF};
  front.line = robot_view::Rgba{0xFF, 0xFF, 0xFF, 0xFF};
  scene.polygons.push_back(back);
  scene.polygons.push_back(front);
  scene.ground.push_back(robot_view::Segment{{0.0f, 10.0f}, {39.0f, 10.0f}, false});

  robot_raster::SceneLook look;
  look.ground = robot_view::Rgba{0xFF, 0xFF, 0x00, 0xFF};
  look.arrow = robot_view::Rgba{0xFF, 0x00, 0xFF, 0xFF};
  robot_raster::DrawScene(board.canvas(), scene, look);

  const uint16_t red = Pack(31, 0, 0);
  const uint16_t green = Pack(0, 63, 0);
  const uint16_t blue = Pack(0, 0, 31);
  const uint16_t yellow = Pack(31, 63, 0);
  EXPECT_EQ(board.at(10, 8), red);       // 奥の面の塗り
  EXPECT_EQ(board.at(5, 15), green);     // 奥の面の輪郭は、塗りの上
  EXPECT_EQ(board.at(20, 20), blue);     // 手前の面は、奥の面の上
  EXPECT_EQ(board.at(25, 20), blue);     // 奥の面の輪郭は、手前の面の塗りの下
  EXPECT_EQ(board.at(15, 20), WHITE);    // 手前の面の輪郭
  EXPECT_EQ(board.at(2, 10), yellow);    // 地面の線
  EXPECT_EQ(board.at(10, 10), red);      // 地面の線は、面の下
  EXPECT_EQ(board.Count(Pack(31, 0, 31)), 0);   // 前を示す三角は、arrow が偽なら描かない
}

TEST(RobotRaster, DrawSceneDrawsTheArrowAndDashedOutlines)
{
  Board board(40, 40);
  robot_view::Scene scene;
  scene.arrow = true;
  scene.arrow_pts[0] = {20.0f, 2.0f};
  scene.arrow_pts[1] = {10.0f, 12.0f};
  scene.arrow_pts[2] = {30.0f, 12.0f};
  robot_view::Polygon polygon = {};
  polygon.pts[0] = {2.0f, 20.0f};
  polygon.pts[1] = {30.0f, 20.0f};
  polygon.pts[2] = {30.0f, 36.0f};
  polygon.pts[3] = {2.0f, 36.0f};
  polygon.count = 4;
  polygon.fill = robot_view::Rgba{0x00, 0x00, 0x00, 0x00};
  polygon.line = robot_view::Rgba{0xFF, 0xFF, 0xFF, 0xFF};
  polygon.dashed = true;
  scene.polygons.push_back(polygon);

  robot_raster::SceneLook look;
  look.ground = robot_view::Rgba{0xFF, 0xFF, 0x00, 0xFF};
  look.arrow = robot_view::Rgba{0xFF, 0x00, 0xFF, 0xFF};
  robot_raster::DrawScene(board.canvas(), scene, look);

  EXPECT_EQ(board.at(20, 8), Pack(31, 0, 31));
  EXPECT_EQ(board.at(2, 20), WHITE);     // 破線の始まり
  EXPECT_EQ(board.at(5, 20), WHITE);
  EXPECT_EQ(board.at(6, 20), BLACK);     // 4 つ描いて、3 つ空ける
  EXPECT_EQ(board.at(8, 20), BLACK);
  EXPECT_EQ(board.at(9, 20), WHITE);
  EXPECT_TRUE(board.GuardsIntact());
}
