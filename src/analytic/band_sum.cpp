#include "analytic/band_sum.hpp"

#include <algorithm>
#include <cmath>
#include <future>
#include <limits>
#include <thread>
#include <type_traits>
#include <utility>

#include "analytic/axis_pose_density.hpp"
#include "analytic/path_rank.hpp"
#include "analytic/so3.hpp"
#include "core/math.hpp"

namespace lumice::analytic {

namespace {

double Deviation(const double x[3], const double s[3]) {
  return std::acos(math::Clamp1(so3::Dot3(x, s)));
}

// The pixel's W and the event's F have the same columns: direction, tangent toward the
// other ray, and their cross product. Their row dot products give R = W F^T.
struct Frame {
  double rows[3][3];
};

Frame RayFrame(const double dir[3], const double other[3], bool full, double along) {
  double g[3], f[3];
  if (full) {
    // Cross back instead of subtracting nearly parallel rays: the full-SO(3) evaluator
    // requires orthogonality to 64 double epsilons even at small scattering angles.
    so3::Cross3(dir, other, g);
    so3::Cross3(g, dir, f);
  } else {
    for (int j = 0; j < 3; ++j) {
      f[j] = other[j] + along * dir[j];  // original LI third-row projection
    }
  }
  so3::Normalize3(f);  // A collinear pair has no azimuth; propagate NaN/kInvalidPose.
  so3::Cross3(dir, f, g);
  Frame frame;
  for (int j = 0; j < 3; ++j) {
    frame.rows[j][0] = dir[j];
    frame.rows[j][1] = f[j];
    frame.rows[j][2] = g[j];
  }
  return frame;
}

struct EstimateStop {
  const DiscoveryStop* stop = nullptr;
  bool stopped = false;
  bool Poll(size_t i = 0) {
    if (stop && i % 64 == 0) {
      if (stop->token) {
        stop->token->NotePoll(kPollBandEstimate);
      }
      stopped = stopped || stop->Stopped();
    }
    return stopped;
  }
};

// ---- the rank-0 psi average (section 5, "a deterministic alternative") ----

// 16-point Gauss-Legendre panels; the composite rule doubles its panel count until the mass settles.
constexpr int kPsiPanelNodes = 16;
constexpr int kPsiInitialPanels = 4;
constexpr int kPsiMaximumPanels = 1024;
constexpr double kPsiRelativeChange = 1e-6;

struct PanelRule {
  double x[kPsiPanelNodes];
  double w[kPsiPanelNodes];
  PanelRule() { GaussLegendre(kPsiPanelNodes, x, w); }
};

// The twist frame of the sun (independent of the event): e' a unit vector normal to s_hat and
// (s_hat x e'); p, q their zenith components.
struct SunFrame {
  double sz = 0.0;
  double p = 0.0;
  double q = 0.0;
};

SunFrame MakeSunFrame(const double sun[3]) {
  const double z[3] = { 0.0, 0.0, 1.0 };
  double e[3];
  so3::Cross3(z, sun, e);
  if (so3::Norm3(e) < 1e-12) {
    e[0] = 1.0;
    e[1] = 0.0;
    e[2] = 0.0;
  }
  so3::Normalize3(e);
  double se[3];
  so3::Cross3(sun, e, se);
  return { sun[2], e[2], se[2] };
}

// The third row of R_psi = Rot(s_hat, psi) R_0, R_0 u = s_hat, as e_j(psi) = c_j + a_j cos psi +
// b_j sin psi: R_0 b_j = u_j s_hat + f_j e' + g_j (s_hat x e') for any unit f normal to u and g = u
// x f, and the twist about s_hat keeps the s_hat part and turns the rest.
struct TwistRow {
  double c[3];
  double a[3];
  double b[3];
};

TwistRow MakeTwistRow(const double u[3], const SunFrame& sun) {
  // f: the axis least aligned with u, made normal to it.
  int k = 0;
  for (int i = 1; i < 3; i++) {
    if (std::fabs(u[i]) < std::fabs(u[k])) {
      k = i;
    }
  }
  double f[3] = { 0.0, 0.0, 0.0 };
  f[k] = 1.0;
  const double fu = so3::Dot3(f, u);
  for (int i = 0; i < 3; i++) {
    f[i] -= fu * u[i];
  }
  so3::Normalize3(f);
  double g[3];
  so3::Cross3(u, f, g);
  TwistRow t;
  for (int j = 0; j < 3; j++) {
    t.c[j] = u[j] * sun.sz;
    t.a[j] = f[j] * sun.p + g[j] * sun.q;
    t.b[j] = f[j] * sun.q - g[j] * sun.p;
  }
  return t;
}

double RhoAt(const TwistRow& t, const PoseDensity& density, double psi) {
  const double c = std::cos(psi);
  const double s = std::sin(psi);
  return density.Evaluate(t.c[0] + t.a[0] * c + t.b[0] * s, t.c[1] + t.a[1] * c + t.b[1] * s,
                          t.c[2] + t.a[2] * c + t.b[2] * s);
}

template <class Rho>
double Composite(const PanelRule& rule, int panels, double lo, double hi, const Rho& rho,
                 EstimateStop* stop = nullptr) {
  const double width = (hi - lo) / panels;
  double sum = 0.0;
  for (int p = 0; p < panels; p++) {
    if (stop && stop->Poll(p)) {
      return math::kNaN;
    }
    const double mid = lo + (p + 0.5) * width;
    for (int i = 0; i < kPsiPanelNodes; i++) {
      sum += rule.w[i] * rho(mid + 0.5 * width * rule.x[i]);
    }
  }
  return 0.5 * width * sum;
}

// <rho>_psi(u) = (1 / 2 pi) oint rho(R_psi) dpsi, integrated only where the c-axis zenith can reach
// the density's window: e3(psi) = c_3 + A cos(psi - phi_3) sweeps [c_3 - A, c_3 + A], and the psi
// with cos(theta) inside the window's [cos theta_hi, cos theta_lo] are phi_3 +- [t1, t2].
double PsiAverage(const TwistRow& t, const PoseDensity& density, const PanelRule& rule, int panels) {
  double theta_lo = 0.0;
  double theta_hi = 0.0;
  density.ZenithWindow(&theta_lo, &theta_hi);
  auto rho = [&](double psi) { return RhoAt(t, density, psi); };
  const double amplitude = std::hypot(t.a[2], t.b[2]);
  if (amplitude < 1e-12) {
    return Composite(rule, panels, -math::kPiD, math::kPiD, rho) / (2.0 * math::kPiD);
  }
  const double phase = std::atan2(t.b[2], t.a[2]);
  const double high = std::fmin(1.0, (std::cos(theta_lo) - t.c[2]) / amplitude);
  const double low = std::fmax(-1.0, (std::cos(theta_hi) - t.c[2]) / amplitude);
  if (!(low <= high)) {
    return 0.0;  // the zenith never enters the window: rho < exp(-72) of its peak at every twist
  }
  const double t1 = std::acos(high);
  const double t2 = std::acos(low);
  return (Composite(rule, panels, phase + t1, phase + t2, rho) + Composite(rule, panels, phase - t2, phase - t1, rho)) /
         (2.0 * math::kPiD);
}

using Rotation = std::array<double, 9>;
using Knots = std::array<std::vector<double>, 3>;

// R(psi) = C + A cos(psi) + B sin(psi), mapping u to sun at every twist. Independent
// tangent bases only set the origin of psi, not the average over the complete turn.
double AxisPsiAverage(const double u[3], const double sun[3], const double world[2][3], const AxisPoseDensity& density,
                      const Knots& knots, const PanelRule& rule, int panels, uint32_t& flags, EstimateStop& stop) {
  double body[2][3];
  so3::TangentBasis(u, body);
  Rotation c{}, a{}, b{};
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      c[3 * i + j] = sun[i] * u[j];
      a[3 * i + j] = world[0][i] * body[0][j] + world[1][i] * body[1][j];
      b[3 * i + j] = world[1][i] * body[0][j] - world[0][i] * body[1][j];
    }
  }
  // Cut at chart landmarks BEFORE doubling. Two coarse rules can both miss a narrow
  // peak or uniform interval. Latitude uses R22=sin(lat); each angular landmark is a
  // plane through the origin, so its roots automatically include the half-turned leaf.
  std::vector<double> cuts{ -math::kPiD, math::kPiD };
  for (int axis = 0; axis < 3; ++axis) {
    for (double x : knots[axis]) {
      const double sx = std::sin(x), cx = std::cos(x);
      auto project = [&](const Rotation& r) {
        return axis == 1 ? r[8] : axis == 0 ? r[5] * cx - r[2] * sx : r[7] * cx + r[6] * sx;
      };
      const double ac = project(a), bs = project(b), amplitude = std::hypot(ac, bs);
      const double level = (axis == 1 ? sx : 0.0) - project(c);
      if (amplitude > 0 && std::abs(level) <= amplitude) {
        const double phase = std::atan2(bs, ac), offset = std::acos(level / amplitude);
        for (double root : { phase - offset, phase + offset }) {
          cuts.push_back(std::remainder(root, 2 * math::kPiD));
        }
      }
    }
  }
  std::sort(cuts.begin(), cuts.end());
  auto rho = [&](double psi) {
    const double cp = std::cos(psi), sp = std::sin(psi);
    Rotation r;
    for (int j = 0; j < 9; ++j) {
      r[j] = c[j] + a[j] * cp + b[j] * sp;
    }
    const auto v = density.Evaluate(r);
    flags |= v.flags;
    return v.value;
  };
  double sum = 0;
  for (size_t i = 1; i < cuts.size() && !stop.stopped; ++i) {
    if (cuts[i] > cuts[i - 1]) {
      sum += Composite(rule, panels, cuts[i - 1], cuts[i], rho, &stop);
    }
  }
  return sum / (2 * math::kPiD);
}

}  // namespace

