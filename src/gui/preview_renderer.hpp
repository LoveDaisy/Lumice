#ifndef LUMICE_GUI_PREVIEW_RENDERER_HPP
#define LUMICE_GUI_PREVIEW_RENDERER_HPP

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "gui/gui_constants.hpp"
#include "gui/gui_state.hpp"

namespace lumice::gui {

inline constexpr float kOverlaySentinel = -9999.f;

// How many parallels, and how many meridians, the preview shader can draw at once: the size of the
// two level-list uniform arrays in kFragmentShader (preview_renderer.cpp, u_elevation_deg /
// u_longitude_deg). Equal to LUMICE_MAX_ANNOTATION_LINES because the widest list the GUI builds —
// 720 meridians at its narrowest field of view (ComputeGridLongitudeAngles at a 0.5 deg step) —
// is what that ceiling was widened for, so the two are one number for one reason. A list longer
// than this is TRUNCATED at upload (Render()), which the GUI cannot produce and core would reject.
// The circles' capacity is kMaxAnnotationCircles (gui_constants.hpp), the list's own ceiling.
inline constexpr int kMaxOverlayLevels = LUMICE_MAX_ANNOTATION_LINES;

// The "no marker anywhere" position array. A function for the same reason GuiState's
// MakeDefaultMarkers() is one: the value is six identical pairs, and a member initializer spelling
// them out is six lines that say nothing the name does not.
inline std::array<std::array<float, 2>, LUMICE_ANNOTATION_MARKER_COUNT> MakeAllSentinelMarkerPositions() {
  std::array<std::array<float, 2>, LUMICE_ANNOTATION_MARKER_COUNT> out;
  out.fill({ kOverlaySentinel, kOverlaySentinel });
  return out;
}

// Source texture format. Dual-fisheye overlap parameters for sampling a
// packed front/back hemisphere texture. Owned by the producer (GUI hard-codes
// kDualFisheyeOverlap today; future: server/RawXyzResult may supply).
struct SourceFormat {
  float max_abs_dz = 0.0f;  // overlap zone threshold (0 = no blend)
  float r_scale = 1.0f;     // projection r_scale for overlap normalization
};

// View / projection parameters. Field order is part of the ABI for
// kDualFisheyeExportViewProj / kEquirectExportViewProj aggregate initializers
// defined just below — DO NOT REORDER fields; insertions must be mirrored in
// the aggregate initializers in the same edit.
struct ViewProjection {
  int lens_type = kLensTypeLinear;  // Index into kLensTypeNames (int for Core interop)
  float fov = 90.0f;                // Degrees
  float elevation = 0.0f;           // Degrees
  float azimuth = 0.0f;             // Degrees
  float roll = 0.0f;                // Degrees
  int visible = kVisibleFull;       // Index into kVisibleNames (int for shader uniform)
  bool front = false;               // Independent front-hemisphere clip flag
  // Globe only: the far-side fade range (RenderConfig::globe_back_fade). Trailing, so the
  // aggregate-initialized export presets below leave it 0.
  float globe_back_fade = 0.0f;
};

// Canonical ViewProjection values for export code paths. Kept adjacent to
// ViewProjection so aggregate-initializer field order can be verified at a
// glance. Field order, top-to-bottom: lens_type, fov, elevation, azimuth, roll, visible, front.
inline constexpr ViewProjection kDualFisheyeExportViewProj = {
  kLensTypeDualFisheyeEqualArea, 180.0f, 0.0f, 0.0f, 0.0f, kVisibleFull, false,
};
inline constexpr ViewProjection kEquirectExportViewProj = {
  kLensTypeRectangular, 180.0f, 0.0f, 0.0f, 0.0f, kVisibleFull, false,
};

struct Exposure {
  float intensity_factor = 1.0f;
  float intensity_scale = 0.0f;  // = intensity_factor / per_pixel_intensity (0 = not in XYZ mode)
};

// Auxiliary line overlay (horizon, altitude grid, sun circles, view circles) drawn on top
// of the preview.
//
// The show_* fields here control **line** rendering only (shader uniforms
// u_show_horizon / u_show_grid / u_show_sun_circles / u_show_view_dist). They are sourced from
// GuiState::show_<x>_line. The companion fields GuiState::show_<x>_label are read where the
// label anchors are consumed (app_panels.cpp / app.cpp, through AnnotationAnchors), not here.
struct OverlayDecoration {
  bool show_horizon = false;
  bool show_grid = false;
  bool show_sun_circles = false;
  bool show_view_dist = false;
  // WHERE the curves are, stated as the definition the shader evaluates per fragment rather than as
  // pixels: the parallels and meridians of the grid and the circles' radii, in degrees, and the
  // direction the circles are centred on. The same three lists and the same direction go into the
  // core anchor request (AnnotationViewInputFor, app_panels.cpp), which is what makes the drawn
  // curve and the label placed on it two readings of one input rather than two inputs.
  //
  // Parallels/meridians past kMaxOverlayLevels and either ring family's circles past
  // kMaxAnnotationCircles are not uploaded (Render() clamps the counts); the GUI's own lists never
  // reach either bound.
  std::vector<float> elevation_deg;
  std::vector<float> longitude_deg;
  std::vector<float> angular_dist_deg;
  // Circles about the camera's OPTICAL AXIS. No centre field beside this list, unlike
  // reference_dir for the sun circles below: the axis is -u_view_matrix[2] in the shader's world
  // frame, and that matrix is uploaded from view_proj every frame already — a second statement of
  // the same direction here could only disagree with it (core derives its axis from the same
  // view angles, so the two sides agree by construction rather than by a value being copied).
  std::vector<float> view_dist_deg;
  // Unit vector, world frame, the direction light TRAVELS (altitude = asin(-z)) — GuiSunWorldDir's
  // output, the same value the anchor request's reference_dir carries.
  float reference_dir[3] = { 0.0f, 0.0f, -1.0f };
  float horizon_color[3] = { 0.8f, 0.2f, 0.2f };
  float grid_color[3] = { 1.0f, 1.0f, 1.0f };
  float sun_circles_color[3] = { 1.0f, 0.9f, 0.3f };
  float view_dist_color[3] = { 0.4f, 0.9f, 1.0f };
  float horizon_alpha = 0.6f;
  float grid_alpha = 0.3f;
  float sun_circles_alpha = 0.5f;
  float view_dist_alpha = 0.5f;

