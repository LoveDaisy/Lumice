#include "presenter/lamp_distance_profile.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace lumice::presenter {
namespace {
std::string Number(double value) {
  if (!std::isfinite(value)) {
    return "unavailable";
  }
  std::ostringstream out;
  out << std::setprecision(5) << value;
  return out.str();
}
std::string Ratio(const LUMICE_LampRatio& ratio) {
  return Number(ratio.value) + "; SE " + Number(ratio.standard_error) + "; " + LampPrecisionLabel(ratio.precision) +
         "; replications " + std::to_string(ratio.replications) + ", useful " +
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
      out.interior.push_back(
          { bin.lower_m, bin.upper_m, bin.y_per_m, bin.contribution_per_m, bin.standard_error_per_m, bin.mass });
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
      const double error = std::isfinite(value.standard_error) ? std::max(0.0, value.standard_error) : 0;
      maximum = std::max(maximum, value.value + error);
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
  return "Y " + Number(mass.y) + "; events " + std::to_string(mass.events) + "; fraction " + Ratio(mass.fraction);
}
std::vector<std::string> LampDistanceReadouts(const LUMICE_LampQuerySummary& summary) {
  std::vector<std::string> out{
    "Single-layer CPU sampling; not a full Render decomposition.",
    "Coverage: Whole Sky in the frozen scene; finite sampling does not certify convergence or physical zero.",
    "SE uses independent replications, including failed roots; asymptotic, not a confidence bound.",
    "Exposure " + Number(summary.exposure) + "; roots " + std::to_string(summary.initialized_roots) + "/" +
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
