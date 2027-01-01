#include "gui/components/controls.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <utility>

#include "IconsFontAwesome6.h"
#include "gui/analyze_region_wheel.hpp"
#include "gui/components/window_shell.hpp"
#include "gui/copyable_text.hpp"
#include "gui/destructive_style.hpp"
#include "gui/field_editor_registry.hpp"
#include "gui/input_text_reload.hpp"
#include "gui/semantic_colors.hpp"
#include "gui/theme.hpp"
#include "gui/toolbar_layout.hpp"
#include "gui/tooltip.hpp"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"
#include "util/fatal.hpp"

namespace lumice::gui {

float ToolbarGroupButtonWidth(std::initializer_list<const char*> labels) {
  float widest = 0.0f;
  for (const char* label : labels) {
    widest = std::max(widest, ImGui::CalcTextSize(label, nullptr, true).x);
  }
  return widest + ImGui::GetStyle().FramePadding.x * 2.0f;
}

namespace components {
namespace {

bool Contains(CanvasRect rect, ImVec2 p) {
  return p.x >= rect.min.x && p.y >= rect.min.y && p.x < rect.max.x && p.y < rect.max.y;
}

bool Finite(ImVec2 p) {
  return std::isfinite(p.x) && std::isfinite(p.y);
}

bool Admitted(const InputRoute& route) {
  if (!route.eligible) {
    return false;
  }
  if (route.kind == RouteKind::kOther) {
    return true;
  }
  return route.field && route.field->Enabled() &&
         (route.kind != RouteKind::kRoll || route.field->Key() == "renderer.roll");
}

// Screen-space Liang-Barsky clipping in double. Exact zero is the parallel-axis case, not a
// tolerance on a physical degeneracy. Picking and painting consume these SAME clipped endpoints.
bool ClipLine(CanvasRect clip, ImVec2& a, ImVec2& b) {
  if (!Finite(a) || !Finite(b)) {
    return false;
  }
  const double dx = static_cast<double>(b.x) - a.x, dy = static_cast<double>(b.y) - a.y;
  const double p[] = { -dx, dx, -dy, dy };
  const double q[] = { a.x - static_cast<double>(clip.min.x), static_cast<double>(clip.max.x) - a.x,
                       a.y - static_cast<double>(clip.min.y), static_cast<double>(clip.max.y) - a.y };
  double lo = 0, hi = 1;
  for (int i = 0; i < 4; ++i) {
    if (p[i] == 0) {
      if (q[i] < 0) {
        return false;
      }
    } else if (p[i] < 0) {
      lo = std::max(lo, q[i] / p[i]);
    } else {
      hi = std::min(hi, q[i] / p[i]);
    }
  }
  if (lo > hi) {
    return false;
  }
  b = ImVec2(static_cast<float>(a.x + hi * dx), static_cast<float>(a.y + hi * dy));
  a = ImVec2(static_cast<float>(a.x + lo * dx), static_cast<float>(a.y + lo * dy));
  return true;
}

}  // namespace

void RowCells::Row(const char* key, const std::function<void(RowCells&)>& body, bool scroll_into_view) {
  ImGui::PushID(key);
  ImGui::TableNextRow();
  body(*this);
  if (scroll_into_view) {
    ImGuiTable* table = ImGui::GetCurrentTable();
    ImGui::TableEndRow(table);  // include the final cell's height, even when its items are clipped
    if (table->Flags & ImGuiTableFlags_ScrollY) {
      // Row bounds are screen coordinates, already shifted by the table child's current scroll.
      // ScrollToRectEx accounts for that offset and the frozen header exactly once.
      const ImRect rect(table->WorkRect.Min.x, table->RowPosY1, table->WorkRect.Max.x, table->RowPosY2);
      ImGui::ScrollToRectEx(table->InnerWindow, rect,
                            ImGuiScrollFlags_KeepVisibleEdgeY | ImGuiScrollFlags_NoScrollParent);
    }
  }
  ImGui::PopID();
}

void RowCells::Cell(const char* column, const std::function<void()>& body) {
  for (size_t i = 0; i < columns_.size; ++i) {
    if (std::string(columns_.data[i].key) == column) {
      if (ImGui::TableSetColumnIndex(static_cast<int>(i))) {
        ImGui::PushID(column);
        body();
        ImGui::PopID();
      }
      return;
    }
  }
  FatalAbort("Record cell names an undeclared column");
}

RecordCellFeedback RowCells::ObserveCell(const char* column, const std::function<void()>& body) {
  RecordCellFeedback out;
  Cell(column, [&] {
    ImGui::BeginGroup();
    body();
    ImGui::EndGroup();
    out = { ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::IsItemHovered(), true };
  });
  return out;
}

void RowCells::Text(const char* column, const char* text) {
  Cell(column, [&] {
    float alignment = 0;
    for (const Column& c : columns_) {
      if (std::string(c.key) == column) {
        alignment = c.alignment;
      }
    }
    const float spare = ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(text).x;
    if (spare > 0 && alignment > 0) {
      ImGui::SetCursorPosX(ImGui::GetCursorPosX() + spare * std::clamp(alignment, 0.0f, 1.0f));
    }
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text);
  });
}

bool RowCells::Select(const char* column, const char* caption, bool selected, bool* activated, const char* tooltip) {
  bool clicked = false;
  if (activated) {
    *activated = false;
  }
  Cell(column, [&] {
    clicked = ImGui::Selectable((std::string(caption) + "###select").c_str(), selected,
                                activated ? ImGuiSelectableFlags_AllowDoubleClick : 0);
    if (activated && clicked) {
      *activated = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
    }
    if (tooltip && ImGui::IsItemHovered()) {
      SetWrappedTooltip("%s", tooltip);
    }
  });
  return clicked;
}

void RowCells::Detail(const char* column, const char* caption, const std::function<void()>& body) {
  Cell(column, [&] {
    if (ImGui::TreeNode("detail", "%s", caption)) {
      body();
      ImGui::TreePop();
    }
  });
}

void DrawRecords(const char* id, Rows<Column> columns, TableLayout layout,
                 const std::function<void(RowCells&)>& draw_rows) {
  if (!columns.size) {
    return;
  }
  const bool scroll = layout.scroll_height > 0;
  const auto flags =
      ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_BordersInnerV | (scroll ? ImGuiTableFlags_ScrollY : 0);
  if (ImGui::BeginTable(id, static_cast<int>(columns.size), flags, ImVec2(0, UiPx(layout.scroll_height)))) {
    for (const Column& column : columns) {
      const float width = (column.width_policy & ImGuiTableColumnFlags_WidthFixed) ? UiPx(column.width) : column.width;
      // A heading ending in '#' needs a separator before the hidden ID, or ImGui would
      // interpret the visible '#' as the start of '##' and hide the entry-number heading.
      std::string heading = column.heading;
      if (!heading.empty() && heading.back() == '#')
        heading += ' ';
      ImGui::TableSetupColumn((heading + "###" + column.key).c_str(), column.width_policy, width);
    }
    if (scroll && layout.header) {
      ImGui::TableSetupScrollFreeze(0, 1);
    }
    if (layout.header) {
      ImGui::TableHeadersRow();
    }
    RowCells rows(columns);
    draw_rows(rows);
    ImGui::EndTable();
  }
}

void ItemTooltip(const char* text) {
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    SetWrappedTooltip("%s", text);
  }
}

