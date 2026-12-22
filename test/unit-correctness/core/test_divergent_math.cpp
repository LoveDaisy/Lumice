#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "core/divergent_pose.hpp"
#include "core/shared/divergent_shared.h"

namespace {
namespace dv = lumice::divergent;
TEST(DivergentMath, ExitTicketsKeepBothTailsAndCorrectTheRealizedBranch) {
  constexpr float kGrid = 16777216.f;
  constexpr float kTiny = 0x1p-48f;
  // First and last tickets on the actual stream, including the equality
  // case at p = (grid - 1) / grid. Each rare outcome has mass 1 / grid.
  for (bool replace : { true, false }) {
    lm_pcg::PcgStream rng{ replace ? 12469586u : 21396801u, 0, 0 };
    auto copy = rng;
    EXPECT_EQ(lm_pcg::pcg_uniform(copy) * kGrid, replace ? 0 : kGrid - 1);
    dv::LampExit slot{};
    dv::OfferExit(slot, {}, 0, rng);
    dv::OfferExit(slot, { 1, 0, 0 }, replace ? 1 : kTiny, rng);
    EXPECT_EQ(rng.slot, 0u);
    dv::OfferExit(slot, { 0, 1, 0 }, replace ? kTiny : 1, rng);
    EXPECT_EQ(rng.slot, 1u);
    EXPECT_EQ(slot.dir.y, replace ? 1 : 0);
    EXPECT_EQ(slot.weight, kTiny * kGrid);
  }
}

TEST(DivergentMath, ExitSelectionAndInclusionProbability) {
  // Fourth powers make the proposal scores exact integer cubes. Independently
  // reconstruct each final inclusion probability from integer ticket counts.
  constexpr double kGrid = 16777216;
  const double second = std::round(kGrid * 8 / 9) / kGrid;
  const double third = 27. / 36;
  const double inclusion[] = { (1 - second) * (1 - third), second * (1 - third), third };
  const float weights[] = { 1, 16, 81 };
  constexpr unsigned kTrials = 65536;
  unsigned counts[3]{};
  double worst = 0;
  for (unsigned i = 0; i < kTrials; ++i) {
    auto stream = dv::ExitStream(541, i);
    dv::LampExit slot{};
    for (int j = 0; j < 3; ++j) {
      dv::OfferExit(slot, { float(j), 0, 0 }, weights[j], stream);
    }
    const auto id = static_cast<unsigned>(slot.dir.x);
    ++counts[id];
    worst = std::max(worst, std::abs(slot.weight * inclusion[id] / weights[id] - 1));
  }
  EXPECT_LT(worst, 2e-7);
  for (int j = 0; j < 3; ++j) {
    const double p = inclusion[j];
    EXPECT_NEAR(counts[j], kTrials * p, 6 * std::sqrt(kTrials * p * (1 - p)));
  }
}

constexpr double kPi = 3.14159265358979323846;
using V = std::array<double, 3>;
using M = std::array<double, 9>;
V Plus(V a, V b) {
  return { a[0] + b[0], a[1] + b[1], a[2] + b[2] };
}
V Times(V a, double b) {
  return { a[0] * b, a[1] * b, a[2] * b };
}
double Inner(V a, V b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
V Wedge(V a, V b) {
  return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
}
double Length(V a) {
  return std::sqrt(Inner(a, a));
}
V Normal(V a) {
  return Times(a, 1 / Length(a));
}
V Double(dv::Vec3 a) {
  return { a.x, a.y, a.z };
}
dv::Vec3 Float(V a) {
  return { static_cast<float>(a[0]), static_cast<float>(a[1]), static_cast<float>(a[2]) };
}
M Double(dv::Mat3 a) {
  M out{};
  for (int i = 0; i < 9; ++i) {
    out[i] = a.m[i];
  }
  return out;
}
dv::Mat3 Float(M a) {
  dv::Mat3 out{};
  for (int i = 0; i < 9; ++i) {
    out.m[i] = static_cast<float>(a[i]);
  }
  return out;
}
V Transform(M r, V v) {
  return { r[0] * v[0] + r[1] * v[1] + r[2] * v[2], r[3] * v[0] + r[4] * v[1] + r[5] * v[2],
           r[6] * v[0] + r[7] * v[1] + r[8] * v[2] };
}
M Euler(double az, double h, double roll) {
  const double c = std::cos(az), s = std::sin(az), cr = std::cos(roll), sr = std::sin(roll);
  const double st = std::sqrt(1 - h * h);
  return { c * h * cr - s * sr,
           -c * h * sr - s * cr,
           c * st,
           s * h * cr + c * sr,
           -s * h * sr + c * cr,
           s * st,
           -st * cr,
           st * sr,
           h };
}
double Wrap(double x) {
  return std::atan2(std::sin(x), std::cos(x));
}

const dv::Event kEvent{ Float(Normal({ 0.3, -0.4, 0.86 })), Float(Normal({ -0.6, 0.75, 0.28 })), 0.7f };
const dv::Lamp kLamp{ { 8, 0, 3 }, 0 };
constexpr dv::Mat3 kMixedPose{ { 0x1.333334p-1f, 0, 0x1.99999ap-1f, 0x1.47ae14p-1f, 0x1.333334p-1f, -0x1.eb851ep-2f,
                                 -0x1.eb851ep-2f, 0x1.99999ap-1f, 0x1.70a3d8p-2f } };

// Independent double oracle: a Gram-Schmidt frame (not the production cross-product
// frame), direct law of sines, and independently evaluated spatial/beam weights.
struct ReferenceGeometry {
  V sky, incident;
  M pose;
  double a, b, delta, alpha;
};
ReferenceGeometry Geometry(V light, dv::Event event, V sky) {
  const V axis = Normal(light), u = Normal(Double(event.u)), v = Normal(Double(event.v));
  const double alpha = std::atan2(Length(Wedge(axis, sky)), Inner(axis, sky));
  const double delta = std::atan2(Length(Wedge(u, v)), Inner(u, v));
  const double a = Length(light) * std::sin(alpha) / std::sin(delta);
  const double b = Length(light) * std::sin(delta - alpha) / std::sin(delta);
  const V incident = Normal(Plus(Times(sky, b), Times(light, -1)));
  const V t = Times(sky, -1);
  const V e2 = Normal(Plus(v, Times(u, -Inner(u, v))));
  const V f2 = Normal(Plus(t, Times(incident, -Inner(incident, t))));
  const V e3 = Wedge(u, e2), f3 = Wedge(incident, f2);
  M r{};
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      r[3 * i + j] = incident[i] * u[j] + f2[i] * e2[j] + f3[i] * e3[j];
    }
  }
  return { sky, incident, r, a, b, delta, alpha };
}
V Sky(V light, double alpha, double phi) {
  const V axis = Normal(light);
  const V transverse = Normal(Wedge(std::abs(axis[2]) < .75 ? V{ 0, 0, 1 } : V{ 1, 0, 0 }, axis));
  const V q = Plus(Times(transverse, std::cos(phi)), Times(Wedge(axis, transverse), std::sin(phi)));
  return Plus(Times(axis, std::cos(alpha)), Times(q, std::sin(alpha)));
}
double Spatial(const ReferenceGeometry& g, dv::Lamp lamp, dv::Beam beam, dv::Medium medium) {
  if (g.a <= 0 || g.b <= 0 || (medium.range > 0 && g.b > medium.range) ||
      (medium.has_z_min && g.b * g.sky[2] < medium.z_min) || (medium.has_z_max && g.b * g.sky[2] > medium.z_max)) {
    return 0;
  }
  const double lamp_az = std::atan2(lamp.center.y, lamp.center.x);
  const double ax = -std::sin(beam.tilt) * std::cos(beam.azimuth);
  const double ay = std::sin(beam.tilt) * std::sin(beam.azimuth);
  const V beam_axis{ std::cos(lamp_az) * ax - std::sin(lamp_az) * ay, std::sin(lamp_az) * ax + std::cos(lamp_az) * ay,
                     -std::cos(beam.tilt) };
  if (beam.enabled && Inner(g.incident, beam_axis) < std::cos(beam.half_angle)) {
    return 0;
  }
  return std::exp(-medium.extinction * (g.a + g.b));
}