bool PixelContains(const double corners[12], const double x[3]) {
  double sum[3] = { 0.0, 0.0, 0.0 };
  for (int k = 0; k < 4; k++) {
    for (int i = 0; i < 3; i++) {
      sum[i] += corners[3 * k + i];
    }
  }
  if (!(so3::Dot3(x, sum) > 0.0)) {
    return false;
  }
  bool positive = false;
  bool negative = false;
  for (int k = 0; k < 4; k++) {
    const double* a = corners + 3 * k;
    const double* b = corners + 3 * ((k + 1) % 4);
    double ab[3];
    so3::Cross3(a, b, ab);
    const double det = so3::Dot3(ab, x);
    positive = positive || det > 0.0;
    negative = negative || det < 0.0;
  }
  return !(positive && negative);
}

namespace {

template <class Density>
void SumEvents(const std::vector<SampleEvent>& events, int n, const double incident[3], const PixelTable& pixels,
               const Density& density, std::vector<PixelValue>* out, uint32_t& flags, EstimateStop& stop,
               const BandSumOptions* options = nullptr) {
  constexpr bool full = std::is_same_v<Density, AxisPoseDensity>;
  const double sun[3] = { -incident[0], -incident[1], -incident[2] };
  auto lower = [&](double d) {
    return std::lower_bound(events.begin(), events.end(), d,
                            [](const SampleEvent& e, double x) { return e.event.deviation < x; }) -
           events.begin();
  };
  const bool uniform = density.IsUniform();
  std::vector<Frame> rows;
  if (!uniform) {
    rows.reserve(events.size());
    for (const SampleEvent& e : events) {
      if (stop.Poll(rows.size())) {
        return;
      }
      rows.push_back(RayFrame(e.event.u, e.event.phi, full, full ? 0.0 : std::cos(e.event.deviation)));
    }
  }
  for (int p = 0; p < pixels.count; p++) {
    if (stop.Poll(p)) {
      return;
    }
    const double* centre = pixels.centre + 3 * static_cast<size_t>(p);
    const double* corners = pixels.corners + 12 * static_cast<size_t>(p);
    PixelValue v;
    v.delta = Deviation(centre, incident);
    v.delta_lo = std::numeric_limits<double>::infinity();
    v.delta_hi = -std::numeric_limits<double>::infinity();
    for (int k = 0; k < 4; k++) {
      const double d = Deviation(corners + 3 * k, incident);
      v.delta_lo = std::fmin(v.delta_lo, d);
      v.delta_hi = std::fmax(v.delta_hi, d);
    }
    if (PixelContains(corners, incident) || PixelContains(corners, sun)) {
      v.status = PixelStatus::kSingular;
      v.value = math::kNaN;
      v.k_eff = math::kNaN;
      out->push_back(v);
      continue;
    }
    double half_width = 0, kernel_norm = v.delta_hi - v.delta_lo;
    if (options && (options->min_half_width_rad > 0 || options->smooth_kernel)) {
      half_width = std::max(0.5 * kernel_norm, options->min_half_width_rad);
      v.delta_lo = std::max(0.0, v.delta - half_width);
      v.delta_hi = std::min(math::kPiD, v.delta + half_width);
      kernel_norm = v.delta_hi - v.delta_lo;
      if (options->smooth_kernel && half_width > 0) {
        // Primitive of 1-|u| on [-1,1]; clipped support keeps the radiance scale.
        auto primitive = [](double u) { return u - 0.5 * u * std::abs(u); };
        kernel_norm = half_width *
                      (primitive((v.delta_hi - v.delta) / half_width) - primitive((v.delta_lo - v.delta) / half_width));
      }
    }
    // [delta_lo, delta_hi): searchsorted left at both ends.
    const size_t begin = lower(v.delta_lo), end = lower(v.delta_hi);
    Frame world{};
    if (!uniform && begin < end) {
      world = RayFrame(sun, centre, full, full ? 0.0 : -so3::Dot3(centre, sun));
    }
    double sum = 0.0;
    double sum_sq = 0.0;
    int positive = 0;
    for (size_t i = begin; i < end; i++) {
      if (stop.Poll(i)) {
        return;
      }
      double rho = 1.0;
      if (!uniform) {
        const Frame& r = rows[i];
        if constexpr (full) {
          Rotation rotation;
          for (int j = 0; j < 9; ++j) {
            rotation[j] = so3::Dot3(world.rows[j / 3], r.rows[j % 3]);
          }
          const auto v_rho = density.Evaluate(rotation);
          flags |= v_rho.flags;
          rho = v_rho.value;
        } else {
          const double* w3 = world.rows[2];
          rho = density.Evaluate(so3::Dot3(w3, r.rows[0]), so3::Dot3(w3, r.rows[1]), so3::Dot3(w3, r.rows[2]));
        }
      }
      const double kernel = options && options->smooth_kernel && half_width > 0 ?
                                std::max(0.0, 1.0 - std::abs(events[i].event.deviation - v.delta) / half_width) :
                                1.0;
      const double c = events[i].weight * rho * kernel;
      sum += c;
      sum_sq += c * c;
      positive += c > 0.0 ? 1 : 0;
    }
    v.k = static_cast<int>(end - begin);
    v.k_rho_pos = positive;
    v.k_eff = sum_sq > 0.0 ? sum * sum / sum_sq : 0.0;
    v.value = sum != 0.0 ? sum / (2.0 * math::kPiD * static_cast<double>(n) * kernel_norm * std::sin(v.delta)) : 0.0;
    out->push_back(v);
  }
}

// Each task owns its accumulator, flags and stop latch. Futures join even on launch/allocation
// failure; no task can outlive these borrowed inputs. Uniform density skips all frame/evaluator work.
void SumParallel(const std::vector<SampleEvent>& events, int n, const double incident[3], const PixelTable& pixels,
                 const AxisPoseDensity& density, const BandSumOptions& options, std::vector<PixelValue>* out,
                 uint32_t& flags, EstimateStop& stop) {
  struct Part {
    std::vector<PixelValue> pixels;
    uint32_t flags = 0;
    EstimateStop stop;
  };
  const int available = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
  const int count = std::max(
      1, std::min({ options.thread_count > 0 ? options.thread_count : available, available, 8, pixels.count }));
  std::vector<std::future<Part>> tasks;
  for (int t = 0; t < count; ++t) {
    const int begin = static_cast<int>(static_cast<int64_t>(pixels.count) * t / count);
    const int end = static_cast<int>(static_cast<int64_t>(pixels.count) * (t + 1) / count);
    auto work = [&, begin, end] {
      Part part;
      part.stop.stop = stop.stop;
      const PixelTable slice{ end - begin, pixels.centre + 3 * static_cast<size_t>(begin),
                              pixels.corners + 12 * static_cast<size_t>(begin), pixels.solid_angle + begin };
      part.pixels.reserve(end - begin);
      SumEvents(events, n, incident, slice, density, &part.pixels, part.flags, part.stop, &options);
      return part;
    };
    tasks.push_back(std::async(count == 1 ? std::launch::deferred : std::launch::async, work));
  }
  for (auto& task : tasks) {
    auto part = task.get();
    flags |= part.flags;
    stop.stopped |= part.stop.stopped;
    out->insert(out->end(), part.pixels.begin(), part.pixels.end());
  }
}

template <class Density>
PointMass ComputeMass(const std::vector<SampleEvent>& events, int n, const double incident[3], const Density& density,
                      uint32_t& flags, EstimateStop& stop, bool& converged) {
  PointMass out;
  if (density.IsUniform()) {
    double sum = 0.0;
    for (size_t i = 0; i < events.size(); ++i) {
      if (stop.Poll(i)) {
        return {};
      }
      sum += events[i].weight;
    }
    converged = true;
    out.m = sum / static_cast<double>(n);
    out.method = PointMassMethod::kLatticeMean;
    return out;
  }
  out.method = PointMassMethod::kPsiAverage;
  const double sun[3] = { -incident[0], -incident[1], -incident[2] };
  constexpr bool full = std::is_same_v<Density, AxisPoseDensity>;
  double world[2][3];
  Knots knots;
  std::vector<TwistRow> twists;
  if constexpr (full) {
    knots = density.TwistKnots();
    so3::TangentBasis(sun, world);
  } else {
    const SunFrame frame = MakeSunFrame(sun);
    twists.reserve(events.size());
    for (const SampleEvent& e : events) {
      twists.push_back(MakeTwistRow(e.event.u, frame));
    }
  }
  static const PanelRule rule;
  auto mass = [&](int panels, const auto& average) {
    double sum = 0.0;
    for (size_t i = 0; i < events.size(); i++) {
      if (stop.Poll(i)) {
        return static_cast<double>(math::kNaN);
      }
      sum += events[i].weight * average(i, panels);
    }
    return sum / static_cast<double>(n);
  };
  auto refine = [&](const auto& average) {
    double previous = mass(kPsiInitialPanels, average);
    for (int panels = 2 * kPsiInitialPanels; panels <= kPsiMaximumPanels; panels *= 2) {
      const double current = mass(panels, average);
      out.m = current;
      out.error = std::fabs(current - previous);
      if (full && (!std::isfinite(current) || stop.stopped)) {
        break;
      }
      if (out.error <= kPsiRelativeChange * std::fabs(current)) {
        converged = true;
        break;
      }
      previous = current;
    }
  };
  if constexpr (full) {
    refine([&](size_t i, int panels) {
      return AxisPsiAverage(events[i].event.u, sun, world, density, knots, rule, panels, flags, stop);
    });
  } else {
    refine([&](size_t i, int panels) { return PsiAverage(twists[i], density, rule, panels); });
  }
  return out;
}

void PlaceMass(double m, const double incident[3], const PixelTable& pixels, std::vector<PixelValue>* out,
               int* point_mass_pixel, EstimateStop& stop) {
  *point_mass_pixel = -1;
  for (int p = 0; p < pixels.count; p++) {
    if (stop.Poll(p)) {
      return;
    }
    PixelValue v;
    v.delta = math::kNaN;
    v.delta_lo = math::kNaN;
    v.delta_hi = math::kNaN;
    v.k_eff = math::kNaN;
    v.value = 0.0;
    if (*point_mass_pixel < 0 && PixelContains(pixels.corners + 12 * static_cast<size_t>(p), incident)) {
      *point_mass_pixel = p;
      v.status = PixelStatus::kPointMass;
      v.value = m / pixels.solid_angle[p];
    }
    out->push_back(v);
  }
}

template <class Density>
BandSumOutput ComputeBandSum(const FaceNormalTable& table, const FacePolygonTable& polygons, const int* slots,
                             int slot_count, double refractive_index, const double incident[3], int n,
                             const PixelTable& pixels, const Density& density, const DiscoveryStop* stop,
                             const BandSumOptions* options = nullptr) {
  BandSumOutput out;
  EstimateStop post;
  out.rank_zero = IsRankZeroPath(table, slots, slot_count);
  if constexpr (std::is_same_v<Density, AxisPoseDensity>) {
    post.stop = stop;
    out.pinned = density.HasPinnedAxis();
    out.truncated = stop && stop->Stopped();
    if (out.pinned || out.truncated) {
      return out;
    }
  }
  IceDiscovery sampler(table, polygons, slots, slot_count, refractive_index, incident);
  auto events = sampler.BuildEvents(n, stop, &out.completed_samples);
  out.truncated = out.completed_samples < n;
  out.kept_count = static_cast<int>(events.size());
  if (post.stop && (out.truncated || post.Poll())) {
    out.truncated = true;
    return out;
  }
  std::vector<PixelValue> raster;
  raster.reserve(static_cast<size_t>(pixels.count));
  PointMass mass;
  bool converged = false;
  int placement = -1;
  if (out.rank_zero) {
    mass = ComputeMass(events, n, incident, density, out.density_flags, post, converged);
    if (!post.stopped) {
      PlaceMass(mass.m, incident, pixels, &raster, &placement, post);
    }
  } else {
    if constexpr (std::is_same_v<Density, AxisPoseDensity>) {
      if (options && pixels.count > 0) {
        SumParallel(events, n, incident, pixels, density, *options, &raster, out.density_flags, post);
      } else {
        SumEvents(events, n, incident, pixels, density, &raster, out.density_flags, post);
      }
    } else {
      SumEvents(events, n, incident, pixels, density, &raster, out.density_flags, post);
    }
  }
  if (post.Poll()) {
    out.truncated = true;
    return out;
  }
  out.m = mass.m;
  out.m_error = mass.error;
  out.method = mass.method;
  out.point_mass_pixel = placement;
  out.m_converged = converged && !out.truncated;
  out.pixels = std::move(raster);
  return out;
}

}  // namespace