SearchEdit DrawSearchField(const char* id, char* buffer, size_t capacity, float width) {
  ImGui::PushID(id);
  const char* caption = ICON_FA_MAGNIFYING_GLASS " Search";
  const float input_width = UiPx(240.0f);
  const bool has_text = buffer[0] != '\0';
  const float clear_width = has_text ? ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x : 0;
  const bool narrow =
      width < input_width + clear_width + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(caption).x;
  const std::string label = std::string(narrow ? "" : caption) + "###search";
  ImGui::SetNextItemWidth(narrow ? std::max(1.0f, width - clear_width) : input_width);
  auto& io = ImGui::GetIO();
  const bool keep_active = io.ConfigInputTextEnterKeepActive;
  io.ConfigInputTextEnterKeepActive = true;
  const bool submitted =
      ImGui::InputTextWithHint(label.c_str(), "Search", buffer, capacity,
                               ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_EscapeClearsAll);
  io.ConfigInputTextEnterKeepActive = keep_active;
  bool edited = ImGui::IsItemEdited();
  if (narrow && ImGui::IsItemHovered()) {
    SetWrappedTooltip("Filter raypaths; Enter previews the first match. Escape clears.");
  }
  if (has_text) {
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_XMARK "###clear", ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight()))) {
      buffer[0] = '\0';
      edited = true;
    }
    if (ImGui::IsItemHovered()) {
      SetWrappedTooltip("Clear search");
    }
  }
  ImGui::PopID();
  return { edited, submitted };
}

std::optional<LayerEdit> DrawLayerSwitches(RowCells& row, const char* key, LayerSwitch graphics, LayerSwitch labels) {
  std::optional<LayerEdit> edit;
  const LayerSwitch inputs[] = { graphics, labels };
  for (int i = 0; i < 2; ++i) {
    const LayerSwitch& input = inputs[i];
    if (input.state == SwitchState::kAbsent) {
      continue;
    }
    row.Cell(input.column, [&] {
      ImGui::PushID(key);
      ImGui::PushID(i == 0 ? "graphics" : "labels");
      if (input.state == SwitchState::kUnavailable) {
        ImGui::TextDisabled("Unavailable");
        ImGui::TextWrapped("%s", input.reason ? input.reason : "Not available for this layer");
      } else {
        bool value = input.state == SwitchState::kOn;
        if (TriStateCheckbox("##switch", &value, input.state == SwitchState::kMixed)) {
          edit = LayerEdit{ i == 0 ? LayerEdit::Slot::kGraphics : LayerEdit::Slot::kLabels, value };
        }
      }
      ImGui::PopID();
      ImGui::PopID();
    });
  }
  return edit;
}

FieldBinding BindField(const char* key, const GuiState& input) {
  const auto* entry = FindFieldEditor(key);
  if (!entry || entry->kind == FieldEditorKind::kListEditor) {
    FatalAbort("Field binding requires a registered primitive editor");
  }
  const auto c = ConstraintFor(key, input);
  FieldBinding binding;
  binding.key_ = key;
  const auto* schema = FindFieldSchema(key);
  binding.label_ = schema->panel_label ? schema->panel_label : (LabelFor(key) ? LabelFor(key) : key);
  binding.kind_ = static_cast<int>(entry->kind);
  binding.enabled_ = c.enabled;
  binding.input_only_ = c.input_only;
  binding.compact_exact_ = c.compact_exact;
  binding.compact_format_ = c.compact_format;
  binding.slider_domain_ = c.slider_domain;
  binding.reason_ = c.disabled_reason;
  binding.note_ = c.inactive_note     ? c.inactive_note :
                  schema->help        ? schema->help :
                  schema->panel_label ? schema->label :
                                        nullptr;
  binding.min_ = static_cast<float>(c.min_value);
  binding.max_ = static_cast<float>(c.max_value);
  binding.format_ = c.fmt;
  binding.scale_ = static_cast<int>(c.scale);
  return binding;
}

void CheckFieldKind(const FieldBinding& field, int kind) {
  if (field.kind_ != kind) {
    FatalAbort("Field control does not match its registry kind");
  }
}

void FieldNote(const FieldBinding& field) {
  const char* note = field.enabled_ ? field.note_ : field.reason_;
  if (note) {
    ItemTooltip(note);
  }
}

void AcknowledgeScalarEdit(const char* id, float model_value, FieldLayout layout) {
  if (layout.slider_id_suffix) {
    const auto label = PanelLabel(id, layout.slider_id_suffix);
    const auto input_id = ImGui::GetID(SliderInputLabel(label.c_str()).c_str());
    auto* storage = ImGui::GetStateStorage();
    storage->SetBool(ImHashStr("seen_value", 0, input_id), true);
    storage->SetFloat(ImHashStr("last_value", 0, input_id), model_value);
    return;
  }
  ImGui::PushID(id);
  auto* storage = ImGui::GetStateStorage();
  storage->SetBool(ImGui::GetID("seen_value"), true);
  storage->SetFloat(ImGui::GetID("last_value"), model_value);
  ImGui::PopID();
}

