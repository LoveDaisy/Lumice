#include "presenter/render_session_presenter.hpp"

#include <cassert>
#include <cmath>
#include <unordered_map>

#include "include/lumice_render.h"
#include "presenter/engine_scene_bridge.hpp"

namespace lumice::gui {

#if defined(__APPLE__) && defined(__aarch64__)
static_assert(sizeof(RenderSessionPresenter::ConfigSnapshot) == 296,
              "ConfigSnapshot changed; audit symmetric capture and restore");
#endif

constexpr RenderSessionPresenter::SimState kStopEndState = RenderSessionPresenter::SimState::kDone;
RenderSessionPresenter::SimState ReconcileSimState(RunIntent intent, uint64_t committed_epoch,
                                                   const PreviewSnapshot* snap, bool dirty) {
  using S = RenderSessionPresenter::SimState;
  const bool fresh = snap != nullptr && snap->valid && snap->epoch == committed_epoch;
  S base;
  switch (intent) {
    case RunIntent::kNone:
      base = S::kIdle;  // fresh session / JSON import / .lmc without a baked texture
      break;
    case RunIntent::kLoaded:
      base = S::kDone;  // static loaded result (no server run backing it)
      break;
    case RunIntent::kStopping:
      base = S::kStopping;  // optimistic: async Stop is draining the in-flight batch (pure intent —
      break;
    case RunIntent::kStopped:
      base = kStopEndState;  // drained terminal state; single flip point (see kStopEndState above)
      break;
    case RunIntent::kRunCompleted:
      base = S::kDone;
      break;
    case RunIntent::kRunning:
      base = (fresh && snap->lifecycle == LUMICE_LIFECYCLE_COMPLETED) ? S::kDone : S::kSimulating;
      break;
  }
  return (base == S::kDone && dirty) ? S::kModified : base;
}


bool ShouldUploadPayload(const PreviewSnapshot& snap, unsigned long long last_uploaded_texture_serial,
                         uint64_t display_epoch_floor) {
  const auto& payload = snap.payload;
  return payload != nullptr && snap.texture_serial != last_uploaded_texture_serial &&
         (payload->snapshot_intensity > 0 || payload->texture_ray_count > 0) &&
         payload->payload_epoch > display_epoch_floor;
}
bool ShouldBlockUploadForLatch(bool upload_latched, unsigned long long latch_epoch,
                               unsigned long long committed_epoch) {
  return upload_latched && latch_epoch == committed_epoch;
}
bool ShouldApplyStats(const PreviewSnapshot& snap, uint64_t committed_epoch) {
  return snap.stats_epoch == committed_epoch && snap.stats_sim_ray_num > 0;
}
bool ShouldUseCompositeUpload(bool payload_is_composite, bool show_composite_preview) {
  return payload_is_composite && show_composite_preview;
}

bool ShouldFireCompositeUpload(const PreviewSnapshot& snap, unsigned long long last_uploaded_texture_serial,
                               uint64_t display_epoch_floor, bool show_composite_preview,
                               bool last_uploaded_as_composite) {
  const bool payload_available = snap.payload != nullptr;
  const bool effective_composite =
      payload_available && ShouldUseCompositeUpload(snap.payload->is_composite, show_composite_preview);
  const bool mode_changed = payload_available && effective_composite != last_uploaded_as_composite;
  return ShouldUploadPayload(snap, last_uploaded_texture_serial, display_epoch_floor) || mode_changed;
}


RenderSessionPresenter::DisplayStateBaseline RenderSessionPresenter::SnapshotDisplayState(const SceneDocument& state) {
  RenderSessionPresenter::DisplayStateBaseline b;
  b.color_display.reserve(state.raypath_color.size());
  for (const auto& cls : state.raypath_color) {
    b.color_display.push_back(static_cast<const ColorClassDisplayState&>(cls));
  }
  b.raypath_color_mode = state.raypath_color_mode;
  b.natural_visible = state.natural_visible;
  return b;
}


namespace {
// A mode change can bypass serial deduplication, and a latched failure can retain
// a frame without uploading. Neither path may adopt an unbound or carried old payload.
bool CurrentRenderFrame(const RenderSessionPresenter& session, const PreviewSnapshot& snapshot) {
  // A retained RGB/XYZ pair can still switch views without a render consumer.
  return session.committed_epoch && snapshot.valid && snapshot.payload &&
         snapshot.payload->payload_epoch == session.committed_epoch &&
         (!session.server_session_is_analysis || snapshot.payload == session.retained.accepted);
}

bool DisplayStateEqualAtCurrentSize(const SceneDocument& state,
                                    const RenderSessionPresenter::DisplayStateBaseline& baseline) {
  if (state.natural_visible != baseline.natural_visible || state.raypath_color_mode != baseline.raypath_color_mode) {
    return false;
  }
  for (size_t i = 0; i < state.raypath_color.size(); ++i) {
    const auto& live = static_cast<const ColorClassDisplayState&>(state.raypath_color[i]);
    if (live != baseline.color_display[i]) {
      return false;
    }
  }
  return true;
}
bool AnyEntryFilterPresenceChanged(const SceneDocument& state, const RenderSessionPresenter::ConfigSnapshot& baseline) {
  std::unordered_map<uint64_t, bool> base_presence;
  for (const auto& layer : CompiledLayers(baseline.layers, baseline.filters)) {
    for (const auto& entry : layer.entries) {
      base_presence.emplace(entry.id.value, entry.filter_id.has_value());
    }
  }
  for (const auto& layer : CompiledLayers(state.layers, state.filters)) {
    for (const auto& entry : layer.entries) {
      const auto found = base_presence.find(entry.id.value);
      if (found != base_presence.end() && found->second != entry.filter_id.has_value()) {
        return true;
      }
    }
  }
  return false;
}
// Compare by creation id, not Painter order. Appearance goes through the
// display setters, never into the reset predicate.
bool RaypathColorStructChanged(const SceneDocument& state, const RenderSessionPresenter::ConfigSnapshot& baseline) {
  if (state.exclusive_colors != baseline.exclusive_colors)
    return true;
  if (state.exclusive_colors) {
    if (state.layers.size() != baseline.layers.size())
      return true;
    for (size_t i = 0; i < state.layers.size(); ++i) {
      const auto& entries = state.layers[i].entries;
      const auto& previous = baseline.layers[i].entries;
      if (entries.size() != previous.size())
        return true;
      for (size_t k = 0; k < entries.size(); ++k)
        if (entries[k].id != previous[k].id)
          return true;
    }
  }
  if (state.raypath_color.size() != baseline.raypath_color.size()) {
    return true;
  }
  for (size_t i = 0; i < state.raypath_color.size(); ++i) {
    const auto& live_struct = static_cast<const ColorClassStructState&>(state.raypath_color[i]);
    const auto& base_struct = static_cast<const ColorClassStructState&>(baseline.raypath_color[i]);
    if (live_struct != base_struct) {
      return true;
    }
  }
  return false;
}
void DiffAgainstCommitBaseline(const SceneDocument& state, const RenderSessionPresenter& session, GuiEffects& effects,
                               bool ignore_ray_budget) {
  if (!session.last_committed_state.has_value()) {
    return;
  }
  const auto& baseline = *session.last_committed_state;
  SimConfig live_sim = state.sim;
  if (ignore_ray_budget) {
    live_sim.ray_num_millions = baseline.sim.ray_num_millions;
    live_sim.infinite = baseline.sim.infinite;
  }
  if (state.crystals != baseline.crystals ||
      CompiledLayers(state.layers, state.filters) != CompiledLayers(baseline.layers, baseline.filters) ||
      !ActiveLightMatches(state, baseline) || live_sim != baseline.sim ||
      !baseline.renderer_resim.Matches(state.renderer)) {
    effects.need_resim = true;
  }
  if (!CompiledFiltersEqual(state.filters, baseline.filters) || RaypathColorStructChanged(state, baseline) ||
      AnyEntryFilterPresenceChanged(state, baseline)) {
    effects.need_resim = true;
    effects.need_hard_reset = true;
  }
}
void DiffAgainstDisplayBaseline(const SceneDocument& state, const RenderSessionPresenter& session,
                                GuiEffects& effects) {
  const auto* live = session.LiveCommitConfig();
  if (!live || !state.HasComposite() || (state.exclusive_colors && RaypathColorStructChanged(state, *live))) {
    return;  // nothing to push; leave baseline as-is
  }
  if (!session.last_pushed_display_state.has_value()) {
    effects.need_display_push = true;
    return;
  }
  const auto& push_base = *session.last_pushed_display_state;
  if (push_base.color_display.size() != state.raypath_color.size()) {
    return;  // same-cardinality gate — settling; the next commit's baseline reset heals
  }
  if (!DisplayStateEqualAtCurrentSize(state, push_base)) {
    effects.need_display_push = true;
  }
}

}  // namespace

GuiEffects ReconcileGuiEffects(const SceneDocument& state, const RenderSessionPresenter& session) {
  GuiEffects effects;
  DiffAgainstCommitBaseline(state, session, effects, /*ignore_ray_budget=*/false);
  DiffAgainstDisplayBaseline(state, session, effects);
  return effects;
}

bool MatchesCommitExceptRayBudget(const SceneDocument& state, const RenderSessionPresenter& session) {
  if (!session.LiveCommitConfig()) {
    return false;
  }
  GuiEffects effects;
  DiffAgainstCommitBaseline(state, session, effects, /*ignore_ray_budget=*/true);
  return !effects.need_resim && !effects.need_hard_reset;
}

void RenderSessionPresenter::ResetDisplayGenerationForBackendSwap() {
  committed_epoch = 0;
  server_session_is_analysis = false;
  display_epoch_floor = 0;
  last_uploaded_texture_serial = 0;
  upload_latched = false;
  upload_latch_epoch = 0;
  snapshot_intensity = 0;
  snapshot_emitted_energy = 0;
  p99_raw_y = 0;
  last_uploaded_as_composite = false;
  last_pushed_composite_ev.reset();
  InvalidateEffectsBaselines();
}

void RenderSessionPresenter::ResetDocument(const SceneDocument* baked_document, bool document_dirty) {
  *this = RenderSessionPresenter{};
  if (baked_document) {
    run_intent = RunIntent::kLoaded;
    last_committed_state = ConfigSnapshot::From(*baked_document);
  }
  dirty = document_dirty;
}

bool RenderSessionPresenter::DeferAutoCommit(bool user_initiated, uint64_t epoch, int lifecycle, LUMICE_RayCount rays,
                                             double now_ms, int timeout_ms) {
  if (user_initiated || lifecycle != LUMICE_LIFECYCLE_RUNNING || rays > 0) {
    return false;
  }
  if (commit_gate.epoch != epoch || !commit_gate.since_ms) {
    commit_gate.epoch = epoch;
    commit_gate.since_ms = now_ms;
  }
  return now_ms - *commit_gate.since_ms < timeout_ms;
}

EngineCommit RenderSessionPresenter::Run(IEngineSession& engine, const SceneDocument& document, bool expect_rebuild) {
  if (expect_rebuild) {
    engine.PausePolling();
  }
  const auto result = engine.Commit();
  if (result.error != LUMICE_OK) {
    if (expect_rebuild && HasLiveCommit()) {
      engine.WakeForRestart();
    }
    return result;
  }
  retained.pending.reset();
  retained.pending_serial = 0;
  last_committed_state = ConfigSnapshot::From(document);
  dirty = false;  // A user Run also consumes pending edits; do not auto-commit them again.
  InvalidateEffectsBaselines();
  committed_epoch = result.epoch;
  server_session_is_analysis = false;
  run_intent = RunIntent::kRunning;
  stats_ray_seg_num = 0;
  stats_sim_ray_num = 0;
  stats_crystal_num = 0;
  stats_orientation_num = 0;
  // A prediction miss still needs a fresh poller binding. Pause before rebinding, exactly
  // as on a predicted rebuild; the adapter also records the unexpected engine decision.
  if (!expect_rebuild && !result.reused) {
    engine.PausePolling();
  }
  if (expect_rebuild || !result.reused) {
    engine.StartPolling();
  }
  engine.WakeForRestart();
  return result;
}

bool RenderSessionPresenter::Continue(IEngineSession& engine, const SceneDocument& document) {
  if (!HasLiveCommit())
    return false;
  const auto result = engine.Continue(document.sim.infinite, document.sim.infinite ? 0 : SimRayCount(document.sim));
  if (result.error != LUMICE_OK) {
    return false;
  }
  if (last_committed_state) {
    last_committed_state->sim.ray_num_millions = document.sim.ray_num_millions;
    last_committed_state->sim.infinite = document.sim.infinite;
  }
  committed_epoch = result.epoch;
  run_intent = RunIntent::kRunning;
  // Continuation keeps accepted pixels, counts, and the display fence unchanged.
  engine.WakeForRestart();
  return true;
}

bool RenderSessionPresenter::RequestStop(IEngineSession& engine) {
  if (run_intent == RunIntent::kStopping) {
    return false;
  }
  run_intent = RunIntent::kStopping;
  engine.Stop();
  return true;
}

bool RenderSessionPresenter::Revert(SceneDocument& document) {
  if (!last_committed_state) {
    return false;
  }
  last_committed_state->ApplyTo(document);
  // Revert restores the submitted lane bindings in both color formats. Accept
  // refreshes for that generation again, without admitting any older frame.
  if (document.HasComposite() && HasLiveCommit())
    display_epoch_floor = committed_epoch - 1;
  InvalidateEffectsBaselines();
  dirty = false;
  return true;
}

void RenderSessionPresenter::ObserveConsumer(uint64_t epoch, int session_kind) {
  // Analyze replaces the consumer, even after it finishes or is stopped. Only a
  // successful render commit restores it; a late poll must not undo either edge.
  if (session_kind == LUMICE_SESSION_ANALYSIS && epoch > committed_epoch && !server_session_is_analysis) {
    server_session_is_analysis = true;
    InvalidateEffectsBaselines();
    last_pushed_composite_ev.reset();
  }
}

void RenderSessionPresenter::Observe(const PreviewSnapshot* snapshot, bool stop_inflight) {
  if (committed_epoch && snapshot && snapshot->valid)
    ObserveConsumer(snapshot->epoch, snapshot->session_kind);
  // Reconcile before advancing intent: a drained Stop paints its terminal state next frame.
  sim_state = ReconcileSimState(run_intent, committed_epoch, snapshot, dirty);
  if (run_intent == RunIntent::kStopping && !stop_inflight) {
    run_intent = RunIntent::kStopped;
  }
  if (run_intent == RunIntent::kRunning && snapshot && snapshot->valid && snapshot->epoch == committed_epoch &&
      snapshot->lifecycle == LUMICE_LIFECYCLE_COMPLETED) {
    run_intent = RunIntent::kRunCompleted;
  }
  if (snapshot && snapshot->valid && ShouldApplyStats(*snapshot, committed_epoch)) {
    stats_ray_seg_num = snapshot->stats_ray_seg_num;
    stats_sim_ray_num = snapshot->stats_sim_ray_num;
    stats_crystal_num = snapshot->stats_crystal_num;
    stats_orientation_num = snapshot->stats_orientation_num;
  }
}

bool RenderSessionPresenter::UploadRequested(const PreviewSnapshot& snapshot, bool show_composite) const {
  return CurrentRenderFrame(*this, snapshot) &&
         !ShouldBlockUploadForLatch(upload_latched, upload_latch_epoch, committed_epoch) &&
         ShouldFireCompositeUpload(snapshot, last_uploaded_texture_serial, display_epoch_floor, show_composite,
                                   last_uploaded_as_composite);
}

void RenderSessionPresenter::RetainPending(const PreviewSnapshot& snapshot) {
  if (CurrentRenderFrame(*this, snapshot) && snapshot.texture_serial != retained.pending_serial &&
      snapshot.texture_serial != last_uploaded_texture_serial) {
    retained.pending = snapshot.payload;
    retained.pending_serial = snapshot.texture_serial;
  }
}

void RenderSessionPresenter::CompleteDisplay(bool as_composite, bool success) {
  if (!success) {
    upload_latched = true;
    upload_latch_epoch = committed_epoch;
    return;
  }
  last_uploaded_as_composite = as_composite;
  ++texture_upload_count;
  upload_latched = false;
}

void RenderSessionPresenter::AdoptExposure(float intensity, float emitted_energy, int pixels, float anchor) {
  snapshot_intensity = intensity;
  snapshot_emitted_energy = emitted_energy;
  effective_pixels = pixels;
  p99_raw_y = anchor;
  ev_auto = LUMICE_ComputeEvAuto(p99_raw_y, snapshot_intensity, target_white);
}

void RenderSessionPresenter::CompleteUpload(const PreviewSnapshot& snapshot, bool as_composite, bool success) {
  CompleteDisplay(as_composite, success);
  if (!success) {
    RetainPending(snapshot);
    return;
  }
  assert(snapshot.payload);
  const auto& payload = *snapshot.payload;
  retained.accepted = snapshot.payload;
  retained.pending.reset();
  retained.pending_serial = 0;
  last_uploaded_texture_serial = snapshot.texture_serial;
  // Use the source texel's units, not the target lens's. Landed intensity stays real so
  // relative exposure cancels it; absolute exposure consumes emitted energy independently.
  const bool legacy_composite =
      payload.is_composite && !(last_committed_state && last_committed_state->exclusive_colors);
  AdoptExposure(payload.snapshot_intensity, payload.emitted_energy, payload.effective_pixels,
                legacy_composite ? payload.p99_y : payload.axis_solid_angle * payload.anchor_l99_sky);
}

void RenderSessionPresenter::ApplyEffects(const SceneDocument& document, IEngineSession* engine,
                                          const GuiEffects& effects) {
  if (effects.need_hard_reset) {
    MarkStructHardDirty();
  } else if (effects.need_resim) {
    MarkDirty();
  }
  if (effects.need_display_push && HasLiveCommit()) {
    assert(engine);
    if (engine->PushDisplay(document)) {
      last_pushed_display_state = SnapshotDisplayState(document);
    }
  }
}

std::optional<unsigned long long> RenderSessionPresenter::CalibrationThreshold(LUMICE_RayCount rays, double elapsed_ms,
                                                                               int window_ms,
                                                                               unsigned long long floor) {
  if (rays == 0 || elapsed_ms <= 0 || !std::isfinite(elapsed_ms)) {
    return std::nullopt;
  }
  constexpr double kCalibrationFraction = 0.4;
  const double rays_per_window = static_cast<double>(rays) * window_ms / elapsed_ms;
  return std::max(floor, static_cast<unsigned long long>(rays_per_window * kCalibrationFraction));
}

}  // namespace lumice::gui
