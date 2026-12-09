#ifndef LUMICE_GUI_CONSTANTS_HPP
#define LUMICE_GUI_CONSTANTS_HPP

#include <cstddef>

#include "include/lumice_engine.h"  // LUMICE_MAX_ANNOTATION_CIRCLES (kMaxAnnotationCircles invariant below)
#include "include/lumice_render.h"  // LUMICE_MAX_ANNOTATION_CIRCLES (kMaxAnnotationCircles invariant below)
#include "presenter/scene_constants.hpp"

namespace lumice::gui {
static_assert(kDocumentMarkerZenith == LUMICE_ANNOTATION_MARKER_ZENITH &&
                  kDocumentMarkerNadir == LUMICE_ANNOTATION_MARKER_NADIR &&
                  kDocumentMarkerSun == LUMICE_ANNOTATION_MARKER_SUN &&
                  kDocumentMarkerSubsun == LUMICE_ANNOTATION_MARKER_SUBSUN &&
                  kDocumentMarkerAnthelion == LUMICE_ANNOTATION_MARKER_ANTHELION &&
                  kDocumentMarkerAntisolar == LUMICE_ANNOTATION_MARKER_ANTISOLAR &&
                  kDocumentMarkerCount == LUMICE_ANNOTATION_MARKER_COUNT,
              "Document marker ordering must match the annotation capability");
static_assert(kMaxAnnotationCircles <= LUMICE_MAX_ANNOTATION_CIRCLES);


// Layout constants — every pixel value in this file is a 1x DESIGN-BASIS quantity (96 dpi, the
// scale the visual references are shot at), not a screen quantity. A screen-layout constant is
// read at its point of use through UiPx()/UiPxI() (theme.hpp), the single outlet that applies the
// UI scale; the four window-size constants below are the one exception — they are consumed by
// PlanWindowSizeForScale (window_sizing.hpp) with the scale as an explicit parameter, because
// they are needed before the outlet is initialised. kWindowDecorationMargin is the OS's own
// quantity and is not scaled at all. Constants that are not screen pixels (times, counts,
// angles, alphas, FBO resolutions) say so where they are declared and never go through UiPx.
//
// Initial window size. Height is bound to the right-panel content footprint:
// when adding new control groups / expanding existing groups, re-evaluate this
// constant to avoid spawning a scrollbar on fresh install. On constrained
// displays (e.g. 1080p + large Dock, Windows 125% scaling), main.cpp clamps
// the actual creation size through PlanWindowSizeForScale(), using the monitor workarea and an
// estimated frame until GLFW can report the live decorations.
constexpr int kInitWindowWidth = 1600;
constexpr int kInitWindowHeight = 980;
constexpr int kMinWindowWidth = 1024;
constexpr int kMinWindowHeight = 640;
// Conservative startup estimate for OS window decorations (title bar + borders), used only before
// a GLFW window exists. Live geometry uses glfwGetWindowFrameSize instead. The monitor workarea
// already excludes menubar/Dock/taskbar; 50 px covers the typical 28-32 px decoration with buffer.
constexpr int kWindowDecorationMargin = 50;
// Chrome geometry, 1x: read through UiPx() at every use (app_panels.cpp, app.cpp).
constexpr float kLeftPanelWidth = 400.0f;
// Wide enough that the View group's Look At row can end on the label column's left edge — the
// line every control row above it ends on — while its combo still fits the longest menu entry
// unclipped. The row's Lock checkbox only budgets its square (its label lives in the label
// column), which claws back ItemInnerSpacing + the "Lock" text width (~32 logical px at 1x)
// against the combo; measured against the widest the anti-clipping floor has run under this
// geometry, 300 clears it by single-digit logical px at the tightest state (1.5x with the
// scrollbar shown) — green but tight, and the slack scales with the font, so a font metric
// change or a longer menu entry can flip it. The arbiter is
// look_at_controls_share_one_unclipped_row, not this comment: if that test goes red on its
// right-edge assertion, the floor has started to bind and this width is the knob the red
// points at.
constexpr float kRightPanelWidth = 300.0f;
constexpr float kTopBarHeight = 40.0f;
constexpr float kStatusBarHeight = 28.0f;
// Display brightness baseline, mirroring lumice::kNormScale (core/color_util.hpp). The GUI needs
// it because absolute exposure mode is computed client-side (mono_exposure_scale.hpp) rather than
// read back from the server, and reproducing RenderConsumer::ExposureScale's absolute branch
// requires the same constant it uses.
//
// A mirrored constant is a drift risk, so it is not left to a comment: the
// composition_correctness_test case ExposureScaleMirrorsCore asserts this equals the core value,
// which turns "remember to change both" into a red test rather than a hope.
//
// It used to have a neighbour, kEvAutoDownsampleFactor, mirroring the mono auto-EV's box-sum
// factor for the same no-core-includes reason (src/gui/ may not include core/ — see AGENTS.md).
// That one is gone: the GUI no longer computes an anchor, it reads the server's, and a
// downsample factor is now an implementation detail of the anchor plane that no consumer needs
// to know. One fewer mirrored constant is the point rather than a side effect — see
// core/ev_anchor.hpp for the core-side half of the same removal.
constexpr float kNormScale = 0.08f;

// Live-edit timing constants
// Invariant: kCommitIntervalMs >= kPollIntervalMs (commit should not be faster than poll)
constexpr int kCommitIntervalMs =
    70;  // Min interval between auto-commits (T_commit, ms).
         // 70ms gives Windows enough headroom: first_upload avg ~48ms + poll ~20ms needs >60ms window.
constexpr int kPollIntervalMs = 20;  // Server poll interval (T_poll, ms). Shorter than VSync frame (16.67ms at 60fps)
                                     // to ensure each frame has fresh data available via LoadSnapshot().
// Slow heartbeat used once the poller believes the run has reached its terminal state and has
// self-paused (ServerPoller::State::kIdleHeartbeat). Invariant I3's second clause — "idle may
// throttle to a slow heartbeat, but must never fall so silent it cannot self-heal"
// (doc/gui/gui-preview-lifecycle-architecture.md §9) — is what this exists for: without it, the one
// poll that observes the terminal edge is the ONLY chance to get the terminal truth on screen,
// which turns a level-triggered reconciler back into an edge-triggered one.
// Invariant: kIdleHeartbeatIntervalMs > kPollIntervalMs (a heartbeat that is not a throttle down
// from the running cadence is not a heartbeat). The specific value is a pure UX/cost tradeoff with
// no correctness content — I3 demands "not silent", not any particular rate.
constexpr int kIdleHeartbeatIntervalMs = 500;
static_assert(kIdleHeartbeatIntervalMs > kPollIntervalMs,
              "the idle heartbeat must be a throttled-DOWN cadence relative to the running poll");
// Crystal edit-modal preview animation tick (ms between successive sample_seed advances while a
// shape distribution is active). ~3.3 Hz sits in the 2-4 Hz visual-comfort band (faster reads as
// noise); it is a pure UX cadence choice, not a correctness constraint.
constexpr int kCrystalPreviewAnimIntervalMs = 300;
constexpr int kTargetFrameTimeMs = 16;  // Fallback frame time limit (ms). Prevents busy-wait when VSync fails
                                        // (known issue on Windows+NVIDIA, GLFW #1559/#2049).
// Calibration window for quality gate threshold calculation (ms).
// Decoupled from kCommitIntervalMs so that changing commit timing doesn't
// accidentally tighten/loosen the quality gate.
constexpr int kCalibrationWindowMs = 50;

// Timeout for quality gate fallback (ms). If the quality gate continuously rejects uploads
// for this duration, force-upload the current buffer (may be empty → black screen).
// This handles edge cases where sim_ray_num grows very slowly (e.g. very few simulation threads).
// The main stale-texture fix is MarkStructHardDirty (anchor reset + display epoch floor) + the
// SyncFromPoller epoch-keyed upload gate; this timeout is defense-in-depth.
// Rationale: normal first upload takes 100-200ms; 500ms is 2.5-5x margin.
constexpr int kQualityGateTimeoutMs = 500;

// Floor for the adaptive quality gate threshold (min sim_ray_num for texture upload).
// After calibration, the actual threshold may be higher (adapted to platform throughput).
// This floor ensures Windows (lower throughput) never drops below a safe minimum.
constexpr unsigned long long kMinRaysFloor = 5000;

// SliderWithInput / control alignment layout constants
constexpr float kLabelColWidth = 70.0f;
constexpr float kInputWidth = 60.0f;

// How many characters of a filter's raypath body the entry card's summary keeps before it cuts to
// "...". A named constant rather than a literal at each of its two sites, so that the number and
// the reasoning about the card column it was measured against (FilterSummary in panels.cpp) can be
// found from either end — the previous literal could only be reached by grepping the function name.
constexpr size_t kFilterSummaryBodyChars = 16;

// Reference drag track length, in pixels: the horizontal distance a DragFloat traverses to
// cross its whole domain. It is the width SliderWithInput's slider half gets, so a merged
// single control keeps the same "how far do I have to drag" feel rather than inheriting
// ImGui's default (range/100, i.e. 100 px for the full domain — more than twice as twitchy).
// Consumed by DragFloatField (panels.cpp), which derives v_speed = (max - min) / this. In
// logarithmic mode ImGui divides the delta by the domain size itself, so the same formula
// lands the same 230 px full-domain traversal there.
constexpr float kDragTrackReferenceWidth = 230.0f;

// Card thumbnail: the FBO render resolution ONLY (thumbnail_cache.cpp). The on-screen size is a
// font-derived quantity computed where the card is drawn (panels.cpp, row_h * 4 - spacing), so it
// follows the UI scale on its own; this number is a texture size and does not go through UiPx.
constexpr int kThumbnailSize = 96;
constexpr int kMaxThumbnailUpdatesPerFrame = 2;

// Vertical gap between stacked hover-action buttons (Delete on top, Duplicate below). No reader
// in the tree today (the buttons went to the card's rail); kept as the documented value, and a
// reader that returns takes it through UiPx.
constexpr float kHoverBtnGap = 4.0f;

// Border thickness applied to the entry card while its edit modal is open.
// Default ImGui ChildBorderSize is 1.0f; 2.0f provides a clearly visible
// distinction without over-thickening. Consumed by RenderEntryCard via
// PushStyleVar(ImGuiStyleVar_ChildBorderSize).
constexpr float kActiveCardBorder = 2.0f;

// Border strength of a card that shares its (crystal, filter) pair with the one whose edit modal
// is open. The accent at this alpha is theme.cpp's established "about to be acted on" marker.
constexpr float kCoSharedBorderAlpha = 0.55f;

// Border strength of the card the pointer is over. Deliberately the WEAKEST of the three card
// border states: the other two say something about the open edit modal, this one only says the
// pointer is here, and a hover that competed with them would make the informative pair harder to
// distinguish from each other. Consumed by RenderEntryCard.
constexpr float kCardHoverBorderAlpha = 0.30f;

// View-local duration of creation feedback; no timestamp belongs to the document.
constexpr float kCreationPulseSeconds = 1.0f;

// Outline drawn over the entry card's "Link to" rail slot when that card shares its
// (crystal, filter) pair with another. An outline rather than a different glyph: what the button
// DOES is constant, and sharing is a separate fact drawn on top of it.
constexpr float kSharedOutlineThickness = 1.5f;

// Line drawn in the gap between two entry cards to show where a dragged card will land. Heavier
// than the sharing outline: it is the only thing on screen answering "where does this go", and it
// sits in a gap a few pixels tall rather than on top of a control. Consumed by RenderEntryCard.
constexpr float kDropIndicatorThickness = 2.5f;

// Opacity of an excluded entry card's thumbnail area — the rendered image, the placeholder that
// stands in for it, and the frame around both. One constant rather than a per-branch literal so
// "excluded" is one visual statement instead of two that can drift apart.
constexpr float kExcludedThumbAlpha = 70.0f / 255.0f;

// Default camera zoom for the crystal renderer. Lower value → crystal fills
// more of the canvas (screen coverage ≈ 1/zoom). Must stay in sync between
// the thumbnail cache and the edit-modal preview so the crystal does not
// visually jump when opening the modal.
constexpr float kDefaultCrystalZoom = 1.4f;

// Camera elevation (downward pitch) for the modal/thumbnail crystal preview,
// in degrees. The camera sits at world (0, -dist, dist·tan(kCameraTiltDeg))
// looking at the origin, with world +z up. Implemented as a fixed rotation
// V_rot = Rx(+kCameraTiltDeg) inside CrystalRenderer::BuildViewRotation —
// the additional -90° remap from world (+z up) to OpenGL eye-space (+y up)
// is provided implicitly by the Y-Z swap in BuildCrystalMeshData, so V_rot
// only needs to add the camera elevation. The +sign on the Rx angle tilts
// world +z (mesh +y, the crystal's c-axis) TOWARD the camera so the top
// face is visible — matching the "elevated camera looking down" intent
// (kPlate shows face 1, not face 2). Mouse-drag rotates the crystal in
// world coordinates while the camera position stays put.
constexpr float kCameraTiltDeg = 15.0f;

// The roll drag's dead zone, in logical points around the actual render viewport's centre: inside
// it the cursor's direction around the centre is not measured, so a press near the centre never
// spins the view and crossing the centre can never read as a ~180 degree jump. A feel value
// chosen at 16 pt (one UI scale unit)
// and read through UiPx(); there is deliberately no settings surface for it.
constexpr float kRollDragDeadZonePt = 16.0f;

// The display-mode segmented control in the preview's top-right corner (RenderPreviewPanel).
// Geometry in logical points, read through UiPx(); the two alphas are opacities and are not.
// Idle is low but never zero: the control is meant to be found without hunting for it, and it
// stays clickable at any alpha because ImGuiStyleVar_Alpha changes what is drawn, not what is hit.
// Feel values chosen on screenshots, not measured against anything.
constexpr float kDisplayModeControlMarginPt = 6.0f;
constexpr float kDisplayModeControlPadXPt = 8.0f;
constexpr float kDisplayModeControlPadYPt = 3.0f;
constexpr float kDisplayModeControlIdleAlpha = 0.45f;
constexpr float kDisplayModeControlHoverAlpha = 1.0f;


}  // namespace lumice::gui

#endif  // LUMICE_GUI_CONSTANTS_HPP
