#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "analytic/caustic_internal.hpp"
#include "analytic/so3.hpp"

namespace lumice::analytic {
namespace caustic_detail {

double SelectConnectedFiberSection(double previous, double lo, double hi, const PoseAxis& axis) {
  const double mid = 0.5 * (lo + hi);
  // Use the midpoint until the component exceeds a semicircle. Then continuously widen
  // a central window: projection leaves a full circle's previous representative unchanged,
  // without choosing angular lifts at the reference's antipode. Projection is idempotent.
  const double allowance = axis.periodic ? std::min(0.5 * (hi - lo), std::max(0.0, hi - lo - 0.5 * axis.Span())) : 0.0;
  return std::clamp(previous, mid - allowance, mid + allowance);
}

}  // namespace caustic_detail
namespace {

using caustic_detail::AppendEventsWithinArclength;
using caustic_detail::BisectOpticalBoundary1D;
using caustic_detail::CheckStop;
using caustic_detail::Context2D;
using caustic_detail::CopyNodeToEvent;
using caustic_detail::DeltaAxis;
using caustic_detail::DetectStationaryPoint1D;
using caustic_detail::DetectStepTirOnsets;
using caustic_detail::Eval1D;
using caustic_detail::Eval2DJet1;
using caustic_detail::Evaluate1DAlongTangent;
using caustic_detail::Evaluate1DAtPose;
using caustic_detail::Evaluate2DJet1;
using caustic_detail::EvaluateCorridorOpen;
using caustic_detail::FindInteriorOpticalTransition1D;
using caustic_detail::FindStepCorridorCrossings;
using caustic_detail::GoldenSectionProbe;
using caustic_detail::GridCoord;
using caustic_detail::HalfBranch2D;
using caustic_detail::IsSeedCoveredByCurves;
using caustic_detail::MakeFamily1DParams;
using caustic_detail::MarginLip;
using caustic_detail::NodeFromEval1D;
using caustic_detail::NumericalZeroSigmaFloor;
using caustic_detail::ProbeStatus;
using caustic_detail::ProjectOntoCaustic;
using caustic_detail::ProjectOutcome;
using caustic_detail::ProjectResult;
using caustic_detail::Seed2D;
using caustic_detail::StitchCausticCurve;
using caustic_detail::StitchHalfBranches;
using caustic_detail::Trace1DWithEvaluator;
using caustic_detail::TraceHalfBranch2D;
using caustic_detail::WrapAxis;

bool IsSkyCoveredByCurves(const double sky[3], const std::vector<PoseCurve>& curves, double tol_rad) {
  for (const PoseCurve& c : curves) {
    const size_t n = c.nodes.size();
    if (n == 0) {
      continue;
    }
    if (n == 1) {
      if (so3::AngleBetween(sky, c.nodes[0].sky) <= tol_rad) {
        return true;
      }
      continue;
    }
    for (size_t i = 0; i + 1 < n; i++) {
      const double* a = c.nodes[i].sky;
      const double* b = c.nodes[i + 1].sky;
      const double ab[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
      const double ap[3] = { sky[0] - a[0], sky[1] - a[1], sky[2] - a[2] };
      const double ab2 = so3::Dot3(ab, ab);
      const double t = (ab2 > 0.0) ? std::clamp(so3::Dot3(ap, ab) / ab2, 0.0, 1.0) : 0.0;
      double closest[3] = { a[0] + t * ab[0], a[1] + t * ab[1], a[2] + t * ab[2] };
      const double cn = so3::Norm3(closest);
      if (cn > 0.0) {
        for (double& v : closest) {
          v /= cn;
        }
        if (so3::AngleBetween(sky, closest) <= tol_rad) {
          return true;
        }
      }
    }
  }
  return false;
}

bool IsVaryCoordCoveredByCurves(double t_val, int vary_ax, const PoseAxis& vax, const std::vector<PoseCurve>& curves,
                                bool open_only = false) {
  const double t_wrap = WrapAxis(t_val, vax);
  for (const PoseCurve& c : curves) {
    if (!open_only && c.coverage.closed && vax.periodic) {
      return true;
    }
    const size_t n = c.nodes.size();
    if (n == 1 && (!open_only || (!c.segments.empty() && c.segments.front().corridor_open)) &&
        std::fabs(DeltaAxis(t_wrap, c.nodes[0].param[vary_ax], vax)) <= 1e-6) {
      return true;
    }
    for (size_t i = 0; i + 1 < n; i++) {
      if (open_only && std::none_of(c.segments.begin(), c.segments.end(), [&](const CurveSegment& s) {
            return s.corridor_open && static_cast<int>(i) >= s.start_idx && static_cast<int>(i + 1) <= s.end_idx;
          })) {
        continue;
      }
      const double ta = c.nodes[i].param[vary_ax];
      const double seg = DeltaAxis(c.nodes[i + 1].param[vary_ax], ta, vax);
      const double off = DeltaAxis(t_wrap, ta, vax);
      if ((seg >= 0.0) ? (off >= -1e-9 && off <= seg + 1e-9) : (off <= 1e-9 && off >= seg - 1e-9)) {
        return true;
      }
    }
  }
  return false;
}

// Traces continuous pose curves for an axis-aligned rank-1 collapsed 2D family (sky depends on
// `vary_ax`, invariant along `fiber_ax`), sliding `fiber_ax` continuously inside the locally
// connected feasible component without jumping across infeasible fiber gaps.
CausticTraceResult TraceContinuousRank1AxisAligned(const Context2D& ctx, int vary_ax, int fiber_ax,
                                                   const std::vector<Eval2DJet1>& grid, int grid_n, Corridor* corridor,
                                                   const DiscoveryStop* stop) {
  CausticTraceResult out;
  out.generic_rank = 1;
  out.coverage.seed_grid_n = grid_n;

  const CausticContinuationParams& params = ctx.params;
  const PoseAxis& vax = ctx.manifold.axes[vary_ax];
  const PoseAxis& fax = ctx.manifold.axes[fiber_ax];
  const bool track_corridor = (corridor != nullptr);
  const double margin_lip = MarginLip(ctx.refractive_index);
  const double v_span = vax.Span();
  const double f_span = fax.Span();
  constexpr int kFiberBrackets = 64;
  constexpr int kMaxPlanRefinements = 12;
  constexpr double kMaxFiberStep = 0.12;
  const double rank1_stationary_tol = MakeFamily1DParams(params).stationary_tol;

  auto eval_at = [&](double t_vary, double f_val, bool eval_corridor) {
    double param[3] = { ctx.manifold.axes[0].value, ctx.manifold.axes[1].value, ctx.manifold.axes[2].value };
    param[vary_ax] = WrapAxis(t_vary, vax);
    param[fiber_ax] = WrapAxis(f_val, fax);
    return Evaluate1DAtPose(ctx.table, ctx.slots, ctx.slot_count, ctx.refractive_index, ctx.sun_dir, param, vary_ax,
                            corridor, eval_corridor);
  };

  struct FiberGuide {
    double ta, tb, fa, fb, da, db;
  };
  std::vector<FiberGuide> guides;
  auto guide_target = [&](double t_next, double previous) {
    for (const FiberGuide& g : guides) {
      const double t = vax.periodic ? 0.5 * (g.ta + g.tb) + DeltaAxis(t_next, 0.5 * (g.ta + g.tb), vax) : t_next;
      if (t < g.ta || t > g.tb) {
        continue;
      }
      const double dt = g.tb - g.ta;
      const double u = (t - g.ta) / dt;
      const double target = (2 * u * u * u - 3 * u * u + 1) * g.fa + (u * u * u - 2 * u * u + u) * dt * g.da +
                            (-2 * u * u * u + 3 * u * u) * g.fb + (u * u * u - u * u) * dt * g.db;
      return fax.periodic ? previous + DeltaAxis(target, previous, fax) : target;
    }
    return previous;
  };

  auto project_section = [&](double value, double lo, double hi) {
    if (fax.periodic && (value < lo || value > hi)) {
      const double equivalent = value + std::ceil((lo - value) / f_span) * f_span;
      if (equivalent <= hi) {
        value = equivalent;
      }
    }
    return std::clamp(value, lo, hi);
  };
  struct FiberSection {
    double lo, hi, center;
    bool open;
  };
  // A non-null sections requests enumeration of every OPEN component, even when
  // the tracked anchor is open. With no guides, discovery selects a central window;
  // guided retrace follows the field with clearance inside the connected component.
  auto find_local_fiber = [&](double t_curr, double f_curr, double t_next, double* f_next_out, Eval1D* e_next_out,
                              int* fail_idx_out, std::vector<FiberSection>* sections = nullptr) -> bool {
    Eval1D anchor = eval_at(t_next, f_curr, false);
    *fail_idx_out = anchor.margin.failing_index;
    double f_anchor = f_curr;
    if (!anchor.valid) {
      // Recover a moving component, not a representative on a discrete probe grid. The step
      // controller retries at smaller dt if the old section no longer reaches this component.
      const double radius = std::min(0.2 * f_span, std::max(0.03, 3.0 * std::fabs(t_next - t_curr)));
      const double lo = fax.periodic ? f_curr - radius : std::max(fax.min_val, f_curr - radius);
      const double hi = fax.periodic ? f_curr + radius : std::min(fax.max_val, f_curr + radius);
      auto probe = [&](double fx, double* score) {
        if (CheckStop(stop)) {
          return ProbeStatus::kAbort;
        }
        *score = eval_at(t_next, fx, false).margin.min_effective_margin;
        return ProbeStatus::kValue;
      };
      GoldenSectionProbe(lo, hi, true, params.bisection_iters, probe, &f_anchor);
      anchor = eval_at(t_next, f_anchor, false);
      if (!anchor.valid || !eval_at(0.5 * (t_curr + t_next), 0.5 * (f_curr + f_anchor), false).valid) {
        return false;
      }
    }

    // Bracket the connected optical component in an unwrapped fiber coordinate, then bisect
    // its walls. Bracketing resolution never quantizes the selected representative.
    const double df = f_span / kFiberBrackets;
    auto wall = [&](int side, double base, Eval1D inside_eval, double limit, bool open) {
      double inside = base;
      while (side * (limit - inside) > 1e-12 && !CheckStop(stop)) {
        const double outside = inside + side * std::min(df, std::fabs(limit - inside));
        const Eval1D e = eval_at(t_next, outside, open);
        auto fiber_eval = [&](double u, bool corr) { return eval_at(t_next, inside + u * (outside - inside), corr); };
        if (open) {
          auto eval_corr = [&](double u, bool /*need_margin*/, bool* is_open, double* margin) {
            const Eval1D em = fiber_eval(u, true);
            *is_open = em.valid && em.corridor_open;
            *margin = em.valid ? em.corridor_margin : -1e100;
            return !CheckStop(stop);
          };
          double cuts[2]{};
          if (FindStepCorridorCrossings(true, inside_eval.corridor_margin, e.valid && e.corridor_open,
                                        e.corridor_margin, std::fabs(outside - inside), params.bisection_iters,
                                        eval_corr, cuts) > 0) {
            double outer = inside + cuts[0] * (outside - inside);
            double inner = inside;
            for (int it = 0; it < params.bisection_iters && !CheckStop(stop); ++it) {
              const double mid = 0.5 * (inner + outer);
              const auto em = eval_at(t_next, mid, true);
              (em.valid && em.corridor_open ? inner : outer) = mid;
            }
            return inner;
          }
        } else {
          double u_invalid = 1.0;
          const bool gap = FindInteriorOpticalTransition1D(fiber_eval, 0.0, inside_eval.margin.min_effective_margin,
                                                           1.0, e.margin.min_effective_margin, margin_lip * df,
                                                           /*seek_valid=*/false, &u_invalid);
          if (!e.valid || gap) {
            double u_wall = 0.0;
            int fail = -1;
            BisectOpticalBoundary1D(fiber_eval, 0.0, gap ? u_invalid : 1.0, params.bisection_iters, &u_wall, &fail);
            return inside + u_wall * (outside - inside);
          }
        }
        inside = outside;
        inside_eval = e;
      }
      return inside;
    };
    const double lo = wall(-1, f_anchor, anchor, fax.periodic ? f_anchor - f_span : fax.min_val, false);
    const double hi = wall(+1, f_anchor, anchor, fax.periodic ? f_anchor + f_span : fax.max_val, false);
    if (CheckStop(stop)) {
      return false;
    }
    const bool full_circle = fax.periodic && hi - lo >= 2.0 * f_span - 1e-9;
    // A closed corridor does not select a new fiber representative. Keep the limiting
    // section, projected only if an optical wall moves through it; an overlap extremum
    // is merely a discovery candidate until it actually locates an open component.
    double selected =
        track_corridor ? std::clamp(f_curr, lo, hi) : caustic_detail::SelectConnectedFiberSection(f_curr, lo, hi, fax);
    // Retrace-only targets are preferences, never exemptions from the component law below.
    selected = project_section(guide_target(t_next, selected), lo, hi);
    std::vector<double> candidates;
    if (track_corridor) {
      double open_f = t_curr == t_next ? selected : f_anchor;
      Eval1D open_anchor = eval_at(t_next, open_f, true);
      if (!open_anchor.corridor_open) {
        open_f = selected;
        open_anchor = eval_at(t_next, open_f, true);
      }
      if (open_anchor.valid && open_anchor.corridor_open) {
        candidates.push_back(open_f);
      }
      if (!open_anchor.corridor_open || sections != nullptr) {
        // Search for an open component, without publishing an arbitrary closed peak.
        auto probe = [&](double fx, double* score) {
          if (CheckStop(stop)) {
            return ProbeStatus::kAbort;
          }
          const Eval1D e = eval_at(t_next, fx, true);
          *score = e.valid ? e.corridor_margin : -1e100;
          return ProbeStatus::kValue;
        };
        // Overlap is multi-modal (for example, six roll components of a basal path).
        // Refine each bracketed local peak and prefer the nearest actual OPEN component;
        // a sample/peak is a discovery anchor, never the published representative.
        const double peak_lo = full_circle ? selected - 0.5 * f_span : lo;
        const double peak_hi = full_circle ? selected + 0.5 * f_span : hi;
        double best_distance = candidates.empty() ? std::numeric_limits<double>::infinity() : 0.0;
        std::vector<double> scores(kFiberBrackets + 1);
        for (int i = 0; i <= kFiberBrackets && !CheckStop(stop); ++i) {
          const double f = peak_lo + (peak_hi - peak_lo) * i / kFiberBrackets;
          const auto e = eval_at(t_next, f, true);
          scores[static_cast<size_t>(i)] = e.valid ? e.corridor_margin : -1e100;
          if (e.valid && e.corridor_open) {
            if (sections != nullptr) {
              candidates.push_back(f);
            }
            if (std::fabs(f - selected) < best_distance) {
              open_f = f;
              best_distance = std::fabs(f - selected);
            }
          }
        }
        for (int i = 0; i <= kFiberBrackets && !CheckStop(stop); ++i) {
          if ((i > 0 && scores[static_cast<size_t>(i)] < scores[static_cast<size_t>(i - 1)]) ||
              (i < kFiberBrackets && scores[static_cast<size_t>(i)] < scores[static_cast<size_t>(i + 1)])) {
            continue;
          }
          double f = selected;
          GoldenSectionProbe(peak_lo + (peak_hi - peak_lo) * std::max(0, i - 1) / kFiberBrackets,
                             peak_lo + (peak_hi - peak_lo) * std::min(kFiberBrackets, i + 1) / kFiberBrackets, true,
                             params.bisection_iters, probe, &f);
          const auto e = eval_at(t_next, f, true);
          if (e.valid && e.corridor_open) {
            if (sections != nullptr) {
              candidates.push_back(f);
            }
            if (std::fabs(f - selected) < best_distance) {
              open_f = f;
              best_distance = std::fabs(f - selected);
            }
          }
        }
        open_anchor = eval_at(t_next, open_f, true);
      }
      if (open_anchor.valid && open_anchor.corridor_open) {
        const double open_lo = wall(-1, open_f, open_anchor, full_circle ? open_f - f_span : lo, true);
        const double open_hi = wall(+1, open_f, open_anchor, full_circle ? open_f + f_span : hi, true);
        if (guides.empty()) {
          selected = caustic_detail::SelectConnectedFiberSection(selected, open_lo, open_hi, fax);
        } else {
          const double width = open_hi - open_lo;
          const double mid = 0.5 * (open_lo + open_hi);
          const double value = fax.periodic ? mid + DeltaAxis(selected, mid, fax) : selected;
          // C1 soft wall: preserve the guide in the interior, then approach (never
          // ride) the wall. Clearance vanishes continuously for a whole roll circle.
          const double inset = 0.25 * width * (fax.periodic ? std::max(0.0, 1.0 - width / f_span) : 1.0);
          const double inner = 0.5 * width - inset;
          const double distance = std::fabs(value - mid);
          selected = inset > 0.0 && distance > inner ?
                         mid + std::copysign(0.5 * width - inset * inset / (inset + distance - inner), value - mid) :
                         project_section(value, open_lo, open_hi);
        }
      }
    }
    if (sections != nullptr) {
      sections->clear();
      for (double fx : candidates) {
        if (std::any_of(sections->begin(), sections->end(), [&](const FiberSection& section) {
              const double f = fax.periodic ? section.center + DeltaAxis(fx, section.center, fax) : fx;
              return f >= section.lo && f <= section.hi;
            })) {
          continue;
        }
        const auto e = eval_at(t_next, fx, true);
        const double a = wall(-1, fx, e, full_circle ? fx - f_span : lo, true);
        const double b = wall(+1, fx, e, full_circle ? fx + f_span : hi, true);
        if (fax.periodic && b - a >= 2 * f_span - 1e-9) {
          sections->assign(
              1, { -std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), selected, true });
          break;
        }
        sections->push_back({ a, b, 0.5 * (a + b), true });
      }
      if (sections->empty()) {
        sections->push_back({ full_circle ? -std::numeric_limits<double>::infinity() : lo,
                              full_circle ? std::numeric_limits<double>::infinity() : hi, selected, false });
      }
    }
    const Eval1D chosen = eval_at(t_next, selected, track_corridor);
    if (!chosen.valid || CheckStop(stop)) {
      return false;
    }
    *f_next_out = selected;
    *e_next_out = chosen;
    return true;
  };

  auto make_node = [&](const Eval1D& e, double dt_signed, double df_signed, double arclen) {
    PoseCurveNode nd = NodeFromEval1D(e, arclen);
    const double ds = std::hypot(dt_signed, df_signed);
    nd.tangent[0] = nd.tangent[1] = nd.tangent[2] = 0.0;
    nd.sigma1 = e.sky_speed;
    nd.sigma2 = 0.0;
    if (ds > 0.0) {
      nd.tangent[vary_ax] = dt_signed / ds;
      nd.tangent[fiber_ax] = df_signed / ds;
      nd.sky_speed = std::fabs(dt_signed / ds) * e.sky_speed;
    } else {
      nd.tangent[vary_ax] = (dt_signed < 0.0) ? -1.0 : 1.0;
    }
    return nd;
  };

  // A reversal is stationary only with independent derivative evidence. The sky
  // stationary detector locates a candidate; the actual section must also stop on u.
  auto has_stationary_body = [&](double ta, double fa, const Eval1D& ea, double tb, double fb, const Eval1D& eb) {
    double u_stat = 0.0;
    Eval1D e_stat;
    auto eval = [&](double u) { return eval_at(ta + u * (tb - ta), fa + u * (fb - fa), false); };
    if (!DetectStationaryPoint1D(ea, eb, rank1_stationary_tol, params.bisection_iters, eval, &u_stat, &e_stat)) {
      return false;
    }
    const double t = ta + u_stat * (tb - ta);
    const double eps = std::min(1e-5, 0.1 * std::fabs(tb - ta));
    if (eps <= 1e-12) {
      return false;
    }
    double fm = e_stat.param[fiber_ax], fp = fm;
    Eval1D em, ep;
    int fail = -1;
    if (!find_local_fiber(t, fm, t - eps, &fm, &em, &fail) || !find_local_fiber(t, fp, t + eps, &fp, &ep, &fail)) {
      return false;
    }
    double du[3];
    for (int k = 0; k < 3; ++k) {
      du[k] = (ep.u[k] - em.u[k]) / (2 * eps);
    }
    return so3::Norm3(du) <= rank1_stationary_tol;
  };

  bool retrace_discontinuity = false;
  double refinement_t = 0.0, refinement_f = 0.0;

  // Only the forward half attempts closure; its non-null out-flag also reports a full lap
  // to the branch-wide planning below. The backward half passes nullptr and cannot close.
  auto trace_half = [&](double t_seed, double f_seed, int dir_sign, bool* completed_lap,
                        bool planning) -> HalfBranch2D {
    HalfBranch2D half;
    const double sgn = static_cast<double>(dir_sign);
    const double t_limit = vax.periodic ? (t_seed + sgn * v_span) : ((dir_sign > 0) ? vax.max_val : vax.min_val);

    Eval1D e_curr = eval_at(t_seed, f_seed, track_corridor);
    if (!e_curr.valid) {
      return half;
    }
    double t_curr = t_seed;
    double f_curr = f_seed;
    double arclen = 0.0;

    auto push_nd = [&](const Eval1D& e, double dt_s, double df_s, double s_val, bool edge_open) {
      if (!half.nodes.empty()) {
        half.edge_corridor_open.push_back(edge_open);
      }
      const PoseCurveNode nd = make_node(e, dt_s, df_s, s_val);
      half.nodes.push_back(nd);
      half.node_stationary.push_back(nd.sky_speed <= params.speed_tol);
    };

    push_nd(e_curr, sgn, 0.0, 0.0, e_curr.corridor_open);
    half.first_node_corridor_open = e_curr.corridor_open;
    if (!vax.periodic && std::fabs(t_limit - t_curr) <= 1e-13) {
      CurveEvent ev;
      CopyNodeToEvent(half.nodes.back(), CurveEventKind::kDomainBoundary, vary_ax, &ev);
      half.events.push_back(ev);
      return half;
    }

    bool have_last_moving = e_curr.sky_speed > params.speed_tol;
    double last_moving_t = t_curr;
    double last_moving_f = f_curr;
    Eval1D last_moving_e = e_curr;
    double last_moving_arclen = 0.0;

    double h = std::clamp(params.initial_step, params.min_step, params.max_step);
    int steps_taken = 0;

    while (sgn * (t_limit - t_curr) > 1e-13) {
      if (CheckStop(stop)) {
        half.stop_requested = true;
        half.budget_truncated = true;
        return half;
      }
      if (steps_taken >= params.max_steps_per_branch) {
        half.budget_truncated = true;
        return half;
      }

      double step = std::min(h, sgn * (t_limit - t_curr));
      double t_next = t_curr + sgn * step;
      double f_next = f_curr;
      Eval1D e_next;
      int fail_idx = -1;
      bool ok = find_local_fiber(t_curr, f_curr, t_next, &f_next, &e_next, &fail_idx);
      bool shrunk = false;
      bool bad_section_turn = false;

      for (;;) {
        if (CheckStop(stop)) {
          half.stop_requested = true;
          half.budget_truncated = true;
          return half;
        }
        bool need_shrink = !ok;
        bad_section_turn = false;
        if (ok) {
          const double sky_step = so3::AngleBetween(e_curr.sky, e_next.sky);
          if (std::fabs(f_next - f_curr) > kMaxFiberStep || sky_step > params.max_turning_angle) {
            need_shrink = true;
          } else if (e_curr.sky_speed > params.speed_tol && e_next.sky_speed > params.speed_tol) {
            const double d_angle = so3::AngleBetween(e_curr.dx, e_next.dx);
            need_shrink = (d_angle > params.max_turning_angle && d_angle < 2.5);
          }
          if (!planning && !guides.empty() && !need_shrink) {
            double f_left = f_curr, f_right = f_next;
            Eval1D e_left, e_right;
            int mid_fail = -1;
            const double fraction = std::min(0.1, 1e-5 / step);
            if (!find_local_fiber(t_curr, f_curr, t_curr + fraction * (t_next - t_curr), &f_left, &e_left, &mid_fail) ||
                !find_local_fiber(t_next, f_next, t_next - fraction * (t_next - t_curr), &f_right, &e_right,
                                  &mid_fail)) {
              need_shrink = true;
            } else {
              double left[3], right[3], chord[3];
              for (int k = 0; k < 3; ++k) {
                left[k] = e_left.u[k] - e_curr.u[k];
                right[k] = e_next.u[k] - e_right.u[k];
                chord[k] = e_next.u[k] - e_curr.u[k];
              }
              const double chord_slope = std::atan((f_next - f_curr) / (t_next - t_curr));
              const double left_slope = std::atan((f_left - f_curr) / (fraction * (t_next - t_curr)));
              const double right_slope = std::atan((f_next - f_right) / (fraction * (t_next - t_curr)));
              // Each endpoint gets half the turning budget, so two adjoining chords
              // (including the periodic seam) share the same pose-tangent bound.
              const bool pose_turn = std::max(std::fabs(left_slope - chord_slope),
                                              std::fabs(right_slope - chord_slope)) > 0.5 * params.max_turning_angle;
              bad_section_turn = pose_turn;
              if (so3::Norm3(left) > 1e-12 && so3::Norm3(right) > 1e-12 && so3::Norm3(chord) > 1e-12) {
                const double turn = std::max(so3::AngleBetween(left, chord), so3::AngleBetween(chord, right));
                bad_section_turn =
                    bad_section_turn || (turn > params.max_turning_angle &&
                                         !has_stationary_body(t_curr, f_curr, e_curr, t_next, f_next, e_next));
              }
              need_shrink = bad_section_turn;
            }
          }
        }
        if (!need_shrink || step <= params.min_step * 2.0) {
          break;
        }
        step = std::max(params.min_step, 0.5 * step);
        t_next = t_curr + sgn * step;
        ok = find_local_fiber(t_curr, f_curr, t_next, &f_next, &e_next, &fail_idx);
        shrunk = true;
      }
      if (CheckStop(stop)) {
        half.stop_requested = true;
        half.budget_truncated = true;
        return half;
      }
      if (!planning && ok && (std::fabs(f_next - f_curr) > kMaxFiberStep || bad_section_turn)) {
        // A finite jump or nonstationary reversal surviving minimum-step reduction
        // is a failed plan, not a successful continuation step.
        retrace_discontinuity = true;
        refinement_t = t_next;
        refinement_f = f_next;
        return half;
      }
      // Guard against float64 ULP stagnation when |t_curr| is large enough that t_curr + sgn*step == t_curr.
      if (sgn * (t_next - t_curr) <= 1e-13) {
        half.budget_truncated = true;
        return half;
      }

      auto commit_chord_step = [&](double t_tgt, double f_tgt, const Eval1D& e_tgt) {
        const double dt_s = t_tgt - t_curr;
        const double df_s = f_tgt - f_curr;
        const double ds = std::hypot(dt_s, df_s);
        if (ds <= 1e-13) {
          return;
        }
        if (planning) {
          arclen += ds;
          push_nd(e_tgt, dt_s, df_s, arclen, e_tgt.corridor_open);
          t_curr = t_tgt;
          f_curr = f_tgt;
          e_curr = e_tgt;
          return;
        }
        auto seg_eval = [&](double u_par, bool eval_corr) {
          return eval_at(t_curr + u_par * dt_s, f_curr + u_par * df_s, eval_corr);
        };
        if (half.nodes.size() == 1) {
          half.nodes[0].tangent[vary_ax] = dt_s / ds;
          half.nodes[0].tangent[fiber_ax] = df_s / ds;
          half.nodes[0].sky_speed = std::fabs(dt_s / ds) * e_curr.sky_speed;
        }

        std::vector<CurveEvent> step_events;
        if (e_tgt.sky_speed > params.speed_tol) {
          if (have_last_moving) {
            double u_stat = 0.0;
            Eval1D e_stat;
            auto eval_stat_u = [&](double u) {
              return eval_at(last_moving_t + u * (t_tgt - last_moving_t), last_moving_f + u * (f_tgt - last_moving_f),
                             false);
            };
            if (DetectStationaryPoint1D(last_moving_e, e_tgt, rank1_stationary_tol, params.bisection_iters, eval_stat_u,
                                        &u_stat, &e_stat)) {
              const double s_stat =
                  last_moving_arclen + u_stat * std::hypot(t_tgt - last_moving_t, f_tgt - last_moving_f);
              CurveEvent ev;
              CopyNodeToEvent(make_node(e_stat, dt_s, df_s, s_stat), CurveEventKind::kStationaryPoint, -1, &ev);
              step_events.push_back(ev);
            }
          }
          have_last_moving = true;
          last_moving_t = t_tgt;
          last_moving_f = f_tgt;
          last_moving_e = e_tgt;
          last_moving_arclen = arclen + ds;
        }

        auto eval_tir_u = [&](double u, int k, double* disc_out) {
          const Eval1D em = seg_eval(u, false);
          if (!em.valid) {
            return false;
          }
          *disc_out = em.internal_disc[k];
          return true;
        };
        auto emit_tir_u = [&](double u_tir, int k) {
          const Eval1D e_tir = seg_eval(u_tir, false);
          if (e_tir.valid) {
            CurveEvent ev;
            CopyNodeToEvent(make_node(e_tir, dt_s, df_s, arclen + u_tir * ds), CurveEventKind::kTirOnset, k, &ev);
            step_events.push_back(ev);
          }
        };
        DetectStepTirOnsets(ctx.slot_count, e_curr.internal_disc, e_tgt.internal_disc, ds, margin_lip,
                            params.bisection_iters, eval_tir_u, emit_tir_u);

        int cut_cnt = 0;
        double u_cuts[2] = { 0.0, 0.0 };
        if (track_corridor) {
          auto eval_corr_u = [&](double u, bool /*need_margin*/, bool* open_out, double* margin_out) {
            const Eval1D em = seg_eval(u, true);
            if (!em.valid) {
              return false;
            }
            *open_out = em.corridor_open;
            *margin_out = em.corridor_margin;
            return true;
          };
          cut_cnt = FindStepCorridorCrossings(e_curr.corridor_open, e_curr.corridor_margin, e_tgt.corridor_open,
                                              e_tgt.corridor_margin, ds, params.bisection_iters, eval_corr_u, u_cuts);
        }

        double u_prev_p = 0.0;
        bool cur_open = e_curr.corridor_open;
        for (int c = 0; c < cut_cnt; c++) {
          const Eval1D e_cut = seg_eval(u_cuts[c], true);
          if (!e_cut.valid) {
            break;
          }
          const double ds_c = (u_cuts[c] - u_prev_p) * ds;
          if (ds_c > 1e-13) {
            arclen += ds_c;
            push_nd(e_cut, dt_s, df_s, arclen, cur_open);
            u_prev_p = u_cuts[c];
          }
          CurveEvent ev;
          CopyNodeToEvent(half.nodes.back(), CurveEventKind::kCorridorCutoff, -1, &ev);
          half.events.push_back(ev);
          cur_open = !cur_open;
        }
        const double ds_rem = (1.0 - u_prev_p) * ds;
        if (ds_rem > 1e-13) {
          arclen += ds_rem;
          push_nd(e_tgt, dt_s, df_s, arclen, cur_open);
        }
        AppendEventsWithinArclength(step_events, half.nodes.back().arclength, &half.events);
        t_curr = t_tgt;
        f_curr = f_tgt;
        e_curr = e_tgt;
      };

      auto finish_optical_boundary = [&](double t_v, double f_v, Eval1D e_bnd, int bnd_fail) {
        if (track_corridor) {
          const Eval1D e_bnd_c = eval_at(t_v, f_v, true);
          if (e_bnd_c.valid) {
            e_bnd = e_bnd_c;
          }
        }
        commit_chord_step(t_v, f_v, e_bnd);
        CurveEvent ev;
        CopyNodeToEvent(half.nodes.back(), CurveEventKind::kOpticalBoundary, bnd_fail, &ev);
        half.events.push_back(ev);
      };

      if (!ok) {
        double t_v = t_curr;
        double f_v = f_curr;
        double t_i = t_next;
        Eval1D e_bnd = e_curr;
        int bnd_fail = fail_idx;
        for (int it = 0; it < params.bisection_iters; it++) {
          if (CheckStop(stop)) {
            half.stop_requested = true;
            half.budget_truncated = true;
            return half;
          }
          const double t_m = 0.5 * (t_v + t_i);
          double f_m = f_v;
          Eval1D e_m;
          int f_fail = -1;
          if (find_local_fiber(t_v, f_v, t_m, &f_m, &e_m, &f_fail)) {
            t_v = t_m;
            f_v = f_m;
            e_bnd = e_m;
          } else {
            t_i = t_m;
            if (f_fail >= 0) {
              bnd_fail = f_fail;
            }
          }
        }
        finish_optical_boundary(t_v, f_v, e_bnd, bnd_fail);
        return half;
      }

      auto chord_eval = [&](double u_par, bool eval_corr) {
        return eval_at(t_curr + u_par * (t_next - t_curr), f_curr + u_par * (f_next - f_curr), eval_corr);
      };
      const double ds_chord = std::hypot(t_next - t_curr, f_next - f_curr);
      double u_inv = 1.0;
      // Discovery records valid section endpoints, not their unsmoothed connecting chord.
      // Only the publishing retrace may terminate at a chord's interior optical boundary.
      if (!planning && FindInteriorOpticalTransition1D(chord_eval, 0.0, e_curr.margin.min_effective_margin, 1.0,
                                                       e_next.margin.min_effective_margin, margin_lip * ds_chord,
                                                       /*seek_valid=*/false, &u_inv)) {
        double u_bnd = 0.0;
        int bnd_fail = -1;
        const Eval1D e_bnd = BisectOpticalBoundary1D(chord_eval, 0.0, u_inv, params.bisection_iters, &u_bnd, &bnd_fail);
        finish_optical_boundary(t_curr + u_bnd * (t_next - t_curr), f_curr + u_bnd * (f_next - f_curr), e_bnd,
                                bnd_fail);
        return half;
      }

      commit_chord_step(t_next, f_next, e_next);
      steps_taken++;
      h = shrunk ? std::max(params.min_step, step) : std::min(params.max_step, step * 1.25);
    }

    if (!vax.periodic) {
      CurveEvent ev;
      CopyNodeToEvent(half.nodes.back(), CurveEventKind::kDomainBoundary, vary_ax, &ev);
      half.events.push_back(ev);
    } else if (completed_lap != nullptr) {
      *completed_lap = true;
      // Returning to the canonical section closes the pose loop itself. Never hide a
      // section mismatch by appending an artificial constant-sky traversal along the fiber.
      half.closed = std::fabs(DeltaAxis(f_seed, f_curr, fax)) <= 1e-9;
    }
    return half;
  };

  struct CellSeed {
    int i = 0;
    int j = 0;
    double margin = 0.0;
  };
  std::vector<CellSeed> valid_cells;
  valid_cells.reserve(grid.size());
  for (int i = 0; i < grid_n; i++) {
    for (int j = 0; j < grid_n; j++) {
      const Eval2DJet1& cell = grid[static_cast<size_t>(i * grid_n + j)];
      if (cell.valid) {
        valid_cells.push_back({ i, j, cell.margin.min_effective_margin });
      }
    }
  }
  std::sort(valid_cells.begin(), valid_cells.end(),
            [](const CellSeed& a, const CellSeed& b) { return a.margin > b.margin; });

  for (const CellSeed& cs : valid_cells) {
    if (CheckStop(stop)) {
      out.stop_requested = true;
      out.coverage.budget_truncated = true;
      break;
    }
    const double q0 = GridCoord(cs.i, grid_n, ctx.manifold.axes[ctx.ax0]);
    const double q1 = GridCoord(cs.j, grid_n, ctx.manifold.axes[ctx.ax1]);
    double t_seed = (vary_ax == ctx.ax0) ? q0 : q1;
    double f_seed = (fiber_ax == ctx.ax0) ? q0 : q1;
    const Eval2DJet1& cell = grid[static_cast<size_t>(cs.i * grid_n + cs.j)];
    const bool covered = IsVaryCoordCoveredByCurves(t_seed, vary_ax, vax, out.curves) ||
                         IsSkyCoveredByCurves(cell.sky, out.curves, 0.015);
    if (covered && (!track_corridor || IsVaryCoordCoveredByCurves(t_seed, vary_ax, vax, out.curves, true))) {
      continue;
    }
    guides.clear();
    // A periodic component that reaches the domain cut has one grid-independent
    // planning phase. Do not let a different discovery lattice choose its seam.
    if (out.curves.empty() && vax.periodic && eval_at(vax.min_val, fax.min_val, false).valid) {
      t_seed = vax.min_val;
      f_seed = fax.min_val;
    }
    // Both halves must start on the same section, rather than relaxing independently from
    // an arbitrary discovery-grid roll and leaving a kink at the stitch.
    Eval1D seed_eval;
    int seed_fail = -1;
    if (!find_local_fiber(t_seed, f_seed, t_seed, &f_seed, &seed_eval, &seed_fail)) {
      if (CheckStop(stop)) {
        out.stop_requested = true;
        out.coverage.budget_truncated = true;
        break;
      }
      continue;
    }
    // Optical/sky coverage cannot suppress an unrepresented open section of this fiber.
    if (covered && !seed_eval.corridor_open) {
      continue;
    }
    if (static_cast<int>(out.curves.size()) >= params.max_curves) {
      out.coverage.budget_truncated = true;
      break;
    }
    bool full_period = false;
    HalfBranch2D forward, backward;
    auto trace_pair = [&](bool planning) {
      retrace_discontinuity = false;
      bool completed_lap = false;
      forward = trace_half(t_seed, f_seed, +1, &completed_lap, planning);
      full_period = completed_lap;
      backward = {};
      if (!forward.closed && !completed_lap && !forward.stop_requested && !retrace_discontinuity) {
        backward = trace_half(t_seed, f_seed, -1, nullptr, planning);
      }
      return StitchHalfBranches(forward, backward, PoseCurveKind::kCollapsed2D, grid_n, params.speed_tol, 0);
    };
    PoseCurve c = trace_pair(track_corridor);
    double envelope_min = std::numeric_limits<double>::infinity();
    double envelope_max = -std::numeric_limits<double>::infinity();
    // At quadratic grazing, scalar bisection/roundoff uncertainty loses half its
    // bits in the endpoint coordinate, unlike a transverse boundary.
    const double endpoint_tol =
        v_span * std::sqrt(std::max(std::ldexp(1.0, -params.bisection_iters), std::numeric_limits<double>::epsilon()));
    for (int plan = 0; track_corridor; ++plan) {
      if (plan >= kMaxPlanRefinements || c.coverage.budget_truncated || forward.stop_requested ||
          backward.stop_requested || CheckStop(stop)) {
        // Discovery chords are not a publishable substitute for an unfinished plan.
        out.coverage.budget_truncated = true;
        out.stop_requested = forward.stop_requested || backward.stop_requested || CheckStop(stop);
        c.nodes.clear();
        break;
      }
      guides.clear();
      // Plan component identity over the branch, not independently at each retrace
      // point. Whole/closed fibers leave freedom to connect future OPEN intervals.
      struct Knot {
        double t, f;
        bool before_closed = false, after_closed = false;
      };
      struct Station {
        double t;
        std::vector<FiberSection> sections;
        bool before_closed = false, after_closed = false;
      };
      std::vector<double> samples;
      double t = t_seed;
      for (size_t i = 1; i < backward.nodes.size(); ++i) {
        t += DeltaAxis(backward.nodes[i].param[vary_ax], backward.nodes[i - 1].param[vary_ax], vax);
      }
      const double discovered_min = t;
      for (size_t i = 0; i < c.nodes.size(); ++i) {
        if (i > 0) {
          t += DeltaAxis(c.nodes[i].param[vary_ax], c.nodes[i - 1].param[vary_ax], vax);
        }
        samples.push_back(t);
      }
      // A full lap is the same physical domain in any periodic chart. Otherwise
      // retain the union: rediscovery cannot erase previously reached valid extent.
      envelope_min = full_period ? discovered_min : std::min(envelope_min, discovered_min);
      envelope_max = full_period ? t : std::max(envelope_max, t);
      const double t_min = envelope_min, t_max = envelope_max;
      const int intervals = std::max(1, static_cast<int>(std::ceil((t_max - t_min) / params.max_step)));
      for (int i = 0; i <= intervals; ++i) {
        samples.push_back(t_min + (t_max - t_min) * i / intervals);
      }
      std::sort(samples.begin(), samples.end());
      std::vector<Station> stations;
      double previous = f_seed, previous_t = t_min;
      for (double at : samples) {
        if (CheckStop(stop)) {
          break;
        }
        if (!stations.empty() && at - stations.back().t <= 1e-10) {
          continue;
        }
        Eval1D e;
        int fail = -1;
        std::vector<FiberSection> sections;
        if (find_local_fiber(previous_t, previous, at, &previous, &e, &fail, &sections)) {
          stations.push_back({ at, std::move(sections) });
          previous_t = at;
        }
      }
      // Resolve OPEN/closed envelope limits before discarding free stations. Without
      // these constraints a spline bridges from a coarse interior sample, then jumps
      // off the projected corridor wall when the whole fiber closes.
      std::vector<Station> limits;
      for (size_t i = 1; i < stations.size() && !CheckStop(stop); ++i) {
        const auto& a = stations[i - 1];
        const auto& b = stations[i];
        if (a.sections.front().open == b.sections.front().open) {
          continue;
        }
        const bool closing = a.sections.front().open;
        const auto& open_station = closing ? a : b;
        double open_t = open_station.t, closed_t = closing ? b.t : a.t;
        double open_f = open_station.sections.front().center;
        for (int it = 0; it < params.bisection_iters && !CheckStop(stop); ++it) {
          const double mid = 0.5 * (open_t + closed_t);
          double f = open_f;
          Eval1D e;
          int fail = -1;
          if (find_local_fiber(open_t, open_f, mid, &f, &e, &fail) && e.corridor_open &&
              std::fabs(DeltaAxis(f, open_f, fax)) <= kMaxFiberStep) {
            open_t = mid;
            open_f = f;
          } else {
            closed_t = mid;
          }
        }
        Eval1D e;
        int fail = -1;
        std::vector<FiberSection> sections;
        if (find_local_fiber(open_t, open_f, open_t, &open_f, &e, &fail, &sections) && sections.front().open &&
            std::isfinite(sections.front().lo)) {
          limits.push_back({ open_t, std::move(sections), !closing, closing });
        }
      }
      for (auto& limit : limits) {
        const auto same = std::find_if(stations.begin(), stations.end(),
                                       [&](const Station& station) { return std::fabs(station.t - limit.t) <= 1e-10; });
        if (same != stations.end()) {
          *same = std::move(limit);
        } else {
          stations.push_back(std::move(limit));
        }
      }
      std::sort(stations.begin(), stations.end(), [](const Station& a, const Station& b) { return a.t < b.t; });
      if (full_period && stations.size() > 1 && stations.back().t - stations.front().t >= v_span - 1e-10) {
        stations.pop_back();
      }
      // Free fibers impose no roll reference. Collapse them out of the component
      // graph so an edge's cost uses the full available time between OPEN constraints,
      // rather than penalizing motion toward arbitrary closed/full-circle centers.
      stations.erase(std::remove_if(stations.begin(), stations.end(),
                                    [](const Station& station) {
                                      return !station.sections.front().open ||
                                             !std::isfinite(station.sections.front().lo);
                                    }),
                     stations.end());
      if (stations.empty() && !CheckStop(stop)) {
        stations.push_back({ t_seed,
                             { { -std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(),
                                 f_seed, false } } });
      }
      if (stations.empty() || CheckStop(stop)) {
        out.coverage.budget_truncated = true;
        c.nodes.clear();
        break;
      }
      const size_t n = stations.size();
      double best_cost = std::numeric_limits<double>::infinity();
      std::vector<int> path(n);
      const size_t starts = full_period ? stations.front().sections.size() : 1;
      for (size_t start = 0; start < starts && !CheckStop(stop); ++start) {
        std::vector<double> costs(stations.front().sections.size(), 0.0);
        if (full_period) {
          std::fill(costs.begin(), costs.end(), std::numeric_limits<double>::infinity());
          costs[start] = 0.0;
        }
        std::vector<std::vector<int>> parents(n);
        for (size_t i = 1; i < n && !CheckStop(stop); ++i) {
          const double dt = stations[i].t - stations[i - 1].t;
          std::vector<double> next(stations[i].sections.size(), std::numeric_limits<double>::infinity());
          parents[i].resize(next.size());
          for (size_t j = 0; j < next.size(); ++j) {
            for (size_t k = 0; k < costs.size(); ++k) {
              const double df = DeltaAxis(stations[i].sections[j].center, stations[i - 1].sections[k].center, fax);
              const double cost = costs[k] + df * df / dt;
              if (cost < next[j]) {
                next[j] = cost;
                parents[i][j] = static_cast<int>(k);
              }
            }
          }
          costs = std::move(next);
        }
        if (CheckStop(stop)) {
          break;
        }
        for (size_t end = 0; end < costs.size(); ++end) {
          double cost = costs[end];
          if (full_period) {
            const double df =
                DeltaAxis(stations.front().sections[start].center, stations.back().sections[end].center, fax);
            cost += df * df / (v_span - stations.back().t + stations.front().t);
          }
          if (cost < best_cost) {
            best_cost = cost;
            path.back() = static_cast<int>(end);
            for (size_t i = n - 1; i > 0; --i) {
              path[i - 1] = parents[i][static_cast<size_t>(path[i])];
            }
          }
        }
      }
      if (CheckStop(stop)) {
        out.stop_requested = out.coverage.budget_truncated = true;
        c.nodes.clear();
        break;
      }
      std::vector<Knot> knots;
      for (size_t i = 0; i < n; ++i) {
        const auto& section = stations[i].sections[static_cast<size_t>(path[i])];
        if (section.open && std::isfinite(section.lo) && std::isfinite(section.hi)) {
          knots.push_back({ stations[i].t, section.center, stations[i].before_closed, stations[i].after_closed });
        }
      }
      // Whole-circle and closed fibers constrain no OPEN representative: interpolate
      // through them using both limiting sections instead of imposing a local center.
      if (knots.empty()) {
        knots.push_back({ t_seed, f_seed });
      }
      auto build_guides = [&] {
        guides.clear();
        const size_t count = knots.size();
        auto secant = [&](size_t a, size_t b, double period) {
          const double dt = knots[b].t - knots[a].t + period;
          return dt > 1e-10 ? DeltaAxis(knots[b].f, knots[a].f, fax) / dt : 0.0;
        };
        auto slope = [&](size_t i) {
          if (count == 1) {
            return 0.0;
          }
          const double dl = secant(i == 0 ? count - 1 : i - 1, i, i == 0 ? v_span : 0);
          const double dr = secant(i, (i + 1) % count, i + 1 == count ? v_span : 0);
          // A closed span is an unconstrained connection, not a monotonicity
          // constraint on its OPEN ends. Match the measured one-sided derivatives.
          if (knots[i].before_closed) {
            return knots[i].after_closed ? 0.0 : dr;
          }
          if (knots[i].after_closed) {
            return dl;
          }
          if (!full_period && i == 0) {
            return dr;
          }
          if (!full_period && i + 1 == count) {
            return dl;
          }
          return dl * dr > 0 ? 2 * dl * dr / (dl + dr) : 0.0;
        };
        for (size_t i = 0; i < count; ++i) {
          const size_t j = (i + 1) % count;
          if (j == 0 && !full_period) {
            break;
          }
          const double tb = knots[j].t + (j == 0 ? v_span : 0);
          if (tb - knots[i].t > 1e-10) {
            guides.push_back({ knots[i].t, tb, knots[i].f, knots[i].f + DeltaAxis(knots[j].f, knots[i].f, fax),
                               slope(i), slope(j) });
          }
        }
        if (!full_period) {
          const auto& a = knots.front();
          const auto& b = knots.back();
          const double da = slope(0), db = slope(count - 1);
          if (a.t - t_min > 1e-10) {
            guides.push_back({ t_min, a.t, a.f + da * (t_min - a.t), a.f, da, da });
          }
          if (t_max - b.t > 1e-10) {
            guides.push_back({ b.t, t_max, b.f, b.f + db * (t_max - b.t), db, db });
          }
        }
      };
      build_guides();
      const bool planned_lap = full_period;
      if (!find_local_fiber(t_seed, f_seed, t_seed, &f_seed, &seed_eval, &seed_fail)) {
        out.coverage.budget_truncated = true;
        c.nodes.clear();
        break;
      }
      c = trace_pair(false);
      double reached_min = t_seed;
      for (size_t i = 1; i < backward.nodes.size(); ++i) {
        reached_min += DeltaAxis(backward.nodes[i].param[vary_ax], backward.nodes[i - 1].param[vary_ax], vax);
      }
      double reached_max = reached_min;
      for (size_t i = 1; i < c.nodes.size(); ++i) {
        reached_max += DeltaAxis(c.nodes[i].param[vary_ax], c.nodes[i - 1].param[vary_ax], vax);
      }
      envelope_min = std::min(envelope_min, reached_min);
      envelope_max = std::max(envelope_max, reached_max);
      if (retrace_discontinuity) {
        const double chart_shift = WrapAxis(refinement_t, vax) - refinement_t;
        envelope_min += chart_shift;
        envelope_max += chart_shift;
        t_seed = WrapAxis(refinement_t, vax);
        f_seed = refinement_f;
        c = trace_pair(true);
        continue;
      }
      if (planned_lap || (reached_min >= t_min - endpoint_tol && reached_max <= t_max + endpoint_tol)) {
        break;
      }
      // A changed section may reach farther optically. Discover the extended envelope
      // and rebuild the field before publishing, never execute beyond a stale plan.
      c = trace_pair(true);
    }
    if (CheckStop(stop)) {
      out.stop_requested = out.coverage.budget_truncated = true;
      break;
    }
    out.stop_requested = out.stop_requested || forward.stop_requested || backward.stop_requested;
    if (!c.nodes.empty()) {
      out.coverage.closed = out.coverage.closed || c.coverage.closed;
      out.coverage.budget_truncated = out.coverage.budget_truncated || c.coverage.budget_truncated;
      out.curves.push_back(std::move(c));
    }
  }
  return out;
}

}  // namespace

CausticTraceResult TraceCausticLocus(const FaceNormalTable& table, const int* slots, int slot_count,
                                     double refractive_index, const double sun_dir[3], const PoseManifold& manifold,
                                     Corridor* corridor, const CausticContinuationParams& params,
                                     const DiscoveryStop* stop) {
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
  double max_x1_norm = 0.0;
  double max_x2_norm = 0.0;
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
      max_x1_norm = std::max(max_x1_norm, so3::Norm3(cell.x1));
      max_x2_norm = std::max(max_x2_norm, so3::Norm3(cell.x2));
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
    const Family1DParams f1d = MakeFamily1DParams(params);
    CausticTraceResult collapsed;
    const bool is_az_roll_pole = (ax0 == PoseManifold::kAxisAzimuth && ax1 == PoseManifold::kAxisRoll);
    if (is_az_roll_pole && !pax0.periodic && !pax1.periodic) {
      const double z_val = grid[static_cast<size_t>(best_valid_i * n + best_valid_j)].param[PoseManifold::kAxisZenith];
      const double pole_sign = (std::cos(z_val) >= 0.0) ? 1.0 : -1.0;
      const double total_spin = pax0.Span() + pax1.Span();
      const double d_az = pax0.Span() / total_spin;
      const double d_roll = pole_sign * (pax1.Span() / total_spin);
      const double ds_dphi = std::hypot(d_az, d_roll);
      const double t_vec[3] = { d_az / ds_dphi, 0.0, d_roll / ds_dphi };
      const double roll_start = (pole_sign > 0.0) ? pax1.min_val : pax1.max_val;
      auto pole_eval = [&](double s_arc, bool eval_corridor) {
        double param[3] = { manifold.axes[0].value, z_val, manifold.axes[2].value };
        param[PoseManifold::kAxisAzimuth] = std::clamp(pax0.min_val + s_arc * t_vec[0], pax0.min_val, pax0.max_val);
        param[PoseManifold::kAxisRoll] = std::clamp(roll_start + s_arc * t_vec[2], pax1.min_val, pax1.max_val);
        return Evaluate1DAlongTangent(table, slots, slot_count, refractive_index, sun_dir, param, t_vec, corridor,
                                      eval_corridor);
      };
      collapsed =
          Trace1DWithEvaluator(PoseAxis::FreeRad(0.0, total_spin * ds_dphi, false), PoseManifold::kAxisAzimuth,
                               slot_count, MarginLip(refractive_index), pole_eval, corridor != nullptr, f1d, stop);
    } else {
      PoseManifold slice = manifold;
      const bool keep_ax0 =
          (is_az_roll_pole && (pax0.periodic || pax1.periodic)) ? pax0.periodic : (max_x1_norm >= max_x2_norm);
      slice.axes[keep_ax0 ? ax1 : ax0] =
          PoseAxis::PinnedRad(keep_ax0 ? GridCoord(best_valid_j, n, pax1) : GridCoord(best_valid_i, n, pax0));
      collapsed = TraceFamily1D(table, slots, slot_count, refractive_index, sun_dir, slice, corridor, f1d, stop);
    }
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
    const bool sky_only_ax0 = (max_x2_norm <= params.rank_tol * max_x1_norm);
    const bool sky_only_ax1 = (max_x1_norm <= params.rank_tol * max_x2_norm);
    if (sky_only_ax0 || sky_only_ax1) {
      CausticTraceResult projected = TraceContinuousRank1AxisAligned(ctx, sky_only_ax0 ? ax0 : ax1,
                                                                     sky_only_ax0 ? ax1 : ax0, grid, n, corridor, stop);
      append_collapsed_curves(projected, /*add_pole_event=*/false, /*recompute_2d_svd=*/false);
      return result;
    }

    const Family1DParams f1d = MakeFamily1DParams(params);
    const bool keep_ax0 = (max_x1_norm >= max_x2_norm);
    const int pin_ax = keep_ax0 ? ax1 : ax0;
    auto trace_slice_at = [&](double pin_val) {
      PoseManifold slice = manifold;
      slice.axes[pin_ax] = PoseAxis::PinnedRad(pin_val);
      CausticTraceResult sub =
          TraceFamily1D(table, slots, slot_count, refractive_index, sun_dir, slice, corridor, f1d, stop);
      append_collapsed_curves(sub, /*add_pole_event=*/false, /*recompute_2d_svd=*/true);
    };
    trace_slice_at(keep_ax0 ? GridCoord(best_valid_j, n, pax1) : GridCoord(best_valid_i, n, pax0));
    for (int i = 0; i < n && !result.stop_requested; i++) {
      for (int j = 0; j < n && !result.stop_requested; j++) {
        const Eval2DJet1& cell = grid[static_cast<size_t>(i * n + j)];
        if (!cell.valid || IsSkyCoveredByCurves(cell.sky, result.curves, 0.02)) {
          continue;
        }
        if (static_cast<int>(result.curves.size()) >= params.max_curves) {
          result.coverage.budget_truncated = true;
          return result;
        }
        trace_slice_at(keep_ax0 ? GridCoord(j, n, pax1) : GridCoord(i, n, pax0));
      }
    }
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
    if (static_cast<int>(result.curves.size()) >= params.max_curves) {
      result.coverage.budget_truncated = true;
      break;
    }

    const HalfBranch2D forward = TraceHalfBranch2D(ctx, seed.q, seed.eval, +1, true, corridor, stop);
    HalfBranch2D backward;
    if (!forward.closed && !forward.stop_requested) {
      backward = TraceHalfBranch2D(ctx, seed.q, seed.eval, -1, false, corridor, stop);
    }

    PoseCurve curve = StitchCausticCurve(ctx, forward, backward, n);
    result.stop_requested = result.stop_requested || forward.stop_requested || backward.stop_requested;
    result.coverage.closed = result.coverage.closed || curve.coverage.closed;
    result.coverage.budget_truncated = result.coverage.budget_truncated || curve.coverage.budget_truncated;
    result.coverage.unresolved_singularities += curve.coverage.unresolved_singularities;
    if (!curve.nodes.empty()) {
      result.curves.push_back(std::move(curve));
    }
  }
  return result;
}

}  // namespace lumice::analytic
