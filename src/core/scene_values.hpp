#ifndef LUMICE_CORE_SCENE_VALUES_HPP_
#define LUMICE_CORE_SCENE_VALUES_HPP_

#include <cstddef>
#include <optional>
#include <variant>
#include <vector>

#include "core/crystal_param.hpp"
#include "util/illuminant_type.hpp"
namespace lumice {

// Every field carries a default so that a partially filled `SunParam` is a well-defined value
// rather than an uninitialized read. The zeros are the same bytes `SunParam p{}` (the JSON
// decoder's starting point) already produced, so no default changed; what changed is that
// `SunParam s; s.altitude_ = x;` no longer leaves `azimuth_` holding whatever the stack held.
// That shape put a NaN into the annotation layer's sun direction, whose normalizer then fell
// back to the zenith and moved a whole family of circles — intermittently, since it depended
// on the previous frame's residue.
struct SunParam {
  float altitude_{};  // Degree
  float azimuth_{};   // Degree
  float diameter_{};  // Degree
};

struct WlParam {
  float wl_;
  float weight_;
};

using SpectrumConfig = std::variant<std::vector<WlParam>, IlluminantType>;

struct LampBeam {
  float half_angle_{};  // Degrees, strictly between 0 and 180
  float tilt_{};        // Degrees from downward vertical
  float azimuth_{};     // Degrees, 0 towards observer, +90 to observer's right
};

struct LampParam {
  float altitude_{};            // Degrees
  float azimuth_{};             // Degrees
  float distance_{};            // Common length unit, > radius
  float radius_{};              // Uniform-volume sphere, 0 = point
  float range_{};               // Observer-centered medium radius, 0 = unbounded
  std::optional<float> z_min_;  // Observer-relative heights
  std::optional<float> z_max_;
  float extinction_{};            // Inverse length
  std::optional<LampBeam> beam_;  // Absent = omnidirectional
};

// Solver participation is independent of the stored document's layer topology.
inline size_t ActiveScatteringLayerCount(bool finite_distance, size_t configured_count) {
  return finite_distance && configured_count > 0 ? 1 : configured_count;
}

struct LightSourceConfig {
  SunParam param_;  // Solar geometry; retained for existing solar consumers.
  SpectrumConfig spectrum_;
  std::optional<LampParam> lamp_;  // Present selects finite-distance geometry, never a solar disk.
};


using CrystalParam = std::variant<PrismCrystalParam, PyramidCrystalParam>;

struct CrystalConfig {
  IdType id_;
  CrystalParam param_;
  AxisDistribution axis_;
};


}  // namespace lumice

#endif  // LUMICE_CORE_SCENE_VALUES_HPP_