struct Law {
  double h = 0, h_width = 1, roll = 0, roll_width = kPi, az_modulation = 0;
  bool isotropic = true;
  double AzDensity(double az) const { return (1 + az_modulation * std::cos(2 * az + .4)) / (2 * kPi); }
  double Density(M r) const {
    if (isotropic) {
      return 1;
    }
    const double dh = (r[8] - h) / h_width;
    const double dr = Wrap(std::atan2(r[7], -r[6]) - roll) / roll_width;
    if (std::abs(dh) >= 1 || std::abs(dr) >= 1) {
      return 0;
    }
    // Raised-cosine densities in cos(zenith) and roll, normalized relative to Haar.
    return (1 + std::cos(kPi * dh)) / h_width * kPi * (1 + std::cos(kPi * dr)) / roll_width *
           (2 * kPi * AzDensity(std::atan2(r[5], r[2])));
  }
};

// Equation (4), for any finite event ensemble with its actual integration weights.
// No angular pixel bandwidth, raster bin, production placement or production pose helper.
double BandSum(V light, V sky, const std::vector<dv::Event>& events, const Law& law, dv::Lamp lamp = kLamp,
               dv::Beam beam = {}, dv::Medium medium = {}) {
  const double alpha = std::atan2(Length(Wedge(Normal(light), sky)), Inner(Normal(light), sky));
  double sum = 0;
  for (const auto& event : events) {
    const double delta = std::atan2(Length(Wedge(Normal(Double(event.u)), Normal(Double(event.v)))),
                                    Inner(Normal(Double(event.u)), Normal(Double(event.v))));
    if (delta > alpha) {
      const auto g = Geometry(light, event, sky);
      sum += event.weight / std::sin(delta) * Spatial(g, lamp, beam, medium) * law.Density(g.pose);
    }
  }
  return sum / (2 * kPi * Length(light) * std::sin(alpha));
}

// Integrated sky moments test shape as well as flux; no image comparison or histogram bias.
double Observable(V sky) {
  return 1 + .25 * sky[0] - .2 * sky[1] + .3 * sky[2] * sky[2];
}
double IntegrateBand(const Law& law, dv::Lamp lamp, dv::Beam beam, dv::Medium medium, int resolution) {
  double sum = 0;
  const double delta = dv::Deflection(kEvent);
  const std::vector<dv::Event> events{ kEvent };
  for (int i = 0; i < resolution; ++i) {
    const double alpha = delta * (i + .5) / resolution;
    for (int j = 0; j < 2 * resolution; ++j) {
      const V sky = Sky(Double(lamp.center), alpha, kPi * (j + .5) / resolution);
      sum += BandSum(Double(lamp.center), sky, events, law, lamp, beam, medium) * std::sin(alpha) * Observable(sky);
    }
  }
  return sum * delta * kPi / (resolution * resolution);
}
double IntegrateToroid(const Law& law, dv::Lamp lamp, dv::Beam beam, dv::Medium medium, int resolution) {
  double sum = 0;
  for (int i = 0; i < resolution; ++i) {
    for (int j = 0; j < 2 * resolution; ++j) {
      dv::Placement p{};
      const auto status = dv::SampleToroid(lamp, beam, medium, lamp.center, kEvent, (i + .5f) / resolution,
                                           (j + .5f) / (2 * resolution), p);
      if (status != dv::Status::kOk) {
        ADD_FAILURE() << "Interior toroid sample failed";
        return 0;
      }
      sum += p.weight * law.Density(Double(p.pose)) * Observable(Double(p.sky));
    }
  }
  return sum / (2 * resolution * resolution);
}
// Inverse CDF of the raised cosine; independent deterministic quadrature, not a stochastic test.
double CosineQuantile(double xi) {
  double lo = -1, hi = 1;
  for (int i = 0; i < 42; ++i) {
    const double mid = (lo + hi) / 2;
    if ((mid + std::sin(kPi * mid) / kPi + 1) / 2 < xi) {
      lo = mid;
    } else {
      hi = mid;
    }
  }
  return (lo + hi) / 2;
}
double IntegratePose(const Law& law, dv::Lamp lamp, dv::Beam beam, dv::Medium medium, int resolution) {
  double sum = 0;
  std::vector<double> nodes(resolution);
  for (int i = 0; i < resolution; ++i) {
    nodes[i] = law.isotropic ? 2 * (i + .5) / resolution - 1 : CosineQuantile((i + .5) / resolution);
  }
  for (int i = 0; i < resolution; ++i) {
    for (int j = 0; j < resolution; ++j) {
      const auto pose = Float(Euler(0, law.isotropic ? nodes[i] : law.h + law.h_width * nodes[i],
                                    law.isotropic ? kPi * nodes[j] : law.roll + law.roll_width * nodes[j]));
      const auto roots = dv::ClosePose(lamp.center, kEvent, pose, 0, 0);
      for (int k = 0; k < roots.count; ++k) {
        sum += dv::PoseWeight(lamp, beam, medium, roots.roots[k], law.AzDensity(roots.azimuth[k])) *
               Observable(Double(roots.roots[k].sky));
      }
    }
  }
  return sum / (resolution * resolution);
}

// Distributional extension of BandSum for frozen zenith and roll. Independently locate
// the roots with a trigonometric plane equation (not a quadratic in propagation length),
// then integrate the delta densities via the toroid->(cos zenith,roll) Jacobian.
// Thus no finite-width proxy is used to claim sigma=0 coverage.
double FrozenBand(V light, M pose, const Law& law, dv::Lamp lamp, dv::Beam beam = {}, dv::Medium medium = {}) {
  const V u = Normal(Double(kEvent.u)), v = Normal(Double(kEvent.v));
  const V s = Transform(pose, u), t = Transform(pose, v), n = Wedge(s, t), d = Times(light, -1);
  const double aa = n[0] * d[0] + n[1] * d[1];
  const double bb = n[0] * d[1] - n[1] * d[0];
  const double amplitude = std::hypot(aa, bb);
  if (!(amplitude > std::abs(n[2] * d[2]))) {
    return 0;
  }
  const double center = std::atan2(bb, aa), shift = std::acos(-n[2] * d[2] / amplitude);
  double total = 0;
  for (double phi : { center - shift, center + shift }) {
    const auto rotate = [phi](V x) -> V {
      return { std::cos(phi) * x[0] - std::sin(phi) * x[1], std::sin(phi) * x[0] + std::cos(phi) * x[1], x[2] };
    };
    const V rs = rotate(s), rt = rotate(t), rn = Wedge(rs, rt);
    const double a = Inner(Wedge(d, rt), rn) / Inner(rn, rn);
    const double b = Inner(Wedge(rs, d), rn) / Inner(rn, rn);
    if (!(a > 0 && b > 0)) {
      continue;
    }
    const V sky = Times(rt, -1), axis = Normal(light);
    const double alpha = std::atan2(Length(Wedge(axis, sky)), Inner(axis, sky));
    const V transverse = Normal(Wedge(std::abs(axis[2]) < .75 ? V{ 0, 0, 1 } : V{ 1, 0, 0 }, axis));
    const double sky_phi = std::atan2(Inner(sky, Wedge(axis, transverse)), Inner(sky, transverse));
    constexpr double kStep = 1e-5;
    const auto coordinates = [&](double da, double dp) -> V {
      const M r = Geometry(light, kEvent, Sky(light, alpha + da, sky_phi + dp)).pose;
      // At the zenith pole use Cartesian tilt coordinates; cos(zenith),roll is
      // a singular chart there. Haar = d(tilt_x)d(tilt_y)d(az)/(8*pi*pi).
      return pose[8] == 1 ? V{ r[6], r[7], 0 } : V{ r[8], std::atan2(r[7], -r[6]), 0 };
    };
    const V am = coordinates(-kStep, 0), ap = coordinates(kStep, 0);
    const V pm = coordinates(0, -kStep), pp = coordinates(0, kStep);
    const double jac =
        std::abs((ap[0] - am[0]) * Wrap(pp[1] - pm[1]) - (pp[0] - pm[0]) * Wrap(ap[1] - am[1])) / (4 * kStep * kStep);
    const auto g = Geometry(light, kEvent, sky);
    total += 4 * kPi * kEvent.weight / (Length(light) * std::sin(g.delta)) * law.AzDensity(phi) / jac *
             Spatial(g, lamp, beam, medium) * Observable(sky);
  }
  return total;
}

