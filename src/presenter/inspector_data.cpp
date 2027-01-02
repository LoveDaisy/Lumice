#include "presenter/inspector_data.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <utility>

#include "util/fatal.hpp"

namespace lumice {
namespace presenter {
InspectorPlotSample InspectorSample(const Curve& curve, const CurveDetails& data, int node, bool weighted,
                                    std::optional<double> section_weight) {
  const double nan = std::numeric_limits<double>::quiet_NaN();
  InspectorPlotSample out{ { nan, nan, nan, nan, nan }, nan, nan, nan };
  if (node < 0 || node >= static_cast<int>(data.nodes.size())) {
    return out;
  }
  const auto log = [nan](double x) { return x >= 0 && std::isfinite(x) ? std::log10(x) : nan; };
  const auto& detail = data.nodes[node];
  const bool collapsed_arc = curve.kind == LUMICE_ANALYZE_COLLAPSED_2D && !curve.collapsed_fiber;
  auto& v = out.log_values;
  if (collapsed_arc) {
    if (detail.collapsed && detail.collapsed->available && !detail.collapsed->budget_truncated) {
      const auto& c = *detail.collapsed;
      v[1] = log(c.area_average);
      v[2] = log(c.effective_transmission);
      v[4] = log(weighted ? c.line_density : c.average);
    }
    if (node < static_cast<int>(data.spectral_integrals.size()) && data.spectral_integrals[node].size() >= 2) {
      const auto& waves = data.spectral_integrals[node];
      if (waves.front().available && !waves.front().budget_truncated) {
        out.red_transmission = waves.front().effective_transmission;
      }
      if (waves.back().available && !waves.back().budget_truncated) {
        out.blue_transmission = waves.back().effective_transmission;
      }
    }
  } else if (detail.profile && detail.profile->context_valid) {
    const auto& p = *detail.profile;
    v[0] = p.log_rho.value / std::log(10.0);
    v[1] = p.main.AreaAvailable() ? log(p.main.area) : nan;
    v[2] = p.main.valid ? log(p.main.transmission) : nan;
    v[3] = p.geometry.status == 1 && !curve.collapsed_fiber ?
               log(curve.kind == LUMICE_ANALYZE_CAUSTIC_2D ? p.geometry.fold_concentration :
                                                             p.geometry.inverse_normal_jacobian) :
               nan;
    v[4] = curve.collapsed_fiber ? log(section_weight.value_or(p.main.area * p.main.transmission)) :
                                   v[1] + v[2] + (p.geometry.status == 0 ? 0 : v[3]) +
                                       (curve.kind == LUMICE_ANALYZE_FAMILY_1D && std::isnan(v[0]) ? 0 : v[0]);
    // Degenerate TIR sheets are unavailable local densities, not a certified pole.
    if (curve.tir && (p.log_rho.flags || p.rho.flags)) {
      v[0] = v[4] = nan;
    }
    if (curve.tir && p.geometry.status != 1) {
      v[4] = nan;
    }
    out.divergent[3] = p.geometry.status == 5 && !curve.collapsed_fiber && !curve.tir;
    out.divergent[4] = out.divergent[3] && std::isfinite(v[1]) && std::isfinite(v[2]) &&
                       (std::isfinite(v[0]) || (curve.kind == LUMICE_ANALYZE_FAMILY_1D && std::isnan(v[0])));
    if (p.wavelengths.size() >= 2) {
      out.red_transmission = p.wavelengths.front().valid ? p.wavelengths.front().transmission : nan;
      out.blue_transmission = p.wavelengths.back().valid ? p.wavelengths.back().transmission : nan;
    }
  }
  const double red = out.red_transmission, blue = out.blue_transmission, cap = std::log10(50.0);
  if (std::isfinite(red) && std::isfinite(blue) && red >= 0 && blue >= 0 && (red > 0 || blue > 0)) {
    out.log_ratio = red == 0 ? cap : blue == 0 ? -cap : std::clamp(std::log10(blue) - std::log10(red), -cap, cap);
  }
  return out;
}

bool InspectorStepFactorsSupported(const Curve& curve, const CurveDetails& data) {
  return InspectorCurveSelectable(curve) && (curve.kind != LUMICE_ANALYZE_COLLAPSED_2D || curve.collapsed_fiber) &&
         data.error == LUMICE_OK && data.nodes.size() == curve.nodes.size() &&
         std::any_of(data.nodes.begin(), data.nodes.end(), [](const auto& node) {
           return node.profile && node.profile->context_valid && !node.profile->main.interfaces.empty();
         });
}

double InspectorStepFactor(const CurveDetails& data, int node, int step) {
  const double missing = std::numeric_limits<double>::quiet_NaN();
  if (node < 0 || node >= static_cast<int>(data.nodes.size()) || step < 0 || step >= 64) {
    return missing;
  }
  const auto& profile = data.nodes[node].profile;
  if (!profile || !profile->context_valid || step >= static_cast<int>(profile->main.interfaces.size())) {
    return missing;
  }
  const auto& interface = profile->main.interfaces[step];
  return interface.reached && interface.factor_available && std::isfinite(interface.factor) && interface.factor >= 0 &&
                 interface.factor <= 1 ?
             interface.factor :
             missing;
}

double InspectorStepLogValue(const CurveDetails& data, const InspectorPlotLayout::Slot& slot, int step) {
  const double value = InspectorStepFactor(data, slot.native_index, step);
  const double log = value > 0 ? std::log10(value) : std::numeric_limits<double>::quiet_NaN();
  if (slot.other_index < 0) {
    return log;
  }
  const double other = InspectorStepFactor(data, slot.other_index, step);
  return other > 0 ? log + slot.mix * (std::log10(other) - log) : std::numeric_limits<double>::quiet_NaN();
}

InspectorLogAxis InspectorLeftAxis(const std::vector<InspectorPlotSample>& samples,
                                   const std::vector<double>& arclengths, unsigned factors, bool full) {
  if (samples.size() != arclengths.size()) {
    FatalAbort("Inspector samples/arclengths size mismatch");
  }
  double maximum = -std::numeric_limits<double>::infinity(), minimum = -maximum;
  for (int factor = 0; factor < 5; ++factor) {
    if (!(factors & (1u << factor))) {
      continue;
    }
    double peak = -std::numeric_limits<double>::infinity(), bottom = -peak, mass = 0;
    std::vector<std::pair<double, double>> weighted;
    for (size_t i = 0; i < samples.size(); ++i) {
      const double value = samples[i].log_values[factor];
      if (!std::isfinite(value) || samples[i].divergent[factor]) {
        continue;
      }
      double weight = 0;
      for (size_t j : { i == 0 ? i : i - 1, i + 1 == samples.size() ? i : i + 1 }) {
        const double ds = std::abs(arclengths[j] - arclengths[i]);
        weight += std::isfinite(ds) ? ds * 0.5 : 0;
      }
      weighted.emplace_back(value, weight);
      mass += weight;
      peak = std::max(peak, value);
      bottom = std::min(bottom, value);
    }
    if (!std::isfinite(peak)) {
      continue;
    }
    if (factor >= 3 && mass > 0) {
      std::sort(weighted.begin(), weighted.end());
      double cumulative = 0;
      for (const auto& [value, weight] : weighted) {
        cumulative += weight;
        if (cumulative >= 0.98 * mass) {
          peak = std::min(peak, value + 1.5);
          break;
        }
      }
    }
    maximum = std::max(maximum, peak);
    minimum = std::min(minimum, std::max(bottom, peak - (full ? 10 : 3)));
  }
  const double upper = std::isfinite(maximum) ? std::ceil(maximum + 0.3) : 0;
  const double lower = std::isfinite(minimum) ? std::floor(minimum - 0.2) : upper - 3;
  return { upper - std::clamp(upper - lower, 3.0, full ? 16.0 : 10.0), upper };
}

const char* InspectorPoleContext(const Curve& curve) {
  return curve.kind == LUMICE_ANALYZE_FAMILY_1D  ? "divergent (-> inf; sigma1 = 0)" :
         curve.kind == LUMICE_ANALYZE_CAUSTIC_2D ? "divergent (-> inf; sigma1 = 0 or beta = 0)" :
                                                   "divergent (-> inf; J = 0)";
}

double InspectorPlotLayout::DisplayX(double native_x) const {
  // Equivalent endpoint copies must enter the same arithmetic path, not just be close.
  double x = native_x - origin;
  if (closed && x == length) {
    x = 0;
  }
  x = reversed ? length - x : x;
  if (closed && length > 0) {
    x = std::fmod(x - seam, length);
    if (x < 0) {
      x += length;
    }
  }
  return x;
}

int InspectorPlotLayout::NativeIndex(double display_x) const {
  int best = -1;
  double distance = std::numeric_limits<double>::infinity();
  for (const auto& slot : slots) {
    if (slot.other_index >= 0) {
      continue;
    }
    const double delta =
        closed ? std::abs(std::remainder(slot.display_x - display_x, length)) : std::abs(slot.display_x - display_x);
    if (delta < distance || (delta == distance && slot.native_index < best)) {
      distance = delta;
      best = slot.native_index;
    }
  }
  return best;
}

InspectorPlotLayout MakeInspectorPlotLayout(const Curve& curve, const std::vector<InspectorPlotSample>& samples,
                                            int fallback) {
  InspectorPlotLayout out;
  const int count = static_cast<int>(curve.nodes.size());
  if (!count) {
    return out;
  }
  out.origin = curve.nodes.front().arclength;
  out.length = curve.nodes.back().arclength - out.origin;
  out.closed = curve.coverage.closed && out.length > 0;
  out.peak = std::clamp(fallback, 0, count - 1);
  for (int pass = 0; pass < 2; ++pass) {
    double peak = -std::numeric_limits<double>::infinity();
    for (int i = 0; i < std::min(count, static_cast<int>(samples.size())); ++i) {
      const auto& v = samples[i].log_values;
      const double value = pass == 0 ? v[4] : v[0] + v[1] + v[2];
      if (std::isfinite(value) && value > peak) {
        out.peak = i;
        peak = value;
      }
    }
    if (std::isfinite(peak)) {
      break;
    }
  }
  if (!curve.tir && !InspectorPointImage(curve) && curve.layer != CurveLayer::kFiber && !curve.collapsed_fiber) {
    double azimuth = 0;
    for (int i = 1; i < count; ++i) {
      const auto& a = curve.nodes[i - 1].sky;
      const auto& b = curve.nodes[i].sky;
      azimuth += std::atan2(a[0] * b[1] - a[1] * b[0], a[0] * b[0] + a[1] * b[1]);
    }
    // Unit sky directions: angular cancellation on a vertical meridian uses altitude.
    const auto altitude = [](const auto& n) { return std::atan2(n.sky[2], std::hypot(n.sky[0], n.sky[1])); };
    out.reversed =
        std::abs(azimuth) > 1e-8 ? azimuth < 0 : altitude(curve.nodes.back()) < altitude(curve.nodes.front());
  }
  if (out.closed) {
    out.seam = out.DisplayX(curve.nodes[out.peak].arclength) - out.length / 2;
  }
  for (int i = 0; i < count; ++i) {
    out.slots.push_back({ i, out.DisplayX(curve.nodes[i].arclength) });
  }
  // Split native segments at the display seam. Seam ink interpolates existing
  // log-space segments; picks retain the nearest real endpoint, never an invented pose.
  for (const auto& segment : curve.segments) {
    for (int i = std::max(0, segment.start_idx); i < std::min(count - 1, segment.end_idx); ++i) {
      int a = out.reversed ? i + 1 : i, b = out.reversed ? i : i + 1;
      const double x = out.DisplayX(curve.nodes[a].arclength), y = out.DisplayX(curve.nodes[b].arclength);
      if (out.closed && y < x) {
        const double mix = (out.length - x) / (y + out.length - x);
        if (mix == 1) {
          out.slots.push_back({ b, out.length });
        } else {
          const int nearest = mix <= 0.5 ? a : b;
          out.slots.push_back({ nearest, 0, mix <= 0.5 ? b : a, mix <= 0.5 ? mix : 1 - mix });
          out.slots.push_back({ nearest, out.length, mix <= 0.5 ? b : a, mix <= 0.5 ? mix : 1 - mix });
        }
      }
    }
  }
  // Coincident endpoint copies must keep the incoming/outgoing native edges on their respective sides.
  std::stable_sort(out.slots.begin(), out.slots.end(), [&](const auto& a, const auto& b) {
    if (a.display_x == b.display_x) {
      return out.reversed ? a.native_index < b.native_index : a.native_index > b.native_index;
    }
    return a.display_x < b.display_x;
  });
  for (size_t i = 1; i < out.slots.size(); ++i) {
    auto& b = out.slots[i];
    const auto& a = out.slots[i - 1];
    if (a.other_index >= 0 || b.other_index >= 0) {
      const auto& seam_slot = a.other_index >= 0 ? a : b;
      const auto& real_slot = a.other_index >= 0 ? b : a;
      b.connect = b.display_x > a.display_x && real_slot.other_index < 0 &&
                  (real_slot.native_index == seam_slot.native_index || real_slot.native_index == seam_slot.other_index);
      continue;
    }
    const int low = std::min(a.native_index, b.native_index), high = std::max(a.native_index, b.native_index);
    b.connect = high == low + 1 && std::any_of(curve.segments.begin(), curve.segments.end(), [&](const auto& segment) {
                  return low >= segment.start_idx && high <= segment.end_idx;
                });
  }
  return out;
}

bool ClipInspectorSegment(std::array<double, 2>& a, std::array<double, 2>& b) {
  if (!std::isfinite(a[0]) || !std::isfinite(a[1]) || !std::isfinite(b[0]) || !std::isfinite(b[1]) ||
      (a[1] < 0 && b[1] < 0) || (a[1] > 1 && b[1] > 1)) {
    return false;
  }
  const auto start = a, end = b;
  const double dy = end[1] - start[1];
  for (auto* point : { &a, &b }) {
    if ((*point)[1] < 0 || (*point)[1] > 1) {
      const double edge = std::clamp((*point)[1], 0.0, 1.0);
      (*point) = { start[0] + (end[0] - start[0]) * ((edge - start[1]) / dy), edge };
    }
  }
  return true;
}

double InspectorRatioSpan(const std::vector<InspectorPlotSample>& samples) {
  double span = std::log10(1.25);
  for (const auto& sample : samples) {
    if (std::isfinite(sample.log_ratio)) {
      span = std::max(span, std::abs(sample.log_ratio));
    }
  }
  return std::min(span, std::log10(50.0));
}

std::string FiberReachabilityMessage(const LUMICE_AnalyzeFiberInfo& info) {
  const auto degrees = [](double rad) {
    char text[48];
    std::snprintf(text, sizeof(text), "%.2f", rad * 180 / 3.14159265358979323846);
    return std::string(text);
  };
  const auto delta = degrees(info.target_deviation_rad);
  const std::string empty = "No Fiber branch found in finite search.";
  switch (info.reach_status) {
    case 1:
      return empty + " Path optically infeasible at this refractive index (U_P empty on sampled lattice).";
    case 2:
      return empty + " Target solar deviation delta = " + delta +
             " deg lies outside sampled optical deflection range [" + degrees(info.optical_deviation_min_rad) + ", " +
             degrees(info.optical_deviation_max_rad) + "] deg.";
    case 3:
      return empty + " Target optically reachable near delta = " + delta +
             " deg, but finite-crystal corridor is closed (A = 0) across sampled band; crystal geometry / aspect ratio "
             "blocks transmission here.";
    case 4:
      return empty + " Target optically reachable near delta = " + delta +
             " deg with open corridor, but Fresnel transmittance is zero (T = 0) in sampled band.";
    default:
      return info.component_count > 0 ? "Finite Fiber search found " + std::to_string(info.component_count) +
                                            " components (not a completeness certificate)." :
                                        empty;
  }
}

// LUMICE_AnalyzeSegment.kind: 0 arc, 1 point image (not a public enum).
constexpr int kArcSegment = 0, kPointImageSegment = 1;
bool InspectorPointImage(const Curve& curve) {
  return curve.kind != LUMICE_ANALYZE_SKY_FIBER && !curve.segments.empty() &&
         std::all_of(curve.segments.begin(), curve.segments.end(),
                     [](const auto& s) { return s.kind == kPointImageSegment; });
}

bool PoseLiesInManifold(const double pose[9], const LUMICE_AnalyzeManifold& manifold, double tol) {
  constexpr double pi = 3.14159265358979323846;
  if (!std::all_of(pose, pose + 9, [](double value) { return std::isfinite(value); })) {
    return false;
  }
  const auto& az = manifold.axes[0];
  const auto& zen = manifold.axes[1];
  const auto& roll = manifold.axes[2];
  const double sine = std::hypot(pose[6], pose[7]);
  const double theta = std::atan2(sine, pose[8]);
  const auto angle_matches = [&](double value, const LUMICE_AnalyzePoseAxis& axis) {
    if (!axis.free_axis) {
      return std::abs(std::remainder(value - axis.value, 2 * pi)) <= tol;
    }
    return axis.periodic || std::abs(std::remainder(value - (axis.min_val + axis.max_val) / 2, 2 * pi)) <=
                                (axis.max_val - axis.min_val) / 2 + tol;
  };
  if ((!zen.free_axis && std::abs(theta - zen.value) > tol) ||
      (zen.free_axis && !zen.periodic && (theta < zen.min_val - tol || theta > zen.max_val + tol))) {
    return false;
  }
  if (sine <= 1e-9) {
    // At the poles only az+roll (north) or az-roll (south) is observable.
    // Test the image of the allowed intervals, not arbitrary atan2(0,0) gauges.
    if ((az.free_axis && az.periodic) || (roll.free_axis && roll.periodic)) {
      return true;
    }
    const double sign = pose[8] >= 0 ? 1 : -1;
    const double az_center = az.free_axis ? (az.min_val + az.max_val) / 2 : az.value;
    const double roll_center = roll.free_axis ? (roll.min_val + roll.max_val) / 2 : roll.value;
    const double width =
        (az.free_axis ? az.max_val - az.min_val : 0) + (roll.free_axis ? roll.max_val - roll.min_val : 0);
    const double observed = std::atan2(pose[3], pose[0]) + (sign > 0 ? pi : 0);
    return std::abs(std::remainder(observed - az_center - sign * roll_center, 2 * pi)) <= width / 2 + tol;
  }
  if (zen.free_axis && zen.periodic && !roll.free_axis && az.free_axis && az.periodic) {
    // Lowitz's full-circle torus includes both zenith sheets; its pinned-roll
    // plane remains well-conditioned at either pole without dividing by sin(zen).
    return std::abs(pose[6] * std::sin(roll.value) + pose[7] * std::cos(roll.value)) <= tol;
  }
  // Rz(az-pi) Ry(-zen) Rz(roll): column 2 is +sin(zen)*(cos(az),sin(az)).
  const double azimuth = std::atan2(pose[5], pose[2]);
  const double rolling = std::atan2(-pose[7], pose[6]);
  if (angle_matches(azimuth, az) && angle_matches(rolling, roll)) {
    return true;
  }
  return zen.free_axis && zen.periodic && angle_matches(azimuth + pi, az) && angle_matches(rolling + pi, roll);
}

FiberDomainMembership ClassifyFiberMembership(const Curve& curve, const LUMICE_AnalyzeManifold& manifold) {
  if (curve.nodes.empty() || std::all_of(std::begin(manifold.axes), std::end(manifold.axes),
                                         [](const auto& axis) { return axis.free_axis; })) {
    return FiberDomainMembership::kUnknown;
  }
  return std::all_of(curve.nodes.begin(), curve.nodes.end(),
                     [&](const auto& node) { return PoseLiesInManifold(node.pose, manifold); }) ?
             FiberDomainMembership::kInFamily :
             FiberDomainMembership::kOffFamily;
}

std::vector<int> InspectorCurveOrder(const std::vector<Curve>& curves) {
  std::vector<int> order;
  for (int i = 0; i < static_cast<int>(curves.size()); ++i) {
    order.push_back(i);
  }
  const auto rank = [&](int i) {
    if (curves[i].layer == CurveLayer::kFiber || std::any_of(curves[i].segments.begin(), curves[i].segments.end(),
                                                             [](const auto& s) { return s.kind == kArcSegment; })) {
      return 0;
    }
    return InspectorPointImage(curves[i]) ? 2 : 1;
  };
  const auto membership_rank = [&](int i) {
    return curves[i].layer != CurveLayer::kFiber                           ? 1 :
           curves[i].fiber_membership == FiberDomainMembership::kInFamily  ? 0 :
           curves[i].fiber_membership == FiberDomainMembership::kOffFamily ? 2 :
                                                                             1;
  };
  std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
    return std::make_pair(rank(a), membership_rank(a)) < std::make_pair(rank(b), membership_rank(b));
  });
  return order;
}

