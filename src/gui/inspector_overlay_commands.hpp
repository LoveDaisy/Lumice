#pragma once

#include <string_view>

#include "gui/analyze_runtime.hpp"
#include "gui/components/controls.hpp"
#include "util/fatal.hpp"

namespace lumice::gui::inspector_overlays {

// Shared action identity and state projection, not a second preference store.
struct Definition {
  InspectorEdit::Kind kind;
  const char* key;
  const char* caption;
  bool InspectorDisplay::*value;
};
inline constexpr Definition kDefinitions[]{
  { InspectorEdit::Kind::kLampOutline, "lamp_outline", "Lamp Outline", &InspectorDisplay::lamp_outline },
  { InspectorEdit::Kind::kEyeAdjacent, "eye_adjacent", "Eye-adjacent Arcs", &InspectorDisplay::eye_adjacent },
  { InspectorEdit::Kind::kBlur, "blur", "Blur Band", &InspectorDisplay::blur },
  { InspectorEdit::Kind::kChromatic, "dispersion", "Dispersion", &InspectorDisplay::chromatic },
  { InspectorEdit::Kind::kTirMarkers, "tir_markers", "TIR Markers", &InspectorDisplay::tir_markers },
  { InspectorEdit::Kind::kLayer, "tir_arcs", "TIR Arcs", nullptr },
  { InspectorEdit::Kind::kCorridorWalls, "corridor_walls", "Corridor Walls", &InspectorDisplay::corridor_walls },
  { InspectorEdit::Kind::kEntryGrazing, "entry_grazing", "Entry Grazing", &InspectorDisplay::entry_grazing },
  { InspectorEdit::Kind::kExitGrazing, "exit_grazing", "Exit Grazing", &InspectorDisplay::exit_grazing },
  { InspectorEdit::Kind::kOpticalBounds, "optical_bounds", "Optical Bounds", &InspectorDisplay::optical_bounds },
  { InspectorEdit::Kind::kSphereContours, "contours", "Contours", &InspectorDisplay::sphere_contours },
  { InspectorEdit::Kind::kSphereTir, "tir", "TIR", &InspectorDisplay::sphere_tir },
  { InspectorEdit::Kind::kSphereTrajectory, "trajectory", "Trajectory", &InspectorDisplay::sphere_trajectory },
  { InspectorEdit::Kind::kCrystalFaceLabels, "faces", "Face labels", &InspectorDisplay::crystal_face_labels },
  { InspectorEdit::Kind::kCrystalEnergy, "energy", "Energy %", &InspectorDisplay::crystal_energy },
};

// Hosts retain contextual eligibility and explanations; the presenter still owns TIR visibility.
inline components::Command Describe(InspectorEdit::Kind kind, const InspectorDisplay& display,
                                    const presenter::AnalyzeViewModel& model, const char* notice = nullptr,
                                    bool available = true, const char* reason = nullptr) {
  for (const auto& definition : kDefinitions) {
    if (definition.kind == kind) {
      const bool selected =
          definition.value ? display.*definition.value : model.LayerVisible(presenter::CurveLayer::kTir);
      return { definition.key, definition.caption,
               nullptr,        available,
               reason,         components::Command::Role::kToggle,
               selected,       notice };
    }
  }
  FatalAbort("Unknown Inspector overlay kind");
}

// Both hosts supply their scene/path availability; optical eligibility has one owner.
inline std::array<components::Command, 2> Grazing(const InspectorDisplay& display,
                                                  const presenter::AnalyzeViewModel& model,
                                                  const presenter::InspectorInput& input, bool active = true,
                                                  const char* reason = nullptr) {
  if (active) {
    reason = presenter::InspectorGrazingUnavailable(input, model);
  }
  const bool available = active && !reason;
  constexpr const char* notice =
      "Read-only optical limits; finite aperture ignored. Partial reflections allowed. "
      "No ray, flux or Profile; a sampled search can miss components. See Diagnostics for coverage.";
  return { Describe(InspectorEdit::Kind::kEntryGrazing, display, model, notice, available, reason),
           Describe(InspectorEdit::Kind::kExitGrazing, display, model, notice, available, reason) };
}

inline std::array<components::Command, 2> Lamp(const InspectorDisplay& display,
                                               const presenter::AnalyzeViewModel& model,
                                               const presenter::InspectorInput& input, bool active = true,
                                               const char* reason = nullptr) {
  const char* outline_reason = active ? presenter::InspectorLampUnavailable(input, model) : reason;
  const bool eye = active && presenter::InspectorEyeAdjacentAvailable(input);
  return { Describe(InspectorEdit::Kind::kLampOutline, display, model, presenter::InspectorLampNotice(input),
                    active && !outline_reason, outline_reason),
           Describe(InspectorEdit::Kind::kEyeAdjacent, display, model,
                    "Read-only b -> 0 reference arcs for crystals at the eye; no Fiber, Profile or brightness.", eye,
                    active ? "The frozen crystal layer does not contain the observer (z = 0); no eye-adjacent limit." :
                             reason) };
}

// Resolve only an action actually offered by this surface. Unknown, absent and disabled
// commands have no edit; neither a row offset nor a default action can reinterpret them.
inline std::optional<InspectorEdit> Edit(std::string_view key, components::Rows<components::Command> offered) {
  for (const auto& command : offered) {
    if (key != command.key || !command.available) {
      continue;
    }
    for (const auto& definition : kDefinitions) {
      if (key == definition.key) {
        InspectorEdit edit;
        edit.kind = definition.kind;
        edit.index = definition.value ? 0 : static_cast<int>(presenter::CurveLayer::kTir);
        edit.enabled = !command.selected;
        return edit;
      }
    }
  }
  return std::nullopt;
}

}  // namespace lumice::gui::inspector_overlays
