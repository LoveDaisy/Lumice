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
#include "gui/components/controls.hpp"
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
  char text[kSummandRowBufSize]{};
};
// Frame-local adapters only. Authored text is read from and written to the document, never retained.
std::vector<SummandRowBuf> ReadRows() {
  std::vector<SummandRowBuf> rows;
  for (const auto& source : Editor().FilterRows(g_edit.editor)) {
    SummandRowBuf row;
    row.uid = source.uid;
    row.source_uid = source.source_uid;
    std::snprintf(row.text, sizeof(row.text), "%s", source.text.c_str());
    rows.push_back(row);
  }
  return rows;
}
void WriteRows(const std::vector<SummandRowBuf>& rows) {
  std::vector<FilterRowEdit> edits;
  for (const auto& row : rows) {
    edits.push_back({ row.uid, row.source_uid, row.text });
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
    out.push_back(CompileSummand(row.text, CurrentValidationKind()));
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
struct SummandHandoff {
  bool active = false;
  uint64_t target_uid = kNoSummandRowUid;
  ImGuiID target_id = 0;   // resolved at arm time; stable while the same tab renders the list
  int settled_frame = -1;  // the frame the target's box reported active; -1 until then. The
};
static SummandHandoff g_summand_handoff;
static ImVector<ImWchar> g_summand_handoff_chars;

void AppendCharsToRowBuffer(char* row_text, const ImVector<ImWchar>& chars);  // defined beside the row renderer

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
  const ImGuiID id = ImGui::GetID(text_id);
  ImGui::PopID();
  ImGui::PopID();
  return id;
}

static void EndSummandHandoff() {
  if (ImGuiContext* g = ImGui::GetCurrentContext()) {
    if (g_summand_handoff.active && g->NavActivateId == g_summand_handoff.target_id) {
      g->NavActivateId = g->NavActivateDownId = g->NavActivatePressedId = 0;
      g->NavActivateFlags = ImGuiActivateFlags_None;
    }
    if (g_summand_handoff.settled_frame >= 0) {
      if (ImGuiInputTextState* state = ImGui::GetInputTextState(g_summand_handoff.target_id)) {
        if (state->WantReloadUserBuf) {
          state->ReloadUserBufAndKeepSelection();
        }
      } else {
        g->InputTextState.WantReloadUserBuf = false;
      }
    }
  }
  g_summand_handoff = {};
  g_summand_handoff_chars.clear();
}

// Arm a new transaction, replacing any open one. One crossing at a time: the intercepted
// crossing-Enter and the post-delete refocus both end the previous transaction first.
static void ArmSummandHandoff(uint64_t target_uid) {
  EndSummandHandoff();
  g_summand_handoff.active = true;
  g_summand_handoff.target_uid = target_uid;
  g_summand_handoff.target_id = ResolveSummandRowInputId(target_uid);
}

// Deliver the transaction's parked keystrokes into a row buffer, exactly once, and clear them.
static void DeliverSummandHandoffChars(char* row_text) {
  AppendCharsToRowBuffer(row_text, g_summand_handoff_chars);
  g_summand_handoff_chars.clear();
}

void ClearSummandKeyboardSession() {
  EndSummandHandoff();
}


namespace {

constexpr struct {
  int h;
  int l;
} kWedgePresetIndices[] = {
  { 1, 1 },
  { 2, 1 },
  { 1, 3 },
  { 1, 2 },
};
constexpr int kWedgePresetCount = static_cast<int>(std::size(kWedgePresetIndices));

}  // namespace

CustomWedgeInputFeedback RenderMillerIndexInputRow(const char* storage_prefix, int* out_h, int* out_k, int* out_l) {
  constexpr float kIndexInputWidth = 46.0f;
  constexpr float kMessageWrapWidth = 260.0f;

  ImGuiStorage* storage = ImGui::GetStateStorage();
  char key_buf[96];
  auto slot_key = [&](const char* suffix) {
    std::snprintf(key_buf, sizeof(key_buf), "%s_custom_%s", storage_prefix, suffix);
    return ImGui::GetID(key_buf);
  };
  const ImGuiID h_key = slot_key("h");
  const ImGuiID k_key = slot_key("k");
  const ImGuiID l_key = slot_key("l");

  // {1,0,-1,1} is the first built-in preset, so the row opens on a triple that already converts —
  // the angle line below is never blank on the first frame, and the user edits from a worked
  // example rather than from zeros that read as an error.
  int h = storage->GetInt(h_key, 1);
  int k = storage->GetInt(k_key, 0);
  int l = storage->GetInt(l_key, 1);

  ImGui::TextUnformatted("Custom {h,k,i,l}");

  bool edited = false;
  // step = 0 suppresses InputInt's -/+ buttons: four of those would be wider than the popup and
  // the boxes are typed into, not stepped through.
  ImGui::SetNextItemWidth(UiPx(kIndexInputWidth));
  edited |= ImGui::InputInt("##custom_wedge_h", &h, 0, 0);
  ImGui::SameLine();
  ImGui::SetNextItemWidth(UiPx(kIndexInputWidth));
  edited |= ImGui::InputInt("##custom_wedge_k", &k, 0, 0);
  ImGui::SameLine();
  // i is shown, never typed. It is the redundant Miller-Bravais index, defined as -(h+k) — the C
  // API says so and refuses to accept it for exactly that reason, since a passed i can contradict
  // the other two. Displaying the derived value keeps the four-index notation the preset labels
  // use while leaving no state in which i disagrees with h and k.
  int i_derived = -(h + k);
  ImGui::BeginDisabled();
  ImGui::SetNextItemWidth(UiPx(kIndexInputWidth));
  ImGui::InputInt("##custom_wedge_i", &i_derived, 0, 0);
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::SetNextItemWidth(UiPx(kIndexInputWidth));
  edited |= ImGui::InputInt("##custom_wedge_l", &l, 0, 0);

  if (edited) {
    storage->SetInt(h_key, h);
    storage->SetInt(k_key, k);
    storage->SetInt(l_key, l);
  }

  const CustomWedgeInputFeedback fb = EvaluateCustomWedgeInput(h, k, l);

  // Grade the whole block by what the verdict is, per gui/semantic_colors.hpp's three grades:
  // VALID is the good answer, INVALID is an error, and NO_CONE / INCOMPLETE are neither — they are
  // well-formed input this particular field cannot carry, which is what the warning grade is for.
  const ImVec4 grade = (fb.state == LUMICE_MILLER_VALID)   ? GoodTextColor() :
                       (fb.state == LUMICE_MILLER_INVALID) ? DestructiveTextColor() :
                                                             WarningTextColor();

  // Live preview: recomputed every frame from whatever is in the boxes right now, and deliberately
  // NOT written to *value — seeing an angle and choosing it are two separate acts, so a triple
  // being typed through cannot leave a half-finished number in the crystal.
  if (fb.state == LUMICE_MILLER_VALID || fb.state == LUMICE_MILLER_NO_CONE) {
    ImGui::TextColored(grade, "= %.3f\xc2\xb0", static_cast<double>(fb.angle_deg));
  } else {
    ImGui::TextColored(grade, "= --");
  }

  if (!fb.message.empty()) {
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + UiPx(kMessageWrapWidth));
    ImGui::PushStyleColor(ImGuiCol_Text, grade);
    ImGui::TextUnformatted(fb.message.c_str());
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
  }

  *out_h = h;
  *out_k = k;
  *out_l = l;
  return fb;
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
  ImGui::BeginDisabled(!fb.can_apply);
  if (ImGui::Button("Apply##custom_wedge")) {
    *value = fb.angle_deg;
    applied = true;
    // A Selectable inside a popup closes it by itself; a Button does not. Without this the angle
    // lands but the popup stays put, which reads as nothing having happened.
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndDisabled();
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
  ImGui::BeginGroup();
  // Leave a real action slot; the domain control's input remains the numeric owner.
  ImGui::PushItemWidth(std::max(1.0f, width - UiPx(24)));
  if (auto edit = components::DrawDomainScalar(label, spec, *value)) {
    *value = *edit;
    changed = true;
  }
  ImGui::PopItemWidth();
  const std::string popup_id = std::string(label) + "_presets";
  if (ImGui::SmallButton((std::string("Presets##") + label).c_str())) {
    ImGui::OpenPopup(popup_id.c_str());
  }
  SetNextComboPopupTopMost();
  if (ImGui::BeginPopup(popup_id.c_str())) {
    for (int i = 0; i < preset_count; ++i) {
      if (ImGui::Selectable(presets[i].label, std::abs(*value - presets[i].value) < 0.05f)) {
        *value = presets[i].value;
        changed = true;
      }
    }
    ImGui::Separator();
    changed |= RenderCustomWedgeInput(popup_id.c_str(), value);
    ImGui::EndPopup();
  }
  ImGui::EndGroup();
  return changed;
}

}  // namespace