TEST(DivergentMath, TrianglePoseAndMeasureCancellation) {
  for (const auto light : { dv::Vec3{ 8, 2, 3 }, dv::Vec3{ 0, 0, 10 }, dv::Vec3{ 0, 0, -10 } }) {
    for (float alpha : { .00001f, .1f, .7f, 1.3f }) {
      dv::Placement p{};
      if (dv::ToroidGeometry(light, kEvent, alpha, .9f, p) != dv::Status::kOk) {
        ADD_FAILURE() << "Interior triangle failed at alpha=" << alpha;
        continue;
      }
      const V residual = Plus(Plus(Times(Double(p.incident), p.a), Times(Double(p.sky), -p.b)), Double(light));
      EXPECT_LT(Length(residual), 5e-6 * dv::Norm(light));
      EXPECT_LT(Length(Plus(Double(dv::Apply(p.pose, kEvent.u)), Times(Double(p.incident), -1))), 2e-6);
      EXPECT_LT(Length(Plus(Double(dv::Apply(p.pose, kEvent.v)), Double(p.sky))), 2e-6);
      const M r = Double(p.pose);
      EXPECT_NEAR(Inner(Wedge({ r[0], r[3], r[6] }, { r[1], r[4], r[7] }), { r[2], r[5], r[8] }), 1, 3e-6);
      const double delta = dv::Deflection(kEvent), step = 1e-5;
      const double db = dv::Norm(light) *
                        (std::sin(delta + step - alpha) / std::sin(delta + step) -
                         std::sin(delta - step - alpha) / std::sin(delta - step)) /
                        (2 * step);
      EXPECT_NEAR(db / (p.a * p.a), 1 / (dv::Norm(light) * std::sin(alpha)), 2e-5 / alpha);
    }
  }
  dv::Mat3 unused{};
  EXPECT_FALSE(dv::ReconstructPose({ 1, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 1, 0 }, unused));
}

TEST(DivergentMath, IsotropicClosedFormAtZeroPixelBandwidth) {
  constexpr double kSigma = 1.7, kDensityIntensity = 2.3;
  for (double alpha : { .03, .4, 1.2, 2.8 }) {
    const V light{ 0, 0, 10 }, sky = Sky(light, alpha, .37);
    std::vector<dv::Event> events;
    double scatter_radiance = 0;
    constexpr int kNodes = 256;
    for (int i = 0; i < kNodes; ++i) {
      const double delta = alpha + (kPi - alpha) * (i + .5) / kNodes;
      const double weight = kSigma * std::sin(delta) * .5 * (kPi - alpha) / kNodes;
      const dv::Event event{ { 0, 0, 1 }, Float(V{ std::sin(delta), 0, std::cos(delta) }), static_cast<float>(weight) };
      events.push_back(event);
      dv::Placement p{};
      if (dv::ToroidGeometry(Float(light), event, static_cast<float>(alpha), .37f, p) != dv::Status::kOk) {
        ADD_FAILURE() << "Isotropic triangle failed at delta=" << delta;
        continue;
      }
      // Exact proposal sky density: 1/(2*pi*delta*sin(alpha)). No pixel histogram.
      scatter_radiance += dv::ToroidWeight({ Float(light), 0 }, {}, {}, event, p, 1, static_cast<float>(delta)) /
                          (2 * kPi * delta * std::sin(alpha));
    }
    const double expected = kDensityIntensity * kSigma / (4 * kPi) * (kPi - alpha) / (10 * std::sin(alpha));
    EXPECT_NEAR(kDensityIntensity * BandSum(light, sky, events, {}), expected, expected * 2e-6);
    EXPECT_NEAR(kDensityIntensity * scatter_radiance, expected, expected * 2e-6);
  }
}

TEST(DivergentMath, WideAndNarrowPoseLawsAgainstBandSum) {
  dv::Placement seed{};
  ASSERT_EQ(dv::ToroidGeometry(kLamp.center, kEvent, .65f, 1.2f, seed), dv::Status::kOk);
  const double h = seed.pose.m[8], roll = std::atan2(seed.pose.m[7], -seed.pose.m[6]);
  const std::array<Law, 3> laws{ Law{}, Law{ h, .18, roll, .28, 0, false }, Law{ h, .09, roll, .14, .75, false } };
  for (const auto& law : laws) {
    SCOPED_TRACE(law.h_width);
    const double band = IntegrateBand(law, kLamp, {}, {}, 384);
    EXPECT_GT(band, .001);
    EXPECT_NEAR(IntegrateToroid(law, kLamp, {}, {}, 384), band, band * 3e-5);
    const double pose_coarse = IntegratePose(law, kLamp, {}, {}, 256);
    const double pose_fine = IntegratePose(law, kLamp, {}, {}, 512);
    // Deterministic midpoint quadrature; integrable fold has slow convergence for Haar.
    EXPECT_NEAR(pose_fine, band, band * .025);
    EXPECT_NEAR(pose_coarse, pose_fine, band * .03);
  }
}