std::string InspectorCurveLabel(const Curve& curve, int ordinal) {
  if (curve.tir) {
    return "TIR Arc / Step " + std::to_string(curve.tir->arc.step + 1) + " F" + std::to_string(curve.tir->arc.face) +
           " / piece " + std::to_string(curve.tir->arc.piece_index) + " (b" + std::to_string(curve.tir->arc.branch) +
           ")";
  }
  if (curve.kind == LUMICE_ANALYZE_SKY_FIBER) {
    const char* prefix = curve.fiber_membership == FiberDomainMembership::kInFamily  ? "Family (Q^2) / " :
                         curve.fiber_membership == FiberDomainMembership::kOffFamily ? "Off-family SO(3) / " :
                                                                                       "";
    return std::string(prefix) + "Sky-point fiber #" +
           std::to_string(curve.fiber_branch ? curve.fiber_branch->component_index : ordinal);
  }
  if (InspectorPointImage(curve) && !curve.nodes.empty()) {
    const auto& sky = curve.nodes.front().sky;
    const double degrees = 180 / 3.14159265358979323846;
    const double alt = std::atan2(sky[2], std::hypot(sky[0], sky[1])) * degrees;
    double az = std::atan2(sky[1], sky[0]) * degrees;
    if (az < -179.95) {
      az = 180;
    }
    char location[96];
    std::snprintf(location, sizeof(location), " (%+.1f\xC2\xB0, %.1f\xC2\xB0)", alt, az);
    return std::string(curve.kind == LUMICE_ANALYZE_CAUSTIC_2D ? "Point singularity" : "Point halo") + location;
  }
  const char* name = curve.kind == LUMICE_ANALYZE_CAUSTIC_2D   ? "Caustic arc" :
                     curve.kind == LUMICE_ANALYZE_COLLAPSED_2D ? "Collapsed arc" :
                                                                 "Family arc";
  return std::string(name) + " #" + std::to_string(ordinal);
}

