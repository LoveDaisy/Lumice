#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "presenter/lamp_preview.hpp"

namespace lumice::presenter {

enum class LampDistanceMetric { kContributionPerMeter, kYPerMeter, kFraction, kEnergy, kPathPercentPerMeter };
struct LampDistancePoint {
  double lower_m, upper_m, y_per_m, contribution_per_m, standard_error_per_m;
  LUMICE_LampMass mass;
  double fraction_per_m = std::numeric_limits<double>::quiet_NaN();
  double fraction_standard_error_per_m = std::numeric_limits<double>::quiet_NaN();
};
struct LampDistanceProfile {
  std::vector<LampDistancePoint> interior;
  LUMICE_LampDistanceBin lower_tail{}, upper_tail{};
  LUMICE_LampQuerySummary summary{};
  LampQuerySlice reference_slice;
  bool available = false;
};
// Invariant data for one Whole Sky path capture and display-edge set. Neither
// physical selection nor axis is a construction input. No C query owner survives.
struct LampPathReference {
  std::array<LampDistanceProfile, 2> profiles;
  LUMICE_LampQuerySummary summary{};
  std::vector<double> sky_per_sr;
  double sky_max_per_sr = std::numeric_limits<double>::quiet_NaN();
  LUMICE_ErrorCode error = LUMICE_OK;
  const LampDistanceProfile& Profile(LampDistanceScale scale) const {
    return profiles[scale == LampDistanceScale::kLinear ? 0 : 1];
  }
  SkyRasterLayer Layer() const;
};
LampPathReference MakeLampPathReference(const SelectedLampCapture& capture, const std::vector<double>& edges,
                                        const LUMICE_QueryControl* control,
                                        const std::vector<LUMICE_LampSelectionPlane>& planes = {});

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
// Translate the original interval in axis space, clamping the whole interval at plot edges.
LampQuerySlice TranslateLampDistance(const LampQuerySlice& slice, double origin_m, double current_m,
                                     std::array<double, 2> bounds, LampDistanceScale scale);
std::string LampDistanceNumber(double value);
LampQuerySlice ResetLampDistanceBrush(LampQuerySlice slice);
LampQuerySlice ComplementLampDistance(LampQuerySlice slice, bool complement);
const char* LampPrecisionLabel(LUMICE_LampPrecision precision);
std::vector<std::string> LampDistanceReadouts(const LUMICE_LampQuerySummary& summary);
std::string LampDistanceMassText(const LUMICE_LampMass& mass);

}  // namespace lumice::presenter
