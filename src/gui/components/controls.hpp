#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <optional>
#include <string>

#include "gui/components/scalar_controls.hpp"
#include "imgui.h"

namespace lumice::gui {
struct GuiState;

namespace components {

// All arrays and callbacks are borrowed for this draw only. Keys are stable within the parent
// scope; captions, display order and transient addresses are not identities.
template <typename T>
struct Rows {
  const T* data = nullptr;
  size_t size = 0;
  const T* begin() const { return data; }
  const T* end() const { return size ? data + size : data; }
};

struct Column {
  const char* key;
  const char* heading;
  ImGuiTableColumnFlags width_policy = ImGuiTableColumnFlags_WidthStretch;
  float width = 0;      // fixed widths in design units; stretch widths are weights
  float alignment = 0;  // 0 = left, 1 = right (text cells)
};
struct TableLayout {
  bool header = true;
  float scroll_height = 0;  // design units; zero fits content
};

// Submitted cell content bounds and passive hover; never captures a press or scroll.
struct RecordCellFeedback {
  ImVec2 min{}, max{};
  bool hovered = false, submitted = false;
};
class RowCells {
 public:
  // Exactly one traversal, supplied by the host. Cell submission honors the table's column mask.
  // One-shot host request; reveal the completed row in this table, not a scrolling ancestor.
  void Row(const char* key, const std::function<void(RowCells&)>& body, bool scroll_into_view = false);
  void Cell(const char* column, const std::function<void()>& body);
  RecordCellFeedback ObserveCell(const char* column, const std::function<void()>& body);
  void Text(const char* column, const char* text);
  bool Select(const char* column, const char* caption, bool selected, bool* activated = nullptr,
              const char* tooltip = nullptr);
  void Detail(const char* column, const char* caption, const std::function<void()>& body);

 private:
  friend void DrawRecords(const char*, Rows<Column>, TableLayout, const std::function<void(RowCells&)>&);
  explicit RowCells(Rows<Column> columns) : columns_(columns) {}
  Rows<Column> columns_;
};
void DrawRecords(const char* id, Rows<Column> columns, TableLayout layout,
                 const std::function<void(RowCells&)>& draw_rows);

// A balanced property grid for continuation rows assembled by several domain helpers. Widths
// are already-scaled window coordinates; this preserves the existing dense form geometry.
struct GridColumn {
  const char* heading;
  ImGuiTableColumnFlags policy;
  float width = 0;
};
class RecordGrid {
 public:
  RecordGrid(const char* id, Rows<GridColumn> columns, ImGuiTableFlags flags, bool headers = false, ImVec2 size = {});
  ~RecordGrid();
  explicit operator bool() const { return open_; }
  RecordGrid(const RecordGrid&) = delete;
  RecordGrid& operator=(const RecordGrid&) = delete;

 private:
  bool open_;
};
// Borrow the currently drawing grid; never retain a framework table pointer across frames.
struct RecordCursor {
  void Row() const;
  void Next() const;
  void Column(int index) const;
  int ColumnIndex() const;
  void Tint(ImU32 color) const;
};

struct SearchEdit {
  bool edited = false;
  bool find_next = false;  // Enter submitted; filtering and selection belong to the host
};
// Width is the already-scaled available row width. Buffer storage stays with the host.
SearchEdit DrawSearchField(const char* id, char* buffer, size_t capacity, float width);

enum class SwitchState { kAbsent, kUnavailable, kOff, kOn, kMixed };
struct LayerSwitch {
  const char* column;
  SwitchState state = SwitchState::kAbsent;
  const char* reason = nullptr;  // persistent text for unavailable slots
};
struct LayerEdit {
  enum class Slot { kGraphics, kLabels } slot;
  bool proposed;
};
std::optional<LayerEdit> DrawLayerSwitches(RowCells& row, const char* key, LayerSwitch graphics, LayerSwitch labels);

struct FieldLayout {
  LabelPlacement label = LabelPlacement::kTrailing;
  // Preserve an existing SliderWithInput label##suffix identity in the current scope.
  const char* slider_id_suffix = nullptr;
};
struct ScalarSpec {
  const char* label;
  float min, max;
  const char* format = "%.1f";
  SliderScale scale = SliderScale::kLinear;
  bool enabled = true;
  const char* disabled_reason = nullptr;
  const char* inactive_note = nullptr;
  FieldLayout layout{};
  bool input_only = false;
  bool focus_input_now = false;
  float input_width = 0;  // design units; input-only rows default to the available width
  std::optional<std::pair<float, float>> slider_domain{};
  bool compact_exact = false;
  const char* compact_format = nullptr;
};
struct Choice {
  int value;
  const char* caption;
};

// Only BindField can construct this adapter. It snapshots the correct edited input's registry
// entry each frame; no literal-bounds or boolean-admission constructor is available.
class FieldBinding {
 public:
  bool Enabled() const { return enabled_; }
  const std::string& Key() const { return key_; }

