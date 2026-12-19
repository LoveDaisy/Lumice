#ifndef CONFIG_COLOR_CLASS_TABLE_H_
#define CONFIG_COLOR_CLASS_TABLE_H_

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/shared/color_assignment.h"

namespace lumice {

struct ColorGateTable;
struct RaypathColorConfig;
struct SceneConfig;

void CompileSpecificity(const SceneConfig& scene, const ColorGateTable& gates, unsigned populations,
                        ColorProgram& program);

enum class ColorClassCombine { kAny, kAll };

// One runtime color class: an RGB, a boolean combine over the flat member-bits
// set, and per-class display-time visibility. `member_bits_` is the OR-union
// of each ref's resolved bits (task-339.2 plan §4.1). Predicate against a
// per-ray component mask (task-339.3 will consume this):
//   any: (ray_mask & member_bits_) != 0
//   all: (ray_mask & member_bits_) == member_bits_
struct ColorClass {
  float color_[3]{};
  ColorClassCombine combine_ = ColorClassCombine::kAny;
  bool visible_ = true;
  bool solo_ = false;
  uint64_t member_bits_ = 0;
  // Display-time drawing priority (task-342.2). NOT the vector position in classes_ — the
  // compositor sorts by z_order_ ascending (lower draws first, hence lower wins in painter
  // occlusion + dominant ties) BUT continues to index the RenderConsumer's per-class Y-lanes
  // by the original vector position, keeping the accumulator's lane-to-class binding
  // untouched. BuildColorClassTable defaults z_order_ to the vector position, so a config
  // with no explicit z-order draws in list order — identical to pre-342.2 behavior. Not
  // structural; NeedsRebuild ignores this field along with color_/visible_/solo_.
  int z_order_ = 0;
};

// Class order fixes Y lane indices, not display order. Legacy classes match
// via member_bits_ and combine_; for exclusive rules only program_ is
// authoritative (the union of member bits cannot encode grouped DNF).
struct ColorClassTable {
  std::vector<ColorClass> classes_;
  uint64_t referenced_mask_ = 0;
  ColorProgram program_{};
  bool natural_ = true;  // Display only: never disables accumulation.
  // Exclusive layouts append natural X/Y/Z to the class Y planes, then
  // one winner/loser matrix per renderer in the device buffer.
  size_t LaneCount() const { return classes_.size() + (program_.enabled ? 3 : 0); }
  size_t TieSlots() const { return program_.enabled ? classes_.size() * classes_.size() : 0; }
  size_t DeviceOffset(size_t pixels, size_t renderers, size_t legacy_count) const {
    return program_.enabled ? LaneCount() * pixels + TieSlots() * renderers : legacy_count * pixels;
  }
};

// Compile against the same scene and gate table. Invalid combine modes or
// missing gates throw std::invalid_argument. Exclusive compilation also
// rejects empty rules, zero/duplicate creation IDs, inconsistent DNF terms,
// unsupported predicates, literals outside 1..15 faces, more than 16 classes
// or more than 32 conjunctions. Legacy classes with only kNoBit refs are
// retained for display ordering and never match.
ColorClassTable BuildColorClassTable(const RaypathColorConfig& color_cfg, const SceneConfig& scene,
                                     const ColorGateTable& gate_table);

// Display-time appearance patch for one color class (task-342.2). Mirrors the C-API
// LUMICE_ColorClassDisplay but lives in server-facing C++ land so ServerImpl does not need
// to include lumice_engine.h. Fed into ServerImpl::SetRaypathColors along with a z-order override
// and a composite mode.
struct ColorClassDisplay {
  float color_[3]{};
  bool visible_ = true;
  bool solo_ = false;
};

// Structural equality for consumer-rebuild eligibility (task-339.3 decision 1):
// compares z-order-preserving (combine_, member_bits_) per class — NOT just the
// OR'd referenced_mask_, since two configs can share referenced_mask_ while
// splitting/merging classes differently (same total bits, different lane count
// / shape). Returns true when the RenderConsumer's per-class lane layout must
// be rebuilt from scratch. `color_`/`visible_`/`solo_` do not affect lane
// layout (they only steer the display-time compositor) and are refreshed
// unconditionally by CommitConfig, so they intentionally do not participate.
//
// Mirrors the placement convention of `NeedsRebuild(const RenderConfig&,
// const RenderConfig&)` (`src/config/render_config.{hpp,cpp}`) — same name, same
// "compared type owns the predicate" home.
bool NeedsRebuild(const ColorClassTable& old_table, const ColorClassTable& new_table);

}  // namespace lumice

#endif  // CONFIG_COLOR_CLASS_TABLE_H_
