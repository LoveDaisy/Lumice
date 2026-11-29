#ifndef LUMICE_GUI_ANALYZE_SURVEY_HPP
#define LUMICE_GUI_ANALYZE_SURVEY_HPP

// The Analyze workspace's background query mechanism (742.3, plan R6; the map face added by
// 742.5): the one mechanism that turns a selected class — and now a chosen view — into an
// engine-typed result without the GUI thread ever computing. The machinery is a single worker
// thread that owns the frozen scene binding and runs at most one query at a time, whichever face
// it belongs to; the GUI side keeps the intent (R6's request id: the analysis generation the
// selection names, and a monotonic serial within it) and drains finished outcomes through an
// adoption gate so a late A never lands under B.
//
// Ownership, stated once. The worker thread owns the LUMICE_Scene and the LUMICE_PathWorkspace —
// SetScene / ReleaseScene / destruction all run on it, so a query never overlaps the destruction
// of what it reads. Finished results travel to the GUI in one mailbox slot per face and, once
// adopted, live in GuiState (survey.adopted_result / map.adopted_result): the GUI thread is then
// the only holder, so destruction (a ResetFrontendState branch, or a newer adoption) can never
// overlap a typed read — they are on the same thread by construction. The mailbox overwrite and
// the gate together bound retention at "the current intent's outcome per face + at most one
// in-flight per face": a worker can only run a query that was the current intent of its face
// when issued, so any outcome that fails the gate is a superseded zombie, and the newest
// finished slot can only ever be overwritten by an outcome that also fails the gate.

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "include/lumice_base.h"
#include "include/lumice_raypath.h"