  // The sky reference points: pixel-space ring markers, one slot per core marker id.
  //
  // marker_screen_pos: CPU-precomputed; center-origin pixel coords, y-up (matches the shader's
  // `pos = v_ndc * u_resolution * 0.5`). Sentinel (-9999, -9999) when the direction is offscreen /
  // behind the camera / on an unsupported lens — the shader compares distance and naturally skips
  // it.
  //
  // There is deliberately NO per-marker enable flag and no count beside these: the sentinel
  // ALREADY expresses "do not draw this one", so a marker the user has switched off is written as
  // one and needs no second switch. A count would additionally impose an ordering the id indexing
  // exists to avoid.
  std::array<std::array<float, 2>, LUMICE_ANNOTATION_MARKER_COUNT> marker_screen_pos = MakeAllSentinelMarkerPositions();
  std::array<std::array<float, 3>, LUMICE_ANNOTATION_MARKER_COUNT> marker_color{};
  // Family-wide, matching GuiState and LUMICE_RenderParam: colour tells the points apart, size and
  // transparency say what KIND of annotation they are.
  float markers_alpha = 0.6f;
  float markers_radius_px = 8.0f;

  // Lens border: outline of the projection's valid image circle. The shader
  // derives the geometry itself from lens type / FOV / resolution (see
  // overlayLensBorder), so unlike the reference-point markers there is no
  // CPU-precomputed screen position or radius here.
  bool show_lens_border = false;
  float lens_border_color[3] = { 0.3f, 0.7f, 1.0f };
  float lens_border_alpha = 0.6f;

  static OverlayDecoration Disabled() { return {}; }
};

struct Background {
  bool enabled = false;
  float alpha = 1.0f;
  float aspect = 1.0f;
  // 2D pan + zoom of the background image within the viewport rectangle, sourced from
  // GuiState::bg_offset_x / bg_offset_y / bg_scale. `zoom` here is NOT ViewProjection::fov: it
  // only scales the background's UV transform (the photo the user is comparing against), and
  // never touches the simulated frame's camera. Both happen to be reachable from a scroll on the
  // canvas, told apart by whether the pan/zoom modifier key is held — see kBgModifierName below.
  // Identity is (0, 0, 1): centered contain fit.
  float pan_x = 0.0f;
  float pan_y = 0.0f;
  float zoom = 1.0f;

  static Background Disabled() { return {}; }
};

// Analyze-only display composition, explicitly opted into at each Render() call. Never carried
// in PreviewParams: screenshot/full-sky exports copy those params and must remain MC-only.
enum class AnalyzePictureMode { kMC = 0, kPath = 1, kBlend = 2 };
inline constexpr float kPathRasterUnavailable = -1.0f;

struct PreviewParams {
  SourceFormat source;
  ViewProjection view_proj;
  Exposure exposure;
  OverlayDecoration overlay;
  Background bg;

  // The sky colour painted behind the halo. Named apart from `bg` above on purpose: that one is
  // the background IMAGE overlay (a photo the user compares against, blended as a lerp that dims
  // the halo), this one is a background COLOUR added to the halo's radiance. Different blend laws
  // for different jobs — see the shader's u_background use and Background's own comment.
  //
  // LINEAR RGB, converted from GuiState::RenderConfig::background (which is sRGB, the numbers a
  // colour picker shows) by whoever fills this struct — app_panels.cpp for the live preview,
  // inherited unchanged by the three export entry points through BuildExportParams. Linear because
  // the addition has to happen before the sRGB transfer curve; the default of all zeroes makes the
  // addition a no-op, so a caller that never touches this field renders exactly as before.
  float background_color_linear[3] = { 0.0f, 0.0f, 0.0f };

  // The PAPER colour under `tone == 1`, and a third distinct thing from the two above: `bg` is a
  // photo behind the halo, `background_color_linear` is the SKY the halo's light is added to, and
  // this is the SHEET the ink is laid on. They are separate fields so that "print onto the default
  // black background" is not a state the document can reach at all — see
  // doc/rendering/print-mode-subtractive-ink.md §6.
  //
  // LINEAR RGB, on the same terms as background_color_linear: converted from
  // GuiState::RenderConfig::paper (sRGB, what the picker shows) by whoever fills this struct, and
  // inherited unchanged by the export entry points through BuildExportParams.
  float paper_color_linear[3] = { 1.0f, 1.0f, 1.0f };

  // Which operator turns radiance into pixels: 0 = screen (additive, the historical one), 1 =
  // print (subtractive ink on paper). Same int spelling as config::RenderConfig::Tone and
  // GuiState::RenderConfig::tone, so the value travels the whole chain without a mapping table
  // that could invert.
  //
  // The default of 0 is what makes every caller that never touches this field render exactly as
  // before, the same guarantee background_color_linear's all-zero default gives.
  int tone = 0;

