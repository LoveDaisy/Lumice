#ifndef LUMICE_GUI_SIM_STATE_RULES_HPP
#define LUMICE_GUI_SIM_STATE_RULES_HPP

// What the simulation lifecycle state permits, as data rather than as an inline `if` at each
// widget.
//
// Every predicate here answers one question — "given only the lifecycle state (and, for the save
// modal, whether a server exists), is this command available?" — and answers it from its
// arguments alone: no GuiState, no globals, no ImGui. That is what lets a test enumerate
// SimState's five values against each predicate instead of driving a window to reach one branch
// at a time; the call sites in app_panels.cpp then read `ImGui::BeginDisabled(IsBusy(...))`
// rather than restating the comparison.
//
// The extraction is behaviour-preserving by construction: each function body is the expression
// that stood at its call site verbatim. `CanRunFromModal` is the one that gained a dependency —
// it now spells its "no run in flight" half as `!IsBusy(state)`, which is the same predicate the
// top bar uses. That is deliberate and is what the call site's own comment asked for ("matches
// the top-bar Run button gating semantics; single-source would be nicer but the top bar's enable
// predicate is inlined and not exported"). It is NOT a merge of the two gates: the modal keeps
// its own named predicate, because it also requires a live server and the top bar does not.

#include "gui/gui_state.hpp"