std::string InspectorCurveLabel(const std::vector<Curve>& curves, int index) {
  const auto& selected = curves.at(index);
  int ordinal = 0;
  for (const int i : InspectorCurveOrder(curves)) {
    if (curves[i].member_index == selected.member_index &&
        (curves[i].layer == CurveLayer::kFiber) == (selected.layer == CurveLayer::kFiber)) {
      ++ordinal;
    }
    if (i == index) {
      break;
    }
  }
  const auto label = InspectorCurveLabel(selected, ordinal);
  if (!InspectorPointImage(selected)) {
    return label;
  }
  int duplicates = 0, branch = 0;
  for (int i = 0; i < static_cast<int>(curves.size()); ++i) {
    if (curves[i].member_index == selected.member_index && InspectorPointImage(curves[i]) &&
        InspectorCurveLabel(curves[i], 0) == label) {
      ++duplicates;
      if (i <= index) {
        ++branch;
      }
    }
  }
  return label + (duplicates > 1 ? " #" + std::to_string(branch) : "");
}

int InspectorNearestPose(const Curve& curve, const LUMICE_AnalyzeNode& seed) {
  const auto distance = [&](const auto& n) {
    double sum = 0;
    for (int i = 0; i < 9; ++i) {
      sum += (n.pose[i] - seed.pose[i]) * (n.pose[i] - seed.pose[i]);
    }
    return sum;
  };
  const auto found = std::min_element(curve.nodes.begin(), curve.nodes.end(),
                                      [&](const auto& a, const auto& b) { return distance(a) < distance(b); });
  return found == curve.nodes.end() ? -1 : static_cast<int>(found - curve.nodes.begin());
}

bool InspectorBlurEnvelopeValid(const LUMICE_AnalyzeBlur& blur) {
  return blur.status == 0 && blur.projection_available != 0 && std::isfinite(blur.sigma_perp) &&
         blur.sigma_perp >= 0.0 && blur.sigma_perp <= kMaxLinearBlurEnvelopeRad;
}

bool InspectorCurveSelectable(const Curve& curve) {
  return !curve.nodes.empty() && (curve.collapsed_fiber || curve.layer != CurveLayer::kFiber ||
                                  (curve.fiber_branch && !curve.fiber_branch->incomplete));
}

FiberFocus RankFiberContributions(const PointPayload& point) {
  FiberFocus out;
  out.contributions.resize(point.traces.members.size(), 0.0);
  std::vector<bool> incomplete(out.contributions.size(), point.traces.stop_requested);
  for (const auto& curve : point.traces.curves) {
    if (curve.fiber_branch && curve.fiber_branch->incomplete) {
      incomplete[curve.member_index] = true;
    }
  }
  for (const auto& component : point.components) {
    auto& sum = out.contributions[component.member_index];
    if (component.integral && std::isfinite(*component.integral) && *component.integral >= 0 &&
        component.skipped_segments == 0) {
      sum = sum.value_or(0) + *component.integral * point.traces.members[component.member_index].multiplicity;
    } else {
      incomplete[component.member_index] = true;
    }
  }
  for (size_t i = 0; i < incomplete.size(); ++i) {
    if (incomplete[i]) {
      out.contributions[i].reset();
    }
  }
  int best = -1;
  for (int i = 0; i < static_cast<int>(point.components.size()); ++i) {
    const auto& candidate = point.components[i];
    const auto selectable = std::find_if(point.traces.curves.begin(), point.traces.curves.end(), [&](const auto& c) {
      return c.member_index == candidate.member_index && c.fiber_branch &&
             c.fiber_branch->component_index == candidate.component_index && InspectorCurveSelectable(c);
    });
    if (selectable == point.traces.curves.end()) {
      continue;
    }
    if (best < 0) {
      best = i;
      continue;
    }
    const auto& previous = point.components[best];
    const auto member_score = [&](const auto& c) { return out.contributions[c.member_index].value_or(-1); };
    const auto component_score = [](const auto& c) { return c.integral.value_or(-1); };
    if (member_score(candidate) > member_score(previous) ||
        (member_score(candidate) == member_score(previous) && component_score(candidate) > component_score(previous))) {
      best = i;
    }
  }
  if (best < 0) {
    return out;
  }
  const auto& component = point.components[best];
  // Select the strongest retained native node, with the seed as deterministic fallback.
  int sample = component.seed_index;
  double peak = -1;
  for (int i = 0; i < static_cast<int>(component.samples.size()); ++i) {
    if (component.samples[i].product && *component.samples[i].product > peak) {
      peak = *component.samples[i].product;
      sample = i;
    }
  }
  const bool backward = sample < component.seed_index;
  for (int i = 0; i < static_cast<int>(point.traces.curves.size()); ++i) {
    const auto& curve = point.traces.curves[i];
    if (curve.member_index == component.member_index && curve.fiber_branch &&
        curve.fiber_branch->component_index == component.component_index &&
        static_cast<bool>(curve.fiber_branch->backward) == backward && InspectorCurveSelectable(curve)) {
      const int node = std::abs(sample - component.seed_index);
      out.selection = NodeSelection{ i, std::min(node, static_cast<int>(curve.nodes.size()) - 1) };
      break;
    }
  }
  return out;
}

namespace {
struct Context {
  Path path;
  Density density;
  std::vector<Path> wavelengths;
  std::vector<const LUMICE_AnalyzePath*> wavelength_views;
};
LUMICE_ErrorCode MakePath(const InspectorInput& input, const std::vector<int>& faces, double n, Path& out) {
  LUMICE_AnalyzePath* raw = nullptr;
  const auto error = LUMICE_AnalyzePathCreate(&input.shape, faces.data(), static_cast<int>(faces.size()), n, &raw);
  out.reset(raw);
  return error;
}
LUMICE_ErrorCode MakeContext(const InspectorInput& input, const std::vector<int>& faces, Context& out,
                             bool spectral = true) {
  auto error = MakePath(input, faces, input.refractive_index, out.path);
  if (error != LUMICE_OK) {
    return error;
  }
  LUMICE_AnalyzeDensity* raw = nullptr;
  error = LUMICE_AnalyzeDensityCreate(&input.law, &raw);
  out.density.reset(raw);
  if (error != LUMICE_OK || !spectral) {
    return error;
  }
  for (double n : input.wavelength_indices) {
    Path path;
    error = MakePath(input, faces, n, path);
    if (error != LUMICE_OK) {
      return error;
    }
    out.wavelength_views.push_back(path.get());
    out.wavelengths.push_back(std::move(path));
  }
  return LUMICE_OK;
}
// Fetch the source again: the draw-ready polyline is not the profile's authority.
LUMICE_ErrorCode Source(const CurveSet& curves, int index, const MemberTrace*& member, LUMICE_AnalyzeCurve& source) {
  if (index < 0 || index >= static_cast<int>(curves.curves.size())) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  const auto& curve = curves.curves[index];
  if (curve.member_index < 0 || curve.member_index >= static_cast<int>(curves.members.size())) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  member = &curves.members[curve.member_index];
  if (!member->source) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  if (curve.tir || curve.collapsed_fiber) {
    source.nodes = curve.nodes.data();
    source.node_count = static_cast<int>(curve.nodes.size());
    source.kind = curve.kind;
    return LUMICE_OK;
  }
  return LUMICE_AnalyzeGetCurve(member->source.get(), curve.source_curve, &source);
}
template <class Details>
void Record(Details& out, LUMICE_ErrorCode error, const char* operation) {
  if (error != LUMICE_OK) {
    if (out.error == LUMICE_OK) {
      out.error = error;
    }
    out.notes.push_back(std::string(operation) + " failed (API error " + std::to_string(static_cast<int>(error)) + ")");
  }
}
void Decompose(const Context& context, NodeDetails& out) {
  LUMICE_AnalyzeDecomposition decomposition{};
  const auto error = LUMICE_AnalyzePathDecompose(context.path.get(), &decomposition);
  Record(out, error, "Path decomposition");
  if (error == LUMICE_OK) {
    out.decomposition = decomposition;
  }
}
void Blur(const Context& context, const InspectorInput& input, const LUMICE_AnalyzeNode& node, int kind,
          NodeDetails& out) {
  LUMICE_AnalyzePoseCovariance covariance{};
  auto error = LUMICE_AnalyzeComputePoseCovariance(context.density.get(), node.pose, &covariance);
  Record(out, error, "Pose covariance");
  if (error != LUMICE_OK) {
    return;
  }
  out.covariance = covariance;
  if (covariance.status != 0) {
    out.notes.push_back("Pose covariance unavailable (status " + std::to_string(covariance.status) +
                        "): " + (covariance.error ? covariance.error : "unspecified"));
    return;  // Never pass refused/zero-initialized covariance off as zero blur.
  }
  LUMICE_AnalyzeBlur blur{};
  error =
      LUMICE_AnalyzeSkyBlur(context.path.get(), input.sun.data(), node.pose, covariance.sigma_pose, &node, kind, &blur);
  Record(out, error, "Sky blur");
  if (error == LUMICE_OK) {
    out.raw_blur = blur;
    out.blur = SummarizeBlur(blur);
  }
}
void Chromatic(const Context& context, const InspectorInput& input, const LUMICE_AnalyzeNode& node, int kind,
               const LUMICE_AnalyzeManifold& manifold, int face_count, NodeDetails& out) {
  if (context.wavelengths.size() < 2) {
    out.notes.push_back("Chromatic correction not queried: two explicit refractive indices required");
    return;
  }
  // Position and every internal TIR turn remain separate even when a corrector
  // refuses the curve kind, branch, or optical domain. Do not relabel refusal as 0.
  for (int internal = -1; internal <= face_count - 2; ++internal) {
    if (internal == 0) {
      continue;
    }
    ChromaticData data;
    data.internal_index = internal;
    LUMICE_AnalyzeChromaticShift shift{};
    data.error =
        LUMICE_AnalyzeComputeChromaticShift(context.wavelengths.front().get(), context.wavelengths.back().get(), kind,
                                            &manifold, input.sun.data(), &node, internal, nullptr, &shift);
    Record(out, data.error, "Chromatic correction");
    if (data.error == LUMICE_OK) {
      data.raw = shift;
      data.summary = SummarizeChromatic(shift, internal);
    }
    out.chromatic.push_back(std::move(data));
  }
}
}  // namespace