  // Display: 0 = normal with sky, 1 = halo-only post-gamma channel-B-R (same exposure/view). Same int
  // spelling as config::RenderConfig::DisplayMode and GuiState::RenderConfig::display_mode, and the
  // same "0 renders exactly as before" default as `tone` above.
  int display_mode = 0;
};

// The exposure measurements that travelled with a linear-XYZ texture when it was produced, kept
// beside the pixels because they are meaningless apart: ComputeMonoExposure turns the raw texel
// values into display brightness through exactly these numbers, so a document that stores the
// texels has to store them too or it reopens black. They are per-snapshot MEASUREMENTS of the
// frame (what landed, what was emitted, the sky anchor), not settings — which is why they ride in
// the .lmc texture section and not in the JSON document body that the settings live in.
struct XyzTextureMeta {
  // LUMICE_RawXyzResult::snapshot_intensity — the relative-mode denominator.
  float snapshot_intensity = 0.0f;
  // LUMICE_RawXyzResult::emitted_energy — the absolute-mode denominator.
  float emitted_energy = 0.0f;
  // The mono auto-EV anchor in the texture's own units: axis_solid_angle * anchor_l99_sky, the
  // product SyncFromPoller (app.cpp) stores in GuiState::p99_raw_y for the mono path. Stored as
  // the product rather than the two factors so a reopened document recomputes ev_auto from the
  // very float the live view used.
  float mono_anchor = 0.0f;
  // LUMICE_RawXyzResult::effective_pixels — status-bar statistic only.
  int effective_pixels = 0;
};

// One texture-upload attempt's outcome, returned by every upload entry point. ok == true means
// the new frame IS the display texture now, and the display metadata (GetTextureWidth/Height,
// GetTextureMode, GetXyzTextureScale) describes GL storage that was verified to exist. ok ==
// false means the display was not advanced to this frame: stage names the GL step that failed,
// gl_error the raw error it reported, and old_frame_retained says whether the PREVIOUSLY
// displayed frame is provably untouched — true when the failure happened before the texture was
// touched or was an ordinary GL error (the offending command is ignored with no side effect),
// false after a real or injected GL_OUT_OF_MEMORY at a texture stage, whose storage the spec
// leaves undefined (nothing but a fresh successful upload re-establishes trust; the caller must
// treat the display as unavailable, and this renderer already has).
//
// A caller that ignores this value is back to the pre-814 behavior: a failed upload silently
// leaves whatever was previously committed (or, at the conservative-revoke stages, worse), which
// is exactly the defect class this result exists to close.
struct UploadResult {
  bool ok = false;
  enum class Stage {
    kNone = 0,
    kInvalidInput,            // null data / non-positive size / no texture object
    kFenceWait,               // glClientWaitSync on the staging slot timed out or failed
    kPboAllocate,             // glBufferData failed
    kPboMap,                  // glMapBufferRange returned null
    kPboUnmap,                // glUnmapBuffer returned false
    kTexImage,                // glTexImage2D (re-definition) failed
    kTexUpdate,               // glTexSubImage2D failed
    kFenceCreate,             // glFenceSync failed (frame itself committed; the slot is torn down)
    kStorageMismatch,         // post-define level-0 storage query disagrees with the request
    kCpuAllocation,           // a host-side buffer allocation threw std::bad_alloc (no GL call made)
    kRenderTargetAllocation,  // an export target's RGBA8 renderbuffer storage failed (no texture involved)
  };
  Stage stage = Stage::kNone;
  // GLenum observed at the failing stage; 0 when the stage failed without a reported error
  // (e.g. a null map pointer, a CPU allocation, or nothing failed). For kFenceWait the drained
  // driver error flag when one was set, otherwise the sync return status.
  int gl_error = 0;
  int request_width = 0;
  int request_height = 0;
  bool old_frame_retained = false;
  // ---------------------------------------------------------------------------
  // Observer-only measurements, filled by the path where the value is already
  // in hand and consumed by the diagnostics report (app.cpp's upload bracket).
  // The acceptance logic must not branch on any of them; untouched = not
  // observed, and the report says so instead of guessing.
  // ---------------------------------------------------------------------------
  // The level-0 storage witness the success paths measure before committing
  // (and the storage-mismatch revoke carries back): what the driver actually
  // allocated. actual_internal_format is the raw GL constant (GL_RGB8 /
  // GL_RGB16F).
  bool actual_queried = false;
  int actual_width = 0;
  int actual_height = 0;
  unsigned int actual_internal_format = 0;
  // The staging slot capacity this attempt allocated at (the staged XYZ path
  // only; 0 = no staging storage was touched — client-memory paths, uint8).
  size_t pbo_bytes = 0;
  // The float16 scale this attempt quantized with (0 = no quantization ran:
  // a half source rides its own bits unquantized).
  float xyz_half_scale = 0.0f;
  // The staged path committed the frame while its last strip's fence creation
  // failed (glFenceSync returned null): the frame is displayed, but the torn
  // down slot's next write runs unguarded. A completed result carrying this
  // fact is still an observed failure fact for the diagnostics retention.
  bool fence_create_failed = false;
  // The GL error flag reading that fence-creation branch performed (0 = the
  // flag stood clean): a failed fence creation may stand behind a driver
  // error, and the code must not be lost behind the boolean above.
  unsigned int fence_create_gl_error = 0;
  // True when result.gl_error on the fence-wait stage is the sync STATUS
  // (GL_TIMEOUT_EXPIRED / GL_WAIT_FAILED) rather than a GL error code: the
  // branch reports whichever its read produced, and the report must not
  // mislabel a sync status as a driver error.
  bool fence_wait_code_is_sync_status = false;
};

// Human-readable name for one UploadResult::Stage — the log spelling shared by the renderer and
// every caller that reports an UploadResult (SyncFromPoller included). Defined once in
// preview_renderer.cpp.
const char* UploadStageName(UploadResult::Stage stage);

// The strip staging budget: each of the two staging slots is allocated at this target, so a
// full-size upload's staging never exceeds ~4 MiB regardless of the frame's size (8192x4096
// lands at 2 x 1.97 MiB — the 4 MiB is a budget the row granularity can undershoot, not a
// capacity every resolution fills). This replaces the two full-size slots — 2 x 192 MiB at
// 8192x4096 — whose nominal byte count used to dominate the preview's GL footprint.
inline constexpr size_t kXyzStagingSlotTargetBytes = 2u * 1024u * 1024u;

// How one full-size XYZ upload is cut into staging strips. Pure arithmetic over the frame's
// shape (unit-testable without a window); the renderer consumes one plan per attempt and never
// re-derives a second cut of the same frame. rows_per_strip is a whole number of ROWS (the strip
// is a band of full-width rows — GL_UNPACK_ALIGNMENT 2 covers every width because a row is
// width*3*2 bytes, always even), so the tail strip's valid data length is its remaining row
// count and the slots' allocation is rows_per_strip * row_bytes — the CAPACITY a slot holds,
// which the tail strip's glTexSubImage2D height deliberately does not have to fill.
struct XyzStripPlan {
  int rows_per_strip = 0;  // >= 1, <= height
  int strip_count = 0;     // ceil(height / rows_per_strip)
  size_t row_bytes = 0;    // width * 3 * sizeof(uint16_t): one row of half bits
  size_t slot_bytes = 0;   // rows_per_strip * row_bytes: what one staging slot is allocated at
};

// The plan for a (width, height) half-bit frame. `max_rows_override` > 0 caps rows_per_strip
// (the test seam above); it can only shrink the strips, never grow them past the budget rule.
XyzStripPlan ComputeXyzStripPlan(int width, int height, int max_rows_override);

class PreviewRenderer {
 public:
  PreviewRenderer();
  ~PreviewRenderer();

  // What the source texture's samples MEAN, and therefore how much of the display chain the
  // shader still owes them. Mirrored by the kTexMode* constants in the GLSL (preview_renderer.cpp)
  // — the two enumerations are one contract and their values must stay in step.
  enum class TextureMode : int {
    // 8-bit sRGB texels that already carry the sky colour, drawn as they are. Two producers, and
    // neither can be corrected at display time: ClearTexture()'s 1x1 black pixel, and a .lmc
    // written before the format carried radiance-only textures (v <= 3), whose sky is summed into
    // every texel and cannot be un-summed where the bake clipped.
    kSrgbComposited = 0,
    // Float XYZ radiance: the live simulation, and a .lmc from format v5 on, whose texture section
    // is the live frame's floats — so a reopened document renders through the branch the live
    // view rendered through, on the same bytes.
    kXyz = 1,
    // 8-bit sRGB texels carrying the halo's radiance ALONE — exposure already applied, no sky.
    // The shader applies the target lens's relative illumination, then sky only in Normal, by the same
    // lines and in the same order as the XYZ branch. Producers: the raypath-colour composite the
    // server bakes, and a v4 .lmc (the format that baked exposure into 8 bits).
    kSrgbRadiance = 2,
  };

  bool Init();
  void Destroy();

  // All three entry points return an UploadResult (see above) and commit display state only on
  // a fully successful, storage-verified upload. The CPU mirror is written only by the paths
  // named below; it is the SAVE source, and its dimensions are its own (GetCpuTextureWidth/
  // Height) — never read back off the display.