namespace lumice::gui {

// A run is in flight.
inline bool IsSimulating(GuiState::SimState state) {
  return state == GuiState::SimState::kSimulating;
}

// An async Stop is still draining in the backend.
inline bool IsStopping(GuiState::SimState state) {
  return state == GuiState::SimState::kStopping;
}

// The backend is unavailable for a document-level command. Wider than "simulating": New / Open /
// Save must also stay shut while a Stop drains, or they would act on a backend mid-teardown.
inline bool IsBusy(GuiState::SimState state) {
  return IsSimulating(state) || IsStopping(state);
}

// The backend is unavailable for a document-level command OR for a render commit, counting the
// analysis run beside the render run. The two runs share one server and exclude each other at the
// C API (LUMICE_StartRaypathAnalysis / LUMICE_CommitScene each return LUMICE_ERR_SERVER while the
// other is in progress), and an analysis run is deliberately NOT a SimState value: sim_state
// answers "what does the picture on screen reflect", and an analysis changes nothing about the
// picture. So the top bar's Run / New / Open, and the modal's "Run first", take the analysis flag
// as a second argument rather than reading it off a sixth enum value. `analysis_in_progress` is
// GuiState::analysis_run_in_progress, derived each frame by SyncFromPoller.
inline bool IsBackendBusy(GuiState::SimState state, bool analysis_in_progress) {
  return IsBusy(state) || analysis_in_progress;
}

// The config has changed since the last run, so the on-screen preview no longer reflects it.
// Drives both the ⚠ + Revert affordance and the Save-Modified popup.
inline bool IsModified(GuiState::SimState state) {
  return state == GuiState::SimState::kModified;
}

// "Run first" in the Save-Modified popup: meaningful only when there is a live server to run on
// AND no run — render or analysis — is already in flight.
inline bool CanRunFromModal(bool has_server, GuiState::SimState state, bool analysis_in_progress) {
  return has_server && !IsBackendBusy(state, analysis_in_progress);
}

// The document has had a picture made of it at least once — a run started, completed or stopped,
// or an .lmc opened with its baked texture. kNone is the one intent that says it has not: a fresh
// document, New, a JSON import, an .lmc with no baked picture. Read off the intent rather than
// off the preview's own "is a texture bound" flag on purpose: that flag is also raised by a
// background photograph alone, which is not a picture of the document.
inline bool HasEverShownPicture(RunIntent intent) {
  return intent != RunIntent::kNone;
}

// The top bar's Continue button (LUMICE_ContinueRender: trace more rays into the picture on
// screen instead of starting over). Why it cannot run now, as the first reason that applies, or
// kNone. One function answers both "enabled?" (CanContinue) and "why not?" (the tooltip), so the
// two cannot drift apart.
//   kNoServer         — no backend.
//   kBusy             — a run (render or analysis) is in flight or a Stop is draining; a
//                       continuation starts a run, so it waits exactly as Run does.
//   kNoAccumulation   — the picture on screen is not the server's live accumulation of a render:
//                       nothing was run yet (kNone), or it came out of a file (kLoaded). Only a
//                       render that completed or was stopped leaves one (kRunCompleted / kStopped).
//   kAnalysisSession  — the server's session is a raypath analysis; its consumers hold a
//                       histogram, and the render accumulation it replaced is gone. The server's
//                       own session kind, read back through the poller — not the panel's
//                       analysis.started intent, which a Stop withdraws while the session stays.
//   kConfigChanged    — the document no longer describes what was accumulated: a re-sim field
//                       moved (MatchesCommitExceptRayBudget), or a construction-time property
//                       (backend, worker count) did, which a Run would rebuild the server for.
//                       The ray budget is exempt — it is what Continue reads, as the increment.
// Display-only edits (EV, overlays, the view) reach none of these, so they never block it.
enum class ContinueBlocker { kNone, kNoServer, kBusy, kNoAccumulation, kAnalysisSession, kConfigChanged };

inline ContinueBlocker WhyCannotContinue(bool has_server, GuiState::SimState state, bool analysis_in_progress,
                                         RunIntent intent, bool server_session_is_analysis, bool document_continuable) {
  if (!has_server) {
    return ContinueBlocker::kNoServer;
  }
  if (IsBackendBusy(state, analysis_in_progress)) {
    return ContinueBlocker::kBusy;
  }
  if (intent != RunIntent::kRunCompleted && intent != RunIntent::kStopped) {
    return ContinueBlocker::kNoAccumulation;
  }
  if (server_session_is_analysis) {
    return ContinueBlocker::kAnalysisSession;
  }
  if (!document_continuable) {
    return ContinueBlocker::kConfigChanged;
  }
  return ContinueBlocker::kNone;
}

inline bool CanContinue(bool has_server, GuiState::SimState state, bool analysis_in_progress, RunIntent intent,
                        bool server_session_is_analysis, bool document_continuable) {
  return WhyCannotContinue(has_server, state, analysis_in_progress, intent, server_session_is_analysis,
                           document_continuable) == ContinueBlocker::kNone;
}

// The disabled button's tooltip for each blocker; nullptr for kNone (the enabled button has its own).
inline const char* ContinueBlockerTooltip(ContinueBlocker blocker) {
  switch (blocker) {
    case ContinueBlocker::kNone:
      return nullptr;
    case ContinueBlocker::kNoServer:
      return "No simulation backend.";
    case ContinueBlocker::kBusy:
      return "A run is in progress. Continue adds rays once it has completed or been stopped.";
    case ContinueBlocker::kNoAccumulation:
      return "Nothing to continue yet \xe2\x80\x94 press Run first.";
    case ContinueBlocker::kAnalysisSession:
      return "The last run was a raypath analysis. Press Run to render again; Continue can then add rays to it.";
    case ContinueBlocker::kConfigChanged:
      return "The configuration changed since the last run, so more rays would not match the picture.\n"
             "Press Run to start over with the new configuration, or Revert the changes.";
  }
  return nullptr;
}

// Analyze measures the scene behind a clean MC picture. ROI and read-symmetry
// edits are session-only, so a completed/stopped/loaded picture remains eligible.
// The toolbar uses Stop while busy; direct callers must still reject a new run.
enum class AnalyzeBlocker { kNone, kNoServer, kBusy, kNoRender, kSceneChanged, kNoConeCenter };

inline AnalyzeBlocker WhyCannotRunAnalyze(bool has_server, GuiState::SimState state, bool analysis_in_progress,
                                          bool point_mode, bool cone_center_valid) {
  if (!has_server) {
    return AnalyzeBlocker::kNoServer;
  }
  if (IsBackendBusy(state, analysis_in_progress)) {
    return AnalyzeBlocker::kBusy;
  }
  if (state == GuiState::SimState::kIdle) {
    return AnalyzeBlocker::kNoRender;
  }
  if (state != GuiState::SimState::kDone) {
    return AnalyzeBlocker::kSceneChanged;
  }
  if (point_mode && !cone_center_valid) {
    return AnalyzeBlocker::kNoConeCenter;
  }
  return AnalyzeBlocker::kNone;
}

inline const char* AnalyzeBlockerTooltip(AnalyzeBlocker blocker) {
  switch (blocker) {
    case AnalyzeBlocker::kNone:
      return nullptr;
    case AnalyzeBlocker::kNoServer:
      return "No simulation backend.";
    case AnalyzeBlocker::kBusy:
      return "A run is in progress. Stop it or wait for completion first.";
    case AnalyzeBlocker::kNoRender:
      return "Render the scene with Run first.";
    case AnalyzeBlocker::kSceneChanged:
      return "Scene changed since the last Run. Click Run in the top bar first (or Revert).";
    case AnalyzeBlocker::kNoConeCenter:
      return "Pick a sky point on the MC image first.";
  }
  return nullptr;
}

}  // namespace lumice::gui

#endif  // LUMICE_GUI_SIM_STATE_RULES_HPP