std::string FormatMillerIndices(int h, int k, int l) {
  char buf[48];
  std::snprintf(buf, sizeof(buf), "{%d,%d,%d,%d}", h, k, -(h + k), l);
  return buf;
}

std::string FormatWedgePresetLabel(int h, int l, float angle_deg) {
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%s %.3f\xc2\xb0", FormatMillerIndices(h, 0, l).c_str(),
                static_cast<double>(angle_deg));
  return buf;
}

bool IsBuiltInWedgeMillerIndex(int h, int k, int l) {
  if (k != 0) {
    return false;  // no built-in has one; {h,0,-h,l} is what the labels say
  }
  for (const auto& entry : kWedgePresetIndices) {
    if (entry.h == h && entry.l == l) {
      return true;
    }
  }
  return false;
}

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

namespace {

constexpr int kMillerSlotH = 0;
constexpr int kMillerSlotK = 1;
constexpr int kMillerSlotL = 2;
constexpr int kMillerSlotNone = -1;

// The custom-input row always hands the owner all three indices: the boxes are integers, so there
// is no "half typed" state for it to report as LUMICE_MILLER_INCOMPLETE.
constexpr int kCustomWedgeProvidedCount = 3;

}  // namespace

CustomWedgeInputFeedback EvaluateCustomWedgeInput(int h, int k, int l) {
  LUMICE_MillerConversionState state = LUMICE_MILLER_INVALID;
  float angle = 0.0f;
  int invalid_index = kMillerSlotNone;
  // The one documented failure of this call is a NULL out-pointer, and both are addresses of
  // locals here, so there is no error path to translate. The locals are initialised above anyway,
  // which is what makes ignoring the code safe rather than merely convenient.
  (void)LUMICE_ConvertMillerIndexToWedgeAngle(h, k, l, kCustomWedgeProvidedCount, &state, &angle, &invalid_index);

  CustomWedgeInputFeedback fb;
  fb.state = state;
  fb.angle_deg = angle;
  fb.can_apply = (state == LUMICE_MILLER_VALID);

  // Everything below is a lookup on (state, invalid_index). No branch reads h, k or l.
  switch (state) {
    case LUMICE_MILLER_VALID:
      break;  // Nothing to say: the angle beside the boxes is the whole answer.
    case LUMICE_MILLER_NO_CONE:
      fb.message =
          "h = 0 means this side has no pyramidal cap. A wedge angle cannot express that; set the pyramid height to 0 "
          "instead.";
      break;
    case LUMICE_MILLER_INCOMPLETE:
      // Unreachable from three integer boxes; kept so the mapping covers the enum rather than the
      // subset today's caller happens to produce.
      fb.message = "Enter all three of h, k and l.";
      break;
    case LUMICE_MILLER_INVALID:
      switch (invalid_index) {
        case kMillerSlotH:
          fb.message = "h must not be negative.";
          break;
        case kMillerSlotK:
          fb.message =
              "k must be 0. A second-order pyramidal face is rotated off the prism edges, which is not a shape this "
              "crystal model can express.";
          break;
        case kMillerSlotL:
          fb.message = "l must not be negative.";
          break;
        default:
          // kMillerSlotNone. Deliberately names no box: both integers are well formed on their own
          // and it is their RATIO that lands outside the buildable range, so highlighting either
          // would point at a number that is not wrong.
          fb.message =
              "The h:l ratio makes a face outside the buildable range, so no wedge angle can be built from it.";
          break;
      }
      break;
  }
  return fb;
}


