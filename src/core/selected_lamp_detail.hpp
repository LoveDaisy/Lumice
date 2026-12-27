#ifndef LUMICE_CORE_SELECTED_LAMP_DETAIL_HPP_
#define LUMICE_CORE_SELECTED_LAMP_DETAIL_HPP_

#include "core/selected_lamp.hpp"

namespace lumice {

struct SelectedLampScope {
  uint64_t capture = 0;
  uint64_t generation = 0;
};

enum class SelectedLampDetailStatus {
  kReady,
  kStaleIdentity,
  kScopeMismatch,
  kUnavailable,
  kCancelled,
  kInconsistent,
};

// Body-frame interface, in normalized simulator shape units. Directions are
// propagation directions immediately before/after this interface. Polygon is
// the production plane index; label is the literal physical face number.
struct SelectedLampCrossing {
  divergent::Vec3 point{}, normal{}, incoming{}, outgoing{};
  size_t polygon = 0;
  IdType label = kInvalidId;
  bool reflected = false;
  float incoming_weight = 0, outgoing_weight = 0;
};

// Self-contained bounded value, with no borrowed array references. On failure
// only status is meaningful; no partial polyline is published. Position/source
// retain the original world length unit and original observer, never a camera.
// Local geometry has NO physical metric scale. For illustration only a consumer
// may draw X + drawing_scale * pose * body_point, explicitly labelling that scale.
// Such a drawing is not a finite-size world optical path (the sampler places
// the entire optical event at X).
struct SelectedLampDetail {
  SelectedLampDetailStatus status = SelectedLampDetailStatus::kUnavailable;
  SelectedLampIdentity identity{};
  SelectedLampScope scope{};
  IdType crystal_id = kInvalidId;
  SelectedLampEvent event{};
  SelectedLampOptical optical{};
  SelectedLampGeometry geometry{};
  SelectedLampBatch batch{};
  SelectedLampEntry entry{};
  std::array<double, 3> observer{}, position{}, source{};
  divergent::Vec3 incident{}, outgoing{};  // Original world propagation directions.
  std::array<SelectedLampCrossing, kMaxHits> crossings{};
  size_t count = 0;
};

// O(1) event/optical/geometry access, O(log(entries) + hits * faces) recovery;
// <= kMaxHits interfaces and kCrystalGeomMaxFaces planes. No RNG, resampling,
// heap allocation, scene rerun or retained cache. Polls cancel at every hit and
// immediately before publication. Scope must come from the submitting capture.
SelectedLampDetail RecoverSelectedLampDetail(const SelectedLampResult& result, SelectedLampIdentity id,
                                             SelectedLampScope expected, const std::atomic<bool>* cancel = nullptr);

// Worker-facing lookup. Expired backing returns Unavailable; a successful lock
// pins the immutable result until recovery finishes, even if its view is retired.
SelectedLampDetail InspectSelectedLamp(const std::weak_ptr<const SelectedLampResult>& result, SelectedLampIdentity id,
                                       SelectedLampScope expected, const std::atomic<bool>* cancel = nullptr);

}  // namespace lumice
#endif