void BandSumOnEvents(const std::vector<SampleEvent>& events, int n, const double incident[3], const PixelTable& pixels,
                     const PoseDensity& density, std::vector<PixelValue>* out) {
  uint32_t flags = 0;
  EstimateStop post;
  SumEvents(events, n, incident, pixels, density, out, flags, post);
}

PointMass RankZeroMass(const std::vector<SampleEvent>& events, int n, const double incident[3],
                       const PoseDensity& density) {
  uint32_t flags = 0;
  bool converged = false;
  EstimateStop post;
  return ComputeMass(events, n, incident, density, flags, post, converged);
}

void PlacePointMass(double m, const double incident[3], const PixelTable& pixels, std::vector<PixelValue>* out,
                    int* point_mass_pixel) {
  EstimateStop post;
  PlaceMass(m, incident, pixels, out, point_mass_pixel, post);
}

BandSumOutput BandSum(const FaceNormalTable& table, const FacePolygonTable& polygons, const int* slots, int slot_count,
                      double refractive_index, const double incident[3], int n, const PixelTable& pixels,
                      const PoseDensity& density, const DiscoveryStop* stop) {
  return ComputeBandSum(table, polygons, slots, slot_count, refractive_index, incident, n, pixels, density, stop);
}

BandSumOutput BandSum(const FaceNormalTable& table, const FacePolygonTable& polygons, const int* slots, int slot_count,
                      double refractive_index, const double incident[3], int n, const PixelTable& pixels,
                      const AxisPoseDensity& density, const DiscoveryStop* stop) {
  return ComputeBandSum(table, polygons, slots, slot_count, refractive_index, incident, n, pixels, density, stop);
}

BandSumOutput BandSum(const FaceNormalTable& table, const FacePolygonTable& polygons, const int* slots, int slot_count,
                      double refractive_index, const double incident[3], int n, const PixelTable& pixels,
                      const AxisPoseDensity& density, const BandSumOptions& options, const DiscoveryStop* stop) {
  return ComputeBandSum(table, polygons, slots, slot_count, refractive_index, incident, n, pixels, density, stop,
                        &options);
}

}  // namespace lumice::analytic