namespace lumice::gui {

struct SceneDeleter;  // gui/file_io.hpp (ScenePtr) — forward-declared to keep this header off
                      // file_io's include chain; call sites already have it complete.

// A finished survey as a GUI-owned read-only handle. The deleter is type-erased by shared_ptr,
// so GuiState can hold the member without including anything beyond the forward declaration.
struct SurveyDeleter {
  void operator()(LUMICE_PathSurvey* survey) const { LUMICE_PathSurveyDestroy(survey); }
};
using SurveyHandle = std::shared_ptr<const LUMICE_PathSurvey>;

// The map face's handle, the same shape (742.5): a finished LUMICE_PathMap as a GUI-owned
// read-only handle living in GuiState once adopted — the GUI thread the only holder, so a typed
// read never races a destroy.
struct MapDeleter {
  void operator()(LUMICE_PathMap* map) const { LUMICE_PathMapDestroy(map); }
};
using MapHandle = std::shared_ptr<const LUMICE_PathMap>;

// The point face's handle (742.6): a finished LUMICE_SinglePathResult — the engine's typed point
// document (components, samples, factors, sun grid, or the rank-0 point mass) — as a GUI-owned
// read-only handle under the same one-holder rule.
struct PointDeleter {
  void operator()(LUMICE_SinglePathResult* result) const { LUMICE_SinglePathResultDestroy(result); }
};
using PointHandle = std::shared_ptr<const LUMICE_SinglePathResult>;

// The ray face's handle (742.6): a finished LUMICE_RepresentativeRay. Both arms live behind one
// handle — a refusal is a produced-answer-shaped result whose Info spells `produced` 0 and the
// named reason — so the session holds one handle either way and the display maps the vocabulary.
struct RepresentativeRayDeleter {
  void operator()(LUMICE_RepresentativeRay* ray) const { LUMICE_RepresentativeRayDestroy(ray); }
};
using RepresentativeRayHandle = std::shared_ptr<const LUMICE_RepresentativeRay>;

// R6's request id: the analysis generation the selected row belongs to (the payload's
// snapshot_generation — a server counter that only grows, so generations never repeat) and a
// serial the executor assigns monotonically as intents are issued. Equality is the whole gate.
struct SurveyQueryId {
  unsigned long long generation = 0;
  unsigned long long serial = 0;
  bool operator==(const SurveyQueryId& other) const { return generation == other.generation && serial == other.serial; }
  bool operator!=(const SurveyQueryId& other) const { return !(*this == other); }
};

// What an outstanding intent was issued FOR: the selection key the pump compares level-triggered
// (a selection that changes shape or symmetry is a new intent, not a re-read of the old one).
// Derived, like SelectedClassIdentity under it — never a second stored selection (R10).
struct SurveySelectionKey {
  unsigned long long generation = 0;
  int crystal_id = 0;
  std::vector<int> faces;
  std::vector<int> layer_face_counts;
  int symmetry_bits_plus_one = 0;
  bool operator==(const SurveySelectionKey& other) const {
    return generation == other.generation && crystal_id == other.crystal_id && faces == other.faces &&
           layer_face_counts == other.layer_face_counts && symmetry_bits_plus_one == other.symmetry_bits_plus_one;
  }
  bool operator!=(const SurveySelectionKey& other) const { return !(*this == other); }
};

// The survey query's session state — a member of RaypathAnalysisSession, so it follows the
// analysis tool's per-reason resets for free (ResetFrontendState keeps it across Revert, clears
// it on every document switch; DoNew replaces the whole GuiState). Every field here is session
// tier: it is the tool's own bookkeeping about one background query, never document state.
struct SurveyQuerySession {
  // An intent is outstanding: a query was issued and neither cancelled nor answered yet. False
  // before the first selection and after the cancel button (R6: 意图失效) or the selection
  // clearing — the pump owns all three transitions.
  bool intent_valid = false;
  SurveyQueryId intent_id;  // meaningful only while intent_valid
  // The frame-clock second (ImGui::GetTime) at which the standing intent was ISSUED — the wait
  // displays' elapsed-time epoch. Written by the pump on the same
  // line intent_valid is set, overwritten on every re-issue, so a rekey restarts the wait clock
  // the way the user's wait restarts with the new intent. Meaningful only while intent_valid;
  // cleared with the session by the per-reason resets like every field here.
  double intent_start_s = 0.0;
  // The selection the intent was issued for; the pump compares it against the live selection.
  SurveySelectionKey key;
  // The cancel button's latch: the intent was withdrawn on purpose, and the pump must not
  // re-issue while the same selection stands (otherwise the button could not mean "cancel").
  // Cleared with the intent — a selection change starts fresh.
  bool cancelled_for_key = false;
  // The adopted outcome for intent_id. Exactly one of the two is set once the gate has passed a
  // finished query: `adopted_result` for a completed survey, `adopted_error` for the engine's
  // named refusal ("<reason>: <detail>" — multi_layer_unsupported et al., which IS the answer
  // for a multi-layer selection, R5). Both empty = still waiting.
  SurveyHandle adopted_result;
  std::string adopted_error;
};

// The overview region's display state, derived each frame (pure, unit-tested without a frame).
// kCancelled exists so the cancel button's effect is visible (R7): "cancelled" is not "waiting"
// and not "no selection".
enum class SurveyOverviewState { kNoSelection, kWaiting, kCompleted, kRefused, kCancelled };
SurveyOverviewState SurveyOverviewStateFor(const SurveyQuerySession& survey);

// The two query faces the executor ran through 742.5, and the two 742.6 added. ONE worker runs at
// most one query of EITHER face (the workspace contract: queries on one workspace never overlap),
// but each face keeps its own pending slot and its own finished slot: an issue supersedes only its
// OWN face — a newer map view replaces an older map query and never cancels a standing survey (and
// vice versa; a cross-face cancel would starve the other face's valid intent, whose pump re-issues
// only on a key change). Cross-face the queries simply queue on the worker, survey slot first.
//
// The 742.6 faces, same split: kPoint is the sky-point query (a new sky point supersedes the
// older point query, never the standing survey/map), and kRay is the representative-ray query for
// the CURRENT point sample — a slider or playback step supersedes only the ray face, which is
// what keeps playback from churning the point query. A ray query costs microseconds (742.2
// measured 1.9–2.2 µs through the workspace) and carries no cancel in the engine (one synchronous
// single-shot evaluation, no deadline polling), so its supersession is queue replacement: the
// worker finishes the running one within a frame and the adoption gate drops the loser.
enum class QueryFace { kSurvey, kMap, kPoint, kRay };

// The point face's budget/deadline, one spelling for the request body and the executor's query
// options (742.6's M0 ruling, measured on the corpus at HEAD b7f0aea51: the point document
// converges within ~1–2 s — C01 is byte-identical at a 1 s and a 15 s budget — while larger
// budgets only polish past convergence, 13.2 s at the engine's 15 s default). 2 s buys the
// converged document with headroom and keeps the honest deadline-exceeded partial for genuinely
// heavier classes.
inline constexpr int kPointQueryBudgetMs = 2000;

// A full-sky data intent. Observation camera fields never enter this identity.
struct MapIntentKey {
  SurveySelectionKey selection;
  double wavelength_nm = 0.0;  // 0 = the engine's reference resolution
  // The map's own member selection: the true P/B/D bits the user currently has ticked (unlike
  // the selection key's binary survey identity, every distinct combination is its own intent —
  // a partial-to-partial change must retire the old map, not reuse it under the same labels).
  uint8_t symmetry_bits = 7;
  bool operator==(const MapIntentKey& other) const {
    return selection == other.selection && wavelength_nm == other.wavelength_nm && symmetry_bits == other.symmetry_bits;
  }
  bool operator!=(const MapIntentKey& other) const { return !(*this == other); }
};

struct MapQuerySession {
  // An intent is outstanding: a map query was issued and neither cancelled nor answered yet.
  bool intent_valid = false;
  SurveyQueryId intent_id;  // meaningful only while intent_valid
  // The wait displays' elapsed-time epoch — the survey session's own field, same rules (the
  // pump stamps every new data intent and explicit Retry).
  double intent_start_s = 0.0;
  // The full-sky request identity, independent of the observation camera.
  MapIntentKey key;
  // Cancel/Revert latch: observation does not clear it; an explicit quality action or a real
  // data identity change does.
  bool cancelled_for_key = false;
  // The newest gate-passed outcome: a completed map, or the engine's named refusal. Kept across
  // an explicit Retry (the display labels the older answer); dropped with
  // the whole session on a selection change. adopted_id says which intent it answers.
  MapHandle adopted_result;
  std::string adopted_error;
  SurveyQueryId adopted_id;
  SurveyQueryId answered_id;  // includes refused outcomes; an error must end waiting too
};

// The map region's four visible states — the survey vocabulary, over the map session (R7: the
// same honest separation of waiting / cancelled / refused / answered).
enum class MapQueryState { kNoSelection, kWaiting, kCompleted, kRefused, kCancelled };
MapQueryState MapQueryStateFor(const MapQuerySession& map);

// An explicit Retry is waiting while the previous finite map remains on show.
bool MapSupersededFor(const MapQuerySession& map);

// Partial coverage is independent of query lifecycle; the raster and footer share this rule.
bool MapInfoIsPartial(const LUMICE_PathMapInfo& info);

// ---- The point face's session (742.6) --------------------------------------------------------------

// What an outstanding point intent was issued for: the selection key (the ONE identity chain —
// the point query binds the selected row's literal face sequence, R1) plus the sky-point intent's
// travel direction and the reference wavelength. The engine target labels are derived from
// `target_dir` by the request builder (the map coordinate input's own named conversion), so the
// key holds the intent verbatim. Equality is exact and bitwise: a moved point, a re-selection or
// a wavelength change is a new intent.
struct PointIntentKey {
  SurveySelectionKey selection;
  float target_dir[3] = { 0.0f, 0.0f, 0.0f };
  double wavelength_nm = 0.0;  // 0 = the engine's reference resolution (the map's shared knob)
  bool operator==(const PointIntentKey& other) const {
    return selection == other.selection && target_dir[0] == other.target_dir[0] &&
           target_dir[1] == other.target_dir[1] && target_dir[2] == other.target_dir[2] &&
           wavelength_nm == other.wavelength_nm;
  }
  bool operator!=(const PointIntentKey& other) const { return !(*this == other); }
};

struct PointQuerySession {
  // An intent is outstanding: a point query was issued and neither cancelled nor answered yet.
  bool intent_valid = false;
  SurveyQueryId intent_id;  // meaningful only while intent_valid
  // The wait displays' elapsed-time epoch — the survey session's own field, same rules. The
  // pump's single issue branch covers both a first intent and a supersession (a moved sky
  // point), so the write there restarts the wait clock with the key it belongs to.
  double intent_start_s = 0.0;
  // The key the intent was issued for; the pump compares it against the live selection + point.
  PointIntentKey key;
  // The point block's cancel latch (the survey's own shape): the intent was withdrawn on
  // purpose, and the pump must not re-issue while the same key stands. Cleared with the intent.
  bool cancelled_for_key = false;
  // The newest gate-passed outcome: a completed point document (either arm — the rank-0 mass is
  // a completed OUTCOME inside the handle, not an error), or the engine's named refusal text.
  // DROPPED when the key changes (a newer sky point's answer must not linger under the new
  // target — AC5's display-side elimination; unlike the map there is no "older picture anchored
  // on the sky" claim a point result could honestly make), and with the whole session on a
  // selection change.
  PointHandle adopted_result;
  std::string adopted_error;
};

// The point block's five visible states — the survey vocabulary, over the point session. kNoIntent
// covers both "no selection" and "no sky point yet" (the block says which); kCompleted covers both
// outcome arms of a completed document.
enum class PointQueryState { kNoIntent, kWaiting, kCompleted, kRefused, kCancelled };
PointQueryState PointQueryStateFor(const PointQuerySession& point);

// ---- The wait displays' elapsed time ---------------------------------------------------------------

// The executor's live poll read, taken by the render sites that draw a wait text: which face
// is actually computing and the engine's last-known {stage, ticks} for it (the cancel token's
// poll ledger, v4.61's snapshot face). Pure data — the stage→text mapping lives with the
// wait-line functions below, the one presentation spelling. `face` is meaningful only while
// `in_flight`; otherwise the struct is the idle shape (NONE / 0) the wait lines render
// unchanged from.
struct InflightPoll {
  bool in_flight = false;
  QueryFace face = QueryFace::kSurvey;
  LUMICE_PathPollStage stage = LUMICE_PATH_POLL_STAGE_NONE;
  int64_t ticks = 0;
};

// The ONE stage→text spelling the wait lines share (a56 — four functions drawing one grammar
// must not drift): the engine's curated enum in the wait line's own words. NONE contributes
// no text (the caller's clause helper skips it); a value this binary does not know (a newer
// engine) falls back to the generic "computing" — the display never guesses at vocabulary it
// cannot see. Exposed for the unit layer's byte holds.
std::string PollStageText(LUMICE_PathPollStage stage);

// The ONE elapsed-time suffix formatter the wait displays share (a56 — three faces drawing one
// wait grammar must not drift into three spellings): " (3.2 s)", one decimal place because the
// map face's typical wait is sub-second and an integer spelling would sit at " (0 s)" for the
// whole wait (plan §2's default assumption, review-ratified). A negative elapsed (a caller's
// clock skew) clamps to zero — the suffix always shows a wait that has begun, never a debt.
std::string FormatWaitElapsedSuffix(double elapsed_s);

// The overview's kWaiting line: the base sentence, the poll's stage clause when the SURVEY
// face itself is computing (a query that has polled at least once), then the elapsed suffix.
// `now_s` is the frame clock; the elapsed is `now_s - survey.intent_start_s`, so the line the
// user reads advances with every frame the wait stands (the pump stamps the epoch at the
// issue, and the cancel/answer ends the wait by leaving this state). Call with a session
// SurveyOverviewStateFor names kWaiting — the render site is the only caller. Pure, so the
// unit layer can hold the bytes. The default poll keeps the plain line (every existing
// caller's bytes).
std::string SurveyWaitLineFor(const SurveyQuerySession& survey, double now_s, const InflightPoll& poll = {});

// The map region's kWaiting line — the queue-is-the-truth branch's three texts plus the poll's
// stage clause and the elapsed suffix (the map's wait names WHY it waits: the selection's
// survey ahead of it on the one worker, or nothing ahead at the interaction tier).
// `survey_outstanding` is the caller's `SurveyExecutor::QueryOutstanding(QueryFace::kSurvey)`
// read and `user_moved` the map view's steer flag, taken as parameters so the function stays
// pure. The stage clause only applies when the MAP face itself is computing — while the survey
// ahead of it runs, another face's stage must not hang on this line (queueing keeps its own
// text). Same waiting-state precondition as SurveyWaitLineFor. Pure.
std::string MapWaitLineFor(const MapQuerySession& map, bool survey_outstanding, double now_s,
                           const InflightPoll& poll = {});

// The map's supersession note — the old picture annotation plus the poll's
// stage clause and the elapsed suffix (the Retry intent's own wait, same epoch
// semantics: a re-ask restarts it). Same precondition discipline, now with MapSupersededFor.
// Pure.
std::string MapSupersedingNoteFor(const MapQuerySession& map, double now_s, const InflightPoll& poll = {});

// The point block's kWaiting line (the fiber region and the details region draw the same
// sentence — one function, two consumers, so the duplication cannot drift). Plus the poll's
// stage clause and the elapsed suffix, same epoch semantics. Pure.
std::string PointWaitLineFor(const PointQuerySession& point, double now_s, const InflightPoll& poll = {});

// What the render sites that draw a wait text report back for the gui_test layer (AC4's
// channel): ImGui text items have no ID, so the test engine cannot address a wait line —
// instead each render site stores the string it drew THIS FRAME into its field here, and the
// Analyze workspace clears all of them at frame entry, so a field's content equals the text the
// user saw that frame (never a second truth the tests fabricated). In a bounded floating footer,
// the field carries the complete original clause: either visible or accessible verbatim in its
// truncation tooltip. The footer owns the write, not the former scrolling report. The status bar's segment
// lives beside them: it is drawn by the always-rendered status bar, so its field is fresh in
// every frame of either workspace. Session tier with the rest of RaypathAnalysisSession: the
// per-reason resets clear it with the sessions the texts describe. Fields stale only while the
// Analyze workspace is hidden (its render is the writer); the status bar field has no such
// window.
struct WaitFeedbackTexts {
  std::string survey_wait_line;           // analyze_workspace.cpp, the overview's kWaiting line
  std::string map_wait_line;              // analyze_map_view.cpp, the footer's kWaiting clause
  std::string map_superseding_note;       // analyze_map_view.cpp, the footer's Retry supersession clause
  std::string point_wait_line_fiber;      // analyze_point_view.cpp, the Pose footer's kWaiting clause
  std::string point_wait_line_details;    // analyze_point_view.cpp, the details' kWaiting
  std::string share_list_busy_dots;       // analysis_panel.cpp, the selected row's activity dots
  std::string status_bar_query_segment;   // app_panels.cpp, the status bar's active segment
  std::string entry_hint_line;            // analyze_workspace.cpp, the Selection header's hint slot
  std::string cone_center_drift_warning;  // analysis_panel.cpp, the drift band's fixed text
  // The staleness hints' fixed bars (the two floating windows, the unified derivation's new
  // faces): one field per LINE, not per window — the Raypath view can show two facts at once
  // (the list's staleness and, Point mode, the centre's drift), and each line's evidence stands
  // alone. map_stale_hint / point_stale_hint carry the stale text, map_drift_hint the drift row
  // (the wording is the band's own, shared through ConeCenterDriftWarningText(); the fields are
  // per-window — a field's single-writer contract follows the render site, not the wording).
  std::string map_stale_hint;    // analyze_map_view.cpp, the Raypath view's stale line
  std::string map_drift_hint;    // analyze_map_view.cpp, the Raypath view's drift row
  std::string point_stale_hint;  // analyze_point_view.cpp, the Pose & trace's stale line
  // The band's FULL item rect as submitted (GetItemRectMin/Max right after the draw), four
  // plain floats — this header keeps imgui off its include chain (the unit-test TUs compile it
  // without imgui's paths): min x, min y, max x, max y. The layout footprint every wrapped
  // line occupies whether or not the renderer emitted its vertices — a line clipped away
  // leaves the rect untouched, so this rect, not the drawn vertices, is the completeness
  // evidence (the vertices answer for the ink, the rect for the text). Zeroed with the other
  // fields at the workspace's frame entry.
  float cone_center_drift_warning_rect_min_x = 0.0f;
  float cone_center_drift_warning_rect_min_y = 0.0f;
  float cone_center_drift_warning_rect_max_x = 0.0f;
  float cone_center_drift_warning_rect_max_y = 0.0f;
  // The hint bars' full item rects, the band's shape one block per line (same four floats, same
  // completeness role: the ink answers for what was drawn, the rect for what the text occupies).
  float map_stale_hint_rect_min_x = 0.0f;
  float map_stale_hint_rect_min_y = 0.0f;
  float map_stale_hint_rect_max_x = 0.0f;
  float map_stale_hint_rect_max_y = 0.0f;
  float map_drift_hint_rect_min_x = 0.0f;
  float map_drift_hint_rect_min_y = 0.0f;
  float map_drift_hint_rect_max_x = 0.0f;
  float map_drift_hint_rect_max_y = 0.0f;
  float point_stale_hint_rect_min_x = 0.0f;
  float point_stale_hint_rect_min_y = 0.0f;
  float point_stale_hint_rect_max_x = 0.0f;
  float point_stale_hint_rect_max_y = 0.0f;
};

// ---- The ray face's session (742.6) ----------------------------------------------------------------

// What an outstanding ray intent was issued for: WHICH point document (by its adoption id — a new
// point adoption invalidates every trace of the older one), and which component/sample within it.
// The pose and wavelength ride in the issued request; the key is the identity the display gates
// on (AC4: a trace is drawn only while its key IS the current sample — a stale pose's polyline
// never masquerades as the answer).
struct RayTraceKey {
  SurveyQueryId point_id;
  int component = 0;
  int sample = 0;
  bool operator==(const RayTraceKey& other) const {
    return point_id == other.point_id && component == other.component && sample == other.sample;
  }
  bool operator!=(const RayTraceKey& other) const { return !(*this == other); }
};

struct RayTraceSession {
  // An intent is outstanding: a ray query was issued for `key` and has not been adopted or
  // superseded. The display reads this as the named "computing" state (AC4's 待计算).
  bool intent_valid = false;
  SurveyQueryId intent_id;
  RayTraceKey key;
  // The Revert row's latch, the other faces' shape (the ray face has no cancel button —
  // microsecond queries; a withdrawn ray intent comes only from a reset). Cleared with the intent.
  bool cancelled_for_key = false;
  // The newest gate-passed outcome: the representative-ray handle (either arm — refusals are
  // inside the handle's Info), or the engine's named refusal text for a request-level error.
  // Bounded at one handle: the newest adoption replaces the older, and a key change drops it
  // (the display shows the named pending state, never the previous pose's polyline).
  RepresentativeRayHandle adopted_result;
  std::string adopted_error;
};

// The point inspector's display state (742.6): which component and which of its valid samples are
// on show, whether playback is running, the globe's backdrop toggle and the 3D view's frame +
// orbit camera. Session tier beside the sessions it reads (this header — the analysis struct's
// per-reason rules clear it with them). It lives here rather than in analyze_point_view.hpp
// because GuiState holds it by value and that header sits above gui_state.hpp's include chain.
//
// The sample index is an index into the SELECTED COMPONENT's VALID samples (the slider's
// contract, AC3); the readers map it to the stored row. Playback writes the sample index and
// nothing else — the sky point intent is untouched by construction (AC3).
// Curve range is a session-only display attribute: adoption resets Fit; closing the window keeps it.
enum class PointCurveRangeMode { kFit, kFull };

// The u-globe's view mode (2026-11-17 feedback, the Fit/Full pair the curve control standardized):
//   * Full projects the crystal frame from a FIXED basis — centre +x, up +z (the c-axis stays
//     vertical on screen, the orbit camera's own convention). The same arc's backdrop is then
//     the same map at every picked point; the default.
//   * Fit centres the projection on the selected component's first valid sample — the
//     pre-2026-11-17 behaviour made explicit: the view deliberately follows the point.
// An independent T-session attribute with a DIFFERENT reset law from the curve's, despite the
// shared Fit/Full vocabulary: the globe mode survives adoptions (the pose view is a browsing
// surface — a new point must not silently re-center a view the user pinned), while the curve
// range refits per document. New / successful Open resets it with the whole analysis session
// (the struct default); Revert keeps it like the other session display preferences. Deliberately
// not a PointCurveRangeMode alias — one type per life.
enum class SunGlobeViewMode { kFit, kFull };

struct PointViewState {
  int component_index = 0;  // the selected component of the adopted document (clamped on adoption)
  int sample_index = 0;     // index into that component's VALID samples
  bool playing = false;     // playback advances sample_index; never any other state (AC3)
  double last_play_step_s = 0.0;
  bool show_deviation_grid = true;  // the sun grid's backdrop: drawn only when the result carries one
  bool show_fresnel_labels = true;  // the 3D trace's per-segment Fresnel ratio numbers: a session
                                    // display preference with the same survival set as the other
                                    // toggles (kept across adoptions and window reopen; default
                                    // on for a new process/document — 2026-11-17 feedback: the
                                    // ratio numbers are the trace's exact-value face; never
                                    // persisted, never in a query key) — the ratio numbers stay
                                    // honest relative values, the width mapping stays the only
                                    // visual encoding
  bool crystal_frame = false;       // the 3D view's frame: false = world, true = crystal (AC4's one
                                    // physical state, two views — a display transform, nothing else)
  static constexpr float kDefaultOrbitYawDeg = 35.0f;
  static constexpr float kDefaultOrbitPitchDeg = 22.0f;
  float orbit_yaw_deg = kDefaultOrbitYawDeg;  // the 3D orbit camera (drag to rotate, wheel to zoom)
  float orbit_pitch_deg = kDefaultOrbitPitchDeg;
  float orbit_zoom = 1.0f;  // 1 = the fit-to-content default
  PointCurveRangeMode curve_range_mode = PointCurveRangeMode::kFit;
  // The adopted document's interpretive pose (v4.64 reader), recorded once at the adoption
  // boundary: the component/sample the document OPENED at, whether the reader named one at
  // all (`interpretive_available` false = no ordinary-density pose — the honest companion
  // line, never a fabricated healthy branch), and the named pose's own log density — the
  // companion line's absolute magnitude (the fact the reader named, displayed verbatim).
  // Display facts only; the cursor is NOT re-applied after the adoption frame — the user's
  // manual branch/sample writes win from then on. Reset with the rest of the per-document
  // state. The stored→valid mapping itself lives in the adoption's pure function, not here.
  bool interpretive_available = false;
  int interpretive_component = -1;        // the reader's component index (valid iff available)
  int interpretive_valid_position = -1;   // the cursor position the adoption applied (valid iff available)
  double interpretive_log_density = 0.0;  // the reader's log density (meaningful iff available)
  SunGlobeViewMode sun_globe_view_mode = SunGlobeViewMode::kFull;  // the u-globe's view: fixed
                                                                   // crystal basis (Full, the
                                                                   // default) vs fibre-centred
                                                                   // (Fit) — survives adoptions,
                                                                   // see the enum's reset law