std::optional<float> DrawDomainScalar(const char* id, ScalarSpec spec, float value) {
  if (!std::isfinite(spec.min) || !std::isfinite(spec.max) || spec.min > spec.max) {
    FatalAbort("Scalar domain must have ordered finite bounds");
  }
  const bool label_identity = spec.layout.slider_id_suffix != nullptr;
  if (!label_identity)
    ImGui::PushID(id);
  ImGui::BeginDisabled(!spec.enabled);
  ImGui::BeginGroup();
  float shown = std::isfinite(value) ? std::clamp(value, spec.min, spec.max) : spec.min;
  const std::string label =
      label_identity ? PanelLabel(id, spec.layout.slider_id_suffix) : std::string(spec.label) + "###scalar";
  auto* storage = ImGui::GetStateStorage();
  const auto input_id = ImGui::GetID(spec.input_only ? "###scalar_input" : SliderInputLabel(label.c_str()).c_str());
  const auto state_id = [&](const char* name) {
    return label_identity ? ImHashStr(name, 0, input_id) : ImGui::GetID(name);
  };
  const auto value_id = state_id("last_value");
  const auto seen_id = state_id("seen_value");
  const auto submitted_id = state_id("submitted_value");
  const auto has_submission_id = state_id("has_submission");
  const bool input_was_active = ImGui::GetActiveID() == input_id;
  const bool external_change = storage->GetBool(seen_id) && storage->GetFloat(value_id) != value;
  if (external_change) {
    if (spec.input_only) {
      ReloadInputTextIfActive(ImGui::GetID("###scalar_input"));
    } else {
      ReloadSliderInputIfActive(label.c_str());
    }
  }
  bool edited = false;
  if (spec.input_only) {
    const bool has_label = spec.label && spec.label[0] && spec.label[0] != '#';
    if (has_label && spec.layout.label == LabelPlacement::kLeading) {
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(spec.label);
      ImGui::SameLine();
    }
    const float trailing = has_label && spec.layout.label == LabelPlacement::kTrailing ?
                               ImGui::CalcTextSize(spec.label).x + ImGui::GetStyle().ItemSpacing.x :
                               0;
    ImGui::SetNextItemWidth(std::max(1.0f, ImGui::GetContentRegionAvail().x - trailing));
    if (spec.focus_input_now) {
      ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(spec.input_width > 0 ? UiPx(spec.input_width) : -FLT_MIN);
    edited = ImGui::InputFloat("###scalar_input", &shown, 0, 0, spec.format);
    if (has_label && spec.layout.label == LabelPlacement::kTrailing) {
      ImGui::SameLine();
      ImGui::TextUnformatted(spec.label);
    }
    edited = edited && std::isfinite(shown) && shown >= spec.min && shown <= spec.max;
  } else {
    edited =
        SliderWithInput(label.c_str(), &shown, spec.min, spec.max, spec.format, spec.scale, spec.layout.label, nullptr,
                        nullptr, 0, spec.focus_input_now, spec.slider_domain, spec.compact_exact, spec.compact_format);
  }
  const auto& g = *ImGui::GetCurrentContext();
  const bool input_active = g.ActiveId == input_id;
  const bool input_transaction = (input_active || input_was_active || g.ActiveIdPreviousFrame == input_id) &&
                                 g.ActiveId != ImGui::GetID(SliderTrackLabel(label.c_str()).c_str());
  // Another window can take focus and update the model before this control is drawn.
  // InputFloat must consume its deactivation, but that stale draft cannot undo the update.
  // A local slider operation is excluded by input_transaction and retains its priority.
  if (external_change && !input_was_active && !input_active && input_transaction) {
    edited = false;
  }
  // InputFloat can return the same parsed draft every frame when model feedback differs.
  // Consume that numeric input once, including its Enter/blur replay, without changing the
  // exact model baseline. Escape must still submit the activation snapshot independently.
  if (external_change || !input_transaction || (input_active && g.ActiveIdIsJustActivated) ||
      (input_transaction && ImGui::IsKeyPressed(ImGuiKey_Escape))) {
    storage->SetBool(has_submission_id, false);
  }
  if (input_transaction && storage->GetBool(has_submission_id) && storage->GetFloat(submitted_id) == shown) {
    edited = false;
  }
  const bool publish = edited && spec.enabled && std::isfinite(shown) && shown != value;
  if (publish) {
    storage->SetFloat(submitted_id, shown);
    storage->SetBool(has_submission_id, true);
  }
  if (!input_active) {
    storage->SetBool(has_submission_id, false);
  }
  storage->SetBool(seen_id, true);
  storage->SetFloat(value_id, publish ? shown : value);
  ImGui::EndGroup();
  ImGui::EndDisabled();
  const char* note = spec.enabled ? spec.inactive_note : spec.disabled_reason;
  if (note) {
    ItemTooltip(note);
  }
  if (!label_identity)
    ImGui::PopID();
  return publish ? std::optional<float>(shown) : std::nullopt;
}

std::optional<double> DrawDomainDouble(const char* id, const char* label, double value, float width, bool compact) {
  ImGui::PushID(id);
  auto* storage = ImGui::GetStateStorage();
  const auto seen_id = ImGui::GetID("seen_value");
  const auto low_id = ImGui::GetID("value_low"), high_id = ImGui::GetID("value_high");
  std::array<int, 2> bits{};
  static_assert(sizeof(bits) == sizeof(value));
  std::memcpy(bits.data(), &value, sizeof(value));
  if (storage->GetBool(seen_id) && (storage->GetInt(low_id) != bits[0] || storage->GetInt(high_id) != bits[1])) {
    ReloadInputTextIfActive(ImGui::GetID(label));
  }
  double shown = value;
  ImGui::SetNextItemWidth(UiPx(width));
  const auto input_id = ImGui::GetID(label);
  const auto position = ImGui::GetCursorScreenPos();
  const bool activating =
      (ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
       ImGui::IsMouseHoveringRect(position, ImVec2(position.x + UiPx(width), position.y + ImGui::GetFrameHeight()))) ||
      ImGui::GetCurrentContext()->NavActivateId == input_id;
  const bool editing = ImGui::GetActiveID() == input_id || activating;
  const bool edited = ImGui::InputDouble(label, &shown, 0, 0, compact && !editing ? "%.6g" : "%.17g",
                                         ImGuiInputTextFlags_EnterReturnsTrue);
  const double feedback = edited ? shown : value;
  std::memcpy(bits.data(), &feedback, sizeof(feedback));
  storage->SetBool(seen_id, true);
  storage->SetInt(low_id, bits[0]);
  storage->SetInt(high_id, bits[1]);
  ImGui::PopID();
  return edited && shown != value ? std::optional<double>(shown) : std::nullopt;
}

std::optional<int> DrawDomainInt(const char* id, const char* label, int value, int minimum, int maximum,
                                 bool* committed) {
  if (minimum > maximum)
    FatalAbort("Integer domain must have ordered bounds");
  ImGui::PushID(id);
  if (label && label[0]) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine();
  }
  int shown = std::clamp(value, minimum, maximum);
  auto* storage = ImGui::GetStateStorage();
  const auto value_id = ImGui::GetID("last_value");
  const auto seen_id = ImGui::GetID("seen_value");
  if (storage->GetBool(seen_id) && storage->GetInt(value_id) != value)
    ReloadInputTextIfActive(ImGui::GetID("###integer_input"));
  ImGui::SetNextItemWidth(-FLT_MIN);
  const bool edited = ImGui::InputInt("###integer_input", &shown, 0);
  if (committed)
    *committed = ImGui::IsItemDeactivatedAfterEdit();
  shown = std::clamp(shown, minimum, maximum);
  storage->SetBool(seen_id, true);
  storage->SetInt(value_id, edited ? shown : value);
  ImGui::PopID();
  return edited && shown != value ? std::optional<int>(shown) : std::nullopt;
}

std::optional<float> DrawScalar(const char* id, const FieldBinding& field, float value, FieldLayout layout) {
  CheckFieldKind(field, static_cast<int>(FieldEditorKind::kFloatSlider));
  ScalarSpec spec{
    field.label_.c_str(), field.min_,    field.max_,  field.format_, static_cast<SliderScale>(field.scale_),
    field.enabled_,       field.reason_, field.note_, layout,        field.input_only_
  };
  spec.slider_domain = field.slider_domain_;
  spec.compact_exact = field.compact_exact_;
  spec.compact_format = field.compact_format_;
  return DrawDomainScalar(id, spec, value);
}

std::optional<int> DrawIntField(const char* id, const FieldBinding& field, int value, FieldLayout layout) {
  CheckFieldKind(field, static_cast<int>(FieldEditorKind::kIntSlider));
  ImGui::PushID(id);
  ImGui::BeginDisabled(!field.enabled_);
  ImGui::BeginGroup();
  int shown = std::clamp(value, static_cast<int>(field.min_), static_cast<int>(field.max_));
  const bool edited = SliderIntWithInput((field.label_ + "###integer").c_str(), &shown, static_cast<int>(field.min_),
                                         static_cast<int>(field.max_), layout.label);
  ImGui::EndGroup();
  ImGui::EndDisabled();
  FieldNote(field);
  ImGui::PopID();
  return edited && field.enabled_ && shown != value ? std::optional<int>(shown) : std::nullopt;
}