  // Upload equirectangular image (RGB, uint8, row-major) whose texels ALREADY carry the sky
  // colour — see TextureMode::kSrgbComposited. The only remaining producer is a legacy .lmc.
  // On success the bytes also land in the uint8 CPU mirror (the mirror's one live production
  // writer for the 8-bit modes: a reopened pre-v4 document re-saved without a run must go back
  // out flagged composited).
  UploadResult UploadTexture(const unsigned char* data, int width, int height);

  // The same bytes, but carrying the halo's radiance alone — see TextureMode::kSrgbRadiance.
  // Two producers: the composite (raypath-colour) preview, and a v4 .lmc being reopened.
  UploadResult UploadRadianceTexture(const unsigned char* data, int width, int height);

  // Upload equirectangular XYZ float data — the live simulation preview, and a v>=5 .lmc being
  // reopened (the same bytes a live upload of that frame carried). Does NOT touch the CPU mirror:
  // this runs at the poll rate, and Save refreshes the mirror from the retained poller payload
  // instead — see UpdateCpuXyzTextureData.
  UploadResult UploadXyzTexture(const float* data, int width, int height);

  // Upload a frame that is ALREADY the quantized half bits at storage scale `scale` — a v6 .lmc's
  // texture section exactly as the file held it (LmcTexture::xyz_half). The bits are the upload
  // INPUT, not a preview of floats: no dequantize, no re-quantize, no full-frame float mirror, and
  // the held scale becomes tex_xyz_scale_ unchanged. That is what keeps a reopened document's GPU
  // texture bit-identical to the live one's while the CPU side never holds anything but the file's
  // own 192 MiB (at 8192x4096): quantize(dequantize(quantize(x))) == quantize(x) made the v6
  // round trip exact, and this path skips even the first quantize. Same UploadResult contract,
  // same strip-staged path, same one-scale-per-attempt rule as UploadXyzTexture.
  UploadResult UploadXyzHalfTexture(const uint16_t* half_bits, int width, int height, float scale);

  // Full-resolution XYZ upload WITHOUT the staging slots: recovery tier 1 — what a staging
  // allocation/map/wait failure falls back to when the texture itself still fits (plan 814 §3.2:
  // "低 staging 压力的完整上传路径"). The float variant quantizes into one strip-sized CPU scratch
  // (never a full-frame transient — the memory-pressure situation this tier serves is exactly
  // where a 192 MiB scratch would throw) and uploads strip-wise from client memory; no fence is
  // created because no async DMA exists to guard. Same UploadResult contract, same witness, same
  // commit as the staging path.
  UploadResult UploadXyzTextureNoStaging(const float* data, int width, int height);

  // The half twin of UploadXyzTextureNoStaging: client-memory strips read STRAIGHT from the held
  // bits — no staging slot and no transient copy, because the upload's source is already in
  // client memory and already quantized. Recovery tier 1 for a half file source.
  UploadResult UploadXyzHalfTextureNoStaging(const uint16_t* half_bits, int width, int height, float scale);

  // Analyze-only, row-major equal-area longitude x sin(latitude) raster: longitude starts at
  // -pi, row 0 at z=+1. Finite nonnegative values are power/sr; negative/nonfinite cells are
  // unavailable (zero is valid). Normalized/log-colored independently of MC exposure. Main GL
  // thread only; no retained CPU copy. Empty input clears. Failed/invalid uploads become unknown,
  // never the previous path. Returns false on failure; caller owns query status and identity.
  bool SetPathRaster(const std::vector<double>& values, int width, int height);
  void ClearPathRaster();

  // Render preview into the given viewport region (in framebuffer pixels). Only Analyze's main
  // picture opts into Path/Blend; the default keeps Render and every export on the MC path.
  void Render(int vp_x, int vp_y, int vp_w, int vp_h, const PreviewParams& params,
              AnalyzePictureMode path_mode = AnalyzePictureMode::kMC);

  bool HasTexture() const { return tex_width_ > 0 && tex_height_ > 0; }
  // What texture_ currently holds, i.e. which shader branch the next Render() takes. Read-only;
  // the upload entry points are the only writers.
  TextureMode GetTextureMode() const { return tex_mode_; }
  // The float16 storage scale of the XYZ texture on the GPU (ComputeXyzHalfScale over the floats
  // the last UploadXyzTexture received); Render() hands it to the shader as u_xyz_scale.
  // Meaningless unless GetTextureMode() == kXyz.
  float GetXyzTextureScale() const { return tex_xyz_scale_; }
  void ClearTexture();

  // Update the CPU-side uint8 mirror only (no GL upload, no tex_mode_ change, and — the 814
  // separation — no display-size write: the mirror's dimensions are cpu_tex_width_/height_).
  // `mode` is what the CALLER baked into these bytes — kSrgbRadiance (the default: every producer
  // that bakes bytes into the mirror bakes the halo alone) or kSrgbComposited (a pre-v4 .lmc's
  // sky-summed bytes, whose label must survive a failed display so a re-save does not paint its
  // sky twice). Production no longer reaches the default — Save mirrors linear XYZ through
  // UpdateCpuXyzTextureData — but the seam stays for tests and the 814 failed-open save-source
  // path.
  void UpdateCpuTextureData(const unsigned char* data, int width, int height,
                            TextureMode mode = TextureMode::kSrgbRadiance);

  // Update the CPU-side linear-XYZ mirror only (no GL upload, no tex_mode_ change, no
  // display-size write): the W*H*3 floats exactly as UploadXyzTexture received them, plus the
  // measurements that expose them. This is what Save serializes. It is NOT written by
  // UploadXyzTexture itself: that runs at the poll rate on a buffer of tens of megabytes, and a
  // second copy there would double the cost of every live upload for the benefit of the
  // occasional Save. The frame stays reachable through the poller payload the upload came from,
  // so Save copies it once, at Save time.
  void UpdateCpuXyzTextureData(const float* data, int width, int height, const XyzTextureMeta& meta);

  // The half twin of UpdateCpuXyzTextureData: the kXyz mirror takes a frame ALREADY held as
  // binary16 + scale — a v6 open's writer. Two shapes for the two owners of the bits: the move
  // overload takes the caller's buffer itself (the production open's handover — the inflated
  // bits BECOME the mirror, so the open never holds two full frames), the pointer overload
  // copies (tests seeding a mirror from their own bytes). Both clear the other two mirrors WITH
  // THEIR STORAGE (a representation switch retires the old one's allocation, not just its
  // element count) and record the same size/mode facts.
  void UpdateCpuXyzHalfTextureData(std::vector<uint16_t>&& half_bits, int width, int height, float scale,
                                   const XyzTextureMeta& meta);
  void UpdateCpuXyzHalfTextureData(const uint16_t* half_bits, int width, int height, float scale,
                                   const XyzTextureMeta& meta);

