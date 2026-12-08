#ifndef LUMICE_GUI_CRYSTAL_PREVIEW_HPP
#define LUMICE_GUI_CRYSTAL_PREVIEW_HPP

#include "gui/axis_presets.hpp"
#include "imgui.h"
#include "include/lumice_editor.h"

namespace lumice::gui {

struct CrystalConfig;
struct GuiState;

// Seed the session selection once, after startup defaults resolve. Never call from document IO
// or ResetCrystalView; modal Combo edits remain live across New/Open/Revert.
void InitializeCrystalPreviewSession(const GuiState& startup_state);

// Crystal preview trackball state
extern float g_crystal_rotation[16];
extern float g_crystal_zoom;
extern int g_crystal_style;
extern int g_crystal_mesh_hash;
extern bool g_crystal_axes;  // Session-only overlay visibility, never document state.

// Shared by the canvas marks and the Axis row legend.
inline constexpr ImU32 kAxisGizmoColors[]{ IM_COL32(232, 118, 118, 255), IM_COL32(82, 196, 174, 255),
                                           IM_COL32(236, 184, 84, 255) };

// Crystal preview helpers
int CrystalParamHash(const CrystalConfig& c);

// Returns true if the crystal has an active shape-field randomization (any consumed ShapeDist with
// type != kNoRandom), i.e. the preview mesh would vary with sample_seed. Only the shape fields that
// the current c.type actually feeds into LUMICE_CrystalParam are checked (kPrism → height; kPyramid
// → prism_h/upper_h/lower_h), plus face_distance[6] which both types consume. This mirrors the
// branch in BuildCrystalMeshData so the animation gate never spins on a field the mesh ignores.
bool HasActiveShapeRandomization(const CrystalConfig& c);
// O is observation only, in the Y-Z-swapped mesh/world frame. Physical pose R
// is derived from live edit buffers, never stored in the trackball matrix.
void ResetCrystalViewToRepresentative();

enum class AxisGizmoFocus { kNone = -1, kZenith = 0, kAzimuth = 1, kRoll = 2 };

struct EulerGenerator {
  float axis[3]{};     // Unit signed generator axis in mesh/world coordinates.
  float radial[3]{};   // Unit zero-sweep direction, perpendicular to axis.
  float span_deg = 0;  // Total sweep: Gaussian ±1 sigma, Uniform total range.
  bool soft = false;   // Fade characteristic swings; Uniform has hard support endpoints.
};

struct EulerPortrait {
  float physical_rotation[16]{};  // Representative S R S^T; generators remain true-mean centered.
  EulerGenerator generators[3];   // Zenith, Azimuth, Roll (same order as Axis buffers).
  bool isotropic = false;
  bool polar = false;  // Roll and azimuth axes coincide as unoriented lines.
};

EulerPortrait ComputeEulerPortrait(const AxisDist params[3]);
void ComposeCrystalPreviewRotation(const float observation[16], const float physical[16], float out[16]);

struct AxisGizmoGeometry {
  float exit_neg = 0;
  float exit_pos = 0;
  float radius = 0.36f;
};

// Convex ray exits and maximum perpendicular vertex radius, in the rotated world frame.
AxisGizmoGeometry ComputeAxisGizmoGeometry(const LUMICE_CrystalMesh& mesh, const float physical[16],
                                           const float axis[3], float margin);

struct AxisGizmoSnapshot {
  bool submitted = false;
  EulerPortrait portrait;
  float observation[16]{};
  float render_rotation[16]{};  // O R, the actual mesh/face-label submission.
  AxisGizmoFocus highlight = AxisGizmoFocus::kNone;
  bool generator_present[3]{};
  bool horizon_present = false;
  int arrowheads[3]{};
  int interior_segments[3]{};
  int foreground_segments[3]{};
  int rear_segments[3]{};
  int occluded_segments[3]{};
};

// Modal rows publish transient focus; stale frames expire without a tab-close writer.
void SetAxisGizmoFocus(AxisGizmoFocus focus);
const AxisGizmoSnapshot& GetLastAxisGizmoSnapshot();
void ResetAxisGizmoSnapshot();
void DrawAxisGizmo(const EulerPortrait& portrait, const float observation[16], float zoom,
                   const LUMICE_CrystalMesh* mesh, ImVec2 image_pos, ImVec2 image_size, ImDrawList* draw_list);
void ApplyTrackballRotation(float dx, float dy);

// Fixed preview sample seed. The GUI CrystalConfig shape fields are now first-class distributions,
// so a randomized shape DOES vary with the seed; this constant deliberately pins the preview to a
// single deterministic draw (seed 0) so the modal preview and thumbnails stay stable frame-to-frame
// and match the four tracked crystal reference images. It keeps the call sites (edit_modals.cpp,
// thumbnail_cache.cpp) on the SAME value rather than each inlining a literal. `inline constexpr`
// gives one definition across TUs.
// TODO(gui-preview-animation, gui-shape-randomization): replace with a real, per-frame-varying seed
// source so the preview animates while a shape distribution is active.
inline constexpr unsigned long long kPreviewFixedSampleSeed = 0;

// Build crystal mesh data from config: construct a LUMICE_CrystalParam, sample via
// LUMICE_GetCrystalMesh, then apply Y-Z swap + AABB normalization. `sample_seed` selects the
// shape draw (fixed to kPreviewFixedSampleSeed for a stable preview; a randomized shape yields a
// different but deterministic mesh per seed).
// Caller allocates LUMICE_CrystalMesh on stack (fixed-size arrays, no free needed). Returns true on success.
bool BuildCrystalMeshData(const CrystalConfig& cr, unsigned long long sample_seed, LUMICE_CrystalMesh* out);

// Build crystal mesh from config, apply Y-Z swap and AABB normalization,
// then upload to g_crystal_renderer. Returns the computed param hash, or 0 on failure.
int BuildAndUploadCrystalMesh(const CrystalConfig& cr, unsigned long long sample_seed);

// Access the most-recently uploaded crystal mesh (Y-Z swapped + AABB normalized).
// Returns nullptr if no mesh has been built yet or after ResetLastCrystalMesh().
// The returned pointer refers to file-scope singleton state in crystal_preview.cpp;
// the address remains stable across calls — only the pointed-to contents are
// overwritten by each BuildAndUploadCrystalMesh() call.
const LUMICE_CrystalMesh* GetLastCrystalMesh();

// Invalidate the cached mesh. Used in GUI tests to ensure per-case state isolation.
void ResetLastCrystalMesh();

}  // namespace lumice::gui

#endif  // LUMICE_GUI_CRYSTAL_PREVIEW_HPP