namespace {
template <class T>
std::vector<T> Copy(const T* data, int count) {
  return count > 0 ? std::vector<T>(data, data + count) : std::vector<T>{};
}
SpherePoint Point(const double* p) {
  return { p[0], p[1], p[2] };
}
std::vector<SpherePoint> Points(const double* data, int count) {
  std::vector<SpherePoint> out;
  for (int i = 0; i < count; ++i) {
    out.push_back(Point(data + 3 * i));
  }
  return out;
}
bool Unit(SpherePoint& p) {
  const double length = std::hypot(p[0], p[1], p[2]);
  // All operands are unit directions or sums thereof; this is dimensionless.
  if (!std::isfinite(length) || length < 1e-12) {
    return false;
  }
  for (double& value : p) {
    value /= length;
  }
  return true;
}
bool Stopped(QueryTicket* ticket, SphereData& out) {
  if (QueryTicket::ShouldStop(ticket)) {
    out.cancelled = true;
    out.contours.clear();
    out.contour_status = "Contours cancelled";
  }
  return out.cancelled;
}
void SphereBoundary(const Path& path, SphereData& out) {
  LUMICE_AnalyzeResult* raw = nullptr;
  auto error = LUMICE_AnalyzePathBoundary(path.get(), &raw);
  const auto result = TakeResult(raw);
  LUMICE_AnalyzeBoundary boundary{};
  if (error == LUMICE_OK) {
    error = LUMICE_AnalyzeGetBoundary(result.get(), &boundary);
  }
  Record(out, error, "Sphere boundary");
  if (error != LUMICE_OK) {
    return;
  }
  out.boundary_status = boundary.status;
  out.boundary_message = boundary.message ? boundary.message : "";
  if (boundary.status != 0) {
    return;  // A refused walker is never rendered as a successful partial loop.
  }
  SpherePoint centroid{};
  int point_count = 0;
  for (int i = 0; i < boundary.piece_count; ++i) {
    const auto& piece = boundary.pieces[i];
    out.boundary_pieces.push_back({ piece.margin, piece.great_circle, Point(piece.circle_normal),
                                    Points(piece.points, piece.point_count), Copy(piece.values, piece.point_count),
                                    Copy(piece.coincident, piece.coincident_count) });
    for (const auto& p : out.boundary_pieces.back().points) {
      ++point_count;
      for (int j = 0; j < 3; ++j) {
        centroid[j] += p[j];
      }
    }
  }
  for (double& value : centroid) {
    value /= std::max(1, point_count);
  }
  if (Unit(centroid)) {
    out.default_target = centroid;
  }
  for (int i = 0; i < boundary.corner_count; ++i) {
    const auto& c = boundary.corners[i];
    out.corners.push_back({ Point(c.position), c.value, c.residual, c.incoming, c.outgoing,
                            Copy(c.margins, c.margin_count), Copy(c.tangent, c.tangent_count),
                            Copy(c.transversal, c.transversal_count), Copy(c.coincident, c.coincident_count) });
  }
  out.extrema = Copy(boundary.extrema, boundary.extremum_count);
}
void SphereKinks(const Path& path, SphereData& out) {
  LUMICE_AnalyzeResult* raw = nullptr;
  auto error = LUMICE_AnalyzePathKinks(path.get(), &raw);
  const auto result = TakeResult(raw);
  const LUMICE_AnalyzeKink* kinks = nullptr;
  int count = 0;
  if (error == LUMICE_OK) {
    error = LUMICE_AnalyzeGetKinks(result.get(), &kinks, &count);
  }
  Record(out, error, "Sphere TIR kinks");
  if (error != LUMICE_OK) {
    return;
  }
  for (int i = 0; i < count; ++i) {
    const auto& k = kinks[i];
    SphereKink row{ k.step, k.margin, k.coverage, k.status, k.failed_seeds, k.note ? k.note : "", {} };
    for (int j = 0; j < k.arc_count; ++j) {
      const auto& arc = k.arcs[j];
      row.arcs.push_back({ Points(arc.points, arc.point_count),
                           Copy(arc.values, arc.point_count),
                           arc.closed,
                           { arc.end_gates[0], arc.end_gates[1] } });
    }
    out.kinks.push_back(std::move(row));
  }
}
using SphereSample = SphereGridSample;
SphereSample EvaluateSphere(const Path& path, SpherePoint u, SphereData& out) {
  SphereSample sample{ u };
  LUMICE_AnalyzeFieldSample field{};
  const auto error = LUMICE_AnalyzePathEvaluateU(path.get(), u.data(), &field, nullptr);
  // Record a call failure once, not once per grid sample. Exterior is not an error.
  if (error != LUMICE_OK && out.error == LUMICE_OK) {
    Record(out, error, "Sphere field");
  }
  if (error == LUMICE_OK && field.location == 0 && std::isfinite(field.d_value)) {
    sample.value = field.d_value;
  }
  return sample;
}
SpherePoint Blend(const SpherePoint& a, const SpherePoint& b, double t) {
  SpherePoint p{};
  for (int i = 0; i < 3; ++i) {
    p[i] = (1 - t) * a[i] + t * b[i];
  }
  Unit(p);  // Same small grid cell, so the two directions cannot be antipodal.
  return p;
}
void ContourTriangle(const Path& path, const std::array<SphereSample, 3>& triangle, double level, SphereData& out) {
  std::vector<SpherePoint> crossings;
  for (int i = 0; i < 3; ++i) {
    auto a = triangle[i], b = triangle[(i + 1) % 3];
    if (!std::isfinite(a.value) || !std::isfinite(b.value)) {
      return;
    }
    if ((a.value < level) == (b.value < level)) {
      continue;
    }
    // Refine on the sphere rather than interpolate display pixels. A bad midpoint
    // invalidates this triangle; it must not bridge a hole in the feasible domain.
    for (int iteration = 0; iteration < 10; ++iteration) {
      auto mid = EvaluateSphere(path, Blend(a.u, b.u, 0.5), out);
      if (!std::isfinite(mid.value)) {
        return;
      }
      ((mid.value < level) == (a.value < level) ? a : b) = mid;
    }
    crossings.push_back(Blend(a.u, b.u, 0.5));
  }
  if (crossings.size() != 2) {
    return;
  }
  for (const auto& u : { crossings[0], Blend(crossings[0], crossings[1], 0.5), crossings[1] }) {
    if (!std::isfinite(EvaluateSphere(path, u, out).value)) {
      return;
    }
  }
  out.contours.push_back({ level, std::move(crossings) });
}
void SphereContours(const Path& path, QueryTicket* ticket, SphereData& out) {
  // Stereographic tangent disk: r<1 maps to the open entry hemisphere. A fixed
  // 36-cell grid is display geometry only, never a coverage/completeness claim.
  constexpr int kCells = 36, kWidth = kCells + 1;
  const auto& n = out.entry_normal;
  const SpherePoint reference = std::abs(n[2]) < 0.9 ? SpherePoint{ 0, 0, 1 } : SpherePoint{ 1, 0, 0 };
  SpherePoint a{ n[1] * reference[2] - n[2] * reference[1], n[2] * reference[0] - n[0] * reference[2],
                 n[0] * reference[1] - n[1] * reference[0] };
  if (!Unit(a)) {
    return;
  }
  const SpherePoint b{ n[1] * a[2] - n[2] * a[1], n[2] * a[0] - n[0] * a[2], n[0] * a[1] - n[1] * a[0] };
  out.grid.width = kWidth;
  out.grid.samples.resize(kWidth * kWidth);
  auto& grid = out.grid.samples;
  double minimum = std::numeric_limits<double>::infinity(), maximum = -minimum;
  for (int y = 0; y < kWidth; ++y) {
    if (Stopped(ticket, out)) {
      return;
    }
    for (int x = 0; x < kWidth; ++x) {
      const double tx = 2.0 * x / kCells - 1, ty = 2.0 * y / kCells - 1, r2 = tx * tx + ty * ty;
      if (r2 >= 1) {
        continue;
      }
      SpherePoint u{};
      for (int j = 0; j < 3; ++j) {
        u[j] = ((1 - r2) * n[j] + 2 * tx * a[j] + 2 * ty * b[j]) / (1 + r2);
      }
      const auto sample = EvaluateSphere(path, u, out);
      grid[y * kWidth + x] = sample;
      if (std::isfinite(sample.value)) {
        minimum = std::min(minimum, sample.value);
        maximum = std::max(maximum, sample.value);
      }
    }
  }
  if (!std::isfinite(minimum) || maximum - minimum <= 1e-10 * std::max(1.0, std::abs(maximum))) {
    out.contour_status = "No resolved variation on coarse grid (not a constant-field certificate)";
    return;
  }
  for (int level_index = 1; level_index < 8; ++level_index) {
    if (Stopped(ticket, out)) {
      return;
    }
    const double level = minimum + (maximum - minimum) * level_index / 8;
    for (int y = 0; y < kCells; ++y) {
      if (Stopped(ticket, out)) {
        return;
      }
      for (int x = 0; x < kCells; ++x) {
        const int i = y * kWidth + x;
        ContourTriangle(path, { grid[i], grid[i + 1], grid[i + kWidth + 1] }, level, out);
        ContourTriangle(path, { grid[i], grid[i + kWidth + 1], grid[i + kWidth] }, level, out);
      }
    }
  }
  out.contour_status = out.error != LUMICE_OK ? "Coarse contours: query errors (see notes)" :
                       out.contours.empty()   ? "No contours resolved on coarse grid" :
                                                "Coarse contours (uncertified)";
}
}  // namespace