namespace {
void LeadingLabel(const std::string& label, FieldLayout layout) {
  if (layout.label == LabelPlacement::kLeading) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label.c_str());
    ImGui::SameLine();
  }
}
std::string ControlLabel(const std::string& label, const char* id, FieldLayout layout) {
  return (layout.label == LabelPlacement::kTrailing ? label : "") + std::string("###") + id;
}
}  // namespace

std::optional<bool> DrawBoolField(const char* id, const FieldBinding& field, bool value, FieldLayout layout) {
  CheckFieldKind(field, static_cast<int>(FieldEditorKind::kCheckbox));
  ImGui::PushID(id);
  ImGui::BeginDisabled(!field.enabled_);
  ImGui::BeginGroup();
  LeadingLabel(field.label_, layout);
  bool shown = value;
  const bool edited = Checkbox(ControlLabel(field.label_, "boolean", layout).c_str(), &shown);
  ImGui::EndGroup();
  ImGui::EndDisabled();
  FieldNote(field);
  ImGui::PopID();
  return edited && field.enabled_ ? std::optional<bool>(shown) : std::nullopt;
}

std::optional<int> DrawChoiceField(const char* id, const FieldBinding& field, int value, Rows<Choice> choices,
                                   FieldLayout layout) {
  CheckFieldKind(field, static_cast<int>(FieldEditorKind::kCombo));
  ImGui::PushID(id);
  ImGui::BeginDisabled(!field.enabled_);
  ImGui::BeginGroup();
  LeadingLabel(field.label_, layout);
  const char* preview = "Unknown";
  for (const auto& choice : choices) {
    if (choice.value == value) {
      preview = choice.caption;
    }
  }
  std::optional<int> edit;
  if (ImGui::BeginCombo(ControlLabel(field.label_, "choice", layout).c_str(), preview)) {
    for (const auto& choice : choices) {
      ImGui::PushID(choice.value);
      if (ImGui::Selectable(choice.caption, value == choice.value) && value != choice.value && field.enabled_) {
        edit = choice.value;
      }
      ImGui::PopID();
    }
    RememberPopupEscapeOwner();
    ImGui::EndCombo();
  }
  ImGui::EndGroup();
  ImGui::EndDisabled();
  FieldNote(field);
  ImGui::PopID();
  return edit;
}

namespace {
std::optional<std::array<float, 3>> EditRgb(const char* label, std::array<float, 3> value, ImGuiColorEditFlags flags) {
  const auto normalize = [](auto& rgb) {
    for (auto& channel : rgb)
      channel = std::isfinite(channel) ? std::clamp(channel, 0.0f, 1.0f) : 0.0f;
  };
  auto shown = value;
  normalize(shown);
  const bool edited = ImGui::ColorEdit3(label, shown.data(), flags);
  RememberPopupEscapeOwner();
  if (!edited)
    return std::nullopt;
  // Numeric entry and paste can bypass the picker's drag limits.
  normalize(shown);
  return shown != value ? std::optional<std::array<float, 3>>(shown) : std::nullopt;
}
}  // namespace

std::optional<std::array<float, 3>> DrawColorField(const char* id, const FieldBinding& field,
                                                   std::array<float, 3> value, FieldLayout layout) {
  CheckFieldKind(field, static_cast<int>(FieldEditorKind::kColor));
  ImGui::PushID(id);
  ImGui::BeginDisabled(!field.enabled_);
  ImGui::BeginGroup();
  LeadingLabel(field.label_, layout);
  auto edit = EditRgb(ControlLabel(field.label_, "color", layout).c_str(), value, ImGuiColorEditFlags_Float);
  ImGui::EndGroup();
  ImGui::EndDisabled();
  FieldNote(field);
  ImGui::PopID();
  return field.enabled_ ? edit : std::nullopt;
}