  // CPU-side mirror access (for .lmc file save). The mirror holds exactly one frame in exactly
  // one of three representations, and GetCpuTextureMode() names the MEANING, not the storage:
  // kXyz reads one of GetXyzTextureData() (float32 — a live frame refreshed at Save, or a v5
  // file) or GetXyzHalfTextureData() (binary16 + GetXyzHalfTextureScale() — a v6 file's own
  // bits, held in the form the file carries; CpuXyzStorageIsHalf() is the discriminator), the
  // two sRGB modes read GetTextureData(). A caller must branch on the mode (and, under kXyz, on
  // the storage query), not on which pointer is null.
  TextureMode GetCpuTextureMode() const { return cpu_tex_mode_; }
  const unsigned char* GetTextureData() const { return tex_data_.empty() ? nullptr : tex_data_.data(); }
  const float* GetXyzTextureData() const { return tex_xyz_data_.empty() ? nullptr : tex_xyz_data_.data(); }
  const uint16_t* GetXyzHalfTextureData() const {
    return tex_xyz_half_data_.empty() ? nullptr : tex_xyz_half_data_.data();
  }
  float GetXyzHalfTextureScale() const { return tex_xyz_half_scale_; }
  // Which storage the kXyz CPU mirror holds. False (float32) is the historical shape; true means
  // the frame is held as binary16 + scale exactly as a v6 file stored it, so Save re-encodes the
  // held bits and an upload consumes them without a representation change.
  bool CpuXyzStorageIsHalf() const { return !tex_xyz_half_data_.empty(); }

  // Test-only observability (gui/unit tests): the mirrors' HEAP footprint in bytes — capacity,
  // not element count. This is the quantity a representation retirement must drive to zero: the
  // null-pointer queries witness "no live frame in that representation", and a retired-but-
  // still-allocated mirror passes them while holding its old allocation. The retirement and
  // document-clear witnesses read this.
  size_t CpuMirrorCapacityBytesForTest() const {
    return tex_data_.capacity() + tex_xyz_data_.capacity() * sizeof(float) +
           tex_xyz_half_data_.capacity() * sizeof(uint16_t);
  }
  const XyzTextureMeta& GetXyzTextureMeta() const { return tex_xyz_meta_; }
  int GetTextureWidth() const { return tex_width_; }
  int GetTextureHeight() const { return tex_height_; }
  // The SAVE source's own dimensions — what SaveLmcFile serializes. Deliberately separate from
  // GetTextureWidth/Height above: the GPU texture tracks what is on screen, the mirror tracks
  // what Save would write, and since 814 a failed upload no longer lets the two write each
  // other's size.
  int GetCpuTextureWidth() const { return cpu_tex_width_; }
  int GetCpuTextureHeight() const { return cpu_tex_height_; }
  // Save eligibility: the mirror holds a frame (its own size > 0). A successful display without
  // a mirrored source still saves a texture-less document, and a failed display never borrows
  // eligibility from the GPU texture.
  bool HasCpuTexture() const { return cpu_tex_width_ > 0 && cpu_tex_height_ > 0; }

  // Test-only upload fault injection (gui_test main thread; never set in production): see the
  // comment on the upload_fault_hook_ member below for the contract.
  using UploadFaultHook = std::function<int(UploadResult::Stage)>;
  void SetUploadFaultHookForTest(UploadFaultHook hook) { upload_fault_hook_ = std::move(hook); }

  // Test seam (gui_test main thread): issues one REAL GL call the driver rejects
  // (GL_INVALID_VALUE, no state change), so a witness can arrange a genuinely driver-set error
  // flag. The fence-wait drain witness needs a flag the DRIVER placed — a synthesized hook
  // return value cannot produce one — to prove the wait-failure branch reads and clears it
  // before the next candidate's error reads. Deliberately not drained here.
  static void RaiseRealGlInvalidOperationForTest();

  // Test seam (gui/unit tests; never set in production): a hook consulted for EVERY renderer
  // instance after its own per-instance hook — the degraded-export witness must fail the
  // TRANSIENT full-source renderer's upload, which the app creates internally and tests cannot
  // reach. 0 = let the real call proceed, same contract as the per-instance hook.
  static void SetUploadFaultHookForAllForTest(UploadFaultHook hook);

  // Test seam (gui_test main thread; never set in production): while the counter is above zero,
  // shader compilation fails (each failure consumes one count), so a witness can drive Init's
  // partial-failure cleanup without hand-crafting a bad GLSL string.
  static void SetShaderCompileFaultForTest(int remaining_failures);
  static bool ShaderCompileFaultArmedForTest() {
    if (s_shader_compile_fault_for_test_ <= 0) {
      return false;
    }
    --s_shader_compile_fault_for_test_;
    return true;
  }

  // Test-only strip-size seam (gui_test main thread; never set in production): caps the strip
  // staging's rows per strip, so a small test image — the quick suite cannot afford a 8192x4096
  // frame — is still cut into MULTIPLE strips and exercises the per-strip fence wait, the slot
  // ping-pong and the tail strip. 0 = the production size rule. Production reads no env var and
  // takes no option for this: the seam exists so witnesses can reach states the default plan
  // only reaches at sizes the quick suite must not allocate.
  static void SetXyzStripRowsForTest(int max_rows);

  // Conservative revoke under a SHARED-CONTEXT OOM (GL spec §2.5: after the error the whole GL
  // state is undefined, and that state is shared by every renderer in the context — the
  // transient full-source export renderer included). A revoke that answers only the object that
  // happened to make the failing call leaves the preview sampling a texture nothing can vouch
  // for; the caller of a transient renderer that saw a real OOM invokes this so the display
  // stops being sampleable until a verified rebuild. Same body as ConservativeRevoke; public
  // because the caller is outside this object.
  void RevokeDisplayForContextOom();

  // End the staging slots' lifecycle when the upload path stops using them (a recovery tier at
  // or above 1 uploads from client memory; the explicit-unavailable state uploads nothing) AND
  // whenever a strip attempt is revoked before completing: each slot is nominal ~2 MiB (a
  // two-slot full-size store — 2 x 192 MiB at 8192x4096 — is what the strip plan replaced), a
  // document that settles at a reduced tier would otherwise carry both slots — and their
  // fences — until Destroy, and a revoked display must not leave guards behind for a recovery
  // path to inherit. The PBO path re-allocates its slot lazily if a later cycle re-establishes
  // tier 0. Fence deletion without a wait is safe by the spec: GL defers the underlying
  // storage's reclamation while a command stream still references it.
  void ReleaseStagingSlots();

  // Retire ALL CPU mirror storage WITHOUT touching any display fact: the dimensions, the
  // texture mode, the sim-layer gate and the pending blank are left exactly as they are — only
  // the save-source buffers' heap blocks are released. This is the file→accepted-live boundary:
  // when a live payload becomes the document's authoritative complete source, the bytes the
  // open wrote into the mirror have no reader left (Save refreshes the mirror from the payload),
  // and a v6 document's retired half mirror is 192 MiB of dead allocation on exactly the
  // machines this renderer serves. CPU-only and main-thread-safe like the mirror writers.
  void ReleaseCpuMirrorStorage();

