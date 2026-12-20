#include "gui/edit_modals.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "IconsFontAwesome6.h"
#include "gui/app.hpp"
#include "gui/axis_presets.hpp"
#include "gui/color_window.hpp"
#include "gui/components/controls.hpp"
#include "gui/components/form_layout.hpp"
#include "gui/components/object_orbit.hpp"
#include "gui/components/picture_input.hpp"
#include "gui/components/text_navigation.hpp"
#include "gui/components/window_shell.hpp"
#include "gui/config_summary.hpp"
#include "gui/copyable_text.hpp"
#include "gui/crystal_preview.hpp"
#include "gui/crystal_renderer.hpp"
#include "gui/destructive_style.hpp"
#include "gui/edit_modal_rules.hpp"
#include "gui/face_number_overlay.hpp"
#include "gui/file_io.hpp"  // SummarizeSopExpansion (Step 3 AC4 live preview)
#include "gui/gui_constants.hpp"
#include "gui/gui_state.hpp"
#include "gui/input_text_reload.hpp"
#include "gui/panels.hpp"
#include "gui/raypath_segments.hpp"
#include "gui/secondary_window_sizing.hpp"
#include "gui/semantic_colors.hpp"
#include "gui/shape_scalar_domain.hpp"
#include "gui/spectrum_window.hpp"
#include "gui/symmetry_ui.hpp"
#include "gui/table_focus_ring.hpp"
#include "gui/theme.hpp"
#include "gui/tooltip.hpp"
#include "gui/user_defaults.hpp"
#include "gui/window_sizing.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "include/lumice_base.h"
#include "include/lumice_editor.h"
#include "include/lumice_engine.h"
#include "include/lumice_scene.h"
#include "presenter/entry_editor_presenter.hpp"