std::optional<std::array<float, 3>> DrawColorField(const char* id, std::array<float, 3> value, const char* action) {
  ImGui::PushID(id);
  if (action) {
    if (DrawAction(action)) {
      // Activate ColorEdit3's own swatch: both targets share one picker, including its
      // original-color reference, drag/drop and popup ownership inside nested menus.
      ImGui::PushID("##color");
      ImGui::ActivateItemByID(ImGui::GetID("##ColorButton"));
      ImGui::PopID();
    }
    ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
  }
  const auto edit = EditRgb("##color", value, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
  ImGui::PopID();
  return edit;
}

bool DrawColorSwatch(const char* label, float* rgb) {
  if (auto edit = EditRgb(label, { rgb[0], rgb[1], rgb[2] }, ImGuiColorEditFlags_NoInputs)) {
    std::copy(edit->begin(), edit->end(), rgb);
    return true;
  }
  return false;
}

namespace {
// Single-line ImGui filters CR/LF/Tab before CallbackCharFilter runs. Adapt the read only
// during this widget's paste, leaving shortcuts, selection, undo and the system clipboard alone.
// The backend owns Platform_ClipboardUserData, so pass the scoped copy separately.
struct ScopedListPaste {
  ImGuiPlatformIO& io = ImGui::GetPlatformIO();
  decltype(io.Platform_GetClipboardTextFn) read = io.Platform_GetClipboardTextFn;
  std::string text;
  static inline thread_local ScopedListPaste* active = nullptr;

  ScopedListPaste() {
    // Nesting would save our own reader as the backend and recurse even in release builds.
    if (active)
      FatalAbort("Nested list paste adapters");
    active = this;
    io.Platform_GetClipboardTextFn = [](ImGuiContext* ctx) -> const char* {
      const char* source = active->read ? active->read(ctx) : nullptr;
      if (!source)
        return nullptr;
      active->text = source;
      for (char& c : active->text)
        if (c == '\r' || c == '\n' || c == '\t')
          c = ' ';
      return active->text.c_str();
    };
  }
  ~ScopedListPaste() {
    io.Platform_GetClipboardTextFn = read;
    active = nullptr;
  }
  ScopedListPaste(const ScopedListPaste&) = delete;
  ScopedListPaste& operator=(const ScopedListPaste&) = delete;
};

TextEdit DrawValidatedTextImpl(const char* id, char* buffer, size_t capacity, std::string* resizable,
                               ValidatedTextSpec spec) {
  ImGui::PushID(id);
  ImGui::BeginDisabled(!spec.enabled);
  const ImGuiID input_id = ImGui::GetID(spec.input_id);
  const bool was_active = ImGui::GetActiveID() == input_id;
  std::string draft_error;
  if (spec.draft_error) {
    const auto* input = was_active ? ImGui::GetInputTextState(input_id) : nullptr;
    draft_error = spec.draft_error(input && input->TextA.Data ? input->TextA.Data : buffer);
    spec.error = draft_error.c_str();
  }
  const bool invalid = spec.enabled && spec.error && *spec.error;
  if (invalid) {
    ImGui::PushStyleColor(ImGuiCol_FrameBg, spec.warning ? WarningFillColor(0.5f) : DestructiveFillColor(0.5f));
  }
  const float reserve = spec.trailing_action ? UiPx(spec.action_width) + ImGui::GetStyle().ItemSpacing.x : 0;
  ImGui::SetNextItemWidth(
      std::max(1.0f, (spec.width > 0 ? UiPx(spec.width) : ImGui::GetContentRegionAvail().x) - reserve));
  TextEdit edit;
  if (was_active && !spec.draft_error) {
    if (const auto* input = ImGui::GetInputTextState(input_id);
        input && !input->WantReloadUserBuf && input->TextA.Data && std::strcmp(input->TextA.Data, buffer) != 0) {
      ReloadInputTextIfActive(input_id);
    }
  }
  const bool escaped = was_active && ImGui::IsKeyPressed(ImGuiKey_Escape, false);
  const bool tabbed = was_active && ImGui::IsKeyPressed(ImGuiKey_Tab, false);
  {
    std::optional<ScopedListPaste> paste;
    if (spec.preserve_paste_separators)
      paste.emplace();
    if (resizable) {
      edit.entered =
          ImGui::InputTextWithHint(spec.input_id, spec.hint, resizable, ImGuiInputTextFlags_EnterReturnsTrue);
      buffer = resizable->data();  // The resize callback may have moved the buffer.
    } else {
      edit.entered =
          ImGui::InputTextWithHint(spec.input_id, spec.hint, buffer, capacity, ImGuiInputTextFlags_EnterReturnsTrue);
    }
  }
  edit.submitted = edit.entered && (spec.draft_error ? spec.draft_error(buffer).empty() : !invalid);
  edit.edited = ImGui::IsItemEdited();
  edit.cancelled = escaped;
  edit.tabbed = tabbed;
  if (invalid) {
    ImGui::PopStyleColor();
    ItemTooltip(spec.error);
  }
  ImGui::EndDisabled();
  if (spec.trailing_action) {
    ImGui::SameLine();
    spec.trailing_action();
  }
  if (invalid) {
    ImGui::PushStyleColor(ImGuiCol_Text, spec.warning ? WarningTextColor() : DestructiveTextColor());
    ImGui::TextWrapped("%s", spec.error);
    ImGui::PopStyleColor();
  }
  ImGui::PopID();
  return edit;
}

}  // namespace

TextEdit DrawValidatedText(const char* id, char* buffer, size_t capacity, ValidatedTextSpec spec) {
  return DrawValidatedTextImpl(id, buffer, capacity, nullptr, std::move(spec));
}

TextEdit DrawValidatedText(const char* id, std::string& buffer, ValidatedTextSpec spec) {
  return DrawValidatedTextImpl(id, buffer.data(), 0, &buffer, std::move(spec));
}

void DrawCopyableTextTarget(const char* id, CanvasRect rect, const std::string& text) {
  const auto saved = ImGui::GetCursorScreenPos();
  ImGui::SetCursorScreenPos(rect.min);
  ImGui::InvisibleButton(id, { rect.max.x - rect.min.x, rect.max.y - rect.min.y });
  CopyMenuForLastItem(text.c_str());
  ImGui::SetCursorScreenPos(saved);
}

CanvasEvent RouteCanvasInput(const char* id, CanvasRect rect, const InputRoutes& routes, PressCapture& capture) {
  const ImGuiID canvas = ImGui::GetID(id);
  const ImVec2 saved = ImGui::GetCursorScreenPos();
  ImGui::SetCursorScreenPos(rect.min);
  ImGui::InvisibleButton(
      id, ImVec2(std::max(1.0f, rect.max.x - rect.min.x), std::max(1.0f, rect.max.y - rect.min.y)),
      ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
  const bool hovered = ImGui::IsItemHovered();
  ImGui::SetCursorScreenPos(saved);  // never grow/shrink the host's stable canvas
  const ImGuiIO& io = ImGui::GetIO();
  const ImVec2 position = io.MousePos;
  bool down[ImGuiMouseButton_COUNT], clicked[ImGuiMouseButton_COUNT];
  bool any_down = false;
  for (int b = 0; b < ImGuiMouseButton_COUNT; ++b) {
    down[b] = io.MouseDown[b];
    clicked[b] = ImGui::IsMouseClicked(b);
    any_down |= down[b];
  }
  const bool cancel = routes.cancel || !routes.host_available || ImGui::IsKeyPressed(ImGuiKey_Escape) ||
                      (routes.cancel_on_focus_loss && !capture.action.empty() &&
                       !ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows));
  if (!cancel) {
    for (const InputRoute& route : routes.ordered) {
      if (route.cursor == ImGuiMouseCursor_Arrow || !Admitted(route)) {
        continue;
      }
      const bool captured = !capture.action.empty() && capture.canvas == canvas && capture.action == route.key;
      const bool candidate = capture.action.empty() && hovered && (io.KeyMods & route.modifiers) == route.modifiers &&
                             Contains(route.hit, position) && (!route.press_hit || route.press_hit(position));
      if (captured || candidate) {
        ImGui::SetMouseCursor(route.cursor);
        break;
      }
    }
  }
  const bool wheel_standing = AnalyzeRegionWheelStanding();
  if (routes.wheel_owner) {
    AnalyzeRegionWheelClaim(hovered && routes.host_available && !cancel, routes.wheel_owner);
  }
  auto event = [&](CanvasPhase phase, const std::string& action, ImVec2 delta = ImVec2{}) {
    return CanvasEvent{ phase, action, position, delta, 0, false };
  };
  if (routes.escape_action && routes.host_available && !routes.cancel && !io.WantTextInput &&
      ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
    capture.action.clear();
    capture.suppressed = any_down;
    return event(CanvasPhase::kShortcut, routes.escape_action);
  }
  if (!capture.action.empty()) {
    const InputRoute* active = nullptr;
    for (const InputRoute& route : routes.ordered) {
      if (capture.action == route.key) {
        active = &route;
        break;
      }
    }
    if (cancel || capture.canvas != canvas || !active || !Admitted(*active)) {
      const auto cancelled = event(CanvasPhase::kCancel, capture.action);
      capture.action.clear();
      capture.suppressed = any_down;
      return cancelled;
    }
    const ImVec2 total(position.x - capture.origin.x, position.y - capture.origin.y);
    const float threshold = UiPx(3.0f);
    capture.moved |= total.x * total.x + total.y * total.y > threshold * threshold;
    if (!down[capture.button]) {
      auto released = event(CanvasPhase::kRelease, capture.action);
      released.stationary_release = !capture.moved && Contains(rect, position);
      capture.action.clear();
      return released;
    }
    const ImVec2 delta(position.x - capture.last.x, position.y - capture.last.y);
    capture.last = position;
    return event(CanvasPhase::kHeld, capture.action, delta);
  }
  if (cancel) {
    capture.suppressed |= any_down;
  }
  if (capture.suppressed) {
    if (!any_down) {
      capture.suppressed = false;
    }
    return {};
  }
  if (hovered && !cancel) {
    for (const InputRoute& route : routes.ordered) {
      if (route.button >= 0 && route.button < ImGuiMouseButton_COUNT && clicked[route.button] &&
          (io.KeyMods & route.modifiers) == route.modifiers && Contains(route.hit, position) && Admitted(route) &&
          (!route.press_hit || route.press_hit(position))) {
        capture = { route.key, canvas, route.button, position, position, false, false };
        auto pressed = event(CanvasPhase::kPress, capture.action);
        pressed.double_click = ImGui::IsMouseDoubleClicked(route.button);
        return pressed;
      }
    }
    if (routes.fit_action && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F))
      return event(CanvasPhase::kShortcut, routes.fit_action);
    if (routes.wheel_owner && routes.wheel_action && wheel_standing && io.MouseWheel != 0) {
      auto wheel = event(CanvasPhase::kWheel, routes.wheel_action);
      wheel.wheel = io.MouseWheel;
      return wheel;
    }
  }
  return {};
}

