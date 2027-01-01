#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <memory_resource>
#include <stdexcept>
#include <utility>
#include <vector>

#include "analytic/caustic_internal.hpp"
#include "analytic/curve_profile.hpp"
#include "analytic/path_chain.hpp"
#include "analytic/so3.hpp"

namespace lumice::analytic {
namespace {
using caustic_detail::CheckStop;
using caustic_detail::Context2D;
using caustic_detail::CopyNodeToEvent;
using caustic_detail::Eval1D;
using caustic_detail::Eval2DJet1;
using caustic_detail::Evaluate1DAlongTangent;
using caustic_detail::Evaluate2DJet1;
using caustic_detail::EvaluateCorridorOpen;
using caustic_detail::GridCoord;
using caustic_detail::HalfBranch2D;
using caustic_detail::IsSeedCoveredByCurves;
using caustic_detail::MakeFamily1DParams;
using caustic_detail::MarginLip;
using caustic_detail::NodeFromEval1D;
using caustic_detail::NumericalZeroSigmaFloor;
using caustic_detail::ProjectOntoCaustic;
using caustic_detail::ProjectOutcome;
using caustic_detail::ProjectResult;
using caustic_detail::Seed2D;
using caustic_detail::StitchCausticCurve;
using caustic_detail::Trace1DWithEvaluator;
using caustic_detail::TraceHalfBranch2D;
using caustic_detail::WrapAxis;

struct FiberBudgetExceeded : std::runtime_error {
  FiberBudgetExceeded() : std::runtime_error("collapsed-fiber evaluation budget exhausted") {}
};

// Axis-aligned maps and Euler-pole spin admit affine transverse/fiber charts.
// Other rank-one maps correct F(q)=F(base) with the Jacobian, never pinned-slice sky-distance suppression.
struct FiberChart {
  const Context2D& ctx;
  int base_axis;
  int fiber_axis;
  bool pole = false;
  bool aligned = false;
  bool affine = false;
  bool regular = false;
  double coefficient = 0;
  mutable bool unresolved = false;
  double sign = 1.0;
  double reference[3]{};
  PoseAxis domain;
  const DiscoveryStop* stop = nullptr;
  mutable int evaluations = 0;

