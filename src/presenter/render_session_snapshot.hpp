#ifndef LUMICE_PRESENTER_RENDER_SESSION_SNAPSHOT_HPP
#define LUMICE_PRESENTER_RENDER_SESSION_SNAPSHOT_HPP

#include <memory>

#include "include/lumice_engine.h"
#include "presenter/analysis_list.hpp"

namespace lumice::gui {
// Texture payload: materialized once, then read-only. Materializing it costs no pixel copy at
// all — it takes a share of the result frame's lifetime and points at the frame's own buffers.
// Anti-flicker carry-forward then reuses the same shared_ptr across sparse polls, so that path
// is a refcount bump on an object that is itself already copy-free (§5.4 of
// doc/gui/gui-preview-lifecycle-architecture.md and the versioned-snapshot-handoff plan).
//
// INVARIANT: a TexturePayload is only ever shared whole, via shared_ptr<const TexturePayload>.
// It is never copied or sliced by value — the buffer pointers below and the `frame` that keeps
// them alive must not be separable. Copy is deleted below to make that a compile-time gate
// rather than a comment-only convention.
struct TexturePayload {
  TexturePayload() = default;
  TexturePayload(const TexturePayload&) = delete;
  TexturePayload& operator=(const TexturePayload&) = delete;

  // The sole reason xyz_buffer / rgb_buffer below are safe to dereference: a result frame keeps
  // its pixel storage alive for exactly as long as it is held, no matter how many further
  // snapshots the server publishes. As long as this TexturePayload lives, so does the frame,
  // and so do those buffers.
  std::shared_ptr<LUMICE_ResultFrame> frame;
  // XYZ float texture data (for GPU conversion), W*H*3 — a view INTO `frame`.
  // Only assign this together with `frame`; never point it at anything the frame does not own.
  const float* xyz_buffer = nullptr;
  int width = 0;
  int height = 0;
  float snapshot_intensity = 0;
  // LUMICE_RawXyzResult::emitted_energy — total energy the source put in, as opposed to
  // snapshot_intensity's "what landed". The absolute-mode denominator; carried here for the same
  // reason snapshot_intensity is, so the main thread can re-derive the display scale without
  // re-acquiring a frame.
  float emitted_energy = 0;
  float intensity_factor = 1.0f;
  int effective_pixels = 0;
  // Ray count at the time texture data was captured (not global stats).
  LUMICE_RayCount texture_ray_count = 0;
  // Auto-EV anchor for the COMPOSITE (raypath-colour) path only: the server's P99 over the union
  // of participating class lanes (LUMICE_CompositeResult::composite_p99_y). Zero on the mono
  // path, which anchors to the sky instead — see anchor_l99_sky below.
  float p99_y = 0;
  // The mono path's auto-EV anchor: LUMICE_RawXyzResult::anchor_l99_sky, the P99 sky RADIANCE
  // per steradian measured once per snapshot over the server's fixed full-sky anchor plane.
  //
  // It replaces a client-side LUMICE_ComputeP99Y over the simulation texture, and the difference
  // is the point of the change rather than an optimization: that P99 was a second, independently
  // computed anchor, so the GUI and the CLI carried a constant brightness offset against each
  // other for any lens the two happened to disagree about. There is one anchor now and both
  // sides read it. Being a radiance it is also independent of the texture's resolution, so
  // changing sim_resolution no longer changes preview brightness.
  float anchor_l99_sky = 0;
  // LUMICE_RawXyzResult::axis_solid_angle for the SIMULATION renderer whose buffer `xyz_buffer`
  // points at — the on-axis solid angle one texel of THIS texture subtends.
  //
  // It is the unit bridge, and leaving it out is not a rounding error: `anchor_l99_sky` is a
  // radiance while the texture holds a radiance integrated over a texel, so an exposure built on
  // the bare anchor is wrong by this factor — about 3.05e-5 on the 1024x512 all-sky texture, i.e.
  // 15 stops. The damage does not present as a black preview, which is what makes it worth a
  // comment: ComputeEvAuto clamps to +/-6 stops, so the error arrives as a plausible-looking
  // picture a few stops dark, with the clamp silently absorbing the rest.
  //
  // NOT the same number as the target lens's on-axis solid angle. The preview reprojects this
  // texture into whatever lens the user picked, and the shader supplies THAT lens's shape
  // separately as a relative illumination (preview_jacobian.hpp). This one belongs to the source.
  float axis_solid_angle = 0;
  // RawXyzResult.epoch: the lifecycle epoch this texture was produced under. May lag the
  // bundle epoch when carried forward (1.5 display keying distinguishes the two).
  unsigned long long payload_epoch = 0;