  // Test-only observability (gui_test main thread): the registered byte count of one staging
  // slot, 0 once released — the lifecycle witness reads this, since no aggregate GL query names
  // buffer storage.
  size_t StagingSlotByteCountForTest(int slot) const { return pbo_byte_count_[slot]; }

  // Test-only observability (gui_test): how many PreviewRenderer instances are alive right now.
  // The transient full-source export renderer's lifetime is what the shared-context OOM's
  // resource ordering turns on — the rebuild cycle must not walk while the failed export's
  // renderer still holds its full-size source texture — and this counter is the witness read:
  // a hook fired at the rebuild's first upload captures it, where a still-alive transient shows
  // as the baseline plus one. Atomic because the test coroutine reads it while the main thread
  // constructs and destroys renderers.
  static int LiveInstanceCountForTest() { return s_live_instances_for_test_.load(); }

  // Test-only observability (gui_test): net live GL objects this class created minus deleted,
  // across ALL instances (the six persistent objects each Init builds — source texture,
  // background texture, VAO, VBO and the two programs — plus the staging-slot buffers).
  // Deliberately NOT the C++ instance count: scope exit alone never deletes GL objects (the
  // destructor maintains only the counter above), so "the transient is gone" and "its storage
  // is gone" are different propositions — the resource-release witnesses read THIS counter.
  // Shader objects are excluded by design: they are created and destroyed entirely inside Init
  // (and its failure cleanups), never outliving it. Atomic for the same cross-thread reason.
  static int LiveGlObjectCountForTest() { return s_live_gl_objects_for_test_.load(); }

  // Background image texture management (GL upload only, no file I/O)
  void UploadBgTexture(const unsigned char* data, int width, int height);
  void ClearBackground();
  bool HasBackground() const { return bg_width_ > 0 && bg_height_ > 0; }
  float GetBgAspect() const { return bg_aspect_; }

 private:
  unsigned int shader_program_ = 0;
  // The same program with the globe far-side sample compiled in (LUMICE_GLOBE_BACK_FADE); bound by
  // Render() only for a globe frame with a fade range > 0.
  unsigned int globe_back_fade_program_ = 0;
  unsigned int vao_ = 0;
  unsigned int vbo_ = 0;
  unsigned int texture_ = 0;
  // Lazily allocated auxiliary raster, never a simulation/source texture or save/export mirror.
  unsigned int path_texture_ = 0;
  bool path_raster_valid_ = false;
  int tex_width_ = 0;
  int tex_height_ = 0;
  // CPU-side mirror for .lmc save: exactly one of the two vectors is non-empty, and cpu_tex_mode_
  // names it. Deliberately separate from tex_mode_ below: the GPU texture tracks what is on
  // screen and is rewritten at the poll rate, the mirror tracks what Save would write and is
  // refreshed only at Save / Open time, so the two can legitimately disagree in between — and
  // since 814 their SIZES are separate fields too (cpu_tex_width_/height_), so a display-side
  // failure can never resize the save source and a mirror refresh can never resize the display.
  std::vector<unsigned char> tex_data_;      // RGB uint8 (kSrgbComposited / kSrgbRadiance)
  std::vector<float> tex_xyz_data_;          // linear XYZ float32 (kXyz, float storage)
  std::vector<uint16_t> tex_xyz_half_data_;  // linear XYZ binary16 (kXyz, half storage — a v6 file's own bits)
  float tex_xyz_half_scale_ = 0.0f;          // companion of tex_xyz_half_data_: the storage scale the file recorded
  XyzTextureMeta tex_xyz_meta_;              // companion of either XYZ representation
  TextureMode cpu_tex_mode_ = TextureMode::kSrgbComposited;
  int cpu_tex_width_ = 0;
  int cpu_tex_height_ = 0;
  TextureMode tex_mode_ = TextureMode::kSrgbComposited;  // what texture_ currently holds
  float tex_xyz_scale_ = 1.0f;                           // companion of texture_ under kXyz: the float16 storage scale
  // Whether the sim layer may be SAMPLED at all. The no-image state (a revoked display, a cleared
  // document) must not depend on "re-allocating a 1x1 black texture will succeed": after a real
  // OOM the GL's whole state is undefined (spec §2.5), and the blank redefinition can fail just
  // like any other allocation. While this is false, Render() passes u_sim_valid=0 and the shader
  // skips the texture fetch entirely — the zero-energy colour (paper/black) stands in for the sky,
  // background photo and overlay keep drawing, and NO texel of whatever the storage holds reaches
  // the screen. Set false by ClearTexture() and ConservativeRevoke(); set true only by a verified
  // blank (UploadBlankSimTexture) or a verified upload. Defaults true (Init's blank).
  bool sim_layer_valid_ = true;
  // The deferred blank's retry budget: a blank that fails (real OOM leaves the GL undefined) is
  // re-armed for the next frame up to kMaxBlankAttempts times, then the attempt STOPS until a
  // successful upload or a document switch re-arms it. Without the bound, every rendered frame
  // would re-attempt an allocation and log — an unbounded retry loop outside the recovery
  // ladder's one-cycle-per-authorization contract. The no-sample gate (sim_layer_valid_) stays
  // closed the whole time, so stopping costs nothing visually.
  int blank_attempts_ = 0;
  static constexpr int kMaxBlankAttempts = 4;

  // Test-only upload fault injection hook — consulted by the upload paths at each GL stage
  // boundary. The hook receives the stage about to run and returns the GLenum error to synthesize
  // for it (0 = let the real call proceed). The synthesized failure takes the SAME production
  // failure branch the real error would take — there is no parallel mock path — which is what
  // lets a gui_test witness the OOM-conservative and stage-propagation contracts on a healthy GL.
  // Every stage whose failure contract says "the texture/storage was not touched by this attempt"
  // (kTexImage/kTexUpdate: an ordinary GL error means the offending command was ignored with no
  // side effect; kPboAllocate/kPboMap/kFenceWait: the call never issued) consults the hook BEFORE
  // the real call and skips it — that end-state equivalence is what makes the injection faithful
  // enough for pixel-readback witnesses. kPboUnmap and kFenceCreate consult after (a successful
  // real call's end state — unmapped buffer / committed frame — matches the branch they force);
  // kStorageMismatch is synthesized-only. Cleared by every test's scope guard; see
  // test/gui/functional/test_preview_texture.cpp. Install through SetUploadFaultHookForTest
  // (public, above).
  UploadFaultHook upload_fault_hook_;
  // The all-instances test hook above; defined in preview_renderer.cpp.
  static UploadFaultHook s_upload_fault_hook_all_;
  static int s_shader_compile_fault_for_test_;
  // SetXyzStripRowsForTest's override; defined in preview_renderer.cpp.
  static int s_strip_rows_override_for_test_;
  // LiveInstanceCountForTest's counter; incremented/decremented by the constructor/destructor
  // (defined in preview_renderer.cpp).
  static std::atomic<int> s_live_instances_for_test_;
  // LiveGlObjectCountForTest's counter; maintained at the glGen/glCreate and glDelete sites
  // (defined in preview_renderer.cpp).
  static std::atomic<int> s_live_gl_objects_for_test_;
  // The hook's verdict for one stage, or 0 to proceed with the real call; the all-instances test
  // hook is consulted after this instance's own.
  int HookFaultFor(UploadResult::Stage stage) const {
    if (upload_fault_hook_) {
      const int forced = upload_fault_hook_(stage);
      if (forced != 0) {
        return forced;
      }
    }
    return s_upload_fault_hook_all_ ? s_upload_fault_hook_all_(stage) : 0;
  }

