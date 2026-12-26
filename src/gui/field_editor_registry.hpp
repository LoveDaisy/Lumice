#pragma once
#include "gui/gui_state.hpp"
#include "presenter/field_schema.hpp"
namespace lumice::gui {
struct FieldEditorEntry {
  FieldEditorKind kind;
  std::function<FieldEditorConstraint(const GuiState&)> Constraint;
  const char* label;
  bool has_main_panel_surface;
  std::function<bool(GuiState&, const char*)> Render;
};
const FieldEditorEntry* FindFieldEditor(const std::string& key);
FieldEditorConstraint ConstraintFor(const std::string& key, const GuiState& state);
// Apply a registered float edit with its applicability, domain and GUI session side effects.
bool EditRegisteredFloat(const char* key, GuiState& state, float value);
bool TakeBackgroundFileDialogRequest();
}  // namespace lumice::gui