namespace lumice::gui {
enum class ActiveTab { kCrystal, kAxis, kFilter };
struct EntryEditWindow {
  GuiState* document = nullptr;
  std::optional<EntryId> binding;
  bool open = false;
  bool pending_tab = false;
  bool request_focus = false;
  bool compact = true;
  ActiveTab tab = ActiveTab::kCrystal;
  EntryEditorView editor;
  components::FloatingWindowState window;
};
EntryEditWindow g_edit;
TableFocusRing g_crystal_table_focus_ring;
int g_modal_view_crystal_id = -1;
int g_modal_mesh_hash = 0;
unsigned long long g_modal_mesh_seed_built = kPreviewFixedSampleSeed;
unsigned long long g_modal_preview_epoch = 0;
constexpr float kEditModalMinWidthVertical = 420;
constexpr float kEditModalMinWidthTwoColumn = 822;
constexpr float kShapeParamColWidth = 52;
constexpr float kShapeSyncColWidth = 29;
constexpr float kShapeRandColWidth = 32;
constexpr float kShapeSpreadColWidth = 60;
constexpr float kModalPreviewImageSize = 320;
EntryEditorPresenter Editor() {
  return EntryEditorPresenter(*g_edit.document, *g_edit.document);
}
CrystalConfig& CurrentCrystal() {
  return *Editor().ActiveCrystal();
}
AxisTriple CurrentAxes() {
  const auto& c = CurrentCrystal();
  return { c.zenith, c.azimuth, c.roll };
}
SceneDocument::Position ModalPosition() {
  return g_edit.document && g_edit.document->active_entry ? g_edit.document->Locate(*g_edit.document->active_entry) :
                                                            SceneDocument::Position{};
}
FilterConfig CurrentFilter() {
  return Editor().ActiveFilter() ? *Editor().ActiveFilter() : FilterConfig{};
}
LUMICE_CrystalKind CurrentValidationKind() {
  return CurrentCrystal().type == CrystalType::kPrism ? LUMICE_CRYSTAL_PRISM : LUMICE_CRYSTAL_PYRAMID;
}
constexpr size_t kSummandRowBufSize = kFilterTextCapacity;
constexpr uint64_t kNoSummandRowUid = UINT64_MAX;
struct SummandRowBuf {
  uint64_t uid = 0;
  uint64_t source_uid = kNoSummandRowUid;
  // The typing limit must not truncate an imported expression when another
  // row changes or a checkbox causes the entire list to be written back.
  std::vector<char> text;
  explicit SummandRowBuf(const std::string& initial = {}) : text(std::max(kSummandRowBufSize, initial.size() + 1)) {
    std::copy(initial.begin(), initial.end(), text.begin());
  }
  FilterParticipation participation{};
  bool Blank() const { return TrimRaypathSegment(text.data()).empty(); }
};
// Frame-local adapters only. Authored text is read from and written to the document, never retained.
std::vector<SummandRowBuf> ReadRows() {
  std::vector<SummandRowBuf> rows;
  for (const auto& source : Editor().FilterRows(g_edit.editor)) {
    SummandRowBuf row(source.text);
    row.uid = source.uid;
    row.source_uid = source.source_uid;
    row.participation = source.participation;
    rows.push_back(std::move(row));
  }
  return rows;
}
void WriteRows(const std::vector<SummandRowBuf>& rows) {
  std::vector<FilterRowEdit> edits;
  for (const auto& row : rows) {
    edits.push_back({ row.uid, row.source_uid, row.text.data(), row.participation });
  }
  Editor().EditFilterRows(edits, g_edit.editor);
}
void AppendBlankSummandRow(std::vector<SummandRowBuf>& rows) {
  SummandRowBuf row;
  row.uid = g_edit.editor.next_row_uid++;
  rows.push_back(row);
}
SumOfProducts BuildSopFromRows(const std::vector<SummandRowBuf>& rows) {
  SumOfProducts out;
  for (const auto& row : rows) {
    out.push_back(CompileSummand(row.text.data(), CurrentValidationKind()));
    out.back().participation = row.participation;
  }
  return out;
}
std::unordered_map<uint64_t, bool> g_equiv_open;
std::unordered_map<uint64_t, double> g_equiv_flash;
std::vector<uint64_t> g_equiv_reveal;
uint64_t g_equiv_edit_uid = kNoSummandRowUid;
struct EquivalentPicker {
  bool commuting = true, parallel_sub = false;
  std::unordered_map<std::string, bool> selected;
};
EquivalentPicker g_equiv_picker;
static components::TextHandoff g_summand_handoff;

// Find a row buffer by uid, or null when the uid is not in this frame's list.
static SummandRowBuf* FindSummandRow(std::vector<SummandRowBuf>& rows, uint64_t uid) {
  for (SummandRowBuf& r : rows) {
    if (r.uid == uid) {
      return &r;
    }
  }
  return nullptr;
}

// Resolve the InputText widget id of a row uid exactly the way the row loop does (same window,
// same PushID(uid) + "##row_text_<uid>" chain), so the stored target_id compares equal to the
// in-loop `input_id`. Only meaningful while the Filter tab is the one rendering.
static ImGuiID ResolveSummandRowInputId(uint64_t uid) {
  char text_id[64];
  snprintf(text_id, sizeof(text_id), "##row_text_%llu", static_cast<unsigned long long>(uid));
  ImGui::PushID(static_cast<int>(uid));
  ImGui::PushID("row_editor");
  const ImGuiID id = components::ControlIdentity(text_id);
  ImGui::PopID();
  ImGui::PopID();
  return id;
}

static void EndSummandHandoff() {
  g_summand_handoff.Stop();
}
static void ArmSummandHandoff(uint64_t target_uid) {
  g_summand_handoff.Arm(target_uid, ResolveSummandRowInputId(target_uid));
}

void ClearSummandKeyboardSession() {
  EndSummandHandoff();
}


namespace {

// The custom Miller-index row at the bottom of the wedge-angle dropdown: the shared input row above,
// plus the one thing that is specific to this caller — an Apply button that writes the converted
// angle into `*value`. Returns true on the frame the user applies one.
bool RenderCustomWedgeInput(const char* popup_id, float* value) {
  int h = 0;
  int k = 0;
  int l = 0;
  const CustomWedgeInputFeedback fb = RenderMillerIndexInputRow(popup_id, &h, &k, &l);

  bool applied = false;
  {
    const components::DisabledControls disabled{ !fb.can_apply };
    if (components::DrawAction("Apply##custom_wedge")) {
      *value = fb.angle_deg;
      applied = true;
      // A Selectable inside a popup closes it by itself; a Button does not. Without this the angle
      // lands but the popup stays put, which reads as nothing having happened.
      components::DismissMenu();
    }
  }
  return applied;
}

bool SliderWithPresetEdit(const char* label, float* value, float min_val, float max_val, const char* fmt,
                          SliderScale scale, const WedgePreset* presets, int preset_count, bool trailing_label = true,
                          bool focus_input_now = false) {
  components::ScalarSpec spec{ label, min_val, max_val, fmt, scale };
  spec.layout.label = trailing_label ? LabelPlacement::kTrailing : LabelPlacement::kNone;
  spec.focus_input_now = focus_input_now;
  bool changed = false;
  const float width = ImGui::GetContentRegionAvail().x;
  {
    const components::ControlGroup control_group{};
    // Leave a real action slot; the domain control's input remains the numeric owner.
    {
      const components::ControlWidth control_width{ std::max(1.0f, width - UiPx(24)) };
      if (auto edit = components::DrawDomainScalar(label, spec, *value)) {
        *value = *edit;
        changed = true;
      }
    }
    const std::string popup_id = std::string(label) + "_presets";
    if (components::DrawInlineAction((std::string("Presets##") + label).c_str())) {
      components::RequestMenu(popup_id.c_str());
    }
    if (const components::MenuPopup popup(popup_id.c_str()); popup) {
      for (int i = 0; i < preset_count; ++i) {
        if (components::DrawChoiceItem(presets[i].label, std::abs(*value - presets[i].value) < 0.05f)) {
          *value = presets[i].value;
          changed = true;
        }
      }
      ImGui::Separator();
      changed |= RenderCustomWedgeInput(popup_id.c_str(), value);
    }
  }
  return changed;
}

}  // namespace


namespace {

// Fill one row from its indices. The angle and the label both come from this single conversion, so
// a row whose label disagrees with its value is not representable.
void FillWedgePresetRow(WedgePreset& row, int h, int l, float angle_deg) {
  row.h = h;
  row.l = l;
  row.value = angle_deg;
  const std::string label = FormatWedgePresetLabel(h, l, angle_deg);
  std::snprintf(row.label, sizeof(row.label), "%s", label.c_str());
}

}  // namespace

std::vector<WedgePreset> GetWedgePresets() {
  std::vector<WedgePreset> presets;
  presets.reserve(static_cast<size_t>(kWedgePresetCount) + GetUserWedgePresets().size());

  for (int i = 0; i < kWedgePresetCount; ++i) {
    const int h = kWedgePresetIndices[i].h;
    const int l = kWedgePresetIndices[i].l;
    LUMICE_MillerConversionState state = LUMICE_MILLER_INVALID;
    float angle = 0.0f;
    const LUMICE_ErrorCode err = LUMICE_ConvertMillerIndexToWedgeAngle(h, 0, l, 3, &state, &angle, nullptr);
    assert(err == LUMICE_OK && state == LUMICE_MILLER_VALID && "built-in wedge preset must be buildable");
    (void)err;
    (void)state;
    presets.emplace_back();
    FillWedgePresetRow(presets.back(), h, l, angle);
  }

  // The user's saved shortcuts, appended — never substituted for the built-ins. If a factory value
  // is ever corrected again the user follows it, and no list can be emptied into an unusable state.
  for (const WedgeMillerTriple& triple : GetUserWedgePresets()) {
    LUMICE_MillerConversionState state = LUMICE_MILLER_INVALID;
    float angle = 0.0f;
    (void)LUMICE_ConvertMillerIndexToWedgeAngle(triple.h, triple.k, triple.l, 3, &state, &angle, nullptr);
    if (state != LUMICE_MILLER_VALID) {
      continue;
    }
    // De-duplicate against everything already listed: the built-ins first (a file repeating a
    // factory row must not show it twice), then the surviving user rows against each other.
    const bool already_listed = std::any_of(
        presets.begin(), presets.end(), [&](const WedgePreset& row) { return row.h == triple.h && row.l == triple.l; });
    if (already_listed) {
      continue;
    }
    presets.emplace_back();
    FillWedgePresetRow(presets.back(), triple.h, triple.l, angle);
  }
  return presets;
}


void OpenEditModal(const EditRequest& req, GuiState& state) {
  if (req.target == EditTarget::kNone || !ScatteringLayerEditable(state, req.layer_idx) || req.entry_idx < 0 ||
      req.entry_idx >= static_cast<int>(state.layers[req.layer_idx].entries.size())) {
    return;
  }
  state.EnsureEntityIds();
  auto& entry = state.layers[req.layer_idx].entries[req.entry_idx];
  EntryEditorPresenter(state, state).Select(entry.id);
  g_edit.document = &state;
  g_edit.binding = entry.id;
  g_edit.open = true;
  g_edit.pending_tab = true;
  g_edit.request_focus = req.request_focus;
  g_edit.tab = req.target == EditTarget::kAxis   ? ActiveTab::kAxis :
               req.target == EditTarget::kFilter ? ActiveTab::kFilter :
                                                   ActiveTab::kCrystal;
  ClearSummandKeyboardSession();
  g_equiv_open.clear();
  g_equiv_flash.clear();
  g_equiv_reveal.clear();
  g_equiv_edit_uid = kNoSummandRowUid;
  g_equiv_picker = {};
  if (entry.crystal_id != g_modal_view_crystal_id) {
    ResetCrystalViewToRepresentative();
    g_modal_view_crystal_id = entry.crystal_id;
  }
  g_modal_mesh_hash = 0;
  ++g_modal_preview_epoch;
}
static components::PressCapture g_crystal_press;

// Constant: 3D preview image size in the Compact layout's top pane. WindowPadding is applied by the
// surrounding child; see the dynamic child-size computation in RenderEditModals. The Expanded
// layout does not use it: there the image size is derived (RenderModalTwoColumn).


static float PreviewSummaryReservedHeight() {
  return 2.0f * ImGui::GetTextLineHeight() + 2.0f * ImGui::GetStyle().ItemSpacing.y;
}

static unsigned long long AdvancePreviewAnimSeed(bool has_random) {
  static unsigned long long s_anim_epoch = 0;
  static float s_anim_accum_s = 0.0f;
  static unsigned long long s_anim_seed = kPreviewFixedSampleSeed;
  if (s_anim_epoch != g_modal_preview_epoch) {
    s_anim_epoch = g_modal_preview_epoch;
    s_anim_accum_s = 0.0f;
    s_anim_seed = kPreviewFixedSampleSeed;
  }
  if (!has_random) {
    s_anim_accum_s = 0.0f;
    s_anim_seed = kPreviewFixedSampleSeed;
    return s_anim_seed;
  }
  s_anim_accum_s += components::ReadViewTiming().delta_seconds;
  constexpr float kIntervalS = static_cast<float>(kCrystalPreviewAnimIntervalMs) / 1000.0f;
  if (s_anim_accum_s >= kIntervalS) {
    s_anim_accum_s -= kIntervalS;
    s_anim_seed++;
  }
  return s_anim_seed;
}

std::string FormatCrystalPreviewSummaryBody(const CrystalConfig& crystal, const AxisDist axis[3]) {
  std::string out = " · zenith ";
  out += FormatAxisDistCell(axis[0]);
  out += " · ";
  out += CrystalTypeName(crystal.type);
  for (const HeightScalarField& field : HeightScalarFieldsForCrystal(crystal)) {
    out += " · ";
    out += kShapeScalarLabels[field.slot];
    out += " ";
    out += FormatShapeDistCell(*field.dist, field.slot);
  }
  return out;
}

std::string FormatCrystalPreviewSummary(const CrystalConfig& crystal, const AxisDist axis[3], AxisPreset label) {
  return std::string(AxisPresetLabel(label)) + FormatCrystalPreviewSummaryBody(crystal, axis);
}

static void RenderCrystalPreviewPane(GuiState& /*state*/, float preview_px) {
  auto& cr = CurrentCrystal();
  const auto axes = CurrentAxes();

  // Advance the animation ticker; a randomized shape re-samples every tick, an unrandomized one
  // stays pinned to kPreviewFixedSampleSeed (static preview).
  const bool has_random = HasActiveShapeRandomization(cr);
  const unsigned long long sample_seed = AdvancePreviewAnimSeed(has_random);

  // Rebuild gate: param OR seed changed (two fields compared separately, not merged into one hash —
  // XOR-merge could collide distinct (hash, seed) pairs and drop a rebuild). When !has_random the
  // seed is constant, so this reduces to the original param-only comparison.
  int hash = CrystalParamHash(cr);
  if (hash != g_modal_mesh_hash || sample_seed != g_modal_mesh_seed_built) {
    int result = BuildAndUploadCrystalMesh(cr, sample_seed);
    if (result != 0) {
      g_modal_mesh_hash = result;
      g_modal_mesh_seed_built = sample_seed;
    }
  }

  // Render to FBO (F8: only caller of g_crystal_renderer.Render in production;
  // no double-write with panels.cpp / thumbnail_cache.cpp).
  auto crystal_style = static_cast<CrystalStyle>(g_crystal_style);
  const auto portrait = ComputeEulerPortrait(axes.data());
  float render_rotation[16];
  ComposeCrystalPreviewRotation(g_crystal_rotation, portrait.physical_rotation, render_rotation);
  // Equivalent to model=R, view=tilt*O, retaining the renderer's native camera.
  g_crystal_renderer.Render(render_rotation, g_crystal_zoom, crystal_style);

  // -- 3D Preview (horizontally centered inside the left pane) --
  auto tex_id = static_cast<ImTextureID>(g_crystal_renderer.GetTextureId());
  float avail_w = ImGui::GetContentRegionAvail().x;
  float offset_x = (avail_w - preview_px) * 0.5f;
  if (offset_x > 0.0f) {
    components::PlaceControlX(components::ReadLayout().cursor_x + offset_x);
  }
  ImVec2 preview_pos = ImGui::GetCursorScreenPos();
  ImGui::Image(tex_id, ImVec2(preview_px, preview_px), ImVec2(0, 1), ImVec2(1, 0));

  DrawAxisGizmo(portrait, g_crystal_rotation, g_crystal_zoom, GetLastCrystalMesh(), preview_pos,
                ImVec2(preview_px, preview_px), ImGui::GetWindowDrawList());

  // Face-number overlay: use the same rotation/zoom/size used by the GL render
  // pass above so screen coords align pixel-for-pixel with the FBO texture.
  if (const auto* m = GetLastCrystalMesh(); m != nullptr) {
    float mvp[16];
    CrystalRenderer::ComputeMvp(render_rotation, g_crystal_zoom, static_cast<int>(preview_px),
                                static_cast<int>(preview_px), mvp);
    DrawFaceNumberOverlay(m, render_rotation, mvp, g_crystal_zoom, preview_pos, ImVec2(preview_px, preview_px),
                          ImGui::GetWindowDrawList(), crystal_style);
  }

  // Overlay InvisibleButton to consume mouse clicks and prevent modal window drag.
  ImGui::SetCursorScreenPos(preview_pos);
  const auto input = components::RouteTrackballInput(
      "##modal_preview_interact", { preview_pos, { preview_pos.x + preview_px, preview_pos.y + preview_px } },
      g_crystal_press);
  if (input.delta.x != 0 || input.delta.y != 0) {
    ApplyTrackballRotation(input.delta.x, input.delta.y);
  }
  if (input.wheel != 0) {
    g_crystal_zoom = std::clamp(g_crystal_zoom * (1.0f - input.wheel * .1f), .5f, 10.0f);
  }

  // Style combo + Reset View (single row — Combo / SameLine / SmallButton).
  {
    const components::ControlWidth control_width{ UiPx(120.0f) };
    components::DrawNamedChoice("##ModalCrystalStyle", &g_crystal_style, kCrystalStyleNames, kCrystalStyleCount);
  }
  ImGui::SameLine();
  if (components::DrawInlineAction("Reset View##modal")) {
    // Reset observation only; the live document parameters still determine R.
    ResetCrystalViewToRepresentative();
  }
  ImGui::SameLine();
  Checkbox("Axes", &g_crystal_axes);

  const float summary_top_y = components::ReadLayout().cursor_y;
  ImGui::Spacing();
  const std::string body = FormatCrystalPreviewSummaryBody(CurrentCrystal(), axes.data());
  const char* body_begin = body.c_str();
  const char* body_end = body_begin + body.size();
  const char* break1 = body_begin;
  {
    const components::TextWrap summary_wrap(components::ReadLayout().cursor_x + ImGui::GetContentRegionAvail().x);
    ImGui::TextDisabled("%s", AxisPresetLabel(CurrentCrystal().axis_preset));
    if (AxisLabelOutOfDomain(CurrentCrystal().axis_preset, axes.data()[0], axes.data()[1], axes.data()[2])) {
      // Zero-width joins rather than SameLine's ItemSpacing.x gap: this line is budgeted at two
      // wrapped lines in both layouts, and the worst-case summary has no 16 px of margin to spend
      // on two gaps (measured: the default gap wraps it onto a third line, which the pane clips).
      ImGui::SameLine(0.0f, 0.0f);
      {
        const components::ControlColors control_colors{ ImGuiCol_Text, WarningTextColor() };
        const std::string badge_id = ICON_FA_TRIANGLE_EXCLAMATION "###axis_label_mismatch";
        // Height pinned to the text line height as well: the icon font's own line is a couple of px
        // taller than the text's, and the summary's two-line budget counts text lines (measured, the
        // icon's natural height alone pushed the wrapped height 2 px past it).
        components::DrawChoiceItem(
            badge_id.c_str(), false, ImGuiSelectableFlags_NoAutoClosePopups,
            ImVec2(ImGui::CalcTextSize(ICON_FA_TRIANGLE_EXCLAMATION).x, ImGui::GetTextLineHeight()));
      }
      if (components::InspectItem().hovered) {
        SetWrappedTooltip(
            "%s", FormatAxisLabelMismatchTooltip(CurrentCrystal().axis_preset, axes.data()[0], axes.data()[1],
                                                 axes.data()[2], DescribeAxisPresetDomain(CurrentCrystal().axis_preset))
                      .c_str());
      }
    }
    ImGui::SameLine(0.0f, 0.0f);
    const float line1_tail_w = ImGui::GetContentRegionAvail().x;
    break1 = body_begin + components::WrappedTextPrefix(body_begin, body_end, line1_tail_w);
    if (break1 == body_end) {
      ImGui::TextDisabled("%s", body_begin);
    } else {
      ImGui::TextDisabled("%.*s", static_cast<int>(break1 - body_begin), body_begin);
    }
  }
  if (break1 != body_end) {
    // The remainder flows from the new line's start, so its wrap width is the pane's full width.
    {
      const components::TextWrap wrap{ components::ReadLayout().cursor_x + ImGui::GetContentRegionAvail().x };
      ImGui::TextDisabled("%s", break1);
    }
    components::PlaceControlY(components::ReadLayout().cursor_y - ImGui::GetStyle().ItemSpacing.y);
  }
  // Real cursor advance at the real wrap width, before the pad-up-to-budget logic below can hide a
  // genuine overrun by forcing the cursor back down to summary_bottom_y.
  const float summary_bottom_y = summary_top_y + PreviewSummaryReservedHeight();
  if (components::ReadLayout().cursor_y < summary_bottom_y) {
    // A zero-height item advances by ItemSpacing, so it is placed one ItemSpacing short of the end.
    components::PlaceControlY(summary_bottom_y - ImGui::GetStyle().ItemSpacing.y);
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
  }
}

static bool RenderWedgeTableRow(const char* label, float* value, TableFocusRing& ring) {
  components::RecordCursor{}.Row();
  components::RecordCursor{}.Next();  // Parameter
  ShapeTableParamLabel(label);
  components::RecordCursor{}.Next();  // Value — slider + input + preset dropdown, filling the cell.
  // Fetched fresh every frame this row paints: the list now carries the user's saved shortcuts, so
  // it can change between frames (see GetWedgePresets in edit_modals.hpp).
  const std::vector<WedgePreset> presets = GetWedgePresets();
  // Same shape as RenderShapeDistTableRow's Value column: the box's id derived in this ID scope
  // by the rule that names it, the [slider][box][▼] group taken out of ImGui's own Tab walk.
  ImGui::PushID(label);
  const std::string input_id = std::string("##") + label + "###scalar_input";
  const bool focus_value = ring.Register(RingColumn::kValue, components::ControlIdentity(input_id.c_str()));
  ImGui::PopID();
  bool changed = false;
  {
    const components::ControlFlag control_flags{ ImGuiItemFlags_NoTabStop, true };
    changed = SliderWithPresetEdit(label, value, 0.1f, 90.0f, "%.3f", SliderScale::kLinear, presets.data(),
                                   static_cast<int>(presets.size()),
                                   /*trailing_label=*/false, focus_value);
  }
  constexpr int kWedgeContentColumns = 2;  // Parameter + Value
  for (int col = kWedgeContentColumns; col < kShapeTableColumnCount; ++col) {
    components::RecordCursor{}.Next();
  }
  IM_ASSERT(components::RecordCursor{}.ColumnIndex() + 1 == kShapeTableColumnCount &&
            "RenderWedgeTableRow must advance exactly kShapeTableColumnCount columns");
  return changed;
}

// Crystal tab body: type radio + a single shape-parameter property table + a zero-indent Face
// Distance collapsible section (also inside the table). Preview / style / reset live in the
// persistent left pane (see RenderCrystalPreviewPane) so they remain visible on Axis / Filter tabs.
static void RenderCrystalModal(GuiState& /*state*/) {
  auto& cr = CurrentCrystal();
  auto presenter = Editor();

  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Name");
  ImGui::SameLine();
  {
    char name_buf[64];
    snprintf(name_buf, sizeof(name_buf), "%s", cr.name.c_str());
    components::ValidatedTextSpec name_spec;
    name_spec.hint = "unnamed — shown as its pool id everywhere";
    name_spec.width = (ImGui::GetContentRegionAvail().x - InfoIconAdvance()) / CurrentUiScale();
    name_spec.input_id = "##crystal_name";
    if (components::DrawValidatedText("crystal_name", name_buf, sizeof(name_buf), name_spec).edited) {
      cr.name = name_buf;
    }
    InfoIcon("crystal_name_help",
             "A name for this crystal, shown on its card and wherever a colour class refers to it.\n"
             "Names need not be unique — the pool id stays visible alongside so two crystals sharing\n"
             "a name are still tellable apart.");
  }

  ImGui::Spacing();

  // -- Crystal type --
  int type_int = static_cast<int>(cr.type);
  if (components::DrawRadioChoice("Prism##modal", &type_int, 0)) {
    cr.type = CrystalType::kPrism;
  }
  ImGui::SameLine();
  if (components::DrawRadioChoice("Pyramid##modal", &type_int, 1)) {
    cr.type = CrystalType::kPyramid;
  }

  ImGui::Spacing();

  // The Tab ring spans BOTH tables below (shape parameters and Face Distance): one BeginFrame
  // before the first, one EndFrame after the second, so Face Distance's boxes sort behind the
  // shape rows' in each column. The Name box and the type radios above are outside it on purpose.
  g_crystal_table_focus_ring.BeginFrame();

  const ImGuiTableFlags kTableFlags =
      ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg;
  const components::GridColumn columns[] = {
    { "Param", ImGuiTableColumnFlags_WidthFixed, UiPx(kShapeParamColWidth) },
    { "Value", ImGuiTableColumnFlags_WidthStretch, 1 },
    { "Sync", ImGuiTableColumnFlags_WidthFixed, UiPx(kShapeSyncColWidth) },
    { "Rand", ImGuiTableColumnFlags_WidthFixed, UiPx(kShapeRandColWidth) },
    { "Spread", ImGuiTableColumnFlags_WidthFixed, UiPx(kShapeSpreadColWidth) },
  };

  if (const components::RecordGrid grid("##shape_params", { columns, kShapeTableColumnCount }, kTableFlags, true);
      grid) {
    if (cr.type == CrystalType::kPrism) {
      RenderShapeDistTableRow("Height##modal_cr", presenter, LUMICE_SHAPE_SCALAR_HEIGHT, g_crystal_table_focus_ring);
    } else {
      RenderShapeDistTableRow("Prism H##modal_cr", presenter, LUMICE_SHAPE_SCALAR_PRISM_H, g_crystal_table_focus_ring);
      RenderShapeDistTableRow("Upper H##modal_cr", presenter, LUMICE_SHAPE_SCALAR_UPPER_H, g_crystal_table_focus_ring);
      RenderShapeDistTableRow("Lower H##modal_cr", presenter, LUMICE_SHAPE_SCALAR_LOWER_H, g_crystal_table_focus_ring);
      RenderWedgeTableRow("Upper A##modal_cr", &cr.upper_alpha, g_crystal_table_focus_ring);
      RenderWedgeTableRow("Lower A##modal_cr", &cr.lower_alpha, g_crystal_table_focus_ring);
    }
  }

  if (components::DrawDisclosure("Face Distance##modal")) {
    if (const components::RecordGrid grid("##face_dist_params", { columns, kShapeTableColumnCount }, kTableFlags);
        grid) {
      for (int i = 0; i < 6; i++) {
        char label[32];
        snprintf(label, sizeof(label), "Face %d##modal_fd", i + 3);
        RenderShapeDistTableRow(label, presenter, LUMICE_SHAPE_SCALAR_FACE_0 + i, g_crystal_table_focus_ring);
      }
    }
  }
  g_crystal_table_focus_ring.EndFrame();

  // -- Reset All (Crystal tab) --
  // Resets shape parameters to defaults. Preserves type/name/axis (axis lives
  // in a sibling tab); the frame tail applies the edited shape.
  ImGui::Spacing();
  if (components::DrawAction("Reset All##modal_cr", ImVec2(UiPx(120.0f), 0.0f))) {
    Editor().ResetShape();
  }
}


static void RenderAxisModal(GuiState&) {
  auto& crystal = CurrentCrystal();
  std::array<components::Command, kAxisPresetCount> chips;
  for (size_t i = 0; i < chips.size(); ++i) {
    const auto& preset = kAxisPresets[i];
    chips[i] = { preset.label,
                 preset.label,
                 nullptr,
                 true,
                 nullptr,
                 components::Command::Role::kChoice,
                 preset.id == crystal.axis_preset,
                 "Remembers the current label's parameters, loads the chosen label's memory or definition." };
  }
  ImGui::TextUnformatted("Label:");
  ImGui::SameLine();
  components::CommandLayout layout;
  layout.wrap_width = ImGui::GetContentRegionAvail().x / CurrentUiScale();
  if (auto chosen = components::DrawCommands("axis_labels", { chips.data(), chips.size() }, layout)) {
    for (const auto& preset : kAxisPresets) {
      if (*chosen != preset.label) {
        continue;
      }
      std::optional<AxisTriple> definition;
      if (preset.id != AxisPreset::kCustom) {
        definition = AxisTriple{ EffectiveAxisPresetDist(preset, AxisSlot::kZenith),
                                 EffectiveAxisPresetDist(preset, AxisSlot::kAzimuth),
                                 EffectiveAxisPresetDist(preset, AxisSlot::kRoll) };
      }
      if (Editor().ChooseAxisPreset(preset.id, definition, g_edit.editor)) {
        ResetCrystalViewToRepresentative();
      }
    }
  }
  ImGui::Separator();
  AxisDist* axes[]{ &crystal.zenith, &crystal.azimuth, &crystal.roll };
  const char* names[]{ "Zenith", "Azimuth", "Roll" };
  AxisGizmoFocus focus = AxisGizmoFocus::kNone;
  for (int i = 0; i < 3; ++i) {
    {
      const components::ControlGroup control_group{};
      auto proposal = *axes[i];
      if (RenderAxisDist(names[i], proposal, 0, i == 0 ? 180 : 360)) {
        Editor().SetAxis(i, proposal);
      }
    }
    if (components::InspectItem().hovered || components::InspectItem().active) {
      focus = static_cast<AxisGizmoFocus>(i);
    }
  }
  SetAxisGizmoFocus(focus);
  const bool custom = crystal.axis_preset == AxisPreset::kCustom;
  {
    const components::DisabledControls disabled{ custom };
    if (components::DrawAction("Reset All##axis_reset")) {
      const auto& preset = AxisPresetEntryFor(crystal.axis_preset);
      Editor().ResetAxis({ EffectiveAxisPresetDist(preset, AxisSlot::kZenith),
                           EffectiveAxisPresetDist(preset, AxisSlot::kAzimuth),
                           EffectiveAxisPresetDist(preset, AxisSlot::kRoll) });
    }
  }
}
static int FirstFaceTheCrystalLacks(const char* row_text, const LUMICE_CrystalParam& crystal, int symmetry) {
  for (const auto& factor : ParseSummandText(row_text)) {
    for (int face : FactorFaceNumbers(factor)) {
      const bool legal = face == 1 || face == 2 || (face >= 3 && face <= 8) || (face >= 13 && face <= 18) ||
                         (face >= 23 && face <= 28);
      if (!legal || LUMICE_CouldFilterMatchFace(&crystal, face, symmetry) == 0) {
        return face;
      }
    }
  }
  return 0;
}

static void RenderSummandTabGuard(std::vector<SummandRowBuf>& rows) {
  auto* target = FindSummandRow(rows, g_summand_handoff.target_uid);
  g_summand_handoff.TabAway(target ? target->text.data() : nullptr, target ? target->text.size() : 0);
}

static bool EquivalentPathPresent(const std::vector<SummandRowBuf>& rows, const std::string& path) {
  return HasEquivalentPath(BuildSopFromRows(rows), path, CurrentValidationKind());
}

static void MarkEquivalentJoin(uint64_t uid) {
  g_equiv_flash[uid] = components::ReadViewTiming().seconds + 1.2;
  g_equiv_reveal.push_back(uid);
}

// Called under a stable row UID, outside the iteration's mutation boundary. The popup returns
// proposed strings; its caller inserts them after all borrowed row references have expired.
static void RenderEquivalentActions(const SummandRowBuf& row, const EquivalentRow& desc,
                                    const LUMICE_CrystalParam& crystal, int symmetry,
                                    const std::vector<SummandRowBuf>& rows, std::vector<std::string>& additions,
                                    bool& reverse_insert) {
  bool open_picker = false;
  const std::string action_id = ICON_FA_ELLIPSIS "##row_actions_" + std::to_string(row.uid);
  if (components::DrawInlineAction(action_id.c_str())) {
    components::RequestMenu("row_actions");
  }
  if (components::InspectItem().hovered) {
    SetWrappedTooltip("Path actions");
  }
  if (const components::MenuPopup popup("row_actions"); popup) {
    open_picker = components::DrawMenuAction("Expand equivalent paths...");
    auto faces = ParseRaypathSegment(desc.path);
    std::reverse(faces.begin(), faces.end());
    const std::string reversed = LiteralPathText(faces);
    const char* reason = nullptr;
    if (reversed == desc.path) {
      reason = "This path is a palindrome.";
    } else if (EquivalentPathPresent(rows, reversed)) {
      reason = "The reversed path is already in the filter.";
    } else if (desc.endpoints && faces.front() != faces.back()) {
      reason = "Unequal endpoints conflict with this row's entry:/exit: factors.";
    } else if (AtSummandRowCap(rows.size())) {
      reason = "Maximum OR rows reached.";
    } else if (ReplaceEquivalentPath(row.text.data(), desc, reversed).size() >= kSummandRowBufSize) {
      reason = "The reversed row exceeds the editor text capacity.";
    }
    if (components::DrawMenuAction("Insert reversed path", nullptr, false, reason == nullptr)) {
      additions.push_back(ReplaceEquivalentPath(row.text.data(), desc, reversed));
      reverse_insert = true;
    }
    if (components::InspectItem(ImGuiHoveredFlags_AllowWhenDisabled).hovered) {
      SetWrappedTooltip(
          "%sQuick-input shortcut (not an equivalent path). Reversing entry and exit faces generally produces a "
          "different halo on oriented crystals.",
          reason ? (std::string(reason) + "\n").c_str() : "");
    }
  }
  if (open_picker) {
    g_equiv_picker = {};
    components::RequestMenu("equivalent_paths");
  }
  components::BoundNextMenu(ImVec2(UiPx(340), 0), ImVec2(UiPx(580), UiPx(550)));
  const components::MenuPopup equivalent_popup("equivalent_paths");
  if (!equivalent_popup) {
    return;
  }
  ImGui::TextUnformatted("Equivalent raypaths");
  InfoIcon("equivalent_help",
           "Same outgoing halo position/shape at every crystal orientation; energy and visibility may differ. "
           "Distinct from P/B/D crystal symmetry and path reversal.");
  const bool commuting_changed = Checkbox("Reorder commuting reflections", &g_equiv_picker.commuting);
  if (components::InspectItem().hovered) {
    SetWrappedTooltip(
        "Reorder perpendicular or parallel internal reflections, such as basal faces 1/2 across "
        "prism faces 3–8.");
  }
  const bool parallel_changed = Checkbox("Swap parallel opposite faces", &g_equiv_picker.parallel_sub);
  if (components::InspectItem().hovered) {
    SetWrappedTooltip("Replace internal reflections with parallel opposite faces, such as 1 <-> 2 or 3 <-> 6.");
  }
  if (commuting_changed || parallel_changed) {
    g_equiv_picker.selected.clear();
  }
  const unsigned flags = (g_equiv_picker.commuting ? LUMICE_RAYPATH_EXPAND_COMMUTING : 0u) |
                         (g_equiv_picker.parallel_sub ? LUMICE_RAYPATH_EXPAND_PARALLEL_SUB : 0u);
  const auto expansion = ExpandEquivalentPaths(crystal, desc.path, flags, symmetry);
  if (!expansion.available) {
    ImGui::TextWrapped("Equivalent paths are unavailable for this path/crystal configuration.");

    return;
  }
  const auto& paths = expansion.paths;
  const auto& covered = expansion.covered_by_pbd;
  std::vector<std::string> selected;
  // Keep refusal/Insert visible even for an overflowing 64-member answer.
  ImGui::BeginChild("##equiv_variants",
                    ImVec2(UiPx(400), std::min(UiPx(240), paths.size() * components::ReadLayout().line_with_spacing)),
                    ImGuiChildFlags_Borders);
  for (size_t i = 0; i < paths.size(); ++i) {
    const auto& path = paths[i];
    const bool present = EquivalentPathPresent(rows, path);
    auto [it, inserted] = g_equiv_picker.selected.emplace(path, !present && !covered.at(i));
    ImGui::PushID(path.c_str());
    {
      const components::DisabledControls disabled{ present };
      Checkbox(path.c_str(), &it->second);
    }
    if (components::InspectItem(ImGuiHoveredFlags_AllowWhenDisabled).hovered) {
      SetWrappedTooltip("%s%s", path.c_str(),
                        present       ? "\nAlready in filter" :
                        covered.at(i) ? "\nCovered by P/B/D" :
                                        "");
    }
    if (present || covered.at(i)) {
      ImGui::SameLine();
      ImGui::TextDisabled("%s", present ? "Already in filter" : "Covered by P/B/D");
    }
    if (!present && it->second) {
      selected.push_back(ReplaceEquivalentPath(row.text.data(), desc, path));
    }
    ImGui::PopID();
  }
  ImGui::EndChild();
  const char* refusal = EquivalentInsertionRefusal(rows.size(), selected, expansion.overflow);
  if (refusal) {
    components::DrawStatusText(WarningTextColor(), "%s", refusal);
  }
  {
    const components::DisabledControls disabled{ refusal || selected.empty() };
    if (components::DrawAction("Insert##equivalent_insert")) {
      additions = std::move(selected);
      components::DismissMenu();
    }
  }
}

// Only a manual change starts a new combination in place of the recoverable one.
static void BeginManualFilterSelection(std::vector<SummandRowBuf>& rows, bool& solo) {
  CommitFilterSolo(rows);
  solo = false;
  for (auto& row : rows) {
    row.participation.restore_enabled = false;
  }
}

// Checkbox marks and counts always show the actual selection. A plain
// click during Solo starts editing that selection. Alt-click restores the
// saved choices, which stay attached to their rows across insertions.
static void DrawRowParticipation(std::vector<SummandRowBuf>& rows, SummandRowBuf& row, bool& solo) {
  const std::string id = "##row_enabled_" + std::to_string(row.uid);
  const bool blank = row.Blank();
  const components::DisabledControls disabled{ blank };
  const bool selected = !blank && row.participation.Selected(solo);
  const auto edit = components::DrawRowCheckbox(id.c_str(), selected);
  if (edit == components::CheckEdit::kAlternate) {
    const bool enter = !row.participation.solo;
    for (auto& item : rows) {
      item.participation.solo = false;
    }
    row.participation.solo = enter;
    solo = enter;
  } else if (edit == components::CheckEdit::kToggle) {
    BeginManualFilterSelection(rows, solo);
    row.participation.enabled = !selected;
  }
  components::ItemTooltip("Toggle this OR row. Alt+click to solo, switch rows or restore the previous selection.");
  ImGui::SameLine();
}

static void RenderSummandRowList(std::vector<SummandRowBuf>& rows) {
  const auto kind = CurrentValidationKind();
  const auto filter = CurrentFilter();
  LUMICE_CrystalParam crystal_param{};
  FillCrystalParam(CurrentCrystal(), &crystal_param);
  const int filter_symmetry = (filter.sym_p ? LUMICE_RAYPATH_SYMMETRY_P : 0) |
                              (filter.sym_b ? LUMICE_RAYPATH_SYMMETRY_B : 0) |
                              (filter.sym_d ? LUMICE_RAYPATH_SYMMETRY_D : 0);
  size_t delete_idx = static_cast<size_t>(-1);
  // The keyboard flow's per-frame events, applied after the loop like delete_idx: inserting or
  // erasing mid-iteration would invalidate `row` and shift the ids under the remaining rows.
  size_t enter_insert_idx = static_cast<size_t>(-1);
  uint64_t enter_insert_source = kNoSummandRowUid;
  size_t esc_delete_idx = static_cast<size_t>(-1);
  bool handoff_submitted_this_frame = false;

  g_summand_handoff.BeginFrame();

  const float frame_pad_x = ImGui::GetStyle().FramePadding.x;
  const float item_spacing_x = ImGui::GetStyle().ItemSpacing.x;
  const float del_btn_w = ImGui::CalcTextSize(ICON_FA_XMARK).x + frame_pad_x * 2.0f;
  const float action_btn_w = ImGui::CalcTextSize(ICON_FA_ELLIPSIS).x + frame_pad_x * 2.0f;
  const float row_item_width = -(del_btn_w + item_spacing_x);
  std::vector<std::string> additions;
  bool reverse_insert = false;
  size_t addition_source = 0;

  if (g_equiv_edit_uid != kNoSummandRowUid &&
      components::ActiveControl() != ResolveSummandRowInputId(g_equiv_edit_uid) &&
      !(g_summand_handoff.active && g_summand_handoff.target_uid == g_equiv_edit_uid)) {
    MarkEquivalentJoin(g_equiv_edit_uid);
    g_equiv_edit_uid = kNoSummandRowUid;
  }
  // Preserve the departing editor's identity even if a different InputText renders first and
  // takes focus this frame. Its blur must still reveal/flash the cluster it joins.
  const uint64_t editing_uid = g_equiv_edit_uid;
  std::vector<EquivalentRow> descriptions;
  std::unordered_map<std::string, std::vector<size_t>> buckets;
  for (size_t i = 0; i < rows.size(); ++i) {
    const auto& row = rows[i];
    descriptions.push_back(DescribeEquivalentRow(row.text.data(), kind));
    // A focused editor (and a crossing into it) stays an ordinary row until blur/commit.
    if (!descriptions.back().path.empty() && components::ActiveControl() != ResolveSummandRowInputId(row.uid) &&
        !(g_summand_handoff.active && g_summand_handoff.target_uid == row.uid)) {
      buckets[descriptions.back().residual].push_back(i);
    }
  }
  std::vector<size_t> representatives(rows.size());
  std::vector<std::vector<size_t>> clusters(rows.size());
  for (size_t i = 0; i < representatives.size(); ++i) {
    representatives[i] = i;
  }
  for (const auto& [residual, indices] : buckets) {
    std::vector<const char*> paths;
    for (size_t index : indices) {
      paths.push_back(descriptions[index].path.c_str());
    }
    std::vector<int> groups(indices.size(), -1);
    if (LUMICE_GroupEquivalentRaypathTexts(&crystal_param, paths.data(), static_cast<int>(paths.size()),
                                           groups.data()) == LUMICE_OK) {
      for (size_t j = 0; j < indices.size(); ++j) {
        if (groups[j] >= 0) {
          representatives[indices[j]] = indices[static_cast<size_t>(groups[j])];
        }
      }
    }
  }
  for (size_t i = 0; i < representatives.size(); ++i) {
    clusters[representatives[i]].push_back(i);
  }
  for (uint64_t uid : g_equiv_reveal) {
    for (size_t i = 0; i < rows.size(); ++i) {
      if (rows[i].uid == uid && clusters[representatives[i]].size() >= 2) {
        g_equiv_open[rows[representatives[i]].uid] = true;
      }
    }
  }
  g_equiv_reveal.clear();

  bool solo = HasFilterSolo(rows);
  const auto selected = [&](const auto& r) { return !r.Blank() && r.participation.Selected(solo); };
  const auto total = std::count_if(rows.begin(), rows.end(), [](const auto& r) { return !r.Blank(); });
  const auto count = std::count_if(rows.begin(), rows.end(), selected);
  {
    const components::DisabledControls disabled{ total == 0 };
    if (components::DrawRowCheckbox("All##filter_rows", total && count == total, count && count < total) !=
        components::CheckEdit::kNone) {
      BeginManualFilterSelection(rows, solo);
      for (auto& r : rows) {
        if (!r.Blank()) {
          r.participation.enabled = count != total;
        }
      }
    }
  }
  ImGui::SameLine();
  if (solo) {
    const auto target = std::find_if(rows.begin(), rows.end(), selected);
    ImGui::Text("Solo · row %zu", static_cast<size_t>(target - rows.begin()) + 1);
  } else if (std::none_of(filter.param.begin(), filter.param.end(), [](const auto& r) { return r.Active(false); })) {
    ImGui::TextUnformatted("No active filter");
  } else {
    ImGui::TextDisabled("%td/%td enabled", count, total);
  }
  ImGui::SameLine();
  ImGui::TextDisabled("Alt+click to %s", solo ? "restore" : "solo");
  if (!solo && std::any_of(rows.begin(), rows.end(), [](const auto& r) { return r.participation.restore_enabled; })) {
    if (components::DrawAction("Restore selection##filter_restore")) {
      RestoreFilterSelection(rows);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Solo draft omitted");
  }

  for (size_t i = 0; i < rows.size(); ++i) {
    if (representatives[i] != i) {
      continue;
    }
    auto& row = rows[i];
    ImGui::PushID(static_cast<int>(row.uid));
    const auto& desc = descriptions[i];
    if (clusters[i].size() >= 2) {
      bool& open = g_equiv_open[row.uid];
      const auto& members = clusters[i];
      const size_t checked = std::count_if(members.begin(), members.end(), [&](size_t m) { return selected(rows[m]); });
      const std::string cluster_id = "##cluster_enabled_" + std::to_string(row.uid);
      if (components::DrawRowCheckbox(cluster_id.c_str(), checked == members.size(),
                                      checked && checked < members.size()) != components::CheckEdit::kNone) {
        BeginManualFilterSelection(rows, solo);
        for (size_t member : members) {
          rows[member].participation.enabled = checked != members.size();
        }
      }
      components::ItemTooltip("Toggle all equivalent paths in this cluster.");
      ImGui::SameLine();
      const std::string label = std::string(open ? ICON_FA_CHEVRON_DOWN " " : ICON_FA_CHEVRON_RIGHT " ") +
                                std::to_string(checked) + "/" + std::to_string(members.size()) + " equiv · " +
                                desc.path + (desc.residual.empty() ? "" : " & " + desc.residual) + "###equiv_cluster";
      {
        const components::ControlColors dim({ { ImGuiCol_Text, components::ControlColor(ImGuiCol_TextDisabled) } },
                                            checked == 0);
        if (components::DrawAction(
                label.c_str(),
                ImVec2(std::max(UiPx(40), ImGui::GetContentRegionAvail().x - action_btn_w - item_spacing_x), 0))) {
          open = !open;
        }
      }
      ImGui::SameLine();
      const size_t previous_additions = additions.size();
      RenderEquivalentActions(row, desc, crystal_param, filter_symmetry, rows, additions, reverse_insert);
      if (additions.size() != previous_additions) {
        addition_source = i;
      }
      if (open) {
        const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        bool first_chip = true;
        for (size_t member : clusters[i]) {
          auto& chip = rows[member];
          const std::string chip_label = ICON_FA_XMARK "###equiv_chip_" + std::to_string(chip.uid);
          const float width = ImGui::GetFrameHeight() + item_spacing_x +
                              ImGui::CalcTextSize(descriptions[member].path.c_str()).x + del_btn_w +
                              ImGui::GetStyle().ItemInnerSpacing.x;
          if (!first_chip && components::InspectItem().max.x + item_spacing_x + width <= right) {
            ImGui::SameLine();
          }
          const auto flash = g_equiv_flash.find(chip.uid);
          const bool flashing = flash != g_equiv_flash.end() && flash->second > components::ReadViewTiming().seconds;
          // The path is a read-only chip; only its trailing cross deletes the OR member.
          {
            const components::ControlGroup control_group{};
            DrawRowParticipation(rows, chip, solo);
            {
              const components::ControlColors dim(
                  { { ImGuiCol_Text, components::ControlColor(ImGuiCol_TextDisabled) } }, !selected(chip));
              const components::TextWrap wrap{ components::ReadLayout().cursor_x +
                                               std::max(UiPx(20), right - ImGui::GetCursorScreenPos().x - del_btn_w -
                                                                      ImGui::GetStyle().ItemInnerSpacing.x) };
              ImGui::TextUnformatted(descriptions[member].path.c_str());
            }

            ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
            PushDestructiveStyle();
            if (components::DrawInlineAction(chip_label.c_str())) {
              delete_idx = member;
            }
            PopDestructiveStyle();
          }
          if (flashing) {
            ImGui::GetWindowDrawList()->AddRect(components::InspectItem().min, components::InspectItem().max,
                                                ImGui::GetColorU32(ImGuiCol_NavCursor), UiPx(3));
          }
          first_chip = false;
        }
      }
      ImGui::PopID();
      continue;
    }

    DrawRowParticipation(rows, row, solo);
    const auto v = ValidateSummandText(row.text.data(), kind);
    const bool is_empty = row.Blank();
    const char* validation_hint = v.state == LUMICE_RAYPATH_VALID      ? nullptr :
                                  !v.message.empty()                   ? v.message.c_str() :
                                  v.state == LUMICE_RAYPATH_INCOMPLETE ? "Incomplete" :
                                                                         "Invalid";
    char text_id[64];
    snprintf(text_id, sizeof(text_id), "##row_text_%llu", static_cast<unsigned long long>(row.uid));
    ImGui::PushID("row_editor");
    const ImGuiID input_id = components::ControlIdentity(text_id);
    ImGui::PopID();
    bool enter_accepted = false;
    ImGuiID active_before_input = 0;
    {
      const components::ControlColors dim({ { ImGuiCol_Text, components::ControlColor(ImGuiCol_TextDisabled) } },
                                          !selected(row));
      const components::ControlWidth control_width{ desc.path.empty() ?
                                                        row_item_width :
                                                        row_item_width - action_btn_w - item_spacing_x };
      const ImGuiID active_id = components::ActiveControl();
      const auto crossing = g_summand_handoff.BeforeField(input_id, row.text.data(), row.text.size());
      if (crossing == components::TextHandoff::Event::kCancel && row.Blank()) {
        esc_delete_idx = i;
      } else if (crossing == components::TextHandoff::Event::kEnter && !AtSummandRowCap(rows.size())) {
        enter_insert_idx = i + 1;
        enter_insert_source = row.uid;
      }
      handoff_submitted_this_frame |= crossing == components::TextHandoff::Event::kFocus;
      // Row navigation consumes raw Enter, not validated submission: incomplete and invalid drafts
      // must navigate too. Only the input that actually processed Enter can claim the event.
      active_before_input = active_id;  // this frame's owner of the box, entering the call
      enter_accepted =
          components::DrawValidatedText("row_editor", row.text.data(), row.text.size(),
                                        { "",
                                          validation_hint,
                                          std::max(1.0f, ImGui::GetContentRegionAvail().x - del_btn_w - item_spacing_x -
                                                             (desc.path.empty() ? 0 : action_btn_w + item_spacing_x)) /
                                              CurrentUiScale(),
                                          0,
                                          {},
                                          text_id,
                                          v.state == LUMICE_RAYPATH_INCOMPLETE })
              .entered;
      g_summand_handoff.AfterField(input_id, row.text.data(), row.text.size());
      if (components::ActiveControl() == input_id) {
        g_equiv_edit_uid = row.uid;
      } else if (editing_uid == row.uid && !(g_summand_handoff.active && g_summand_handoff.target_uid == row.uid)) {
        MarkEquivalentJoin(row.uid);
        if (g_equiv_edit_uid == row.uid) {
          g_equiv_edit_uid = kNoSummandRowUid;
        }
      }
    }

    if (enter_accepted) {
      if (!AtSummandRowCap(rows.size())) {
        enter_insert_idx = i + 1;
        enter_insert_source = row.uid;
      }
    } else if (active_before_input == input_id && components::ActiveControl() == 0 &&
               components::TextEscapeRequested() && !components::UnclaimedPrimaryPress() && row.Blank()) {
      esc_delete_idx = i;
    }

    if (!desc.path.empty()) {
      ImGui::SameLine();
      const size_t previous_additions = additions.size();
      RenderEquivalentActions(row, desc, crystal_param, filter_symmetry, rows, additions, reverse_insert);
      if (additions.size() != previous_additions) {
        addition_source = i;
      }
    }
    ImGui::SameLine();
    char del_id[64];
    snprintf(del_id, sizeof(del_id), ICON_FA_XMARK "##row_delete_%llu", static_cast<unsigned long long>(row.uid));
    // Match crystal-card / spectrum-row convention: red destructive style. Always live, the last
    // row included — deleting it lands on the same one-blank-row state as clearing its text, and
    // the refill below is what keeps the list from ever being empty.
    PushDestructiveStyle();
    if (components::DrawInlineAction(del_id)) {
      delete_idx = i;
    }
    PopDestructiveStyle();

    // Draft feedback is local to the row; it never blocks navigation or duplication.
    if (!is_empty) {
      switch (v.state) {
        case LUMICE_RAYPATH_VALID:
          // Valid text can still name a face this shape does not have: the row then matches
          // nothing through it. A warning, not an error — the filter commits as written.
          if (const int face = FirstFaceTheCrystalLacks(row.text.data(), crystal_param, filter_symmetry); face != 0) {
            {
              const components::ControlColors control_colors{ ImGuiCol_Text, WarningTextColor() };
              ImGui::TextWrapped(
                  "Row %zu: face %d does not exist on this crystal's shape, so this row matches nothing.", i + 1, face);
            }
          }
          break;
        case LUMICE_RAYPATH_INCOMPLETE:
        case LUMICE_RAYPATH_INVALID:
          break;  // DrawValidatedText owns persistent draft feedback.
      }
    }

    ImGui::PopID();
  }

  auto* handoff_target = FindSummandRow(rows, g_summand_handoff.target_uid);
  g_summand_handoff.EndFrame(handoff_submitted_this_frame, handoff_target ? handoff_target->text.data() : nullptr,
                             handoff_target ? handoff_target->text.size() : 0);

  if (esc_delete_idx != static_cast<size_t>(-1)) {
    const uint64_t dying_source = rows[esc_delete_idx].source_uid;
    uint64_t refocus_uid = kNoSummandRowUid;
    if (dying_source != kNoSummandRowUid) {
      for (const SummandRowBuf& candidate : rows) {
        if (candidate.uid == dying_source) {
          refocus_uid = dying_source;
          break;
        }
      }
    }
    if (refocus_uid == kNoSummandRowUid) {
      if (esc_delete_idx > 0) {
        refocus_uid = rows[esc_delete_idx - 1].uid;
      } else if (esc_delete_idx + 1 < rows.size()) {
        refocus_uid = rows[esc_delete_idx + 1].uid;
      }
    }
    rows.erase(rows.begin() + static_cast<std::ptrdiff_t>(esc_delete_idx));
    if (rows.empty()) {
      AppendBlankSummandRow(rows);
      refocus_uid = rows.back().uid;
    }
    // The surviving row takes the keyboard back: a refocus handoff, same crossing machinery as a
    // creation. The dying row's own `source_uid` is what made the survivor "the Enter source" —
    // the transaction needs no identity of its own beyond the target.
    if (refocus_uid != kNoSummandRowUid) {
      ArmSummandHandoff(refocus_uid);
    }
    // A mouse delete of another row in the same frame is pathological (the click itself ends the
    // edit without an Esc key), but compensating the index keeps that frame defined anyway.
    if (delete_idx != static_cast<size_t>(-1)) {
      delete_idx = (delete_idx > esc_delete_idx) ? delete_idx - 1 : static_cast<size_t>(-1);
    }
  }

  if (delete_idx != static_cast<size_t>(-1)) {
    rows.erase(rows.begin() + static_cast<std::ptrdiff_t>(delete_idx));
    if (rows.empty()) {
      // Keep one blank editor affordance after deleting the last authored row.
      AppendBlankSummandRow(rows);
    }
  }

  if (enter_insert_idx != static_cast<size_t>(-1)) {
    SummandRowBuf blank{};
    blank.uid = g_edit.editor.next_row_uid++;
    blank.source_uid = enter_insert_source;
    rows.insert(rows.begin() + static_cast<std::ptrdiff_t>(enter_insert_idx), blank);
    ArmSummandHandoff(blank.uid);
  }

  // Apply popup proposals atomically, after the borrowed rows and cluster indices are finished.
  if (!additions.empty()) {
    size_t position = reverse_insert ? addition_source + 1 : rows.size();
    for (const auto& text : additions) {
      SummandRowBuf added(text);
      added.uid = g_edit.editor.next_row_uid++;
      if (!reverse_insert) {
        MarkEquivalentJoin(added.uid);
      }
      rows.insert(rows.begin() + static_cast<std::ptrdiff_t>(position++), added);
    }
  }

  {
    const auto uid_alive = [](uint64_t uid) { return [uid](const SummandRowBuf& r) { return r.uid == uid; }; };
    if (g_summand_handoff.active && std::none_of(rows.begin(), rows.end(), uid_alive(g_summand_handoff.target_uid))) {
      ClearSummandKeyboardSession();
    }
  }

  // Add-row button: capped at kMaxSummandRows (soft UI cap; hard cap enforced by
  // BuildScene / BuildExportJsonOrWarn at the ABI boundary).
  const bool at_cap = AtSummandRowCap(rows.size());
  {
    const components::DisabledControls disabled{ at_cap };
    if (components::DrawAction("+ Add OR row##summand_add", ImVec2(UiPx(140.0f), 0.0f))) {
      AppendBlankSummandRow(rows);
    }
  }
  if (at_cap && components::InspectItem(ImGuiHoveredFlags_AllowWhenDisabled).hovered) {
    SetWrappedTooltip("Maximum OR rows reached (%zu)", kMaxSummandRows);
  }

  // Static hint — includes ';' example post-334.3 (H-A). Kept as one line so
  // it does not compete with the live-preview block below.
  ImGui::TextDisabled("e.g. 3-5  or  1-3;3-5 (OR)  or  entry:2 & exit:4  or  3-5 & len:2-3");

  // Token syntax reference: the shared info icon (gui/tooltip.hpp) is the stable hover target.
  InfoIcon("summand_token_help",
           "Token syntax:\n"
           "  3-5           face path (a raypath token)\n"
           "  1-3;3-5       raypath OR alternatives (';' distributes over '&')\n"
           "  entry:2       enter through face 2\n"
           "  exit:4        exit through face 4\n"
           "  len:2-3       ray length range\n"
           "  entry:1,2     comma-list = 'entry:1 OR entry:2' (expanded at filter apply)\n"
           "  & (AND)       within a row\n"
           "  new row       = OR alternative (sum-of-products)\n"
           "  blank row     = states nothing, dropped (all rows blank = no filter)");

  for (auto& row : rows) {
    if (row.Blank()) {
      row.participation = {};
    }
  }
  FilterConfig live;
  live.param = BuildSopFromRows(rows);
  const auto active = CompiledFilter(live);
  if (active.param.empty()) {
    if (HasFilterSolo(live.param)) {
      ImGui::TextUnformatted("No active filter");
    }
    ImGui::TextDisabled("Clauses: 0 / %d", LUMICE_MAX_CONFIG_CLAUSES);
  } else {
    const auto& live_sop = active.param;
    // Row count here is small (soft cap = kMaxSummandRows, typically single
    // digits). Per-frame re-parse cost is negligible for immediate-mode UI;
    // no caching needed. If the cap ever grows materially, revisit.
    ImGui::Separator();
    ImGui::TextDisabled("Preview:");
    const std::string preview_text = FormatSopExpansionPreview(live_sop);
    {
      const components::TextWrap wrap{ 0.0f };
      ImGui::TextUnformatted(preview_text.c_str());
    }
    const ImVec2 preview_min = components::InspectItem().min;
    const ImVec2 preview_max = components::InspectItem().max;
    components::DrawCopyableTextTarget("##filter_preview_copy_target", { preview_min, preview_max }, preview_text);

    const SopExpansionSummary sop_summary = SummarizeSopExpansion(active);
    char clause_line[128] = { 0 };
    std::snprintf(clause_line, sizeof(clause_line), "Clauses: %zu / %d", sop_summary.clause_count,
                  LUMICE_MAX_CONFIG_CLAUSES);
    if (sop_summary.overflow) {
      {
        const components::ControlColors control_colors{ ImGuiCol_Text, DestructiveTextColor() };
        ImGui::TextUnformatted(clause_line);
        ImGui::SameLine();
        ImGui::TextUnformatted("(exceeds limit — Run will keep the previous config)");
      }
    } else {
      ImGui::TextDisabled("%s", clause_line);
    }
  }
}


static void RenderFilterModal() {
  auto rows = ReadRows();
  const auto original = rows;
  RenderSummandTabGuard(rows);
  RenderSummandRowList(rows);
  const bool changed =
      rows.size() != original.size() ||
      !std::equal(rows.begin(), rows.end(), original.begin(), [](const SummandRowBuf& a, const SummandRowBuf& b) {
        return a.uid == b.uid && a.source_uid == b.source_uid && a.participation == b.participation &&
               std::strcmp(a.text.data(), b.text.data()) == 0;
      });
  if (changed) {
    WriteRows(rows);
  }
  auto filter = CurrentFilter();
  const auto before = filter;
  ImGui::Spacing();
  if (components::DrawRadioChoice("Filter In##filter_action", filter.action == 0)) {
    filter.action = 0;
  }
  ImGui::SameLine();
  if (components::DrawRadioChoice("Filter Out##filter_action", filter.action == 1)) {
    filter.action = 1;
  }
  RenderSymmetryCheckboxes(filter.sym_p, filter.sym_b, filter.sym_d, SymmetryAvailabilityFor(CurrentCrystal()),
                           SymmetryCheckboxMeaning::kFilterLabel, "filter_modal");
  if (filter != before) {
    Editor().SetFilter(std::move(filter));
  }
  if (components::DrawAction("Remove Filter##filter")) {
    Editor().RemoveFilter();
    g_edit.editor.rows.clear();
    g_edit.editor.document_rows = 0;
    ClearSummandKeyboardSession();
  }
}
bool IsEditModalOpen() {
  return g_edit.open;
}

EditModalTarget GetEditModalTarget() {
  if (!IsEditModalOpen()) {
    return { -1, -1 };
  }
  return { ModalPosition().layer_idx, ModalPosition().entry_idx };
}

namespace {
int CompensatePositionalIndexForDeletion(int idx, int deleted_idx) {
  if (idx == deleted_idx) {
    return -1;
  }
  if (idx > deleted_idx) {
    return idx - 1;
  }
  return idx;
}

}  // namespace

void NotifyLayerDeleted(GuiState& state, int deleted_layer_idx) {
  if (state.active_entry && !state.Find(*state.active_entry)) {
    state.active_entry.reset();
  }
  if (state.LinkSource() && !state.Find(*state.LinkSource())) {
    state.armed_mode.Disarm();
  }
  if (state.exclusive_colors) {
    ColorClassPresenter(state).RemoveMissingBases();
    return;
  }
  for (ColorClassConfig& cls : state.raypath_color) {
    for (ColorClassRefConfig& ref : cls.match) {
      ref.layer_idx = CompensatePositionalIndexForDeletion(ref.layer_idx, deleted_layer_idx);
    }
  }
}

void StartLinkPickMode(GuiState& state, int layer_idx, int entry_idx) {
  if (!ScatteringLayerEditable(state, layer_idx)) {
    return;
  }
  if (g_edit.open) {
    (void)state;
    g_edit.open = false;
  }
  state.EnsureEntityIds();
  if (layer_idx >= 0 && layer_idx < static_cast<int>(state.layers.size()) && entry_idx >= 0 &&
      entry_idx < static_cast<int>(state.layers[layer_idx].entries.size())) {
    state.armed_mode.Arm(LinkPick{ (state.layers[layer_idx].entries[entry_idx].id).value });
  }
}

EditTarget GetActiveTabAsEditTarget() {
  switch (g_edit.tab) {
    case ActiveTab::kCrystal:
      return EditTarget::kCrystal;
    case ActiveTab::kAxis:
      return EditTarget::kAxis;
    case ActiveTab::kFilter:
      return EditTarget::kFilter;
  }
  return EditTarget::kCrystal;
}

namespace {
// Defined further down alongside the spectrum-modal statics (same anonymous namespace, this TU).

}  // namespace

void CloseEditModalOnDocumentReset() {
  ClearSummandKeyboardSession();
  g_edit = {};
  g_modal_view_crystal_id = -1;
  g_modal_mesh_hash = 0;
  ++g_modal_preview_epoch;
}
void ResetModalState() {
  ResetSpectrumWindowState();
  CloseEditModalOnDocumentReset();
}
void ClearAxisPresetMemory() {
  g_edit.editor.axis_memory.clear();
}
std::vector<std::string> GetFilterEditorTexts() {
  std::vector<std::string> out;
  if (g_edit.open && Editor().ActiveEntry()) {
    for (const auto& row : Editor().FilterRows(g_edit.editor)) {
      out.push_back(row.text);
    }
  }
  return out;
}

bool IsCurrentModalDApplicable() {
  const int ly = ModalPosition().layer_idx;
  const int en = ModalPosition().entry_idx;
  if (ly < 0 || ly >= static_cast<int>(g_state.layers.size())) {
    return false;
  }
  if (en < 0 || en >= static_cast<int>(g_state.layers[ly].entries.size())) {
    return false;
  }
  const auto& entry_ref = g_state.layers[ly].entries[en];
  return SymmetryAvailabilityFor(g_state.crystals[entry_ref.crystal_id]).d;
}

namespace {
void RenderTabBody(GuiState& state, ActiveTab tab) {
  const auto key = std::to_string(state.active_entry->value);
  ImGui::PushID(key.c_str());
  if (tab == ActiveTab::kCrystal) {
    RenderCrystalModal(state);
  }
  if (tab == ActiveTab::kAxis) {
    RenderAxisModal(state);
  }
  if (tab == ActiveTab::kFilter) {
    RenderFilterModal();
  }
  ImGui::PopID();
}
void RenderSection(const char* title, int index, const std::function<void()>& body) {
  components::DrawSectionHeading(title);
  (void)index;
  body();
}
}  // namespace
void RenderEditModals(GuiState& state, GLFWwindow* window) {
  if (const auto source = state.LinkSource();
      source && !ScatteringLayerEditable(state, state.Locate(*source).layer_idx)) {
    state.armed_mode.Disarm();
  }
  if (!g_edit.open) {
    ClearSummandKeyboardSession();
    return;
  }
  const auto position = state.active_entry ? state.Locate(*state.active_entry) : SceneDocument::Position{};
  if (!ScatteringLayerEditable(state, position.layer_idx) || g_edit.document != &state) {
    CloseEditModalOnDocumentReset();
    return;
  }
  if (g_edit.binding != state.active_entry) {
    OpenEditModal({ GetActiveTabAsEditTarget(), position.layer_idx, position.entry_idx }, state);
  }
  if (g_edit.compact != state.modal_layout_compact) {
    g_edit.compact = state.modal_layout_compact;
    g_edit.window = {};
  }
  const auto before = CurrentCrystal();
  const float width = state.modal_layout_compact ? kEditModalMinWidthVertical : kEditModalMinWidthTwoColumn;
  components::WindowSpec spec;
  spec.default_size = { width, state.modal_layout_compact ? 880.0f : 820.0f };
  spec.min_size = { width, 400 };
  spec.fixed_width = true;
  spec.focus = g_edit.request_focus;
  g_edit.request_focus = false;
  spec.height_follows_content = true;
  spec.flags = ImGuiWindowFlags_NoCollapse;
  MonitorRect monitor{};
  if (GetCurrentMonitorWorkArea(window, &monitor)) {
    spec.max_height =
        std::max(static_cast<float>(kMinWindowHeight), static_cast<float>(monitor.h - kWindowDecorationMargin)) /
        CurrentUiScale();
  }
  components::DrawFloatingWindow("Edit Entry", "Edit Entry", &g_edit.open, spec, g_edit.window, [&] {
    auto presenter = Editor();
    const auto entry_id = *state.active_entry;
    auto* entry = presenter.ActiveEntry();
    const int shared = CountEntriesSharing(state, entry->crystal_id, entry->filter_id);
    const float row_right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    const auto sharing = [&] {
      ImGui::AlignTextToFramePadding();
      ImGui::TextDisabled(shared > 1 ? "Shared (%d)" : "Not shared", shared);
      ImGui::SameLine();
      const components::Command commands[]{ { "link", "Link to..." }, { "unlink", "Unlink" } };
      if (auto action = components::DrawCommands("sharing", { commands, shared > 1 ? size_t{ 2 } : size_t{ 1 } })) {
        if (*action == "link") {
          StartLinkPickMode(state, position.layer_idx, position.entry_idx);
        } else {
          presenter.UnlinkEntry(entry_id);
        }
      }
    };
    const auto layout_switch = [&] {
      const float width = ToolbarGroupButtonWidth({ "Compact" }) + ToolbarGroupButtonWidth({ "Expanded" });
      ImGui::SameLine();
      ImGui::SetCursorScreenPos({ row_right - width, ImGui::GetCursorScreenPos().y });
      const components::Command layouts[]{ { "compact", "Compact", nullptr, true, nullptr,
                                             components::Command::Role::kChoice, state.modal_layout_compact },
                                           { "expanded", "Expanded", nullptr, true, nullptr,
                                             components::Command::Role::kChoice, !state.modal_layout_compact } };
      if (auto choice = components::DrawCommands("modal_layout", { layouts, 2 })) {
        state.modal_layout_compact = *choice == "compact";
      }
    };
    const auto participation = [&] {
      const components::Command toggle{ "participates",
                                        "Participates",
                                        entry->enabled ? ICON_FA_TOGGLE_ON : ICON_FA_TOGGLE_OFF,
                                        true,
                                        nullptr,
                                        components::Command::Role::kToggle,
                                        false,
                                        entry->enabled ? "Participates in simulation. Click to exclude." :
                                                         "Excluded from simulation. Click to include." };
      bool toggled = false;
      {
        const components::ControlColors participation_color(
            { { ImGuiCol_Text, components::ControlColor(ImGuiCol_TextDisabled) } }, !entry->enabled);
        toggled = components::DrawCommands("modal_entry", { &toggle, 1 }, { false }).has_value();
      }
      if (toggled) {
        presenter.SetEnabled(entry_id, !entry->enabled);
      }
      ImGui::SameLine();
    };
    const auto weight = [&] {
      components::ScalarSpec weight{ "Weight", 0, 100, "%.1f" };
      weight.enabled = entry->enabled;
      weight.disabled_reason = kWeightInertTooltip;
      weight.layout.label = LabelPlacement::kLeading;
      if (auto value = components::DrawDomainScalar("modal_weight", weight, entry->proportion)) {
        presenter.SetProportion(entry_id, *value);
      }
    };
    if (state.modal_layout_compact) {
      sharing();
      layout_switch();
    }
    participation();
    const float reserve = ImGui::CalcTextSize("Halo color").x + ImGui::GetFrameHeight() +
                          ImGui::GetStyle().ItemSpacing.x * 2 +
                          (state.modal_layout_compact ? 0 : UiPx(shared > 1 ? 410 : 360));
    const float weight_width = std::max(UiPx(140), ImGui::GetContentRegionAvail().x - reserve);
    ImGui::BeginChild(
        "##header_weight", { weight_width, ImGui::GetFrameHeight() }, ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    weight();
    ImGui::EndChild();
    ImGui::SameLine();
    DrawHaloColor(state, entry_id, true);
    if (!state.modal_layout_compact) {
      ImGui::SameLine();
      sharing();
      layout_switch();
    }
    ImGui::Separator();
    if (state.modal_layout_compact) {
      RenderCrystalPreviewPane(state, UiPx(kModalPreviewImageSize));
      components::DrawFlexPane("##modal_bottom_pane", g_edit.window.flex, 420, 100, 0, [&] {
        const components::Command tabs[]{ { "crystal", "Crystal", nullptr, true, nullptr,
                                            components::Command::Role::kChoice, g_edit.tab == ActiveTab::kCrystal },
                                          { "axis", "Axis", nullptr, true, nullptr, components::Command::Role::kChoice,
                                            g_edit.tab == ActiveTab::kAxis },
                                          { "filter", "Filter", nullptr, true, nullptr,
                                            components::Command::Role::kChoice, g_edit.tab == ActiveTab::kFilter } };
        if (auto choice = components::DrawCommands("edit_modal_tabs", { tabs, 3 })) {
          const auto tab = *choice == "crystal" ? ActiveTab::kCrystal :
                           *choice == "axis"    ? ActiveTab::kAxis :
                                                  ActiveTab::kFilter;
          if (g_edit.tab != tab) {
            ClearSummandKeyboardSession();
          }
          g_edit.tab = tab;
        }
        g_edit.pending_tab = false;
        ImGui::Separator();
        RenderTabBody(state, g_edit.tab);
      });
    } else {
      components::DrawFlexPane("##modal_columns", g_edit.window.flex, 650, 280, 0, [&] {
        const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        ImGui::BeginChild("##modal_expanded_left", { half, 0 });
        RenderCrystalPreviewPane(state, std::min(UiPx(320), half));
        RenderSection("Crystal", 0, [&] { RenderTabBody(state, ActiveTab::kCrystal); });
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("##modal_expanded_right", { 0, 0 });
        RenderSection("Axis", 1, [&] { RenderTabBody(state, ActiveTab::kAxis); });
        RenderSection("Filter", 2, [&] { RenderTabBody(state, ActiveTab::kFilter); });
        ImGui::EndChild();
      });
    }
  });
  if (before.type != CurrentCrystal().type && Editor().ActiveFilter()) {
    Editor().SetFilter(*Editor().ActiveFilter());
  }
  if (before != CurrentCrystal()) {
    // No copy-back: these are cache effects only, after document-owned edits.
    g_thumbnail_cache.Invalidate(Editor().ActiveEntry()->crystal_id);
    g_crystal_mesh_hash = -1;
  }
  if (!g_edit.open) {
    ClearSummandKeyboardSession();
  }
}

}  // namespace lumice::gui
