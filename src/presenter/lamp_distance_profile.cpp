#include "presenter/lamp_distance_profile.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace lumice::presenter {
SkyRasterLayer LampPathReference::Layer() const {
  SkyRasterLayer layer;
  layer.layout = SkyRasterLayout::kEqualSolidAngleAtlas;
  layer.pixels = sky_per_sr.data();
  layer.pixel_count = sky_per_sr.size();
  layer.width = 256;
  layer.height = 128;
  layer.identity = this;
  layer.revision = summary.run;
  layer.valid = error == LUMICE_OK && summary.status == LUMICE_LAMP_QUERY_COMPLETE && summary.has_estimate;
  return layer;
}
LampPathReference MakeLampPathReference(const SelectedLampCapture& capture, const std::vector<double>& edges,
                                        const LUMICE_QueryControl* control,
                                        const std::vector<LUMICE_LampSelectionPlane>& planes) {
  // Two small projections and one scalar atlas survive; no query owner is retained.
  constexpr std::size_t kMaximumPoints = 1024;
  static_assert(2 * kMaximumPoints * sizeof(LampDistancePoint) + 256 * 128 * sizeof(double) +
                    sizeof(LampPathReference) + 2 * 1024 * sizeof(double) <
                LampPreview::kReferenceBytes);
  LampPathReference out;
  for (std::size_t axis = 0; axis < out.profiles.size(); ++axis) {
    LampQuerySlice full;
    full.planes = planes;
    full.distance_edges_m = edges;
    full.distance_scale = axis == 0 ? LampDistanceScale::kLinear : LampDistanceScale::kLog;
    // Explicit edges are identical on both axes: copy the projection, not another reduction.
    if (axis == 1 && !edges.empty()) {
      out.profiles[axis] = out.profiles[0];
      out.profiles[axis].reference_slice = full;
      break;
    }
    const auto query = ReduceSelectedLamp(capture, full, control);
    out.error = query.error;
    out.summary = query.summary;
    if (out.error != LUMICE_OK || query.summary.status != LUMICE_LAMP_QUERY_COMPLETE || !query.summary.has_estimate) {
      return out;
    }
    out.profiles[axis] = MakeLampDistanceProfile(query.bins, query.bin_count, query.summary);
    out.profiles[axis].reference_slice = full;
    if (axis == 0 && query.atlas.sky_per_sr) {
      out.sky_per_sr.assign(query.atlas.sky_per_sr, query.atlas.sky_per_sr + query.atlas.count);
      for (double value : out.sky_per_sr) {
        if (std::isfinite(value) && value >= 0) {
          out.sky_max_per_sr = std::isnan(out.sky_max_per_sr) ? value : std::max(out.sky_max_per_sr, value);
        }
      }
    }
  }
  return out;
}

