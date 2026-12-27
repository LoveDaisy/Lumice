#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <future>
#include <limits>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "analytic/discovery.hpp"
#include "analytic/lamp_outline.hpp"

namespace lumice::analytic {
namespace {

constexpr double kN = 1.31;
constexpr double kDeg = math::kDegreeToRadD;

struct Crystal {
  FaceNormalTable normals;
  FacePolygonTable polygons;
  explicit Crystal(double height = 1, bool pyramid = false) {
    LUMICE_ANALYTIC_Crystal crystal{};
    crystal.kind = LUMICE_ANALYTIC_CRYSTAL_PRISM;
    crystal.height = height;
    if (pyramid) {
      crystal.kind = LUMICE_ANALYTIC_CRYSTAL_PYRAMID;
      crystal.upper_h = .5;
      crystal.lower_h = .5;
      crystal.upper_wedge_deg = 28;
      crystal.lower_wedge_deg = 28;
    }
    for (double& d : crystal.face_distance) {
      d = 1;
    }
    EXPECT_EQ(BuildFaceNormals(crystal, &normals, &polygons), Status::kOk);
  }
  std::vector<int> Slots(const std::vector<int>& faces) const {
    std::vector<int> slots(faces.size());
    EXPECT_EQ(ResolveFaceSequence(normals, faces.data(), static_cast<int>(faces.size()), slots.data()), Status::kOk);
    return slots;
  }
};

struct Case {
  std::vector<int> faces;
  LampLaw law;
  double altitude;
  LampOutlineOptions options;
};

LampLaw Fixed(double x, double y, double z) {
  return { false, { x, y, z }, 1 };
}
LampLaw Spinning(double x, double y, double z, double cosine) {
  return { true, { x, y, z }, cosine, std::sqrt(1 - cosine * cosine) };
}
const LampLaw kPlate = Fixed(0, 0, 1), kParry = Fixed(1, 0, 0);
const LampLaw kColumn = Spinning(0, 0, 1, 0), kTilted = Spinning(0, 0, 1, 0.5), kLowitz = Spinning(0, 1, 0, 0);

LampOutlineOptions Unbounded() {
  LampOutlineOptions options;
  options.finite_faces = false;
  return options;
}

struct Traced {
  double lamp[3];
  std::vector<int> slots;
  LampOutline outline;
};
Traced Trace(const Crystal& crystal, const Case& c) {
  Traced out;
  AltAzDegToSky(c.altitude, 0, out.lamp);
  out.slots = crystal.Slots(c.faces);
  out.outline = TraceLampOutline(crystal.normals, crystal.polygons, out.slots.data(),
                                 static_cast<int>(out.slots.size()), kN, c.law, out.lamp, c.options);
  return out;
}

std::vector<Case> Cases() {
  return { { { 3, 5 }, kPlate, 10, {} },
           { { 1, 3 }, kPlate, 25, {} },
           { { 3, 5, 6, 8 }, kParry, 34.5, Unbounded() },
           { { 3, 5 }, kColumn, 10, {} },
           { { 3, 1, 5, 8 }, kColumn, 34.5, {} },
           { { 4, 6 }, kLowitz, 10.5, {} },
           { { 3, 1, 5, 8 }, kLowitz, 20, Unbounded() },
           { { 3, 5 }, kTilted, 15, Unbounded() },
           { { 3, 4, 5 }, kLowitz, 10.5, Unbounded() },
           { { 1, 3 }, kColumn, -20, Unbounded() } };
}

// One ray by hand, with the eye at the origin: refraction, mirror images, refraction.
bool Send(const Crystal& crystal, const std::vector<int>& slots, const double pose[9], const double place[3],
          const double lamp[3], double out[3], std::vector<std::array<double, 3>>* legs = nullptr) {
  double world[] = { place[0] - lamp[0], place[1] - lamp[1], place[2] - lamp[2] }, d[3];
  so3::Normalize3(world);
  for (int j = 0; j < 3; ++j) {
    d[j] = pose[j] * world[0] + pose[3 + j] * world[1] + pose[6 + j] * world[2];
  }
  const double* face = crystal.normals.normal[slots.front()];
  double cosine = -so3::Dot3(d, face);
  if (!(cosine > 0)) {
    return false;
  }
  const double entry = cosine / kN - std::sqrt(1 - (1 - cosine * cosine) / (kN * kN));
  for (int i = 0; i < 3; ++i) {
    d[i] = d[i] / kN + entry * face[i];
  }
  if (legs) {
    legs->push_back({ d[0], d[1], d[2] });
  }
  for (size_t k = 1; k + 1 < slots.size(); ++k) {
    face = crystal.normals.normal[slots[k]];
    cosine = so3::Dot3(d, face);
    if (!(cosine > 0)) {
      return false;
    }
    for (int i = 0; i < 3; ++i) {
      d[i] -= 2 * cosine * face[i];
    }
    if (legs) {
      legs->push_back({ d[0], d[1], d[2] });
    }
  }
  face = crystal.normals.normal[slots.back()];
  cosine = so3::Dot3(d, face);
  const double leaving = 1 - kN * kN * (1 - cosine * cosine);
  if (!(cosine > 0) || !(leaving > 0)) {
    return false;
  }
  for (int i = 0; i < 3; ++i) {
    d[i] = kN * d[i] + (std::sqrt(leaving) - kN * cosine) * face[i];
  }
  for (int i = 0; i < 3; ++i) {
    out[i] = so3::Dot3(pose + 3 * i, d);
  }
  return true;
}


// Independent forward finite-face reconstruction. Map the entry polygon to each requested
// contact plane, clipping flight times and every crystal half-space there. This uses neither
// Corridor's unfolded projected polygon nor its separating-axis margin.
double ForwardArea(const Crystal& crystal, const std::vector<int>& slots, const double u[3]) {
  const double origin[]{ 0, 0, 0 }, identity[]{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };
  double out[3];
  std::vector<std::array<double, 3>> legs;
  if (!Send(crystal, slots, identity, origin, u, out, &legs)) {
    return 0;
  }
  using Vertex = std::array<double, 3>;
  std::vector<Vertex> polygon;
  for (int i = 0; i < crystal.polygons.corner_cnt[slots[0]]; ++i) {
    const auto* p = crystal.polygons.corner[slots[0]][i];
    polygon.push_back({ p[0], p[1], p[2] });
  }
  const auto clip = [&](auto margin) {
    std::vector<Vertex> next;
    if (polygon.empty()) {
      return;
    }
    Vertex a = polygon.back();
    double fa = margin(a);
    for (const auto& b : polygon) {
      const double fb = margin(b);
      if ((fa > 0) != (fb > 0)) {
        const double t = fa / (fa - fb);
        next.push_back({ a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]), a[2] + t * (b[2] - a[2]) });
      }
      if (fb >= 0) {
        next.push_back(b);
      }
      a = b;
      fa = fb;
    }
    polygon = std::move(next);
  };
  for (size_t step = 1; step < slots.size() && !polygon.empty(); ++step) {
    const auto* n = crystal.normals.normal[slots[step]];
    const double plane = so3::Dot3(n, crystal.polygons.corner[slots[step]][0]);
    const auto& d = legs[step - 1];
    const double denominator = so3::Dot3(n, d.data());
    if (!(denominator > 0)) {
      return 0;
    }
    const auto time = [&](const Vertex& p) { return (plane - so3::Dot3(n, p.data())) / denominator; };
    clip(time);
    for (auto& p : polygon) {
      const double t = time(p);
      for (int j = 0; j < 3; ++j) {
        p[j] += t * d[j];
      }
    }
    for (int f = 0; f < crystal.normals.slot_cnt; ++f) {
      if (!crystal.normals.present[f] || f == slots[step]) {
        continue;
      }
      const auto* fn = crystal.normals.normal[f];
      const double fp = so3::Dot3(fn, crystal.polygons.corner[f][0]);
      clip([&](const Vertex& p) { return fp - so3::Dot3(fn, p.data()); });
    }
  }
  double area[3]{};
  for (size_t i = 0; i < polygon.size(); ++i) {
    double cross[3];
    so3::Cross3(polygon[i].data(), polygon[(i + 1) % polygon.size()].data(), cross);
    for (int j = 0; j < 3; ++j) {
      area[j] += cross[j] / 2;
    }
  }
  return so3::Norm3(area);
}

// Rotates x about the unit vector axis.
void Turned(const double axis[3], double angle, double x[3]) {
  double side[3];
  so3::Cross3(axis, x, side);
  const double along = so3::Dot3(axis, x), c = std::cos(angle), s = std::sin(angle);
  for (int i = 0; i < 3; ++i) {
    x[i] = c * x[i] + s * side[i] + (1 - c) * along * axis[i];
  }
}

double Gap(const LampNode& n, const double lamp[3]) {
  const double way[] = { n.distance * n.sky[0] - lamp[0], n.distance * n.sky[1] - lamp[1],
                         n.distance * n.sky[2] - lamp[2] };
  return so3::Norm3(way);
}