TEST(DivergentMath, ExactFrozenPlateColumnAndParryMeasures) {
  // Frozen zenith/roll families, including a plate, horizontal column and Parry-like pose.
  // This is the delta-measure extension of eq. (4), not rho evaluated at sigma=0.
  const dv::Lamp pole_lamp{ { 8, 0, -40 }, 0 };
  const M pole_pose = Euler(0, 1, 0);
  const Law pole_law{ 1, 0, 0, 0, .8, false };
  const double pole_reference = FrozenBand(Double(pole_lamp.center), pole_pose, pole_law, pole_lamp);
  ASSERT_GT(pole_reference, 0);
  const auto pole_roots = dv::ClosePose(pole_lamp.center, kEvent, Float(pole_pose), 0, 0);
  double pole_actual = 0;
  for (int i = 0; i < pole_roots.count; ++i) {
    pole_actual += dv::PoseWeight(pole_lamp, {}, {}, pole_roots.roots[i], pole_law.AzDensity(pole_roots.azimuth[i])) *
                   Observable(Double(pole_roots.roots[i].sky));
  }
  EXPECT_NEAR(pole_actual, pole_reference, pole_reference * 2e-5);
  const dv::Lamp lamp{ { 8, 0, -3 }, 0 };
  for (double h : { .98, 0., .6 }) {
    for (double roll : { 3.3, 4.4 }) {
      SCOPED_TRACE(h);
      SCOPED_TRACE(roll);
      const M pose = Euler(0, h, roll);
      for (double modulation : { 0., .8 }) {
        const Law law{ h, 0, roll, 0, modulation, false };
        const double reference = FrozenBand(Double(lamp.center), pose, law, lamp);
        EXPECT_GT(reference, .001);
        double actual = 0;
        const auto roots = dv::ClosePose(lamp.center, kEvent, Float(pose), 0, 0);
        for (int i = 0; i < roots.count; ++i) {
          actual += dv::PoseWeight(lamp, {}, {}, roots.roots[i], law.AzDensity(roots.azimuth[i])) *
                    Observable(Double(roots.roots[i].sky));
          EXPECT_NEAR(roots.roots[i].pose.m[8], h, 1e-6);
          EXPECT_NEAR(Wrap(std::atan2(roots.roots[i].pose.m[7], -roots.roots[i].pose.m[6]) - roll), 0, 1e-6);
        }
        EXPECT_NEAR(actual, reference, 1e-6 + reference * 2e-5);
      }
    }
  }
}

// Radical inverses provide reproducible quadrature points, including on MSVC.
double Radical(int index, int base) {
  double value = 0, factor = 1;
  while (index > 0) {
    factor /= base;
    value += factor * (index % base);
    index /= base;
  }
  return value;
}
TEST(DivergentMath, FiniteSphereArcsineImportanceAgainstFrozenBandSum) {
  const dv::Lamp lamp{ { 8, 0, -47.0f }, 1.2f };  // The fold height is -47.00677 for this event/pose.
  const M pose = Euler(0, .6, 1.1);
  for (double modulation : { 0., .8 }) {
    const Law law{ .6, 0, 1.1, 0, modulation, false };
    double reference = 0, actual = 0, sphere_error = 0;
    constexpr int kNodes = 16384;
    for (int i = 1; i <= kNodes; ++i) {
      const float u = Radical(i, 2), v = Radical(i, 3), w = Radical(i, 5);
      // Uniform volume sphere, independent of the importance transform under test.
      const double radius = lamp.radius * std::cbrt(static_cast<double>(u)), z = 2 * v - 1;
      const double h = std::sqrt(1 - z * z), phi = 2 * kPi * w;
      const V point = Plus(Double(lamp.center), Times({ h * std::cos(phi), h * std::sin(phi), z }, radius));
      sphere_error = std::max(sphere_error, Length(Plus(Double(dv::SampleLamp(lamp, u, v, w)), Times(point, -1))));
      reference += FrozenBand(point, pose, law, lamp);
      const auto chord = dv::SamplePoseLamp(lamp, kEvent, Float(pose), u, v, w);
      if (chord.status == dv::Status::kOk) {
        const auto roots = dv::ClosePoseLamp(chord, kEvent, Float(pose), 0);
        for (int j = 0; j < roots.count; ++j) {
          actual += dv::PoseWeight(lamp, {}, {}, roots.roots[j], law.AzDensity(roots.azimuth[j])) *
                    Observable(Double(roots.roots[j].sky));
        }
      }
    }
    EXPECT_LT(sphere_error, 5e-6);
    EXPECT_GT(reference, 1);
    EXPECT_NEAR(actual / kNodes, reference / kNodes, reference / kNodes * .012);
  }
}

TEST(DivergentMath, OverheadAndSpatialClippingAgainstBandSum) {
  const dv::Beam beam{ 1, 1.7f, .8f, .5f };
  const dv::Medium medium{ 12, 1, -3, 1, 6, .07f };
  for (auto lamp : { kLamp, dv::Lamp{ { 0, 0, 10 }, 0 }, dv::Lamp{ { 0, 0, -10 }, 0 } }) {
    const double band = IntegrateBand({}, lamp, beam, medium, 192);
    EXPECT_GT(band, 0);
    EXPECT_NEAR(IntegrateToroid({}, lamp, beam, medium, 192), band, band * 2e-4);
    if (lamp.center.x != 0) {
      EXPECT_NEAR(IntegratePose({}, lamp, beam, medium, 512), band, band * .035);
    } else {
      const Law nonuniform{ 0, 1, 1, kPi, .75, false };
      const double weighted_band = IntegrateBand(nonuniform, lamp, {}, {}, 192);
      EXPECT_GT(weighted_band, .001);
      EXPECT_NEAR(IntegrateToroid(nonuniform, lamp, {}, {}, 192), weighted_band, weighted_band * 3e-5);
    }
  }
  dv::Placement p{};
  ASSERT_EQ(dv::ToroidGeometry(kLamp.center, kEvent, .65f, 1.2f, p), dv::Status::kOk);
  EXPECT_NEAR(dv::SpatialWeight(kLamp, {}, medium, p.sky, p.incident, p.a, p.b),
              Spatial(Geometry(Double(kLamp.center), kEvent, Double(p.sky)), kLamp, {}, medium), 2e-7);
  const dv::Medium range{ p.b * .99f, 0, 0, 0, 0, 0 };
  EXPECT_EQ(dv::SpatialWeight(kLamp, {}, range, p.sky, p.incident, p.a, p.b), 0);
  const dv::Medium slab{ 0, 1, p.b * p.sky.z + .01f, 0, 0, 0 };
  EXPECT_EQ(dv::SpatialWeight(kLamp, {}, slab, p.sky, p.incident, p.a, p.b), 0);
  const dv::Medium ceiling{ 0, 0, 0, 1, p.b * p.sky.z - .01f, 0 };
  EXPECT_EQ(dv::SpatialWeight(kLamp, {}, ceiling, p.sky, p.incident, p.a, p.b), 0);
  EXPECT_GT(dv::BeamAxis(kLamp, { 1, .5f, .8f, 1.f }).y, 0);
  EXPECT_LT(dv::BeamAxis(kLamp, { 1, .5f, .8f, -1.f }).y, 0);
}