void CanvasTooltip::Consider(ImVec2 cursor, ImVec2 a, ImVec2 b, const std::string& label, int rank, float radius) {
  if (label.empty() || !Finite(a) || !Finite(b) || !Finite(cursor)) {
    return;
  }
  const auto closest = (a.x == b.x && a.y == b.y) ? a : ImLineClosestPoint(a, b, cursor);
  const float d = (closest.x - cursor.x) * (closest.x - cursor.x) + (closest.y - cursor.y) * (closest.y - cursor.y);
  if (d <= radius * radius && (rank > priority || (rank == priority && d < distance))) {
    text = label;
    priority = rank;
    distance = d;
  }
}

std::optional<NodeHit> DrawCurveInk(CanvasRect clip, Rows<ScreenRun> runs, Rows<EventMark> events,
                                    const CurveCursor& cursor, PickRequest pick, CurveInkStyle style,
                                    CanvasTooltip* hover, CurvePickState* candidates) {
  ImDrawList* ink = ImGui::GetWindowDrawList();
  ink->PushClipRect(clip.min, clip.max, true);
  // Include the window/child scissor, not just the host's nominal canvas, in hit geometry.
  clip = { ink->GetClipRectMin(), ink->GetClipRectMax() };
  const ImU32 base = style.base ? style.base : ImGui::GetColorU32(ImGuiCol_TextDisabled);
  const ImU32 accent = style.selected ? style.selected : ImGui::ColorConvertFloat4ToU32(AccentColor());
  const float radius = UiPx(5.0f);
  CurvePickState local;
  if (!candidates) {
    candidates = &local;
  }
  if (candidates->distance_squared < 0) {
    candidates->distance_squared = radius * radius;
  }
  std::optional<NodeHit> hit;
  auto hover_at = [&](ImVec2 a, ImVec2 b, const std::string& text, int rank) {
    if (hover && pick.hovered && Contains(clip, pick.position)) {
      hover->Consider(pick.position, a, b, text, rank, UiPx(rank ? 8 : 5));
    }
  };
  auto consider = [&](ImVec2 a, ImVec2 b, const std::optional<NodeHit>& source) {
    if (!pick.admitted || !source || !Contains(clip, pick.position)) {
      return;
    }
    // ImLineClosestPoint divides by |b-a|² for an exact point image.
    const ImVec2 closest = (a.x == b.x && a.y == b.y) ? a : ImLineClosestPoint(a, b, pick.position);
    const float dx = closest.x - pick.position.x, dy = closest.y - pick.position.y;
    const float distance = dx * dx + dy * dy;
    const bool current_piece = cursor.selected && source->curve == cursor.selected->curve;
    const bool previous_current =
        candidates->hit && cursor.selected && candidates->hit->curve == cursor.selected->curve;
    if (distance < candidates->distance_squared ||
        (distance == candidates->distance_squared && (!candidates->hit || (current_piece && !previous_current)))) {
      candidates->distance_squared = distance;
      candidates->hit = source;
      hit = source;
    }
  };
  for (const ScreenRun& run : runs) {
    for (size_t i = 0; i < run.nodes.size; ++i) {
      const auto& node = run.nodes.data[i];
      const bool selected = node.source && cursor.selected && *node.source == *cursor.selected;
      if (run.point_image && Finite(node.position) && Contains(clip, node.position)) {
        ink->AddCircle(node.position, UiPx(selected ? 5.0f : 3.0f), selected ? accent : base, 0, UiPx(1.5f));
        consider(node.position, node.position, node.source);
        hover_at(node.position, node.position, run.tooltip, 1);
      } else if (!run.point_image && i > 0) {
        ImVec2 a = run.nodes.data[i - 1].position, b = node.position;
        if (ClipLine(clip, a, b)) {
          const auto stroke = [&](ImVec2 start, ImVec2 end) {
            ink->AddLine(start, end, selected ? accent : base, UiPx(selected ? 2.5f : 1.5f));
            consider(start, end, node.source);
            hover_at(start, end, run.tooltip, 0);
          };
          if (style.dashed) {
            const float length = std::hypot(b.x - a.x, b.y - a.y);
            for (float s = 0; s < length; s += UiPx(10)) {
              const float t0 = s / length, t1 = std::min(s + UiPx(6), length) / length;
              stroke(ImVec2(a.x + (b.x - a.x) * t0, a.y + (b.y - a.y) * t0),
                     ImVec2(a.x + (b.x - a.x) * t1, a.y + (b.y - a.y) * t1));
            }
          } else {
            stroke(a, b);
          }
        }
      }
      if (selected && Finite(node.position)) {
        ink->AddCircle(node.position, UiPx(5.0f), accent, 0, UiPx(1.5f));
      }
    }
  }
  for (const EventMark& mark : events) {
    if (Finite(mark.position) && Contains(clip, mark.position)) {
      hover_at(mark.position, mark.position, mark.tooltip, mark.tooltip_priority);
      const float r = UiPx(mark.kind == EventKind::kDiamond ? 3.0f : 4.0f);
      const auto color = mark.color ? mark.color : base;
      if (mark.kind == EventKind::kCircle) {
        ink->AddCircle(mark.position, r, color, 0, UiPx(2));
      } else if (mark.kind == EventKind::kSquare) {
        ink->AddRect(ImVec2(mark.position.x - r, mark.position.y - r), ImVec2(mark.position.x + r, mark.position.y + r),
                     color, 0, 0, UiPx(2));
      } else {
        ink->AddQuad(ImVec2(mark.position.x, mark.position.y - r), ImVec2(mark.position.x + r, mark.position.y),
                     ImVec2(mark.position.x, mark.position.y + r), ImVec2(mark.position.x - r, mark.position.y), color);
      }
      if (mark.highlighted) {
        ink->AddCircle(mark.position, UiPx(9), color, 0, UiPx(2));
        ink->AddCircle(mark.position, UiPx(12), ImGui::GetColorU32(ImGuiCol_Text), 0, UiPx(1));
      }
    }
  }
  ink->PopClipRect();
  return hit;
}

void DrawToolbarSeparator(float window_width) {
  const auto& style = ImGui::GetStyle();
  const float gap = UiPx(TopBarGroupGapPt(window_width / CurrentUiScale()));
  const float spare = gap - (style.ItemSpacing.x * 2 + 1);
  ImGui::SameLine(0, style.ItemSpacing.x + TopBarGroupGapLeftExtraPx(spare));
  ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
  ImGui::SameLine(0, style.ItemSpacing.x + TopBarGroupGapRightExtraPx(spare));
}

