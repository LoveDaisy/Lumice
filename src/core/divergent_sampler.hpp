#ifndef LUMICE_CORE_DIVERGENT_SAMPLER_HPP_
#define LUMICE_CORE_DIVERGENT_SAMPLER_HPP_

#include <array>

#include "core/axis_pose_density.hpp"
#include "core/lat_lut.hpp"
#include "core/random.hpp"
#include "core/scene_values.hpp"
#include "core/shared/divergent_shared.h"

namespace lumice {

// Space 2 only. Space 1's tracer hands over a body-frame event, never a segment-history index.
// Reuses each event a small fixed number of times without exposing numerical knobs in the scene.
class DivergentEventSampler {
 public:
  static constexpr int kReuse = divergent::kReuse;
  struct Samples {
    std::array<divergent::Placement, 2 * kReuse> placements{};
    int count = 0;
  };
  struct Provenance {
    std::array<divergent::LampPoint, 2 * kReuse> sources{};
    std::array<int, 2 * kReuse> reuse{};
    std::array<int, 2 * kReuse> branch{};
  };
  DivergentEventSampler(const LampParam& lamp, const AxisDistribution& axis);
  // Pose draws also use RandomNumberGenerator::GetInstance(); seed both streams for replay.
  Samples Sample(divergent::Event event, RandomNumberGenerator& rng, Provenance* provenance = nullptr) const;
  bool HasBeam() const { return beam_.enabled; }
  divergent::Sampler Kind() const { return kind_; }

 private:
  divergent::Lamp lamp_;
  divergent::Beam beam_;
  divergent::Medium medium_;
  divergent::Sampler kind_;
  AxisDistribution proposal_axis_;
  AxisPoseDensity density_;
  const LatLut* lat_lut_ = nullptr;  // Process-lifetime shared cache, never owned here.
};

}  // namespace lumice
#endif  // LUMICE_CORE_DIVERGENT_SAMPLER_HPP_