TEST(LampOutline, EveryNodeSendsTheLampsLightToTheEye) {
  const Crystal crystal;
  for (const Case& c : Cases()) {
    const auto traced = Trace(crystal, c);
    EXPECT_EQ(traced.outline.status, BoundaryStatus::kSampled);
    EXPECT_FALSE(traced.outline.collapsed);
    double worst = 0, law = 0;
    size_t nodes = 0, lost = 0, skipped = 0;
    for (const auto& line : traced.outline.lines) {
      EXPECT_GE(line.nodes.size(), 2u);
      for (const auto& n : line.nodes) {
        if (Gap(n, traced.lamp) < 1e-3) {
          ++skipped;
          continue;  // the lamp itself: no direction to speak of
        }
        const double place[] = { n.distance * n.sky[0], n.distance * n.sky[1], n.distance * n.sky[2] };
        double out[3];
        ++nodes;
        if (!Send(crystal, traced.slots, n.pose, place, traced.lamp, out)) {
          ++lost;
          continue;
        }
        const double back[] = { -out[0], -out[1], -out[2] };
        worst = std::max(worst, so3::AngleBetween(back, n.sky));
        law = std::max(law, std::fabs(so3::Dot3(n.pose + 6, c.law.axis) - c.law.cosine));
      }
    }
    EXPECT_GT(nodes, 200u);
    EXPECT_EQ(lost, 0u);
    EXPECT_LT(worst, 1e-6);
    EXPECT_LT(law, 1e-9);
    std::printf(
        "LAMP_OPTICS faces=%zu altitude=%.17g nodes=%zu lost=%zu skipped_lamp=%zu ray_error=%.17g law_error=%.17g\n",
        c.faces.size(), c.altitude, nodes, lost, skipped, worst, law);
  }
}

// Holding the sight line, no turn the law allows and no slide along it moves the light across one
// direction. That is what a fold is, whatever the formula that found it.
std::optional<double> Flatness(const Crystal& crystal, const Traced& traced, const LampLaw& law, const LampNode& n,
                               double stretch) {
  constexpr double kStep = 1e-6;
  double across[2][3];
  const double pick[] = { std::fabs(n.sky[2]) < 0.8 ? 0.0 : 1.0, 0, std::fabs(n.sky[2]) < 0.8 ? 1.0 : 0.0 };
  so3::Cross3(n.sky, pick, across[0]);
  so3::Normalize3(across[0]);
  so3::Cross3(n.sky, across[0], across[1]);
  double sums[3] = {};
  for (int knob = 0; knob < (law.spins ? 3 : 2); ++knob) {
    double side[2][3];
    for (int s = 0; s < 2; ++s) {
      const double by = s == 0 ? -kStep : kStep;
      double pose[9], place[3];
      std::copy_n(n.pose, 9, pose);
      const double up[] = { 0, 0, 1 };
      if (knob == 0) {
        for (int j = 0; j < 3; ++j) {
          double column[] = { pose[j], pose[3 + j], pose[6 + j] };
          Turned(up, by, column);
          for (int i = 0; i < 3; ++i) {
            pose[3 * i + j] = column[i];
          }
        }
      } else if (knob == 2) {
        for (int i = 0; i < 3; ++i) {
          Turned(law.axis, by, pose + 3 * i);
        }
      }
      for (int i = 0; i < 3; ++i) {
        place[i] = stretch * n.distance * (1 + (knob == 1 ? by : 0)) * n.sky[i];
      }
      if (!Send(crystal, traced.slots, pose, place, traced.lamp, side[s])) {
        return std::nullopt;
      }
    }
    double moved[2] = {};
    for (int i = 0; i < 3; ++i) {
      moved[0] += (side[1][i] - side[0][i]) / (2 * kStep) * across[0][i];
      moved[1] += (side[1][i] - side[0][i]) / (2 * kStep) * across[1][i];
    }
    sums[0] += moved[0] * moved[0];
    sums[1] += moved[1] * moved[1];
    sums[2] += moved[0] * moved[1];
  }
  const double trace = sums[0] + sums[1];
  return std::sqrt(std::max(0.0, sums[0] * sums[1] - sums[2] * sums[2])) / trace;
}

TEST(LampOutline, FoldsAreWhereTheImageStopsMovingAcross) {
  const Crystal crystal;
  size_t folds = 0;
  for (const Case& c : Cases()) {
    const auto traced = Trace(crystal, c);
    std::vector<double> at, beside;
    for (const auto& line : traced.outline.lines) {
      if (line.kind != LampLineKind::kFold) {
        continue;
      }
      for (const auto& n : line.nodes) {
        if (Gap(n, traced.lamp) < 0.02 || n.distance < 0.02 || n.distance > 20) {
          continue;
        }
        const auto here = Flatness(crystal, traced, c.law, n, 1), there = Flatness(crystal, traced, c.law, n, 1.2);
        if (here && there) {
          at.push_back(*here);
          beside.push_back(*there);
        }
      }
    }
    if (at.empty()) {
      continue;
    }
    folds += at.size();
    std::sort(at.begin(), at.end());
    std::sort(beside.begin(), beside.end());
    EXPECT_LT(at[at.size() * 95 / 100], 1e-4);
    EXPECT_GT(beside[beside.size() / 2], 1e-3);
    std::printf("LAMP_FOLD faces=%zu samples=%zu rank_p95=%.17g displaced_median=%.17g\n", c.faces.size(), at.size(),
                at[at.size() * 95 / 100], beside[beside.size() / 2]);
  }
  EXPECT_GT(folds, 1000u);
}

// Altitude and azimuth of the direction v from the eye, for a crystal whose vertical is e: finds the
// place on the sight line by Newton's method, where the outline uses a quadratic.
bool Look(const double u[3], const double v[3], const double e[3], double altitude_sine, double k, double out[2]) {
  double way[3];
  for (int i = 0; i < 20; ++i) {
    const auto height = [&](double x) {
      for (int j = 0; j < 3; ++j) {
        way[j] = u[j] + x * v[j];
      }
      return so3::Dot3(way, e) / so3::Norm3(way) - altitude_sine;
    };
    const double step = 1e-6 * (1 + k), slope = (height(k + step) - height(k - step)) / (2 * step);
    const double shift = height(k) / slope;
    k -= shift;
    if (!std::isfinite(k) || k <= 0) {
      return false;
    }
    if (std::fabs(shift) < 1e-13 * (1 + k)) {
      break;
    }
  }
  double turn[3];
  so3::Cross3(way, v, turn);
  const double up = so3::Dot3(v, e);
  out[0] = std::asin(up);
  out[1] = std::atan2(so3::Dot3(e, turn), so3::Dot3(way, v) - so3::Dot3(way, e) * up);
  return true;
}

// With two free angles a condition that ends the path holds on a surface of states. Its image is
// drawn out by turning the vertical, and the outline touches every one of those curves.
TEST(LampOutline, EndsTouchTheCurvesTheyEnvelop) {
  const Crystal crystal;
  std::vector<double> wall_miss;
  size_t checked = 0;
  for (Case c : Cases()) {
    if (!c.law.spins) {
      continue;
    }
    c.options.max_step = 0.02 * kDeg;
    c.options.max_sky_step = 0.05 * kDeg;
    const auto traced = Trace(crystal, c);
    std::vector<double> miss;
    for (const auto& line : traced.outline.lines) {
      if (line.kind == LampLineKind::kFold || line.kind == LampLineKind::kCorner) {
        continue;
      }
      for (size_t k = 1; k + 1 < line.nodes.size(); ++k) {
        const LampNode &a = line.nodes[k - 1], &n = line.nodes[k], &b = line.nodes[k + 1];
        const double gap = Gap(n, traced.lamp);
        if (gap < 0.02 || n.distance < 0.02 || n.distance > 20 || std::fabs(n.sky[2]) > 0.98) {
          continue;
        }
        double v[3], side[2][2];
        for (int j = 0; j < 3; ++j) {
          v[j] = n.pose[j] * n.sky[0] + n.pose[3 + j] * n.sky[1] + n.pose[6 + j] * n.sky[2];
        }
        bool found = true;
        for (int s = 0; s < 2 && found; ++s) {
          double e[] = { n.pose[6], n.pose[7], n.pose[8] };
          Turned(c.law.axis, s == 0 ? -1e-6 : 1e-6, e);
          found = Look(n.u, v, e, traced.lamp[2], n.distance / gap, side[s]);
        }
        const double flat = std::sqrt(1 - n.sky[2] * n.sky[2]);
        const double turned[] = { side[1][0] - side[0][0],
                                  std::remainder(side[1][1] - side[0][1], 2 * math::kPiD) * flat };
        const double run[] = {
          std::asin(b.sky[2]) - std::asin(a.sky[2]),
          std::remainder(std::atan2(b.sky[1], b.sky[0]) - std::atan2(a.sky[1], a.sky[0]), 2 * math::kPiD) * flat
        };
        const double lengths = std::hypot(turned[0], turned[1]) * std::hypot(run[0], run[1]);
        if (found && std::hypot(turned[0], turned[1]) > 2e-8 && std::hypot(run[0], run[1]) > 1e-6) {
          const double error = std::fabs(turned[0] * run[1] - turned[1] * run[0]) / lengths;
          miss.push_back(error);
          if (line.kind == LampLineKind::kCorridorWall) {
            wall_miss.push_back(error);
          }
        }
      }
    }
    if (miss.empty()) {
      continue;
    }
    checked += miss.size();
    std::sort(miss.begin(), miss.end());
    EXPECT_LT(miss[miss.size() / 2], 2e-3);
    EXPECT_LT(miss[miss.size() * 95 / 100], 0.05);
    std::printf("LAMP_TANGENCY faces=%zu samples=%zu median=%.17g p95=%.17g\n", c.faces.size(), miss.size(),
                miss[miss.size() / 2], miss[miss.size() * 95 / 100]);
  }
  EXPECT_GT(checked, 5000u);
  ASSERT_GT(wall_miss.size(), 100u);
  std::sort(wall_miss.begin(), wall_miss.end());
  EXPECT_LT(wall_miss[wall_miss.size() / 2], 2e-3);
  EXPECT_LT(wall_miss[wall_miss.size() * 95 / 100], .05);
  std::printf("LAMP_WALL_TANGENCY samples=%zu median=%.17g p95=%.17g\n", wall_miss.size(),
              wall_miss[wall_miss.size() / 2], wall_miss[wall_miss.size() * 95 / 100]);
}