  // Composite (raypath_color) surface.
  // rgb_buffer is a sRGB uint8 buffer (W*H*3) inside the SAME `frame` as xyz_buffer, non-null
  // ONLY when raypath_color is active on this snapshot. Like xyz_buffer it is a view — only
  // assign it together with `frame`. is_composite tells the main-thread upload path which
  // GL texture format + shader mode to use:
  //   is_composite == true  → UploadRadianceTexture(rgb_buffer, W, H)  (TextureMode::kSrgbRadiance)
  //   is_composite == false → UploadXyzTexture(xyz_buffer, W, H)       (TextureMode::kXyz, unchanged)
  // Both get the target lens's relative illumination and the sky colour from the shader, so
  // toggling the composite preview changes which rays are shown and nothing else.
  // xyz_buffer / anchor_l99_sky / snapshot_intensity / effective_pixels are ALWAYS populated
  // (auto-EV + quality gate are not touched by this change), even when is_composite
  // is true — see plan §3 keypoint 3. `p99_y` is the exception and always was: it is the
  // composite path's own anchor and stays 0 on the mono path.
  const unsigned char* rgb_buffer = nullptr;
  bool is_composite = false;
};

// The single cross-thread handoff unit. Constructed fully, then treated as const: the whole
// object is published/consumed atomically via a pointer swap (invariant I5 — the consumer
// never observes a half-updated field combination). Replaces the old torn-read PollerData
// field-bag + data_mutex_/staged_/std::swap channel.
struct PreviewSnapshot {
  bool valid = false;  // false until the worker's first successful poll
  // Bundle epoch: committed lifecycle epoch at poll time (LUMICE_GetSimLifecycle). Re-stamped on
  // EVERY publish, so it answers "which generation was committed when this poll ran" — NOT "which
  // generation produced the contents". Fields that can outlive their generation via carry-forward
  // therefore carry their own stamp beside it (payload_epoch for the texture, stats_epoch below).
  // This used to read "StatsResult.epoch deliberately NOT added — the bundle epoch suffices"; that
  // was wrong, and stale stats reaching the status bar after a restart is what disproved it.
  unsigned long long epoch = 0;
  // GetSimLifecycle.lifecycle (blueprint clock ④, see §6). This is the sole completion signal the
  // main thread reconciles on (ReconcileSimState: COMPLETED@matching-epoch → kDone) and the sole
  // signal the poller self-pauses on. Carried on EVERY poll (not gated on snapshot generation, per
  // invariant I4), so the terminal COMPLETED frame durably carries the completion edge until the
  // main thread consumes it. 1.5 removed the has_valid_data + server_state side-signals it replaced.
  int lifecycle = LUMICE_LIFECYCLE_IDLE;
  // GetSimLifecycle.session_kind, carried beside the lifecycle on every poll: which kind of run
  // the server's current session is. The GUI's only read of it is Continue's gate — a render
  // accumulation can be continued, an analysis session's histogram cannot — and the server's own
  // answer is what that gate needs, since the panel's analysis intent is withdrawn by a Stop
  // while the session it started stays an analysis.
  int session_kind = LUMICE_SESSION_RENDER;
  LUMICE_RayCount stats_ray_seg_num = 0;
  LUMICE_RayCount stats_sim_ray_num = 0;
  // Sampling-density counters, carried in the same coherent bundle as the two above.
  LUMICE_RayCount stats_crystal_num = 0;
  LUMICE_RayCount stats_orientation_num = 0;
  // The lifecycle epoch the four stats fields above were actually produced under. Symmetric to
  // TexturePayload::payload_epoch: it may LAG the bundle epoch when the stats are carried forward
  // across a restart, and that lag is exactly the signal the consumer needs. The carrying
  // mechanism has changed since this was written — the server no longer keeps a mutable stats
  // cache, it publishes an immutable result frame — but the conclusion has not: ServerImpl::Stop
  // clears the dirty/consumed flags and leaves the published frame alone, and only a completed
  // snapshot pass ever replaces that frame, so the previous run's stats stay readable until the
  // new run produces its first batch (doc/rendering/accumulator-consumer-architecture.md §3.1). The bundle
  // epoch advances immediately, so without this stamp a carried-forward value is
  // indistinguishable from a freshly produced one and the previous run's ray/crystal/sampling
  // counts reappear on the status bar. Consumed via ShouldApplyStats.
  unsigned long long stats_epoch = 0;
  // Display payload: shared, immutable. Null / carried-forward on sparse / gate-rejected /
  // invalidated polls.
  std::shared_ptr<const TexturePayload> payload;
  // Bumped on each fresh texture materialization; kept unchanged on carry-forward. The consumer
  // dedups on serial (exact-once upload) instead of the old swap-reset, because immutable reads
  // are non-destructive (§5.3).
  unsigned long long texture_serial = 0;
  // Descriptive bit: did THIS poll just materialize a texture? Behavior-equivalent / observable;
  // the actual upload gate is driven by texture_serial dedup (§5), not this flag.
  bool has_new_texture = false;
  // The raypath analysis result, when the server is in an analysis session (lumice_engine.h "Raypath
  // Analysis Run"). Read off the SAME frame as everything above, materialized only when its
  // snapshot_generation differs from the last one materialized, and otherwise carried forward
  // like `payload` — so the main thread sees one immutable object per new result and dedups on
  // its generation (AdoptAnalysisSnapshot). Identity and echo fields
  // only — the entries are the main thread's to read, under the symmetry it chooses
  // (presenter::AnalysisList::RefreshEntries). Null until the first analysis frame; kept across a later render
  // commit, whose frames carry no histogram, so the list stays readable while the user re-runs
  // the scene they just edited from it.
  std::shared_ptr<const presenter::AnalysisListPayload> analysis;
};

}  // namespace lumice::gui
#endif
