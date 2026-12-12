#include "robot_view.hpp"

#include <cmath>
#include <cstddef>

#include "robot_shape.hpp"
#include "ui_colors.hpp"

namespace robot_view
{

namespace
{

using robot_shape::Kind;
using robot_shape::Paint;
using robot_shape::Role;
using robot_shape::Shape;

constexpr float PI = 3.14159265358979f;
constexpr float DEG_TO_RAD = PI / 180.0f;

// 見る向き: 仰角 31°、透視。画面の中心に、高さ 150 の点が来る
constexpr float ELEVATION_SIN = 0.51503807f;
constexpr float ELEVATION_COS = 0.85716730f;
constexpr float CAMERA_DISTANCE = 900.0f;
constexpr float LOOK_AT_Z = 150.0f;
constexpr float SCREEN_SCALE = 0.66f;
constexpr float SCREEN_CENTER_X = 240.0f;
constexpr float SCREEN_CENTER_Y = 244.0f;

// 塗り
constexpr Rgba FILL_NORMAL{7, 30, 32, 189};      // 0.74
constexpr Rgba FILL_WARN{64, 42, 4, 199};        // 0.78
constexpr Rgba FILL_ERROR{64, 16, 12, 153};      // 0.6
constexpr uint8_t FILL_WHEEL_FRONT_ALPHA = 219;  // 0.86
constexpr uint8_t FILL_WHEEL_REAR_ALPHA = 235;   // 0.92
constexpr uint8_t FILL_LAMP_ALPHA = 87;          // 0.34

// 線の濃さ: 0.78 − 奥行き / 520 を 0.5〜1.0 に収める
constexpr float LINE_ALPHA_BASE = 0.78f;
constexpr float LINE_ALPHA_DEPTH = 520.0f;
constexpr float LINE_ALPHA_MIN = 0.5f;

// 脚とパネルを、胴体より先（奥）に描くかの境目。回したあとの方位の x の成分で決める
constexpr float LEG_FAR_THRESHOLD = 0.0f;
constexpr float PANEL_FAR_THRESHOLD = 0.3f;

constexpr int GROUND_RING_SEGMENTS = 48;
constexpr float LABEL_OFFSET_PX = 38.0f;
constexpr float LABEL_X_MIN = 120.0f;
constexpr float LABEL_X_MAX = 360.0f;
constexpr float LABEL_Y_MAX = 412.0f;   // 下の帯に掛からないようにする

constexpr int LEG_COUNT = 4;
constexpr int PANEL_COUNT = 4;
constexpr Motor LEG_MOTORS[LEG_COUNT] = {Motor::L_FL, Motor::L_FR, Motor::L_BL, Motor::L_BR};
constexpr Motor WHEEL_MOTORS[LEG_COUNT] = {Motor::W_FL, Motor::W_FR, Motor::W_BL, Motor::W_BR};
constexpr const char * WHEEL_NAMES[LEG_COUNT] = {"FL", "FR", "BL", "BR"};

struct Vec3
{
  float x;
  float y;
  float z;
};

const Vec3 CAMERA{
  -CAMERA_DISTANCE * ELEVATION_COS, 0.0f, LOOK_AT_Z + CAMERA_DISTANCE * ELEVATION_SIN};

// (a, b, z) を置く向き。x = a·cos − b·sin、y = a·sin + b·cos
struct Frame
{
  float cos_t;
  float sin_t;
};

Frame MakeFrame(float angle_rad)
{
  return Frame{std::cos(angle_rad), std::sin(angle_rad)};
}

Vec3 ToWorld(const Frame & frame, float a, float b, float z)
{
  return Vec3{a * frame.cos_t - b * frame.sin_t, a * frame.sin_t + b * frame.cos_t, z};
}

float Depth(const Vec3 & v)
{
  return v.x * ELEVATION_COS - (v.z - LOOK_AT_Z) * ELEVATION_SIN;
}

Point ProjectVec(const Vec3 & v)
{
  const float zr = v.z - LOOK_AT_Z;
  const float yu = v.x * ELEVATION_SIN + zr * ELEVATION_COS;
  const float s = SCREEN_SCALE * CAMERA_DISTANCE / (CAMERA_DISTANCE + Depth(v));
  return Point{SCREEN_CENTER_X - v.y * s, SCREEN_CENTER_Y - yu * s};
}

Rgba WithAlpha(const ui_colors::Rgb & color, uint8_t alpha)
{
  return Rgba{color.r, color.g, color.b, alpha};
}

ui_colors::Rgb LineColor(PartState state)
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

Rgba StateFill(PartState state)
{
  switch (state) {
    case PartState::WARN:
      return FILL_WARN;
    case PartState::ERROR:
      return FILL_ERROR;
    default:
      return FILL_NORMAL;
  }
}

uint8_t LineAlpha(float depth)
{
  float alpha = LINE_ALPHA_BASE - depth / LINE_ALPHA_DEPTH;
  if (alpha < LINE_ALPHA_MIN) {
    alpha = LINE_ALPHA_MIN;
  } else if (alpha > 1.0f) {
    alpha = 1.0f;
  }
  return static_cast<uint8_t>(alpha * 255.0f + 0.5f);
}

// 形の、軸の両端の輪（多角柱）または押し出しの両端の断面を作る。戻り値は 1 つの輪の点の数
int MakeRings(const Shape & shape, const Frame & frame, Vec3 * ring0, Vec3 * ring1)
{
  const int n = shape.count;
  for (int k = 0; k < n; ++k) {
    if (shape.kind == Kind::EXTRUDE) {
      ring0[k] = ToWorld(frame, shape.profile[k][0], shape.lo, shape.profile[k][1]);
      ring1[k] = ToWorld(frame, shape.profile[k][0], shape.hi, shape.profile[k][1]);
      continue;
    }
    const float angle = shape.start_deg * DEG_TO_RAD + 2.0f * PI * static_cast<float>(k) / static_cast<float>(n);
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    switch (shape.kind) {
      case Kind::PRISM_Z:
        ring0[k] = ToWorld(frame, shape.c0 + shape.r0 * c, shape.c1 + shape.r0 * s, shape.lo);
        ring1[k] = ToWorld(frame, shape.c0 + shape.r1 * c, shape.c1 + shape.r1 * s, shape.hi);
        break;
      case Kind::PRISM_A:
        ring0[k] = ToWorld(frame, shape.lo, shape.c0 + shape.r0 * c, shape.c1 + shape.r0 * s);
        ring1[k] = ToWorld(frame, shape.hi, shape.c0 + shape.r1 * c, shape.c1 + shape.r1 * s);
        break;
      case Kind::PRISM_B:
      default:
        ring0[k] = ToWorld(frame, shape.c0 + shape.r0 * c, shape.lo, shape.c1 + shape.r0 * s);
        ring1[k] = ToWorld(frame, shape.c0 + shape.r1 * c, shape.hi, shape.c1 + shape.r1 * s);
        break;
    }
  }
  return n;
}

struct Look
{
  uint8_t part;
  Rgba fill;
  ui_colors::Rgb line;
  bool dashed;
};

// 面を 1 つ足す。形の中心から見て外向きに頂点を並べ直し、カメラの側を向いていなければ捨てる
void AddFace(const Vec3 * pts, int n, const Vec3 & shape_center, const Look & look, std::vector<Polygon> & out)
{
  Vec3 center{0.0f, 0.0f, 0.0f};
  Vec3 normal{0.0f, 0.0f, 0.0f};
  for (int k = 0; k < n; ++k) {
    const Vec3 & p = pts[k];
    const Vec3 & q = pts[(k + 1) % n];
    center.x += p.x;
    center.y += p.y;
    center.z += p.z;
    normal.x += (p.y - q.y) * (p.z + q.z);
    normal.y += (p.z - q.z) * (p.x + q.x);
    normal.z += (p.x - q.x) * (p.y + q.y);
  }
  center.x /= static_cast<float>(n);
  center.y /= static_cast<float>(n);
  center.z /= static_cast<float>(n);

  const float outward =
    normal.x * (center.x - shape_center.x) + normal.y * (center.y - shape_center.y) +
    normal.z * (center.z - shape_center.z);
  const bool reversed = outward < 0.0f;
  if (reversed) {
    normal = Vec3{-normal.x, -normal.y, -normal.z};
  }
  const float facing =
    normal.x * (CAMERA.x - center.x) + normal.y * (CAMERA.y - center.y) + normal.z * (CAMERA.z - center.z);
  if (facing <= 0.0f) {
    return;
  }

  Polygon polygon{};
  polygon.count = static_cast<uint8_t>(n);
  polygon.part = look.part;
  polygon.fill = look.fill;
  polygon.dashed = look.dashed;
  float depth = 0.0f;
  for (int k = 0; k < n; ++k) {
    const Vec3 & v = pts[reversed ? n - 1 - k : k];
    polygon.pts[k] = ProjectVec(v);
    depth += Depth(v);
  }
  polygon.depth = depth / static_cast<float>(n);
  polygon.line = WithAlpha(look.line, LineAlpha(polygon.depth));
  out.push_back(polygon);
}

void AddShape(const Shape & shape, const Frame & frame, const Look & look, std::vector<Polygon> & out)
{
  Vec3 ring0[POLYGON_MAX_POINTS] = {};
  Vec3 ring1[POLYGON_MAX_POINTS] = {};
  const int n = MakeRings(shape, frame, ring0, ring1);

  Vec3 center{0.0f, 0.0f, 0.0f};
  for (int k = 0; k < n; ++k) {
    center.x += ring0[k].x + ring1[k].x;
    center.y += ring0[k].y + ring1[k].y;
    center.z += ring0[k].z + ring1[k].z;
  }
  const float total = static_cast<float>(2 * n);
  center = Vec3{center.x / total, center.y / total, center.z / total};

  AddFace(ring0, n, center, look, out);
  AddFace(ring1, n, center, look, out);
  for (int k = 0; k < n; ++k) {
    const int next = (k + 1) % n;
    const Vec3 side[4] = {ring0[k], ring0[next], ring1[next], ring1[k]};
    AddFace(side, 4, center, look, out);
  }
}

// start から後ろを、奥の面が先になるように並べる（数が少ないので挿入ソート。メモリを確保しない）
void SortByDepth(std::vector<Polygon> & polygons, size_t start)
{
  for (size_t i = start + 1; i < polygons.size(); ++i) {
    const Polygon moving = polygons[i];
    size_t j = i;
    while (j > start && polygons[j - 1].depth < moving.depth) {
      polygons[j] = polygons[j - 1];
      --j;
    }
    polygons[j] = moving;
  }
}

Look MakeLook(const Shape & shape, const Input & in, int leg_index)
{
  PartState state = PartState::OK;
  uint8_t part = PART_BODY;
  switch (shape.role) {
    case Role::BODY:
      part = PART_BODY;
      break;
    case Role::PANEL:
      part = PART_PANEL;
      break;
    case Role::YAW:
      part = static_cast<uint8_t>(Motor::YAW);
      state = in.states[part];
      break;
    case Role::PITCH:
      part = static_cast<uint8_t>(Motor::PITCH);
      state = in.states[part];
      break;
    case Role::LOAD:
      part = static_cast<uint8_t>(Motor::LOAD);
      state = in.states[part];
      break;
    case Role::LEG:
      part = static_cast<uint8_t>(LEG_MOTORS[leg_index]);
      state = in.states[part];
      break;
    case Role::WHEEL:
    default:
      part = static_cast<uint8_t>(WHEEL_MOTORS[leg_index]);
      state = in.states[part];
      break;
  }

  Look look{};
  look.part = part;
  look.line = LineColor(state);
  look.dashed = state == PartState::ERROR;
  switch (shape.paint) {
    case Paint::WHEEL:
      // 前輪（FL、FR）は白、後輪は黒。状態は線の色に出す
      look.fill = leg_index < 2 ?
        WithAlpha(ui_colors::WHITE, FILL_WHEEL_FRONT_ALPHA) : Rgba{0, 0, 0, FILL_WHEEL_REAR_ALPHA};
      break;
    case Paint::LAMP:
      look.fill = WithAlpha(ui_colors::MAIN, FILL_LAMP_ALPHA);
      break;
    case Paint::STATE:
    default:
      look.fill = StateFill(state);
      break;
  }
  return look;
}

template<size_t N>
void AddGroup(
  const Shape (&shapes)[N], const Frame & frame, const Input & in, int leg_index, std::vector<Polygon> & out)
{
  const size_t start = out.size();
  for (const Shape & shape : shapes) {
    AddShape(shape, frame, MakeLook(shape, in, leg_index), out);
  }
  SortByDepth(out, start);
}

// 脚かパネルの 1 組
struct Outer
{
  bool is_leg;
  int index;
  float angle;   // 回したあとの方位
  float key;     // 方位の x の成分。大きいほど奥
  bool far;
};

void AddOuter(const Outer & outer, const Input & in, std::vector<Polygon> & out)
{
  const Frame frame = MakeFrame(outer.angle);
  if (outer.is_leg) {
    AddGroup(robot_shape::LEG, frame, in, outer.index, out);
  } else {
    AddGroup(robot_shape::PANEL, frame, in, 0, out);
  }
}

void AddRing(float radius, bool dashed, std::vector<Segment> & out)
{
  Point previous = ProjectVec(Vec3{radius, 0.0f, 0.0f});
  for (int k = 1; k <= GROUND_RING_SEGMENTS; ++k) {
    const float angle = 2.0f * PI * static_cast<float>(k) / static_cast<float>(GROUND_RING_SEGMENTS);
    const Point next = ProjectVec(Vec3{radius * std::cos(angle), radius * std::sin(angle), 0.0f});
    out.push_back(Segment{previous, next, dashed});
    previous = next;
  }
}

}  // namespace

Point Project(float x, float y, float z)
{
  return ProjectVec(Vec3{x, y, z});
}

void Build(const Input & in, Scene & out)
{
  out.polygons.clear();
  out.ground.clear();

  // 頭の向きが分からないときは、足回りを正面に向けて描く
  const float phi = in.neck_valid ? in.neck_yaw_rad : 0.0f;
  const Frame chassis = MakeFrame(-phi);
  const Frame head = MakeFrame(0.0f);

  // 脚とパネルを、奥から順に並べる
  Outer outers[LEG_COUNT + PANEL_COUNT];
  int outer_count = 0;
  for (int i = 0; i < LEG_COUNT; ++i) {
    const float angle = robot_shape::LEG_AZIMUTH_DEG[i] * DEG_TO_RAD - phi;
    const float key = std::cos(angle);
    outers[outer_count++] = Outer{true, i, angle, key, key > LEG_FAR_THRESHOLD};
  }
  for (int i = 0; i < PANEL_COUNT; ++i) {
    const float angle = robot_shape::PANEL_AZIMUTH_DEG[i] * DEG_TO_RAD - phi;
    const float key = std::cos(angle);
    outers[outer_count++] = Outer{false, i, angle, key, key > PANEL_FAR_THRESHOLD};
  }
  for (int i = 1; i < outer_count; ++i) {
    const Outer moving = outers[i];
    int j = i;
    while (j > 0 && outers[j - 1].key < moving.key) {
      outers[j] = outers[j - 1];
      --j;
    }
    outers[j] = moving;
  }

  // 奥の脚とパネル → 胴体 → 首の台 → 頭 → 手前の脚とパネル
  for (int i = 0; i < outer_count; ++i) {
    if (outers[i].far) {
      AddOuter(outers[i], in, out.polygons);
    }
  }
  AddGroup(robot_shape::BODY, chassis, in, 0, out.polygons);
  AddGroup(robot_shape::YAW_BASE, chassis, in, 0, out.polygons);
  AddGroup(robot_shape::HEAD, head, in, 0, out.polygons);
  for (int i = 0; i < outer_count; ++i) {
    if (!outers[i].far) {
      AddOuter(outers[i], in, out.polygons);
    }
  }

  // 地面の輪と十字。足回りと一緒に回る
  for (float radius : robot_shape::GROUND_RING) {
    AddRing(radius, false, out.ground);
  }
  AddRing(robot_shape::GROUND_RING_DASHED, true, out.ground);
  const float reach = robot_shape::GROUND_RING_DASHED;
  out.ground.push_back(
    Segment{ProjectVec(ToWorld(chassis, -reach, 0.0f, 0.0f)), ProjectVec(ToWorld(chassis, reach, 0.0f, 0.0f)), true});
  out.ground.push_back(
    Segment{ProjectVec(ToWorld(chassis, 0.0f, -reach, 0.0f)), ProjectVec(ToWorld(chassis, 0.0f, reach, 0.0f)), true});

  // 前を示す三角
  out.arrow = in.neck_valid;
  out.arrow_pts[0] = ProjectVec(ToWorld(chassis, robot_shape::ARROW_TIP, 0.0f, 0.0f));
  out.arrow_pts[1] =
    ProjectVec(ToWorld(chassis, robot_shape::ARROW_BASE, robot_shape::ARROW_HALF_WIDTH, 0.0f));
  out.arrow_pts[2] =
    ProjectVec(ToWorld(chassis, robot_shape::ARROW_BASE, -robot_shape::ARROW_HALF_WIDTH, 0.0f));

  // 引き出し線が指す点と、車輪の名札
  const Point chassis_center = ProjectVec(Vec3{0.0f, 0.0f, robot_shape::WHEEL_CENTER_Z});
  for (int i = 0; i < LEG_COUNT; ++i) {
    const Frame frame = MakeFrame(robot_shape::LEG_AZIMUTH_DEG[i] * DEG_TO_RAD - phi);
    const size_t wheel = static_cast<size_t>(WHEEL_MOTORS[i]);
    const size_t leg = static_cast<size_t>(LEG_MOTORS[i]);
    out.anchors[wheel] =
      ProjectVec(ToWorld(frame, robot_shape::ANCHOR_WHEEL_RHO, 0.0f, robot_shape::ANCHOR_WHEEL_Z));
    out.anchors[leg] = ProjectVec(ToWorld(frame, robot_shape::ANCHOR_LEG_RHO, 0.0f, robot_shape::ANCHOR_LEG_Z));

    // 名札は、車輪の中心から、画面の上で外向きに離して置く
    const Point wheel_center =
      ProjectVec(ToWorld(frame, robot_shape::WHEEL_CENTER_RHO, 0.0f, robot_shape::WHEEL_CENTER_Z));
    float dx = wheel_center.x - chassis_center.x;
    float dy = wheel_center.y - chassis_center.y;
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length > 0.001f) {
      dx /= length;
      dy /= length;
    } else {
      dx = 0.0f;
      dy = 1.0f;
    }
    Label & label = out.labels[i];
    label.center = Point{wheel_center.x + dx * LABEL_OFFSET_PX, wheel_center.y + dy * LABEL_OFFSET_PX};
    if (label.center.x < LABEL_X_MIN) {
      label.center.x = LABEL_X_MIN;
    } else if (label.center.x > LABEL_X_MAX) {
      label.center.x = LABEL_X_MAX;
    }
    if (label.center.y > LABEL_Y_MAX) {
      label.center.y = LABEL_Y_MAX;
    }
    label.text = WHEEL_NAMES[i];
    label.front = i < 2;
    label.state = in.states[wheel];
  }
  out.anchors[static_cast<size_t>(Motor::YAW)] = ProjectVec(
    ToWorld(chassis, robot_shape::ANCHOR_YAW[0], robot_shape::ANCHOR_YAW[1], robot_shape::ANCHOR_YAW[2]));
  out.anchors[static_cast<size_t>(Motor::PITCH)] = ProjectVec(
    Vec3{robot_shape::ANCHOR_PITCH[0], robot_shape::ANCHOR_PITCH[1], robot_shape::ANCHOR_PITCH[2]});
  out.anchors[static_cast<size_t>(Motor::LOAD)] = ProjectVec(
    Vec3{robot_shape::ANCHOR_LOAD[0], robot_shape::ANCHOR_LOAD[1], robot_shape::ANCHOR_LOAD[2]});
}

Input Sanitize(const Input & in)
{
  Input out = in;
  if (!std::isfinite(out.neck_yaw_rad)) {
    out.neck_valid = false;
    out.neck_yaw_rad = 0.0f;
  }
  return out;
}

}  // namespace robot_view