void OpenEditModal(const EditRequest& req, GuiState& state) {
  if (req.target == EditTarget::kNone || req.layer_idx < 0 || req.layer_idx >= static_cast<int>(state.layers.size()) ||
      req.entry_idx < 0 || req.entry_idx >= static_cast<int>(state.layers[req.layer_idx].entries.size())) {
    return;
  }
  state.EnsureEntityIds();
  auto& entry = state.layers[req.layer_idx].entries[req.entry_idx];
  EntryEditorPresenter(state, state).Select(entry.id);
  g_edit.document = &state;
  g_edit.binding = entry.id;
  g_edit.open = true;
  g_edit.pending_tab = true;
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
static void HandleCrystalPreviewInteraction(bool hovered, bool active) {
  ImGuiIO& io = ImGui::GetIO();
  if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
    ApplyTrackballRotation(io.MouseDelta.x, io.MouseDelta.y);
  }
  if (hovered) {
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
    if (io.MouseWheel != 0.0f) {
      g_crystal_zoom *= (1.0f - io.MouseWheel * 0.1f);
      g_crystal_zoom = std::max(0.5f, std::min(10.0f, g_crystal_zoom));
    }
  }
}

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
  s_anim_accum_s += ImGui::GetIO().DeltaTime;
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
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + offset_x);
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
  ImGui::InvisibleButton("##modal_preview_interact", ImVec2(preview_px, preview_px));
  HandleCrystalPreviewInteraction(ImGui::IsItemHovered(), ImGui::IsItemActive());

  // Style combo + Reset View (single row — Combo / SameLine / SmallButton).
  // SetNextComboPopupTopMost: see RenderAxisModal for rationale (combo popups
  // need same NSWindow level as the detached modal viewport).
  ImGui::PushItemWidth(UiPx(120.0f));
  SetNextComboPopupTopMost();
  ImGui::Combo("##ModalCrystalStyle", &g_crystal_style, kCrystalStyleNames, kCrystalStyleCount);
  ImGui::PopItemWidth();
  ImGui::SameLine();
  if (ImGui::SmallButton("Reset View##modal")) {
    // Reset observation only; the live document parameters still determine R.
    ResetCrystalViewToRepresentative();
  }
  ImGui::SameLine();
  Checkbox("Axes", &g_crystal_axes);

  const float summary_top_y = ImGui::GetCursorPosY();
  ImGui::Spacing();
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
  ImGui::TextDisabled("%s", AxisPresetLabel(CurrentCrystal().axis_preset));
  if (AxisLabelOutOfDomain(CurrentCrystal().axis_preset, axes.data()[0], axes.data()[1], axes.data()[2])) {
    // Zero-width joins rather than SameLine's ItemSpacing.x gap: this line is budgeted at two
    // wrapped lines in both layouts, and the worst-case summary has no 16 px of margin to spend
    // on two gaps (measured: the default gap wraps it onto a third line, which the pane clips).
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, WarningTextColor());
    const std::string badge_id = ICON_FA_TRIANGLE_EXCLAMATION "###axis_label_mismatch";
    // Height pinned to the text line height as well: the icon font's own line is a couple of px
    // taller than the text's, and the summary's two-line budget counts text lines (measured, the
    // icon's natural height alone pushed the wrapped height 2 px past it).
    ImGui::Selectable(badge_id.c_str(), false, ImGuiSelectableFlags_NoAutoClosePopups,
                      ImVec2(ImGui::CalcTextSize(ICON_FA_TRIANGLE_EXCLAMATION).x, ImGui::GetTextLineHeight()));
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) {
      SetWrappedTooltip(
          "%s", FormatAxisLabelMismatchTooltip(CurrentCrystal().axis_preset, axes.data()[0], axes.data()[1],
                                               axes.data()[2], DescribeAxisPresetDomain(CurrentCrystal().axis_preset))
                    .c_str());
    }
  }
  const std::string body = FormatCrystalPreviewSummaryBody(CurrentCrystal(), axes.data());
  ImGui::SameLine(0.0f, 0.0f);
  const float line1_tail_w = ImGui::GetContentRegionAvail().x;
  ImFont* font = ImGui::GetFont();
  const char* body_begin = body.c_str();
  const char* body_end = body_begin + body.size();
  const char* break1 =
      font->CalcWordWrapPositionA(ImGui::GetFontSize() / font->FontSize, body_begin, body_end, line1_tail_w);
  if (break1 == body_end) {
    ImGui::TextDisabled("%s", body_begin);
    ImGui::PopTextWrapPos();
  } else {
    ImGui::TextDisabled("%.*s", static_cast<int>(break1 - body_begin), body_begin);
    ImGui::PopTextWrapPos();
    // The remainder flows from the new line's start, so its wrap width is the pane's full width.
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
    ImGui::TextDisabled("%s", break1);
    ImGui::PopTextWrapPos();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y);
  }
  // Real cursor advance at the real wrap width, before the pad-up-to-budget logic below can hide a
  // genuine overrun by forcing the cursor back down to summary_bottom_y.
  const float summary_bottom_y = summary_top_y + PreviewSummaryReservedHeight();
  if (ImGui::GetCursorPosY() < summary_bottom_y) {
    // A zero-height item advances by ItemSpacing, so it is placed one ItemSpacing short of the end.
    ImGui::SetCursorPosY(summary_bottom_y - ImGui::GetStyle().ItemSpacing.y);
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
  }
}