namespace {
double RadialDot(const SpherePoint& a, const SpherePoint& b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
SpherePoint RadialCross(const SpherePoint& a, const SpherePoint& b) {
  return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
}
SpherePoint RadialTangent(const SpherePoint& axis, SpherePoint v) {
  const double dot = RadialDot(axis, v);
  for (int j = 0; j < 3; ++j) {
    v[j] -= dot * axis[j];
  }
  return v;
}
}  // namespace

std::vector<SphereContour> ExtractSphereContour(const SphereGrid& grid, double delta_rad) {
  std::vector<SphereContour> out;
  const int w = grid.width;
  if (w < 2 || grid.samples.size() != static_cast<size_t>(w * w) || !std::isfinite(delta_rad)) {
    return out;
  }
  for (int y = 0; y + 1 < w; ++y) {
    for (int x = 0; x + 1 < w; ++x) {
      const int i = y * w + x;
      for (const auto& t : { std::array<int, 3>{ i, i + 1, i + w + 1 }, { i, i + w + 1, i + w } }) {
        std::vector<SpherePoint> crossings;
        if (std::any_of(t.begin(), t.end(), [&](int j) { return !std::isfinite(grid.samples[j].value); })) {
          continue;
        }
        for (int edge = 0; edge < 3; ++edge) {
          const auto& a = grid.samples[t[edge]];
          const auto& b = grid.samples[t[(edge + 1) % 3]];
          if ((a.value < delta_rad) != (b.value < delta_rad)) {
            crossings.push_back(Blend(a.u, b.u, (delta_rad - a.value) / (b.value - a.value)));
          }
        }
        if (crossings.size() == 2) {
          out.push_back({ delta_rad, std::move(crossings) });
        }
      }
    }
  }
  return out;
}

RandomRadialData QueryRandomRadial(const InspectorInput& input, QueryTicket* ticket) {
  RandomRadialData out;
  Context context;
  out.error = MakeContext(input, input.faces, context);
  if (out.error != LUMICE_OK) {
    return out;
  }
  LUMICE_AnalyzeResult* raw = nullptr;
  out.error = LUMICE_AnalyzeRandomRadialControlled(context.path.get(), context.wavelength_views.data(),
                                                   static_cast<int>(context.wavelength_views.size()), nullptr,
                                                   ticket ? ticket->Control() : nullptr, &raw);
  const auto result = TakeResult(raw);
  if (out.error == LUMICE_OK) {
    out.error = LUMICE_AnalyzeGetRandomRadial(result.get(), &out.summary);
  }
  if (out.error == LUMICE_OK) {
    const auto& r = out.summary;
    out.bins = Copy(r.bins, r.bin_count);
    out.wavelength_bins = Copy(r.wavelength_bins, r.wavelength_count * r.bin_count);
    for (int i = 0; i < r.feature_count; ++i) {
      RadialFeature f{ r.features[i], Points(r.features[i].locus_u, r.features[i].locus_count) };
      f.value.locus_u = nullptr;
      out.features.push_back(std::move(f));
    }
  }
  out.summary.bins = nullptr;
  out.summary.wavelength_bins = nullptr;
  out.summary.features = nullptr;
  return out;
}
bool RadialFeatureVisible(const LUMICE_AnalyzeRandomRadialFeature& f, bool optical_bounds) {
  // Only critical rings and poles have populated corridor_open. Chromatic edges
  // and Dirac masses are catalog objects in their own right, not closed corridors.
  return f.kind == 0 || f.kind == 1 || f.kind == 3 || (f.kind == 2 && (f.corridor_open || optical_bounds));
}
int RadialCoincidentRing(const RandomRadialData& data, double bound_rad) {
  int best = -1;
  double distance = 0.25 * 3.14159265358979323846 / 180;
  for (int i = 0; i < static_cast<int>(data.features.size()); ++i) {
    const auto& f = data.features[i].value;
    const double gap = std::abs(f.delta_rad - bound_rad);
    if (f.kind == 2 && f.corridor_open && gap <= distance + 8 * std::numeric_limits<double>::epsilon()) {
      best = i;
      distance = gap;
    }
  }
  return best;
}
std::array<double, 2> RadialGaps(const RandomRadialData& data) {
  const auto& r = data.summary;
  const double missing = std::numeric_limits<double>::quiet_NaN();
  return r.has_optical_domain && r.has_corridor_open ?
             std::array<double, 2>{ std::max(0.0, r.corridor_min_rad - r.optical_min_rad),
                                    std::max(0.0, r.optical_max_rad - r.corridor_max_rad) } :
             std::array<double, 2>{ missing, missing };
}
std::string RadialFeatureLabel(const RandomRadialData& data, int feature) {
  if (feature < 0 || feature >= static_cast<int>(data.features.size())) {
    return "Radial cursor";
  }
  const auto& f = data.features[feature].value;
  const char* kinds[]{ "Point mass", "Pole singularity", "Critical ring", "Chromatic edge ring" };
  const char* profiles[]{
    "finite jump", "log", "inverse sqrt", "cone point", "crease", "boundary onset", "degenerate"
  };
  std::string label = kinds[std::clamp(f.kind, 0, 3)];
  if (f.kind == 2) {
    label += f.corridor_open ? " / open" : " / closed";
    label += " / " + std::string(profiles[std::clamp(f.onset_profile, 0, 6)]);
    if (f.onset_source == 5) {
      label += " / Slab circle";
    }
    if (RadialCoincidentRing(data, data.summary.corridor_min_rad) == feature) {
      label += " / corridor min";
    }
    if (RadialCoincidentRing(data, data.summary.corridor_max_rad) == feature) {
      label += " / corridor max";
    }
  } else if (f.kind == 3) {
    label += f.color == 0 ? " / Blue" : f.color == 1 ? " / Red" : " / White";
  }
  return label;
}

std::optional<RadialPose> BuildRadialMeridianPose(const SpherePoint& witness_u, const SpherePoint& d_out_body,
                                                  const SpherePoint& sun, const std::optional<RadialPose>& prev_pose) {
  auto u = witness_u, s = sun;
  SpherePoint x{ -d_out_body[0], -d_out_body[1], -d_out_body[2] };
  if (!Unit(u) || !Unit(s) || !Unit(x)) {
    return std::nullopt;
  }
  auto body = RadialTangent(u, x);
  auto up = RadialTangent(s, { 0, 0, 1 });
  if (!Unit(up)) {
    up = RadialTangent(s, { 1, 0, 0 });
    Unit(up);
  }
  // Unit directions make this a dimensionless angular degeneracy threshold.
  if (!Unit(body)) {
    const SpherePoint reference = std::abs(u[2]) < 0.9 ? SpherePoint{ 0, 0, 1 } : SpherePoint{ 1, 0, 0 };
    body = RadialTangent(u, reference);
    Unit(body);
    const auto c = RadialCross(u, body);
    if (prev_pose) {
      // Closest twist in SO(2): maximize trace(R_prev^T R) subject to R*u=s.
      SpherePoint pb{}, pc{};
      for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
          pb[i] += (*prev_pose)[i * 3 + j] * body[j];
          pc[i] += (*prev_pose)[i * 3 + j] * c[j];
        }
      }
      const auto q = RadialCross(pc, s);
      for (int i = 0; i < 3; ++i) {
        up[i] = pb[i] + q[i];
      }
      up = RadialTangent(s, up);
      if (!Unit(up)) {
        return std::nullopt;
      }
    } else {
      // Minimal Rodrigues map; antipodal vectors need a chosen perpendicular axis.
      const double dot = std::clamp(RadialDot(u, s), -1.0, 1.0);
      const auto v = RadialCross(u, s);
      if (dot > -1 + 1e-12) {
        const auto vb = RadialCross(v, body), vvb = RadialCross(v, vb);
        for (int i = 0; i < 3; ++i) {
          up[i] = body[i] + vb[i] + vvb[i] / (1 + dot);
        }
      } else {
        up = body;  // pi around body maps u to -u and retains this tangent.
      }
      up = RadialTangent(s, up);
      if (!Unit(up)) {
        return std::nullopt;
      }
    }
  }
  const auto bc = RadialCross(u, body), sc = RadialCross(s, up);
  RadialPose pose{};
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      pose[i * 3 + j] = s[i] * u[j] + up[i] * body[j] + sc[i] * bc[j];
    }
  }
  return pose;
}

RadialNode QueryRadialNode(const InspectorInput& input, const RandomRadialData& data, double delta_rad, int feature,
                           const std::optional<RadialPose>& prev_pose, QueryTicket* ticket) {
  RadialNode out;
  Path path;
  out.details.error = MakePath(input, input.faces, input.refractive_index, path);
  if (out.details.error != LUMICE_OK || QueryTicket::ShouldStop(ticket)) {
    return out;
  }
  SpherePoint u{};
  bool found = false;
  if (feature >= 0 && feature < static_cast<int>(data.features.size()) && data.features[feature].value.has_witness) {
    u = Point(data.features[feature].value.witness_u);
    found = true;
  } else {
    double nearest = std::numeric_limits<double>::infinity();
    for (const auto& bin : data.bins) {
      if (bin.has_witness && std::abs(bin.delta_center_rad - delta_rad) < nearest) {
        nearest = std::abs(bin.delta_center_rad - delta_rad);
        u = Point(bin.witness_u);
        found = true;
      }
    }
  }
  if (!found) {
    out.details.notes.push_back("No open radial witness at this feature / bin.");
    return out;
  }
  // In-bin witnesses are not bin centers. Correct u on the actual field before
  // assigning the requested sky delta; line search never crosses invalid optics.
  bool converged = false;
  for (int iteration = 0; iteration < 32 && !QueryTicket::ShouldStop(ticket); ++iteration) {
    LUMICE_AnalyzeFieldSample sample{};
    LUMICE_AnalyzeFieldJet jet{};
    if (LUMICE_AnalyzePathEvaluateU(path.get(), u.data(), &sample, &jet) != LUMICE_OK || sample.location == 2) {
      break;
    }
    const double residual = sample.d_value - delta_rad;
    if (std::abs(residual) < 1e-8) {
      converged = true;
      break;
    }
    const SpherePoint gradient = Point(jet.tangent_gradient);
    const double g2 = RadialDot(gradient, gradient);
    if (!std::isfinite(g2) || g2 < 1e-20) {
      break;
    }
    bool improved = false;
    for (double step = 1; step >= 1.0 / 1024; step *= 0.5) {
      SpherePoint next{};
      for (int j = 0; j < 3; ++j) {
        next[j] = u[j] - step * residual * gradient[j] / g2;
      }
      if (!Unit(next)) {
        continue;
      }
      LUMICE_AnalyzeFieldSample check{};
      if (LUMICE_AnalyzePathEvaluateU(path.get(), next.data(), &check, nullptr) == LUMICE_OK && check.location != 2 &&
          std::abs(check.d_value - delta_rad) < std::abs(residual)) {
        u = next;
        improved = true;
        break;
      }
    }
    if (!improved) {
      break;
    }
  }
  if (!converged || QueryTicket::ShouldStop(ticket)) {
    out.details.notes.push_back("Exact delta witness unavailable; no approximate pose substituted.");
    return out;
  }
  LUMICE_AnalyzeNode node{};
  std::copy(u.begin(), u.end(), node.u);
  LUMICE_AnalyzeExpansion expansion{};
  out.details.error = LUMICE_AnalyzeExpandNode(path.get(), &node, &expansion);
  if (out.details.error != LUMICE_OK || expansion.direction_count < 1) {
    return out;
  }
  const auto pose =
      BuildRadialMeridianPose(u, Point(expansion.directions[expansion.direction_count - 1]), input.sun, prev_pose);
  if (!pose) {
    return out;
  }
  std::copy(pose->begin(), pose->end(), node.pose);
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      node.sky[i] -= node.pose[i * 3 + j] * expansion.directions[expansion.direction_count - 1][j];
    }
  }
  out.node = node;
  out.details.expansion = expansion;
  return out;
}

SphereData QueryInspectorSphere(const InspectorInput& input, QueryTicket* ticket) {
  SphereData out;
  if (Stopped(ticket, out)) {
    return out;
  }
  Path path;
  auto error = MakePath(input, input.faces, input.refractive_index, path);
  Record(out, error, "Sphere path");
  if (error != LUMICE_OK) {
    return out;
  }
  LUMICE_AnalyzeDecomposition decomposition{};
  error = LUMICE_AnalyzePathDecompose(path.get(), &decomposition);
  Record(out, error, "Sphere decomposition");
  if (error != LUMICE_OK) {
    return out;
  }
  out.entry_normal = Point(decomposition.entry_normal);
  if (!Unit(out.entry_normal)) {
    Record(out, LUMICE_ERR_INVALID_VALUE, "Sphere entry normal");
    return out;
  }
  out.default_target = out.entry_normal;
  SphereBoundary(path, out);
  if (Stopped(ticket, out)) {
    return out;
  }
  SphereKinks(path, out);

  if (Stopped(ticket, out)) {
    return out;
  }
  LUMICE_AnalyzeCriticalOptions options{};
  error = LUMICE_AnalyzeCriticalDefaults(&options);
  Record(out, error, "Sphere critical defaults");
  LUMICE_AnalyzeResult* raw = nullptr;
  if (error == LUMICE_OK) {
    options.seed_count = 48;
    options.maximum_evaluations = 6000;
    options.should_stop = QueryTicket::ShouldStop;
    options.stop_context = ticket;
    error = LUMICE_AnalyzePathCriticalPoints(path.get(), &options, &raw);
  }
  const auto result = TakeResult(raw);
  LUMICE_AnalyzeCriticalPoints critical{};
  if (error == LUMICE_OK) {
    error = LUMICE_AnalyzeGetCriticalPoints(result.get(), &critical);
  }
  Record(out, error, "Sphere critical points");
  if (error == LUMICE_OK) {
    out.critical_status = critical.status;
    out.critical_coverage_certified = critical.coverage_certified;
    out.critical_points = Copy(critical.points, critical.point_count);
    out.constant_field = critical.constant_field != 0;
    out.constant_value = critical.constant_value;
  }
  if (Stopped(ticket, out)) {
    return out;
  }
  if (out.constant_field || (decomposition.slab && decomposition.identity)) {
    out.constant_field = true;
    out.contour_status = "Constant D_P field: no isolated contours";
  } else {
    SphereContours(path, ticket, out);
  }
  return out;
}

void QuerySphereSpectrum(const InspectorInput& input, SphereData& out, QueryTicket* ticket) {
  out.spectral_requested = true;
  for (double n : input.wavelength_indices) {
    if (Stopped(ticket, out)) {
      return;
    }
    Path comparison;
    SphereData wave;
    const auto status = MakePath(input, input.faces, n, comparison);
    Record(out, status, "Comparison sphere path");
    if (status == LUMICE_OK) {
      SphereKinks(comparison, wave);
      Record(out, wave.error, "Comparison sphere TIR");
    }
    out.wavelength_kinks.push_back(std::move(wave.kinks));
  }
}