TEST(LampOutline, CornersKeepOneRayThatMeetsTwoConditions) {
  const Crystal crystal;
  size_t corners = 0;
  for (Case c : Cases()) {
    c.options.finite_faces = false;
    const auto traced = Trace(crystal, c);
    for (const auto& line : traced.outline.lines) {
      if (line.kind != LampLineKind::kCorner) {
        continue;
      }
      EXPECT_TRUE(c.law.spins);
      ++corners;
      double moved = 0;
      for (const auto& n : line.nodes) {
        moved = std::max(moved, so3::AngleBetween(n.u, line.nodes.front().u));
      }
      EXPECT_LT(moved, 1e-9);
      const double identity[]{ 1, 0, 0, 0, 1, 0, 0, 0, 1 }, origin[]{ 0, 0, 0 };
      double outgoing[3];
      std::vector<std::array<double, 3>> legs;
      if (!Send(crystal, traced.slots, identity, origin, line.nodes.front().u, outgoing, &legs)) {
        ADD_FAILURE() << "corner lacks an approaching optical ray";
        continue;
      }
      const int last = static_cast<int>(traced.slots.size()) - 1;
      int met = std::fabs(so3::Dot3(legs.back().data(), crystal.normals.normal[traced.slots.back()]) -
                          std::sqrt(1 - 1 / (kN * kN))) < 1e-5;
      met += std::fabs(so3::Dot3(line.nodes.front().u, crystal.normals.normal[traced.slots.front()])) < 1e-5;
      for (int k = 1; k < last; ++k) {
        met += std::fabs(so3::Dot3(legs[k - 1].data(), crystal.normals.normal[traced.slots[k]])) < 1e-5;
      }
      EXPECT_GE(met, 2);
    }
  }
  EXPECT_GT(corners, 10u);
}

// For support directions outside the image, extrema lie on its critical images
// or on the near-eye / lamp-location limits. Each scene is an independent case.
class LampContainment : public ::testing::TestWithParam<int> {};
TEST_P(LampContainment, HoldsTheLightOfRandomCrystals) {
  static_assert(kN * kN < 2, "two-face image must stay within the lamp hemisphere");
  std::mt19937 random(20261225);
  std::uniform_real_distribution<double> part(0, 1);
  const std::vector<Case> scenes{ { { 3, 5 }, kPlate, 10, {} },     { { 3, 5 }, kColumn, 10, {} },
                                  { { 1, 3 }, kColumn, 25, {} },    { { 4, 6 }, kLowitz, 10.5, {} },
                                  { { 13, 25 }, kColumn, -20, {} }, { { 13, 15 }, kLowitz, 20, {} } };
  const auto& c = scenes.at(static_cast<size_t>(GetParam()));
  const bool pyramid = GetParam() >= 4;
  const Crystal crystal(pyramid ? .5 : 1, pyramid);
  const auto traced = Trace(crystal, c);

  constexpr int kWays = 24;
  double ways[kWays][3], line[kWays], light[kWays], eye[kWays];  // farthest along each way, as a cosine
  // Two refracting faces turn a ray by at most 2*acos(1/n)<90 degrees.
  // The lamp direction is a positive combination of u and v, so every sky
  // image lies in the lamp's positive hemisphere. These support directions
  // are provably OUTSIDE it: an interior sky point cannot maximize them.
  if (c.faces.size() != 2) {
    ADD_FAILURE() << "support bound requires two refracting faces";
    return;
  }
  double cap_x[3], cap_y[3];
  const double up[]{ 0, 0, 1 };
  so3::Cross3(traced.lamp, up, cap_x);
  so3::Normalize3(cap_x);
  so3::Cross3(traced.lamp, cap_x, cap_y);
  for (int w = 0; w < kWays; ++w) {
    const double z = .025 + .95 * (w + .5) / kWays;
    for (int j = 0; j < 3; ++j) {
      ways[w][j] =
          -z * traced.lamp[j] + std::sqrt(1 - z * z) * (std::cos(2.4 * w) * cap_x[j] + std::sin(2.4 * w) * cap_y[j]);
    }
    EXPECT_LT(so3::Dot3(ways[w], traced.lamp), 0);
    line[w] = light[w] = eye[w] = -2;
  }
  const auto reach = [&](const double sky[3], double top[kWays]) {
    for (int w = 0; w < kWays; ++w) {
      top[w] = std::max(top[w], so3::Dot3(ways[w], sky));
    }
  };
  for (const auto& l : traced.outline.lines) {
    for (const auto& n : l.nodes) {
      reach(n.sky, line);
    }
  }
  double side[2][3];
  const double pick[] = { std::fabs(c.law.axis[0]) < 0.6 ? 1.0 : 0.0, std::fabs(c.law.axis[0]) < 0.6 ? 0.0 : 1.0, 0 };
  so3::Cross3(c.law.axis, pick, side[0]);
  so3::Normalize3(side[0]);
  so3::Cross3(c.law.axis, side[0], side[1]);
  size_t seen = 0;
  for (int trial = 0; trial < 400000; ++trial) {
    // Any direction to the lamp and any allowed vertical; then the place that suits the lamp.
    const double spin = 2 * math::kPiD * part(random), z = 2 * part(random) - 1, turn = 2 * math::kPiD * part(random);
    const double u[] = { std::sqrt(1 - z * z) * std::cos(turn), std::sqrt(1 - z * z) * std::sin(turn), z };
    const double body[] = { -u[0], -u[1], -u[2] };
    if (!(ForwardArea(crystal, traced.slots, u) > 1e-16)) {
      continue;
    }
    double e[3], out[3];
    const double sine = std::sqrt(1 - c.law.cosine * c.law.cosine);
    for (int i = 0; i < 3; ++i) {
      e[i] = c.law.cosine * c.law.axis[i] + sine * (std::cos(spin) * side[0][i] + std::sin(spin) * side[1][i]);
    }
    const double origin[] = { 0, 0, 0 }, unit[] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    if (!Send(crystal, traced.slots, unit, origin, u, out)) {
      continue;
    }
    const double v[] = { -out[0], -out[1], -out[2] };
    double before = so3::Dot3(e, u) - traced.lamp[2];
    for (int k = 1; k <= 60; ++k) {  // every sign change of the lamp's height along the sight line
      const double x = std::tan(k * math::kPiD / 122), way[] = { u[0] + x * v[0], u[1] + x * v[1], u[2] + x * v[2] };
      const double height = so3::Dot3(e, way) / so3::Norm3(way) - traced.lamp[2];
      double seen_at[2];
      if ((height > 0) != (before > 0) && Look(u, v, e, traced.lamp[2], x, seen_at)) {
        const double sky[] = { std::cos(seen_at[0]) * std::cos(seen_at[1]), std::cos(seen_at[0]) * std::sin(seen_at[1]),
                               std::sin(seen_at[0]) };
        reach(sky, light);
        ++seen;
      }
      before = height;
    }
  }
  EXPECT_GT(seen, 300u);
  // At the eye the lamp is a sun: the same directions with the lamp in place of the way to it.
  for (int trial = 0; trial < 400000; ++trial) {
    double pose[9], up[3];
    const double spin = 2 * math::kPiD * part(random), turn = 2 * math::kPiD * part(random);
    const double sine = std::sqrt(1 - c.law.cosine * c.law.cosine);
    for (int i = 0; i < 3; ++i) {
      up[i] = c.law.cosine * c.law.axis[i] + sine * (std::cos(spin) * side[0][i] + std::sin(spin) * side[1][i]);
    }
    double x[3], y[3];
    so3::Cross3(up, std::fabs(up[0]) < 0.6 ? side[0] : side[1], x);
    if (so3::Norm3(x) < 1e-3) {
      continue;
    }
    so3::Normalize3(x);
    so3::Cross3(up, x, y);
    for (int j = 0; j < 3; ++j) {
      pose[j] = std::cos(turn) * x[j] - std::sin(turn) * y[j];
      pose[3 + j] = std::sin(turn) * x[j] + std::cos(turn) * y[j];
      pose[6 + j] = up[j];
    }
    const double origin[] = { 0, 0, 0 };
    double body[3], out[3];
    for (int j = 0; j < 3; ++j) {
      body[j] = -(pose[j] * traced.lamp[0] + pose[3 + j] * traced.lamp[1] + pose[6 + j] * traced.lamp[2]);
    }
    const double u[]{ -body[0], -body[1], -body[2] };
    if (ForwardArea(crystal, traced.slots, u) > 1e-16 && Send(crystal, traced.slots, pose, origin, traced.lamp, out)) {
      const double sky[] = { -out[0], -out[1], -out[2] };
      reach(sky, eye);
    }
  }
  int asked = 0;
  double largest_excess = -2;
  for (int w = 0; w < kWays; ++w) {
    ++asked;
    const double bound = std::max({ line[w], eye[w], so3::Dot3(ways[w], traced.lamp) });
    largest_excess = std::max(largest_excess, light[w] - bound);
    EXPECT_LT(light[w], bound + 1e-4);
  }
  EXPECT_GT(asked, 15);
  std::printf("LAMP_MC pyramid=%d faces=%zu seen=%zu supports=%d largest_cosine_excess=%.17g\n",
              crystal.normals.slot_cnt > 8, c.faces.size(), seen, asked, largest_excess);
}