  // Restore orientation only; zoom and the other session display choices survive.
  void ResetOrbitOrientation() {
    orbit_yaw_deg = kDefaultOrbitYawDeg;
    orbit_pitch_deg = kDefaultOrbitPitchDeg;
  }
};

// Resets the display cursor for a NEW adoption: the component/sample selection belongs to the
// document it was read from. Playback stops — a new document must not inherit a running cursor.
// The curve axis refits. The toggles, the 3D camera and the globe's Fit/Full view survive as
// session display preferences (the globe view deliberately outlives the point that anchored the
// last projection — its reset law lives on the enum).
// (Defined in analyze_point_view.cpp.)
void ResetPointViewStateForNewAdoption(PointViewState* view);

// Playback tick: advances sample_index by one valid sample per step while playing, restarting a
// stale cursor and wrapping at the component's valid count. `now_s` is the frame clock; returns
// true when the index moved. Pure (defined in analyze_point_view.cpp).
bool AdvancePointPlayback(PointViewState* view, int valid_count, double now_s);
// The playback step interval in seconds (one valid sample per step).
inline constexpr double kPointPlaybackStepSeconds = 0.12;

// ---- The executor ---------------------------------------------------------------------------------

class SurveyExecutor {
 public:
  // A finished query, drained by the GUI. On the SURVEY face `result` is null iff `ok` is
  // false, in which case `error` carries the engine's "<reason>: <detail>" text (a refusal the
  // gate may still adopt — it is a legitimate answer for a multi-layer selection); `map_result`
  // is then null too. On the MAP face the same holds with `map_result` carrying the map and
  // `result` always null. The 742.6 faces mirror the shape: `point_result` set iff
  // `face == kPoint && ok` (either outcome arm rides the handle; refusals are the error text),
  // `ray_result` set iff `face == kRay && ok` (a rep-ray refusal is INSIDE the handle's Info, so
  // ok implies a handle and the display maps the vocabulary). `face` says which query face
  // finished; each face drains its own outcomes through its own slot.
  struct Finished {
    SurveyQueryId id;
    QueryFace face = QueryFace::kSurvey;
    bool ok = false;
    std::string error;
    SurveyHandle result;
    MapHandle map_result;                // set iff face == kMap && ok
    PointHandle point_result;            // set iff face == kPoint && ok
    RepresentativeRayHandle ray_result;  // set iff face == kRay && ok
  };

