#pragma once
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "presenter/scene_document.hpp"
#include "util/slider_scale.hpp"
namespace lumice::gui {
enum class FieldEditorKind {
  kFloatSlider,
  kIntSlider,
  kCheckbox,
  kCombo,
  kColor,
  kListEditor,  // a button hosting an editor popup for a non-scalar leaf (angle lists, file path)
};

// What the field's editor allows RIGHT NOW. A function of the whole state, never a constant: fov's
// upper bound follows the lens type, and four view fields stop applying entirely under a full-sky
// lens.
struct FieldEditorConstraint {
  // False when the field exists but does not currently apply (a full-sky lens has no roll). The
  // panel greys the control and shows `disabled_reason` on hover — deliberately NOT the same
  // visual as an unregistered field, so "cannot be edited here at all" and "cannot be edited in
  // this configuration" stay distinguishable.
  bool enabled = true;
  const char* disabled_reason = nullptr;
  // Whether [min_value, max_value] is meaningful. False for booleans, colours and combos: a combo
  // over an enum table has no interval to be outside of, and reporting one would invite a range
  // check that can only produce false alarms.
  bool has_numeric_domain = false;
  double min_value = 0.0;
  double max_value = 0.0;
  // How the domain is DISPLAYED and traversed. Part of the constraint rather than a separate
  // "presentation" struct, because a bound and the precision it is shown at answer the same
  // question — what this field allows a user to enter. `%.2f` on an alpha and `%.0f` on a field of
  // view are as much a constraint on the reachable values as [0,1] and [1,180] are.
  //
  // Both carry the same defaults SliderWithInput itself declares, which is what lets the four
  // non-float factories keep their positional aggregate initialisation: they list five
  // initialisers, and these two members take their default member initialiser. Anything added
  // after this point must therefore also go at the END of the struct.
  const char* fmt = "%.1f";
  SliderScale scale = SliderScale::kLinear;
  // Why the field is editable but NOT CONSUMED by the current configuration, shown on hover while
  // the control is live — the "stored choice / currently applied value" split the defaults panel's
  // unlock task introduced for the conditional fields (a stored default may be set under any
  // configuration; the render reads it only where it applies). Null when the field either applies
  // now or is disabled outright (the disabled case explains itself through disabled_reason above).
  // The Settings panel's value cell is the reader; main-UI call sites keep their own hover copy.
  // Scope note (2026-11-23 owner ruling): the mode-gated fields the same task had opened — the
  // eight restored groups, see rule 1 — are back on the disabled side, so this note is the
  // stored-choice leg of the retained set only, not a general "inert but editable" promise.
  const char* inactive_note = nullptr;
  bool input_only = false;
  // Useful drag interval, independent of the physical/exact-input domain.
  std::optional<std::pair<float, float>> slider_domain{};
  bool compact_exact = false;            // compact resting readout, round-trip-safe active input
  const char* compact_format = nullptr;  // optional field-specific resting/dragging format
};

enum class FieldControl {
  kPrimitive,
  kLens,
  kAllocation,
  kAspect,
  kSpectrum,
  kCustomSpectrum,
  kCircleAngles,
  kBackground
};
struct FieldSchemaEntry {
  FieldEditorKind kind = FieldEditorKind::kFloatSlider;
  std::function<FieldEditorConstraint(const SceneDocument&, bool)> Constraint;
  const char* label = nullptr;
  bool has_main_panel_surface = true;
  std::function<float*(SceneDocument&)> float_slot;
  std::function<int*(SceneDocument&)> int_slot;
  std::function<bool*(SceneDocument&)> bool_slot;
  std::function<float*(SceneDocument&)> color_slot;
  std::function<bool(const SceneDocument&, bool)> effective_bool;
  const char* const* choices = nullptr;
  int choice_count = 0;
  bool unlock_look_at = false;
  FieldControl control = FieldControl::kPrimitive;
  AngularDistFamily family = AngularDistFamily::kSun;
  std::function<float(const SceneDocument&)> read_float;
  std::function<bool(SceneDocument&, float)> edit_float;
  std::function<bool(SceneDocument&, bool)> edit_bool;
  const char* panel_label = nullptr;  // full label remains authoritative for Settings/Summary
  const char* help = nullptr;
  bool EditBool(SceneDocument& s, bool value) const {
    if (edit_bool)
      return edit_bool(s, value);
    auto* slot = bool_slot(s);
    if (*slot == value)
      return false;
    *slot = value;
    return true;
  }
  float ReadFloat(const SceneDocument& s) const {
    return read_float ? read_float(s) : *float_slot(const_cast<SceneDocument&>(s));
  }
  bool EditFloat(SceneDocument& s, float value) const {
    if (edit_float)
      return edit_float(s, value);
    auto* slot = float_slot(s);
    if (*slot == value)
      return false;
    *slot = value;
    return true;
  }
};
inline constexpr char kLampCoordinatesHelp[] =
    "All lengths are meters; heights are above ground. Ground coordinates fix height when editing distance, and "
    "distance when editing height. Eye coordinates fix altitude or slant distance. Eye-height edits keep the world "
    "lamp and retained layer bounds fixed. Radius 0 is a point source. Tracks cover common values; exact input "
    "keeps the full physical domain, including small nonzero values. Distance and Range tracks use log(1+d) "
    "over 0-2000 m; heights keep linear near-distance tracks.";
struct LampBeamPreset {
  const char* key;
  const char* caption;
  bool sets_direction;
  const char* help;
};
const std::array<LampBeamPreset, 4>& LampBeamPresets();
bool CanApplyLampBeamPreset(const SceneDocument& scene, const LampBeamPreset& preset);
bool ApplyLampBeamPreset(SceneDocument& scene, const std::string& key);
const FieldSchemaEntry* FindFieldSchema(const std::string& key);
FieldEditorConstraint SchemaConstraintFor(const std::string& key, const SceneDocument& state,
                                          bool background_loaded = false);
const char* LabelFor(const std::string& key);
std::string PanelLabel(const std::string& key, const char* id = "");
std::vector<std::string> RegisteredFieldEditorKeyPaths();
}  // namespace lumice::gui