std::string ContainmentName(const ::testing::TestParamInfo<int>& info) {
  const char* names[]{ "Plate35", "Column35", "Column13", "Lowitz46", "PyramidColumn1325", "PyramidLowitz1315" };
  return names[info.param];
}
INSTANTIATE_TEST_SUITE_P(PrismAndPyramid, LampContainment, ::testing::Range(0, 6), ContainmentName);

TEST(LampOutline, LawOfTheUsualOrientations) {
  LampLaw law;
  ASSERT_TRUE(LampLawOf(PoseManifold::Plate(), &law));
  EXPECT_FALSE(law.spins);
  EXPECT_NEAR(law.axis[2], 1, 1e-12);
  ASSERT_TRUE(LampLawOf(PoseManifold::Column(), &law));
  EXPECT_TRUE(law.spins);
  EXPECT_NEAR(law.axis[2], 1, 1e-12);
  EXPECT_NEAR(law.cosine, 0, 1e-12);
  EXPECT_FALSE(LampLawOf(PoseManifold{}, &law));  // three free angles: the outline is not a curve
  PoseManifold still = PoseManifold::Plate();
  still.axes[PoseManifold::kAxisAzimuth] = PoseAxis::PinnedRad(0.0);
  EXPECT_FALSE(LampLawOf(still, &law));
  PoseManifold part = PoseManifold::Column();
  part.axes[PoseManifold::kAxisRoll] = PoseAxis::FreeRad(0.0, 1.0, false);
  EXPECT_FALSE(LampLawOf(part, &law));
  EXPECT_FALSE(LampLawOf(PoseManifold::Plate(), nullptr));
}

TEST(LampOutline, ReportsLightThatFillsNoAreaAndUnfinishedWork) {
  const Crystal crystal;
  const auto straight = Trace(crystal, { { 1, 2 }, kPlate, 20, {} });
  EXPECT_EQ(straight.outline.status, BoundaryStatus::kSampled);
  EXPECT_TRUE(straight.outline.collapsed);
  EXPECT_TRUE(straight.outline.lines.empty());
  const auto dark = Trace(crystal, { { 3, 5, 6, 8 }, kParry, 34.5, {} });  // no straight way through this crystal
  EXPECT_FALSE(dark.outline.collapsed);
  EXPECT_TRUE(dark.outline.lines.empty());
  Case small{ { 3, 5 }, kColumn, 10, {} };
  small.options.max_evaluations = 1000;
  EXPECT_EQ(Trace(crystal, small).outline.status, BoundaryStatus::kBudget);
  EXPECT_EQ(Trace(crystal, { { 3, 5 }, kColumn, 90, {} }).outline.status, BoundaryStatus::kInvalidInput);
  EXPECT_EQ(Trace(crystal, { { 3 }, kColumn, 10, {} }).outline.status, BoundaryStatus::kInvalidInput);
  small.options = {};
  small.options.max_step = 0;
  EXPECT_EQ(Trace(crystal, small).outline.status, BoundaryStatus::kInvalidInput);
}


TEST(LampOutline, DistanceRootsKeepAlgebraicMultiplicityAndPhysicalSignSeparate) {
  const auto equal = lamp_detail::SolveDistance(.3, -.2, .1, 0);
  ASSERT_EQ(equal.count, 1);
  EXPECT_NEAR(equal.values[0], 1.5, 1e-15);
  const auto continuum = lamp_detail::SolveDistance(0, 0, -.5, 0);
  EXPECT_TRUE(continuum.continuum);
  EXPECT_EQ(continuum.count, 0);
  EXPECT_FALSE(lamp_detail::SolveDistance(.2, 0, 0, 0).continuum);
  for (double scale : { 1.0, 1e-6, 1e-12, 1e-150, 1e-250 }) {
    const auto roots = lamp_detail::SolveDistance(.2 * scale, .2 * scale, -.5, .3 * scale);
    if (roots.count != 2) {
      ADD_FAILURE() << "distinct height roots were lost";
      continue;
    }
    EXPECT_GT(roots.values[0], 0);
    EXPECT_GT(roots.values[1], 0);
    EXPECT_GT(std::fabs(roots.values[1] - roots.values[0]), 1);
    for (double k : roots.values) {
      const double height = (.2 + k * .2) / std::sqrt(1 + k * k - k);
      EXPECT_NEAR(height, .3, 1e-14);
    }
  }
  const auto tangent = lamp_detail::SolveDistance(.25, .25, -.5, .5);
  ASSERT_EQ(tangent.count, 1);
  EXPECT_DOUBLE_EQ(tangent.values[0], 1);
  const auto linear = lamp_detail::SolveDistance(.1, .3, .1, .3);
  ASSERT_EQ(linear.count, 1);
  EXPECT_NEAR(linear.values[0], .08 / .042, 1e-14);
  const auto wrong = lamp_detail::SolveDistance(.2, .2, -.5, -.3);
  ASSERT_EQ(wrong.count, 2);
  EXPECT_TRUE(std::isnan(wrong.values[0]));
  EXPECT_TRUE(std::isnan(wrong.values[1]));
}

TEST(LampOutline, TinySignedHeightsSelectThePhysicalMixedSignSlotBeforeRounding) {
  for (double magnitude : { 1e-6, 1e-20, 1e-150, 1e-250 }) {
    for (double sign : { -1., 1. }) {
      for (double direction : { -1., 1. }) {
        const double s = direction * .5, z = -s, h = sign * magnitude;
        const auto roots = lamp_detail::SolveDistance(s, z, 0, h);
        EXPECT_EQ(roots.count, 2);
        const int physical = sign == direction ? 0 : 1;
        EXPECT_GT(roots.values[physical], 0);
        EXPECT_TRUE(std::isnan(roots.values[1 - physical]));
        if (magnitude < 1e-10) {
          EXPECT_DOUBLE_EQ(roots.values[physical], 1);
        }
      }
    }
  }
}

TEST(LampOutline, SignedZeroCoefficientKeepsTheQuadraticSlotSign) {
  for (double height : { -1e-20, 1e-20 }) {
    const auto roots = lamp_detail::SolveDistance(-0., -.5, 0, height);
    int positive = 0;
    for (int k = 0; k < roots.count; ++k) {
      positive += std::isfinite(roots.values[k]) && roots.values[k] > 0;
    }
    EXPECT_EQ(positive, height < 0 ? 1 : 0);
  }
}

TEST(LampOutline, TinyEntryHeightKeepsRepresentableTinyPositiveDistance) {
  for (double magnitude : { 1e-20, 1e-150, 1e-250 }) {
    for (double direction : { -1., 1. }) {
      for (double sign : { -1., 1. }) {
        for (double entry_fraction : { 0., .1, -.1, .25, -.25 }) {
          const double h = sign * magnitude, z = direction * .5, s = entry_fraction * h;
          const auto roots = lamp_detail::SolveDistance(s, z, 0, h);
          EXPECT_EQ(roots.count, 2);
          EXPECT_TRUE(std::isnan(roots.values[0]));
          if (direction == sign) {
            const double k = roots.values[1];
            EXPECT_NEAR(k / magnitude, 2 * (1 - entry_fraction), 1e-14);
            // Evaluate the original signed height equation, without squared heights.
            EXPECT_NEAR((s / h + (k / h) * z) / std::hypot(1., k), 1, 1e-14);
          } else {
            EXPECT_TRUE(std::isnan(roots.values[1]));
          }
        }
      }
    }
  }
}