RecordGrid::RecordGrid(const char* id, Rows<GridColumn> columns, ImGuiTableFlags flags, bool headers, ImVec2 size)
    : open_(ImGui::BeginTable(id, static_cast<int>(columns.size), flags, size)) {
  if (open_) {
    for (const auto& column : columns) {
      ImGui::TableSetupColumn(column.heading, column.policy, column.width);
    }
    if (headers) {
      ImGui::TableHeadersRow();
    }
  }
}
RecordGrid::~RecordGrid() {
  if (open_) {
    ImGui::EndTable();
  }
}
void RecordCursor::Row() const {
  ImGui::TableNextRow();
}
void RecordCursor::Next() const {
  ImGui::TableNextColumn();
}
void RecordCursor::Column(int index) const {
  ImGui::TableSetColumnIndex(index);
}
int RecordCursor::ColumnIndex() const {
  return ImGui::TableGetColumnIndex();
}
void RecordCursor::Tint(ImU32 color) const {
  ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, color);
}

bool DrawAction(const char* caption, ImVec2 size, bool compact) {
  return compact ? ImGui::SmallButton(caption) : ImGui::Button(caption, size);
}

bool DrawChoiceItem(const char* caption, bool selected, ImGuiSelectableFlags flags, ImVec2 size) {
  const bool activated = ImGui::Selectable(caption, selected, flags, size);
  if (selected) {
    ImGui::SetItemDefaultFocus();
  }
  return activated;
}

bool DrawMenuAction(const char* caption, const char* shortcut, bool selected, bool enabled) {
  return ImGui::MenuItem(caption, shortcut, selected, enabled);
}

CheckEdit DrawRowCheckbox(const char* label, bool checked, bool mixed) {
  // Keep the surrounding text editors' tab sequence intact.
  ImGui::PushItemFlag(ImGuiItemFlags_NoTabStop, true);
  const bool changed = TriStateCheckbox(label, &checked, mixed);
  ImGui::PopItemFlag();
  if (!changed) {
    return CheckEdit::kNone;
  }
  return ImGui::GetIO().KeyAlt ? CheckEdit::kAlternate : CheckEdit::kToggle;
}

bool DrawRadioChoice(const char* caption, bool selected) {
  return ImGui::RadioButton(caption, selected);
}

bool DrawNamedChoice(const char* caption, int* value, const char* const* names, int count) {
  const bool changed = ImGui::Combo(caption, value, names, count);
  RememberPopupEscapeOwner();
  return changed;
}

bool DrawNamedChoice(const char* caption, int* value, const char* names) {
  const bool changed = ImGui::Combo(caption, value, names);
  RememberPopupEscapeOwner();
  return changed;
}

std::optional<std::string> DrawCommands(const char* id, Rows<Command> commands, CommandLayout layout) {
  ImGui::PushID(id);
  // Keep every wrapped row anchored at the group's actual placement, not the window's left edge.
  ImGui::BeginGroup();
  std::optional<std::string> edit;
  float equal_width = layout.slot_width;
  if (layout.equal_width) {
    for (const auto& command : commands) {
      const char* caption = !layout.show_text && command.icon ? command.icon : command.caption;
      equal_width = std::max(equal_width, ToolbarGroupButtonWidth({ caption }));
    }
  }
  const float wrap_width = layout.wrap_width > 0 ? UiPx(layout.wrap_width) :
                           layout.equal_width    ? ImGui::GetContentRegionAvail().x :
                                                   0;
  float row_width = 0;
  int column = 0;
  for (size_t i = 0; i < commands.size; ++i) {
    const Command& command = commands.data[i];
    const auto tone = command.tone.value_or(layout.tone);
    const std::string caption = !layout.show_text && command.icon ? command.icon : command.caption;
    const float width = command.slot_width > 0 ? command.slot_width :
                        equal_width > 0        ? equal_width :
                                                 ToolbarGroupButtonWidth({ caption.c_str() });
    const float gap = command.role == Command::Role::kChoice ? 0 : ImGui::GetStyle().ItemSpacing.x;
    const bool wrap = column && ((layout.columns > 0 && column >= layout.columns) ||
                                 (wrap_width > 0 && row_width + gap + width > wrap_width));
    if (wrap) {
      column = 0;
      row_width = 0;
    }
    if (column) {
      ImGui::SameLine(0, gap);
      row_width += gap;
    }
    row_width += width;
    ++column;
    ImGui::PushID(command.key);
    const bool selected = command.role != Command::Role::kAction && command.selected;
    if (selected || command.accent) {
      PushCurrentSegmentStyle();
    }
    if (tone == CommandLayout::Tone::kRun) {
      PushGoodButtonStyle();
    } else if (tone == CommandLayout::Tone::kStop) {
      PushDestructiveStyle();
    }
    ImGui::BeginDisabled(!command.available);
    const std::string label = caption + "###command";
    if (DrawAction(label.c_str(), ImVec2(width, ImGui::GetFrameHeight())) &&
        (!selected || command.role == Command::Role::kToggle || command.allow_reselect)) {
      edit = command.alternate_key && ImGui::GetIO().KeyAlt ? command.alternate_key : command.key;
    }
    ImGui::EndDisabled();
    if (tone == CommandLayout::Tone::kRun) {
      PopGoodButtonStyle();
    } else if (tone == CommandLayout::Tone::kStop) {
      PopDestructiveStyle();
    }
    if (selected || command.accent) {
      ImGui::PopStyleColor(4);
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      if (!command.available && command.reason) {
        SetWrappedTooltip("%s", command.reason);
      } else if (command.notice) {
        SetWrappedTooltip("%s", command.notice);
      } else if (!layout.show_text && command.icon) {
        SetWrappedTooltip("%s", command.caption);
      }
    }
    ImGui::PopID();
  }
  ImGui::EndGroup();
  ImGui::PopID();
  return edit;
}

