#include <gtest/gtest.h>

#include <cmath>
#include <limits>

#include "support/gui/fake_engine_session.hpp"

namespace lumice::test {
namespace {

using Session = gui::RenderSessionPresenter;
using Intent = gui::RunIntent;
using State = Session::SimState;
using Command = FakeEngineSession::Command;

class RenderSessionPresenter : public ::testing::Test {
 protected:
  gui::SceneDocument document;
  Session session;
  FakeEngineSession engine;

  void Run(bool rebuild = false) { session.Run(engine, document, rebuild); }
  void Finish() {
    engine.Publish(session.committed_epoch, LUMICE_LIFECYCLE_COMPLETED);
    engine.Observe(session);
  }
  void Upload(unsigned long long serial = 1, float intensity = 2) {
    engine.Publish(session.committed_epoch);
    engine.Texture(session.committed_epoch, serial, intensity);
    session.CompleteUpload(*engine.snapshot, false, true);
  }
};

TEST_F(RenderSessionPresenter, RunRebuildOrdersCommandsAndUsesEngineEpoch) {
  engine.commit = { LUMICE_OK, false, 19 };
  session.stats_sim_ray_num = 500;
  Run(true);
  EXPECT_EQ(engine.commands,
            (std::vector<Command>{ Command::kPause, Command::kCommit, Command::kStart, Command::kRestart }));
  EXPECT_EQ(session.committed_epoch, 19u);
  EXPECT_EQ(session.run_intent, Intent::kRunning);
  EXPECT_TRUE(session.last_committed_state);
  EXPECT_EQ(session.stats_sim_ray_num, 0u);
  engine.Observe(session);
  EXPECT_EQ(session.sim_state, State::kSimulating);
}

TEST_F(RenderSessionPresenter, ReuseKeepsPixelsButResetsCountsAndUnexpectedRebuildRebinds) {
  Run();
  Upload();
  session.stats_sim_ray_num = 50;
  engine.commands.clear();
  engine.commit.epoch = 2;
  Run();
  EXPECT_EQ(engine.commands, (std::vector<Command>{ Command::kCommit, Command::kRestart }));
  EXPECT_EQ(session.snapshot_intensity, 2);
  EXPECT_EQ(session.last_uploaded_texture_serial, 1u);
  EXPECT_EQ(session.stats_sim_ray_num, 0u);
  engine.commands.clear();
  engine.commit.reused = false;
  Run();
  EXPECT_EQ(engine.commands,
            (std::vector<Command>{ Command::kCommit, Command::kPause, Command::kStart, Command::kRestart }));
}

TEST_F(RenderSessionPresenter, FailedCommitRestoresPollingWithoutChangingAcceptedSession) {
  Run();
  Finish();
  Upload();
  const auto anchor = session.p99_raw_y;
  document.sun.altitude += 5;
  engine.commit = { LUMICE_ERR_INVALID_VALUE, false, 99 };
  engine.commands.clear();
  const auto result = session.Run(engine, document, true);
  EXPECT_NE(result.error, LUMICE_OK);
  EXPECT_EQ(engine.commands, (std::vector<Command>{ Command::kPause, Command::kCommit, Command::kRestart }));
  EXPECT_EQ(session.committed_epoch, 1u);
  EXPECT_EQ(session.run_intent, Intent::kRunCompleted);
  EXPECT_NE(session.last_committed_state->sun.altitude, document.sun.altitude);
  EXPECT_EQ(session.p99_raw_y, anchor);
}

TEST_F(RenderSessionPresenter, CompletionNeedsFreshValidEpochNotStatsOrTexture) {
  Run();
  for (uint64_t epoch : { 0u, 2u }) {
    engine.Publish(epoch, LUMICE_LIFECYCLE_COMPLETED);
    engine.Observe(session);
    EXPECT_EQ(session.sim_state, State::kSimulating);
    EXPECT_EQ(session.run_intent, Intent::kRunning);
  }
  engine.Publish(1, LUMICE_LIFECYCLE_COMPLETED).valid = false;
  engine.Observe(session);
  EXPECT_EQ(session.sim_state, State::kSimulating);
  Finish();  // zero output is still a completed run
  EXPECT_EQ(session.sim_state, State::kDone);
  EXPECT_EQ(session.run_intent, Intent::kRunCompleted);
  engine.snapshot->valid = false;
  engine.Observe(session);
  EXPECT_EQ(session.sim_state, State::kDone);
  session.MarkDirty();
  engine.Observe(session);
  EXPECT_EQ(session.sim_state, State::kModified);
  engine.commit.epoch = 2;
  Run();
  engine.Observe(session);
  EXPECT_EQ(session.sim_state, State::kSimulating);
}

TEST_F(RenderSessionPresenter, StopIsImmediateIdempotentAndDrainsBeforeTerminalNextFrame) {
  Run();
  engine.commands.clear();
  EXPECT_TRUE(session.RequestStop(engine));
  EXPECT_FALSE(session.RequestStop(engine));
  EXPECT_EQ(engine.commands, (std::vector<Command>{ Command::kStop }));
  EXPECT_EQ(session.run_intent, Intent::kStopping);
  session.MarkDirty();
  engine.Observe(session);
  EXPECT_EQ(session.sim_state, State::kStopping);
  engine.stop_inflight = false;
  engine.Observe(session);
  EXPECT_EQ(session.sim_state, State::kStopping);
  EXPECT_EQ(session.run_intent, Intent::kStopped);
  engine.Observe(session);
  EXPECT_EQ(session.sim_state, State::kModified);
}

TEST_F(RenderSessionPresenter, ContinueUpdatesOnlyBudgetAndKeepsPrefixDisplayAndStats) {
  Run();
  Upload();
  Finish();
  session.stats_sim_ray_num = 500;
  session.display_epoch_floor = 1;
  document.sim.infinite = false;
  document.sim.ray_num_millions = 0.25f;
  EXPECT_TRUE(gui::MatchesCommitExceptRayBudget(document, session));
  engine.commands.clear();
  EXPECT_TRUE(session.Continue(engine, document));
  EXPECT_EQ(engine.commands, (std::vector<Command>{ Command::kContinue, Command::kRestart }));
  EXPECT_FALSE(engine.continued_infinite);
  EXPECT_EQ(engine.continued_rays, 250000u);
  EXPECT_EQ(session.committed_epoch, 2u);
  EXPECT_EQ(session.stats_sim_ray_num, 500u);
  EXPECT_EQ(session.display_epoch_floor, 1u);
  EXPECT_EQ(session.snapshot_intensity, 2);
  EXPECT_EQ(session.last_committed_state->sim.ray_num_millions, 0.25f);
  engine.continuation.error = LUMICE_ERR_INVALID_VALUE;
  EXPECT_FALSE(session.Continue(engine, document));
  EXPECT_EQ(session.committed_epoch, 2u);
  engine.continuation.error = LUMICE_OK;
  document.sim.infinite = true;
  EXPECT_TRUE(session.Continue(engine, document));
  EXPECT_TRUE(engine.continued_infinite);
  EXPECT_EQ(engine.continued_rays, 0u);
}

TEST_F(RenderSessionPresenter, HardEditFencesLateFramesWithoutBlankingAndSoftEditCarriesForward) {
  Run();
  Upload();
  const auto anchor = session.p99_raw_y;
  session.MarkDirty();
  engine.Texture(1, 2);
  EXPECT_TRUE(session.UploadRequested(*engine.snapshot, false));
  session.MarkStructHardDirty();
  EXPECT_EQ(session.display_epoch_floor, 1u);
  EXPECT_EQ(session.snapshot_intensity, 2);
  EXPECT_EQ(session.p99_raw_y, anchor);
  EXPECT_FALSE(session.UploadRequested(*engine.snapshot, false));
  engine.commit.epoch = 2;
  Run();
  EXPECT_FALSE(session.UploadRequested(*engine.snapshot, false));
  // The bundle can already name the new Run while it still carries old pixels.
  engine.Publish(2);
  engine.Texture(1, 3)->is_composite = true;
  EXPECT_FALSE(session.UploadRequested(*engine.snapshot, true));
  session.RetainPending(*engine.snapshot);
  EXPECT_FALSE(session.retained.pending);
  engine.Texture(2, 3, 0);  // all rays filtered: the accepted terminal frame really is black
  EXPECT_TRUE(session.UploadRequested(*engine.snapshot, false));
  session.CompleteUpload(*engine.snapshot, false, true);
  EXPECT_EQ(session.snapshot_intensity, 0);
  EXPECT_EQ(session.ev_auto, 0);
}

TEST_F(RenderSessionPresenter, ColdAndSparsePollsKeepAcceptedFrameAndSerialIsExactOnce) {
  Run();
  engine.Publish(1);
  EXPECT_FALSE(session.UploadRequested(*engine.snapshot, false));
  auto payload = engine.Texture(1, 1, 0);
  payload->texture_ray_count = 0;
  EXPECT_FALSE(session.UploadRequested(*engine.snapshot, false));
  payload->snapshot_intensity = 2;
  EXPECT_TRUE(session.UploadRequested(*engine.snapshot, false));
  session.CompleteUpload(*engine.snapshot, false, true);
  EXPECT_FALSE(session.UploadRequested(*engine.snapshot, false));
  EXPECT_EQ(session.texture_upload_count, 1u);
  engine.Publish(1);
  EXPECT_FALSE(session.UploadRequested(*engine.snapshot, false));
  EXPECT_EQ(session.snapshot_intensity, 2);
}

TEST_F(RenderSessionPresenter, StatsUseTheirOwnEpochAndNeverTheCarriedBundleStamp) {
  Run();
  auto& snap = engine.Publish(1);
  snap.stats_epoch = 0;
  snap.stats_sim_ray_num = 999;
  engine.Observe(session);
  EXPECT_EQ(session.stats_sim_ray_num, 0u);
  snap.stats_epoch = 1;
  snap.stats_sim_ray_num = 10;
  snap.stats_ray_seg_num = 20;
  snap.stats_crystal_num = 3;
  snap.stats_orientation_num = 4;
  engine.Observe(session);
  EXPECT_EQ(session.stats_sim_ray_num, 10u);
  EXPECT_EQ(session.stats_ray_seg_num, 20u);
  EXPECT_EQ(session.stats_crystal_num, 3u);
  EXPECT_EQ(session.stats_orientation_num, 4u);
  snap.stats_sim_ray_num = 0;
  engine.Observe(session);
  EXPECT_EQ(session.stats_sim_ray_num, 10u);
}

TEST_F(RenderSessionPresenter, UploadFailureDoesNotCommitDisplayAndLatchesAcrossNewSerials) {
  Run();
  Upload();
  auto payload = engine.Texture(1, 2, 9);
  payload->anchor_l99_sky = 99;
  const auto ev = session.ev_auto;
  session.CompleteUpload(*engine.snapshot, false, false);
  EXPECT_EQ(session.last_uploaded_texture_serial, 1u);
  EXPECT_EQ(session.texture_upload_count, 1u);
  EXPECT_EQ(session.snapshot_intensity, 2);
  EXPECT_EQ(session.ev_auto, ev);
  engine.Texture(1, 3);
  EXPECT_FALSE(session.UploadRequested(*engine.snapshot, false));
  Finish();  // an OOM never blocks lifecycle completion
  EXPECT_EQ(session.sim_state, State::kDone);
  engine.commit.epoch = 2;
  Run();
  engine.Publish(2);
  engine.Texture(2, 4);
  EXPECT_TRUE(session.UploadRequested(*engine.snapshot, false));
  session.CompleteUpload(*engine.snapshot, false, true);
  EXPECT_FALSE(session.upload_latched);
  EXPECT_EQ(session.last_uploaded_texture_serial, 4u);
}

TEST_F(RenderSessionPresenter, AutoEvUsesServerSkyInSourceUnitsAndCompositeLaneAnchor) {
  Run();
  Upload();
  EXPECT_FLOAT_EQ(session.p99_raw_y, 0.5f);  // 4 sr^-1 times 0.125 sr
  const float target = std::pow((135.0f / 255 + 0.055f) / 1.055f, 2.4f);
  EXPECT_NEAR(session.ev_auto, std::log2(target / (0.5f / 2)), 1e-6f);
  EXPECT_EQ(session.snapshot_emitted_energy, 17);
  auto payload = engine.Texture(1, 2);
  payload->is_composite = true;
  payload->p99_y = 0.25f;
  session.CompleteUpload(*engine.snapshot, true, true);
  EXPECT_FLOAT_EQ(session.p99_raw_y, 0.25f);
  EXPECT_NEAR(session.ev_auto, std::log2(target / (0.25f / 2)), 1e-6f);
  // User changes mode without a new poll: same serial must upload the other representation.
  EXPECT_TRUE(session.UploadRequested(*engine.snapshot, false));
  session.CompleteUpload(*engine.snapshot, false, true);
  EXPECT_FALSE(session.UploadRequested(*engine.snapshot, false));
  EXPECT_TRUE(session.UploadRequested(*engine.snapshot, true));
}

TEST_F(RenderSessionPresenter, RevertRestoresConfigButPreservesViewGenerationAndAcceptedPixels) {
  EXPECT_FALSE(session.Revert(document));
  document.raypath_color.emplace_back();
  Run();
  Upload();
  Finish();
  const auto sun = document.sun;
  document.sun.altitude += 7;
  document.renderer.elevation = 30;
  document.renderer.exposure_offset = 2;
  document.renderer.background[0] = 0.8f;
  document.raypath_color[0].visible = false;
  engine.Tail(session, document);
  EXPECT_TRUE(session.dirty);
  EXPECT_TRUE(session.Revert(document));
  EXPECT_EQ(document.sun, sun);
  EXPECT_EQ(document.renderer.elevation, 30);
  EXPECT_EQ(document.renderer.exposure_offset, 2);
  EXPECT_NE(document.renderer.background[0], 0.8f);
  EXPECT_TRUE(document.raypath_color[0].visible);
  EXPECT_FALSE(session.last_pushed_display_state);
  EXPECT_EQ(session.committed_epoch, 1u);
  EXPECT_EQ(session.last_uploaded_texture_serial, 1u);
  EXPECT_EQ(session.snapshot_intensity, 2);
  engine.Observe(session);
  EXPECT_EQ(session.sim_state, State::kDone);
  engine.Tail(session, document);
  EXPECT_TRUE(engine.pushed_display->color_display[0].visible);
}

TEST_F(RenderSessionPresenter, FrameTailRoutesHardSoftDisplayAndViewIndependently) {
  document.raypath_color.emplace_back();
  Run();
  Finish();
  engine.Tail(session, document);
  engine.commands.clear();
  document.renderer.elevation = 20;
  document.renderer.exposure_offset = 1;
  document.renderer.ev_mode = 1;
  engine.Tail(session, document);
  EXPECT_TRUE(engine.commands.empty());
  EXPECT_FALSE(session.dirty);
  document.sun.altitude += 5;
  document.raypath_color[0].color[0] = 0.3f;
  engine.Tail(session, document);
  EXPECT_TRUE(session.dirty);
  EXPECT_EQ(session.display_epoch_floor, 0u);
  EXPECT_EQ(engine.commands, (std::vector<Command>{ Command::kDisplay }));
  EXPECT_EQ(session.run_intent, Intent::kRunCompleted);
  document.raypath_color[0].combine = 1;
  engine.Tail(session, document);
  EXPECT_EQ(session.display_epoch_floor, session.committed_epoch);
}

TEST_F(RenderSessionPresenter, DisplayPushRetriesAfterCalibrationOrStopAndSettlingSkipsCardinalityMismatch) {
  document.raypath_color.emplace_back();
  Run();
  Finish();
  engine.display_succeeds = false;  // real adapter refuses while calibration / Stop holds the server
  engine.Tail(session, document);
  EXPECT_FALSE(session.last_pushed_display_state);
  EXPECT_EQ(session.run_intent, Intent::kRunCompleted);
  engine.display_succeeds = true;
  engine.Tail(session, document);
  ASSERT_TRUE(session.last_pushed_display_state);
  engine.commands.clear();
  engine.Tail(session, document);
  EXPECT_TRUE(engine.commands.empty());
  document.raypath_color.emplace_back();
  engine.Tail(session, document);
  EXPECT_TRUE(engine.commands.empty());
  Run();  // new commit invalidates the old cardinality baseline
  engine.Tail(session, document);
  ASSERT_TRUE(engine.pushed_display);
  EXPECT_EQ(engine.pushed_display->color_display.size(), 2u);
}

TEST_F(RenderSessionPresenter, AnalysisObservationRetiresLegacyDisplayUntilANewerRenderCommit) {
  document.raypath_color.emplace_back();
  Run();
  Finish();
  engine.Tail(session, document);
  ASSERT_TRUE(session.last_pushed_display_state);
  engine.Publish(2).session_kind = LUMICE_SESSION_ANALYSIS;
  engine.Observe(session);
  EXPECT_FALSE(session.LiveCommitConfig());
  EXPECT_FALSE(session.last_pushed_display_state);
  engine.commands.clear();
  engine.Publish(1);  // Late render observation cannot resurrect its former consumer.
  engine.Observe(session);
  document.raypath_color.front().visible = false;
  engine.Tail(session, document);
  EXPECT_FALSE(session.Continue(engine, document));
  EXPECT_TRUE(engine.commands.empty());
  EXPECT_TRUE(session.Revert(document));
  EXPECT_FALSE(session.LiveCommitConfig());
  engine.commit.epoch = 3;
  Run(true);
  engine.Publish(2).session_kind = LUMICE_SESSION_ANALYSIS;
  engine.Observe(session);
  EXPECT_TRUE(session.LiveCommitConfig());
  engine.Tail(session, document);
  EXPECT_TRUE(session.last_pushed_display_state);
}

TEST_F(RenderSessionPresenter, DocumentSwitchAndBackendSwapDropOldEpochSpaceAndRearmUpload) {
  Run();
  Upload();
  session.MarkStructHardDirty();
  session.CompleteUpload(*engine.snapshot, false, false);
  session.ResetDisplayGenerationForBackendSwap();
  EXPECT_EQ(session.committed_epoch, 0u);
  EXPECT_EQ(session.display_epoch_floor, 0u);
  EXPECT_EQ(session.last_uploaded_texture_serial, 0u);
  EXPECT_FALSE(session.upload_latched);
  EXPECT_EQ(session.snapshot_intensity, 0);
  session.ResetDocument(&document, false);
  engine.Observe(session);
  EXPECT_EQ(session.sim_state, State::kDone);
  EXPECT_EQ(session.run_intent, Intent::kLoaded);
  EXPECT_TRUE(session.last_committed_state);
  EXPECT_FALSE(gui::MatchesCommitExceptRayBudget(document, session));
  EXPECT_FALSE(session.Continue(engine, document));
  EXPECT_FALSE(session.retained.accepted);
  session.ResetDocument(nullptr, false);
  engine.Observe(session);
  EXPECT_EQ(session.sim_state, State::kIdle);
}

TEST_F(RenderSessionPresenter, DocumentResetSeparatesImportedUnsavedStatusFromBakedResultPresence) {
  Run();
  Upload();
  Finish();
  session.ResetDocument(nullptr, true);  // JSON import is a new unsaved document, without a result.
  engine.Observe(session);
  EXPECT_TRUE(session.dirty);
  EXPECT_EQ(session.sim_state, State::kIdle);
  EXPECT_FALSE(session.last_committed_state);
  EXPECT_FALSE(session.retained.accepted);
  document.raypath_color.emplace_back();
  session.ResetDocument(&document, false);  // Saved baked document has a result, but no unsaved edit.
  engine.Observe(session);
  EXPECT_FALSE(session.dirty);
  EXPECT_EQ(session.sim_state, State::kDone);
  engine.commands.clear();
  document.raypath_color.front().visible = false;
  engine.Tail(session, document);
  EXPECT_TRUE(engine.commands.empty());
  EXPECT_FALSE(session.dirty);
  session.ResetDocument(nullptr, false);  // New / saved blank document.
  engine.Observe(session);
  EXPECT_FALSE(session.dirty);
  EXPECT_EQ(session.sim_state, State::kIdle);
}

TEST_F(RenderSessionPresenter, RetentionTracksNewestFailedSourceButNeverReplacesAcceptedUntilSuccess) {
  Run();
  Upload();
  const auto accepted = session.retained.accepted;
  engine.Texture(1, 2, 7);
  session.CompleteUpload(*engine.snapshot, false, false);
  const auto first_failure = session.retained.pending;
  EXPECT_EQ(session.retained.accepted, accepted);
  engine.Texture(1, 3, 9);
  session.RetainPending(*engine.snapshot);
  EXPECT_NE(session.retained.pending, first_failure);
  EXPECT_EQ(session.retained.pending_serial, 3u);
  EXPECT_EQ(session.retained.pending->snapshot_intensity, 9);
  EXPECT_EQ(session.snapshot_intensity, 2);
  session.CompleteUpload(*engine.snapshot, false, true);  // explicit Retry's acknowledgement
  EXPECT_EQ(session.retained.accepted, engine.snapshot->payload);
  EXPECT_FALSE(session.retained.pending);
  EXPECT_EQ(session.retained.pending_serial, 0u);
  EXPECT_EQ(session.snapshot_intensity, 9);
  engine.Texture(1, 4);
  session.CompleteUpload(*engine.snapshot, false, false);
  engine.commit.epoch = 2;
  Run();
  EXPECT_FALSE(session.retained.pending);                       // a new run cannot retry the failed old generation
  EXPECT_EQ(session.retained.accepted->snapshot_intensity, 9);  // anti-flicker carry-forward
  session.ResetDocument(nullptr, false);
  EXPECT_FALSE(session.retained.accepted);
  EXPECT_FALSE(session.retained.pending);
}

TEST_F(RenderSessionPresenter, EveryDisplayEditPushesExactlyOnceWithoutRestartingCompletedRun) {
  document.raypath_color.emplace_back();
  Run();
  Finish();
  engine.Tail(session, document);
  for (int edit = 0; edit < 5; ++edit) {
    SCOPED_TRACE(edit);
    auto& color = document.raypath_color[0];
    switch (edit) {
      case 0:
        color.color[0] = 0.3f;
        break;
      case 1:
        color.visible = !color.visible;
        break;
      case 2:
        color.solo = !color.solo;
        break;
      case 3:
        ++color.z_order;
        break;
      case 4:
        ++document.raypath_color_mode;
        break;
    }
    engine.commands.clear();
    engine.Tail(session, document);
    engine.Tail(session, document);
    engine.snapshot->valid = false;
    engine.Observe(session);
    EXPECT_EQ(engine.commands, (std::vector<Command>{ Command::kDisplay }));
    EXPECT_EQ(session.sim_state, State::kDone);
    EXPECT_EQ(session.run_intent, Intent::kRunCompleted);
    EXPECT_EQ(session.committed_epoch, 1u);
    EXPECT_FALSE(session.dirty);
  }
}

TEST_F(RenderSessionPresenter, AutoCommitGateUsesInjectedTimeAndRearmsForEachEpoch) {
  EXPECT_TRUE(session.DeferAutoCommit(false, 0, LUMICE_LIFECYCLE_RUNNING, 0, 100, 500));
  EXPECT_TRUE(session.DeferAutoCommit(false, 0, LUMICE_LIFECYCLE_RUNNING, 0, 599, 500));
  EXPECT_FALSE(session.DeferAutoCommit(false, 0, LUMICE_LIFECYCLE_RUNNING, 0, 600, 500));
  EXPECT_TRUE(session.DeferAutoCommit(false, 1, LUMICE_LIFECYCLE_RUNNING, 0, 601, 500));
  EXPECT_FALSE(session.DeferAutoCommit(true, 1, LUMICE_LIFECYCLE_RUNNING, 0, 602, 500));
  EXPECT_FALSE(session.DeferAutoCommit(false, 1, LUMICE_LIFECYCLE_RUNNING, 1, 603, 500));
  EXPECT_FALSE(session.DeferAutoCommit(false, 1, LUMICE_LIFECYCLE_COMPLETED, 0, 604, 500));
  session.ResetDocument(nullptr, false);
  EXPECT_TRUE(session.DeferAutoCommit(false, 1, LUMICE_LIFECYCLE_RUNNING, 0, 10000, 500));
}

TEST_F(RenderSessionPresenter, CalibrationUsesInjectedDurationAndNoPreviewLifecycle) {
  EXPECT_EQ(Session::CalibrationThreshold(100000, 100, 50, 5000), 20000u);
  EXPECT_EQ(Session::CalibrationThreshold(100000, 2000, 50, 5000), 5000u);
  EXPECT_FALSE(Session::CalibrationThreshold(0, 100, 50, 5000));
  EXPECT_FALSE(Session::CalibrationThreshold(100, 0, 50, 5000));
  EXPECT_FALSE(Session::CalibrationThreshold(100, std::numeric_limits<double>::infinity(), 50, 5000));
  EXPECT_EQ(session.run_intent, Intent::kNone);
  EXPECT_EQ(session.committed_epoch, 0u);
  EXPECT_TRUE(engine.commands.empty());
}

}  // namespace
}  // namespace lumice::test