TEST(LampOutline, SeedRefinementStopNeverConsumesIncompleteCoordinates) {
  for (int boundary : { 0, 7, 20, -1, -8, -21 }) {
    StopToken token;
    DiscoveryStop stop;
    stop.token = &token;
    const int stop_at = boundary < 0 ? -boundary - 1 : boundary;
    int polls = 0, iterations = 0, corrections = 0;
    const auto running = [&] {
      if (polls++ == stop_at) {
        if (boundary < 0) {
          stop.deadline = std::chrono::steady_clock::time_point::min();
        } else {
          token.RequestCancel();
        }
      }
      return !stop.Stopped();
    };
    EXPECT_FALSE(lamp_detail::RefineSeed(
        running,
        [&] {
          ++iterations;
          return true;
        },
        [&] {
          ++corrections;
          return true;
        }));
    EXPECT_EQ(iterations, stop_at);
    EXPECT_EQ(corrections, 0);
  }
  int corrections = 0;
  EXPECT_TRUE(lamp_detail::RefineSeed([] { return true; }, [] { return true; },
                                      [&] {
                                        ++corrections;
                                        return true;
                                      }));
  EXPECT_EQ(corrections, 1);
}

TEST(LampOutline, FullTurnAndPinnedLawsRejectPartialPeriodicAndRandomAxes) {
  LampLaw law;
  for (int axis : { 0, 1, 2 }) {
    PoseManifold m = axis == 1 ? PoseManifold::Lowitz() : PoseManifold::Column();
    m.axes[axis] = PoseAxis::FreeRad(0, math::kPiD, true);
    EXPECT_FALSE(LampLawOf(m, &law));
  }
  auto m = PoseManifold::TiltedSpin(-60);
  EXPECT_FALSE(LampLawOf(m, &law));
  m = PoseManifold::TiltedSpin(60);
  ASSERT_TRUE(LampLawOf(m, &law));
  EXPECT_TRUE(law.spins);
  EXPECT_NEAR(law.cosine, .5, 1e-15);
  m = PoseManifold::TiltedSpin(180);
  ASSERT_TRUE(LampLawOf(m, &law));
  EXPECT_FALSE(law.spins);
  EXPECT_EQ(law.axis[2], -1);
}

TEST(LampOutline, CancellationDeadlineAndHardBudgetCoverScanCorrectionAndPlacement) {
  const Crystal crystal;
  Case c{ { 3, 5 }, kColumn, 10, {} };
  for (int cap : { 1, 3, 1000, 24000, 50000 }) {
    c.options.max_evaluations = cap;
    auto t = Trace(crystal, c);
    EXPECT_EQ(t.outline.status, BoundaryStatus::kBudget);
    EXPECT_LE(t.outline.evaluations, cap);
    EXPECT_FALSE(t.outline.globally_complete);
  }
  StopToken token;
  DiscoveryStop stop;
  stop.token = &token;
  c.options = {};
  c.options.stop = &stop;
  auto task = std::async(std::launch::async, [&] { return Trace(crystal, c); });
  const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (token.TotalPolls() < 100 && std::chrono::steady_clock::now() < limit) {
    std::this_thread::yield();
  }
  EXPECT_GE(token.TotalPolls(), 100u);
  token.RequestCancel();
  const auto t = task.get();
  EXPECT_EQ(t.outline.status, BoundaryStatus::kCancelled);
  stop.deadline = std::chrono::steady_clock::now();
  stop.token = nullptr;
  EXPECT_EQ(Trace(crystal, c).outline.status, BoundaryStatus::kDeadline);
  for (double bad : { 0.0, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN() }) {
    c.options = {};
    c.options.max_sky_step = bad;
    EXPECT_EQ(Trace(crystal, c).outline.status, BoundaryStatus::kInvalidInput);
  }
}

TEST(LampOutline, EqualHeightCurvesAndCornersAreNotDrawnTwice) {
  const Crystal crystal;
  for (auto c : { Case{ { 3, 5 }, kColumn, 0, {} }, Case{ { 3, 1, 5, 8 }, kLowitz, 0, Unbounded() } }) {
    const auto t = Trace(crystal, c);
    if (t.outline.status != BoundaryStatus::kSampled) {
      ADD_FAILURE() << "outline search did not finish";
      continue;
    }
    size_t nodes = 0, corners = 0;
    for (size_t i = 0; i < t.outline.lines.size(); ++i) {
      const auto& a = t.outline.lines[i];
      corners += a.kind == LampLineKind::kCorner;
      nodes += a.nodes.size();
      for (size_t j = 0; j < i; ++j) {
        const auto& b = t.outline.lines[j];
        if (a.kind != b.kind || a.step != b.step || a.nodes.size() != b.nodes.size()) {
          continue;
        }
        // Equal sky alone is never identity: u, pose and distance must also coincide.
        double difference = 0;
        for (size_t k = 0; k < a.nodes.size(); ++k) {
          difference += so3::AngleBetween(a.nodes[k].u, b.nodes[k].u);
          difference += std::fabs(a.nodes[k].distance - b.nodes[k].distance);
          for (int q = 0; q < 9; ++q) {
            difference += std::fabs(a.nodes[k].pose[q] - b.nodes[k].pose[q]);
          }
        }
        EXPECT_GT(difference, 1e-8);
      }
    }
    EXPECT_GT(nodes, 100u);
    if (!c.options.finite_faces) {
      EXPECT_GT(corners, 0u);
    }
    std::printf("LAMP_EQUAL faces=%zu lines=%zu nodes=%zu corners=%zu unresolved=%d\n", c.faces.size(),
                t.outline.lines.size(), nodes, corners, t.outline.unresolved);
  }
}

void CheckRefinementDomainAndSkyStep(double max_step) {
  const Crystal crystal;
  LampOutlineOptions options;
  options.max_step = max_step;
  LampLaw law;
  ASSERT_TRUE(LampLawOf(PoseManifold::Column(), &law));
  const auto t = Trace(crystal, { { 3, 1, 5, 8 }, law, .2 / kDeg, options });
  ASSERT_EQ(t.outline.status, BoundaryStatus::kSampled);
  ASSERT_FALSE(t.outline.lines.empty());
  const double origin[3]{}, identity[]{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };
  size_t nodes = 0, invalid = 0, empty = 0;
  double max_gap = 0;
  for (const auto& line : t.outline.lines) {
    for (size_t k = 0; k < line.nodes.size(); ++k) {
      const auto& n = line.nodes[k];
      double out[3];
      ++nodes;
      invalid += !Send(crystal, t.slots, identity, origin, n.u, out);
      empty += !(ForwardArea(crystal, t.slots, n.u) > 0);
      if (k > 0) {
        max_gap = std::max(max_gap, so3::AngleBetween(line.nodes[k - 1].sky, n.sky));
      }
    }
  }
  EXPECT_GT(nodes, 100u);
  EXPECT_EQ(invalid, 0u);
  EXPECT_EQ(empty, 0u);
  EXPECT_LE(max_gap, options.max_sky_step * (1 + 1e-12));
  std::printf("LAMP_REFINED nodes=%zu invalid=%zu empty=%zu max_gap=%.17g unresolved=%d\n", nodes, invalid, empty,
              max_gap, t.outline.unresolved);
}

TEST(LampOutline, CoarseRefinementKeepsEveryNodeInsideTheOpticalAndFiniteDomain) {
  CheckRefinementDomainAndSkyStep(.05);
}

TEST(LampOutline, DefaultRefinementNeverConnectsBeyondTheRequestedSkyStep) {
  CheckRefinementDomainAndSkyStep(LampOutlineOptions{}.max_step);
}

// Compare the same body arc after interpolation, independently of node count or direction.
// Pose and distance remain part of identity, even when projected skies agree.
double ResampledDifference(const LampLine& a, const LampLine& b, bool reverse) {
  const auto sample = [](const LampLine& line, double t) {
    std::vector<double> length(line.nodes.size(), 0);
    for (size_t i = 1; i < length.size(); ++i) {
      length[i] = length[i - 1] + so3::AngleBetween(line.nodes[i - 1].u, line.nodes[i].u);
    }
    const double target = t * length.back();
    const size_t j =
        std::min(static_cast<size_t>(std::upper_bound(length.begin(), length.end(), target) - length.begin()),
                 length.size() - 1);
    const size_t i = j == 0 ? 0 : j - 1;
    const double f = length[j] > length[i] ? (target - length[i]) / (length[j] - length[i]) : 0;
    LampNode out;
    for (int q = 0; q < 3; ++q) {
      out.u[q] = (1 - f) * line.nodes[i].u[q] + f * line.nodes[j].u[q];
    }
    for (int q = 0; q < 9; ++q) {
      out.pose[q] = (1 - f) * line.nodes[i].pose[q] + f * line.nodes[j].pose[q];
    }
    out.distance = (1 - f) * line.nodes[i].distance + f * line.nodes[j].distance;
    return out;
  };
  double difference = 0;
  for (int k = 0; k <= 40; ++k) {
    const double t = k / 40.0;
    const auto x = sample(a, t), y = sample(b, reverse ? 1 - t : t);
    difference = std::max(difference, so3::AngleBetween(x.u, y.u));
    difference = std::max(difference, std::fabs(x.distance - y.distance));
    for (int q = 0; q < 9; ++q) {
      difference = std::max(difference, std::fabs(x.pose[q] - y.pose[q]));
    }
  }
  return difference;
}