float DrawPaneSplitter(const char* id, CanvasRect rect, bool vertical, float extent, float minimum, float maximum) {
  const auto saved = ImGui::GetCursorScreenPos();
  ImGui::SetCursorScreenPos(rect.min);
  ImGui::InvisibleButton(id, ImVec2(std::max(1.0f, rect.max.x - rect.min.x), std::max(1.0f, rect.max.y - rect.min.y)));
  const bool active = ImGui::IsItemActive(), hovered = ImGui::IsItemHovered();
  if (active || hovered) {
    ImGui::SetMouseCursor(vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
  }
  if (active) {
    extent += vertical ? ImGui::GetIO().MouseDelta.x : ImGui::GetIO().MouseDelta.y;
  }
  ImGui::GetWindowDrawList()->AddRectFilled(rect.min, rect.max,
                                            ImGui::GetColorU32(active  ? ImGuiCol_SeparatorActive :
                                                               hovered ? ImGuiCol_SeparatorHovered :
                                                                         ImGuiCol_Separator));
  ImGui::SetCursorScreenPos(saved);
  return std::clamp(extent, minimum, std::max(minimum, maximum));
}

std::optional<int> DrawSelector(const char* id, const char* preview, Rows<Command> choices, float width, bool enabled,
                                const char* disabled_reason) {
  std::optional<int> edit;
  ImGui::PushID(id);
  ImGui::SetNextItemWidth(width);
  ImGui::BeginDisabled(!enabled);
  const bool opened = ImGui::BeginCombo("###selector", preview);
  ImGui::EndDisabled();
  if (!enabled) {
    ItemTooltip(disabled_reason);
  }
  if (opened) {
    for (int i = 0; i < static_cast<int>(choices.size); ++i) {
      const auto& choice = choices.data[i];
      ImGui::PushID(choice.key);
      ImGui::BeginDisabled(!choice.available);
      const std::string label = std::string(choice.caption) + "###choice";
      if (ImGui::Selectable(label.c_str(), choice.selected)) {
        edit = i;
      }
      ImGui::EndDisabled();
      ImGui::PopID();
    }
    RememberPopupEscapeOwner();
    ImGui::EndCombo();
  }
  ImGui::PopID();
  return edit;
}

bool DrawDisclosure(const char* id, const char* caption) {
  const std::string label = std::string(caption) + "###" + id;
  return DrawDisclosure(label.c_str());
}

bool DrawDisclosure(const char* caption, ImGuiTreeNodeFlags flags) {
  return ImGui::CollapsingHeader(caption, flags);
}

void DrawDashedCanvasLine(CanvasRect clip, ImVec2 a, ImVec2 b, ImU32 color, float thickness, ImDrawList* target) {
  // Clip before tessellation: perspective endpoints near the eye may be arbitrarily
  // far offscreen. Work must scale with the visible canvas, not projected length.
  if (!ClipLine(clip, a, b)) {
    return;
  }
  const float length = std::hypot(b.x - a.x, b.y - a.y);
  for (float distance = 0; distance < length; distance += UiPx(8)) {
    const auto point = [&](float t) { return ImVec2(a.x + (b.x - a.x) * t / length, a.y + (b.y - a.y) * t / length); };
    (target ? target : ImGui::GetWindowDrawList())
        ->AddLine(point(distance), point(std::min(distance + UiPx(4), length)), color, thickness);
  }
}

std::optional<ImVec2> CanvasHover() {
  return ImGui::IsItemHovered() ? std::optional<ImVec2>(ImGui::GetIO().MousePos) : std::nullopt;
}

std::optional<int> DrawCurveLegend(const char* id, Rows<Command> factors, Rows<ImU32> colors, bool vertical) {
  std::optional<int> edit;
  ImGui::PushID(id);
  const float column_x = ImGui::GetCursorScreenPos().x;
  for (int i = 0; i < static_cast<int>(factors.size); ++i) {
    if (vertical) {
      ImGui::SetCursorScreenPos(ImVec2(column_x, ImGui::GetCursorScreenPos().y));
    }
    if (i && !vertical) {
      ImGui::SameLine();
    }
    auto command = factors.data[i];
    const bool visible = command.selected;
    command.role = Command::Role::kAction;
    const std::string caption = std::string(visible ? "" : "off: ") + command.caption;
    command.caption = caption.c_str();
    if (DrawCommands(command.key, { &command, 1 })) {
      edit = i;
    }
    const auto lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
    if (i < static_cast<int>(colors.size)) {
      ImGui::GetWindowDrawList()->AddLine(
          ImVec2(lo.x + UiPx(4), hi.y - UiPx(2)), ImVec2(hi.x - UiPx(4), hi.y - UiPx(2)),
          visible ? colors.data[i] : ImGui::GetColorU32(ImGuiCol_TextDisabled), UiPx(2));
    }
  }
  ImGui::PopID();
  return edit;
}

float PopupMenuButtonWidth(const char* caption) {
  const auto& style = ImGui::GetStyle();
  return ImGui::CalcTextSize(caption, nullptr, true).x + style.FramePadding.x * 2 + style.ItemInnerSpacing.x +
         ImGui::GetFontSize();
}

void DrawPopupMenu(const char* id, const char* caption, const std::function<void()>& body, bool enabled,
                   const char* disabled_reason, const char* notice, float content_width) {
  const auto& style = ImGui::GetStyle();
  ImGui::BeginDisabled(!enabled);
  ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0, 0.5f));
  if (ImGui::Button(caption, ImVec2(PopupMenuButtonWidth(caption), 0))) {
    ImGui::OpenPopup(id);
  }
  ImGui::PopStyleVar();
  const auto trigger_min = ImGui::GetItemRectMin(), trigger_max = ImGui::GetItemRectMax();
  const float center_x = trigger_max.x - style.FramePadding.x - ImGui::GetFontSize() / 2;
  const float center_y = (trigger_min.y + trigger_max.y) / 2;
  const ImVec2 caret[]{ { center_x - UiPx(4), center_y - UiPx(2) },
                        { center_x, center_y + UiPx(2) },
                        { center_x + UiPx(4), center_y - UiPx(2) } };
  ImGui::GetWindowDrawList()->AddPolyline(caret, 3, ImGui::GetColorU32(ImGuiCol_Text), 0, UiPx(1.5f));
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    const char* help = enabled ? notice : disabled_reason;
    if (help) {
      SetWrappedTooltip("%s", help);
    }
  }
  const auto* viewport = ImGui::GetWindowViewport();
  const float window_width =
      std::min(std::max(UiPx(content_width), 1.0f) + style.WindowPadding.x * 2, viewport->WorkSize.x);
  // Explicit content size makes stretch controls usable even during the popup's first sizing frame.
  ImGui::SetNextWindowContentSize(ImVec2(std::max(1.0f, window_width - style.WindowPadding.x * 2), 0));
  ImGui::SetNextWindowSizeConstraints(ImVec2(window_width, 0), ImVec2(window_width, viewport->WorkSize.y));
  ImGui::SetNextWindowPos(ImVec2(trigger_min.x, trigger_max.y));
  if (ImGui::BeginPopup(id)) {
    const auto size = ImGui::GetWindowSize();
    ImGui::SetWindowPos(
        ImVec2(std::clamp(trigger_min.x, viewport->WorkPos.x,
                          std::max(viewport->WorkPos.x, viewport->WorkPos.x + viewport->WorkSize.x - size.x)),
               std::clamp(trigger_max.y, viewport->WorkPos.y,
                          std::max(viewport->WorkPos.y, viewport->WorkPos.y + viewport->WorkSize.y - size.y))));
    if (enabled) {
      body();
    }
    RememberPopupEscapeOwner();
    ImGui::EndPopup();
  }
}

std::optional<std::string> DrawOverlayMenu(const char* id, Rows<Command> layers, const char* caption) {
  std::optional<std::string> edit;
  DrawPopupMenu(id, caption, [&] {
    for (int i = 0; i < static_cast<int>(layers.size); ++i) {
      const auto& layer = layers.data[i];
      bool selected = layer.selected;
      const std::string label = std::string(layer.caption) + "###" + layer.key;
      ImGui::BeginDisabled(!layer.available);
      if (Checkbox(label.c_str(), &selected)) {
        edit = layer.key;
      }
      ImGui::EndDisabled();
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        const char* help = !layer.available ? layer.reason : layer.notice;
        if (help) {
          SetWrappedTooltip("%s", help);
        }
      }
    }
  });
  return edit;
}

void DrawValueTooltip(const std::string& text) {
  SetWrappedTooltip("%s", text.c_str());
}

}  // namespace components
}  // namespace lumice::gui