const char* BoundaryStatusName(int status) {
  switch (status) {
    case LUMICE_ANALYZE_BOUNDARY_SAMPLED:
      return "sampled (not complete)";
    case LUMICE_ANALYZE_BOUNDARY_INVALID:
      return "inapplicable / invalid";
    case LUMICE_ANALYZE_BOUNDARY_BUDGET:
      return "budget exhausted";
    case LUMICE_ANALYZE_BOUNDARY_CANCELLED:
      return "cancelled";
    case LUMICE_ANALYZE_BOUNDARY_DEADLINE:
      return "deadline";
    default:
      return "unresolved";
  }
}
const char* BoundaryEndName(int end) {
  switch (end) {
    case LUMICE_ANALYZE_BOUNDARY_CLOSED:
      return "closed";
    case LUMICE_ANALYZE_BOUNDARY_DOMAIN:
      return "domain edge";
    case LUMICE_ANALYZE_BOUNDARY_OPTICAL:
      return "optical cutoff";
    case LUMICE_ANALYZE_BOUNDARY_CORRIDOR:
      return "corridor cutoff";
    case LUMICE_ANALYZE_BOUNDARY_UNRESOLVED:
      return "unresolved";
    case LUMICE_ANALYZE_BOUNDARY_BUDGET_END:
      return "budget";
    case LUMICE_ANALYZE_BOUNDARY_CANCELLED_END:
      return "cancelled";
    case LUMICE_ANALYZE_BOUNDARY_DEADLINE_END:
      return "deadline";
    default:
      return "unknown";
  }
}

const char* InspectorGrazingUnavailable(const InspectorInput& input, const AnalyzeViewModel& model) {
  if (input.lamp) {
    return "Sun optical limits are unavailable for Lamp; use Lamp Outline.";
  }
  if (input.faces.size() < 2) {
    return "Grazing limits require entry and exit faces (at least two faces).";
  }
  LUMICE_AnalyzeManifold manifold{};
  if (model.Manifold(manifold) != LUMICE_OK ||
      std::count_if(std::begin(manifold.axes), std::end(manifold.axes),
                    [](const auto& axis) { return axis.free_axis != 0; }) != 2) {
    return "Grazing limits require a Q^2 reference with exactly two free axes (Column or Lowitz).";
  }
  return nullptr;
}

namespace {
BoundaryTrace ReadInspectorBoundary(const InspectorInput& input, const LUMICE_AnalyzeManifold& manifold,
                                    const std::vector<int>& faces, int member, QueryTicket* ticket,
                                    decltype(&LUMICE_AnalyzeTraceCorridorBoundariesControlled) query) {
  BoundaryTrace trace;
  trace.member_index = member;
  trace.info.status = LUMICE_ANALYZE_BOUNDARY_INVALID;
  Path path;
  trace.error = MakePath(input, faces, input.refractive_index, path);
  LUMICE_AnalyzeResult* raw = nullptr;
  if (trace.error == LUMICE_OK) {
    trace.error = query(path.get(), input.sun.data(), &manifold, nullptr, ticket ? ticket->Control() : nullptr, &raw);
  }
  const auto source = TakeResult(raw);
  if (trace.error == LUMICE_OK) {
    trace.error = LUMICE_AnalyzeGetBoundaryTrace(source.get(), &trace.info);
  }
  for (int p = 0; trace.error == LUMICE_OK && p < trace.info.piece_count; ++p) {
    auto piece = std::make_shared<BoundaryPiece>();
    piece->source = source;
    piece->member_index = member;
    trace.error = LUMICE_AnalyzeGetBoundaryArc(source.get(), p, &piece->arc);
    if (trace.error != LUMICE_OK) {
      break;
    }
    piece->nodes = Copy(piece->arc.nodes, piece->arc.node_count);
    piece->arc.nodes = nullptr;
    trace.pieces.push_back(std::move(piece));
  }
  return trace;
}
}  // namespace

GrazingOverlay QueryInspectorGrazing(const InspectorInput& input, const LUMICE_AnalyzeManifold& manifold,
                                     const CurveSet& curves, QueryTicket* ticket) {
  GrazingOverlay out;
  for (int m = 0; m < static_cast<int>(curves.members.size()); ++m) {
    if (curves.members[m].fiber_info) {
      continue;
    }
    auto trace = ReadInspectorBoundary(input, manifold, curves.members[m].faces, m, ticket,
                                       LUMICE_AnalyzeTraceGrazingBoundariesControlled);
    out.incomplete |= trace.error != LUMICE_OK || trace.info.status != LUMICE_ANALYZE_BOUNDARY_SAMPLED;
    out.reports.push_back(std::move(trace));
  }
  return out;
}

std::string InspectorGrazingStatus(const GrazingOverlay* overlay, int kind, bool busy) {
  if (!overlay) {
    return busy ? "pending" : "unsearched / stopped";
  }
  if (overlay->incomplete) {
    return "incomplete / refused; inspect Diagnostics";
  }
  for (const auto& trace : overlay->reports) {
    for (const auto& piece : trace.pieces) {
      if (piece->arc.kind == kind && !piece->nodes.empty()) {
        return "sampled; finite aperture ignored";
      }
    }
  }
  return "none sampled (not proof of absence)";
}

bool InspectorEyeAdjacentAvailable(const InspectorInput& input) {
  return input.lamp && input.lamp->low <= 0 && input.lamp->high >= 0;
}

const char* InspectorLampNotice(const InspectorInput& input) {
  return input.lamp && input.lamp->beam_enabled ?
             "Ideal omnidirectional point source: ignores finite lamp radius, the enabled beam cone, and orientation "
             "broadening. Sampled outlines are clipped to the frozen crystal layer and observer range; no cap curves." :
             "Ideal omnidirectional point source: ignores finite lamp radius and orientation broadening. Sampled "
             "outlines are clipped to the frozen crystal layer and observer range; no cap curves.";
}

LUMICE_ErrorCode InspectorLampManifold(const InspectorInput& input, const AnalyzeViewModel& model,
                                       LUMICE_AnalyzeManifold& manifold) {
  // Sun's conservative recommendation calls a noncanonical tilt Random. Lamp API
  // also supports a fixed-tilt spinning axis: pin zenith to its mean, keep both
  // periodic azimuth/roll axes. Orientation broadening remains explicitly ignored.
  const auto& latitude = input.law.latitude;
  const bool full_latitude = FullLatitude(latitude);
  const bool full_roll = FullTurn(input.law.roll);
  if (model.EffectiveSkeleton().family == Skeleton::kRandom && !full_latitude && full_roll) {
    const auto error = LUMICE_AnalyzeManifoldFamily(2, 0, &manifold);
    if (error == LUMICE_OK) {
      manifold.axes[1].value = (90 - latitude.center) * 3.14159265358979323846 / 180;
    }
    return error;
  }
  return model.Manifold(manifold);
}

const char* InspectorLampUnavailable(const InspectorInput& input, const AnalyzeViewModel& model) {
  if (!input.lamp) {
    return "Run Analyze with a Lamp source first.";
  }
  if (input.faces.size() < 2) {
    return "Lamp Outline requires entry and exit faces (at least two faces).";
  }
  LUMICE_AnalyzeManifold manifold{};
  int dimension = 0;
  if (InspectorLampManifold(input, model, manifold) != LUMICE_OK ||
      LUMICE_AnalyzeManifoldValidate(&manifold, &dimension) != LUMICE_OK || dimension < 1 || dimension > 2) {
    return "Lamp Outline requires one or two free axes (including fixed-tilt spin); Random has three. "
           "MC Path Preview and Distance Profile remain available for a captured row.";
  }
  if (std::hypot(input.sun[0], input.sun[1]) < 0.001) {
    return "Lamp Outline is unavailable within 0.06 degrees of zenith or nadir.";
  }
  return nullptr;
}