// Interpolate in a body coordinate, rather than comparing node indices or sky pixels.
std::optional<LampNode> LowitzWallAtY(const LampLine& line, double y) {
  if (line.kind != LampLineKind::kCorridorWall) {
    return std::nullopt;
  }
  for (size_t k = 1; k < line.nodes.size(); ++k) {
    const auto& a = line.nodes[k - 1];
    const auto& b = line.nodes[k];
    if ((a.u[1] - y) * (b.u[1] - y) > 0 || a.u[1] == b.u[1]) {
      continue;
    }
    const double t = (y - a.u[1]) / (b.u[1] - a.u[1]);
    LampNode sample;
    for (int q = 0; q < 3; ++q) {
      sample.u[q] = a.u[q] + t * (b.u[q] - a.u[q]);
    }
    for (int q = 0; q < 9; ++q) {
      sample.pose[q] = a.pose[q] + t * (b.pose[q] - a.pose[q]);
    }
    sample.distance = a.distance + t * (b.distance - a.distance);
    if (std::fabs(sample.u[0] + 1e-7) < 1e-6 && std::fabs(sample.pose[6]) > .99) {
      return sample;
    }
  }
  return std::nullopt;
}

TEST(LampOutline, DefaultEqualHeightLowitzWallsOwnSharedIntervalsOnce) {
  const Crystal crystal;
  const auto trace = Trace(crystal, { { 1, 3, 2 }, kLowitz, 0, {} });
  ASSERT_EQ(trace.outline.status, BoundaryStatus::kSampled);
  int coverage[2] = {};
  double low_y[2] = { 1, 1 }, high_y[2] = { -1, -1 };
  int worst_overlap = 0;
  for (size_t i = 0; i < trace.outline.lines.size(); ++i) {
    for (size_t j = i + 1; j < trace.outline.lines.size(); ++j) {
      int overlap = 0;
      for (int k = 0; k < 189; ++k) {
        const double y = -.39 + .78 * k / 188;
        const auto a = LowitzWallAtY(trace.outline.lines[i], y);
        const auto b = LowitzWallAtY(trace.outline.lines[j], y);
        if (!a || !b) {
          continue;
        }
        double difference = std::fabs(a->distance - b->distance);
        for (int q = 0; q < 3; ++q) {
          difference = std::max(difference, std::fabs(a->u[q] - b->u[q]));
        }
        for (int q = 0; q < 9; ++q) {
          difference = std::max(difference, std::fabs(a->pose[q] - b->pose[q]));
        }
        overlap += difference < 5e-6;
      }
      worst_overlap = std::max(worst_overlap, overlap);
    }
    for (int k = 0; k < 189; ++k) {
      const auto a = LowitzWallAtY(trace.outline.lines[i], -.39 + .78 * k / 188);
      if (a) {
        ++coverage[a->pose[6] > 0];
      }
    }
  }
  for (const auto& line : trace.outline.lines) {
    if (line.kind != LampLineKind::kCorridorWall) {
      continue;
    }
    for (const auto& node : line.nodes) {
      if (std::fabs(node.u[0] + 1e-7) < 1e-6 && std::fabs(node.pose[6]) > .99) {
        const int side = node.pose[6] > 0;
        low_y[side] = std::min(low_y[side], node.u[1]);
        high_y[side] = std::max(high_y[side], node.u[1]);
      }
    }
  }
  for (int side = 0; side < 2; ++side) {
    EXPECT_LT(low_y[side], -.58);
    EXPECT_GT(high_y[side], .58);
  }
  EXPECT_LT(worst_overlap, 4);  // a shared endpoint may straddle unequal samplings
  EXPECT_GE(coverage[0], 189);
  EXPECT_GE(coverage[1], 189);
  std::printf("LAMP_LOWITZ lines=%zu overlap=%d coverage=%d/%d\n", trace.outline.lines.size(), worst_overlap,
              coverage[0], coverage[1]);
}

TEST(LampOutline, CoarseSphericalCoverageDoesNotRetraceResampledEntryArcs) {
  const Crystal crystal;
  LampOutlineOptions options;
  options.max_step = .05;
  LampLaw law;
  ASSERT_TRUE(LampLawOf(PoseManifold::Column(), &law));
  const auto t = Trace(crystal, { { 3, 5 }, law, 0, options });
  ASSERT_EQ(t.outline.status, BoundaryStatus::kSampled);
  std::vector<LampLine> entry;
  for (const auto& line : t.outline.lines) {
    if (line.kind == LampLineKind::kEntryGrazing) {
      entry.push_back(line);
    }
  }
  ASSERT_EQ(entry.size(), 2u);
  EXPECT_GT(ResampledDifference(entry[0], entry[1], false), 1e-3);
  EXPECT_GT(ResampledDifference(entry[0], entry[1], true), 1e-3);
  // Exercise the ruler with an explicitly different sampling of the same physical line.
  auto resampled = entry[0];
  resampled.nodes.clear();
  for (size_t i = 0; i < entry[0].nodes.size(); i += 2) {
    resampled.nodes.push_back(entry[0].nodes[i]);
  }
  resampled.nodes.push_back(entry[0].nodes.back());
  EXPECT_LT(ResampledDifference(entry[0], resampled, false), 2e-4);
  std::printf("LAMP_COARSE_ENTRY lines=%zu nodes=%zu/%zu\n", entry.size(), entry[0].nodes.size(),
              entry[1].nodes.size());
}

TEST(LampOutline, ReflectionSlabFoldDirectionRetainsItsPlaneWithoutSmallSquares) {
  const double normal[] = { 0, 0, 1 };
  for (double height : { 1e-4, -1e-4, 1e-8, -1e-8, 1e-150, -1e-150, 1e-250, -1e-250 }) {
    const double u[] = { .6, .8, height };
    double fold[3];
    lamp_detail::ReflectionFoldDirection(normal, u, fold);
    EXPECT_DOUBLE_EQ(fold[0], .6);
    EXPECT_DOUBLE_EQ(fold[1], .8);
    EXPECT_EQ(fold[2], 0);
  }
  const double equator[] = { .6, .8, 0 };
  double fold[3];
  lamp_detail::ReflectionFoldDirection(normal, equator, fold);
  EXPECT_EQ(so3::Norm3(fold), 0);
}

TEST(LampOutline, EqualHeightSlabContinuumDoesNotInventIsolatedDistances) {
  const Crystal crystal;
  LampLaw law;
  ASSERT_TRUE(LampLawOf(PoseManifold::Column(), &law));
  EXPECT_EQ(law.cosine, 0);
  const auto t = Trace(crystal, { { 3, 1, 6 }, law, 0, {} });
  EXPECT_EQ(t.outline.status, BoundaryStatus::kSampled);
  EXPECT_TRUE(t.outline.lines.empty());
  EXPECT_GT(t.outline.placement_continua, 0);
  EXPECT_GT(t.outline.unresolved, 0);
  EXPECT_LT(t.outline.evaluations, 1000000);
  // A nearby nonzero lamp height has genuine isolated placements under the same slab law.
  const auto nearby = Trace(crystal, { { 3, 1, 6 }, law, 1e-4 / kDeg, {} });
  EXPECT_EQ(nearby.outline.status, BoundaryStatus::kSampled);
  EXPECT_FALSE(nearby.outline.lines.empty());
  EXPECT_EQ(nearby.outline.placement_continua, 0);
  // A tilted cone breaks vertical invariance even for the equal-height lamp.
  ASSERT_TRUE(LampLawOf(PoseManifold::TiltedSpin(90 - 1e-4 / kDeg), &law));
  const auto tilted = Trace(crystal, { { 3, 1, 6 }, law, 0, {} });
  EXPECT_EQ(tilted.outline.status, BoundaryStatus::kSampled);
  EXPECT_FALSE(tilted.outline.lines.empty());
  EXPECT_GT(tilted.outline.unresolved, 0);
  for (const auto& line : tilted.outline.lines) {
    // The axial TIR latitude has a non-isolated critical set, not a noisy envelope.
    EXPECT_NE(line.kind, LampLineKind::kInternalTir);
  }
  double closure = 0;
  size_t checked = 0;
  for (const auto* traced : { &nearby, &tilted }) {
    for (const auto& line : traced->outline.lines) {
      for (const auto& n : line.nodes) {
        const double a = Gap(n, traced->lamp);
        double incident[3], residual[3];
        BodyToWorld(n.pose, n.u, incident);
        for (int q = 0; q < 3; ++q) {
          residual[q] = n.distance * n.sky[q] + a * incident[q] - traced->lamp[q];
        }
        closure = std::max(closure, so3::Norm3(residual));
        ++checked;
      }
    }
  }
  EXPECT_GT(checked, 100u);
  EXPECT_LT(closure, 1e-10);
  std::printf("LAMP_SLAB_CLOSURE nodes=%zu absolute_error=%.17g\n", checked, closure);
  std::printf("LAMP_SLAB equal_lines=%zu continua=%d evaluations=%d nearby=%zu tilted=%zu\n", t.outline.lines.size(),
              t.outline.placement_continua, t.outline.evaluations, nearby.outline.lines.size(),
              tilted.outline.lines.size());
}

