#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "presenter/lamp_preview.hpp"

namespace lumice::presenter {

enum class LampDistanceMetric { kContributionPerMeter, kYPerMeter, kFraction, kEnergy };
enum class LampDistanceScale { kLinear, kLog };
struct LampDistancePoint {
  double lower_m, upper_m, y_per_m, contribution_per_m, standard_error_per_m;
  LUMICE_LampMass mass;
};
struct LampDistanceProfile {
  std::vector<LampDistancePoint> interior;
  LUMICE_LampDistanceBin lower_tail{}, upper_tail{};
  LUMICE_LampQuerySummary summary{};
  LampQuerySlice reference_slice;
  bool available = false;
};
struct LampDistanceValue {
  double value, standard_error;
};
LampDistanceProfile MakeLampDistanceProfile(const LUMICE_LampDistanceBin* bins, std::size_t count,
                                            const LUMICE_LampQuerySummary& summary);
LampDistanceValue DistanceValue(const LampDistancePoint& point, LampDistanceMetric metric);
const char* DistanceMetricLabel(LampDistanceMetric metric);
double LampDistancePlotMaximum(const LampDistanceProfile& profile, LampDistanceMetric metric);
std::optional<std::array<double, 2>> LampDistanceAxisRange(const LampDistanceProfile& profile, LampDistanceScale scale);
// Physical domain is [0,+infinity); reset restores it, independently of display edges.
// Reverse drags are sorted, negative bounds clamped, NaN edits leave the slice unchanged.
LampQuerySlice BrushLampDistance(LampQuerySlice slice, double lower_m, double upper_m);
LampQuerySlice ResetLampDistanceBrush(LampQuerySlice slice);
LampQuerySlice ComplementLampDistance(LampQuerySlice slice, bool complement);
const char* LampPrecisionLabel(LUMICE_LampPrecision precision);
std::vector<std::string> LampDistanceReadouts(const LUMICE_LampQuerySummary& summary);
std::string LampDistanceMassText(const LUMICE_LampMass& mass);

}  // namespace lumice::presenter