  SurveyExecutor();
  ~SurveyExecutor();  // ShutdownAndJoin, as a safety net; call it explicitly at teardown.

  SurveyExecutor(const SurveyExecutor&) = delete;
  SurveyExecutor& operator=(const SurveyExecutor&) = delete;

  // Assigns the next request id for `generation` (R6's 代内序号; strictly monotonic across the
  // process, so a cancelled intent's id can never be reused by a re-issued one). GUI thread.
  SurveyQueryId NextId(unsigned long long generation);

  // Replaces the frozen scene binding (R6's input freeze, DoAnalyze's retention point): the
  // worker destroys the previous scene/workspace and builds the workspace for `scene` — never
  // while a query reads them (any in-flight query, of either face, is cancelled first, and its
  // outcome drops in the gate because the intent died with the selection). Null scene is
  // ignored. GUI thread.
  void SetScene(std::unique_ptr<LUMICE_Scene, SceneDeleter> scene);

  // Issues `id` against the current binding on the SURVEY face. The request is rebound to
  // executor-owned copies of `faces`/`counts` (the C struct holds raw pointers, so the buffers
  // must outlive the query — the job owns them). Supersedes any in-flight SURVEY by cancelling
  // it (R6: 新意图取代旧) and replacing whatever survey is queued; a map query running or queued
  // is left alone (cross-face is queueing, not supersession — the face enum's comment). An id
  // that was never handed out by NextId is a caller bug.
  void IssueQuery(SurveyQueryId id, const LUMICE_PathSurveyRequest& request, std::vector<int> faces,
                  std::vector<int> counts);