TEST(LampOutline, NearBothPolesRetainTheConeAndDistinctPhysicalBranches) {
  const Crystal crystal;
  for (double zenith : { 5e-9, math::kPiD - 5e-9 }) {
    auto m = PoseManifold::Column();
    m.axes[PoseManifold::kAxisZenith].value = zenith;
    LampLaw law;
    EXPECT_TRUE(LampLawOf(m, &law));
    EXPECT_TRUE(law.spins);
    EXPECT_NEAR(law.sine, std::fabs(std::sin(zenith)), 1e-24);
    const auto t = Trace(crystal, { { 3, 1, 5, 8 }, law, 0, {} });
    EXPECT_EQ(t.outline.status, BoundaryStatus::kSampled);
    EXPECT_FALSE(t.outline.lines.empty());
    size_t nodes = 0;
    double error = 0;
    for (size_t i = 0; i < t.outline.lines.size(); ++i) {
      const auto& a = t.outline.lines[i];
      for (const auto& n : a.nodes) {
        ++nodes;
        error = std::max(error, std::fabs(std::hypot(n.pose[6], n.pose[7]) - law.sine));
      }
      for (size_t j = 0; j < i; ++j) {
        const auto& b = t.outline.lines[j];
        if (a.kind != b.kind || a.step != b.step || a.nodes.size() != b.nodes.size()) {
          continue;
        }
        double difference = 0;
        for (size_t k = 0; k < a.nodes.size(); ++k) {
          difference = std::max(difference, so3::AngleBetween(a.nodes[k].u, b.nodes[k].u));
          difference = std::max(difference, std::fabs(a.nodes[k].distance - b.nodes[k].distance));
          for (int q = 0; q < 9; ++q) {
            difference = std::max(difference, std::fabs(a.nodes[k].pose[q] - b.nodes[k].pose[q]));
          }
        }
        EXPECT_GT(difference, 1e-13);
      }
    }
    EXPECT_GT(nodes, 100u);
    EXPECT_LT(error, 1e-22);
    std::printf("LAMP_POLE zenith=%.17g lines=%zu nodes=%zu sine_error=%.17g\n", zenith, t.outline.lines.size(), nodes,
                error);
  }
}