TEST(DivergentMath, Float32GrazingNearLampAndSmallSphereRemainAccurate) {
  for (float angle : { 1e-7f, 1e-5f, .01f, 1.f, 3.14f }) {
    const dv::Event event{ { 0, 0, 1 }, { std::sin(angle), 0, std::cos(angle) }, 1 };
    dv::Placement p{};
    const dv::Lamp lamp{ { 0, 0, 100 }, 0 };
    if (dv::SampleToroid(lamp, {}, {}, lamp.center, event, 1e-4f, .3f, p) != dv::Status::kOk) {
      ADD_FAILURE() << "Grazing triangle failed at angle=" << angle;
      continue;
    }
    EXPECT_TRUE(std::isfinite(p.weight));
    EXPECT_GT(p.weight, 0);
    EXPECT_NEAR(p.weight, angle / std::sin(static_cast<double>(angle)) / 100, p.weight * 3e-6);
  }
  // Meridional scattering planes: tiny but nonzero nz, huge D/r, arcsine endpoints
  // round equal in float. The difference-based atan2 MUST still retain nonzero mass.
  for (float nz : { 1e-3f, 1e-7f, 1e-12f }) {
    const dv::Event event{ { 1, 0, 0 }, dv::Unit({ 0, nz, 1 }), 1 };
    const dv::Mat3 identity{ { 1, 0, 0, 0, 1, 0, 0, 0, 1 } };
    const dv::Lamp lamp{ { 1e5f, 0, 2e4f }, .001f };
    const auto chord = dv::SamplePoseLamp(lamp, event, identity, .4f, .6f, .3f);
    if (chord.status != dv::Status::kOk) {
      ADD_FAILURE() << "Small-sphere chord failed at nz=" << nz;
      continue;
    }
    EXPECT_TRUE(std::isfinite(chord.factor));
    EXPECT_GT(chord.factor, 0);
    EXPECT_NEAR(chord.factor, 2e-5, 1e-10);
  }
  // Wide arcsine spans approach pi from either clipped fold. Their endpoint
  // angle difference is well-conditioned, unlike a tiny signed atan2 numerator.
  for (float height : { -.05f, .05f }) {
    const dv::Lamp lamp{ { 10, 0, height }, .2f };
    const dv::Event event{ { 1, 0, 0 }, Float(Normal({ 0, 1, -.01 })), 1 };
    const dv::Mat3 identity{ { 1, 0, 0, 0, 1, 0, 0, 0, 1 } };
    const auto chord = dv::SamplePoseLamp(lamp, event, identity, .4f, .6f, .3f);
    EXPECT_EQ(chord.status, dv::Status::kOk);
    const V normal = Wedge(Double(event.u), Double(event.v));
    const V point = Plus(Double(chord.point.center), Double(chord.point.offset));
    const double limit = std::hypot(point[0], point[1]) * std::hypot(normal[0], normal[1]) / std::abs(normal[2]);
    const double c = lamp.radius * std::cbrt(static_cast<double>(.4f));
    const double low = std::max(height - c, -limit), high = std::min(height + c, limit);
    const double span = std::asin(high / limit) - std::asin(low / limit);
    EXPECT_GT(span, kPi / 2);
    EXPECT_NEAR(chord.factor, span / (c * std::abs(normal[2])), chord.factor * 3e-6);
  }
}

TEST(DivergentMath, ClosureRootsAndAzimuthProposalAreInvariant) {
  const M pose = Euler(0, .6, 1.1);
  const dv::Vec3 light{ 8, 0, -39.47f };
  const auto roots = dv::ClosePose(light, kEvent, Float(pose), 0, 0);
  ASSERT_EQ(roots.count, 2);
  const float az = .91f;
  const auto rotated = dv::ClosePose(light, kEvent, Float(Euler(az, .6, 1.1)), az, 0);
  ASSERT_EQ(rotated.count, 2);
  for (int i = 0; i < 2; ++i) {
    const auto p = roots.roots[i];
    const V residual = Plus(Plus(Times(Double(p.incident), p.a), Times(Double(p.sky), -p.b)), Double(light));
    EXPECT_LT(Length(residual), 2e-5);
    int match = Length(Plus(Double(p.sky), Times(Double(rotated.roots[0].sky), -1))) < 1e-4 ? 0 : 1;
    EXPECT_LT(Length(Plus(Double(p.sky), Times(Double(rotated.roots[match].sky), -1))), 2e-6);
    EXPECT_NEAR(Wrap(roots.azimuth[i] - rotated.azimuth[match]), 0, 2e-6);
    EXPECT_NEAR(p.weight, rotated.roots[match].weight, p.weight * 2e-6);
  }
  EXPECT_EQ(dv::ClosePose({ 8, 0, 100 }, kEvent, Float(pose), 0, 0).count, 0);
  // No pivot division by tiny s_z/t_z is allowed, even when both directions graze.
  const dv::Event grazing{ { -1, 0, 1e-20f }, { 0, -1, -1e-20f }, 1 };
  const dv::Mat3 identity{ { 1, 0, 0, 0, 1, 0, 0, 0, 1 } };
  const auto tiny = dv::ClosePose({ 10, 0, 0 }, grazing, identity, 0, 0);
  ASSERT_GT(tiny.count, 0);
  EXPECT_TRUE(std::isfinite(tiny.roots[0].weight));
}

TEST(DivergentMath, GrazingOffAxisPoseUsesAnalyticPlane) {
  for (const auto center : { dv::Vec3{ 8, 2, 3 }, dv::Vec3{ 3, -9, -2 }, dv::Vec3{ 0, 0, 10 } }) {
    for (float angle : { 1e-9f, 1e-7f, 1e-5f, .01f }) {
      SCOPED_TRACE(angle);
      const dv::Lamp lamp{ center, 0 };
      const dv::Event event{ { 0, 0, 1 }, { std::sin(angle), 0, std::cos(angle) }, 1 };
      dv::Placement p{};
      if (dv::SampleToroid(lamp, {}, {}, center, event, .5f, .3f, p) != dv::Status::kOk) {
        ADD_FAILURE() << "Grazing off-axis sample failed";
        continue;
      }
      const V axis = Normal(Double(center));
      const V q0 = Normal(Wedge(std::abs(axis[2]) < .75 ? V{ 0, 0, 1 } : V{ 1, 0, 0 }, axis));
      const double phi = 2 * kPi * .3f, alpha = angle * .5;
      const V q = Plus(Times(q0, std::cos(phi)), Times(Wedge(axis, q0), std::sin(phi)));
      const V plane = Normal(Wedge(axis, q));
      const V incident = Plus(Times(axis, -std::cos(angle - alpha)), Times(q, std::sin(angle - alpha)));
      const V third = Wedge(incident, plane);
      const M expected{ -third[0],   plane[0],  incident[0], -third[1],  plane[1],
                        incident[1], -third[2], plane[2],    incident[2] };
      const M actual = Double(p.pose);
      for (int i = 0; i < 9; ++i) {
        EXPECT_NEAR(actual[i], expected[i], 8e-7);
      }
      const V c0{ actual[0], actual[3], actual[6] }, c1{ actual[1], actual[4], actual[7] },
          c2{ actual[2], actual[5], actual[8] };
      for (V a : { c0, c1, c2 }) {
        EXPECT_NEAR(Inner(a, a), 1, 8e-7);
      }
      EXPECT_NEAR(Inner(c0, c1), 0, 4e-7);
      EXPECT_NEAR(Inner(c0, c2), 0, 4e-7);
      EXPECT_NEAR(Inner(c1, c2), 0, 4e-7);
      EXPECT_NEAR(Inner(Wedge(c0, c1), c2), 1, 1e-6);
      EXPECT_LT(Length(Plus(c1, Times(plane, -1))), 1e-6);
      // Final API: only after sampling can a nonuniform Haar density be evaluated.
      const double rho = 1 + .75 * actual[1];
      const double expected_rho = 1 + .75 * expected[1];
      EXPECT_NEAR(p.weight * rho, p.weight * expected_rho, p.weight * 1e-6);
      EXPECT_NEAR(p.weight * rho, dv::ToroidWeight(lamp, {}, {}, event, p, rho, angle), p.weight * 4e-7);
    }
  }
}

