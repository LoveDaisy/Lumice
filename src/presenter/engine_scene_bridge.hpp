#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "include/lumice_base.h"
#include "include/lumice_editor.h"
#include "include/lumice_scene.h"
#include "presenter/scene_document.hpp"
namespace lumice::gui {
inline int AxisDistTypeToWire(AxisDistType type) {
  static_assert(static_cast<int>(AxisDistType::kCount) == 5, "Update AxisDistTypeToWire when adding new AxisDistType");
  switch (type) {
    case AxisDistType::kGauss:
      return LUMICE_DIST_GAUSS;
    case AxisDistType::kUniform:
      return LUMICE_DIST_UNIFORM;
    case AxisDistType::kZigzag:
      return LUMICE_DIST_ZIGZAG;
    case AxisDistType::kLaplacian:
      return LUMICE_DIST_LAPLACIAN;
    case AxisDistType::kGaussLegacy:
      return LUMICE_DIST_GAUSS_LEGACY;
    case AxisDistType::kCount:
      break;
  }
  return LUMICE_DIST_GAUSS;
}
inline LUMICE_Distribution ToLumiceDistribution(const ShapeDist& src) {
  return LUMICE_Distribution{ static_cast<int>(src.type), src.center, src.spread };
}

static_assert(static_cast<int>(ShapeDistType::kNoRandom) == LUMICE_DIST_NO_RANDOM,
              "ShapeDistType/LUMICE_DIST_* misaligned");
static_assert(static_cast<int>(ShapeDistType::kUniform) == LUMICE_DIST_UNIFORM,
              "ShapeDistType/LUMICE_DIST_* misaligned");
static_assert(static_cast<int>(ShapeDistType::kGauss) == LUMICE_DIST_GAUSS, "ShapeDistType/LUMICE_DIST_* misaligned");
static_assert(static_cast<int>(ShapeDistType::kZigzag) == LUMICE_DIST_ZIGZAG, "ShapeDistType/LUMICE_DIST_* misaligned");
static_assert(static_cast<int>(ShapeDistType::kLaplacian) == LUMICE_DIST_LAPLACIAN,
              "ShapeDistType/LUMICE_DIST_* misaligned");
static_assert(static_cast<int>(ShapeDistType::kGaussLegacy) == LUMICE_DIST_GAUSS_LEGACY,
              "ShapeDistType/LUMICE_DIST_* misaligned");
static_assert(LUMICE_SHAPE_SCALAR_FACE_5 == LUMICE_SHAPE_SCALAR_FACE_0 + 5 &&
                  LUMICE_SHAPE_SCALAR_COUNT == LUMICE_SHAPE_SCALAR_FACE_0 + 6,
              "LUMICE_SHAPE_SCALAR_FACE_* must be six contiguous slots ending the index space");

// RAII owner for a LUMICE_Scene handle. BuildScene (below) hands ownership to the caller as a
// ScenePtr rather than a raw handle so no GUI code path — however many early returns it grows —
// can leak one: there is deliberately not a single bare LUMICE_SceneDestroy call in src/gui/.
struct SceneDeleter {
  void operator()(LUMICE_Scene* scene) const { LUMICE_SceneDestroy(scene); }
};
using ScenePtr = std::unique_ptr<LUMICE_Scene, SceneDeleter>;

struct SceneDocument;
struct SimConfig;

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

// Raypath color (Step 3): identifies which raypath color-class ref triggered an ABI-bounds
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

// Build a LUMICE_Scene from SceneDocument: the single GUI→core assembly path, feeding both the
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
ScenePtr BuildScene(const SceneDocument& state, SceneIntent intent, FilterOverflowInfo* filter_overflow = nullptr,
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
std::map<int, int> ComputeCrystalPoolToCoreIdMap(const SceneDocument& state);
std::map<int, int> ComputeCrystalPoolToCoreIdMap(const std::vector<Layer>& layers);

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
//     horizon/canvas all come from SceneDocument, and intensity_factor bakes 2^exposure_offset, because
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
bool BuildExportJsonOrWarn(const SceneDocument& state, std::string* out_json, std::string* out_warning);

// Live SoP expansion: summary of how many post-Cartesian
// clauses a SoP would expand to and whether the ABI clause/term cap was hit.
// Delegates to the same ExpandSopToClauses used by BuildScene, so the live
// preview cannot drift from the commit path
// (single-owner invariant — no re-implementation on the GUI side). Meant
// only for cheap on-typing preview: value bounded by LUMICE_MAX_CONFIG_CLAUSES.
struct SopExpansionSummary {
  // 0..LUMICE_MAX_CONFIG_CLAUSES; degenerate default is 1. 0 means every row of the SoP was
  // blank, i.e. the filter states nothing and commits as no filter at all — a legitimate
  // result, not an error (the expansion used to substitute a match-all clause here).
  size_t clause_count = 0;
  bool overflow = false;  // true iff the expansion tripped the clause/term cap
};
SopExpansionSummary SummarizeSopExpansion(const FilterConfig& f);

float ComputeGridStep(float fov);
std::vector<float> ComputeGridElevationAngles(float step);
std::vector<float> ComputeGridLongitudeAngles(float step);
}  // namespace lumice::gui
