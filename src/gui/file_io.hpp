#ifndef LUMICE_GUI_FILE_IO_HPP
#define LUMICE_GUI_FILE_IO_HPP

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "gui/preview_renderer.hpp"
#include "include/lumice_base.h"
#include "include/lumice_scene.h"

namespace lumice::gui {

// RAII owner for a LUMICE_Scene handle. BuildScene (below) hands ownership to the caller as a
// ScenePtr rather than a raw handle so no GUI code path — however many early returns it grows —
// can leak one: there is deliberately not a single bare LUMICE_SceneDestroy call in src/gui/.
struct SceneDeleter {
  void operator()(LUMICE_Scene* scene) const { LUMICE_SceneDestroy(scene); }
};
using ScenePtr = std::unique_ptr<LUMICE_Scene, SceneDeleter>;

struct GuiState;
struct SimConfig;
struct PreviewViewport;
struct FilterConfig;

// Identifies which filter reference triggered an ABI-bounds overflow inside BuildScene.
// Populated only when BuildScene returns nullptr AND the caller passed a non-null pointer.
// Captures the FIRST reference walked in scattering-layer order — same filter pool id reused
// across multiple (layer, entry) sites only reports the first, which is sufficient to locate
// the offending filter (all sites share identical content).
struct FilterOverflowInfo {
  int layer_index = -1;     // 0-based scattering layer index (present to caller as +1)
  int entry_index = -1;     // 0-based entry index within the layer (present to caller as +1)
  std::string filter_name;  // FilterConfig::name (may be empty if user did not name the filter)
};

// task-342.3 (Step 3): identifies which raypath color-class ref triggered an ABI-bounds
// overflow inside BuildScene (LUMICE_MAX_CONFIG_COLOR_CLASSES / _COLOR_REFS caps).
// Populated only when BuildScene returns nullptr due to color-class overflow AND the
// caller passed a non-null pointer. class_index is 0-based (+1 for user-facing display);
// ref_index is -1 for a class-cap overflow (too many classes) or 0-based when the class
// itself has too many refs. class_over_cap distinguishes the class-cap case from a ref-cap
// case (ref_index == -1 with class_over_cap == false is unused).
struct ColorClassOverflowInfo {
  int class_index = -1;         // 0-based color-class index (present to caller as +1); -1 = no overflow
  int ref_index = -1;           // 0-based ref index within the class; -1 for class-cap overflow
  bool class_over_cap = false;  // true = state.raypath_color.size() exceeds _COLOR_CLASSES
};

// Which grid-line family overflowed LUMICE_MAX_CONFIG_GRID_LINES on the export path, and by how
// much. Same shape and same contract as the two overflow structs above: only filled when the
// caller passed a non-null pointer and BuildScene actually failed on this check.
//
// Unlike a filter overflow, this one is NOT something the user built: the GUI derives the grid
// from ONE FOV-adaptive step (ComputeGridStep), so the count is a function of the FOV alone and a
// narrow enough view overflows the cap with no unusual document at all — 72 meridians at a 20°
// FOV, against a cap of 64. Refusing the export is the deliberate choice over truncating it: a
// truncated grid is a picture the CLI would draw differently from the screen while reporting
// success, which is the class of quiet dishonesty this whole export path is built to avoid.
struct GridOverflowInfo {
  enum class Family { kNone, kElevation, kLongitude };
  Family family = Family::kNone;
  int count = 0;  // how many lines the current FOV expands to
};

// Which consumer a BuildScene result is destined for. The two differ in exactly ONE field —
// renderer intensity_factor — and that divergence is deliberate (doc/rendering/ev-pipeline-architecture.md
// §2.4): the GUI carries manual + auto EV at display time, the CLI has no display-time EV concept
// at all, so a config exported for the CLI must bake the current exposure to render at the same
// brightness the user is looking at. Everything else about the two scenes is identical.
enum class SceneIntent {
  kSimCommit,   // GUI Run / startup calibration → LUMICE_CommitScene. Describes the TEXTURE core
                // must produce for the preview shader to reproject, not the picture on screen.
  kJsonExport,  // "Export Config JSON" for the CLI → LUMICE_SceneToJson. Describes the PICTURE on
                // screen, because the CLI has no reprojection stage to apply afterwards.
};

// Fill a LUMICE_CrystalParam from a GUI crystal: the one GUI -> wire translation of a crystal
// (shape, sync groups, axis), used by the scene commit and by anything else that asks the C API
// about "the crystal the engine would build" (e.g. SymmetryAvailabilityFor). `dst->id` is not set.
void FillCrystalParam(const CrystalConfig& c, LUMICE_CrystalParam* dst);

// The document's finite ray budget as the C API counts it (sim.ray_num_millions is in millions).
// One conversion for the two places that hand it to the server — the budget a commit asks for
// (BuildScene) and the increment a Continue adds (DoContinue) — so "Continue adds the budget
// shown on the panel" cannot come to mean a slightly different number than a Run of it.
LUMICE_RayCount SimRayCount(const SimConfig& sim);

// Build a LUMICE_Scene from GuiState: the single GUI→core assembly path, feeding both the
// simulation commit (LUMICE_CommitScene) and the JSON export (LUMICE_SceneToJson) via `intent`.
// One emitter, two intents that diverge across most of the renderer block on purpose — the two
// invariants are stated above BuildExportJsonOrWarn and the divergence set is pinned by
// test/composition-correctness/gui/test_scene_commit_chain.cpp.
//
// Returns a ScenePtr owning a fresh handle on success, nullptr if a filter expansion exceeded
// the ABI bounds (clause / term / filter capacity) OR a raypath color class/ref exceeded
// LUMICE_MAX_CONFIG_COLOR_{CLASSES,REFS}. On failure NO handle is produced (nothing to clean up)
// and the caller must keep the prior committed state.
// When `filter_overflow` is non-null and the return is nullptr due to a filter overflow, it
// receives the identity of the first offending (layer, entry, filter name). Symmetric
// contract for `color_overflow` on color-class overflow. Only one overflow is reported per
// call (whichever is hit first, in file order: filter walk before color walk).
// Symmetric contract for `grid_overflow` when the export arm's grid expansion exceeds
// LUMICE_MAX_CONFIG_GRID_LINES (kJsonExport only; the commit arm writes no grid).
ScenePtr BuildScene(const GuiState& state, SceneIntent intent, FilterOverflowInfo* filter_overflow = nullptr,
                    ColorClassOverflowInfo* color_overflow = nullptr, GridOverflowInfo* grid_overflow = nullptr);

// Which crystal-pool slots BuildScene commits, and the id core knows each one by:
// crystal pool index -> the scene's crystal id. The scene numbers crystals 0..n-1 in the order they
// are added (lumice_scene.h "sequential id out"), and BuildScene adds them in first-reference order
// walking layers then entries, under LUMICE_MAX_CONFIG_SCATTER_LAYERS / _ENTRIES / _CRYSTALS —
// so the map is a pure function of the document, computed here and used by BuildScene itself,
// which checks the id the scene hands back against it rather than deriving a second numbering.
// The other reader is the analysis panel, which gets a chain's crystal as that scene id
// (LUMICE_RaypathChainSegment::crystal_id) and needs the pool slot it came from. Injective by
// construction (each value is the map's size at insertion), so the reverse lookup is unique.
std::map<int, int> ComputeCrystalPoolToCoreIdMap(const GuiState& state);

// Format a human-readable locator ("filter \"NAME\", Layer L / Entry E", or just
// "Layer L / Entry E" when the filter is unnamed) from a FilterOverflowInfo, using 1-based
// Layer/Entry to match the panel header convention (panels.cpp "Layer %d"). Extracted as a pure
// function so the message format is unit-testable
// (test/composition-correctness/gui/test_filter_reconstruct_chain.cpp,
// FilterReconstructChain.TheLiveClauseCountIsTheSameArithmeticTheCommitEnforces) instead of only
// exercised through on-screen GUI. Returns the inner text WITHOUT surrounding parentheses so the
// caller can embed it inside its own "(limit N; ...)" grouping.
std::string FormatOverflowLocator(const FilterOverflowInfo& overflow);

// Format a human-readable, limit-bearing description of a ColorClassOverflowInfo — the
// color-class-overflow counterpart to FormatOverflowLocator above. Pure so the message format
// is unit-testable. Only valid to call when the overflow struct was actually populated (i.e.
// `overflow.class_index >= 0`, the same discriminator callers use to tell a color-class
// overflow apart from a physical-filter overflow after BuildScene returns nullptr).
std::string FormatColorOverflowLocator(const ColorClassOverflowInfo& overflow);

// Build the export Core-JSON for `state` (BuildScene with SceneIntent::kJsonExport, serialized
// via LUMICE_SceneToJson), OR reject with a user-facing warning. The SOLE producer of core-config
// JSON on the GUI side: there is one encoder, so the two intents cannot drift in the sense of
// disagreeing by accident. What they DO is diverge, deliberately and across most of the renderer,
// because they are answering two different questions. An earlier version of this comment claimed
// the shared encoder made drift impossible; that was true as written and misleading as read — it
// described the defect (the export transcribed simulation policy) as if it were the guarantee.
//
//   kSimCommit's invariant — the renderer is a CONSTANT, independent of every view setting:
//     dual equal-area / fov 180 / visible=full / view(0,0,0) / black background / horizon on.
//     Core renders one full-sky texture and the GUI shader reprojects it (preview_renderer.cpp's
//     u_lens_type / u_visible / u_front uniforms), so a view setting pushed in here would be
//     applied twice. intensity_factor likewise stays at core's 1.0 default because the GUI applies
//     EV at display time (LUMICE_SetCompositeExposure).
//
//   kJsonExport's invariant — the renderer DESCRIBES THE SCREEN: lens/fov/view/visible/background/
//     horizon/canvas all come from GuiState, and intensity_factor bakes 2^exposure_offset, because
//     the CLI has no display-time stage at all. Whatever is not in the config is not in the image.
//     Two documented exceptions, each with a reason and none of them silent:
//       - lens_shift: no GUI control exists, so there is no user-visible value to be honest about;
//       - overlay annotations other than the horizon line: a model mismatch, not an omission.
//     The front-hemisphere clip was a third until it gained a core field (RenderConfig::front_ /
//     LUMICE_RenderParam::front, JSON key "front"); it is now written like any other field.
//
//   resolution is the one field where both arms may print the same numbers, and it is a
//   coincidence of the fallback rather than a coupling: kSimCommit's 2:1 is required, while
//   kJsonExport lands on 2:1 only for the aspect presets that name no ratio (Free / Match
//   Background). Do not "unify" them.
//
// Pure — no file dialog / filesystem — so the reject path is directly unit-testable (the
// file-dialog wrapper DoExportConfigJson only supplies the path). Returns true and fills *out_json
// (pretty-printed, 2-space indent) on success; returns false and fills *out_warning (a
// FormatOverflowLocator-bearing message on an ABI clause/term/color or grid-line overflow) on
// rejection, leaving *out_json untouched. Either out-param may be null.
bool BuildExportJsonOrWarn(const GuiState& state, std::string* out_json, std::string* out_warning);

// task-gui-feedback-affordances Step 3 (AC4): summary of how many post-Cartesian
// clauses a SoP would expand to and whether the ABI clause/term cap was hit.
// Delegates to the same ExpandSopToClauses used by BuildScene, so the live
// preview cannot drift from the commit path
// (issue.md hard constraint — no re-implementation on the GUI side). Meant
// only for cheap on-typing preview: value bounded by LUMICE_MAX_CONFIG_CLAUSES.
struct SopExpansionSummary {
  // 0..LUMICE_MAX_CONFIG_CLAUSES; degenerate default is 1. 0 means every row of the SoP was
  // blank, i.e. the filter states nothing and commits as no filter at all — a legitimate
  // result, not an error (the expansion used to substitute a match-all clause here).
  size_t clause_count = 0;
  bool overflow = false;  // true iff the expansion tripped the clause/term cap
};
SopExpansionSummary SummarizeSopExpansion(const FilterConfig& f);

// Deserialize Core JSON string to GuiState, returns true on success
bool DeserializeFromJson(const std::string& json_str, GuiState& state);

// The serialized spelling of a ShapeDistType ("no_random" / "uniform" / "gauss" / ...): the word
// the .lmc document and the Settings panel's read-only rows carry for a randomized shape scalar.
// Exposed for the Summary window (config_summary.cpp), which prints the same word so a randomized
// parameter reads the same way in the summary as in the file — there is no GUI display label for
// it (the edit modal offers only a Rand checkbox), so the wire spelling is the one spelling.
const char* ShapeDistTypeToString(ShapeDistType t);

// Format version of the GuiState JSON payload written by SerializeGuiStateJson (the `.lmc`
// document body). A soft provenance signal, not a load gate: DeserializeGuiStateJson never reads
// it, and every migration in this file triggers on the DATA's shape instead. The actual gate for
// `.lmc` is the binary kLmcVersion header.
//
// ⚠️ Coupling with the personal-defaults store, which has a SECOND, INDEPENDENT counter:
// kUserDefaultsOverlaySchemaVersion in user_defaults.hpp. The two are deliberately NOT aligned
// and must not be assumed to move together — this one tracks the `.lmc` payload (every bump so
// far happened under `layers`, which the overlay excludes wholesale), the other tracks the
// overlay's own key space (GuiState's serialized keys minus `layers`, plus `presets.*`). Those
// key spaces OVERLAP but are not equal. So when the SEMANTICS of a field visible to both change
// (a serialized GuiState key that is not under `layers`), evaluate BOTH counters — bumping only
// this one leaves the overlay unable to tell its own generations apart.
// Fold groups under layers[].entries[].filter.summands add document-only row
// objects in v5; the reader still accepts the earlier string-only row arrays.
inline constexpr int kGuiStateSchemaVersion = 5;

// Serialize GuiState to full JSON (for .lmc file, preserves all frontend params)
std::string SerializeGuiStateJson(const GuiState& state);

// Deserialize full GuiState JSON, returns true on success
bool DeserializeGuiStateJson(const std::string& json_str, GuiState& state);

// Save .lmc binary file
bool SaveLmcFile(const std::filesystem::path& path, const GuiState& state, const PreviewRenderer& preview,
                 bool save_texture);

// The texture section of a .lmc file, decoded. Owned by the caller of LoadLmcFile, which fills
// it; ResetFrontendState (app.cpp) borrows it for the duration of one call and copies what it
// keeps, so the vectors below live exactly as long as the caller's LmcTexture does and nothing
// holds a pointer into them past that.
//
// `mode` says what the pixels MEAN, and a caller that displays them must branch on it — it
// selects the PreviewRenderer upload entry point, and getting it wrong paints the sky twice, not
// at all, or reads floats as bytes:
//   kSrgbComposited — a pre-v4 bake with sky summed in; viewable, but accurate sky-free B-R
//                     is unavailable (gamma/clipping is not invertible).
//   kSrgbRadiance   — a v4 bake: exposure applied, halo alone, 8-bit; the shader owes it the
//                     lens's relative illumination and (Normal only) the sky. B-R excludes sky;
//                     EV/Print still need original XYZ. Run then Save replaces either old bake.
//   kXyz            — v5+: the unexposed linear XYZ energy the live preview itself uploads, with
//                     the measurements (`meta`) that expose it. Same shader branch as a live run.
// Exactly one of `srgb` / `xyz` / `xyz_half` is non-empty when HasPixels(), and `mode` names the
// meaning. Under kXyz the STORAGE is one of two representations: `xyz` (float32, a v5 section)
// or `xyz_half` + `xyz_half_scale` (binary16, a v6 section — the bits exactly as the file held
// them). The half representation is deliberate: dequantizing at load time is the full-float
// mirror (+384 MiB and a re-quantize on every upload at 8192x4096) the high-res preview task
// exists to remove, and the file's own bits upload directly
// (PreviewRenderer::UploadXyzHalfTexture) while still exposing linear values wherever a consumer
// truly needs them, one bounded row at a time.
struct LmcTexture {
  int width = 0;  // 0x0 = the file carried no texture section
  int height = 0;
  PreviewRenderer::TextureMode mode = PreviewRenderer::TextureMode::kSrgbComposited;
  std::vector<unsigned char> srgb;  // kSrgbComposited / kSrgbRadiance: width*height*3 bytes
  std::vector<float> xyz;           // kXyz, float32 storage: width*height*3 floats (v5)
  std::vector<uint16_t> xyz_half;   // kXyz, binary16 storage: width*height*3 bits (v6)
  float xyz_half_scale = 0.0f;      // companion of xyz_half: the storage scale the file recorded
  XyzTextureMeta meta;              // kXyz only; default (all zero) otherwise