TEST(DivergentMath, SubUlpSphereAtFoldPreservesFinalRootMass) {
  const float component = std::sqrt(.5f);
  const dv::Event event{ { -component, -.5f, .5f }, { component, -.5f, .5f }, 1 };
  const dv::Mat3 identity{ { 1, 0, 0, 0, 1, 0, 0, 0, 1 } };
  double max_relative_error = 0, minimum_retained_fraction = 1, max_root_angle_error = 0;
  struct Proposal {
    float azimuth, cosine, sine;
  };
  // Pin the reproduction's float trig inputs: a one-ULP libm difference can
  // move a sub-ULP lamp to the other side of the fold, changing its true mass.
  for (const auto proposal : { Proposal{ 0, 1, 0 }, Proposal{ 1.1f, 0x1.d07b7ep-2f, 0x1.c84c56p-1f },
                               Proposal{ 2.f, -0x1.aa2266p-2f, 0x1.d18f6ep-1f } }) {
    const float azimuth = proposal.azimuth;
    SCOPED_TRACE(azimuth);
    const auto pose = dv::RotatePoseZ(identity, proposal.cosine, proposal.sine);
    // Promote the SAME float matrix and event before multiplying. A float rotation
    // is not exactly orthogonal: assuming |n_xy| == |n_z| changes this tiny lamp's
    // supported mass, even if all later double arithmetic is otherwise correct.
    const V normal = Wedge(Transform(Double(pose), Double(event.u)), Transform(Double(pose), Double(event.v)));
    const double normal_z = std::abs(normal[2]), normal_horizontal = std::hypot(normal[0], normal[1]);
    // Point closure has no retained chord phase/factor to mask its own normal
    // error. The center is outside at 1.1 and inside at 2.0; identity lies exactly
    // on the singular fold and is not a finite point-weight oracle.
    const auto point_roots = dv::ClosePose({ 10, 0, -10 }, event, pose, azimuth, 0);
    if (azimuth == 2.f) {
      const double derivative = 10 * std::sqrt((normal_horizontal - normal_z) * (normal_horizontal + normal_z));
      EXPECT_EQ(point_roots.count, 2);
      for (int k = 0; k < point_roots.count; ++k) {
        EXPECT_NEAR(point_roots.roots[k].weight, 2 / derivative, 2 / derivative * 1e-5);
      }
    } else if (azimuth == 1.1f) {
      EXPECT_EQ(point_roots.count, 0);
    }
    for (float radius : { 1.f, .001f, 1e-6f, 1e-7f }) {
      SCOPED_TRACE(radius);
      const dv::Lamp lamp{ { 10, 0, -10 }, radius };
      double actual = 0, reference = 0;
      int supported = 0, returned = 0;
      constexpr int kSamples = 32768;
      for (int i = 1; i <= kSamples; ++i) {
        const float u = Radical(i, 2), v = Radical(i, 3), w = Radical(i, 5);
        // Double disk quadrature with the singular height integrated analytically.
        // Both roots have positive lengths throughout these Z-rotated fixtures.
        const double cz = std::cbrt(static_cast<double>(u)), c = radius * cz;
        const double rr = radius * std::sqrt(1 - cz * cz), phi = 2 * kPi * v;
        const double h = std::hypot(10 + rr * std::cos(phi), rr * std::sin(phi)) * normal_horizontal / normal_z;
        const double low = std::max(-10 - c, -h), high = std::min(-10 + c, h);
        if (high > low) {
          const double span = std::acos(std::clamp(-high / h, -1., 1.)) - std::acos(std::clamp(-low / h, -1., 1.));
          reference += 2 * span / (c * normal_z);
          ++supported;
        }
        const auto chord = dv::SamplePoseLamp(lamp, event, pose, u, v, w);
        if (chord.status == dv::Status::kOk) {
          const auto roots = dv::ClosePoseLamp(chord, event, pose, azimuth);
          // Check the closure direction separately from the importance weight:
          // a correct sampler factor must not hide a lossy normal in the solver.
          const V point = Plus(Double(chord.point.center), Double(chord.point.offset));
          const double aa = -normal[0] * point[0] - normal[1] * point[1];
          const double bb = -normal[0] * point[1] + normal[1] * point[0];
          const double center = std::atan2(bb, aa);
          const double shift = std::acos(std::clamp(normal[2] * point[2] / std::hypot(aa, bb), -1., 1.));
          returned += roots.count;
          for (int k = 0; k < roots.count; ++k) {
            const double relative_az = roots.azimuth[k] - static_cast<double>(azimuth) - center;
            const double angle_error =
                std::min(std::abs(Wrap(relative_az - shift)), std::abs(Wrap(relative_az + shift)));
            // For sub-ULP lamps the rounded local height changes the reference
            // angle by <1e-6 even at the fold. Larger lamps amplify height rounding
            // there, so they test integrated mass rather than this pointwise ruler.
            if (radius <= 1e-6f) {
              max_root_angle_error = std::max(max_root_angle_error, angle_error);
            }
            EXPECT_TRUE(std::isfinite(roots.roots[k].weight));
            actual += dv::PoseWeight(lamp, {}, {}, roots.roots[k], 1 / (2 * kPi));
          }
        }
      }
      // This float Z rotation moves the fold completely outside the smallest
      // sphere at az=1.1. Assert that dark case explicitly; all other rows must
      // carry positive reference mass, so a vacuous oracle cannot pass unnoticed.
      if (azimuth == 1.1f && radius == 1e-7f) {
        EXPECT_EQ(supported, 0);
        EXPECT_EQ(actual, 0);
      } else {
        EXPECT_GT(supported, kSamples / 2);
      }
      if (supported > 0) {
        minimum_retained_fraction = std::min(minimum_retained_fraction, returned / (2. * supported));
        max_relative_error = std::max(max_relative_error, std::abs(actual / reference - 1));
      }
      EXPECT_EQ(returned, 2 * supported);
      EXPECT_NEAR(actual / kSamples, reference / kSamples, reference / kSamples * 5e-5);
      const auto label = "az" + std::to_string(azimuth) + "_inverse_radius" + std::to_string(1. / radius);
      RecordProperty(label + "_mass", std::to_string(actual / kSamples));
      RecordProperty(label + "_reference", std::to_string(reference / kSamples));
      RecordProperty(label + "_roots", returned);
    }
  }
  EXPECT_LT(max_root_angle_error, 2e-6);
  RecordProperty("max_relative_mass_error_ppb", std::to_string(max_relative_error * 1e9));
  RecordProperty("max_root_angle_error_nanoradians", std::to_string(max_root_angle_error * 1e9));
  RecordProperty("minimum_retained_root_fraction", std::to_string(minimum_retained_fraction));
}

TEST(DivergentMath, SignedDistancesKeepBothBoundedBackscatterBranches) {
  const dv::Mat3 pose{ { 1, 0, 0, 0, 1, 0, 0, 0, 1 } };
  // The vertical equation fixes b. At azimuth 0 or pi the horizontal
  // displacement is +/-20, giving a = b +/- 20 for backscatter.
  const auto check_slope = [&](float slope) {
    SCOPED_TRACE(slope);
    const dv::Lamp lamp{ { 20, 0, 30 * slope }, 0 };
    const dv::Medium medium{ 60, 1, -1.6f, 0, 0, .001f };
    const dv::Event backward{ { -1, 0, 0 }, { 1, 0, -slope }, 1 };
    const auto roots = dv::ClosePose(lamp.center, backward, pose, 0, 0);
    ASSERT_EQ(roots.count, 2);
    EXPECT_LT(roots.roots[0].sky.x * roots.roots[1].sky.x, 0);
    for (const auto& p : roots.roots) {
      const double a = p.sky.x < 0 ? 50 : 10;
      EXPECT_NEAR(p.a, a, 1e-5);
      EXPECT_NEAR(p.b, 30, 1e-5);
      const double expected = 2 * std::exp(-.001 * (a + 30)) / (20 * slope);
      EXPECT_NEAR(dv::PoseWeight(lamp, {}, medium, p, 1 / (2 * kPi)), expected, expected * 1e-6);
    }
    // Forward propagation with the same b would require a negative a.
    const dv::Event forward{ { -1, 0, 0 }, { -1, 0, -slope }, 1 };
    EXPECT_EQ(dv::ClosePose(lamp.center, forward, pose, 0, 0).count, 0);
    const auto short_leg = dv::ClosePose({ 20, 0, 15 * slope }, forward, pose, 0, 0);
    ASSERT_EQ(short_leg.count, 1);
    EXPECT_NEAR(short_leg.roots[0].a, 5, 1e-5);
    EXPECT_NEAR(short_leg.roots[0].b, 15, 1e-5);
  };
  for (float slope : { 0x1p-17f, 0x1p-25f, 0x1p-36f }) {
    check_slope(slope);
  }
}