  // The map face's sibling issue (742.5): same binding, same worker, same buffer ownership —
  // `faces`/`counts`/`wavelengths` move into the job. Supersedes any in-flight MAP and replaces
  // whatever map is queued; a survey query running or queued is left alone.
  void IssueMapQuery(SurveyQueryId id, const LUMICE_PathMapRequest& request, std::vector<int> faces,
                     std::vector<int> counts, std::vector<double> wavelengths);

  // The point face's issue (742.6): the sky-point query against the current binding.
  // `faces`/`counts` move into the job (the C struct holds raw pointers). Supersedes any
  // in-flight POINT and replaces whatever point query is queued; the other faces are untouched.
  void IssuePointQuery(SurveyQueryId id, const LUMICE_SinglePathRequest& request, std::vector<int> faces,
                       std::vector<int> counts);

  // The ray face's issue (742.6): one representative-ray query for the current point sample.
  // Same buffer ownership. The engine's rep-ray face has no cancel and no deadline (one
  // synchronous single-shot, microseconds — 742.2's measured cost), so the query runs with a
  // cancel-less options struct and supersession is queue replacement: the running one finishes
  // within a frame and the adoption gate drops it.
  void IssueRayQuery(SurveyQueryId id, const LUMICE_RepresentativeRayRequest& request, std::vector<int> faces,
                     std::vector<int> counts);