std::string LampDistanceNumber(double value) {
  if (!std::isfinite(value)) {
    return "unavailable";
  }
  std::ostringstream out;
  out << std::setprecision(5) << value;
  return out.str();
}
namespace {
std::string Ratio(const LUMICE_LampRatio& ratio) {
  return LampDistanceNumber(ratio.value) + "; SE " + LampDistanceNumber(ratio.standard_error) + "; " +
         LampPrecisionLabel(ratio.precision) + "; replications " + std::to_string(ratio.replications) + ", useful " +
         std::to_string(ratio.useful_replications) + ", other-side useful " +
         std::to_string(ratio.complement_useful_replications);
}
}  // namespace
LampDistanceProfile MakeLampDistanceProfile(const LUMICE_LampDistanceBin* bins, std::size_t count,
                                            const LUMICE_LampQuerySummary& summary) {
  LampDistanceProfile out;
  out.summary = summary;
  if (!bins || count < 2 || summary.status != LUMICE_LAMP_QUERY_COMPLETE || !summary.has_estimate) {
    return out;
  }
  out.lower_tail = bins[0];
  out.upper_tail = bins[count - 1];
  for (std::size_t i = 1; i + 1 < count; ++i) {
    const auto& bin = bins[i];
    if (std::isfinite(bin.lower_m) && std::isfinite(bin.upper_m) && bin.lower_m >= 0 && bin.upper_m > bin.lower_m) {
      out.interior.push_back({ bin.lower_m, bin.upper_m, bin.y_per_m, bin.contribution_per_m, bin.standard_error_per_m,
                               bin.mass, bin.mass.fraction.value / (bin.upper_m - bin.lower_m),
                               bin.mass.fraction.standard_error / (bin.upper_m - bin.lower_m) });
    }
  }
  out.available = true;
  return out;
}
LampDistanceValue DistanceValue(const LampDistancePoint& point, LampDistanceMetric metric) {
  const double unavailable = std::numeric_limits<double>::quiet_NaN();
  switch (metric) {
    case LampDistanceMetric::kContributionPerMeter:
      return { point.contribution_per_m, point.standard_error_per_m };
    case LampDistanceMetric::kYPerMeter:
      return { point.y_per_m, unavailable };  // No raw-Y standard error is supplied by the producer.
    case LampDistanceMetric::kFraction:
      return { point.mass.fraction.value, point.mass.fraction.standard_error };
    case LampDistanceMetric::kEnergy:
      return { point.mass.y, unavailable };
    case LampDistanceMetric::kPathPercentPerMeter:
      return { 100 * point.fraction_per_m, 100 * point.fraction_standard_error_per_m };
  }
  return { unavailable, unavailable };
}
std::optional<std::array<double, 2>> LampDistanceAxisRange(const LampDistanceProfile& profile,
                                                           LampDistanceScale scale) {
  if (profile.interior.empty() || (scale == LampDistanceScale::kLog && profile.interior.front().lower_m <= 0)) {
    return std::nullopt;
  }
  return std::array<double, 2>{ profile.interior.front().lower_m, profile.interior.back().upper_m };
}
double LampDistancePlotMaximum(const LampDistanceProfile& profile, LampDistanceMetric metric) {
  double maximum = 0;
  for (const auto& bin : profile.interior) {
    const auto value = DistanceValue(bin, metric);
    if (std::isfinite(value.value)) {
      maximum = std::max(maximum, value.value);
    }
  }
  return maximum > 0 ? maximum * 1.1 : 1;
}
const char* DistanceMetricLabel(LampDistanceMetric metric) {
  switch (metric) {
    case LampDistanceMetric::kContributionPerMeter:
      return "Contribution / m";
    case LampDistanceMetric::kYPerMeter:
      return "Raw Y / m";
    case LampDistanceMetric::kFraction:
      return "Bin fraction";
    case LampDistanceMetric::kEnergy:
      return "Bin energy (raw Y)";
    case LampDistanceMetric::kPathPercentPerMeter:
      return "Path % / m";
  }
  return "Unavailable";
}
LampQuerySlice BrushLampDistance(LampQuerySlice slice, double lower_m, double upper_m) {
  if (std::isnan(lower_m) || std::isnan(upper_m)) {
    return slice;
  }
  if (lower_m > upper_m) {
    std::swap(lower_m, upper_m);
  }
  lower_m = std::max(0.0, lower_m);
  upper_m = std::max(0.0, upper_m);
  if (std::isfinite(lower_m) && upper_m > lower_m) {
    slice.lower_m = lower_m;
    slice.upper_m = upper_m;
  }
  return slice;
}
LampQuerySlice TranslateLampDistance(const LampQuerySlice& slice, double origin_m, double current_m,
                                     std::array<double, 2> bounds, LampDistanceScale scale) {
  const bool log = scale == LampDistanceScale::kLog;
  if (!std::isfinite(slice.upper_m) || slice.lower_m < bounds[0] || slice.upper_m > bounds[1] ||
      (log && (slice.lower_m <= 0 || origin_m <= 0 || current_m <= 0))) {
    return slice;
  }
  const auto axis = [log](double x) { return log ? std::log(x) : x; };
  const auto meters = [log](double x) { return log ? std::exp(x) : x; };
  const double lower = axis(slice.lower_m), upper = axis(slice.upper_m);
  const double minimum = axis(bounds[0]) - lower, maximum = axis(bounds[1]) - upper;
  const double delta = std::clamp(axis(current_m) - axis(origin_m), minimum, maximum);
  auto out = slice;
  // Exact endpoint snaps keep an exp/log roundoff from putting the next press outside the plot.
  out.lower_m = delta == minimum ? bounds[0] : meters(lower + delta);
  out.upper_m = delta == maximum ? bounds[1] : meters(upper + delta);
  return out;
}
LampQuerySlice ResetLampDistanceBrush(LampQuerySlice slice) {
  slice.lower_m = 0;
  slice.upper_m = std::numeric_limits<double>::infinity();
  slice.complement = false;
  return slice;
}
LampQuerySlice ComplementLampDistance(LampQuerySlice slice, bool complement) {
  slice.complement = complement;
  return slice;
}
const char* LampPrecisionLabel(LUMICE_LampPrecision precision) {
  switch (precision) {
    case LUMICE_LAMP_PRECISION_UNAVAILABLE:
      return "unavailable denominator";
    case LUMICE_LAMP_PRECISION_NO_USEFUL_SAMPLES:
      return "no useful samples";
    case LUMICE_LAMP_PRECISION_FEW_REPLICATIONS:
      return "few replications";
    case LUMICE_LAMP_PRECISION_ESTIMATED:
      return "estimated SE";
  }
  return "unknown precision";
}
std::string LampDistanceMassText(const LUMICE_LampMass& mass) {
  return "Y " + LampDistanceNumber(mass.y) + "; events " + std::to_string(mass.events) + "; fraction " +
         Ratio(mass.fraction);
}
std::vector<std::string> LampDistanceReadouts(const LUMICE_LampQuerySummary& summary) {
  std::vector<std::string> out{
    "Single-layer CPU sampling; not a full Render decomposition.",
    "Coverage: Whole Sky in the frozen scene; finite sampling does not certify convergence or physical zero.",
    "SE uses independent replications, including failed roots; asymptotic, not a confidence bound.",
    "Exposure " + LampDistanceNumber(summary.exposure) + "; roots " + std::to_string(summary.initialized_roots) + "/" +
        std::to_string(summary.attempted_roots) + " initialized/attempted"
  };
  if (summary.status != LUMICE_LAMP_QUERY_COMPLETE || !summary.has_estimate) {
    out.emplace_back("Estimate unavailable (query incomplete or no useful emitted exposure).");
    return out;
  }
  out.emplace_back("Selected: " + LampDistanceMassText(summary.selected));
  out.emplace_back("Selected contribution: " + Ratio(summary.selected.contribution));
  out.emplace_back("Other side: " + LampDistanceMassText(summary.complement));
  out.emplace_back("ROI: " + LampDistanceMassText(summary.roi));
  if (summary.identities_capped) {
    out.emplace_back("Identity detail capped; aggregate masses remain available.");
  }
  return out;
}
}  // namespace lumice::presenter