TEST(DivergentMath, GrazingPoseClosureRetainsLengthsAndSpatialSupport) {
  constexpr float k = 0x1.6a09e6p-1f;
  const dv::Mat3 pose{ { k, 0, k, 0, 1, 0, -k, 0, k } };
  const dv::Lamp lamp{ { k, 0, -k }, 0 };
  const dv::Medium medium{ .6f, 0, 0, 0, 0, 0 };
  for (float angle : { 1e-5f, 1e-7f, 1e-9f }) {
    SCOPED_TRACE(angle);
    const dv::Event event{ { -1, 0, -angle / 2 }, { -1, 0, angle / 2 }, 1 };
    // Same float inputs, independently promoted BEFORE transformation. phi=0
    // is the positive solution since (s+t)/2=-lamp.center. Solve its x/z minor
    // in double, not the production cross/dot length-recovery arithmetic path.
    const V s = Transform(Double(pose), Double(event.u)), t = Transform(Double(pose), Double(event.v));
    const V displacement = Times(Double(lamp.center), -1);
    const double determinant = s[0] * t[2] - s[2] * t[0];
    const double a = (displacement[0] * t[2] - displacement[2] * t[0]) / determinant;
    const double b = (s[0] * displacement[2] - s[2] * displacement[0]) / determinant;
    EXPECT_NEAR(a, .5, 2e-6);
    EXPECT_NEAR(b, .5, 2e-6);
    const auto roots = dv::ClosePose(lamp.center, event, pose, 0, 0);
    EXPECT_GE(roots.count, 1);
    double visible_weight = 0;
    for (int i = 0; i < roots.count; ++i) {
      EXPECT_GT(roots.roots[i].a, 0);
      EXPECT_GT(roots.roots[i].b, 0);
      EXPECT_NEAR(roots.roots[i].a, a, 2e-6);
      EXPECT_NEAR(roots.roots[i].b, b, 2e-6);
      visible_weight += dv::PoseWeight(lamp, {}, medium, roots.roots[i], 1 / (2 * kPi));
    }
    EXPECT_GT(visible_weight, 0);
  }
}

TEST(DivergentMath, GrazingLengthChainPreservesFullPoseAndSplitDisplacement) {
  const dv::Mat3 pose = kMixedPose;
  const dv::Lamp lamp{ { pose.m[0], pose.m[3], pose.m[6] }, 0 };
  double max_length_error = 0;
  for (float angle : { 1e-5f, 1e-7f, 1e-9f }) {
    for (float offset_sign : { -1.f, 0.f, 1.f }) {
      SCOPED_TRACE(angle);
      SCOPED_TRACE(offset_sign);
      const dv::Event event{ { -1, 0, -angle / 2 }, { -1, 0, angle / 2 }, 1 };
      const float step = offset_sign * angle / 16;
      const dv::LampPoint point{ lamp.center, { step * pose.m[2], step * pose.m[5], step * pose.m[8] } };
      const V s = Transform(Double(pose), Double(event.u)), t = Transform(Double(pose), Double(event.v));
      const V displacement = Times(Plus(Double(point.center), Double(point.offset)), -1);
      const double determinant = s[0] * t[2] - s[2] * t[0];
      const double a = (displacement[0] * t[2] - displacement[2] * t[0]) / determinant;
      const double b = (s[0] * displacement[2] - s[2] * displacement[0]) / determinant;
      // The displaced point remains in the same scattering plane, up to its
      // float local-offset rounding. It has positive lengths near 0.5 +/- 1/16.
      EXPECT_GT(a, .4);
      EXPECT_GT(b, .4);
      const auto roots = dv::ClosePoseGeometry(point, event, pose, 0, 0, false, 0);
      EXPECT_EQ(roots.count, 1);
      for (int i = 0; i < roots.count; ++i) {
        max_length_error =
            std::max({ max_length_error, std::abs(roots.roots[i].a - a), std::abs(roots.roots[i].b - b) });
        EXPECT_NEAR(roots.roots[i].a, a, 2e-5);
        EXPECT_NEAR(roots.roots[i].b, b, 2e-5);
        const dv::Medium medium{ .6f, 1, -.5f, 1, 0, .2f };
        EXPECT_GT(dv::PoseWeight(lamp, {}, medium, roots.roots[i], 1 / (2 * kPi)), 0);
      }
    }
  }
  RecordProperty("max_length_error_nanounits", std::to_string(max_length_error * 1e9));
}

TEST(DivergentMath, GrazingSphereClosureKeepsInteriorChordGeometry) {
  const dv::Mat3 pose = kMixedPose;
  for (float angle : { 1e-5f, 1e-7f, 1e-9f }) {
    SCOPED_TRACE(angle);
    const dv::Lamp lamp{ { pose.m[0], pose.m[3], pose.m[6] }, angle / 64 };
    const dv::Event event{ { -1, 0, -angle / 2 }, { -1, 0, angle / 2 }, 1 };
    for (int i = 1; i <= 64; ++i) {
      const auto chord = dv::SamplePoseLamp(lamp, event, pose, Radical(i, 2), Radical(i, 3), Radical(i, 5));
      EXPECT_EQ(chord.status, dv::Status::kOk);
      const auto roots = dv::ClosePoseLamp(chord, event, pose, 0);
      // This ball is only delta/64 wide around the a=b=0.5 solution, far from
      // either positive-length boundary and from its great-circle fold.
      EXPECT_EQ(roots.count, 1);
      for (int j = 0; j < roots.count; ++j) {
        EXPECT_GT(roots.roots[j].a, .4);
        EXPECT_LT(roots.roots[j].a, .6);
        EXPECT_GT(roots.roots[j].b, .4);
        EXPECT_LT(roots.roots[j].b, .6);
        EXPECT_GT(dv::PoseWeight(lamp, {}, { .6f, 0, 0, 0, 0, 0 }, roots.roots[j], 1 / (2 * kPi)), 0);
      }
    }
  }
}