 private:
  friend FieldBinding BindField(const char*, const GuiState&);
  friend std::optional<float> DrawScalar(const char*, const FieldBinding&, float, FieldLayout);
  friend std::optional<int> DrawIntField(const char*, const FieldBinding&, int, FieldLayout);
  friend std::optional<bool> DrawBoolField(const char*, const FieldBinding&, bool, FieldLayout);
  friend std::optional<int> DrawChoiceField(const char*, const FieldBinding&, int, Rows<Choice>, FieldLayout);
  friend std::optional<std::array<float, 3>> DrawColorField(const char*, const FieldBinding&, std::array<float, 3>,
                                                            FieldLayout);
  friend void CheckFieldKind(const FieldBinding&, int);
  friend void FieldNote(const FieldBinding&);
  FieldBinding() = default;
  std::string key_;
  std::string label_;
  const char* reason_ = nullptr;
  const char* note_ = nullptr;
  const char* format_ = nullptr;
  float min_ = 0, max_ = 0;
  int scale_ = 0;
  int kind_ = 0;
  bool enabled_ = false;
  bool input_only_ = false;
  bool compact_exact_ = false;
  const char* compact_format_ = nullptr;
  std::optional<std::pair<float, float>> slider_domain_{};
};
FieldBinding BindField(const char* key, const GuiState& input);
std::optional<float> DrawScalar(const char* id, const FieldBinding& field, float value, FieldLayout layout = {});
std::optional<int> DrawIntField(const char* id, const FieldBinding& field, int value, FieldLayout layout = {});
std::optional<bool> DrawBoolField(const char* id, const FieldBinding& field, bool value, FieldLayout layout = {});
// The host supplies the domain's existing value/name table, not a second document copy.
std::optional<int> DrawChoiceField(const char* id, const FieldBinding& field, int value, Rows<Choice> choices,
                                   FieldLayout layout = {});
std::optional<std::array<float, 3>> DrawColorField(const char* id, const FieldBinding& field,
                                                   std::array<float, 3> value, FieldLayout layout = {});
std::optional<float> DrawDomainScalar(const char* id, ScalarSpec spec, float value);
// After handling a returned scalar edit synchronously, acknowledge the owner's actual readback
// in the same window/ID scope as DrawScalar/DrawDomainScalar. This preserves the active text even
// when storage projects or quantizes it; unchanged numeric drafts are consumed once per input
// transaction, and any later, exactly different model value still reloads.
void AcknowledgeScalarEdit(const char* id, float model_value, FieldLayout layout = {});
// Input-only, leading-label integer domain; never round-trip worker counts or indices through float.
// Optional committed reports deactivation after editing; staging until that event is host-owned.
// Double-valued session input, committed on Enter with round-trip-safe precision.
// Width is in design units; physical validation belongs to the caller.
std::optional<double> DrawDomainDouble(const char* id, const char* label, double value, float width = 95,
                                       bool compact = false);
std::optional<int> DrawDomainInt(const char* id, const char* label, int value, int minimum, int maximum,
                                 bool* committed = nullptr);

// Indexed collection colors have no static registry leaf. Share the same color editor,
// without pretending an unrelated document field governs their applicability.
std::optional<std::array<float, 3>> DrawColorField(const char* id, std::array<float, 3> value,
                                                   const char* action = nullptr);
// Dense Render swatch: the supplied label is the established item identity, with no RGB inputs.
bool DrawColorSwatch(const char* label, float* rgb);

struct ValidatedTextSpec {
  const char* hint = "";
  const char* error = nullptr;  // null/empty = valid; validation remains with the host
  float width = 0;              // design units; zero fills the remaining row
  float action_width = 0;       // design units reserved for the optional action
  std::function<void()> trailing_action{};
  const char* input_id = "###text";
  bool warning = false;  // incomplete drafts are feedback, not a destructive validation error
  bool enabled = true;   // frozen values remain readable without accepting input
  // Valid-prefix editors publish only valid text. ImGui owns their active draft; the host
  // supplies its validator so invalid keystrokes stay editable rather than reloading a prefix.
  std::function<std::string(const char*)> draft_error{};
  bool preserve_paste_separators = false;  // Map pasted CR/LF/Tab to spaces before single-line filtering.
};
struct TextEdit {
  bool edited = false, submitted = false, cancelled = false, tabbed = false;
  bool entered = false;  // raw Enter event, including invalid drafts, for host-owned navigation
};
// Buffer is host-owned. Enter reports entered for any text, submitted only for valid text.
// Esc restores activation text and cancels; Tab leaves focus traversal to ImGui. No text mirror.
TextEdit DrawValidatedText(const char* id, char* buffer, size_t capacity, ValidatedTextSpec spec = {});
// Resizable for transactional input: validate the whole paste, never a prefix that happened to fit.
TextEdit DrawValidatedText(const char* id, std::string& buffer, ValidatedTextSpec spec = {});

// Rectangles, positions and deltas are already ImGui/GLFW window coordinates, not framebuffer
// pixels. Only design hit sizes are scaled by the component.
struct CanvasRect {
  ImVec2 min, max;
};
enum class RouteKind { kOther, kRegisteredField, kRoll };
struct InputRoute {
  const char* key;
  CanvasRect hit;
  ImGuiMouseButton button = ImGuiMouseButton_Left;
  ImGuiKeyChord modifiers = 0;
  bool eligible = true;
  RouteKind kind = RouteKind::kOther;
  const FieldBinding* field = nullptr;
  // Semantic hit test for an admitted press and, when declared, its hover cursor.
  std::function<bool(ImVec2)> press_hit{};
  ImGuiMouseCursor cursor = ImGuiMouseCursor_Arrow;  // Hover and held-press affordance, in the same route priority.
};
struct InputRoutes {
  Rows<InputRoute> ordered;
  ImGuiID wheel_owner = 0;  // existing Analyze* / MainPicture / RenderPicture owner
  const char* wheel_action = nullptr;
  bool host_available = true;
  bool cancel = false;               // document/lifetime cancellation, supplied even on the boundary frame
  const char* fit_action = nullptr;  // F while this canvas owns hover, never an active text edit
  bool cancel_on_focus_loss = false;
  // Optional selection reset on Esc in this tool's focused window; text edits retain Esc.
  const char* escape_action = nullptr;
};
struct PressCapture {
  std::string action;  // host-owned T-session latch, never a borrowed route/callback
  ImGuiID canvas = 0;
  ImGuiMouseButton button = ImGuiMouseButton_Left;
  ImVec2 origin{}, last{};
  bool moved = false;
  bool suppressed = false;
};
enum class CanvasPhase { kNone, kPress, kHeld, kRelease, kCancel, kWheel, kShortcut };
struct CanvasEvent {
  CanvasPhase phase = CanvasPhase::kNone;
  std::string action;
  ImVec2 position{}, delta{};
  float wheel = 0;
  bool stationary_release = false;
  bool double_click = false;
};
void DrawCopyableTextTarget(const char* id, CanvasRect rect, const std::string& text);
CanvasEvent RouteCanvasInput(const char* id, CanvasRect rect, const InputRoutes& routes, PressCapture& capture);

struct NodeHit {
  uint64_t curve = 0;
  size_t node = 0;
  bool operator==(const NodeHit& other) const { return curve == other.curve && node == other.node; }
};
struct ScreenNode {
  ImVec2 position;
  // A segment ending here has this source identity, even if its visible start was clipped.
  std::optional<NodeHit> source;
};
struct ScreenRun {
  Rows<ScreenNode> nodes;
  bool point_image = false;  // distinct glyph, not an invented short arc
  std::string tooltip{};
};
enum class EventKind { kDiamond, kCircle, kSquare };
struct EventMark {
  ImVec2 position;
  ImU32 color = 0;
  EventKind kind = EventKind::kDiamond;
  bool highlighted = false;
  std::string tooltip{};
  int tooltip_priority = 3;
};
struct CurveCursor {
  std::optional<NodeHit> selected;
};
struct PickRequest {
  bool admitted = false;  // stationary release from the canvas router
  ImVec2 position{};
  bool hovered = false;
};
// One frame's nearest visible candidate; small markers outrank underlying curves.
struct CanvasTooltip {
  std::string text;
  int priority = -1;
  float distance = 0;
  void Consider(ImVec2 cursor, ImVec2 a, ImVec2 b, const std::string& label, int rank, float radius);
};
struct CurveInkStyle {
  ImU32 base = 0, selected = 0;  // zero retains the theme ink for existing consumers
  bool dashed = false;
};
// Share across all loci in one canvas: nearest visible stroke wins, then the
// current piece, then stable submission order. Events keep their tooltip priority.
struct CurvePickState {
  std::optional<NodeHit> hit;
  float distance_squared = -1;
};
std::optional<NodeHit> DrawCurveInk(CanvasRect clip, Rows<ScreenRun> runs, Rows<EventMark> events,
                                    const CurveCursor& cursor, PickRequest pick, CurveInkStyle style = {},
                                    CanvasTooltip* hover = nullptr, CurvePickState* candidates = nullptr);

struct CommandLayout {
  bool show_text = true;  // toolbar host supplies its existing strip sizing decision
  float slot_width = 0;   // already scaled; zero sizes to contents
  enum class Tone { kDefault, kRun, kStop } tone = Tone::kDefault;
  int columns = 0;           // zero = no fixed column count
  float wrap_width = 0;      // design units; zero = no width wrapping
  bool equal_width = false;  // measured captions; wrap only when the live content width requires it
};
struct Command {
  const char* key;
  const char* caption;
  const char* icon = nullptr;
  bool available = true;
  const char* reason = nullptr;
  enum class Role { kAction, kChoice, kToggle } role = Role::kAction;
  bool selected = false;
  const char* notice = nullptr;               // transient status of an available action/choice
  bool accent = false;                        // primary action within an otherwise neutral group
  float slot_width = 0;                       // stable state-switching slot, in window pixels
  std::optional<CommandLayout::Tone> tone{};  // unset inherits layout; kDefault explicitly neutralizes it
  const char* alternate_key = nullptr;        // optional Alt-click command, sampled at activation
  bool allow_reselect = false;
};
// Individual commands preserve a host's established item identity. DrawCommands shares this
// primitive; compact actions use text-height chrome for inline collection rows.
bool DrawAction(const char* caption, ImVec2 size = {}, bool compact = false);
inline bool DrawInlineAction(const char* caption) {
  return DrawAction(caption, {}, true);
}
bool DrawChoiceItem(const char* caption, bool selected = false, ImGuiSelectableFlags flags = 0, ImVec2 size = {});
bool DrawMenuAction(const char* caption, const char* shortcut = nullptr, bool selected = false, bool enabled = true);
enum class CheckEdit { kNone, kToggle, kAlternate };
CheckEdit DrawRowCheckbox(const char* label, bool checked, bool mixed = false);
bool DrawRadioChoice(const char* caption, bool selected);
inline bool DrawRadioChoice(const char* caption, int* value, int choice) {
  if (!DrawRadioChoice(caption, *value == choice)) {
    return false;
  }
  *value = choice;
  return true;
}
inline bool DrawMenuAction(const char* caption, const char* shortcut, bool* selected, bool enabled = true) {
  if (!DrawMenuAction(caption, shortcut, *selected, enabled)) {
    return false;
  }
  *selected = !*selected;
  return true;
}
bool DrawNamedChoice(const char* caption, int* value, const char* const* names, int count);
bool DrawNamedChoice(const char* caption, int* value, const char* names);
void DrawToolbarSeparator(float window_width);
std::optional<std::string> DrawCommands(const char* id, Rows<Command> commands, CommandLayout layout = {});

// Inspector composition primitives: values remain host-owned; all dimensions are window pixels.
float DrawPaneSplitter(const char* id, CanvasRect rect, bool vertical, float extent, float minimum, float maximum);
std::optional<int> DrawSelector(const char* id, const char* preview, Rows<Command> choices, float width,
                                bool enabled = true, const char* disabled_reason = nullptr);
bool DrawDisclosure(const char* id, const char* caption);
bool DrawDisclosure(const char* caption, ImGuiTreeNodeFlags flags = 0);
void DrawDashedCanvasLine(CanvasRect clip, ImVec2 a, ImVec2 b, ImU32 color, float thickness,
                          ImDrawList* target = nullptr);
std::optional<ImVec2> CanvasHover();  // immediately after RouteCanvasInput; respects the submitted item clip
std::optional<int> DrawCurveLegend(const char* id, Rows<Command> factors, Rows<ImU32> colors, bool vertical = false);
float PopupMenuButtonWidth(const char* caption);  // already-scaled trigger width, including caret
// Popup content width is in design units, excluding window padding; clamped to the host viewport.
void DrawPopupMenu(const char* id, const char* caption, const std::function<void()>& body, bool enabled = true,
                   const char* disabled_reason = nullptr, const char* notice = nullptr, float content_width = 320);
std::optional<std::string> DrawOverlayMenu(const char* id, Rows<Command> layers, const char* caption = "Overlays");
void DrawValueTooltip(const std::string& text);
void ItemTooltip(const char* text);  // wrapped help for the immediately preceding shared control

}  // namespace components

// The toolbar and component command groups share this owner (moved from app_panels.cpp).
float ToolbarGroupButtonWidth(std::initializer_list<const char*> labels);

}  // namespace lumice::gui