// Adapted from GalliumBoride's 8b322c72d5. Intersect each sampled spatial chord with
// the convex slab/ball, including chords whose two endpoints are outside.
void AppendClippedLampLine(const LUMICE_AnalyzeLampLine& line, int member, const InspectorLamp& lamp,
                           std::vector<LampLine>& lines) {
  using Position = std::array<double, 3>;
  LampLine pen{ line.kind, member, line.step, line.face, {}, {} };
  const auto lift = [&] {
    if (pen.sky.size() > 1) {
      lines.push_back(std::move(pen));
    }
    pen = { line.kind, member, line.step, line.face, {}, {} };
  };
  const auto place = [&](const LUMICE_AnalyzeLampNode& n) {
    const double distance = n.distance * lamp.distance;
    return Position{ distance * n.sky[0], distance * n.sky[1], distance * n.sky[2] };
  };
  const auto finite = [](const Position& p) {
    return std::all_of(p.begin(), p.end(), [](double v) { return std::isfinite(v); });
  };
  const auto append = [&](const Position& p) {
    const double distance = std::hypot(p[0], p[1], p[2]);
    if (!(distance > std::numeric_limits<double>::min()) || !std::isfinite(distance)) {
      lift();
      return;
    }
    pen.sky.push_back({ p[0] / distance, p[1] / distance, p[2] / distance });
    pen.distance.push_back(distance);
  };
  if (!(lamp.distance > 0) || !(lamp.range > 0) || lamp.low > lamp.high) {
    return;
  }
  for (int i = 1; i < line.node_count; ++i) {
    const auto a = place(line.nodes[i - 1]), b = place(line.nodes[i]);
    if (!finite(a) || !finite(b) || line.nodes[i - 1].distance <= 0 || line.nodes[i].distance <= 0) {
      lift();
      continue;
    }
    double first = 0, last = 1;
    const Position delta{ b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    if (delta[2] == 0) {
      if (a[2] < lamp.low || a[2] > lamp.high) {
        lift();
        continue;
      }
    } else {
      const double t0 = (lamp.low - a[2]) / delta[2], t1 = (lamp.high - a[2]) / delta[2];
      first = std::max(first, std::min(t0, t1));
      last = std::min(last, std::max(t0, t1));
    }
    if (std::isfinite(lamp.range)) {
      // Normalize before squaring; the range and all positions share metric units.
      const double scale = std::max({ std::hypot(a[0], a[1], a[2]), std::hypot(b[0], b[1], b[2]), lamp.range });
      Position x{}, d{};
      double dd = 0, xd = 0, xx = 0;
      for (int k = 0; k < 3; ++k) {
        x[k] = a[k] / scale;
        d[k] = delta[k] / scale;
        dd += d[k] * d[k];
        xd += x[k] * d[k];
        xx += x[k] * x[k];
      }
      const double radius = lamp.range / scale;
      if (dd > std::numeric_limits<double>::min()) {
        const double center = -xd / dd;
        double closest2 = 0;
        for (int k = 0; k < 3; ++k) {
          const double v = x[k] + center * d[k];
          closest2 += v * v;
        }
        const double span2 = (radius * radius - closest2) / dd;
        if (span2 < 0) {
          lift();
          continue;
        }
        const double half = std::sqrt(span2);
        first = std::max(first, center - half);
        last = std::min(last, center + half);
      } else if (xx > radius * radius) {
        lift();
        continue;
      }
    }
    if (first > last) {
      lift();
      continue;
    }
    const auto between = [&](double t) {
      return Position{ a[0] + t * delta[0], a[1] + t * delta[1], a[2] + t * delta[2] };
    };
    if (first > 0) {
      lift();
    }
    if (pen.sky.empty()) {
      append(between(first));
    }
    append(between(last));
    if (last < 1) {
      lift();
    }
  }
  lift();
}

LUMICE_ErrorCode PrepareInspectorLampPaths(const InspectorInput& input, const LUMICE_AnalyzeManifold& manifold,
                                           CurveSet& out) {
  CurveSet next;
  auto error = LUMICE_AnalyzeManifoldValidate(&manifold, &next.dimension);
  std::vector<std::vector<int>> members;
  if (error == LUMICE_OK) {
    error = ExpandPhysicalMembers(input.ensemble, input.faces, input.symmetry, members);
  }
  if (error != LUMICE_OK) {
    return error;
  }
  for (auto& faces : members) {
    next.members.push_back({ std::move(faces), {}, {}, {}, 1 });
  }
  next.point_query_required = next.dimension == 3;
  out = std::move(next);
  return LUMICE_OK;
}

bool LampOverlay::PartialCoverage() const {
  return std::any_of(reports.begin(), reports.end(), [](const auto& report) {
    return report.info.unresolved > 0 || report.info.placement_continua > 0;
  });
}
std::string LampOverlay::Diagnostics() const {
  std::string text;
  for (const auto& report : reports) {
    const auto& info = report.info;
    text += "Member " + std::to_string(report.member + 1) + ": status " + BoundaryStatusName(info.status) + " (" +
            std::to_string(info.status) + "); C API error " + std::to_string(report.error) + "; unresolved " +
            std::to_string(info.unresolved) + "; placement_continua " + std::to_string(info.placement_continua) +
            "; collapsed " + std::to_string(info.collapsed) + "; evaluations " + std::to_string(info.evaluations) +
            "; globally_complete " + std::to_string(info.globally_complete) + "\n";
  }
  return text;
}

LampOverlay QueryInspectorLamp(const InspectorInput& input, const LUMICE_AnalyzeManifold& manifold,
                               const CurveSet& curves, QueryTicket* ticket) {
  LampOverlay overlay;
  if (!input.lamp) {
    return overlay;
  }
  for (int m = 0; m < static_cast<int>(curves.members.size()); ++m) {
    if (QueryTicket::ShouldStop(ticket)) {
      overlay.incomplete = true;
      break;
    }
    const auto& member = curves.members[m];
    if (member.fiber_info || member.faces.size() < 2) {
      continue;
    }
    auto& report = overlay.reports.emplace_back();
    report.member = m;
    report.info.status = LUMICE_ANALYZE_BOUNDARY_INVALID;
    Path path;
    report.error = MakePath(input, member.faces, input.refractive_index, path);
    LUMICE_AnalyzeResult* raw = nullptr;
    if (report.error == LUMICE_OK) {
      report.error = LUMICE_AnalyzeTraceLampOutlineControlled(path.get(), input.sun.data(), &manifold, nullptr,
                                                              ticket ? ticket->Control() : nullptr, &raw);
    }
    const auto source = TakeResult(raw);
    if (report.error == LUMICE_OK) {
      report.error = LUMICE_AnalyzeGetLampOutline(source.get(), &report.info);
    }
    for (int i = 0; report.error == LUMICE_OK && i < report.info.line_count; ++i) {
      LUMICE_AnalyzeLampLine line{};
      report.error = LUMICE_AnalyzeGetLampLine(source.get(), i, &line);
      if (report.error == LUMICE_OK) {
        AppendClippedLampLine(line, m, *input.lamp, overlay.lines);
      }
    }
    overlay.incomplete |= report.error != LUMICE_OK || report.info.status != LUMICE_ANALYZE_BOUNDARY_SAMPLED;
  }
  return overlay;
}

void QueryInspectorBoundaries(const InspectorInput& input, const LUMICE_AnalyzeManifold& manifold, CurveSet& curves,
                              QueryTicket* ticket) {
  curves.boundaries_attempted = true;
  if (std::count_if(std::begin(manifold.axes), std::end(manifold.axes),
                    [](const auto& axis) { return axis.free_axis != 0; }) != 2) {
    return;
  }
  for (int m = 0; m < static_cast<int>(curves.members.size()); ++m) {
    if (curves.members[m].fiber_info) {
      continue;
    }
    // Forward even a pre-stopped ticket: the controlled API owns cancelled
    // coverage, rather than treating an unsearched member as an empty sample.
    auto trace = ReadInspectorBoundary(input, manifold, curves.members[m].faces, m, ticket,
                                       LUMICE_AnalyzeTraceCorridorBoundariesControlled);
    for (const auto& piece : trace.pieces) {
      if (piece->arc.kind != LUMICE_ANALYZE_INTERNAL_TIR || piece->nodes.empty()) {
        continue;  // Walls are geometry-only, never a selectable curve or Profile input.
      }
      Curve curve;
      curve.member_index = m;
      curve.source_curve = -1;
      curve.kind = -1;  // No legacy PoseCurveKind describes a boundary TIR contour.
      curve.layer = CurveLayer::kTir;
      curve.tir = piece;
      curve.coverage.closed =
          piece->arc.ends[0] == LUMICE_ANALYZE_BOUNDARY_CLOSED && piece->arc.ends[1] == LUMICE_ANALYZE_BOUNDARY_CLOSED;
      for (const auto& node : piece->nodes) {
        curve.nodes.push_back(node.geometry);
      }
      LUMICE_AnalyzeSegment segment{};
      segment.end_idx = static_cast<int>(curve.nodes.size()) - 1;
      curve.segments.push_back(segment);
      curves.curves.push_back(std::move(curve));
    }
    curves.boundaries.push_back(std::move(trace));
  }
}

LUMICE_ErrorCode QueryInspectorDecomposition(const InspectorInput& input, LUMICE_AnalyzeDecomposition& out) {
  Path path;
  const auto error = MakePath(input, input.faces, input.refractive_index, path);
  if (error != LUMICE_OK) {
    return error;
  }
  return LUMICE_AnalyzePathDecompose(path.get(), &out);
}

NodeDetails QueryNodeDetails(const InspectorInput& input, const CurveSet& curves, int curve, int node,
                             const LUMICE_AnalyzeManifold& manifold, const ProfileSummary* profile) {
  NodeDetails out;
  const MemberTrace* member = nullptr;
  LUMICE_AnalyzeCurve source{};
  auto error = Source(curves, curve, member, source);
  Record(out, error, "Native curve");
  if (error != LUMICE_OK) {
    return out;
  }
  if (node < 0 || node >= source.node_count) {
    Record(out, LUMICE_ERR_INVALID_VALUE, "Native node selection");
    return out;
  }
  Context context;
  error = MakeContext(input, member->faces, context);
  Record(out, error, "Inspector context");
  if (error != LUMICE_OK) {
    return out;
  }
  if (profile) {
    out.profile = *profile;
  } else {
    out.notes.push_back("Profile not supplied; no curve-wide profile query performed");
  }
  Decompose(context, out);
  const auto& native = source.nodes[node];
  LUMICE_AnalyzeExpansion expansion{};
  if (source.kind != LUMICE_ANALYZE_COLLAPSED_2D || !profile ||
      (profile->context_valid && profile->main.valid && profile->main.area > 0)) {
    error = LUMICE_AnalyzeExpandNode(context.path.get(), &native, &expansion);
    Record(out, error, "Node expansion");
    if (error == LUMICE_OK) {
      out.expansion = expansion;  // recovery status remains authoritative, including refusal
    }
  }
  if (!curves.curves[curve].tir) {
    Blur(context, input, native, source.kind, out);
    Chromatic(context, input, native, source.kind, manifold, static_cast<int>(member->faces.size()), out);
  }
  return out;
}

LUMICE_ErrorCode QueryCurveDetails(const InspectorInput& input, const CurveSet& curves, int index,
                                   const LUMICE_AnalyzeManifold& manifold, CurveDetails& out, QueryTicket* ticket) {
  out = {};  // failed replacements never leave an old curve's successful payload
  const MemberTrace* member = nullptr;
  LUMICE_AnalyzeCurve source{};
  auto error = Source(curves, index, member, source);
  Record(out, error, "Native curve");
  if (error != LUMICE_OK) {
    return out.error;
  }
  Context context;
  error = MakeContext(input, member->faces, context);
  Record(out, error, "Inspector context");
  if (error != LUMICE_OK) {
    return out.error;
  }
  LUMICE_AnalyzeDecomposition decomposition{};
  error = LUMICE_AnalyzePathDecompose(context.path.get(), &decomposition);
  Record(out, error, "Path decomposition");
  if (error == LUMICE_OK) {
    out.decomposition = decomposition;
  }
  if (curves.curves[index].tir) {
    const auto& piece = *curves.curves[index].tir;
    LUMICE_AnalyzeResult* raw = nullptr;
    error =
        LUMICE_AnalyzeTirProfileControlled(context.path.get(), piece.source.get(), piece.arc.piece_index,
                                           context.density.get(), nullptr, ticket ? ticket->Control() : nullptr, &raw);
    const auto result = TakeResult(raw);
    LUMICE_AnalyzeTirProfile profile{};
    if (error == LUMICE_OK) {
      error = LUMICE_AnalyzeGetTirProfile(result.get(), &profile);
    }
    Record(out, error, "Selected TIR piece profile");
    out.spectral_requested = true;  // Reference-index only; no boundary spectral retracing.
    out.nodes.resize(source.node_count);
    out.sheet_geometry.resize(source.node_count, LUMICE_ANALYZE_SHEET_UNAVAILABLE);
    if (error == LUMICE_OK) {
      out.completed_nodes = profile.node_count;
      out.profile_stopped = profile.stop_requested != 0;
      for (int i = 0; i < profile.node_count; ++i) {
        const auto& node = profile.nodes[i];
        if (node.node_index < 0 || node.node_index >= source.node_count) {
          Record(out, LUMICE_ERR_INVALID_VALUE, "TIR native node index");
          break;
        }
        LUMICE_AnalyzeProfileNode value{};
        value.context_valid = node.context_valid;
        value.rho = node.rho;
        value.log_rho = node.log_rho;
        value.main = node.optics;
        value.geometry.status = node.geometry_status == LUMICE_ANALYZE_SHEET_AVAILABLE ? 1 : 3;
        value.geometry.inverse_normal_jacobian = node.inverse_abs_jacobian;
        out.nodes[node.node_index].profile = SummarizeProfile(value);
        out.sheet_geometry[node.node_index] = node.geometry_status;
      }
    }
    return out.error;
  }
  std::vector<ProfileSummary> profiles;
  error = ProfileCurve(curves, index, context.path.get(), context.density.get(), manifold, input.sun.data(),
                       context.wavelength_views, profiles, out.coverage);
  Record(out, error, "Curve profile");
  if (error == LUMICE_OK && profiles.size() != static_cast<std::size_t>(source.node_count)) {
    error = LUMICE_ERR_INVALID_VALUE;
    Record(out, error, "Profile/native node count mismatch");
  }
  const bool has_profiles = error == LUMICE_OK;
  out.nodes.reserve(source.node_count);
  for (int i = 0; i < source.node_count; ++i) {
    NodeDetails details;
    if (has_profiles) {
      details.profile = std::move(profiles[i]);
    }
    if (source.kind == LUMICE_ANALYZE_COLLAPSED_2D) {
      LUMICE_AnalyzeCollapsedSummary summary{};
      Record(
          out,
          LUMICE_AnalyzeGetCurveCollapsedSummary(member->source.get(), curves.curves[index].source_curve, i, &summary),
          "Collapsed summary");
      details.collapsed = summary;
    }
    Blur(context, input, source.nodes[i], source.kind, details);
    if (out.error == LUMICE_OK && details.error != LUMICE_OK) {
      out.error = details.error;
    }
    out.nodes.push_back(std::move(details));
  }
  return out.error;
}

void QueryCurveSpectrum(const InspectorInput& input, const CurveSet& curves, int index,
                        const LUMICE_AnalyzeManifold& manifold, CurveDetails& out, QueryTicket* ticket) {
  out.spectral_requested = true;
  const MemberTrace* member = nullptr;
  LUMICE_AnalyzeCurve source{};
  Context context;
  out.spectral_error = Source(curves, index, member, source);
  if (out.spectral_error == LUMICE_OK) {
    out.spectral_error = MakeContext(input, member->faces, context);
  }
  if (out.spectral_error != LUMICE_OK) {
    return;
  }
  if (!curves.curves[index].collapsed_fiber) {
    LUMICE_AnalyzeResult* raw = nullptr;
    out.spectral_error = LUMICE_AnalyzeScanCurveTirControlled(
        context.path.get(), member->source.get(), curves.curves[index].source_curve, &manifold, input.sun.data(),
        context.wavelength_views.data(), static_cast<int>(context.wavelength_views.size()),
        ticket ? ticket->Control() : nullptr, &raw);
    const auto result = TakeResult(raw);
    LUMICE_AnalyzeSpectralTir events{};
    if (out.spectral_error == LUMICE_OK) {
      out.spectral_error = LUMICE_AnalyzeGetSpectralTir(result.get(), &events);
    }
    if (out.spectral_error == LUMICE_OK) {
      out.spectral_events = Copy(events.events, events.event_count);
      out.spectral_stopped = events.stop_requested != 0;
    }
  }
}

LUMICE_ErrorCode QueryCollapsedLineDensity(const InspectorInput& input, const CurveSet& curves, int curve,
                                           const LUMICE_AnalyzeManifold& manifold, CurveDetails& out,
                                           QueryTicket* ticket, bool spectral) {
  const MemberTrace* member = nullptr;
  LUMICE_AnalyzeCurve source{};
  auto error = Source(curves, curve, member, source);
  Context context;
  if (error == LUMICE_OK) {
    error = MakeContext(input, member->faces, context, spectral);
  }
  if (error != LUMICE_OK || source.node_count != static_cast<int>(out.nodes.size())) {
    return error != LUMICE_OK ? error : LUMICE_ERR_INVALID_VALUE;
  }
  if (spectral) {
    out.spectral_integrals.resize(source.node_count);
  }
  for (int i = 0; i < source.node_count; ++i) {
    if (QueryTicket::ShouldStop(ticket)) {
      return LUMICE_OK;  // The runtime's revision fence discards cancelled partial enrichment.
    }
    LUMICE_AnalyzeResult* raw = nullptr;
    error = LUMICE_AnalyzeEvaluateCollapsedFiberControlled(
        context.path.get(), member->source.get(), curves.curves[curve].source_curve, i, context.density.get(),
        &manifold, input.sun.data(), context.wavelength_views.data(), static_cast<int>(context.wavelength_views.size()),
        ticket ? ticket->Control() : nullptr, &raw);
    const auto result = TakeResult(raw);
    LUMICE_AnalyzeCollapsedFiber fiber{};
    if (error == LUMICE_OK) {
      error = LUMICE_AnalyzeGetCollapsedFiber(result.get(), &fiber);
    }
    if (error != LUMICE_OK) {
      return error;
    }
    if (!out.nodes[i].collapsed) {
      return LUMICE_ERR_INVALID_VALUE;
    }
    if (spectral) {
      out.spectral_integrals[i] = Copy(fiber.wavelengths, fiber.wavelength_count);
    }
    auto& summary = *out.nodes[i].collapsed;
    // Enrich density only: the retained trace integral/witness remains the base curve's authority.
    summary.weighted_integral = fiber.main.weighted_integral;
    summary.line_density = fiber.main.available && !fiber.main.budget_truncated ?
                               fiber.main.line_density :
                               std::numeric_limits<double>::quiet_NaN();
    summary.density_flags = fiber.main.density_flags;
    summary.budget_truncated = summary.budget_truncated || fiber.main.budget_truncated;
    out.coverage.budget_truncated = out.coverage.budget_truncated || fiber.main.budget_truncated;
  }
  out.collapsed_density_complete = true;
  out.collapsed_spectral_complete = spectral;
  return LUMICE_OK;
}

int CollapsedSectionCursor(const CollapsedSection& section, double coordinate) {
  const auto& nodes = section.curve.nodes;
  if (nodes.empty()) {
    return -1;
  }
  const auto distance = [&](const auto& node) {
    const double delta = node.arclength - coordinate;
    return std::make_pair(std::abs(section.period > 0 ? std::remainder(delta, section.period) : delta),
                          std::abs(delta));
  };
  return static_cast<int>(std::min_element(nodes.begin(), nodes.end(),
                                           [&](const auto& a, const auto& b) { return distance(a) < distance(b); }) -
                          nodes.begin());
}

void FrameCollapsedSection(CollapsedSection& section) {
  section.curve.coverage.closed = 0;  // Base-arc coverage is not section closure.
  const int count = static_cast<int>(section.curve.nodes.size());
  const auto valid = [](const NodeDetails& detail) {
    const auto& p = detail.profile;
    return p && p->context_valid && p->main.valid;
  };
  int first = 0, last = count - 1;
  while (first < count && !valid(section.profile.nodes[first])) {
    ++first;
  }
  while (last >= first && !valid(section.profile.nodes[last])) {
    --last;
  }
  // No optical support: keep diagnostic samples rather than inventing a valid domain.
  if (first == count) {
    return;
  }
  section.curve.coverage.closed =
      section.period > 0 && count > 1 && std::all_of(section.profile.nodes.begin(), section.profile.nodes.end(), valid);
  // Full circles keep native samples; MakeInspectorPlotLayout centers their AT peak.
  bool rotate = false;
  if (section.period > 0 && first == 0 && last == count - 1) {
    double largest_gap = 0;
    for (int i = 1; i < count - 1;) {
      if (valid(section.profile.nodes[i])) {
        ++i;
        continue;
      }
      const int begin = i;
      while (i < count - 1 && !valid(section.profile.nodes[i])) {
        ++i;
      }
      const double gap = section.curve.nodes[i].arclength - section.curve.nodes[begin - 1].arclength;
      if (gap > largest_gap) {
        largest_gap = gap;
        first = i;
        last = begin - 1 + count - 1;
        rotate = true;
      }
    }
  }
  std::vector<LUMICE_AnalyzeNode> nodes;
  std::vector<NodeDetails> profiles;
  std::vector<double> weights;
  int witness = -1;
  for (int i = first; i <= last; ++i) {
    const int native = rotate ? i % (count - 1) : i;
    // The seam has two endpoint copies. Retain the exact witness copy if it is one of them.
    const int source = rotate && native == 0 && section.witness == count - 1 ? count - 1 : native;
    auto node = section.curve.nodes[source];
    node.arclength = section.curve.nodes[native].arclength + (rotate && i >= count - 1 ? section.period : 0);
    if (source == section.witness) {
      witness = static_cast<int>(nodes.size());
    }
    nodes.push_back(node);
    profiles.push_back(std::move(section.profile.nodes[source]));
    weights.push_back(section.throughput[source]);
  }
  section.curve.nodes = std::move(nodes);
  section.profile.nodes = std::move(profiles);
  section.throughput = std::move(weights);
  section.witness = witness;
  section.curve.segments = { { 0, static_cast<int>(section.curve.nodes.size()) - 1, 0 } };
}

LUMICE_ErrorCode QueryCollapsedSection(const InspectorInput& input, const CurveSet& curves, int curve, int node,
                                       const LUMICE_AnalyzeManifold& manifold, CollapsedSection& out,
                                       QueryTicket* ticket, bool spectral) {
  out = {};
  const MemberTrace* member = nullptr;
  LUMICE_AnalyzeCurve source{};
  auto error = Source(curves, curve, member, source);
  Context context;
  if (error == LUMICE_OK) {
    error = MakeContext(input, member->faces, context, spectral);
  }
  LUMICE_AnalyzeResult* raw = nullptr;
  if (error == LUMICE_OK) {
    error = LUMICE_AnalyzeEvaluateCollapsedFiberControlled(
        context.path.get(), member->source.get(), curves.curves[curve].source_curve, node, context.density.get(),
        &manifold, input.sun.data(), context.wavelength_views.data(), static_cast<int>(context.wavelength_views.size()),
        ticket ? ticket->Control() : nullptr, &raw);
  }
  const auto result = TakeResult(raw);
  LUMICE_AnalyzeCollapsedFiber fiber{};
  if (error == LUMICE_OK) {
    error = LUMICE_AnalyzeGetCollapsedFiber(result.get(), &fiber);
  }
  if (error != LUMICE_OK) {
    return error;
  }
  out.profile.spectral_requested = spectral;
  out.summary = fiber.main;
  out.wavelength_integrals = Copy(fiber.wavelengths, fiber.wavelength_count);
  out.witness = fiber.witness_index;
  out.curve = curves.curves[curve];
  out.curve.coverage.budget_truncated |= fiber.main.budget_truncated;
  out.curve.collapsed_fiber = true;
  out.curve.layer = CurveLayer::kFiber;
  out.curve.nodes.clear();
  out.curve.events.clear();
  for (int i = 0; i < fiber.sample_count; ++i) {
    LUMICE_AnalyzeCollapsedSample sample{};
    error = LUMICE_AnalyzeGetCollapsedFiberSample(result.get(), i, &sample);
    if (error != LUMICE_OK) {
      return error;
    }
    sample.node.arclength = sample.coordinate;
    if (!sample.profile.context_valid) {
      // Closed optical samples still address this queried sky fiber, not a new sky pick.
      std::copy_n(source.nodes[node].sky, 3, sample.node.sky);
    }
    out.curve.nodes.push_back(sample.node);
    NodeDetails detail;
    detail.profile = SummarizeProfile(sample.profile);
    out.profile.nodes.push_back(std::move(detail));
    out.throughput.push_back(sample.weight);
  }
  out.curve.segments = { { 0, fiber.sample_count - 1, 0 } };
  if (fiber.sample_count > 1) {
    const auto& first = out.curve.nodes.front();
    const auto& last = out.curve.nodes.back();
    constexpr double kPeriod = 2 * 3.14159265358979323846;
    // Reject finite/clipped domains and nonclosing charts: a periodic manifold axis alone is insufficient.
    const bool periodic_axis =
        std::any_of(manifold.axes, manifold.axes + 3, [](const auto& axis) { return axis.free_axis && axis.periodic; });
    const auto endpoint_valid = [](const NodeDetails& detail) {
      return detail.profile && detail.profile->context_valid && detail.profile->main.valid;
    };
    const bool closed =
        endpoint_valid(out.profile.nodes.front()) && endpoint_valid(out.profile.nodes.back()) &&
        std::equal(first.pose, first.pose + 9, last.pose, [](double a, double b) { return std::abs(a - b) <= 1e-10; });
    if (periodic_axis && closed && std::abs(last.arclength - first.arclength - kPeriod) <= 1e-10) {
      out.period = kPeriod;
    }
  }
  FrameCollapsedSection(out);
  if (out.summary.budget_truncated) {
    out.curve.coverage.closed = 0;
  }
  out.profile.coverage = out.curve.coverage;
  return LUMICE_OK;
}

}  // namespace presenter
}  // namespace lumice