TEST(DivergentMath, CpuPoseInteriorClosesBothPathsBeforeSpatialClipping) {
  constexpr dv::Mat3 id{ { 1, 0, 0, 0, 1, 0, 0, 0, 1 } };
  const float x = std::sqrt(.75f);
  const dv::Event event{ { x, 0, .5f }, { 0, x, .5f }, 1 };
  for (float radius : { 0.f, .01f }) {
    const dv::Lamp lamp{ { 1, 0, -.8f }, radius };
    const auto chord = radius > 0 ? dv::SamplePoseLamp(lamp, event, id, .5f, .25f, .5f) : dv::LampChord{};
    const auto point = Plus(Double(lamp.center), Double(chord.point.offset));
    const auto reference =
        radius > 0 ? dv::ClosePoseLamp(chord, event, id, 0) : dv::ClosePose(lamp.center, event, id, 0, 0);
    const auto roots = dv::PlaceCpuPose(lamp, event, id, 0, {}, true, .5f, .25f, .5f);
    EXPECT_EQ(reference.count, 2);
    EXPECT_EQ(roots.count, 2);
    EXPECT_TRUE(dv::ResolvedPose(roots, {}));
    EXPECT_LT(roots.roots[0].a, roots.roots[1].a);
    for (int i = 0; i < 2; ++i) {
      const auto& p = roots.roots[i];
      // Vertical displacement fixes the sum. Orthogonal horizontal projections fix the sum of squares.
      EXPECT_NEAR(p.a + p.b, -2 * point[2], 1e-6);
      EXPECT_NEAR(x * x * (p.a * p.a + p.b * p.b), point[0] * point[0] + point[1] * point[1], 1e-6);
      EXPECT_NEAR(p.weight, reference.roots[i].weight, 1e-6 * p.weight);
      const float z = p.b * p.sky.z;
      for (dv::Medium medium : { dv::Medium{ p.b, 0, 0, 0, 0, 0 }, { 0, 1, z, 0, 0, 0 }, { 0, 0, 0, 1, z, 0 } }) {
        EXPECT_FALSE(dv::ResolvedPose(roots, medium));
        const auto retry = dv::PlaceCpuPose(lamp, event, id, 0, medium, true, .5f, .25f, .5f);
        EXPECT_EQ(retry.count, 2);
        EXPECT_EQ(retry.roots[i].b, reference.roots[i].b);
        EXPECT_EQ(retry.roots[i].weight, reference.roots[i].weight);
      }
    }
  }
}

TEST(DivergentMath, CpuPoseKeepsCompensatedSupportAtClippedQuarterAndNeighbors) {
  constexpr dv::Mat3 id{ { 1, 0, 0, 0, 1, 0, 0, 0, 1 } };
  constexpr dv::Lamp lamp{ { 1, 0, 0 }, .9f };
  const float disk = std::nextafter(1.f, 0.f);
  const float x = std::sqrt(.75f);
  for (float z : { .5f, -.5f }) {
    const dv::Event event{ { x, 0, z }, { 0, x, z }, 1 };
    // At the quarter, a+b=H/x and a^2+b^2=(H/x)^2, so ab=0. On the
    // supported side the short leg is positive and carries full weight.
    const float edge = z > 0 ? .25f : .75f;
    for (float h : { edge - 1e-5f, std::nextafter(edge, 0.f), edge, std::nextafter(edge, 1.f), edge + 1e-5f }) {
      const auto chord = dv::SamplePoseLamp(lamp, event, id, disk, .25f, h);
      const auto reference = dv::ClosePoseLamp(chord, event, id, 0);
      const auto actual = dv::PlaceCpuPose(lamp, event, id, 0, {}, true, disk, .25f, h);
      EXPECT_EQ(actual.count, reference.count);
      // Within float trig rounding of the edge the contract is the original
      // solver on this platform. Check the analytic signs outside that band.
      if (std::abs(edge - h) > 1e-6f) {
        EXPECT_EQ(actual.count, (edge - h) * z > 0 ? 2 : 0);
      }
      for (int i = 0; i < actual.count; ++i) {
        EXPECT_EQ(actual.roots[i].a, reference.roots[i].a);
        EXPECT_EQ(actual.roots[i].b, reference.roots[i].b);
        EXPECT_EQ(actual.roots[i].weight, reference.roots[i].weight);
      }
    }
  }
}

TEST(DivergentMath, CpuPosePreservesShortPositiveLegOnEitherBranch) {
  constexpr dv::Mat3 id{ { 1, 0, 0, 0, 1, 0, 0, 0, 1 } };
  const float x = std::sqrt(.75f);
  const dv::Event event{ { x, 0, .5f }, { 0, x, .5f }, 1 };
  // a+b=1, so 2ab=1-(h/x)^2. The two solutions exchange a and b.
  for (float h : { std::nextafter(x, 0.f), std::nextafter(x, 1.f) }) {
    const dv::Lamp lamp{ { h, 0, -.5f }, 0 };
    const auto actual = dv::PlaceCpuPose(lamp, event, id, 0, {}, true);
    EXPECT_EQ(actual.count, h < x ? 2 : 0);
    for (int i = 0; i < actual.count; ++i) {
      const auto& p = actual.roots[i];
      EXPECT_GT(std::min(p.a, p.b), 0);
      EXPECT_LT(std::min(p.a, p.b), 1e-6f);
      EXPECT_GT(p.weight, 0);
    }
  }
}

TEST(DivergentMath, CpuPoseRetriesCancellationBeforeRejectingEitherLength) {
  const float k = std::sqrt(.5f);
  const dv::Event event{ { .5f, k, -.5f }, { -.5f, k, .5f }, 1 };
  for (float r : { 1e-11f, 1e-12f, 1e-17f }) {
    const float g = -k * r;
    const dv::Mat3 pose{ { k, g, -k, r, 1, 0, k, g, k } };
    const dv::Lamp lamp{ { 10, 0, r < 1e-15f ? 6.f * r : 5.f * r }, 0 };
    const auto reference = dv::ClosePose(lamp.center, event, pose, 0, 0);
    const auto actual = dv::PlaceCpuPose(lamp, event, pose, 0, {}, true);
    EXPECT_EQ(actual.status, reference.status);
    EXPECT_EQ(actual.count, reference.count);
    for (int i = 0; i < actual.count; ++i) {
      EXPECT_EQ(actual.roots[i].b, reference.roots[i].b);
      EXPECT_EQ(actual.roots[i].weight, reference.roots[i].weight);
    }
  }
}

TEST(DivergentMath, DispatchAndDegeneraciesAreExplicit) {
  EXPECT_EQ(dv::SelectSampler(kLamp, { .5f, .5f, 0 }), dv::Sampler::kToroid);
  EXPECT_EQ(dv::SelectSampler(kLamp, { .01f, .5f, 0 }), dv::Sampler::kPose);
  EXPECT_EQ(dv::SelectSampler(kLamp, { 0, 0, 0 }), dv::Sampler::kPose);
  EXPECT_EQ(dv::SelectSampler(kLamp, { 0, 0, 1 }), dv::Sampler::kUnsupported);
  EXPECT_EQ(dv::SelectSampler({ { 0, 0, 10 }, 0 }, { .01f, .01f, 0 }), dv::Sampler::kToroid);
  EXPECT_EQ(dv::SelectSampler({ { 0, 0, 10 }, 0 }, { 0, 0, 0 }), dv::Sampler::kUnsupported);
  EXPECT_EQ(dv::SelectSampler({ { 0, 0, 10 }, 11 }, { .5f, .5f, 0 }), dv::Sampler::kUnsupported);
  const dv::Mat3 identity{ { 1, 0, 0, 0, 1, 0, 0, 0, 1 } };
  const dv::Event horizontal{ { 1, 0, 0 }, { 0, 1, 0 }, 1 };
  EXPECT_EQ(dv::ClosePose({ 10, 0, 0 }, horizontal, identity, 0, 0).status, dv::Status::kDegenerate);
  EXPECT_EQ(dv::ClosePose({ 0, 0, 10 }, kEvent, identity, 0, 0).status, dv::Status::kDegenerate);
  for (float invalid : { -1.f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN() }) {
    EXPECT_EQ(dv::ClosePose(kLamp.center, kEvent, identity, 0, invalid).status, dv::Status::kInvalid);
  }
}
}  // namespace
