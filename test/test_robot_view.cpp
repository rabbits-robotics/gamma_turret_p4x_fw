#include "robot_view.hpp"

#include <cmath>
#include <vector>

#include <gtest/gtest.h>

#include "home_data.hpp"

namespace
{

using robot_view::Build;
using robot_view::Input;
using robot_view::Point;
using robot_view::Polygon;
using robot_view::Project;
using robot_view::Scene;

constexpr float PI = 3.14159265358979f;
constexpr float TOLERANCE = 0.05f;
constexpr float PITCH_AXIS_Z = 145.0f;

uint8_t Part(Motor motor)
{
  return static_cast<uint8_t>(motor);
}

Input MakeInput(float neck_yaw_rad, PartState state = PartState::OK)
{
  Input in;
  in.neck_valid = true;
  in.neck_yaw_rad = neck_yaw_rad;
  for (PartState & s : in.states) {
    s = state;
  }
  return in;
}

std::vector<Polygon> PolygonsOf(const Scene & scene, uint8_t part)
{
  std::vector<Polygon> out;
  for (const Polygon & polygon : scene.polygons) {
    if (polygon.part == part) {
      out.push_back(polygon);
    }
  }
  return out;
}

void ExpectSamePolygons(const std::vector<Polygon> & a, const std::vector<Polygon> & b)
{
  ASSERT_EQ(a.size(), b.size());
  for (size_t i = 0; i < a.size(); ++i) {
    ASSERT_EQ(a[i].count, b[i].count);
    EXPECT_EQ(a[i].part, b[i].part);
    for (uint8_t k = 0; k < a[i].count; ++k) {
      EXPECT_NEAR(a[i].pts[k].x, b[i].pts[k].x, TOLERANCE);
      EXPECT_NEAR(a[i].pts[k].y, b[i].pts[k].y, TOLERANCE);
    }
  }
}

int FirstIndex(const Scene & scene, uint8_t part)
{
  for (size_t i = 0; i < scene.polygons.size(); ++i) {
    if (scene.polygons[i].part == part) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

int LastIndex(const Scene & scene, uint8_t part)
{
  int last = -1;
  for (size_t i = 0; i < scene.polygons.size(); ++i) {
    if (scene.polygons[i].part == part) {
      last = static_cast<int>(i);
    }
  }
  return last;
}

void ExpectPoint(const Point & actual, const Point & expected)
{
  EXPECT_NEAR(actual.x, expected.x, TOLERANCE);
  EXPECT_NEAR(actual.y, expected.y, TOLERANCE);
}

}  // namespace

TEST(RobotView, Project)
{
  ExpectPoint(Project(0.0f, 0.0f, 150.0f), Point{240.0f, 244.0f});
  ExpectPoint(Project(0.0f, 100.0f, 150.0f), Point{174.0f, 244.0f});
  ExpectPoint(Project(0.0f, 0.0f, 0.0f), Point{240.0f, 322.15f});
}

TEST(RobotView, HeadDoesNotRotate)
{
  Scene a;
  Scene b;
  Build(MakeInput(0.0f), a);
  Build(MakeInput(1.0f), b);
  ASSERT_FALSE(PolygonsOf(a, Part(Motor::PITCH)).empty());
  ASSERT_FALSE(PolygonsOf(a, Part(Motor::LOAD)).empty());
  ExpectSamePolygons(PolygonsOf(a, Part(Motor::PITCH)), PolygonsOf(b, Part(Motor::PITCH)));
  ExpectSamePolygons(PolygonsOf(a, Part(Motor::LOAD)), PolygonsOf(b, Part(Motor::LOAD)));
  ExpectPoint(a.anchors[Part(Motor::PITCH)], Project(30.0f, -35.0f, PITCH_AXIS_Z + 70.0f));
  ExpectPoint(b.anchors[Part(Motor::PITCH)], Project(30.0f, -35.0f, PITCH_AXIS_Z + 70.0f));
  ExpectPoint(b.anchors[Part(Motor::LOAD)], Project(-20.0f, -20.0f, PITCH_AXIS_Z + 118.0f));
}

TEST(RobotView, ChassisRotates)
{
  Scene zero;
  Scene quarter;
  Build(MakeInput(0.0f), zero);
  Build(MakeInput(PI / 2.0f), quarter);
  const float c = 184.0f * std::cos(PI / 4.0f);
  ExpectPoint(zero.anchors[Part(Motor::W_FL)], Project(c, c, 38.0f));
  ExpectPoint(zero.anchors[Part(Motor::W_FR)], Project(c, -c, 38.0f));
  ExpectPoint(zero.anchors[Part(Motor::W_BL)], Project(-c, c, 38.0f));
  ExpectPoint(zero.anchors[Part(Motor::W_BR)], Project(-c, -c, 38.0f));
  // 頭が左へ 90° 向くと、画面の中では足回りが右へ 90° 回り、FL が FR のあった場所に来る
  ExpectPoint(quarter.anchors[Part(Motor::W_FL)], zero.anchors[Part(Motor::W_FR)]);
  ExpectPoint(quarter.anchors[Part(Motor::L_BL)], zero.anchors[Part(Motor::L_FL)]);

  const float leg = 108.0f * std::cos(PI / 4.0f);
  ExpectPoint(zero.anchors[Part(Motor::L_FL)], Project(leg, leg, 106.0f));
  ExpectPoint(zero.anchors[Part(Motor::YAW)], Project(0.0f, 38.0f, 114.0f));
  ExpectPoint(quarter.anchors[Part(Motor::YAW)], Project(38.0f, 0.0f, 114.0f));
}

TEST(RobotView, NeckInvalid)
{
  Scene valid;
  Scene invalid;
  Build(MakeInput(0.0f), valid);
  Input in = MakeInput(1.0f);
  in.neck_valid = false;
  Build(in, invalid);
  ExpectSamePolygons(valid.polygons, invalid.polygons);
  EXPECT_TRUE(valid.arrow);
  EXPECT_FALSE(invalid.arrow);
}

TEST(RobotView, Arrow)
{
  Scene zero;
  Build(MakeInput(0.0f), zero);
  ASSERT_TRUE(zero.arrow);
  ExpectPoint(zero.arrow_pts[0], Project(290.0f, 0.0f, 0.0f));
  Scene quarter;
  Build(MakeInput(PI / 2.0f), quarter);
  ExpectPoint(quarter.arrow_pts[0], Project(0.0f, -290.0f, 0.0f));
}

TEST(RobotView, Ground)
{
  Scene scene;
  Build(MakeInput(0.3f), scene);
  ASSERT_FALSE(scene.ground.empty());
  bool has_dashed = false;
  bool has_solid = false;
  for (const robot_view::Segment & segment : scene.ground) {
    has_dashed = has_dashed || segment.dashed;
    has_solid = has_solid || !segment.dashed;
  }
  EXPECT_TRUE(has_dashed);
  EXPECT_TRUE(has_solid);
}

TEST(RobotView, Culling)
{
  size_t min_count = 100000;
  size_t max_count = 0;
  Scene scene;
  for (int i = 0; i < 16; ++i) {
    Build(MakeInput(2.0f * PI * static_cast<float>(i) / 16.0f), scene);
    ASSERT_GT(scene.polygons.size(), 0u);
    min_count = std::min(min_count, scene.polygons.size());
    max_count = std::max(max_count, scene.polygons.size());
    for (const Polygon & polygon : scene.polygons) {
      EXPECT_GE(polygon.count, 3);
      EXPECT_LE(polygon.count, 16);
    }
  }
  EXPECT_GE(min_count * 100, max_count * 60);
  // 箱を 1 つ描くと 6 面。裏の面を捨てているなら、全部の面の数よりずっと少ない
  EXPECT_LT(max_count, 400u);
}

TEST(RobotView, BackFacesAreDropped)
{
  // 残った面は、画面の上で同じ回り方になる（裏返った面が混ざっていない）
  Scene scene;
  Build(MakeInput(0.7f), scene);
  int positive = 0;
  int negative = 0;
  for (const Polygon & polygon : scene.polygons) {
    float area = 0.0f;
    for (uint8_t k = 0; k < polygon.count; ++k) {
      const Point & p = polygon.pts[k];
      const Point & q = polygon.pts[(k + 1) % polygon.count];
      area += p.x * q.y - q.x * p.y;
    }
    if (area > 0.0f) {
      ++positive;
    } else if (area < 0.0f) {
      ++negative;
    }
  }
  EXPECT_TRUE(positive == 0 || negative == 0) << "positive " << positive << " negative " << negative;
}

TEST(RobotView, FitsScreen)
{
  Scene scene;
  for (int i = 0; i < 16; ++i) {
    Build(MakeInput(2.0f * PI * static_cast<float>(i) / 16.0f), scene);
    for (const Polygon & polygon : scene.polygons) {
      for (uint8_t k = 0; k < polygon.count; ++k) {
        EXPECT_GE(polygon.pts[k].x, 100.0f);
        EXPECT_LE(polygon.pts[k].x, 380.0f);
        EXPECT_GE(polygon.pts[k].y, 110.0f);
        EXPECT_LE(polygon.pts[k].y, 410.0f);
      }
    }
  }
}

TEST(RobotView, GroupOrder)
{
  Scene scene;
  Build(MakeInput(0.0f), scene);
  // 前（奥）の脚 → 胴体 → 首の台 → 頭 → 後ろ（手前）の脚
  ASSERT_GE(FirstIndex(scene, Part(Motor::L_FL)), 0);
  ASSERT_GE(FirstIndex(scene, robot_view::PART_BODY), 0);
  ASSERT_GE(FirstIndex(scene, Part(Motor::PITCH)), 0);
  ASSERT_GE(FirstIndex(scene, Part(Motor::L_BL)), 0);
  EXPECT_LT(LastIndex(scene, Part(Motor::L_FL)), FirstIndex(scene, robot_view::PART_BODY));
  EXPECT_LT(LastIndex(scene, Part(Motor::W_FR)), FirstIndex(scene, robot_view::PART_BODY));
  EXPECT_LT(LastIndex(scene, robot_view::PART_BODY), FirstIndex(scene, Part(Motor::PITCH)));
  EXPECT_LT(LastIndex(scene, Part(Motor::PITCH)), FirstIndex(scene, Part(Motor::L_BL)));
  EXPECT_LT(LastIndex(scene, Part(Motor::LOAD)), FirstIndex(scene, Part(Motor::W_BR)));

  // 後ろを向くと、後ろの脚が奥になる
  Build(MakeInput(PI), scene);
  EXPECT_LT(LastIndex(scene, Part(Motor::L_BL)), FirstIndex(scene, robot_view::PART_BODY));
  EXPECT_LT(LastIndex(scene, Part(Motor::PITCH)), FirstIndex(scene, Part(Motor::L_FL)));
}

TEST(RobotView, StateColors)
{
  Input in = MakeInput(0.0f);
  in.states[Part(Motor::L_BL)] = PartState::ERROR;
  in.states[Part(Motor::L_BR)] = PartState::WARN;
  in.states[Part(Motor::L_FL)] = PartState::NONE;
  Scene scene;
  Build(in, scene);

  const std::vector<Polygon> error = PolygonsOf(scene, Part(Motor::L_BL));
  ASSERT_FALSE(error.empty());
  for (const Polygon & polygon : error) {
    EXPECT_EQ(polygon.line.r, 255);
    EXPECT_EQ(polygon.line.g, 74);
    EXPECT_EQ(polygon.line.b, 61);
    EXPECT_TRUE(polygon.dashed);
    EXPECT_EQ(polygon.fill.r, 64);
    EXPECT_EQ(polygon.fill.g, 16);
    EXPECT_EQ(polygon.fill.b, 12);
    EXPECT_EQ(polygon.fill.a, 153);
  }
  const std::vector<Polygon> warn = PolygonsOf(scene, Part(Motor::L_BR));
  ASSERT_FALSE(warn.empty());
  for (const Polygon & polygon : warn) {
    EXPECT_EQ(polygon.line.r, 255);
    EXPECT_EQ(polygon.line.g, 176);
    EXPECT_EQ(polygon.line.b, 32);
    EXPECT_FALSE(polygon.dashed);
    EXPECT_EQ(polygon.fill.r, 64);
    EXPECT_EQ(polygon.fill.g, 42);
    EXPECT_EQ(polygon.fill.b, 4);
    EXPECT_EQ(polygon.fill.a, 199);
  }
  const std::vector<Polygon> none = PolygonsOf(scene, Part(Motor::L_FL));
  ASSERT_FALSE(none.empty());
  for (const Polygon & polygon : none) {
    EXPECT_EQ(polygon.line.r, 43);
    EXPECT_EQ(polygon.line.g, 93);
    EXPECT_EQ(polygon.line.b, 85);
    EXPECT_FALSE(polygon.dashed);
    EXPECT_EQ(polygon.fill.r, 7);
    EXPECT_EQ(polygon.fill.g, 30);
    EXPECT_EQ(polygon.fill.b, 32);
    EXPECT_EQ(polygon.fill.a, 189);
  }
  const std::vector<Polygon> ok = PolygonsOf(scene, Part(Motor::L_FR));
  ASSERT_FALSE(ok.empty());
  for (const Polygon & polygon : ok) {
    EXPECT_EQ(polygon.line.r, 111);
    EXPECT_EQ(polygon.line.g, 240);
    EXPECT_EQ(polygon.line.b, 210);
    EXPECT_FALSE(polygon.dashed);
  }
}

TEST(RobotView, BodyAndPanelsAreAlwaysMain)
{
  Scene scene;
  Build(MakeInput(0.4f, PartState::NONE), scene);
  for (uint8_t part : {robot_view::PART_BODY, robot_view::PART_PANEL}) {
    const std::vector<Polygon> polygons = PolygonsOf(scene, part);
    ASSERT_FALSE(polygons.empty());
    for (const Polygon & polygon : polygons) {
      EXPECT_EQ(polygon.line.r, 111);
      EXPECT_EQ(polygon.line.g, 240);
      EXPECT_EQ(polygon.line.b, 210);
      EXPECT_FALSE(polygon.dashed);
    }
  }
}

TEST(RobotView, WheelFill)
{
  Input in = MakeInput(0.0f);
  in.states[Part(Motor::W_BL)] = PartState::WARN;
  Scene scene;
  Build(in, scene);
  for (Motor motor : {Motor::W_FL, Motor::W_FR}) {
    const std::vector<Polygon> polygons = PolygonsOf(scene, Part(motor));
    ASSERT_FALSE(polygons.empty());
    for (const Polygon & polygon : polygons) {
      EXPECT_EQ(polygon.fill.r, 234);
      EXPECT_EQ(polygon.fill.g, 255);
      EXPECT_EQ(polygon.fill.b, 249);
      EXPECT_EQ(polygon.fill.a, 219);
    }
  }
  for (Motor motor : {Motor::W_BL, Motor::W_BR}) {
    const std::vector<Polygon> polygons = PolygonsOf(scene, Part(motor));
    ASSERT_FALSE(polygons.empty());
    for (const Polygon & polygon : polygons) {
      EXPECT_EQ(polygon.fill.r, 0);
      EXPECT_EQ(polygon.fill.g, 0);
      EXPECT_EQ(polygon.fill.b, 0);
      EXPECT_EQ(polygon.fill.a, 235);
    }
  }
  // 車輪の状態は、線の色に出る（塗りは白 / 黒のまま）
  for (const Polygon & polygon : PolygonsOf(scene, Part(Motor::W_BL))) {
    EXPECT_EQ(polygon.line.r, 255);
    EXPECT_EQ(polygon.line.g, 176);
    EXPECT_EQ(polygon.line.b, 32);
  }
}

TEST(RobotView, LineFade)
{
  Scene scene;
  uint8_t min_alpha = 255;
  uint8_t max_alpha = 0;
  for (int i = 0; i < 16; ++i) {
    Build(MakeInput(2.0f * PI * static_cast<float>(i) / 16.0f), scene);
    for (const Polygon & polygon : scene.polygons) {
      EXPECT_GE(polygon.line.a, 128);
      min_alpha = std::min(min_alpha, polygon.line.a);
      max_alpha = std::max(max_alpha, polygon.line.a);
    }
  }
  // 手前と奥で、線の濃さが違う
  EXPECT_GT(max_alpha - min_alpha, 40);
}

TEST(RobotView, Labels)
{
  Scene scene;
  const char * const NAMES[4] = {"FL", "FR", "BL", "BR"};
  const Motor WHEELS[4] = {Motor::W_FL, Motor::W_FR, Motor::W_BL, Motor::W_BR};
  for (int i = 0; i < 16; ++i) {
    Input in = MakeInput(2.0f * PI * static_cast<float>(i) / 16.0f);
    in.states[Part(Motor::W_BL)] = PartState::WARN;
    Build(in, scene);
    for (int k = 0; k < 4; ++k) {
      EXPECT_STREQ(scene.labels[k].text, NAMES[k]);
      EXPECT_EQ(scene.labels[k].front, k < 2);
      EXPECT_GE(scene.labels[k].center.x, 120.0f);
      EXPECT_LE(scene.labels[k].center.x, 360.0f);
      // 車輪の近くにある（離すのは約 38 px。x を収めたぶんだけ近づく）
      const Point & wheel = scene.anchors[Part(WHEELS[k])];
      const float dx = scene.labels[k].center.x - wheel.x;
      const float dy = scene.labels[k].center.y - wheel.y;
      EXPECT_LE(std::sqrt(dx * dx + dy * dy), 60.0f);
    }
    EXPECT_EQ(scene.labels[2].state, PartState::WARN);
    EXPECT_EQ(scene.labels[0].state, PartState::OK);
  }
}

TEST(RobotView, RebuildReusesScene)
{
  // 同じ Scene に続けて作っても、前の中身が残らない
  Scene once;
  Scene twice;
  Build(MakeInput(0.9f), once);
  Build(MakeInput(2.1f), twice);
  Build(MakeInput(0.9f), twice);
  ExpectSamePolygons(once.polygons, twice.polygons);
  EXPECT_EQ(once.ground.size(), twice.ground.size());
}

TEST(RobotView, SanitizeKeepsAFiniteNeckAngle)
{
  const Input in = MakeInput(1.25f, PartState::WARN);
  const Input out = robot_view::Sanitize(in);
  EXPECT_TRUE(out.neck_valid);
  EXPECT_FLOAT_EQ(out.neck_yaw_rad, 1.25f);
  EXPECT_EQ(out.states[Part(Motor::YAW)], PartState::WARN);
}

TEST(RobotView, SanitizeDropsANeckAngleThatIsNotANumber)
{
  // 数でない角度が 1 回来ても、モデルが止まったままにならないように、「首の角度なし」として扱う
  const float bad[] = {std::nanf(""), INFINITY, -INFINITY};
  for (float value : bad) {
    Input in = MakeInput(value, PartState::WARN);
    const Input out = robot_view::Sanitize(in);
    EXPECT_FALSE(out.neck_valid);
    EXPECT_FLOAT_EQ(out.neck_yaw_rad, 0.0f);
    EXPECT_EQ(out.states[Part(Motor::YAW)], PartState::WARN);
  }
}