static bool RenderWedgeTableRow(const char* label, float* value, TableFocusRing& ring) {
  ImGui::TableNextRow();
  ImGui::TableNextColumn();  // Parameter
  ShapeTableParamLabel(label);
  ImGui::TableNextColumn();  // Value — slider + input + preset dropdown, filling the cell.
  // Fetched fresh every frame this row paints: the list now carries the user's saved shortcuts, so
  // it can change between frames (see GetWedgePresets in edit_modals.hpp).
  const std::vector<WedgePreset> presets = GetWedgePresets();
  // Same shape as RenderShapeDistTableRow's Value column: the box's id derived in this ID scope
  // by the rule that names it, the [slider][box][▼] group taken out of ImGui's own Tab walk.
  ImGui::PushID(label);
  const std::string input_id = std::string("##") + label + "###scalar_input";
  const bool focus_value = ring.Register(RingColumn::kValue, ImGui::GetID(input_id.c_str()));
  ImGui::PopID();
  ImGui::PushItemFlag(ImGuiItemFlags_NoTabStop, true);
  bool changed = SliderWithPresetEdit(label, value, 0.1f, 90.0f, "%.3f", SliderScale::kLinear, presets.data(),
                                      static_cast<int>(presets.size()),
                                      /*trailing_label=*/false, focus_value);
  ImGui::PopItemFlag();
  constexpr int kWedgeContentColumns = 2;  // Parameter + Value
  for (int col = kWedgeContentColumns; col < kShapeTableColumnCount; ++col) {
    ImGui::TableNextColumn();
  }
  IM_ASSERT(ImGui::TableGetColumnIndex() + 1 == kShapeTableColumnCount &&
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
  if (ImGui::RadioButton("Prism##modal", &type_int, 0)) {
    cr.type = CrystalType::kPrism;
  }
  ImGui::SameLine();
  if (ImGui::RadioButton("Pyramid##modal", &type_int, 1)) {
    cr.type = CrystalType::kPyramid;
  }

  ImGui::Spacing();

  // The Tab ring spans BOTH tables below (shape parameters and Face Distance): one BeginFrame
  // before the first, one EndFrame after the second, so Face Distance's boxes sort behind the
  // shape rows' in each column. The Name box and the type radios above are outside it on purpose.
  g_crystal_table_focus_ring.BeginFrame();

  const ImGuiTableFlags kTableFlags =
      ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg;
  const auto setup_shape_columns = []() {
    ImGui::TableSetupColumn("Param", ImGuiTableColumnFlags_WidthFixed, UiPx(kShapeParamColWidth));
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    // Sync sits BEFORE Rand, not after Spread: sync is not a randomization sub-property. It forces
    // the final value of a geometric parameter to be shared, and works with randomization off just
    // as well as on — placing it after the Rand/Spread pair read as "a third knob of the randomizer".
    ImGui::TableSetupColumn("Sync", ImGuiTableColumnFlags_WidthFixed, UiPx(kShapeSyncColWidth));
    ImGui::TableSetupColumn("Rand", ImGuiTableColumnFlags_WidthFixed, UiPx(kShapeRandColWidth));
    ImGui::TableSetupColumn("Spread", ImGuiTableColumnFlags_WidthFixed, UiPx(kShapeSpreadColWidth));
  };

  if (ImGui::BeginTable("##shape_params", kShapeTableColumnCount, kTableFlags)) {
    setup_shape_columns();
    ImGui::TableHeadersRow();

    if (cr.type == CrystalType::kPrism) {
      RenderShapeDistTableRow("Height##modal_cr", presenter, LUMICE_SHAPE_SCALAR_HEIGHT, g_crystal_table_focus_ring);
    } else {
      RenderShapeDistTableRow("Prism H##modal_cr", presenter, LUMICE_SHAPE_SCALAR_PRISM_H, g_crystal_table_focus_ring);
      RenderShapeDistTableRow("Upper H##modal_cr", presenter, LUMICE_SHAPE_SCALAR_UPPER_H, g_crystal_table_focus_ring);
      RenderShapeDistTableRow("Lower H##modal_cr", presenter, LUMICE_SHAPE_SCALAR_LOWER_H, g_crystal_table_focus_ring);
      RenderWedgeTableRow("Upper A##modal_cr", &cr.upper_alpha, g_crystal_table_focus_ring);
      RenderWedgeTableRow("Lower A##modal_cr", &cr.lower_alpha, g_crystal_table_focus_ring);
    }
    ImGui::EndTable();
  }

  if (ImGui::CollapsingHeader("Face Distance##modal")) {
    if (ImGui::BeginTable("##face_dist_params", kShapeTableColumnCount, kTableFlags)) {
      setup_shape_columns();  // no TableHeadersRow — the params table above already labels the columns
      for (int i = 0; i < 6; i++) {
        char label[32];
        snprintf(label, sizeof(label), "Face %d##modal_fd", i + 3);
        RenderShapeDistTableRow(label, presenter, LUMICE_SHAPE_SCALAR_FACE_0 + i, g_crystal_table_focus_ring);
      }
      ImGui::EndTable();
    }
  }
  g_crystal_table_focus_ring.EndFrame();

  // -- Reset All (Crystal tab) --
  // Resets shape parameters to defaults. Preserves type/name/axis (axis lives
  // in a sibling tab); the frame tail applies the edited shape.
  ImGui::Spacing();
  if (ImGui::Button("Reset All##modal_cr", ImVec2(UiPx(120.0f), 0.0f))) {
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
    ImGui::BeginGroup();
    auto proposal = *axes[i];
    if (RenderAxisDist(names[i], proposal, 0, i == 0 ? 180 : 360)) {
      Editor().SetAxis(i, proposal);
    }
    ImGui::EndGroup();
    if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
      focus = static_cast<AxisGizmoFocus>(i);
    }
  }
  SetAxisGizmoFocus(focus);
  const bool custom = crystal.axis_preset == AxisPreset::kCustom;
  ImGui::BeginDisabled(custom);
  if (ImGui::Button("Reset All##axis_reset")) {
    const auto& preset = AxisPresetEntryFor(crystal.axis_preset);
    Editor().ResetAxis({ EffectiveAxisPresetDist(preset, AxisSlot::kZenith),
                         EffectiveAxisPresetDist(preset, AxisSlot::kAzimuth),
                         EffectiveAxisPresetDist(preset, AxisSlot::kRoll) });
  }
  ImGui::EndDisabled();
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

void AppendCharsToRowBuffer(char* row_text, const ImVector<ImWchar>& chars) {
  size_t used = std::strlen(row_text);
  for (const ImWchar c : chars) {
    if (c == 0) {
      continue;
    }
    char utf8[5];
    const char* encoded = ImTextCharToUtf8(utf8, static_cast<unsigned int>(c));
    const size_t len = std::strlen(encoded);
    if (used + len + 1 > kSummandRowBufSize) {
      break;
    }
    std::memcpy(row_text + used, encoded, len);
    used += len;
  }
  row_text[used] = '\0';
}

static void RenderSummandTabGuard(std::vector<SummandRowBuf>& rows) {
  if (!g_summand_handoff.active || ImGui::GetActiveID() != 0 || !ImGui::IsKeyPressed(ImGuiKey_Tab)) {
    return;
  }
  if (SummandRowBuf* target = FindSummandRow(rows, g_summand_handoff.target_uid)) {
    // The keystrokes already accepted into the crossing land in the row (their content must read
    // as if typed right before navigating away); this frame's own characters are part of the same
    // round and land with them. Then the crossing ends and the user's Tab proceeds.
    ImGuiIO& io = ImGui::GetIO();
    DeliverSummandHandoffChars(target->text);
    AppendCharsToRowBuffer(target->text, io.InputQueueCharacters);
    io.InputQueueCharacters.resize(0);
  }
  const ImGuiID anchor_id = g_summand_handoff.target_id;  // read before End: it zeroes the transaction
  EndSummandHandoff();
  ImGuiContext* g = ImGui::GetCurrentContext();
  if (g_summand_handoff.settled_frame < 0 || g->NavTabbingDir == 0) {
    ImGui::SetFocusID(anchor_id, g->CurrentWindow);
    ImGui::NavMoveRequestCancel();
    g->NavTabbingDir = ImGui::GetIO().KeyShift ? -1 : +1;
    ImGui::NavMoveRequestSubmit(ImGuiDir_None, g->NavTabbingDir < 0 ? ImGuiDir_Up : ImGuiDir_Down,
                                ImGuiNavMoveFlags_IsTabbing | ImGuiNavMoveFlags_Activate,
                                ImGuiScrollFlags_KeepVisibleEdgeX | ImGuiScrollFlags_KeepVisibleEdgeY);
    g->NavTabbingCounter = -1;
  }
}

static bool EquivalentPathPresent(const std::vector<SummandRowBuf>& rows, const std::string& path) {
  return HasEquivalentPath(BuildSopFromRows(rows), path, CurrentValidationKind());
}

static void MarkEquivalentJoin(uint64_t uid) {
  g_equiv_flash[uid] = ImGui::GetTime() + 1.2;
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
  if (ImGui::SmallButton(action_id.c_str())) {
    ImGui::OpenPopup("row_actions");
  }
  if (ImGui::IsItemHovered()) {
    SetWrappedTooltip("Path actions");
  }
  if (ImGui::BeginPopup("row_actions")) {
    open_picker = ImGui::MenuItem("Expand equivalent paths...");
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
    } else if (ReplaceEquivalentPath(row.text, desc, reversed).size() >= kSummandRowBufSize) {
      reason = "The reversed row exceeds the editor text capacity.";
    }
    if (ImGui::MenuItem("Insert reversed path", nullptr, false, reason == nullptr)) {
      additions.push_back(ReplaceEquivalentPath(row.text, desc, reversed));
      reverse_insert = true;
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      SetWrappedTooltip(
          "%sQuick-input shortcut (not an equivalent path). Reversing entry and exit faces generally produces a "
          "different halo on oriented crystals.",
          reason ? (std::string(reason) + "\n").c_str() : "");
    }
    ImGui::EndPopup();
  }
  if (open_picker) {
    g_equiv_picker = {};
    ImGui::OpenPopup("equivalent_paths");
  }
  ImGui::SetNextWindowSizeConstraints(ImVec2(UiPx(340), 0), ImVec2(UiPx(580), UiPx(550)));
  if (!ImGui::BeginPopup("equivalent_paths")) {
    return;
  }
  ImGui::TextUnformatted("Equivalent raypaths");
  InfoIcon("equivalent_help",
           "Same outgoing halo position/shape at every crystal orientation; energy and visibility may differ. "
           "Distinct from P/B/D crystal symmetry and path reversal.");
  const bool commuting_changed = Checkbox("Reorder commuting reflections", &g_equiv_picker.commuting);
  if (ImGui::IsItemHovered()) {
    SetWrappedTooltip(
        "Reorder perpendicular or parallel internal reflections, such as basal faces 1/2 across "
        "prism faces 3–8.");
  }
  const bool parallel_changed = Checkbox("Swap parallel opposite faces", &g_equiv_picker.parallel_sub);
  if (ImGui::IsItemHovered()) {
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
    ImGui::EndPopup();
    return;
  }
  const auto& paths = expansion.paths;
  const auto& covered = expansion.covered_by_pbd;
  std::vector<std::string> selected;
  // Keep refusal/Insert visible even for an overflowing 64-member answer.
  ImGui::BeginChild("##equiv_variants",
                    ImVec2(UiPx(400), std::min(UiPx(240), paths.size() * ImGui::GetFrameHeightWithSpacing())),
                    ImGuiChildFlags_Borders);
  for (size_t i = 0; i < paths.size(); ++i) {
    const auto& path = paths[i];
    const bool present = EquivalentPathPresent(rows, path);
    auto [it, inserted] = g_equiv_picker.selected.emplace(path, !present && !covered.at(i));
    ImGui::PushID(path.c_str());
    ImGui::BeginDisabled(present);
    Checkbox(path.c_str(), &it->second);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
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
      selected.push_back(ReplaceEquivalentPath(row.text, desc, path));
    }
    ImGui::PopID();
  }
  ImGui::EndChild();
  const char* refusal = EquivalentInsertionRefusal(rows.size(), selected, expansion.overflow);
  if (refusal) {
    ImGui::TextColored(WarningTextColor(), "%s", refusal);
  }
  ImGui::BeginDisabled(refusal || selected.empty());
  if (ImGui::Button("Insert##equivalent_insert")) {
    additions = std::move(selected);
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndDisabled();
  ImGui::EndPopup();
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

  if (g_summand_handoff.active && ImGui::GetActiveID() == 0) {
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (g->NavActivateId != 0 && g->NavActivateId != g_summand_handoff.target_id) {
      g->NavActivateId = g->NavActivateDownId = g->NavActivatePressedId = 0;
      g->NavActivateFlags = ImGuiActivateFlags_None;
    }
  }

  const float frame_pad_x = ImGui::GetStyle().FramePadding.x;
  const float item_spacing_x = ImGui::GetStyle().ItemSpacing.x;
  const float del_btn_w = ImGui::CalcTextSize(ICON_FA_XMARK).x + frame_pad_x * 2.0f;
  const float action_btn_w = ImGui::CalcTextSize(ICON_FA_ELLIPSIS).x + frame_pad_x * 2.0f;
  const float row_item_width = -(del_btn_w + item_spacing_x);
  std::vector<std::string> additions;
  bool reverse_insert = false;
  size_t addition_source = 0;

  if (g_equiv_edit_uid != kNoSummandRowUid && ImGui::GetActiveID() != ResolveSummandRowInputId(g_equiv_edit_uid) &&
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
    descriptions.push_back(DescribeEquivalentRow(row.text, kind));
    // A focused editor (and a crossing into it) stays an ordinary row until blur/commit.
    if (!descriptions.back().path.empty() && ImGui::GetActiveID() != ResolveSummandRowInputId(row.uid) &&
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

  for (size_t i = 0; i < rows.size(); ++i) {
    if (representatives[i] != i) {
      continue;
    }
    auto& row = rows[i];
    ImGui::PushID(static_cast<int>(row.uid));
    const auto& desc = descriptions[i];
    if (clusters[i].size() >= 2) {
      bool& open = g_equiv_open[row.uid];
      const std::string label = std::string(open ? ICON_FA_CHEVRON_DOWN " " : ICON_FA_CHEVRON_RIGHT " ") + desc.path +
                                " (" + std::to_string(clusters[i].size()) + " equiv)" +
                                (desc.residual.empty() ? "" : " & " + desc.residual) + "###equiv_cluster";
      if (ImGui::Button(
              label.c_str(),
              ImVec2(std::max(UiPx(40), ImGui::GetContentRegionAvail().x - action_btn_w - item_spacing_x), 0))) {
        open = !open;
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
          const auto& chip = rows[member];
          const std::string chip_label = ICON_FA_XMARK "###equiv_chip_" + std::to_string(chip.uid);
          const float width = ImGui::CalcTextSize(descriptions[member].path.c_str()).x + del_btn_w +
                              ImGui::GetStyle().ItemInnerSpacing.x;
          if (!first_chip && ImGui::GetItemRectMax().x + item_spacing_x + width <= right) {
            ImGui::SameLine();
          }
          const auto flash = g_equiv_flash.find(chip.uid);
          const bool flashing = flash != g_equiv_flash.end() && flash->second > ImGui::GetTime();
          // The path is a read-only chip; only its trailing cross deletes the OR member.
          ImGui::BeginGroup();
          ImGui::PushTextWrapPos(ImGui::GetCursorPosX() +
                                 std::max(UiPx(20), right - ImGui::GetCursorScreenPos().x - del_btn_w -
                                                        ImGui::GetStyle().ItemInnerSpacing.x));
          ImGui::TextUnformatted(descriptions[member].path.c_str());
          ImGui::PopTextWrapPos();
          ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
          PushDestructiveStyle();
          if (ImGui::SmallButton(chip_label.c_str())) {
            delete_idx = member;
          }
          PopDestructiveStyle();
          ImGui::EndGroup();
          if (flashing) {
            ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                                ImGui::GetColorU32(ImGuiCol_NavCursor), UiPx(3));
          }
          first_chip = false;
        }
      }
      ImGui::PopID();
      continue;
    }

    const auto v = ValidateSummandText(row.text, kind);
    // Empty row keeps a neutral FrameBg (wildcard, matches "no filter" semantic).
    const bool is_empty = (row.text[0] == '\0');
    const char* validation_hint = v.state == LUMICE_RAYPATH_VALID      ? nullptr :
                                  !v.message.empty()                   ? v.message.c_str() :
                                  v.state == LUMICE_RAYPATH_INCOMPLETE ? "Incomplete" :
                                                                         "Invalid";
    char text_id[64];
    snprintf(text_id, sizeof(text_id), "##row_text_%llu", static_cast<unsigned long long>(row.uid));
    ImGui::PushID("row_editor");
    const ImGuiID input_id = ImGui::GetID(text_id);
    ImGui::PopID();
    ImGui::PushItemWidth(desc.path.empty() ? row_item_width : row_item_width - action_btn_w - item_spacing_x);
    const ImGuiID active_id = ImGui::GetActiveID();
    const bool handoff_row = g_summand_handoff.active && g_summand_handoff.target_id == input_id;
    if (handoff_row && ((active_id != 0 && active_id != input_id) || ImGui::IsMouseClicked(ImGuiMouseButton_Left))) {
      DeliverSummandHandoffChars(row.text);
      EndSummandHandoff();
    } else if (handoff_row && active_id == 0) {
      ImGuiIO& io = ImGui::GetIO();
      if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        EndSummandHandoff();
        if (TrimRaypathSegment(row.text).empty()) {
          esc_delete_idx = i;
        }
      } else if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
        DeliverSummandHandoffChars(row.text);
        AppendCharsToRowBuffer(row.text, io.InputQueueCharacters);
        io.InputQueueCharacters.resize(0);
        EndSummandHandoff();
        if (!AtSummandRowCap(rows.size())) {
          enter_insert_idx = i + 1;
          enter_insert_source = row.uid;
        }
      } else {
        if (io.InputQueueCharacters.size() > 0) {
          for (const ImWchar c : io.InputQueueCharacters) {
            g_summand_handoff_chars.push_back(c);
          }
          io.InputQueueCharacters.resize(0);
        }
        ImGuiContext* g = ImGui::GetCurrentContext();
        if (g->NavActivateId != input_id) {
          ImGui::SetKeyboardFocusHere(0);
          handoff_submitted_this_frame = true;
        }
      }
    }
    // Row navigation consumes raw Enter, not validated submission: incomplete and invalid drafts
    // must navigate too. Only the input that actually processed Enter can claim the event.
    const ImGuiID active_before_input = active_id;  // this frame's owner of the box, entering the call
    const bool enter_accepted =
        components::DrawValidatedText("row_editor", row.text, sizeof(row.text),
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
    if (g_summand_handoff.active && g_summand_handoff.settled_frame < 0 && g_summand_handoff.target_id == input_id &&
        ImGui::GetActiveID() == input_id) {
      DeliverSummandHandoffChars(row.text);
      if (ImGuiInputTextState* state = ImGui::GetInputTextState(input_id)) {
        state->ReloadUserBufAndMoveToEnd();
      }
      ImGui::SetShortcutRouting(ImGuiKey_Escape, ImGuiInputFlags_Repeat, input_id);
      g_summand_handoff.settled_frame = ImGui::GetFrameCount();
    }
    if (ImGui::GetActiveID() == input_id) {
      g_equiv_edit_uid = row.uid;
    } else if (editing_uid == row.uid && !(g_summand_handoff.active && g_summand_handoff.target_uid == row.uid)) {
      MarkEquivalentJoin(row.uid);
      if (g_equiv_edit_uid == row.uid) {
        g_equiv_edit_uid = kNoSummandRowUid;
      }
    }
    ImGui::PopItemWidth();

    if (enter_accepted) {
      if (!AtSummandRowCap(rows.size())) {
        enter_insert_idx = i + 1;
        enter_insert_source = row.uid;
      }
    } else if (active_before_input == input_id && ImGui::GetActiveID() == 0 && ImGui::IsKeyPressed(ImGuiKey_Escape) &&
               !ImGui::IsMouseClicked(ImGuiMouseButton_Left) && TrimRaypathSegment(row.text).empty()) {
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
    if (ImGui::SmallButton(del_id)) {
      delete_idx = i;
    }
    PopDestructiveStyle();

    // Draft feedback is local to the row; it never blocks navigation or duplication.
    if (!is_empty) {
      switch (v.state) {
        case LUMICE_RAYPATH_VALID:
          // Valid text can still name a face this shape does not have: the row then matches
          // nothing through it. A warning, not an error — the filter commits as written.
          if (const int face = FirstFaceTheCrystalLacks(row.text, crystal_param, filter_symmetry); face != 0) {
            ImGui::PushStyleColor(ImGuiCol_Text, WarningTextColor());
            ImGui::TextWrapped("Row %zu: face %d does not exist on this crystal's shape, so this row matches nothing.",
                               i + 1, face);
            ImGui::PopStyleColor();
          }
          break;
        case LUMICE_RAYPATH_INCOMPLETE:
        case LUMICE_RAYPATH_INVALID:
          break;  // DrawValidatedText owns persistent draft feedback.
      }
    }

    ImGui::PopID();
  }

  if (handoff_submitted_this_frame && g_summand_handoff.active) {
    const ImGuiID active_now = ImGui::GetActiveID();
    if (active_now != 0 && active_now != g_summand_handoff.target_id) {
      ImGui::NavMoveRequestCancel();
      if (SummandRowBuf* target = FindSummandRow(rows, g_summand_handoff.target_uid)) {
        DeliverSummandHandoffChars(target->text);
      }
      EndSummandHandoff();
    }
  }

  // The guard frame has passed: the editor's own Escape route is live from here on (registered
  // per frame by its active key handling), so the settled box owns every key through stock
  // ImGui and the transaction has nothing left to own.
  if (g_summand_handoff.active && g_summand_handoff.settled_frame >= 0 &&
      ImGui::GetFrameCount() != g_summand_handoff.settled_frame) {
    EndSummandHandoff();
  }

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
    blank.text[0] = '\0';
    rows.insert(rows.begin() + static_cast<std::ptrdiff_t>(enter_insert_idx), blank);
    ArmSummandHandoff(blank.uid);
  }

  // Apply popup proposals atomically, after the borrowed rows and cluster indices are finished.
  if (!additions.empty()) {
    size_t position = reverse_insert ? addition_source + 1 : rows.size();
    for (const auto& text : additions) {
      SummandRowBuf added{};
      added.uid = g_edit.editor.next_row_uid++;
      std::snprintf(added.text, sizeof(added.text), "%s", text.c_str());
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
  ImGui::BeginDisabled(at_cap);
  if (ImGui::Button("+ Add OR row##summand_add", ImVec2(UiPx(140.0f), 0.0f))) {
    AppendBlankSummandRow(rows);
  }
  ImGui::EndDisabled();
  if (at_cap && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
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

  const bool show_live_preview = rows.size() > 1 || (rows.size() == 1 && rows[0].text[0] != '\0');
  if (show_live_preview) {
    SumOfProducts live_sop = BuildSopFromRows(rows);
    // Row count here is small (soft cap = kMaxSummandRows, typically single
    // digits). Per-frame re-parse cost is negligible for immediate-mode UI;
    // no caching needed. If the cap ever grows materially, revisit.
    ImGui::Separator();
    ImGui::TextDisabled("Preview:");
    const std::string preview_text = FormatSopExpansionPreview(live_sop);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(preview_text.c_str());
    ImGui::PopTextWrapPos();
    const ImVec2 preview_min = ImGui::GetItemRectMin();
    const ImVec2 preview_max = ImGui::GetItemRectMax();
    const ImVec2 cursor_after_text = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(preview_min);
    ImGui::InvisibleButton("##filter_preview_copy_target",
                           ImVec2(preview_max.x - preview_min.x, preview_max.y - preview_min.y));
    CopyMenuForLastItem(preview_text.c_str());
    ImGui::SetCursorScreenPos(cursor_after_text);

    FilterConfig probe;  // throwaway wrapper — SummarizeSopExpansion only reads .param
    probe.param = live_sop;
    const SopExpansionSummary sop_summary = SummarizeSopExpansion(probe);
    char clause_line[128] = { 0 };
    std::snprintf(clause_line, sizeof(clause_line), "Clauses: %zu / %d", sop_summary.clause_count,
                  LUMICE_MAX_CONFIG_CLAUSES);
    if (sop_summary.overflow) {
      ImGui::PushStyleColor(ImGuiCol_Text, DestructiveTextColor());
      ImGui::TextUnformatted(clause_line);
      ImGui::SameLine();
      ImGui::TextUnformatted("(exceeds limit — Run will keep the previous config)");
      ImGui::PopStyleColor();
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
        return a.uid == b.uid && a.source_uid == b.source_uid && std::strcmp(a.text, b.text) == 0;
      });
  if (changed) {
    WriteRows(rows);
  }
  auto filter = CurrentFilter();
  const auto before = filter;
  ImGui::Spacing();
  if (ImGui::RadioButton("Filter In##filter_action", filter.action == 0)) {
    filter.action = 0;
  }
  ImGui::SameLine();
  if (ImGui::RadioButton("Filter Out##filter_action", filter.action == 1)) {
    filter.action = 1;
  }
  RenderSymmetryCheckboxes(filter.sym_p, filter.sym_b, filter.sym_d, SymmetryAvailabilityFor(CurrentCrystal()),
                           SymmetryCheckboxMeaning::kFilterLabel, "filter_modal");
  if (filter != before) {
    Editor().SetFilter(std::move(filter));
  }
  if (ImGui::Button("Remove Filter##filter")) {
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
  if (state.pick_link_source && !state.Find(*state.pick_link_source)) {
    state.pick_link_source.reset();
  }
  for (ColorClassConfig& cls : state.raypath_color) {
    for (ColorClassRefConfig& ref : cls.match) {
      ref.layer_idx = CompensatePositionalIndexForDeletion(ref.layer_idx, deleted_layer_idx);
    }
  }
}

void StartLinkPickMode(GuiState& state, int layer_idx, int entry_idx) {
  if (g_edit.open) {
    (void)state;
    g_edit.open = false;
  }
  state.EnsureEntityIds();
  if (layer_idx >= 0 && layer_idx < static_cast<int>(state.layers.size()) && entry_idx >= 0 &&
      entry_idx < static_cast<int>(state.layers[layer_idx].entries.size())) {
    state.pick_link_source = state.layers[layer_idx].entries[entry_idx].id;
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
void ResetSpectrumModalStateGlobals();
}  // namespace

void CloseEditModalOnDocumentReset() {
  ClearSummandKeyboardSession();
  g_edit = {};
  g_modal_view_crystal_id = -1;
  g_modal_mesh_hash = 0;
  ++g_modal_preview_epoch;
}
void ResetModalState() {
  ResetSpectrumModalStateGlobals();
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
  ImGui::SeparatorText(title);
  (void)index;
  body();
}
}  // namespace
void RenderEditModals(GuiState& state, GLFWwindow* window) {
  if (!g_edit.open) {
    ClearSummandKeyboardSession();
    return;
  }
  const auto position = state.active_entry ? state.Locate(*state.active_entry) : SceneDocument::Position{};
  if (position.layer_idx < 0 || g_edit.document != &state) {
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
  spec.height_follows_content = true;
  spec.flags = ImGuiWindowFlags_NoCollapse;
  MonitorRect monitor{};
  if (GetCurrentMonitorWorkArea(window, &monitor)) {
    spec.max_height =
        std::max(static_cast<float>(kMinWindowHeight), static_cast<float>(monitor.h - kWindowDecorationMargin)) /
        CurrentUiScale();
  }
  ImGuiWindowClass window_class;
  window_class.ViewportFlagsOverrideSet = ImGuiViewportFlags_TopMost;
  ImGui::SetNextWindowClass(&window_class);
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
      if (!entry->enabled) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
      }
      const bool toggled = components::DrawCommands("modal_entry", { &toggle, 1 }, { false }).has_value();
      if (!entry->enabled) {
        ImGui::PopStyleColor();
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
      participation();
      weight();
    } else {
      participation();
      const float weight_width = std::max(UiPx(240), ImGui::GetContentRegionAvail().x - UiPx(shared > 1 ? 410 : 360));
      ImGui::BeginChild(
          "##header_weight", { weight_width, ImGui::GetFrameHeight() }, ImGuiChildFlags_None,
          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
      weight();
      ImGui::EndChild();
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

namespace {

bool g_spectrum_modal_open_pending = false;
std::vector<WlWeight> g_spectrum_edit_buf;

// Hard-coded uniform starting point (equal-weight probes across visible band). Not the actual
// illuminant SPD — the GUI cannot include core light_config headers per the API boundary rule
// (AGENTS.md). Real SPD resampling would need a new C API function; see plan.md §2 default #1.
std::vector<WlWeight> BuildPresetSeed() {
  constexpr int kSeedCount = 9;
  constexpr float kLo = 400.0f, kHi = 720.0f;
  std::vector<WlWeight> out;
  out.reserve(kSeedCount);
  for (int i = 0; i < kSeedCount; i++) {
    float t = static_cast<float>(i) / static_cast<float>(kSeedCount - 1);
    out.push_back({ kLo + t * (kHi - kLo), 1.0f });
  }
  return out;
}

// Reset spectrum-modal statics on test teardown (called from ResetModalState via forward decl).
// These globals live in a later anonymous-namespace block than ResetModalState; both blocks are the
// same anonymous namespace in this TU, so the forward declaration below resolves here.
void ResetSpectrumModalStateGlobals() {
  g_spectrum_modal_open_pending = false;
  g_spectrum_edit_buf.clear();
}

}  // namespace

void SeedSpectrumEditor(GuiState& state) {
  // Seed the edit buffer with the current custom spectrum, if any; otherwise the preset seed.
  if (!state.sun.custom_spectrum.empty()) {
    g_spectrum_edit_buf = state.sun.custom_spectrum;
  } else {
    g_spectrum_edit_buf = BuildPresetSeed();
  }
}

void OpenSpectrumModal(GuiState& state) {
  g_spectrum_modal_open_pending = true;
  SeedSpectrumEditor(state);
}

void RenderSpectrumModal(GuiState& state) {
  if (g_spectrum_modal_open_pending) {
    ImGui::OpenPopup("Custom Spectrum##spectrum_modal");
    g_spectrum_modal_open_pending = false;
  }

  ImGui::SetNextWindowSize(ImVec2(UiPx(480.0f), 0.0f), ImGuiCond_Appearing);
  // p_open (re-armed to true each frame) renders the title-bar × for style parity with the Edit Entry
  // modal; clicking it sets title_x_open false and is handled as a Cancel-equivalent below.
  bool title_x_open = true;
  if (!ImGui::BeginPopupModal("Custom Spectrum##spectrum_modal", &title_x_open, ImGuiWindowFlags_AlwaysAutoResize)) {
    return;
  }

  ImGui::TextUnformatted("Discrete wavelength/weight list");
  ImGui::Separator();
  RenderSpectrumEditorBody(state);

  // Title-bar × = Cancel-equivalent: discard the edit buffer without committing. spectrum_index was
  // never mutated on open, so there is nothing to restore — same exit path as Cancel/Escape.
  if (!title_x_open) {
    ImGui::CloseCurrentPopup();
  }

  ImGui::EndPopup();
}

bool RenderSpectrumEditorBody(GuiState& state, SpectrumCommitMode mode) {
  auto commit_buffer = [&]() {
    for (auto& e : g_spectrum_edit_buf) {
      e.wavelength = ClampSpectrumWavelengthNm(e.wavelength);
      e.weight = ClampSpectrumWeight(e.weight);
    }
    if (g_spectrum_edit_buf.empty()) {
      return false;
    }
    state.sun.custom_spectrum = g_spectrum_edit_buf;
    state.sun.spectrum_index = kCustomSpectrumIndex;
    return true;
  };

  // Editable rows.
  bool committed = false;
  int remove_idx = -1;
  for (int i = 0; i < static_cast<int>(g_spectrum_edit_buf.size()); i++) {
    ImGui::PushID(i);
    ImGui::SetNextItemWidth(UiPx(80.0f));
    ImGui::InputFloat("wl(nm)##wl", &g_spectrum_edit_buf[i].wavelength, 0.0f, 0.0f, "%.1f");
    const bool wl_ended = ImGui::IsItemDeactivatedAfterEdit();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(UiPx(80.0f));
    ImGui::InputFloat("weight##wt", &g_spectrum_edit_buf[i].weight, 0.0f, 0.0f, "%.3f");
    const bool weight_ended = ImGui::IsItemDeactivatedAfterEdit();
    ImGui::SameLine();
    PushDestructiveStyle();
    const bool remove_clicked = ImGui::SmallButton(ICON_FA_XMARK "##rm");
    PopDestructiveStyle();
    if (remove_clicked) {
      remove_idx = i;
    }
    ImGui::PopID();
    // The cell popup's commit shape: each ended edit lands the whole (sanitized) buffer — the
    // panel's Save stays the one write to disk, same as every other cell in that panel.
    if (mode == SpectrumCommitMode::kOnDeactivation && (wl_ended || weight_ended)) {
      committed = commit_buffer() || committed;
    }
  }
  if (remove_idx >= 0) {
    g_spectrum_edit_buf.erase(g_spectrum_edit_buf.begin() + remove_idx);
    if (mode == SpectrumCommitMode::kOnDeactivation) {
      committed = commit_buffer() || committed;
    }
  }

  // Add row.
  const int cur_count = static_cast<int>(g_spectrum_edit_buf.size());
  const bool add_disabled = AtSpectrumRowCap(cur_count);
  ImGui::BeginDisabled(add_disabled);
  if (ImGui::Button(ICON_FA_PLUS " Add row")) {
    float next_wl = 550.0f;
    if (!g_spectrum_edit_buf.empty()) {
      next_wl = ClampSpectrumWavelengthNm(g_spectrum_edit_buf.back().wavelength + 40.0f);
    }
    g_spectrum_edit_buf.push_back({ next_wl, 1.0f });
    if (mode == SpectrumCommitMode::kOnDeactivation) {
      committed = commit_buffer() || committed;
    }
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::Text("%d / %d entries", cur_count, kSpectrumHardMax);

  if (cur_count > kSpectrumSoftWarnCount) {
    ImGui::TextColored(WarningTextColor(), "Warning: %d > %d wavelengths — per-wavelength sampling becomes noisier.",
                       cur_count, kSpectrumSoftWarnCount);
  }

  ImGui::Separator();

  if (mode == SpectrumCommitMode::kOnDeactivation) {
    ImGui::TextWrapped("Edits apply as you leave each box. Press Save in the panel to keep them.");
    if (g_spectrum_edit_buf.empty()) {
      ImGui::TextColored(WarningTextColor(),
                         "At least one wavelength row is needed — nothing was applied while the list is empty.");
    }
    return committed;
  }

  // Action row: OK / Cancel (dialog-terminating) on the left; Reset (a non-terminating edit action)
  // right-aligned on the same row so it reads as a distinct class and resists being mis-clicked as a
  // third confirm button.
  const bool ok_disabled = SpectrumCommitBlocked(g_spectrum_edit_buf.size());
  ImGui::BeginDisabled(ok_disabled);
  if (ImGui::Button(ICON_FA_CHECK " OK##spec_ok", ImVec2(UiPx(80.0f), 0.0f))) {
    // Single transactional commit of the custom-spectrum state: this is the ONLY site that sets
    // spectrum_index to kCustomSpectrumIndex, keeping the invariant (index==custom ⟹ buf non-empty)
    // — OK is gated on a non-empty buffer (ok_disabled) above.
    if (commit_buffer()) {
      committed = true;
      ImGui::CloseCurrentPopup();
    }
  }
  ImGui::EndDisabled();
  if (ok_disabled && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    SetWrappedTooltip("Need at least one wavelength row before OK.");
  }
  ImGui::SameLine();
  if (ImGui::Button(ICON_FA_XMARK " Cancel##spec_cancel", ImVec2(UiPx(80.0f), 0.0f))) {
    // Nothing to restore: spectrum_index was never mutated on open (only OK commits it), so Cancel /
    // Escape / click-outside all naturally leave it at the prior valid preset. Just discard the buffer.
    ImGui::CloseCurrentPopup();
  }

  ImGui::SameLine();
  constexpr float kResetBtnW = 80.0f;
  const float reset_x = ImGui::GetWindowContentRegionMax().x - UiPx(kResetBtnW);
  if (reset_x > ImGui::GetCursorPosX()) {
    ImGui::SetCursorPosX(reset_x);
  }
  if (ImGui::Button("Reset##spec_reset", ImVec2(UiPx(kResetBtnW), 0))) {
    g_spectrum_edit_buf = BuildPresetSeed();
  }
  return committed;
}

}  // namespace lumice::gui
