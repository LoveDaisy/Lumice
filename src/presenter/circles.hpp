#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <locale>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "presenter/scene_constants.hpp"
#include "util/annotation_line_width.hpp"

namespace lumice::gui {

enum class AngularDistFamily { kSun, kView, kAntisolar, kAnthelion, kSubsun, kCount };
struct CircleSpec {
  AngularDistFamily family;
  const char* name;
  const char* id;
  int marker;  // -1: camera forward, not a sky marker
  std::string Key(const char* suffix) const { return std::string("overlay_") + id + "_" + suffix; }
  std::string AnglesKey() const {
    return family == AngularDistFamily::kSun ? "overlay_sun_circle_angles" : Key("angles");
  }
};
inline constexpr std::array<CircleSpec, static_cast<size_t>(AngularDistFamily::kCount)> kCircleSpecs{ {
    { AngularDistFamily::kSun, "Sun", "sun_circles", kDocumentMarkerSun },
    { AngularDistFamily::kView, "Lens Center", "view_dist", -1 },
    { AngularDistFamily::kAntisolar, "Antisolar", "antisolar_dist", kDocumentMarkerAntisolar },
    { AngularDistFamily::kAnthelion, "Anthelion", "anthelion_dist", kDocumentMarkerAnthelion },
    { AngularDistFamily::kSubsun, "Subsun", "subsun_dist", kDocumentMarkerSubsun },
} };
static_assert(
    [] {
      for (size_t i = 0; i < kCircleSpecs.size(); ++i)
        if (static_cast<size_t>(kCircleSpecs[i].family) != i)
          return false;
      return true;
    }(),
    "Circle table must follow family order");
inline constexpr const CircleSpec& CircleInfo(AngularDistFamily f) {
  return kCircleSpecs[static_cast<size_t>(f)];
}
template <class T>
struct ByCenter {
  std::array<T, kCircleSpecs.size()> values{};
  T& operator[](AngularDistFamily family) { return values[static_cast<size_t>(family)]; }
  const T& operator[](AngularDistFamily family) const { return values[static_cast<size_t>(family)]; }
};
struct CircleGroup {
  bool line = false;
  bool label = false;
  std::vector<float> angles;
  float color[3]{ 1, 0.9f, 0.3f };
  float alpha = 0.5f;
  float width_px = kDefaultStrokePx;
};
using CircleGroups = ByCenter<CircleGroup>;
inline CircleGroups DefaultCircles() {
  CircleGroups groups;
  // Sky markers share starting radii and presets for comparing the same angles about different
  // directions. Lens Center keeps its separate optical-axis set.
  groups[AngularDistFamily::kSun].angles = { 22, 46 };
  groups[AngularDistFamily::kView] = { false, false, { 22, 46, 90 }, { 0.4f, 0.9f, 1 } };
  groups[AngularDistFamily::kAntisolar] = { false, false, { 22, 46 }, { 1, 0.5f, 0.6f } };
  groups[AngularDistFamily::kAnthelion] = { false, false, { 22, 46 }, { 0.6f, 0.9f, 0.45f } };
  groups[AngularDistFamily::kSubsun] = { false, false, { 22, 46 }, { 0.8f, 0.65f, 1 } };
  return groups;
}
constexpr double kAngularDistCircleDuplicateEpsilonDeg = 0.01;
inline auto MatchingCircle(const std::vector<float>& angles, float value) {
  return std::find_if(angles.begin(), angles.end(), [value](float a) {
    // The band is open: a decimal gap of exactly 0.01 must survive at every radius.
    // Each rounded float represents up to half the spacing to its adjacent float.
    // Merge only if even the outer edges of those rounding intervals are inside.
    const auto [lo, hi] = std::minmax(a, value);
    const double gap = static_cast<double>(hi) - lo;
    if (gap >= kAngularDistCircleDuplicateEpsilonDeg)
      return false;
    const double outer_gap =
        static_cast<double>(std::nextafter(hi, std::numeric_limits<float>::infinity())) - std::nextafter(lo, 0.f);
    return (gap + outer_gap) * 0.5 < kAngularDistCircleDuplicateEpsilonDeg;
  });
}
inline bool AngularDistCircleAlreadyPresent(const std::vector<float>& angles, float value) {
  return MatchingCircle(angles, value) != angles.end();
}
inline bool AngularDistCirclesAtLimit(size_t n) {
  return n >= kMaxAnnotationCircles;
}
// Legacy document repair only. Interactive input must not silently change the requested angle.
inline float ClampAngularDistCircleAngle(float angle) {
  return std::clamp(angle, 0.1f, 180.f);
}
enum class CircleResult { kApplied, kDuplicate, kInvalid, kMultipleValues, kPresetConflict, kFull };
inline const char* CircleFeedback(CircleResult result) {
  switch (result) {
    case CircleResult::kDuplicate:
      return "Already set (less than 0.01 deg apart).";
    case CircleResult::kInvalid:
      return "Enter angles from 0.1 to 180 deg.";
    case CircleResult::kMultipleValues:
      return "Replace one angle at a time. Paste lists in Add.";
    case CircleResult::kPresetConflict:
      return "Preset too close to a custom angle (under 0.01 deg). Edit or remove that angle first.";
    case CircleResult::kFull: {
      static const auto message = std::to_string(kMaxAnnotationCircles) + " angles max. Remove one first.";
      return message.c_str();
    }
    case CircleResult::kApplied:
      return "";
  }
  return "";
}
inline CircleResult InsertCircle(std::vector<float>& angles, float value) {
  if (!(value >= 0.1f && value <= 180.f))
    return CircleResult::kInvalid;
  if (AngularDistCircleAlreadyPresent(angles, value))
    return CircleResult::kDuplicate;
  if (AngularDistCirclesAtLimit(angles.size()))
    return CircleResult::kFull;
  angles.insert(std::lower_bound(angles.begin(), angles.end(), value), value);
  return CircleResult::kApplied;
}
inline CircleResult RemoveCircle(std::vector<float>& angles, size_t index) {
  if (index >= angles.size())
    return CircleResult::kInvalid;
  angles.erase(angles.begin() + static_cast<std::ptrdiff_t>(index));
  return CircleResult::kApplied;
}
// Only the exact preset owns a checkmark. Its open duplicate band can contain
// two mutually distinct custom angles, neither of which a toggle may remove.
inline auto ExactPreset(const std::vector<float>& angles, float value) {
  return std::find(angles.begin(), angles.end(), value);
}
inline CircleResult ToggleCircle(std::vector<float>& angles, float value) {
  const auto it = ExactPreset(angles, value);
  if (it != angles.end())
    return RemoveCircle(angles, static_cast<size_t>(it - angles.begin()));
  const auto result = InsertCircle(angles, value);
  return result == CircleResult::kDuplicate ? CircleResult::kPresetConflict : result;
}
// One transaction: invalid/overfull pastes never commit a prefix. Ignore repeats, reporting them.
inline CircleResult EditCircles(std::vector<float>& angles, std::string text, int replace = -1) {
  auto next = angles;
  if (replace >= 0 && RemoveCircle(next, static_cast<size_t>(replace)) != CircleResult::kApplied)
    return CircleResult::kInvalid;
  for (char& c : text)
    if (c == ',' || c == ';')
      c = ' ';
  std::istringstream input(text);
  input.imbue(std::locale::classic());
  std::string token;
  int count = 0;
  bool duplicate = false;
  while (input >> token) {
    if (++count > 1 && replace >= 0)
      return CircleResult::kMultipleValues;
    const std::string degree = "\xc2\xb0";
    if (token.size() >= 2 && token.compare(token.size() - 2, 2, degree) == 0)
      token.resize(token.size() - 2);
    std::istringstream number(token);
    number.imbue(std::locale::classic());
    float value;
    if (!(number >> value) || !number.eof())
      return CircleResult::kInvalid;
    const auto result = InsertCircle(next, value);
    if (result == CircleResult::kDuplicate && replace < 0)
      duplicate = true;
    else if (result != CircleResult::kApplied)
      return result;
  }
  if (!count)
    return CircleResult::kInvalid;
  angles = std::move(next);
  return duplicate ? CircleResult::kDuplicate : CircleResult::kApplied;
}
struct CircleEditorView {
  std::array<float, 4> presets;
  size_t count;
  bool full;
  std::array<bool, 4> selected{};
};
inline CircleEditorView DescribeCircles(AngularDistFamily f, const std::vector<float>& angles) {
  CircleEditorView view{ { 9, 22, 28, 46 }, 4, AngularDistCirclesAtLimit(angles.size()) };
  if (f == AngularDistFamily::kView) {
    view.presets = { 22, 46, 90 };
    view.count = 3;
  }
  for (size_t i = 0; i < view.count; ++i)
    view.selected[i] = ExactPreset(angles, view.presets[i]) != angles.end();
  return view;
}
}  // namespace lumice::gui