  FiberChart(const Context2D& c, const double seed[3], const DiscoveryStop* token = nullptr)
      : ctx(c), base_axis(c.ax0), fiber_axis(c.ax1), stop(token) {
    so3::Copy3(seed, reference);
    const double q[2] = { seed[c.ax0], seed[c.ax1] };
    auto e = Evaluate2DJet1(c, q, false);
    if (e.sigma1 <= NumericalZeroSigmaFloor(e.margin.min_effective_margin)) {
      for (int i = 0; i < 9 && !CheckStop(stop); ++i) {
        for (int j = 0; j < 9 && !CheckStop(stop); ++j) {
          const double probe[2] = { GridCoord(i, 9, c.manifold.axes[c.ax0]), GridCoord(j, 9, c.manifold.axes[c.ax1]) };
          const auto candidate = Evaluate2DJet1(c, probe, false);
          if (candidate.valid && candidate.sigma1 > e.sigma1) {
            e = candidate;
          }
        }
      }
    }
    regular = e.valid && e.sigma1 > NumericalZeroSigmaFloor(e.margin.min_effective_margin);
    pole = c.ax0 == 0 && c.ax1 == 2 && std::fabs(std::sin(seed[1])) <= 64 * std::numeric_limits<double>::epsilon();
    sign = std::cos(seed[1]) >= 0 ? 1.0 : -1.0;
    if (!pole && so3::Norm3(e.x2) > so3::Norm3(e.x1)) {
      std::swap(base_axis, fiber_axis);
    }
    if (!pole && !c.manifold.axes[base_axis].periodic && c.manifold.axes[fiber_axis].periodic &&
        so3::Norm3(fiber_axis == c.ax0 ? e.x1 : e.x2) > 1e-10 * e.sigma1) {
      std::swap(base_axis, fiber_axis);
    }
    const double* xb = base_axis == c.ax0 ? e.x1 : e.x2;
    const double* xf = base_axis == c.ax0 ? e.x2 : e.x1;
    coefficient = so3::Dot3(xb, xf) / std::max(so3::Dot3(xb, xb), 1e-30);
    affine = !pole;
    // A null derivative at one seed is not global invariance: validate the affine kernel on a domain lattice.
    for (int i = 0; i < 9 && affine && !CheckStop(stop); ++i) {
      for (int j = 0; j < 9 && affine && !CheckStop(stop); ++j) {
        const double qij[2] = { GridCoord(i, 9, c.manifold.axes[c.ax0]), GridCoord(j, 9, c.manifold.axes[c.ax1]) };
        const auto v = Evaluate2DJet1(c, qij, false);
        if (!v.valid || v.sigma1 <= NumericalZeroSigmaFloor(v.margin.min_effective_margin)) {
          continue;
        }
        const double* b = base_axis == c.ax0 ? v.x1 : v.x2;
        const double* f = base_axis == c.ax0 ? v.x2 : v.x1;
        double residual[3];
        for (int k = 0; k < 3; ++k) {
          residual[k] = f[k] - coefficient * b[k];
        }
        // Propagate derivative roundoff through f-coefficient*b; grazing Snell conditioning amplifies it.
        affine = so3::Norm3(residual) <= 1e-10 * v.sigma1 + (1 + std::fabs(coefficient)) *
                                                                NumericalZeroSigmaFloor(v.margin.min_effective_margin);
      }
    }
    aligned = affine && std::fabs(coefficient) <= 1e-12;
    if (aligned) {
      coefficient = 0;
    }
    domain = c.manifold.axes[base_axis];
    if (affine && !domain.periodic && coefficient != 0) {
      const auto& f = c.manifold.axes[fiber_axis];
      domain = PoseAxis::FreeRad(domain.min_val + coefficient * (coefficient > 0 ? f.min_val : f.max_val),
                                 domain.max_val + coefficient * (coefficient > 0 ? f.max_val : f.min_val));
    }
    if (pole) {
      // A periodic angle supplies the entire quotient once. The other angle is
      // the fiber coordinate, so restricted pole rectangles retain both triangles.
      if (c.manifold.axes[2].periodic) {
        base_axis = 2;
        fiber_axis = 0;
      }
      const auto& az = c.manifold.axes[0];
      const auto& roll = c.manifold.axes[2];
      domain = (az.periodic || roll.periodic) ?
                   PoseAxis::FreeRad(0, 2 * math::kPiD, true) :
                   PoseAxis::FreeRad(az.min_val + sign * (sign > 0 ? roll.min_val : roll.max_val),
                                     az.max_val + sign * (sign > 0 ? roll.max_val : roll.min_val));
    }
  }
  double Base(const double p[3]) const {
    return pole ? p[0] + sign * p[2] : p[base_axis] + (affine ? coefficient * p[fiber_axis] : 0);
  }
  std::array<double, 2> Bounds(double t) const {
    const auto& f = ctx.manifold.axes[fiber_axis];
    double lo = f.min_val, hi = f.max_val;
    if ((pole || (affine && coefficient != 0)) && !ctx.manifold.axes[base_axis].periodic) {
      const auto& b = ctx.manifold.axes[base_axis];
      const double cb = pole ? (base_axis == 0 ? 1.0 : sign) : 1.0;
      const double cf = pole ? (fiber_axis == 0 ? 1.0 : sign) : coefficient;
      const double a = (t - cb * b.min_val) / cf;
      const double z = (t - cb * b.max_val) / cf;
      lo = std::max(lo, std::min(a, z));
      hi = std::min(hi, std::max(a, z));
    }
    return { lo, hi };
  }
  void Parameters(double t, double f, double p[3], double tangent[3]) const {
    so3::Copy3(reference, p);
    std::fill_n(tangent, 3, 0.0);
    p[base_axis] = WrapAxis(t, domain);
    p[fiber_axis] = WrapAxis(f, ctx.manifold.axes[fiber_axis]);
    tangent[base_axis] = 1.0;
    if (pole) {
      if (base_axis == 2) {
        p[2] = sign * (t - p[0]);
        tangent[2] = sign;
      } else {
        p[0] = t - sign * p[2];
      }
      for (int a : { 0, 2 }) {
        p[a] = WrapAxis(p[a], ctx.manifold.axes[a]);
      }
    } else if (affine) {
      p[base_axis] = WrapAxis(t - coefficient * f, ctx.manifold.axes[base_axis]);
    }
    // Repair only ULP-sized quotient-subtraction overshoot at admitted endpoints, never genuine domain exits.
    for (int axis : { ctx.ax0, ctx.ax1 }) {
      const auto& a = ctx.manifold.axes[axis];
      const double roundoff = 16 * std::numeric_limits<double>::epsilon() *
                              std::max({ 1.0, std::fabs(t), std::fabs(f), std::fabs(a.min_val), std::fabs(a.max_val) });
      if (!a.periodic && p[axis] >= a.min_val - roundoff && p[axis] <= a.max_val + roundoff) {
        p[axis] = std::clamp(p[axis], a.min_val, a.max_val);
      }
    }
  }
  Eval1D At(double t, double f, Corridor* corridor, bool need_area) const {
    double p[3], tangent[3];
    Parameters(t, f, p, tangent);
    if (!pole && !affine) {
      // Correct the level fiber using dF, not a stationary-throughput equation.
      // The transverse chart transports X_t and its Jacobian to every member.
      double anchor[3];
      so3::Copy3(reference, anchor);
      anchor[base_axis] = p[base_axis];
      auto raw = [&](const double q[3]) {
        return Evaluate1DAlongTangent(ctx.table, ctx.slots, ctx.slot_count, ctx.refractive_index, ctx.sun_dir, q,
                                      tangent, nullptr, false, false);
      };
      const auto e0 = raw(anchor);
      if (!e0.valid) {
        unresolved = true;
        return e0;
      }
      for (int it = 0; it < 32 && !CheckStop(stop); ++it) {
        auto e = raw(p);
        if (!e.valid) {
          // A closed initial representative is not evidence of an empty fiber.
          // Recover a level-set seed over the transverse domain, then correct it.
          double best_residual = std::numeric_limits<double>::infinity();
          for (int j = 0; j < 65 && !CheckStop(stop); ++j) {
            double candidate[3];
            so3::Copy3(p, candidate);
            candidate[base_axis] = GridCoord(j, 65, ctx.manifold.axes[base_axis]);
            const auto trial = raw(candidate);
            if (!trial.valid) {
              continue;
            }
            double r[3];
            for (int k = 0; k < 3; ++k) {
              r[k] = trial.sky[k] - e0.sky[k];
            }
            if (so3::Norm3(r) < best_residual) {
              best_residual = so3::Norm3(r);
              p[base_axis] = candidate[base_axis];
              e = trial;
            }
          }
        }
        if (!e.valid || e.sky_speed <= 1e-14) {
          unresolved = true;
          return {};
        }
        double residual[3];
        for (int k = 0; k < 3; ++k) {
          residual[k] = e.sky[k] - e0.sky[k];
        }
        if (so3::Norm3(residual) < 1e-11) {
          const double jacobian = so3::Dot3(e0.dx, e.dx) / (e.sky_speed * e.sky_speed);
          tangent[base_axis] = jacobian;
          auto corrected = Evaluate1DAlongTangent(ctx.table, ctx.slots, ctx.slot_count, ctx.refractive_index,
                                                  ctx.sun_dir, p, tangent, corridor, need_area, false);
          corrected.fiber_measure = std::fabs(jacobian);
          return corrected;
        }
        const double correction = so3::Dot3(residual, e.dx) / (e.sky_speed * e.sky_speed);
        p[base_axis] -= std::clamp(correction, -0.2, 0.2);
        const auto& b = ctx.manifold.axes[base_axis];
        if (!caustic_detail::InAxisBounds(p[base_axis], b)) {
          unresolved = true;
          return {};
        }
        p[base_axis] = WrapAxis(p[base_axis], b);
      }
      unresolved = true;
      return {};
    }
    for (int axis : { ctx.ax0, ctx.ax1 }) {
      if (!caustic_detail::InAxisBounds(p[axis], ctx.manifold.axes[axis], 1e-12)) {
        return {};
      }
    }
    return Evaluate1DAlongTangent(ctx.table, ctx.slots, ctx.slot_count, ctx.refractive_index, ctx.sun_dir, p, tangent,
                                  corridor, need_area, false);
  }
};

bool TirDiagnostics(const Context2D& ctx, const double pose[9], double* disc) {
  std::fill_n(disc, kMaxFaceCount, std::numeric_limits<double>::quiet_NaN());
  if (!ValidateRotation(pose)) {
    return false;
  }
  const double incident[3] = { -ctx.sun_dir[0], -ctx.sun_dir[1], -ctx.sun_dir[2] };
  ChainInterfaceDiagnostics<double> diag;
  double outgoing[3];
  const bool valid = TracePathChain(ctx.table, ctx.slots, ctx.slot_count, ctx.refractive_index, incident, pose,
                                    outgoing, nullptr, nullptr, &diag);
  for (int k = 1; k < diag.reached && k < ctx.slot_count - 1; ++k) {
    if (diag.incidence[k] > 0) {
      disc[k] = diag.discriminant[k];
    }
  }
  return valid;
}

struct FiberValue {
  double f = 0;
  Eval1D eval;
  double weight = 0;
  double integrand = 0;
  double area = 0;
  double transmission = 0;
  AxisDensityValue rho;
  bool has_margin = false;
};
struct FiberScan {
  CollapsedFiberSummary summary;
  Eval1D witness;
  std::vector<FiberValue> values;
  std::vector<std::array<double, 2>> intervals;
};

FiberScan ScanFiber(const FiberChart& chart, double t, double previous, Corridor* corridor,
                    const AxisPoseDensity* density, const DiscoveryStop* stop, bool integrate,
                    bool retain_samples = false, const PathIntrinsic* optical_path = nullptr, bool probe_only = false,
                    bool need_witness = true) {
  FiberScan out;
  integrate = integrate && corridor;
  probe_only = probe_only && integrate;
  chart.unresolved = false;
  if (!chart.regular) {
    out.summary.budget_truncated = true;  // unresolved chart, not an empty physical fiber
    return out;
  }
  const auto bounds = chart.Bounds(t);
  const double lo = bounds[0], hi = bounds[1], span = hi - lo;
  if (!(span > 0) || CheckStop(stop)) {
    out.summary.budget_truncated = CheckStop(stop);
    if (span == 0 && !out.summary.budget_truncated) {
      out.witness = chart.At(t, lo, corridor, integrate);
      out.summary.available = integrate && corridor;
      out.witness.corridor_open = false;
      out.witness.fiber = out.summary;
    }
    return out;
  }
  const auto& ctx = chart.ctx;
  const double optical_index = optical_path ? optical_path->field().RefractiveIndex() : ctx.refractive_index;
  std::pmr::monotonic_buffer_resource arena;
  std::pmr::map<double, FiberValue> cache{ &arena };
  double best = -1;
  double max_corridor_margin = -std::numeric_limits<double>::infinity();
  const double cutoff_margin = corridor ? 16 * std::sqrt(corridor->Eps()) : 0;
  double chosen = std::clamp(previous, lo, hi);
  Eval1D fallback, best_optical;
  OpticalMarginVerdict optical_envelope;
  optical_envelope.min_effective_margin = -std::numeric_limits<double>::infinity();
  auto margin_at = [&](FiberValue& v) {
    if (!v.has_margin && v.eval.valid && integrate && corridor) {
      const double body[3] = { -v.eval.u[0], -v.eval.u[1], -v.eval.u[2] };
      v.eval.corridor_margin = corridor->OverlapMargin(body, optical_index);
      max_corridor_margin = std::max(max_corridor_margin, v.eval.corridor_margin);
      v.has_margin = true;
    }
  };
  auto at = [&](double f, bool need_margin = false) -> const FiberValue& {
    // Check before insertion: the monotonic arena cannot reclaim individual
    // nodes. A depth limit alone permits millions of large Eval1D records.
    if (cache.find(f) == cache.end()) {
      if (cache.size() >= static_cast<size_t>(ctx.params.collapsed_cache_entries) ||
          chart.evaluations >= ctx.params.collapsed_evaluations) {
        throw FiberBudgetExceeded{};
      }
      ++chart.evaluations;
    }
    auto [found, inserted] = cache.try_emplace(f);
    if (!inserted) {
      if (need_margin) {
        margin_at(found->second);
      }
      return found->second;
    }
    auto& v = found->second;
    v.f = f;
    if (!CheckStop(stop)) {
      const double incident[3] = { -ctx.sun_dir[0], -ctx.sun_dir[1], -ctx.sun_dir[2] };
      // TracePathChain writes every consumed scratch slot; optical's published fields keep their defaults.
      double directions[3 * (kMaxFaceCount + 1)], factors[kMaxFaceCount];
      PathOutputs optical{};
      optical.segment_directions = directions;
      optical.interface_transmittances = factors;
      bool physical = false;
      if (chart.affine || chart.pole) {
        // Scalar tracing owns domain margins; only published nodes need transverse Jets.
        chart.Parameters(t, f, v.eval.param, v.eval.tangent);
        EulerPose(v.eval.param[0], v.eval.param[1], v.eval.param[2], v.eval.pose);
        WorldToBody(v.eval.pose, ctx.sun_dir, v.eval.u);
        double margins[kMaxDomainMargins]{};
        ChainDomain domain;
        domain.margins = margins;
        physical = TracePathChain(ctx.table, ctx.slots, ctx.slot_count, optical_index, incident, v.eval.pose,
                                  optical.outgoing_direction, integrate ? &optical : nullptr, &domain);
        v.eval.margin = ClassifyChainMargins(physical, domain, ctx.slot_count);
        v.eval.valid = physical;
        if (physical) {
          for (int k = 0; k < 3; ++k) {
            v.eval.sky[k] = -optical.outgoing_direction[k];
          }
        }
      } else {
        v.eval = chart.At(t, f, nullptr, false);
        physical = ValidateRotation(v.eval.pose) &&
                   TracePathChain(ctx.table, ctx.slots, ctx.slot_count, optical_index, incident, v.eval.pose,
                                  optical.outgoing_direction, integrate ? &optical : nullptr, nullptr);
      }
      if (physical && integrate && corridor) {
        const double body[3] = { -v.eval.u[0], -v.eval.u[1], -v.eval.u[2] };
        if (need_margin) {
          margin_at(v);
        }
        // A negative common inradius certifies emptiness. Keep a length-scaled
        // roundoff band consistent with the fiber's negative-radius cutoff.
        if (!need_margin || !(v.eval.corridor_margin < -cutoff_margin)) {
          v.area = corridor->Evaluate(body, optical_index).value;
        }
        v.transmission = optical.fresnel_transmission;
        v.weight = v.area * v.transmission;
        v.integrand = v.weight * v.eval.fiber_measure;
        v.eval.corridor_open = v.area > 0;
      }
      if (density && v.eval.valid) {
        std::array<double, 9> r;
        std::copy_n(v.eval.pose, 9, r.begin());
        v.rho = density->Evaluate(r);
      }
    }
    if (v.eval.margin.min_effective_margin > optical_envelope.min_effective_margin) {
      optical_envelope = v.eval.margin;
      best_optical = v.eval;
    }
    if (v.eval.valid && !fallback.valid) {
      fallback = v.eval;
    }
    if (v.weight > best) {
      best = v.weight;
      chosen = f;
    }
    return v;
  };
  constexpr int kCells = 128;
  const double df = span / kCells;
  std::vector<double> knots;
  knots.reserve(kCells * 2);
  auto consider = [&](double f) { (void)at(f); };
  if (!integrate && previous >= lo && previous <= hi) {
    const auto& anchor = at(previous).eval;
    if (anchor.valid && anchor.margin.valid) {
      out.witness = chart.At(t, previous, nullptr, false);
      return out;
    }
  }
  double max_margin = -1e100;
  for (int i = 0; i <= kCells && !CheckStop(stop); ++i) {
    const double f = lo + df * i;
    knots.push_back(f);
    const auto& e = at(f, true).eval;
    max_margin = std::max(max_margin, e.valid ? (integrate ? e.corridor_margin : e.margin.min_effective_margin) :
                                                e.margin.min_effective_margin);
    if (!integrate && e.valid && e.margin.valid) {
      out.witness = chart.At(t, f, nullptr, false);
      return out;
    }
  }
  // Refine negative overlap maxima too: open lobes may lie entirely between grid samples.
  for (int i = 0; i <= kCells && !CheckStop(stop); ++i) {
    if (probe_only && best > 16 * corridor->Eps()) {
      break;  // existence is proved; peak-weight optimization belongs only to published fibers
    }
    auto score = [&](double f) {
      const auto& v = at(f, true);
      return v.weight > 0 ?
                 v.weight :
                 std::min(0.0, v.eval.valid && integrate ? v.eval.corridor_margin : v.eval.margin.min_effective_margin);
    };
    const double f = lo + df * i;
    const double s = score(f);
    if ((i > 0 && s < score(f - df)) || (i < kCells && s < score(f + df))) {
      continue;
    }
    // A flat closed/full-circle cell contains no bracketed peak.
    if (i > 0 && i < kCells && s == score(f - df) && s == score(f + df)) {
      continue;
    }
    double a = std::max(lo, f - df), b = std::min(hi, f + df);
    constexpr double kGolden = 0.6180339887498948482;
    double c = b - kGolden * (b - a), d = a + kGolden * (b - a);
    for (int it = 0; it < 40 && !CheckStop(stop); ++it) {
      if (score(c) < score(d)) {
        a = c;
        c = d;
        d = a + kGolden * (b - a);
      } else {
        b = d;
        d = c;
        c = b - kGolden * (b - a);
      }
    }
    const double peak = 0.5 * (a + b);
    consider(peak);
    knots.push_back(peak);
    if (!integrate && at(peak).eval.valid && at(peak).eval.margin.valid) {
      out.witness = chart.At(t, peak, nullptr, false);
      return out;
    }
  }
  if (!integrate) {
    out.witness = best_optical;
    if (out.witness.valid) {
      const double selected = out.witness.param[chart.fiber_axis];
      out.witness = chart.At(t, selected, nullptr, false);
    }
    out.witness.margin = optical_envelope;
    return out;
  }
  // Near-tangent subcell lobes and isolated positives need the full interval/integral
  // authority. Scale the inradius uncertainty band as a length from the area threshold.
  if (probe_only && (best > 16 * corridor->Eps() || max_corridor_margin < -cutoff_margin)) {
    out.witness = chart.At(t, best > 0 ? chosen : fallback.param[chart.fiber_axis], nullptr, false);
    out.witness.margin = optical_envelope;
    out.witness.corridor_open = best > 0;
    out.witness.corridor_margin = std::isfinite(max_corridor_margin) ? max_corridor_margin : max_margin;
    return out;
  }
  // Seed density landmarks: two zero Gaussian estimates cannot discover narrow compact support.
  if (density) {
    const auto landmarks = density->TwistKnots();
    for (int axis : { chart.fiber_axis, chart.base_axis }) {
      if (axis != chart.fiber_axis && !chart.pole && chart.affine && chart.coefficient == 0) {
        continue;
      }
      const auto& axis_domain = ctx.manifold.axes[axis];
      for (double landmark : landmarks[static_cast<size_t>(axis)]) {
        if (CheckStop(stop)) {
          break;
        }
        if (axis == 1) {
          landmark = 0.5 * math::kPiD - landmark;
        }
        const double first = std::ceil((axis_domain.min_val - landmark) / math::kPiD);
        const double count = std::ceil(axis_domain.Span() / math::kPiD) + 2;
        for (int j = 0; j < count && j < 4096 && !CheckStop(stop); ++j) {
          const double angle = landmark + (first + j) * math::kPiD;
          double f = angle;
          if (axis != chart.fiber_axis) {
            if (!chart.pole && !chart.affine) {
              // Pull density landmarks through the curved fiber, not just its displayed null coordinate.
              auto residual = [&](double fx) {
                const auto& e = at(fx).eval;
                return e.valid ? caustic_detail::DeltaAxis(e.param[axis], angle, axis_domain) :
                                 std::numeric_limits<double>::quiet_NaN();
              };
              for (int cell = 0; cell < kCells && !CheckStop(stop); ++cell) {
                double a = lo + cell * df, b = a + df;
                const double ra = residual(a), rb = residual(b);
                if (!std::isfinite(ra) || !std::isfinite(rb)) {
                  continue;
                }
                if (ra == 0) {
                  knots.push_back(a);
                }
                if ((ra > 0) == (rb > 0)) {
                  continue;
                }
                for (int it = 0; it < 40 && !CheckStop(stop); ++it) {
                  const double mid = 0.5 * (a + b), rm = residual(mid);
                  if (!std::isfinite(rm)) {
                    break;
                  }
                  ((rm > 0) == (ra > 0) ? a : b) = mid;
                }
                const double crossing = 0.5 * (a + b);
                // Reject the opposite angular cut, which is not a density knot.
                if (std::fabs(residual(crossing)) < 1e-8) {
                  knots.push_back(crossing);
                }
              }
              continue;
            }
            const double cb = chart.pole ? (chart.base_axis == 0 ? 1.0 : chart.sign) : 1.0;
            const double cf = chart.pole ? (chart.fiber_axis == 0 ? 1.0 : chart.sign) : chart.coefficient;
            f = (t - cb * angle) / cf;
          }
          if (f > lo && f < hi) {
            knots.push_back(f);
          }
        }
        out.summary.budget_truncated = out.summary.budget_truncated || count > 4096;
      }
    }
  }
  std::sort(knots.begin(), knots.end());
  std::vector<double> walls;
  for (size_t i = 1; i < knots.size() && !CheckStop(stop); ++i) {
    double a = knots[i - 1], b = knots[i];
    const bool open = at(a).weight > 0;
    if (open == (at(b).weight > 0)) {
      continue;
    }
    for (int it = 0; it < ctx.params.bisection_iters && !CheckStop(stop); ++it) {
      const double mid = 0.5 * (a + b);
      ((at(mid).weight > 0) == open ? a : b) = mid;
    }
    walls.push_back(0.5 * (a + b));
  }
  knots.insert(knots.end(), walls.begin(), walls.end());
  std::sort(knots.begin(), knots.end());
  // Internal reflection is physically valid on both sides of TIR, but its Fresnel
  // coefficient has a sqrt corner. Split those corners, not the event/witness search.
  auto discriminants = [&](double f) {
    ChainInterfaceDiagnostics<double> diag;
    const auto& v = at(f);
    if (!v.eval.valid) {
      std::fill_n(diag.discriminant, kMaxFaceCount, std::numeric_limits<double>::quiet_NaN());
      return diag;
    }
    const double incident[3] = { -ctx.sun_dir[0], -ctx.sun_dir[1], -ctx.sun_dir[2] };
    double outgoing[3];
    TracePathChain(ctx.table, ctx.slots, ctx.slot_count, optical_index, incident, v.eval.pose, outgoing, nullptr,
                   nullptr, &diag);
    return diag;
  };
  std::vector<double> corners;
  for (size_t i = 1; ctx.slot_count > 2 && i < knots.size() && !CheckStop(stop); ++i) {
    const double left = knots[i - 1], right = knots[i];
    if (right <= left || (at(left).area <= 0 && at(right).area <= 0)) {
      continue;
    }
    const auto left_diag = discriminants(left), right_diag = discriminants(right);
    for (int step = 1; step + 1 < ctx.slot_count && !CheckStop(stop); ++step) {
      double a = left, b = right;
      const double da = left_diag.discriminant[step], db = right_diag.discriminant[step];
      if (!std::isfinite(da) || !std::isfinite(db) || (da > 0) == (db > 0)) {
        continue;
      }
      for (int it = 0; it < ctx.params.bisection_iters && !CheckStop(stop); ++it) {
        const double mid = 0.5 * (a + b), dm = discriminants(mid).discriminant[step];
        if (!std::isfinite(dm)) {
          break;
        }
        ((dm > 0) == (da > 0) ? a : b) = mid;
      }
      const double root = 0.5 * (a + b);
      if (at(root).area > 0) {
        corners.push_back(root);
      }
    }
  }
  knots.insert(knots.end(), corners.begin(), corners.end());
  std::sort(knots.begin(), knots.end());
  knots.erase(std::unique(knots.begin(), knots.end()), knots.end());
  double integral = 0, area_integral = 0, weighted = 0, error = 0, weighted_error = 0, fiber_length = 0;
  bool measuring = true;
  bool density_ok = density != nullptr;
  double peak_rho = 0;
  bool finite_density = true;
  for (const auto& item : cache) {
    finite_density = finite_density && item.second.rho.flags == 0 && std::isfinite(item.second.rho.value);
    if (std::isfinite(item.second.rho.value)) {
      peak_rho = std::max(peak_rho, std::fabs(item.second.rho.value));
    }
  }
  // Each leaf receives its width's share of the global scale floor, plus a
  // relative allowance. Summing accepted leaves costs at most 2e-7 times the
  // aggregate scale (below the 1e-6 gate), independently of subdivision depth.
  double active_span = span;
  auto scale_floor = [&] { return std::max(0.0, best) * span * 1e-6; };
  auto weighted_floor = [&] { return std::max(1e-12, scale_floor() * peak_rho); };
  auto quadrature = [&](auto& self, double a, double b, int depth) -> void {
    if (CheckStop(stop) || b <= a) {
      return;
    }
    // Open Gaussian rules exclude shared support endpoints, avoiding false nonconvergence at rho jumps.
    const double mid = 0.5 * (a + b), half = 0.5 * (b - a);
    double coarse = 0, fine = 0, af = 0, wc = 0, wf = 0, mc = 0, mf = 0;
    for (double x : { -0.5773502691896257645, 0.5773502691896257645 }) {
      const auto& v = at(mid + half * x);
      coarse += half * v.integrand;
      mc += half * v.eval.fiber_measure;
      out.summary.density_flags |= v.rho.flags;
      density_ok = density_ok && v.rho.flags == 0 && std::isfinite(v.rho.value);
      wc += half * v.integrand * v.rho.value;
    }
    constexpr double kX[4] = { -0.8611363115940525752, -0.3399810435848562648, 0.3399810435848562648,
                               0.8611363115940525752 };
    constexpr double kW[4] = { 0.3478548451374538574, 0.6521451548625461426, 0.6521451548625461426,
                               0.3478548451374538574 };
    for (int i = 0; i < 4 && !CheckStop(stop); ++i) {
      const auto& v = at(mid + half * kX[i]);
      fine += half * kW[i] * v.integrand;
      af += half * kW[i] * v.area * v.eval.fiber_measure;
      mf += half * kW[i] * v.eval.fiber_measure;
      out.summary.density_flags |= v.rho.flags;
      density_ok = density_ok && v.rho.flags == 0 && std::isfinite(v.rho.value);
      wf += half * kW[i] * v.integrand * v.rho.value;
    }
    const double fraction = (b - a) / active_span;
    const double tolerance = 1e-7 * std::max(std::fabs(fine), scale_floor() * fraction);
    const double weighted_tolerance = 1e-7 * std::max(std::fabs(wf), weighted_floor() * fraction);
    const bool refine = std::fabs(fine - coarse) > tolerance || std::fabs(mf - mc) > 1e-7 * (b - a) ||
                        (density_ok && std::fabs(wf - wc) > weighted_tolerance);
    if (depth < 16 && refine) {
      self(self, a, 0.5 * (a + b), depth + 1);
      self(self, 0.5 * (a + b), b, depth + 1);
    } else {
      error += std::fabs(fine - coarse);
      weighted_error += std::fabs(wf - wc);
      if (measuring) {
        fiber_length += mf;
      }
      integral += fine;
      area_integral += af;
      weighted += wf;
    }
  };
  // Refined negative peaks allow a shortcut, but irregular density keeps the original open Gaussian rules.
  const bool closed_affine =
      best <= 0 && max_corridor_margin < -cutoff_margin && (chart.affine || chart.pole) && finite_density;
  if (closed_affine) {
    fiber_length = span;
  }
  for (size_t i = 1; !closed_affine && i < knots.size() && !CheckStop(stop); ++i) {
    quadrature(quadrature, knots[i - 1], knots[i], 0);
  }
  // Reconstruct walls from discovery AND quadrature nodes, including any newly discovered subcell lobe.
  std::vector<std::pair<double, bool>> states;
  for (const auto& item : cache) {
    states.emplace_back(item.first, item.second.weight > 0);
  }
  walls.clear();
  for (size_t i = 1; i < states.size() && !CheckStop(stop); ++i) {
    if (states[i - 1].second == states[i].second) {
      continue;
    }
    double a = states[i - 1].first, b = states[i].first;
    for (int it = 0; it < ctx.params.bisection_iters && !CheckStop(stop); ++it) {
      const double mid = 0.5 * (a + b);
      ((at(mid).weight > 0) == states[i - 1].second ? a : b) = mid;
    }
    walls.push_back(0.5 * (a + b));
  }
  std::vector<double> edges{ lo };
  edges.insert(edges.end(), walls.begin(), walls.end());
  edges.push_back(hi);
  for (size_t i = 1; i < edges.size() && !CheckStop(stop); ++i) {
    if (at(0.5 * (edges[i - 1] + edges[i])).weight > 0) {
      out.intervals.push_back({ edges[i - 1], edges[i] });
    }
  }
  // Keep discovery/density landmarks: one panel per lobe would lose narrow rho support.
  knots.insert(knots.end(), walls.begin(), walls.end());
  std::sort(knots.begin(), knots.end());
  integral = area_integral = weighted = error = weighted_error = 0;
  measuring = false;
  active_span = 0;
  for (const auto& interval : out.intervals) {
    active_span += interval[1] - interval[0];
  }
  for (const auto& interval : out.intervals) {
    if (CheckStop(stop)) {
      break;
    }
    double left = interval[0];
    for (double right : knots) {
      if (CheckStop(stop) || right >= interval[1]) {
        break;
      }
      if (right <= left) {
        continue;
      }
      quadrature(quadrature, left, right, 0);
      left = right;
    }
    quadrature(quadrature, left, interval[1], 0);
  }
  const bool periodic = ctx.manifold.axes[chart.fiber_axis].periodic && std::fabs(span - 2 * math::kPiD) < 1e-10;
  int lobes = static_cast<int>(out.intervals.size());
  if (periodic && lobes > 1 && out.intervals.front()[0] == lo && out.intervals.back()[1] == hi) {
    --lobes;
  }
  // Near ties retain an actually open old witness, never a closed interpolant.
  double reference = previous;
  if (periodic) {
    reference = WrapAxis(reference, ctx.manifold.axes[chart.fiber_axis]);
  }
  if (reference >= lo && reference <= hi && at(reference).weight > 0 && at(reference).weight >= best * (1 - 1e-6)) {
    chosen = reference;
  }
  // Spectral summaries certify an open section, not a representative ray. Keep
  // publishing/event callers on their existing recovery authority.
  bool recoverable = !need_witness;
  if (need_witness && integral > 0 && !out.intervals.empty() && corridor) {
    auto recover = [&](double f) {
      const auto& v = at(f);
      const double body[3] = { -v.eval.u[0], -v.eval.u[1], -v.eval.u[2] };
      CorridorDiagnostics diagnostics;
      const auto area = corridor->Evaluate(body, optical_index, &diagnostics);
      RepresentativePath ray;
      return area.value > 0 && corridor->RecoverRepresentativePath(diagnostics, &ray) == RecoveryStatus::kOk;
    };
    recoverable = recover(chosen);
    if (!recoverable) {
      for (const auto& candidate : cache) {
        if (CheckStop(stop)) {
          break;
        }
        if (candidate.second.weight >= best * (1 - 1e-6) && recover(candidate.first)) {
          chosen = candidate.first;
          recoverable = true;
          break;
        }
      }
      out.summary.budget_truncated = !recoverable;
    }
  }
  // An isolated positive cutoff sample has no positive-width interval and cannot be a finite-measure witness.
  const bool fiber_open = integral > 0 && !out.intervals.empty();
  out.witness = fiber_open ? at(chosen).eval : (fallback.valid ? fallback : best_optical);
  if (out.witness.valid) {
    const double selected = out.witness.param[chart.fiber_axis];
    out.witness = chart.At(t, selected, nullptr, false);
  }
  out.witness.margin = optical_envelope;
  out.summary.available = corridor != nullptr;
  out.summary.has_chart = true;
  so3::Copy3(chart.reference, out.summary.chart_param);
  out.summary.base_coordinate = t;
  out.summary.corridor_open = fiber_open;
  out.summary.witness_open = fiber_open && recoverable && out.witness.valid && at(chosen).area > 0;
  out.summary.integral = integral;
  out.summary.area_integral = area_integral;
  out.summary.area_average = fiber_length > 0 ? area_integral / fiber_length : std::numeric_limits<double>::quiet_NaN();
  out.summary.effective_transmission =
      area_integral > 0 ? integral / area_integral : std::numeric_limits<double>::quiet_NaN();
  out.summary.average = fiber_length > 0 ? integral / fiber_length : std::numeric_limits<double>::quiet_NaN();
  out.summary.open_lobe_count = lobes;
  double min_weight = best;
  for (int i = 0; i <= kCells && !CheckStop(stop); ++i) {
    min_weight = std::min(min_weight, at(lo + df * i).weight);
  }
  out.summary.is_plateau = best > 0 && best - min_weight <= 1e-10 * best;
  out.summary.budget_truncated = out.summary.budget_truncated || CheckStop(stop) || chart.unresolved ||
                                 error > 1e-6 * std::max(integral, scale_floor()) ||
                                 (density_ok && weighted_error > 1e-6 * std::max(weighted, weighted_floor()));
  if (density_ok) {
    out.summary.weighted_integral = weighted;
    if (std::isfinite(out.witness.sky_speed) && out.witness.sky_speed > ctx.params.speed_tol) {
      out.summary.line_density = weighted / out.witness.sky_speed;
    }
  }
  // Refined positive peaks enter quadrature; cancellation/incompleteness cannot certify witness equivalence.
  if (retain_samples) {
    // Inspect the uniform grid, peaks, walls and witness, not the quadrature work mesh.
    knots.insert(knots.end(), edges.begin(), edges.end());
    knots.push_back(chosen);
    for (const auto& interval : out.intervals) {
      knots.push_back(0.5 * (interval[0] + interval[1]));
    }
    std::sort(knots.begin(), knots.end());
    knots.erase(std::unique(knots.begin(), knots.end()), knots.end());
    PoseCurve mesh;
    mesh.kind = PoseCurveKind::kCollapsed2D;
    for (double f : knots) {
      mesh.nodes.push_back(NodeFromEval1D(at(f).eval, f));
      const int i = static_cast<int>(mesh.nodes.size()) - 1;
      if (i > 0 && at(knots[static_cast<size_t>(i - 1)]).eval.valid && at(f).eval.valid) {
        CurveSegment segment;
        segment.kind = CurveSegmentKind::kArc;
        segment.start_idx = i - 1;
        segment.end_idx = i;
        mesh.segments.push_back(segment);
      }
    }
    CurveRefinementCallbacks cb;
    cb.midpoint = [&](const PoseCurveNode& a, const PoseCurveNode& b) -> std::optional<PoseCurveNode> {
      if (CheckStop(stop)) {
        return std::nullopt;
      }
      const double f = 0.5 * (a.arclength + b.arclength);
      const auto& v = at(f);
      return v.eval.valid ? std::optional<PoseCurveNode>(NodeFromEval1D(v.eval, f)) : std::nullopt;
    };
    cb.quantities = [&](const PoseCurveNode& node) {
      const auto& v = at(node.arclength);
      return std::array<double, 4>{ v.area, v.transmission, v.weight, 0.0 };
    };
    // Q² uses the native fiber coordinate, not transverse sky speed or a jumping witness.
    RefinePoseCurve(&mesh, cb, {}, density);
    for (const auto& node : mesh.nodes) {
      out.values.push_back(at(node.arclength));
    }
  }
  out.summary.evaluations = static_cast<int>(cache.size());
  out.witness.corridor_open = out.summary.corridor_open;
  // Event localization uses length-scaled geometric overlap, never the non-Lipschitz AT integral.
  out.witness.corridor_margin = std::isfinite(max_corridor_margin) ? max_corridor_margin : max_margin;
  out.witness.fiber = out.summary;
  return out;
}

// A slice crossing is a base event only if its discriminant vanishes along the reachable fiber.
// Test reached steps even when the exit is invalid; require a valid, open witness separately.
bool SharedFiberTir(const FiberChart& chart, double t, int step, double tolerance, Corridor* corridor,
                    const Context2D& optics, Eval1D* witness = nullptr, const PathIntrinsic* optical_path = nullptr) {
  if (!chart.regular || chart.unresolved) {
    return false;
  }
  const auto bounds = chart.Bounds(t);
  if (!(bounds[1] > bounds[0])) {
    return false;
  }
  auto accept = [&](const Eval1D& e) {
    double disc[kMaxFaceCount];
    const double body[3] = { -e.u[0], -e.u[1], -e.u[2] };
    if (!e.valid || !TirDiagnostics(optics, e.pose, disc) || !std::isfinite(disc[step]) ||
        std::abs(disc[step]) > tolerance ||
        (corridor && !(corridor->Evaluate(body, optics.refractive_index).value > 0))) {
      return false;
    }
    if (witness) {
      *witness = e;
    }
    return true;
  };
  int reached = 0;
  bool open = false;
  for (int j = 0; j <= 128 && !CheckStop(chart.stop); ++j) {
    const auto e = chart.At(t, bounds[0] + (bounds[1] - bounds[0]) * j / 128, nullptr, false);
    double disc[kMaxFaceCount];
    TirDiagnostics(optics, e.pose, disc);
    if (std::isfinite(disc[step])) {
      ++reached;
      if (std::abs(disc[step]) > tolerance) {
        return false;
      }
    }
    open = open || accept(e);
  }
  if (reached <= 1 || chart.unresolved || CheckStop(chart.stop)) {
    return false;
  }
  if (!open && corridor) {
    // A lattice miss is not an empty fiber: reuse the overlap-margin peak refinement,
    // including negative maxima, and keep the published witness in the reference chart.
    const auto scan =
        ScanFiber(chart, t, bounds[0], corridor, nullptr, chart.stop, true, false, optical_path, true, false);
    open = accept(scan.witness);
  }
  return open && !chart.unresolved && !CheckStop(chart.stop);
}

CausticTraceResult TraceRank1Fibration(const Context2D& ctx, const double seed[3], Corridor* corridor,
                                       const DiscoveryStop* stop, const AxisPoseDensity* density) {
  FiberChart chart(ctx, seed, stop);
  double previous = 0, optical_previous = 0;
  bool unresolved = !chart.regular;
  // Translate resource exhaustion into the continuation's normal partial-return
  // path, so its in-progress fragments survive. Keep caller cancellation separate.
  volatile int exhausted = 0;
  bool caller_stopped = false;
  DiscoveryStop trace_stop = stop ? *stop : DiscoveryStop{};
  trace_stop.interrupted = &exhausted;
  const auto stopped = [&] {
    if (CheckStop(stop)) {
      caller_stopped = true;
      exhausted = 1;
    }
    return CheckStop(&trace_stop);
  };
  const auto budgeted = [&](auto&& evaluate) -> Eval1D {
    if (stopped()) {
      return {};
    }
    try {
      return evaluate();
    } catch (const FiberBudgetExceeded&) {
      exhausted = 1;
      unresolved = true;
      return {};
    }
  };
  std::map<double, Eval1D> evaluated;
  const auto remember = [&](double t, const Eval1D& value) {
    const auto position = evaluated.lower_bound(t);
    if (position != evaluated.end() && position->first == t) {
      position->second = value;
      return;
    }
    // Tiny legal continuation steps can otherwise grow the base cache even
    // when every individual fiber scan is cheap and bounded.
    if (evaluated.size() >= static_cast<size_t>(ctx.params.collapsed_cache_entries)) {
      exhausted = 1;
      unresolved = true;
      return;
    }
    evaluated.emplace_hint(position, t, value);
  };
  auto evaluator = [&](double t, bool need_corridor) {
    return budgeted([&]() -> Eval1D {
      const auto found = evaluated.find(t);
      if (found != evaluated.end() && (!need_corridor || !corridor || found->second.fiber.available)) {
        if (need_corridor && found->second.valid) {
          previous = found->second.param[chart.fiber_axis];
        }
        return found->second;
      }
      auto scan = ScanFiber(chart, t, need_corridor ? previous : optical_previous, corridor, nullptr, stop,
                            need_corridor && corridor);
      if (scan.witness.valid) {
        optical_previous = scan.witness.param[chart.fiber_axis];
      }
      unresolved = unresolved || scan.summary.budget_truncated || chart.unresolved;
      scan.witness.valid = scan.witness.valid && scan.witness.margin.valid;
      if (scan.witness.valid && (need_corridor || corridor == nullptr)) {
        previous = scan.witness.param[chart.fiber_axis];
      }
      if (!CheckStop(stop)) {
        remember(t, scan.witness);
      }
      return scan.witness;
    });
  };
  auto probe = [&](double t, bool need_witness) {
    return budgeted([&]() -> Eval1D {
      const auto found = evaluated.find(t);
      if (found != evaluated.end() && found->second.fiber.available) {
        return found->second;
      }
      auto scan = ScanFiber(chart, t, previous, corridor, nullptr, stop, true, false, nullptr, !need_witness);
      unresolved = unresolved || chart.unresolved || (need_witness && scan.summary.budget_truncated);
      scan.witness.valid = scan.witness.valid && scan.witness.margin.valid;
      if (need_witness && !CheckStop(stop)) {
        remember(t, scan.witness);
      }
      return scan.witness;
    });
  };
  const caustic_detail::FunctionRef<Eval1D(double, bool)> refinement(probe);
  auto trace_params = MakeFamily1DParams(ctx.params);
  // Two transverse samples per 2D seed cell set quotient resolution, not a separate 360-node prepass.
  // Optical/corridor events retain their own bisection.
  trace_params.scan_samples = std::max(16, 2 * ctx.params.seed_grid_n);
  auto out =
      Trace1DWithEvaluator(chart.domain, chart.base_axis, ctx.slot_count, MarginLip(ctx.refractive_index), evaluator,
                           corridor != nullptr, trace_params, &trace_stop, corridor ? &refinement : nullptr);
  out.generic_rank = 1;
  out.coverage.budget_truncated = out.coverage.budget_truncated || unresolved;
  out.coverage.unresolved_singularities += unresolved ? 1 : 0;
  for (auto& c : out.curves) {
    c.kind = PoseCurveKind::kCollapsed2D;
    // The witness roll is not canonical: only fiber-shared critical surfaces are base events.
    const double tir_tolerance =
        MarginLip(ctx.refractive_index) * (chart.domain.Span() * std::ldexp(1.0, -ctx.params.bisection_iters) +
                                           std::sqrt(std::numeric_limits<double>::epsilon()));
    c.events.erase(std::remove_if(c.events.begin(), c.events.end(),
                                  [&](const CurveEvent& event) {
                                    if (event.kind != CurveEventKind::kTirOnset || stopped()) {
                                      return event.kind == CurveEventKind::kTirOnset;
                                    }
                                    double tangent[3]{};
                                    tangent[chart.base_axis] = 1;
                                    const auto e = Evaluate1DAlongTangent(ctx.table, ctx.slots, ctx.slot_count,
                                                                          ctx.refractive_index, ctx.sun_dir,
                                                                          event.param, tangent, nullptr, false, false);
                                    if (!e.valid || std::fabs(e.internal_disc[event.detail_index]) > tir_tolerance) {
                                      return true;
                                    }
                                    try {
                                      return !SharedFiberTir(chart, chart.Base(event.param), event.detail_index,
                                                             tir_tolerance, corridor, ctx);
                                    } catch (const FiberBudgetExceeded&) {
                                      exhausted = 1;
                                      unresolved = true;
                                      return true;
                                    }
                                  }),
                   c.events.end());
    if (!stopped()) {
      auto node_at = [&](double t, double s) -> std::optional<PoseCurveNode> {
        if (stopped()) {
          return std::nullopt;
        }
        const auto e = probe(t, true);
        return e.valid ? std::optional<PoseCurveNode>(caustic_detail::NodeFromEval1D(e, s)) : std::nullopt;
      };
      CurveRefinementCallbacks cb;
      cb.midpoint = [&](const PoseCurveNode& a, const PoseCurveNode& b) {
        const double ta = a.fiber.has_chart ? a.fiber.base_coordinate : chart.Base(a.param);
        const double tb = b.fiber.has_chart ? b.fiber.base_coordinate : chart.Base(b.param);
        return node_at(ta + 0.5 * caustic_detail::DeltaAxis(tb, ta, chart.domain), 0.5 * (a.arclength + b.arclength));
      };
      cb.event_node = [&](const CurveEvent& event) {
        const auto& anchor = *std::lower_bound(c.nodes.begin(), c.nodes.end(), event.arclength,
                                               [](const PoseCurveNode& n, double s) { return n.arclength < s; });
        const double t = anchor.fiber.has_chart ? anchor.fiber.base_coordinate + event.arclength - anchor.arclength :
                                                  chart.Base(event.param);
        auto node = node_at(t, event.arclength);
        if (node) {
          so3::Copy3(event.param, node->param);
          so3::Copy3(event.sky, node->sky);
          std::copy_n(event.pose, 9, node->pose);
          WorldToBody(node->pose, ctx.sun_dir, node->u);
        }
        return node;
      };
      cb.quantities = [](const PoseCurveNode& node) -> std::array<double, 4> {
        return { node.fiber.average, node.fiber.area_average, node.fiber.effective_transmission,
                 std::numeric_limits<double>::quiet_NaN() };
      };
      CurveRefinementParams refinement_params;
      refinement_params.node_budget = ctx.params.refine_chords ? 64 : 0;
      refinement_params.max_nodes = static_cast<size_t>(trace_params.max_nodes_per_branch);
      RefinePoseCurve(&c, cb, refinement_params, density);
    }
    for (const auto& node : c.nodes) {
      c.coverage.budget_truncated = c.coverage.budget_truncated || node.fiber.budget_truncated;
    }
    out.coverage.budget_truncated = out.coverage.budget_truncated || c.coverage.budget_truncated;
  }
  // Exhaustion during pre-scan can precede the first assembled fragment.
  // Retain the actual optically valid seed, never an invented empty sky fiber.
  if (exhausted && unresolved && out.curves.empty()) {
    auto witness = chart.At(chart.Base(seed), seed[chart.fiber_axis], nullptr, false);
    witness.fiber.budget_truncated = true;
    witness.fiber.has_chart = true;
    so3::Copy3(chart.reference, witness.fiber.chart_param);
    witness.fiber.base_coordinate = chart.Base(seed);
    witness.fiber.integral = witness.fiber.average = witness.fiber.area_integral = witness.fiber.area_average =
        std::numeric_limits<double>::quiet_NaN();
    PoseCurve curve;
    curve.kind = PoseCurveKind::kCollapsed2D;
    curve.nodes.push_back(NodeFromEval1D(witness, 0));
    out.curves.push_back(std::move(curve));
  }
  if (unresolved) {
    out.coverage.unresolved_singularities = std::max(1, out.coverage.unresolved_singularities);
    for (auto& curve : out.curves) {
      curve.coverage.budget_truncated = true;
      curve.coverage.unresolved_singularities = std::max(1, curve.coverage.unresolved_singularities);
      curve.coverage.closed = false;
    }
    out.coverage.closed = false;
  }
  out.stop_requested = caller_stopped || CheckStop(stop);
  out.coverage.budget_truncated = out.coverage.budget_truncated || out.stop_requested || unresolved;
  return out;
}
}  // namespace

CollapsedFiber EvaluateCollapsedFiber(const PathIntrinsic& path, const AxisPoseDensity& density,
                                      const PoseManifold& manifold, const double sun[3], const PoseCurveNode& base,
                                      const std::vector<const PathIntrinsic*>& wavelengths, const DiscoveryStop* stop,
                                      bool evaluate_profiles) {
  CollapsedFiber out;
  if (!manifold.IsValid() || manifold.Dimension() != 2 || !ValidateUnitVector(sun) || !ValidateRotation(base.pose)) {
    return out;
  }
  const auto& field = path.field();
  PoseCurve validation_curve;
  validation_curve.kind = PoseCurveKind::kCollapsed2D;
  validation_curve.nodes.push_back(base);
  const auto validation = EvaluateCurveProfile(validation_curve, path, density, manifold, sun, wavelengths);
  if (!validation.nodes.front().context_valid || !validation.nodes.front().main.valid) {
    return out;
  }
  int axes[3];
  manifold.FreeAxes(axes);
  CausticContinuationParams params;
  const Context2D ctx{ field.table(), field.slots(), field.SlotCount(), field.RefractiveIndex(), sun, manifold, axes[0],
                       axes[1],       params };
  const double* chart_seed = base.fiber.has_chart ? base.fiber.chart_param : base.param;
  const double local_q[2] = { base.param[axes[0]], base.param[axes[1]] };
  const auto local = Evaluate2DJet1(ctx, local_q, false);
  if (local.sigma1 > NumericalZeroSigmaFloor(local.margin.min_effective_margin) &&
      local.sigma2 > params.rank_tol * local.sigma1 && local.generator_cross >= params.pole_tol) {
    return out;
  }
  FiberChart chart(ctx, chart_seed, stop);
  const auto incomplete = [&] {
    CollapsedFiberSummary summary;
    summary.has_chart = true;
    so3::Copy3(chart.reference, summary.chart_param);
    summary.base_coordinate = base.fiber.has_chart ? base.fiber.base_coordinate : chart.Base(base.param);
    summary.evaluations = chart.evaluations;
    summary.budget_truncated = true;
    summary.integral = summary.average = summary.area_integral = summary.area_average =
        std::numeric_limits<double>::quiet_NaN();
    return summary;
  };
  out.summary = incomplete();
  try {
    auto scan = ScanFiber(chart, base.fiber.has_chart ? base.fiber.base_coordinate : chart.Base(base.param),
                          base.param[chart.fiber_axis], &path.corridor(), &density, stop, true, true);
    if (scan.witness.valid && so3::AngleBetween(scan.witness.sky, base.sky) > 1e-8) {
      return out;
    }
    out.summary = scan.summary;
    out.open_intervals = std::move(scan.intervals);
    for (size_t i = 0; i < scan.values.size() && !CheckStop(stop); ++i) {
      const auto& v = scan.values[i];
      CollapsedFiberSample sample;
      // Keep scalar pose/u: Jet recomputation can move clipping-boundary samples across their last ULP.
      sample.node = NodeFromEval1D(v.eval, 0);
      sample.main_valid = v.eval.valid;
      if (evaluate_profiles) {
        sample.profile = EvaluateCollapsedSampleProfile(sample.node, sample.main_valid, base.sky, path, density,
                                                        manifold, sun, wavelengths);
      }
      sample.coordinate = v.f;
      sample.weight = v.weight;
      sample.corridor_open = v.eval.valid && v.area > 0;
      if (v.eval.valid && std::equal(v.eval.param, v.eval.param + 3, scan.witness.param)) {
        out.witness_index = static_cast<int>(i);
      }
      out.samples.push_back(std::move(sample));
    }
    for (const auto* wavelength : wavelengths) {
      out.wavelengths.push_back(ScanFiber(chart,
                                          base.fiber.has_chart ? base.fiber.base_coordinate : chart.Base(base.param),
                                          base.param[chart.fiber_axis], &wavelength->corridor(), &density, stop, true,
                                          false, wavelength, /*probe_only=*/false, /*need_witness=*/false)
                                    .summary);
    }
    out.summary.budget_truncated = out.summary.budget_truncated || CheckStop(stop);
  } catch (const FiberBudgetExceeded&) {
    // Preserve completed channels and the requested channel layout. An
    // uncomputed channel is incomplete, not missing and not a zero integral.
    if (!out.summary.available) {
      out.summary = incomplete();
    }
    out.wavelengths.resize(wavelengths.size(), incomplete());
    if (out.samples.empty()) {
      CollapsedFiberSample sample;
      sample.node = base;
      sample.coordinate = base.param[chart.fiber_axis];
      sample.main_valid = true;  // The context and main optics were validated above.
      sample.weight = std::numeric_limits<double>::quiet_NaN();
      if (evaluate_profiles) {
        sample.profile =
            EvaluateCollapsedSampleProfile(sample.node, true, base.sky, path, density, manifold, sun, wavelengths);
      }
      out.samples.push_back(std::move(sample));
      out.witness_index = 0;
    }
  }
  return out;
}

SpectralTirResult ScanCurveTir(const PoseCurve& curve, const PathIntrinsic& path, const PoseManifold& manifold,
                               const double sun[3], const std::vector<const PathIntrinsic*>& wavelengths,
                               const DiscoveryStop* stop) {
  // Reuse the profile input contract, including ordered comparison-path validation.
  PoseCurve empty;
  empty.kind = curve.kind;
  const AxisPoseDensity density{ AxisDistribution{} };
  (void)EvaluateCurveProfile(empty, path, density, manifold, sun, wavelengths);
  SpectralTirResult result;
  const auto paths = wavelengths.empty() ? std::vector<const PathIntrinsic*>{ &path } : wavelengths;
  int axes[3]{};
  manifold.FreeAxes(axes);
  const auto& field = path.field();
  CausticContinuationParams params;
  const Context2D ctx{ field.table(), field.slots(), field.SlotCount(), field.RefractiveIndex(), sun, manifold, axes[0],
                       axes[1],       params };
  const double incident[3] = { -sun[0], -sun[1], -sun[2] };
  for (size_t i = 1; i < curve.nodes.size() && !CheckStop(stop); ++i) {
    const auto& a = curve.nodes[i - 1];
    const auto& b = curve.nodes[i];
    const double length = b.arclength - a.arclength;
    if (!(length > 0) || !std::isfinite(length) || !ValidateRotation(a.pose) || !ValidateRotation(b.pose)) {
      throw std::invalid_argument("invalid spectral curve edge");
    }
    std::unique_ptr<FiberChart> chart;
    if (curve.kind == PoseCurveKind::kCollapsed2D) {
      chart = std::make_unique<FiberChart>(ctx, a.fiber.has_chart ? a.fiber.chart_param : a.param, stop);
    }
    const double fiber_coordinate = chart ? a.param[chart->fiber_axis] : 0;
    auto node_at = [&](double x, double section) {
      PoseCurveNode node;
      if (chart) {
        const double ta = a.fiber.has_chart ? a.fiber.base_coordinate : chart->Base(a.param);
        const double tb = b.fiber.has_chart ? b.fiber.base_coordinate : chart->Base(b.param);
        const double dt =
            a.fiber.has_chart && b.fiber.has_chart ? tb - ta : caustic_detail::DeltaAxis(tb, ta, chart->domain);
        const double t = ta + x * dt;
        const auto bounds = chart->Bounds(t);
        if (bounds[0] > bounds[1]) {
          return node;
        }
        node = NodeFromEval1D(chart->At(t, std::clamp(section, bounds[0], bounds[1]), nullptr, false), 0);
        node.fiber.has_chart = true;
        node.fiber.base_coordinate = t;
      } else if (curve.kind == PoseCurveKind::kSkyFiber) {
        double relative[9], rotation[9], delta[3];
        so3::MatTMul(a.pose, b.pose, relative);
        so3::Log(relative, delta);
        for (double& d : delta) {
          d *= x;
        }
        so3::Exp(delta, rotation);
        so3::MatMul(a.pose, rotation, node.pose);
        PoseToEulerRad(node.pose, node.param);
      } else {
        const double h = x * x * (3 - 2 * x);
        for (int k = 0; k < 3; ++k) {
          node.param[k] = a.param[k] + h * caustic_detail::DeltaAxis(b.param[k], a.param[k], manifold.axes[k]) +
                          length * x * (1 - x) * ((1 - x) * a.tangent[k] - x * b.tangent[k]);
        }
        EulerPose(node.param[0], node.param[1], node.param[2], node.pose);
      }
      WorldToBody(node.pose, sun, node.u);
      double outgoing[3];
      if (TracePathChain(field.table(), field.slots(), field.SlotCount(), field.RefractiveIndex(), incident, node.pose,
                         outgoing, nullptr, nullptr)) {
        for (int k = 0; k < 3; ++k) {
          node.sky[k] = -outgoing[k];
        }
      }
      node.arclength = a.arclength + x * length;
      return node;
    };
    for (size_t wi = 0; wi < paths.size() && !CheckStop(stop); ++wi) {
      const auto& spectral = *paths[wi];
      const auto& sf = spectral.field();
      const Context2D spectral_ctx{ sf.table(), sf.slots(), sf.SlotCount(), sf.RefractiveIndex(), sun, manifold,
                                    axes[0],    axes[1],    params };
      auto diagnostics = [&](const PoseCurveNode& node, double* disc) {
        if (CheckStop(stop)) {
          std::fill_n(disc, kMaxFaceCount, std::numeric_limits<double>::quiet_NaN());
          return false;
        }
        return TirDiagnostics(spectral_ctx, node.pose, disc);
      };
      auto evaluate = [&](double x, int k, double* d) {
        double values[kMaxFaceCount];
        auto node = node_at(x, fiber_coordinate);
        diagnostics(node, values);
        // Recover a reachable step if the current representative has left its optical domain.
        // Sections are search aids only; SharedFiberTir certifies every collapsed event below.
        if (chart && node.fiber.has_chart && !std::isfinite(values[k])) {
          const auto bounds = chart->Bounds(node.fiber.base_coordinate);
          for (int j = 0; j <= 128 && !std::isfinite(values[k]) && !CheckStop(stop); ++j) {
            const double section = bounds[0] + (bounds[1] - bounds[0]) * j / 128;
            diagnostics(node_at(x, section), values);
          }
        }
        *d = values[k];
        return !CheckStop(stop) && std::isfinite(*d);
      };
      auto emit = [&](double x, int k) {
        double left, right, center;
        if (!evaluate(x, k, &center) || std::abs(center) > 1e-10 || !evaluate(x - 1e-7, k, &left) ||
            !evaluate(x + 1e-7, k, &right) || (left > 0) == (right > 0)) {
          return;
        }
        SpectralTirEvent event;
        event.node = node_at(x, fiber_coordinate);
        event.internal_step_index = k;
        event.face_id = spectral.faces()[static_cast<size_t>(k)];
        event.wavelength_index = wavelengths.empty() ? -1 : static_cast<int>(wi);
        event.refractive_index = spectral.field().RefractiveIndex();
        event.transition_direction =
            left < right ? SpectralTirDirection::kTotalToPartial : SpectralTirDirection::kPartialToTotal;
        const bool duplicate = std::any_of(result.events.begin(), result.events.end(), [&](const auto& previous) {
          return previous.wavelength_index == event.wavelength_index && previous.internal_step_index == k &&
                 std::abs(previous.node.arclength - event.node.arclength) <=
                     128 * std::numeric_limits<double>::epsilon() * std::max(1.0, std::abs(event.node.arclength));
        });
        if (duplicate) {
          return;
        }
        if (chart) {
          Eval1D witness;
          if (!SharedFiberTir(*chart, event.node.fiber.base_coordinate, k, 1e-8, &spectral.corridor(), spectral_ctx,
                              &witness, &spectral)) {
            return;
          }
          const auto fiber = event.node.fiber;
          event.node = NodeFromEval1D(witness, event.node.arclength);
          event.node.fiber = fiber;
          event.attribution = SpectralTirAttribution::kSharedFiber;
        }
        if (!CheckStop(stop) && ValidateUnitVector(event.node.sky)) {
          result.events.push_back(event);
        }
      };
      for (int k = 1; k < field.SlotCount() - 1 && !CheckStop(stop); ++k) {
        // Isolate finite-discriminant subintervals; NaN is unknown, never the negative side of a crossing.
        auto scan = [&](auto&& self, double lo, double hi, double dl, double dh, int depth) -> void {
          double dm;
          evaluate((lo + hi) / 2, k, &dm);
          if (CheckStop(stop) || (!std::isfinite(dl) && !std::isfinite(dm) && !std::isfinite(dh))) {
            return;
          }
          if (!std::isfinite(dl) || !std::isfinite(dm) || !std::isfinite(dh)) {
            if (depth < 12) {
              self(self, lo, (lo + hi) / 2, dl, dm, depth + 1);
              self(self, (lo + hi) / 2, hi, dm, dh, depth + 1);
            }
            return;
          }
          double da[kMaxFaceCount], db[kMaxFaceCount];
          std::fill_n(da, kMaxFaceCount, std::numeric_limits<double>::infinity());
          std::fill_n(db, kMaxFaceCount, std::numeric_limits<double>::infinity());
          da[k] = dl;
          db[k] = dh;
          auto eval = [&](double x, int step, double* d) { return evaluate(lo + x * (hi - lo), step, d); };
          auto found = [&](double x, int step) { emit(lo + x * (hi - lo), step); };
          caustic_detail::DetectStepTirOnsets(field.SlotCount(), da, db, length * (hi - lo),
                                              MarginLip(spectral.field().RefractiveIndex()), 48, eval, found);
        };
        double dl, dh;
        evaluate(0, k, &dl);
        evaluate(1, k, &dh);
        scan(scan, 0, 1, dl, dh, 0);
      }
    }
  }
  result.stop_requested = CheckStop(stop);
  return result;
}

CausticTraceResult TraceCausticLocus(const FaceNormalTable& table, const int* slots, int slot_count,
                                     double refractive_index, const double sun_dir[3], const PoseManifold& manifold,
                                     Corridor* corridor, const CausticContinuationParams& params,
                                     const DiscoveryStop* stop, const AxisPoseDensity* density) {
  CausticTraceResult result;
  result.coverage.seed_grid_n = params.seed_grid_n;
  if (!ValidateParams(params) || !manifold.IsValid() || manifold.Dimension() != 2 || slots == nullptr ||
      slot_count < 1 || slot_count > kMaxFaceCount || !std::isfinite(refractive_index) || refractive_index <= 0.0 ||
      !ValidateUnitVector(sun_dir)) {
    return result;
  }

  int free_axes[3]{};
  manifold.FreeAxes(free_axes);
  const int ax0 = free_axes[0];
  const int ax1 = free_axes[1];
  const Context2D ctx{ table, slots, slot_count, refractive_index, sun_dir, manifold, ax0, ax1, params };
  const PoseAxis& pax0 = manifold.axes[ax0];
  const PoseAxis& pax1 = manifold.axes[ax1];
  const int n = params.seed_grid_n;
  const double step0 = pax0.periodic ? pax0.Span() / static_cast<double>(n) : pax0.Span() / static_cast<double>(n - 1);
  const double step1 = pax1.periodic ? pax1.Span() / static_cast<double>(n) : pax1.Span() / static_cast<double>(n - 1);
  const double cell_diag = std::hypot(step0, step1);

  // Stage 1: Coarse Jet<2> pre-scan.
  if (CheckStop(stop)) {
    result.stop_requested = true;
    result.coverage.budget_truncated = true;
    return result;
  }
  std::vector<Eval2DJet1> grid(static_cast<size_t>(n * n));
  int valid_count = 0;
  bool any_full_generator_rank = false;
  bool any_rank2 = false;
  bool any_rank1 = false;
  int best_valid_i = -1;
  int best_valid_j = -1;
  double best_valid_margin = -1.0;

  for (int i = 0; i < n; i++) {
    if (CheckStop(stop)) {
      result.stop_requested = true;
      result.coverage.budget_truncated = true;
      return result;
    }
    const double q0 = GridCoord(i, n, pax0);
    for (int j = 0; j < n; j++) {
      const double q[2] = { q0, GridCoord(j, n, pax1) };
      Eval2DJet1& cell = grid[static_cast<size_t>(i * n + j)];
      cell = Evaluate2DJet1(ctx, q);
      if (!cell.valid) {
        continue;
      }
      valid_count++;
      if (cell.margin.min_effective_margin > best_valid_margin) {
        best_valid_margin = cell.margin.min_effective_margin;
        best_valid_i = i;
        best_valid_j = j;
      }
      const bool full_gen = cell.generator_cross >= params.pole_tol;
      any_full_generator_rank = any_full_generator_rank || full_gen;
      if (cell.sigma1 > NumericalZeroSigmaFloor(cell.margin.min_effective_margin)) {
        any_rank1 = true;
        if (full_gen && cell.sigma2 > params.rank_tol * cell.sigma1) {
          any_rank2 = true;
        }
      }
    }
  }

  if (valid_count == 0) {
    result.generic_rank = -1;
    return result;
  }

  auto build_rank0_curve = [&](bool add_pole_event) {
    const Eval2DJet1& rep = grid[static_cast<size_t>(best_valid_i * n + best_valid_j)];
    PoseCurve curve;
    curve.kind = PoseCurveKind::kCollapsed2D;
    curve.coverage.seed_grid_n = n;
    PoseCurveNode node;
    so3::Copy3(rep.param, node.param);
    so3::Copy3(rep.sky, node.sky);
    std::copy_n(rep.pose, 9, node.pose);
    WorldToBody(node.pose, sun_dir, node.u);
    node.sigma1 = rep.sigma1;
    node.sigma2 = rep.sigma2;
    curve.nodes.push_back(node);
    CurveSegment seg;
    seg.kind = CurveSegmentKind::kPointImage;
    seg.corridor_open = EvaluateCorridorOpen(corridor, node.pose, sun_dir, refractive_index);
    curve.segments.push_back(seg);
    if (add_pole_event) {
      CurveEvent ev;
      CopyNodeToEvent(node, CurveEventKind::kDomainBoundary, PoseManifold::kAxisZenith, &ev);
      curve.events.push_back(ev);
    }
    return curve;
  };

  auto append_collapsed_curves = [&](CausticTraceResult& sub, bool add_pole_event, bool recompute_2d_svd) {
    result.stop_requested = result.stop_requested || sub.stop_requested;
    result.coverage.budget_truncated = result.coverage.budget_truncated || sub.coverage.budget_truncated;
    result.coverage.unresolved_singularities += sub.coverage.unresolved_singularities;
    for (PoseCurve& c : sub.curves) {
      if (static_cast<int>(result.curves.size()) >= params.max_curves) {
        result.coverage.budget_truncated = true;
        break;
      }
      c.kind = PoseCurveKind::kCollapsed2D;
      c.coverage.seed_grid_n = n;
      if (recompute_2d_svd) {
        for (PoseCurveNode& nd : c.nodes) {
          const double q_nd[2] = { nd.param[ax0], nd.param[ax1] };
          // Evaluate 2D Jacobian SVD without re-applying the continuation margin threshold: 1D
          // bisected optical endpoints sit within ~1 ULP of kSnellEventTolerance, where FMA
          // contraction differences between Jet<1> and Jet<2> can flip the margin verdict by ~1e-16.
          const Eval2DJet1 e2 = Evaluate2DJet1(ctx, q_nd, /*require_margin=*/false);
          if (e2.valid) {
            nd.sigma1 = e2.sigma1;
            nd.sigma2 = e2.sigma2;
          }
        }
      }
      if (add_pole_event && !c.nodes.empty()) {
        CurveEvent pole_ev;
        CopyNodeToEvent(c.nodes.front(), CurveEventKind::kDomainBoundary, PoseManifold::kAxisZenith, &pole_ev);
        c.events.insert(c.events.begin(), pole_ev);
      }
      result.coverage.closed = result.coverage.closed || c.coverage.closed;
      result.coverage.budget_truncated = result.coverage.budget_truncated || c.coverage.budget_truncated;
      result.curves.push_back(std::move(c));
    }
  };

  if (!any_full_generator_rank) {
    result.generic_rank = any_rank1 ? 1 : 0;
    if (!any_rank1) {
      result.curves.push_back(build_rank0_curve(true));
      return result;
    }
    const auto& rep = grid[static_cast<size_t>(best_valid_i * n + best_valid_j)];
    auto collapsed = TraceRank1Fibration(ctx, rep.param, corridor, stop, density);
    append_collapsed_curves(collapsed, /*add_pole_event=*/true, /*recompute_2d_svd=*/true);
    return result;
  }

  if (!any_rank2) {
    if (!any_rank1) {
      result.generic_rank = 0;
      result.curves.push_back(build_rank0_curve(false));
      return result;
    }
    result.generic_rank = 1;
    const auto& rep = grid[static_cast<size_t>(best_valid_i * n + best_valid_j)];
    auto collapsed = TraceRank1Fibration(ctx, rep.param, corridor, stop, density);
    append_collapsed_curves(collapsed, false, true);
    return result;
  }

  result.generic_rank = 2;

  // Stage 2: Harvest J_reg = 0 seeds from sign-change edges, optical cliffs, and near-zero minima.
  std::vector<Seed2D> seeds;
  int failed_seeds = 0;

  auto try_add_seed = [&](const double q_guess[2], double drift_cap) {
    const ProjectResult pr = ProjectOntoCaustic(ctx, q_guess, drift_cap);
    if (pr.outcome == ProjectOutcome::kConverged) {
      if (pr.eval.grad_reg_norm >= params.grad_tol) {
        Seed2D s;
        s.q[0] = WrapAxis(pr.q[0], pax0);
        s.q[1] = WrapAxis(pr.q[1], pax1);
        s.eval = pr.eval;
        s.priority = std::min(pr.eval.margin.min_effective_margin, 0.1) * std::min(pr.eval.grad_norm, 10.0);
        seeds.push_back(s);
      } else {
        result.coverage.unresolved_singularities++;
        failed_seeds++;
      }
    } else if (pr.outcome == ProjectOutcome::kSingularity) {
      result.coverage.unresolved_singularities++;
      failed_seeds++;
    } else if (pr.outcome == ProjectOutcome::kDiverged) {
      failed_seeds++;
    }
  };

  auto bisect_edge_sign_change = [&](const double qa_in[2], double ja, const double qb_in[2]) {
    double qa[2] = { qa_in[0], qa_in[1] };
    double qb[2] = { qb_in[0], qb_in[1] };
    double fa = ja;
    const double bracket_tol = std::min(1e-12, 0.1 * params.residual_tol);
    for (int it = 0; it < params.bisection_iters; it++) {
      if (std::hypot(qb[0] - qa[0], qb[1] - qa[1]) <= bracket_tol) {
        break;
      }
      const double qm[2] = { 0.5 * (qa[0] + qb[0]), 0.5 * (qa[1] + qb[1]) };
      const Eval2DJet1 em = Evaluate2DJet1(ctx, qm);
      if (!em.valid) {
        return;
      }
      if ((fa <= 0.0) == (em.j_val <= 0.0)) {
        qa[0] = qm[0];
        qa[1] = qm[1];
        fa = em.j_val;
      } else {
        qb[0] = qm[0];
        qb[1] = qm[1];
      }
    }
    const double q_mid[2] = { 0.5 * (qa[0] + qb[0]), 0.5 * (qa[1] + qb[1]) };
    try_add_seed(q_mid, 0.5 * cell_diag);
  };

  auto probe_cliff_edge = [&](const double q_valid[2], const Eval2DJet1& ev_valid, const double q_invalid[2]) {
    double qv[2] = { q_valid[0], q_valid[1] };
    double qi[2] = { q_invalid[0], q_invalid[1] };
    Eval2DJet1 e_cliff = ev_valid;
    for (int it = 0; it < 28; it++) {
      const double qm[2] = { 0.5 * (qv[0] + qi[0]), 0.5 * (qv[1] + qi[1]) };
      const Eval2DJet1 em = Evaluate2DJet1(ctx, qm);
      if (em.valid) {
        qv[0] = qm[0];
        qv[1] = qm[1];
        e_cliff = em;
      } else {
        qi[0] = qm[0];
        qi[1] = qm[1];
      }
    }
    if (ev_valid.j_val * e_cliff.j_val <= 0.0) {
      bisect_edge_sign_change(q_valid, ev_valid.j_val, qv);
    } else if (std::fabs(e_cliff.j_val) < std::fabs(ev_valid.j_val) &&
               std::fabs(e_cliff.j_val) < 0.05 * e_cliff.sigma1 * e_cliff.sigma1) {
      try_add_seed(qv, 0.5 * cell_diag);
    }
  };

  auto process_edge_evals = [&](const double qa[2], const Eval2DJet1& a, const double qb[2], const Eval2DJet1& b) {
    const size_t before = seeds.size();
    if (a.valid && b.valid) {
      if (a.j_val * b.j_val <= 0.0) {
        bisect_edge_sign_change(qa, a.j_val, qb);
      }
    } else if (a.valid && !b.valid) {
      probe_cliff_edge(qa, a, qb);
    } else if (!a.valid && b.valid) {
      probe_cliff_edge(qb, b, qa);
    }
    return seeds.size() > before;
  };

  const int edges0 = pax0.periodic ? n : (n - 1);
  const int edges1 = pax1.periodic ? n : (n - 1);
  std::vector<bool> cell_seeded(static_cast<size_t>(n * n), false);
  for (int i = 0; i < n; i++) {
    if (CheckStop(stop)) {
      result.stop_requested = true;
      result.coverage.budget_truncated = true;
      return result;
    }
    for (int j = 0; j < n; j++) {
      const double qa[2] = { GridCoord(i, n, pax0), GridCoord(j, n, pax1) };
      const Eval2DJet1& a = grid[static_cast<size_t>(i * n + j)];
      if (i < edges0) {
        const double qb[2] = { qa[0] + step0, qa[1] };
        if (process_edge_evals(qa, a, qb, grid[static_cast<size_t>(((i + 1) % n) * n + j)])) {
          cell_seeded[static_cast<size_t>(i * n + j)] = true;
          if (j > 0 || pax1.periodic) {
            cell_seeded[static_cast<size_t>(i * n + ((j + n - 1) % n))] = true;
          }
        }
      }
      if (j < edges1) {
        const double qb[2] = { qa[0], qa[1] + step1 };
        if (process_edge_evals(qa, a, qb, grid[static_cast<size_t>(i * n + ((j + 1) % n))])) {
          cell_seeded[static_cast<size_t>(i * n + j)] = true;
          if (i > 0 || pax0.periodic) {
            cell_seeded[static_cast<size_t>(((i + n - 1) % n) * n + j)] = true;
          }
        }
      }
    }
  }

  auto refine_mixed_cell = [&](auto& self, double q0, double q1, double d0, double d1, const Eval2DJet1& c00,
                               const Eval2DJet1& c10, const Eval2DJet1& c01, const Eval2DJet1& c11, int depth) -> void {
    const double h0 = 0.5 * d0;
    const double h1 = 0.5 * d1;
    Eval2DJet1 v[3][3];
    v[0][0] = c00;
    v[2][0] = c10;
    v[0][2] = c01;
    v[2][2] = c11;
    for (int a = 0; a < 3; a++) {
      for (int b = 0; b < 3; b++) {
        if ((a == 0 || a == 2) && (b == 0 || b == 2)) {
          continue;
        }
        const double qm[2] = { q0 + static_cast<double>(a) * h0, q1 + static_cast<double>(b) * h1 };
        v[a][b] = Evaluate2DJet1(ctx, qm);
      }
    }
    bool found = false;
    for (int a = 0; a < 3; a++) {
      for (int b = 0; b < 3; b++) {
        const double qa[2] = { q0 + static_cast<double>(a) * h0, q1 + static_cast<double>(b) * h1 };
        if (a < 2) {
          const double qb[2] = { qa[0] + h0, qa[1] };
          found = process_edge_evals(qa, v[a][b], qb, v[a + 1][b]) || found;
        }
        if (b < 2) {
          const double qb[2] = { qa[0], qa[1] + h1 };
          found = process_edge_evals(qa, v[a][b], qb, v[a][b + 1]) || found;
        }
      }
    }
    if (found || depth + 1 >= 2) {
      return;
    }
    for (int a = 0; a < 2; a++) {
      for (int b = 0; b < 2; b++) {
        const int vc = v[a][b].valid + v[a + 1][b].valid + v[a][b + 1].valid + v[a + 1][b + 1].valid;
        if (vc > 0 && vc < 4) {
          self(self, q0 + static_cast<double>(a) * h0, q1 + static_cast<double>(b) * h1, h0, h1, v[a][b], v[a + 1][b],
               v[a][b + 1], v[a + 1][b + 1], depth + 1);
        }
      }
    }
  };

  for (int i = 0; i < edges0; i++) {
    if (CheckStop(stop)) {
      result.stop_requested = true;
      result.coverage.budget_truncated = true;
      return result;
    }
    const int i1 = (i + 1) % n;
    const double q0 = GridCoord(i, n, pax0);
    for (int j = 0; j < edges1; j++) {
      if (cell_seeded[static_cast<size_t>(i * n + j)]) {
        continue;
      }
      const int j1 = (j + 1) % n;
      const Eval2DJet1& c00 = grid[static_cast<size_t>(i * n + j)];
      const Eval2DJet1& c10 = grid[static_cast<size_t>(i1 * n + j)];
      const Eval2DJet1& c01 = grid[static_cast<size_t>(i * n + j1)];
      const Eval2DJet1& c11 = grid[static_cast<size_t>(i1 * n + j1)];
      const int vc = c00.valid + c10.valid + c01.valid + c11.valid;
      if (vc > 0 && vc < 4) {
        refine_mixed_cell(refine_mixed_cell, q0, GridCoord(j, n, pax1), step0, step1, c00, c10, c01, c11, 0);
      }
    }
  }

  for (int i = 0; i < n; i++) {
    for (int j = 0; j < n; j++) {
      const Eval2DJet1& c = grid[static_cast<size_t>(i * n + j)];
      if (!c.valid || c.sigma1 <= NumericalZeroSigmaFloor(c.margin.min_effective_margin) ||
          c.sigma2 >= 0.15 * c.sigma1) {
        continue;
      }
      const double abs_j = std::fabs(c.j_val);
      bool is_min = true;
      const int di[4] = { -1, 1, 0, 0 };
      const int dj[4] = { 0, 0, -1, 1 };
      for (int dir = 0; dir < 4; dir++) {
        int ni = i + di[dir];
        int nj = j + dj[dir];
        if ((ni < 0 || ni >= n) && !pax0.periodic) {
          continue;
        }
        if ((nj < 0 || nj >= n) && !pax1.periodic) {
          continue;
        }
        ni = (ni + n) % n;
        nj = (nj + n) % n;
        const Eval2DJet1& nb = grid[static_cast<size_t>(ni * n + nj)];
        if (nb.valid && std::fabs(nb.j_val) < abs_j) {
          is_min = false;
          break;
        }
      }
      if (is_min) {
        const double q[2] = { GridCoord(i, n, pax0), GridCoord(j, n, pax1) };
        try_add_seed(q, 0.75 * cell_diag);
      }
    }
  }

  std::sort(seeds.begin(), seeds.end(), [](const Seed2D& a, const Seed2D& b) { return a.priority > b.priority; });
  result.coverage.failed_seeds = failed_seeds;

  std::vector<caustic_detail::RegularStops2D> stalls;
  // Stage 3: Bidirectional predictor-corrector continuation from each uncovered seed.
  for (const Seed2D& seed : seeds) {
    if (CheckStop(stop)) {
      result.stop_requested = true;
      result.coverage.budget_truncated = true;
      break;
    }
    if (IsSeedCoveredByCurves(ctx, seed, result.curves)) {
      continue;
    }
    const HalfBranch2D forward = TraceHalfBranch2D(ctx, seed.q, seed.eval, +1, true, corridor, stop);
    HalfBranch2D backward;
    if (!forward.closed && !forward.stop_requested) {
      backward = TraceHalfBranch2D(ctx, seed.q, seed.eval, -1, false, corridor, stop);
    }

    PoseCurve curve = StitchCausticCurve(ctx, forward, backward, n);
    result.stop_requested = result.stop_requested || forward.stop_requested || backward.stop_requested;
    // Only an additional interior curve can exhaust the publication budget.
    if (!curve.nodes.empty() && static_cast<int>(result.curves.size()) >= params.max_curves) {
      result.coverage.budget_truncated = true;
      break;
    }
    result.coverage.closed = result.coverage.closed || curve.coverage.closed;
    result.coverage.unresolved_singularities += curve.coverage.unresolved_singularities;
    if (!curve.nodes.empty()) {
      stalls.push_back(caustic_detail::StopsForHalves(forward, backward));
      result.curves.push_back(std::move(curve));
    }
  }
  caustic_detail::PairCausticJunctions(ctx, &result, corridor, stop, stalls);
  for (auto& curve : result.curves) {
    if (!CheckStop(stop)) {
      caustic_detail::RefineCausticCurve(ctx, corridor, stop, &curve, density);
    }
  }
  result.stop_requested = result.stop_requested || CheckStop(stop);
  result.coverage.budget_truncated = result.coverage.budget_truncated || result.stop_requested;
  return result;
}

}  // namespace lumice::analytic