  // Deferred GL blank request. ClearTexture() sets this from any thread
  // (callable from coroutine workers without a GL context); Render() (main
  // thread, GL context) consumes it by re-uploading a 1x1 black pixel into
  // texture_ so the sim layer stops sampling stale pixels. Any method that
  // writes fresh real pixel data into texture_ MUST clear this flag first,
  // so the newest real write always wins over a pending blank (invariant not
  // enforced by the compiler — grep this comment before adding a new upload).
  bool needs_gl_blank_ = false;

  void UploadBlankSimTexture();

  // GL body shared by UploadTexture / UploadRadianceTexture; see the definition.
  UploadResult UploadUint8Texture(const unsigned char* data, int width, int height, TextureMode mode);

  // One XYZ upload attempt's input: the frame either as linear floats (quantized here, once, at
  // one frame-wide scale) or as already-encoded half bits with their storage scale. Exactly one
  // of the two pointers is non-null; the four public XYZ entry points are thin constructors of
  // this plus a use_staging flag.
  struct XyzUploadInput {
    const float* floats = nullptr;
    const uint16_t* half_bits = nullptr;
    float half_scale = 1.0f;
    int width = 0;
    int height = 0;
  };

  // The strip-staged upload core all four XYZ entry points share — the frame-level acceptance
  // boundary of plan H1 §3.2. One attempt = one complete pass over ComputeXyzStripPlan's strips,
  // each strip written through one of the two staging slots (strip k -> slot k&1, the slot's
  // fence waited before its reuse) or — with use_staging false — straight from client memory.
  // The display metadata, the no-sample gate and the pending-blank flag commit together, once,
  // AFTER the storage witness has verified the whole frame's storage; any earlier failure leaves
  // them describing whatever truthfully displayed before. The per-failure ruling is the frame's,
  // not the strip's: an ordinary GL error BEFORE this attempt has modified the texture (the
  // hook/skip convention means "touched" is still false) leaves the previous frame provably
  // standing (old_frame_retained true); ANY failure — ordinary or OOM — after a successful
  // define or strip write takes the conservative revoke, because the texture then holds a mix
  // of the old frame and this attempt's strips and nothing can vouch for it as either. OOM takes
  // the revoke wherever it lands (the 814 unified §2.5 ruling: the GL's whole state is
  // undefined), and a revoked attempt ends the staging slots' lifecycle so no unguarded slot or
  // orphan fence survives into the recovery path.
  UploadResult UploadXyzStrips(const XyzUploadInput& input, bool use_staging);

  // Drop one staging slot's buffer object and forget its registered size, so the next cycle in
  // that slot allocates a fresh store instead of writing into a buffer whose guard is gone (a
  // failed fence wait, a failed fence create, a texture-stage failure whose DMA may still be
  // reading it). Deleting a buffer that is the source of an in-flight DMA is safe: GL defers the
  // actual deletion until the reading command completes. Main thread only (GL call).
  void TearDownPboSlot(int slot);

  // The conservative display revoke (plan 814 §3.1): after a texture-stage GL_OUT_OF_MEMORY or a
  // storage verification that cannot witness the request, the texture's content is not
  // trustworthy and nothing about it is sampled as a frame. Clears the display size (HasTexture()
  // goes false), re-arms the deferred blank so the next Render() re-establishes the 1x1 sim
  // layer first, and never touches the CPU mirror — the save source outlives the display
  // failure by design.
  UploadResult ConservativeRevoke(UploadResult::Stage stage, int gl_error, int req_w, int req_h);

  // Strip staging slots for async XYZ upload — TWO slots of ~2 MiB each (kXyzStagingSlotTargetBytes),
  // ping-ponged per strip: strip k writes slot k&1, whose fence (from strip k-2) is waited before
  // the reuse. The full-size double-PBO pair this replaced stored 2 x 192 MiB at 8192x4096.
  // GLsync stored as void* to avoid including GL headers in this header; cast to GLsync in the .cpp.
  std::array<unsigned int, 2> pbo_ = { 0, 0 };
  std::array<void*, 2> pbo_fence_ = { nullptr, nullptr };
  std::array<size_t, 2> pbo_byte_count_ = { 0, 0 };