  // Cancels the in-flight query OF THIS FACE (if it is the one running) and drops its queued
  // job (if any). The other face's query is untouched. The finished outcome of a cancelled query
  // may still arrive; the intent invalidation on the caller's side is what makes the gate drop
  // it. GUI thread.
  void CancelInFlight(QueryFace face);

  // Destroys the scene binding on the worker thread (document switches). Any in-flight query,
  // of either face, is cancelled first, and both faces' queued queries are dropped (a queued
  // query runs against nothing). After this, an issued query fails at workspace creation and the
  // refusal text says so — which only matters if the caller also kept the intent, and
  // ResetFrontendState never does (it clears the session with the binding). GUI thread.
  void ReleaseScene();

  // Takes the newest finished query OF THIS FACE, or nullopt. One slot per face: a newer finish
  // overwrites an older one of the same face that the GUI has not drained — sound because the
  // older one's intent was necessarily superseded before a newer query of the same face could
  // run (see the class comment). GUI thread.
  std::optional<Finished> TakeFinished(QueryFace face, bool defer_map_ack = false);
  // A GUI drain defers map pickup until source replacement and borrowed-column uses finish.
  // Other faces remain schedulable. Direct callers use TakeFinished's immediate-ack default.
  void CompleteMapDrain();

  // Whether a query is COMPUTING on `face` (picked up, not yet finished — the worker's own
  // registration; a queued-but-unpicked query reads false). The no-arg form asks about EITHER
  // face. Test/observability faces — the GUI never branches on them (the display state is
  // intent + outcome, not machinery).
  bool InFlight() const;
  bool InFlight(QueryFace face) const;

