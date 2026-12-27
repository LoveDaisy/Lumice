#include "gui/field_editor_registry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <unordered_map>

#include "gui/angular_dist_picker.hpp"
#include "gui/app.hpp"
#include "gui/components/controls.hpp"
#include "gui/panels.hpp"
#include "gui/spectrum_window.hpp"
#include "gui/view_look_at.hpp"

namespace lumice::gui {
namespace {
bool background_request = false;

bool DrawBoundField(const std::string& key, const FieldSchemaEntry& schema, GuiState& state, const char* id) {
  using components::Choice;
  const auto binding = [&] { return components::BindField(key.c_str(), state); };
  const components::FieldLayout layout{ components::LabelPlacement::kNone };
  bool changed = false;
  auto choice = [&](int value, const char* const* names, int count) {
    std::vector<Choice> choices;
    for (int i = 0; i < count; ++i) {
      choices.push_back({ i, names[i] });
    }
    if (schema.control == FieldControl::kSpectrum && value == kCustomSpectrumIndex) {
      choices.push_back({ kCustomSpectrumIndex, "Custom" });
    }
    return components::DrawChoiceField(id, binding(), value, { choices.data(), choices.size() }, layout);
  };
  switch (schema.control) {
    case FieldControl::kLens: {
      std::vector<Choice> choices;
      for (int i : kLensTypePresentationOrder) {
        choices.push_back({ i, kLensTypeNames[i] });
      }
      if (auto edit = components::DrawChoiceField(id, binding(), state.renderer.lens_type,
                                                  { choices.data(), choices.size() }, layout)) {
        SelectLensType(state, *edit);
        changed = true;
      }
      return changed;
    }
    case FieldControl::kAllocation: {
      const Choice choices[]{ { 1, RayAllocationJsonName(true) }, { 0, RayAllocationJsonName(false) } };
      if (auto edit =
              components::DrawChoiceField(id, binding(), state.sim.ray_allocation_adaptive, { choices, 2 }, layout)) {
        state.sim.ray_allocation_adaptive = *edit != 0;
        changed = true;
      }
      return changed;
    }
    case FieldControl::kAspect:
      if (auto edit = choice(static_cast<int>(state.aspect_preset), kAspectPresetNames, kAspectPresetCount)) {
        state.aspect_preset = static_cast<AspectPreset>(*edit);
        changed = true;
      }
      return changed;
    case FieldControl::kSpectrum:
      if (auto edit = choice(*schema.int_slot(state), kSpectrumNames, kSpectrumCount)) {
        *schema.int_slot(state) = *edit;
        changed = true;
      }
      [[fallthrough]];
    case FieldControl::kCustomSpectrum: {
      const auto constraint = ConstraintFor(key, state);
      components::DrawPopupMenu(
          id, "Edit spectrum...",
          [&] {
            changed = DrawSpectrumEditor(key.rfind("lamp.", 0) == 0 ? static_cast<LightSpectrum&>(state.lamp) :
                                                                      static_cast<LightSpectrum&>(state.sun)) ||
                      changed;
          },
          constraint.enabled, constraint.disabled_reason, nullptr, 420);
      return changed;
    }
    case FieldControl::kCircleAngles: {
      const auto family = schema.family;
      const auto before = state.circles[family].angles;
      components::DrawPopupMenu(id, "Edit angles...",
                                [&] { RenderCircleAngleEditor(state, family, CircleEditorSurface::kSettings); });
      return before != state.circles[family].angles;
    }
    case FieldControl::kBackground: {
      const components::Command command{ "choose", "Choose file..." };
      if (components::DrawCommands(id, { &command, 1 })) {
        background_request = true;
      }
      ImGui::TextUnformatted(std::filesystem::path(state.bg_path).filename().string().c_str());
      return false;
    }
    case FieldControl::kPrimitive:
      break;
  }
  switch (schema.kind) {
    case FieldEditorKind::kFloatSlider:
      if (auto edit = components::DrawScalar(id, binding(), schema.ReadFloat(state), layout)) {
        changed = EditRegisteredFloat(key.c_str(), state, *edit);
        components::AcknowledgeScalarEdit(id, schema.ReadFloat(state));
      }
      break;
    case FieldEditorKind::kIntSlider:
      if (auto edit = components::DrawIntField(id, binding(), *schema.int_slot(state), layout)) {
        *schema.int_slot(state) = *edit;
        changed = true;
      }
      break;
    case FieldEditorKind::kCheckbox: {
      bool* slot = schema.bool_slot(state);
      const bool value = schema.effective_bool ? schema.effective_bool(state, *slot) : *slot;
      if (auto edit = components::DrawBoolField(id, binding(), value, layout)) {
        changed = schema.EditBool(state, *edit);
      }
      break;
    }
    case FieldEditorKind::kColor: {
      float* slot = schema.color_slot(state);
      if (auto edit = components::DrawColorField(id, binding(), { slot[0], slot[1], slot[2] }, layout)) {
        std::copy(edit->begin(), edit->end(), slot);
        changed = true;
      }
      break;
    }
    case FieldEditorKind::kCombo:
      if (auto edit = choice(*schema.int_slot(state), schema.choices, schema.choice_count)) {
        *schema.int_slot(state) = *edit;
        changed = true;
      }
      break;
    case FieldEditorKind::kListEditor:
      break;
  }
  return changed;
}
}  // namespace

bool EditRegisteredFloat(const char* key, GuiState& state, float value) {
  const auto constraint = ConstraintFor(key, state);
  if (!constraint.enabled || !std::isfinite(value))
    return false;
  const auto* schema = FindFieldSchema(key);
  value = std::clamp(value, static_cast<float>(constraint.min_value), static_cast<float>(constraint.max_value));
  const bool changed = schema->EditFloat(state, value);
  if (changed && schema->unlock_look_at)
    UnlockLookAt(state);
  return changed;
}

FieldEditorConstraint ConstraintFor(const std::string& key, const GuiState& state) {
  return SchemaConstraintFor(key, state, g_preview.HasBackground());
}

const FieldEditorEntry* FindFieldEditor(const std::string& key) {
  static const auto entries = [] {
    std::unordered_map<std::string, FieldEditorEntry> out;
    for (const auto& key : RegisteredFieldEditorKeyPaths()) {
      const auto* schema = FindFieldSchema(key);
      out.emplace(key, FieldEditorEntry{ schema->kind, [key](const GuiState& s) { return ConstraintFor(key, s); },
                                         schema->label, schema->has_main_panel_surface,
                                         [key, schema](GuiState& s, const char* id) {
                                           return DrawBoundField(key, *schema, s, id);
                                         } });
    }
    return out;
  }();
  const auto it = entries.find(key);
  return it == entries.end() ? nullptr : &it->second;
}
bool TakeBackgroundFileDialogRequest() {
  return std::exchange(background_request, false);
}
}  // namespace lumice::gui