TEST(LampOutline, DistanceAndHandednessRotateWithSignedLampDirectionForPyramids) {
  const Crystal pyramid(.5, true);
  std::vector<double> fold_ranks;
  for (auto faces : { std::vector<int>{ 13, 25 }, std::vector<int>{ 13, 15, 26, 28 } }) {
    Case c{ faces, kColumn, -20, {} };
    const auto t = Trace(pyramid, c);
    if (t.outline.status != BoundaryStatus::kSampled) {
      ADD_FAILURE() << "outline search did not finish";
      continue;
    }

    size_t checked = 0, well_conditioned = 0, near_lamp = 0;
    double body_error = 0, world_error = 0, absolute_closure = 0, relative_closure = 0;
    double near_lamp_error = 0, smallest_gap = 1;
    for (const auto& line : t.outline.lines) {
      for (const auto& n : line.nodes) {
        if (!ValidateRotation(n.pose)) {
          ADD_FAILURE() << "improper node rotation";
          continue;
        }
        EXPECT_GT(n.distance, 0);
        EXPECT_LT(n.distance, kLampMaxDistanceRatio);
        const double origin[]{ 0, 0, 0 }, identity[]{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        double body_out[3], world_out[3], world_u[3];
        // Every node's optical ray is reconstructed, including near-source limits.
        if (!Send(pyramid, t.slots, identity, origin, n.u, body_out)) {
          ADD_FAILURE() << "body-frame pyramid optical reconstruction";
          continue;
        }
        BodyToWorld(n.pose, body_out, world_out);
        const double back[]{ -world_out[0], -world_out[1], -world_out[2] };
        body_error = std::max(body_error, so3::AngleBetween(back, n.sky));
        const double place[]{ n.distance * n.sky[0], n.distance * n.sky[1], n.distance * n.sky[2] };
        const double gap = Gap(n, t.lamp);
        EXPECT_GT(gap, 0);
        smallest_gap = std::min(smallest_gap, gap);
        BodyToWorld(n.pose, n.u, world_u);
        for (int j = 0; j < 3; ++j) {
          const double residual = t.lamp[j] - place[j] - gap * world_u[j];
          absolute_closure = std::max(absolute_closure, std::fabs(residual));
          if (gap >= 1e-3) {
            relative_closure = std::max(relative_closure, std::fabs(residual) / gap);
          } else {
            near_lamp_error = std::max(near_lamp_error, std::fabs(residual) / gap);
          }
        }
        if (gap >= 1e-3) {
          if (!Send(pyramid, t.slots, n.pose, place, t.lamp, world_out)) {
            ADD_FAILURE() << "well-conditioned world-frame pyramid reconstruction";
          } else {
            const double returned[]{ -world_out[0], -world_out[1], -world_out[2] };
            world_error = std::max(world_error, so3::AngleBetween(returned, n.sky));
            ++well_conditioned;
          }
        } else {
          // Subtracting X from L loses eps/(a/L) relative direction accuracy.
          // Keep the absolute spatial equation and body ray checks above; report
          // this conditioning limit rather than testing a rounded world direction.
          ++near_lamp;
        }
        if (line.kind == LampLineKind::kFold && gap > .02 && n.distance > .02 && n.distance < 20) {
          const auto rank = Flatness(pyramid, t, c.law, n, 1);
          if (rank) {
            fold_ranks.push_back(*rank);
          }
        }
        ++checked;
      }
    }
    EXPECT_GT(checked, 100u);
    EXPECT_GT(well_conditioned, 100u);
    EXPECT_LT(body_error, 1e-6);
    EXPECT_LT(world_error, 1e-6);
    EXPECT_LT(absolute_closure, 1e-12);
    EXPECT_LT(relative_closure, 1e-9);
    std::printf(
        "LAMP_PYRAMID faces=%zu nodes=%zu world_checked=%zu near_lamp=%zu min_a_over_L=%.17g body_error=%.17g "
        "world_error=%.17g abs_closure=%.17g relative_closure=%.17g near_relative_loss=%.17g\n",
        faces.size(), checked, well_conditioned, near_lamp, smallest_gap, body_error, world_error, absolute_closure,
        relative_closure, near_lamp_error);
  }
  ASSERT_GT(fold_ranks.size(), 50u);
  std::sort(fold_ranks.begin(), fold_ranks.end());
  EXPECT_LT(fold_ranks[fold_ranks.size() * 95 / 100], 1e-4);
  std::printf("LAMP_PYRAMID_FOLD samples=%zu rank_p95=%.17g\n", fold_ranks.size(),
              fold_ranks[fold_ranks.size() * 95 / 100]);
  Case c{ { 13, 25 }, kColumn, 20, {} };
  auto base = Trace(pyramid, c);
  double turned_lamp[3];
  AltAzDegToSky(20, 73, turned_lamp);
  const auto rotated =
      TraceLampOutline(pyramid.normals, pyramid.polygons, base.slots.data(), 2, kN, c.law, turned_lamp);
  ASSERT_EQ(base.outline.lines.size(), rotated.lines.size());
  for (size_t i = 0; i < rotated.lines.size(); ++i) {
    if (base.outline.lines[i].nodes.size() != rotated.lines[i].nodes.size()) {
      ADD_FAILURE() << "rotation changed sampling";
      continue;
    }
    for (size_t j = 0; j < rotated.lines[i].nodes.size(); ++j) {
      auto sky = std::array<double, 3>{ base.outline.lines[i].nodes[j].sky[0], base.outline.lines[i].nodes[j].sky[1],
                                        base.outline.lines[i].nodes[j].sky[2] };
      const double up[]{ 0, 0, 1 };
      Turned(up, 73 * kDeg, sky.data());
      EXPECT_LT(so3::AngleBetween(sky.data(), rotated.lines[i].nodes[j].sky), 1e-12);
      EXPECT_DOUBLE_EQ(base.outline.lines[i].nodes[j].distance, rotated.lines[i].nodes[j].distance);
    }
  }
}


TEST(LampOutline, FiniteWallsHaveVanishingForwardReconstructedAperture) {
  for (const auto& crystal : { Crystal{}, Crystal{ .5, true } }) {
    const bool pyramid = crystal.normals.slot_cnt > 8;
    Case c{ pyramid ? std::vector<int>{ 13, 25 } : std::vector<int>{ 3, 1, 5, 8 }, kColumn, 10, {} };
    const auto t = Trace(crystal, c);
    size_t checked = 0;
    double largest = 0;
    for (const auto& line : t.outline.lines) {
      if (line.kind != LampLineKind::kCorridorWall) {
        continue;
      }
      for (const auto& n : line.nodes) {
        largest = std::max(largest, ForwardArea(crystal, t.slots, n.u));
        ++checked;
      }
    }
    EXPECT_GT(checked, 100u);
    EXPECT_LT(largest, 1e-5);
    std::printf("LAMP_WALL pyramid=%d nodes=%zu largest_exit_area=%.17g\n", pyramid, checked, largest);
  }
}


// Independently calculated by direct Snell optics, bisection of signed height, and
// finite differences of the two-coordinate physical sky map. No K or distance quadratic.
// Regenerate with: python test/support/lamp_outline_reference.py
TEST(LampOutline, DirectNumericalSkyJacobianReferenceKeepsBothDistances) {
  const Crystal crystal;
  Case c{ { 3, 5 }, kPlate, 10, Unbounded() };
  c.options.max_step = .02 * kDeg;
  c.options.max_sky_step = .02 * kDeg;
  const auto trace = Trace(crystal, c);
  ASSERT_EQ(trace.outline.status, BoundaryStatus::kSampled);
  const struct Reference {
    double theta, z, alt, az, distance;
  } rows[]{ { -.7196261969434401, .171, 9.8459662489244888, 16.022225727549429, .29345293776829884 },
            { -.7196261970195883, .171, 9.8459662489244888, 6.440862091528702, .72203348133656253 },
            { -.71969194803532344, .172, 9.9041236847195577, 19.128899906649451, .15246575170875584 },
            { -.71969194802216396, .172, 9.9041236847195577, 3.3417224332973072, .85711667658735269 } };
  for (const auto& ref : rows) {
    const double u[]{ std::sqrt(1 - ref.z * ref.z) * std::cos(ref.theta),
                      std::sqrt(1 - ref.z * ref.z) * std::sin(ref.theta), ref.z };
    double sky[3];
    AltAzDegToSky(ref.alt, ref.az, sky);
    double best = 10, angular_error = 10, distance_error = 10;
    for (const auto& line : trace.outline.lines) {
      if (line.kind != LampLineKind::kFold) {
        continue;
      }
      for (size_t i = 1; i < line.nodes.size(); ++i) {
        const auto &a = line.nodes[i - 1], &b = line.nodes[i];
        double edge[3], delta[3];
        for (int j = 0; j < 3; ++j) {
          edge[j] = b.u[j] - a.u[j];
          delta[j] = u[j] - a.u[j];
        }
        const double t = std::clamp(so3::Dot3(edge, delta) / std::max(1e-30, so3::Dot3(edge, edge)), 0., 1.);
        double interpolated[3];
        for (int j = 0; j < 3; ++j) {
          interpolated[j] = a.sky[j] + t * (b.sky[j] - a.sky[j]);
        }
        so3::Normalize3(interpolated);
        const double angle = so3::AngleBetween(interpolated, sky);
        const double distance = a.distance + t * (b.distance - a.distance) - ref.distance;
        const double error = angle + std::fabs(distance);
        if (error < best) {
          best = error;
          angular_error = angle;
          distance_error = distance;
        }
      }
    }
    // Linear interpolation of a 0.02-degree polygonal curve, away from singular endpoints.
    EXPECT_LT(angular_error, 1e-5);
    EXPECT_LT(std::fabs(distance_error), 1e-4);
    std::printf("LAMP_REFERENCE z=%.17g distance=%.17g angle_error=%.17g signed_distance_error=%.17g\n", ref.z,
                ref.distance, angular_error, distance_error);
  }
}


TEST(LampOutline, AllSixLineKindsCarryTheNamedOpticalConditions) {
  const Crystal crystal;
  std::array<size_t, 6> counts{};
  double worst_tir = 0, worst_entry = 0, worst_exit = 0;
  for (const auto& c : Cases()) {
    const auto trace = Trace(crystal, c);
    for (const auto& line : trace.outline.lines) {
      if (static_cast<size_t>(line.kind) < counts.size()) {
        counts[static_cast<size_t>(line.kind)] += line.nodes.size();
      }
      if (line.kind != LampLineKind::kInternalTir && line.kind != LampLineKind::kEntryGrazing &&
          line.kind != LampLineKind::kExitGrazing) {
        continue;
      }
      for (const auto& node : line.nodes) {
        const double identity[]{ 1, 0, 0, 0, 1, 0, 0, 0, 1 }, origin[]{ 0, 0, 0 };
        double outgoing[3];
        std::vector<std::array<double, 3>> legs;
        if (!Send(crystal, trace.slots, identity, origin, node.u, outgoing, &legs)) {
          ADD_FAILURE() << "named limit lacks an approaching optical ray";
          continue;
        }
        const auto* normal = crystal.normals.normal[trace.slots[line.step]];
        if (line.kind == LampLineKind::kEntryGrazing) {
          worst_entry = std::max(worst_entry, std::fabs(so3::Dot3(node.u, normal)));
        } else {
          const double cosine = so3::Dot3(legs[line.step - 1].data(), normal);
          if (line.kind == LampLineKind::kInternalTir) {
            worst_tir = std::max(worst_tir, std::fabs(1 - kN * kN * (1 - cosine * cosine)));
          } else {
            worst_exit = std::max(worst_exit, std::fabs(cosine - std::sqrt(1 - 1 / (kN * kN))));
          }
        }
      }
    }
  }
  for (auto count : counts) {
    EXPECT_GT(count, 0u);
  }
  EXPECT_LT(worst_tir, 1e-8);
  EXPECT_LT(worst_entry, 2e-6);
  EXPECT_LT(worst_exit, 1e-8);
  std::printf("LAMP_LIMITS counts=%zu,%zu,%zu,%zu,%zu,%zu tir=%.17g entry=%.17g exit=%.17g\n", counts[0], counts[1],
              counts[2], counts[3], counts[4], counts[5], worst_tir, worst_entry, worst_exit);
}


TEST(LampOutline, SmallButNonzeroWedgeIsNotReportedAsCollapsed) {
  Crystal pyramid(.5, true);
  LUMICE_ANALYTIC_Crystal shape{};
  shape.kind = LUMICE_ANALYTIC_CRYSTAL_PYRAMID;
  shape.height = shape.upper_h = shape.lower_h = .5;
  shape.upper_wedge_deg = 28;
  shape.lower_wedge_deg = 28 + 1e-6;
  std::fill_n(shape.face_distance, 6, 1.);
  ASSERT_EQ(BuildFaceNormals(shape, &pyramid.normals, &pyramid.polygons), Status::kOk);
  Case c{ { 13, 26 }, kColumn, 20, Unbounded() };
  c.options.grid_n = 8;
  const auto t = Trace(pyramid, c);
  EXPECT_EQ(t.outline.status, BoundaryStatus::kSampled);
  EXPECT_FALSE(t.outline.collapsed);
  const auto straight = Trace(Crystal{ .5, true }, c);
  EXPECT_EQ(straight.outline.status, BoundaryStatus::kSampled);
  EXPECT_TRUE(straight.outline.collapsed);
}


TEST(LampOutline, PhysicallyUntransmittablePyramidWedgeIsSampledEmptyNotInvalid) {
  const Crystal crystal(.5, true);
  Case c{ { 13, 24 }, kColumn, 20, {} };
  const auto slots = crystal.Slots(c.faces);
  const double wedge = std::acos(-so3::Dot3(crystal.normals.normal[slots[0]], crystal.normals.normal[slots[1]]));
  EXPECT_GT(wedge, 2 * std::asin(1 / kN));
  const auto trace = Trace(crystal, c);
  EXPECT_EQ(trace.outline.status, BoundaryStatus::kSampled);
  EXPECT_FALSE(trace.outline.collapsed);
  EXPECT_TRUE(trace.outline.lines.empty());
}


TEST(LampOutline, SpinInvariantSlabReportsUnresolvedCriticalSetWithoutFalseAreaCollapse) {
  LampLaw law;
  ASSERT_TRUE(LampLawOf(PoseManifold::TiltedSpin(60), &law));
  const Crystal crystal;
  Case c{ { 1, 2, 1 }, law, 20, {} };
  const auto trace = Trace(crystal, c);
  EXPECT_EQ(trace.outline.status, BoundaryStatus::kSampled);
  EXPECT_FALSE(trace.outline.collapsed);
  EXPECT_GT(trace.outline.unresolved, 0);
}

}  // namespace
}  // namespace lumice::analytic