  // Whether ANY issued query is still owed an answer — computing or queued, either face. The
  // no-arg form is the teardown sweep's "is anything out at all"; the face form is what a
  // per-face decision consumes (the Revert row latches a face's session only when THAT face has
  // something out — latching an intact, already-adopted other face would turn its completed
  // answer into a false "cancelled").
  bool QueryOutstanding() const;
  bool QueryOutstanding(QueryFace face) const;

  // The running query's poll snapshot, read live (the wait lines' stage clause's data): the
  // face actually computing and the engine's last-known {stage, ticks} for it. Locks only to
  // copy the in-flight token — the shared handle keeps it alive across the C read, and the
  // token is all-atomic, so the poll never races a destroy. Nothing computing → in_flight
  // false, stage NONE, ticks 0 (the idle shape the wait lines render unchanged from). A
  // failed poll (unreachable in practice) reads NONE/0 under in_flight — the plain line,
  // never a guessed stage. GUI thread.
  InflightPoll InflightPollSnapshot() const;

  // ---- Test faces for the executor-level integration arms (755.7 candidate B). Production never
  // sets or reads either: unset / false is the whole production story, and neither face changes
  // any behavior the GUI can observe.
  //
  // The pickup gate: the worker copies it out under mu and calls it OFF the mutex, once per
  // query pickup — after the pickup critical section (this job's cancel token is registered, so
  // every cancel path is armed) and before the engine call. While the callback blocks, every
  // executor lock section (IssueQuery / TakeFinished / CancelInFlight / ShutdownAndJoin) is
  // live; that is the property the ordering tests build their handshakes on. Two laws for the
  // callback, and the tests' determinism stands on them: it must not re-enter the executor (no
  // Issue/Take/Cancel/Shutdown/InFlight call — anything that takes mu would deadlock against
  // nothing, but a re-entrant call could observe itself), and production never sets it. Null
  // clears the gate.
  using PickupGateForTest = std::function<void(QueryFace)>;
  void SetPickupGateForTest(PickupGateForTest gate);
  // Read-only completion inspection, under the executor mutex before mailbox publication.
  // It must return without blocking or re-entering the executor. Unset in production.
  using CompletionObserverForTest = std::function<void(const Finished&)>;
  void SetCompletionObserverForTest(CompletionObserverForTest observer);