  bool HasPixels() const { return width > 0 && height > 0; }
  // Which kXyz storage this texture holds. False for a v5 section (or a non-XYZ one, where the
  // answer is meaningless); true for a v6 section.
  bool XyzStorageIsHalf() const { return !xyz_half.empty(); }
};

// Load .lmc binary file. If a texture section is present, it is decoded into `tex`.
//
// All-or-nothing on `state`: on success it is replaced wholesale by the file's document; on
// failure it is not written at all, so a caller may pass the live document straight in. The two
// halves of that are one contract — the JSON section is deserialized well before the texture
// section is even read, and the deserializer clears the document it is given, so deserializing in
// place would let a failed load leave the caller showing the file it just refused to open.
//
// `tex` carries NO such guarantee: it is reset on entry and is only meaningful when this returns
// true. Read it only then.
bool LoadLmcFile(const std::filesystem::path& path, GuiState& state, LmcTexture& tex);

// Returns the number of crystal shape distributions downgraded to uniform since the last call, and
// resets the counter. The GUI edits uniform distributions only; non-uniform families loaded from
// JSON are converted on load (see ParseShapeDist). Call after a load to decide whether to show the
// "some distributions were simplified" notice. Call once before a load to discard any stale count.
int TakeShapeDistDowngradeCount();

// Returns the number of filters dropped since the last call because the file described no rule for
// them, and resets the counter. A `.lmc` filter object that yields no predicate (an empty
// `summands` array, a legacy form with no raypath text, a filter type the GUI no longer has) loads
// as no filter at all rather than as one that happens to match everything — under filter_out the
// latter excludes every ray. Same shape and same call discipline as TakeShapeDistDowngradeCount():
// call once before a load to discard any stale count, and again after it to decide whether to show
// the notice.
int TakeFilterNoPredicateDowngradeCount();

// Returns the number of raypath texts rewritten since the last call because they used the retired
// ',' path connector, and resets the counter. Loading rewrites a ',' inside a raypath token to '-'
// so a document written before the retirement keeps the face path it had then; the rewrite is
// silent to the state, so this is how a caller learns it happened. Same call discipline as the two
// above: drain once before a load to discard any stale count, and again after it.
int TakeRaypathCommaMigratedCount();

// Returns the number of `summands` rows dropped since the last call because the file's text was not
// a valid filter expression, and resets the counter. The GUI-native load path used to hand every
// row straight to the tolerant parser, which reads an empty face-path token as if it were not there
// -- "3--5" came back as the path 3-5, a path the user never wrote, with nothing on screen saying
// so. Rows are now validated with the same ValidateSummandText the editor gates its OK button on,
// and a row that fails is dropped rather than reinterpreted. Same call discipline as the three
// above: drain once before a load to discard any stale count, and again after it to decide whether
// to show the notice.
int TakeInvalidSummandRowCount();

// Export preview as PNG (renders via FBO, must be called on GL thread).
// Thin wrapper over RenderExportToRgba + WriteRgbaBufferToPng.
bool ExportPreviewPng(const std::filesystem::path& path, PreviewRenderer& renderer, const PreviewViewport& vp);

// Write an already-rendered RGBA8 top-down buffer to disk as a PNG.
// Shared by ExportPreviewPng and DoExportPreviewPng so PNG I/O lives in one place.
[[nodiscard]] bool WriteRgbaBufferToPng(const std::filesystem::path& path, int w, int h,
                                        const std::vector<unsigned char>& rgba);

// Write `text` to `path` as-is (no BOM, no newline translation beyond the platform's). The one
// text-writing primitive both exports below share; false on an empty path or a write that did not
// complete.
[[nodiscard]] bool WriteTextFile(const std::filesystem::path& path, const std::string& text);

// Export configuration as JSON (CLI-compatible format)
bool ExportConfigJson(const std::filesystem::path& path, const std::string& json_str);

// Export the analysis panel's result list as CSV. The text is built by BuildAnalysisResultsCsv
// (analysis_panel.hpp) — this only puts it on disk, the same two-step shape as ExportConfigJson.
[[nodiscard]] bool ExportAnalysisResultsCsv(const std::filesystem::path& path, const std::string& csv);

// Write the diagnostics report JSON to `path`. Same on-disk contract as
// ExportConfigJson: a full-file write of the caller-frozen text, refusing
// nothing (the overwrite decision was made before this call).
[[nodiscard]] bool ExportDiagnosticsJson(const std::filesystem::path& path, const std::string& json_str);

// Must a text export to `path` be confirmed by the user first? True iff something is already
// there to lose — the export is a full overwrite, and what it writes is the GUI's own
// re-emission, which carries only what the GUI can express. Overwriting the very document that
// was imported is the case the ruling is about, but the harm ("a file you did not write is now
// the GUI's lossy view of it") is the same for any existing target, and answering the narrower
// question would mean carrying a "where did this document come from" field for nothing else.
// Both full-file text exports share it — the config JSON and the diagnostics report
// — the ruling's scope is the overwrite, not the
// payload.
//
// Pure, and separate from the dialog wrapper for the same reason BuildExportJsonOrWarn is: the
// decision is testable, the file dialog is not.
bool TextExportNeedsOverwriteConfirm(const std::filesystem::path& path);

// File dialog wrappers (return empty path on cancel)
std::filesystem::path ShowOpenDialog();
std::filesystem::path ShowSaveDialog();
std::filesystem::path ShowExportPngDialog();
std::filesystem::path ShowExportDualFisheyeEqualAreaDialog();
std::filesystem::path ShowExportEquirectangularDialog();
std::filesystem::path ShowExportJsonDialog();
std::filesystem::path ShowExportCsvDialog();
std::filesystem::path ShowExportDiagnosticsDialog();
std::filesystem::path ShowOpenImageDialog();


}  // namespace lumice::gui

#endif  // LUMICE_GUI_FILE_IO_HPP