  // Background image texture (no CPU-side copy — loaded from file path)
  unsigned int bg_texture_ = 0;
  int bg_width_ = 0;
  int bg_height_ = 0;
  float bg_aspect_ = 1.0f;
};

// The inverse/clip/near-far GLSL functions used verbatim by preview and scalar-map programs.
// Callers declare the existing projection uniforms and PI before inserting this source.
const char* PreviewProjectionGlsl();

// Build view-to-world 3x3 rotation matrix from camera orientation (degrees).
// OpenGL column-major layout: out[col*3 + row].
// Synced with shader u_view_matrix usage (preview_renderer.cpp).
void BuildViewMatrix(float elevation_deg, float azimuth_deg, float roll_deg, float out[9]);

// Project a unit world-space direction to screen pixel coordinates matching the
// fragment shader's coordinate system: origin at viewport center, x right, y up,
// units = pixels (i.e. `pos = v_ndc * resolution * 0.5`). Returns sentinel
// {-9999.f, -9999.f} if the direction has no lens-domain coordinate or is outside the
// viewport. Segment drawing may opt out of rectangular clipping so a segment crossing the
// viewport edge can be clipped as a segment rather than dropped with its outside endpoint.
// Per-lens CPU forward math is shared with the inverse-mirror test entry.
std::array<float, 2> ProjectWorldDirToScreen(const ViewProjection& vp, const float world_dir[3], int vp_w, int vp_h,
                                             bool clip_viewport = true);

// Preview drag sensitivity: how many degrees of azimuth/elevation one pixel of
// mouse motion should produce, so that content at the center of the frame moves
// a CONSTANT number of screen pixels per dragged pixel, for any lens/FOV/viewport.
// That constant is kDragSensitivity, calibrated with the implementation; the
// invariant this function exists for is that the ratio does not depend on FOV or
// viewport size, not the particular value it holds.
//
// This is the analytic inverse of the forward projections' angular resolution at
// theta=0, times kDragSensitivity — see the derivation table in the definition
// (preview_renderer.cpp).
// Returns 0 for a degenerate viewport (vp_w <= 0 || vp_h <= 0), and the historical
// constant 0.3 deg/px for a lens type that has no drag interaction (full-sky).
// Isotropic by construction: azimuth and elevation share one scalar, because the
// radial projection laws are rotationally symmetric about the optical axis.
float ComputeDragGainDegPerPixel(int lens_type, float fov_deg, int vp_w, int vp_h);

// The CPU half of the background overlay's contain fit, with the user's pan/zoom folded in.
// The fragment shader's `bg_uv = v_ndc * u_bg_uv_scale + u_bg_uv_offset` line is unchanged and
// does not know pan/zoom exists; everything the user dials in arrives through these four numbers.
//
// bg_aspect is width/height of the loaded image; vp_w/vp_h are framebuffer pixels. `zoom` divides
// the scale (a larger zoom samples a smaller UV span, i.e. the photo grows on screen) and `pan`
// is added straight onto the UV offset, so one unit of pan is one full texture width/height at
// any zoom. scale_y is negative: stbi loads top-down while the GL texture origin is bottom-left.
//
// zoom == 1 && pan == 0 reproduces the historical hard-coded centered fit bit for bit, which is
// what makes an .lmc written before these fields existed render identically with no compat branch.
struct BgUvTransform {
  float scale_x;
  float scale_y;
  float offset_x;
  float offset_y;
};
BgUvTransform ComputeBgUvTransform(int vp_w, int vp_h, float bg_aspect, float pan_x, float pan_y, float zoom);

// --- Background eyedropper: screen point -> photo pixel -> colour ---------------------------
// Declared here, beside ComputeBgUvTransform and for the same reason: these are the CPU half of
// the same mapping, and a unit test must be able to hold them without a GL context.

struct NdcPoint {
  float x;
  float y;
};

// A screen-space displacement in ImGui LOGICAL POINTS, expressed in NDC units. dpi_scale_* is what
// reconciles the two (vp_w/vp_h are framebuffer pixels), and the Y sign flip is here because screen
// Y grows downward while NDC Y grows upward. Returns {0,0} on a degenerate viewport.
NdcPoint ScreenDeltaToNdcDelta(float dx_pt, float dy_pt, float dpi_scale_x, float dpi_scale_y, int vp_w, int vp_h);

// A screen point given RELATIVE TO THE VIEWPORT'S TOP-LEFT corner, in logical points, as NDC.
// Same relation as above with the corner's own NDC (-1, +1) added: one owner, two call shapes.
NdcPoint ScreenPosToNdc(float x_pt, float y_pt, float dpi_scale_x, float dpi_scale_y, int vp_w, int vp_h);

// Column/row into the background image's CPU copy — row 0 is the TOP row, matching stbi's native
// order and therefore the order the bytes were uploaded in.
struct BgPixelIndex {
  int col;
  int row;
};

// uv in [0,1]^2 -> {col, row}; anything outside that square is the letterbox and yields nullopt.
// No Y flip of its own: ComputeBgUvTransform's negative scale_y is the single owner of the flip,
// and a second one here would silently mirror the sample against what the user sees.
std::optional<BgPixelIndex> BgUvToPixelIndex(float u, float v, int img_w, int img_h);

// Everything the mapping needs about the current frame, in one named carrier rather than ten
// positional scalars — the same set the shader's background stage is fed from.
struct BgSampleGeometry {
  float dpi_scale_x = 1.0f;
  float dpi_scale_y = 1.0f;
  int vp_w = 0;
  int vp_h = 0;
  float bg_aspect = 1.0f;
  float pan_x = 0.0f;
  float pan_y = 0.0f;
  float zoom = 1.0f;
  int img_w = 0;
  int img_h = 0;
};

// The eyedropper sample, end to end: a cursor position over the preview -> the sRGB triple of the
// photo pixel under it, in the [0,1] convention RenderConfig::background stores. nullopt when the
// point falls on the letterbox, or when there is no CPU copy to read.
//
// No colour-space conversion happens or should happen here: the shader composites the photo AFTER
// clampAndGamma, i.e. in the same sRGB encoding these bytes carry, and `background` is stored in
// that encoding too (app_panels.cpp converts to linear only when filling PreviewParams). Byte/255
// is therefore the exact answer, not an approximation of one.
//
// `pixels` is the RGB, row-major, top-down buffer GuiState::bg_pixels holds; img_w/img_h in `geom`
// must be the size it was filled at.
std::optional<std::array<float, 3>> SampleBgColorAtScreenPos(float x_pt, float y_pt, const BgSampleGeometry& geom,
                                                             const std::vector<unsigned char>& pixels);

// How the on-screen hint spells the key that arms the background pan/zoom gestures. The key
// itself is io.KeyAlt on every platform; only its printed name differs, because that is what is
// engraved on the keyboard the reader is looking at.
//
// Cmd on macOS was the obvious-looking alternative and does not work: ImGui, with
// ConfigMacOSXBehaviors (on by default under __APPLE__), rewrites Super+LeftClick into a RIGHT
// click at the event-queue level — "Super+Left Click aliased into Right Click", ImGui::
// AddMouseButtonEvent in imgui.cpp. The left-button drag the canvas handler waits for therefore
// never arrives, and no amount of correct code downstream can see it. Option/Alt has no such
// aliasing and is the pan modifier most image tools already use, so there is no platform split in
// behaviour left to arbitrate — only in wording.
#if defined(__APPLE__)
inline constexpr const char* kBgModifierName = "Option";
#else
inline constexpr const char* kBgModifierName = "Alt";
#endif

// Build a ViewProjection from the renderer sub-state of GuiState.
// roll is wrapped through EffectiveRollForLens so that lens types that ignore
// roll (e.g. dual-fisheye) always see 0° — mirrors app_panels.cpp:742-747. front is wrapped
// through EffectiveFrontForLens for the same reason: a lens the clip does not apply to must never
// see the stored choice, which is kept only as the memory for switching back.
inline ViewProjection BuildPreviewViewProjFromRenderer(const RenderConfig& rc) {
  ViewProjection vp;
  vp.lens_type = rc.lens_type;
  vp.fov = rc.fov;
  vp.elevation = rc.elevation;
  vp.azimuth = rc.azimuth;
  vp.roll = EffectiveRollForLens(rc.lens_type, rc.roll);
  vp.visible = rc.visible;
  vp.front = EffectiveFrontForLens(rc.lens_type, rc.front);
  vp.globe_back_fade = rc.globe_back_fade;
  return vp;
}

}  // namespace lumice::gui

#endif  // LUMICE_GUI_PREVIEW_RENDERER_HPP