  // The map lifecycle tests' cost seam: when set to a positive n, every MAP request this
  // executor receives is rewritten at reception — its sample_count becomes n before the job is
  // queued — so the query runs the real worker/executor/mailbox/pump chain at a cost the
  // lifecycle propositions (identity change, new class, late result) can afford. ONLY the
  // sample volume moves: the request's identity, faces, wavelength and budget, the id/cancel/
  // mailbox chain, and the other query faces pass through untouched, and the result's sample
  // echo names the n that actually ran. 0 (the default) is the whole production story: requests
  // pass through verbatim and production never calls this. Scope is this executor instance
  // only — no global, env or cross-case state.
  void SetMapSampleCountForTest(int sample_count);

  // Presentation fixtures may request complete, fixed-work documents through the real worker
  // instead of a machine-speed-selected deadline prefix. False is the production default.
  // Sampled under the worker mutex at pickup; cancellation and all identity gates stay intact.
  void SetQueryDeadlineDisabledForTest(bool disabled);

  // True once ShutdownAndJoin has EXECUTED its in-flight cancel request: the flag is set inside
  // ShutdownAndJoin's lock section, immediately after LUMICE_PathCancelTokenRequest returns, so
  // observing true means the cancel has happened — never merely that a shutdown thread has
  // started. Drifting the store ahead of the cancel request would reopen exactly the
  // "thread started ≠ cancel executed" race this face exists to close. The C surface has no
  // token-state reader (Create/Request/Destroy/Poll only), so the confirmation lives here, at
  // the layer that performs the request. Read-only.
  bool ShutdownCancelRequestedForTest() const;

  // Cancels in-flight, drops queued, and joins the worker (which destroys the binding on its own
  // thread). The app's teardown calls this before the LUMICE global cleanup; every later call is
  // a no-op. GUI thread.
  void ShutdownAndJoin();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace lumice::gui

#endif  // LUMICE_GUI_ANALYZE_SURVEY_HPP
