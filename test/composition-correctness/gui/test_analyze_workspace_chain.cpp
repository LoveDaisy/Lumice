#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "gui/analyze_runtime.hpp"
#include "gui/analyze_workspace.hpp"
#include "gui/file_io.hpp"
#include "gui/gui_state.hpp"
#include "gui/raypath_segments.hpp"
#include "gui/server_poller.hpp"
#include "gui/sim_state_rules.hpp"
#include "include/lumice_scene.h"
#include "support/gui/gui_test_harness.hpp"
#include "support/scene_json_helpers.hpp"

namespace {
namespace gui = lumice::gui;
namespace pres = lumice::presenter;
constexpr double kPi = 3.14159265358979323846;

LUMICE_RaypathHistogramEntry PathRow(const char* label = "C0:3-5", int core = 0,
                                     std::initializer_list<int> faces = { 3, 5 }) {
  LUMICE_RaypathHistogramEntry row{};
  std::snprintf(row.display, sizeof(row.display), "%s", label);
  row.chain_len = 1;
  row.chain[0].crystal_id = core;
  row.chain[0].segment_len = static_cast<int>(faces.size());
  std::copy(faces.begin(), faces.end(), row.chain[0].segment);
  row.energy = 60;
  row.count = 100;
  row.error_bound = 5;
  return row;
}

std::shared_ptr<pres::AnalysisListPayload> Result(std::vector<LUMICE_RaypathHistogramEntry> rows = { PathRow() },
                                                  unsigned long long generation = 12) {
  auto payload = std::make_shared<pres::AnalysisListPayload>();
  payload->info.present = 1;
  payload->info.roi_mode = LUMICE_RAYPATH_ROI_FULL_SKY;
  payload->info.snapshot_generation = generation;
  payload->info.entry_count = static_cast<int>(rows.size());
  payload->entries_symmetry = 7;
  payload->entries = std::move(rows);
  return payload;
}

// First-reference ids intentionally disagree with pool ids, and a pool crystal is
// unused. Both frozen inspection and the document write must traverse this map.
gui::GuiState Scene() {
  gui::GuiState state;
  gui::CrystalConfig unused;
  unused.name = "Unreferenced";
  unused.height = 9;
  gui::CrystalConfig column;
  column.name = "Second referenced";
  column.height = 2.5f;
  gui::CrystalConfig plate;
  plate.name = "First referenced";
  plate.height = { gui::ShapeDistType::kGauss, 0.35f, 0.08f };
  plate.azimuth = { gui::AxisDistType::kUniform, 15, 360 };
  plate.zenith = { gui::AxisDistType::kGauss, 0, 0 };
  plate.roll = { gui::AxisDistType::kUniform, -10, 360 };
  plate.axis_preset = gui::AxisPreset::kPlate;
  for (int i = 0; i < 6; ++i) {
    plate.face_distance[i] = { gui::ShapeDistType::kGauss, 1.0f + i * 0.02f, 0.05f };
  }
  state.crystals = { unused, column, plate };
  state.layers = { gui::Layer{ 0.2f, { gui::EntryCard{ 2 }, gui::EntryCard{ 1 } } },
                   gui::Layer{ 0, { gui::EntryCard{ 2 } } } };
  state.sun.altitude = 23;
  state.filters.clear();
  return state;
}

bool Capture(gui::GuiState& state, const std::shared_ptr<const pres::AnalysisListPayload>& payload = Result()) {
  gui::CaptureAnalysisScene(state, state.analysis.list.BuildRequest());
  state.analysis.started = false;
  return gui::AdoptAnalysisSnapshot(state, payload) && state.analysis.list.ApplyRead(state.analysis.list.Payload());
}

gui::FilterConfig Filter(const char* name, int action, std::initializer_list<const char*> rows) {
  gui::FilterConfig filter;
  filter.name = name;
  filter.action = action;
  for (const auto* row : rows) {
    filter.param.push_back({ row, gui::ParseSummandText(row) });
  }
  return filter;
}

std::string ExportedJson(const gui::GuiState& state) {
  const auto scene = gui::BuildScene(state, gui::SceneIntent::kJsonExport);
  if (!scene) {
    return {};
  }
  size_t required = 0;
  if (LUMICE_SceneToJson(scene.get(), nullptr, 0, &required) != LUMICE_OK || required == 0) {
    return {};
  }
  std::vector<char> buffer(required + 1);
  if (LUMICE_SceneToJson(scene.get(), buffer.data(), buffer.size(), &required) != LUMICE_OK) {
    return {};
  }
  return buffer.data();
}

double CsvMetadataNumber(const std::string& csv, const std::string& key) {
  const std::string prefix = "# " + key + ": ";
  const auto position = csv.find(prefix);
  EXPECT_NE(position, std::string::npos);
  return position == std::string::npos ? std::numeric_limits<double>::quiet_NaN() :
                                         std::stod(csv.substr(position + prefix.size()));
}

// Trace only the host's literal input, without the runtime's sphere/profile workers.
LUMICE_ErrorCode TraceSelectedPath(gui::GuiState& state, const char* label, pres::CurveSet& curves) {
  state.analysis.list.Select(label);
  std::string reason;
  const auto input = gui::AnalysisInspectorInput(state, reason);
  if (!input) {
    ADD_FAILURE() << reason;
    return LUMICE_ERR_INVALID_VALUE;
  }
  pres::AnalyzeViewModel model;
  model.SetRecommendation(input->law);
  LUMICE_AnalyzeManifold manifold{};
  const auto error = model.Manifold(manifold);
  return error == LUMICE_OK ? pres::TracePhysicalClass(input->ensemble, input->shape, input->faces, 0,
                                                       input->refractive_index, input->sun.data(), manifold, curves) :
                              error;
}

class AnalyzeWorkspaceChain : public ::testing::Test {
 protected:
  void TearDown() override { gui::ResetAnalyzeWorkspace(false); }
};

// Controlled producer/drain/read boundaries exercise the same adapter called by
// SyncFromPoller. Actual widget admission and real servers are covered with frames.
struct ControlledAnalysisSource : gui::AnalysisRunSource {
  std::optional<LUMICE_DrainResult> drain = LUMICE_DrainResult{ 40, 41 };
  std::shared_ptr<const pres::AnalysisListPayload> result;
  std::function<void()> during_read;
  int reads = 0;
  int drains = 0;
  std::optional<LUMICE_DrainResult> Drain() override {
    ++drains;
    return drain;
  }
  std::shared_ptr<const pres::AnalysisListPayload> Read() override {
    ++reads;
    if (during_read) {
      during_read();
    }
    return result;
  }
};

std::shared_ptr<const pres::AnalysisListPayload> SettlementRows(unsigned long long generation, bool extra = false) {
  auto result = std::make_shared<pres::AnalysisListPayload>();
  result->info.present = 1;
  result->info.snapshot_generation = generation;
  result->info.roi_mode = LUMICE_RAYPATH_ROI_FULL_SKY;
  LUMICE_RaypathHistogramEntry row{};
  std::snprintf(row.display, sizeof(row.display), "C0:3-5");
  row.count = 4;
  row.energy = 10;
  result->entries.push_back(row);
  if (extra) {
    std::snprintf(row.display, sizeof(row.display), "C0:3-6");
    row.energy = 5;
    result->entries.push_back(row);
  }
  result->literal_entries = result->entries;
  result->info.entry_count = static_cast<int>(result->entries.size());
  return result;
}

gui::PreviewSnapshot CompletedAnalysisObservation() {
  gui::PreviewSnapshot observation;
  observation.valid = true;
  observation.epoch = 41;
  observation.session_kind = LUMICE_SESSION_ANALYSIS;
  observation.lifecycle = LUMICE_LIFECYCLE_COMPLETED;
  return observation;
}

void BeginSettlement(gui::GuiState& state, bool lamp = false) {
  state.use_lamp = lamp;
  state.run_intent = gui::RunIntent::kLoaded;
  gui::CaptureAnalysisScene(state, state.analysis.list.BuildRequest(), {}, 41, 10);
}

TEST_F(AnalyzeWorkspaceChain, CompletionKeepsAdmissionClosedUntilMatchingDrainAndForcedFinalRead) {
  for (const bool lamp : { false, true }) {
    const auto check = [&] {
      auto state = Scene();
      BeginSettlement(state, lamp);
      auto observation = CompletedAnalysisObservation();
      auto& list = state.analysis.list;
      const auto partial = SettlementRows(11);
      ASSERT_TRUE(gui::AdoptAnalysisSnapshot(state, partial));
      ASSERT_TRUE(list.ApplyRead(list.Payload()));
      list.Select("C0:3-5");
      ControlledAnalysisSource source;
      // No new poll generation: final reading must bypass the partial-read cache.
      source.result = SettlementRows(11, true);
      EXPECT_FALSE(list.EntriesNeedRefresh());
      observation.valid = false;
      gui::SyncAnalysisRun(state, &observation, source);
      EXPECT_TRUE(state.analysis_run_in_progress);
      EXPECT_EQ(source.drains, 0);
      EXPECT_EQ(source.reads, 0);
      observation.valid = true;
      gui::SyncAnalysisRun(state, &observation, source);
      EXPECT_TRUE(state.analysis_run_in_progress);
      EXPECT_EQ(list.RunStatus(), pres::AnalysisRunStatus::kRunning);
      EXPECT_NE(list.Csv("undrained").find("# run_status: Discovery running"), std::string::npos);
      EXPECT_FALSE(gui::CanRunFromModal(true, gui::GuiState::SimState::kDone, state.analysis_run_in_progress));
      EXPECT_EQ(gui::WhyCannotContinue(true, gui::GuiState::SimState::kDone, state.analysis_run_in_progress,
                                       gui::RunIntent::kRunCompleted, false, true),
                gui::ContinueBlocker::kBusy);
      EXPECT_EQ(source.reads, 0);
      // A different epoch's drain cannot certify this capture.
      source.drain = LUMICE_DrainResult{ 40, 40 };
      gui::SyncAnalysisRun(state, &observation, source);
      EXPECT_TRUE(state.analysis_run_in_progress);
      EXPECT_EQ(source.reads, 0);
      state.sun.altitude += 3;  // Real edits remain pending across settlement.
      const auto edited = state.sun.altitude;
      source.drain = LUMICE_DrainResult{ 41, 41 };
      source.during_read = [&] {
        EXPECT_TRUE(state.analysis_run_in_progress);
        EXPECT_EQ(list.RunStatus(), pres::AnalysisRunStatus::kRunning);
      };
      gui::SyncAnalysisRun(state, &observation, source);
      EXPECT_EQ(source.reads, 1);
      EXPECT_FALSE(state.analysis_run_in_progress);
      EXPECT_FALSE(state.analysis.started);
      EXPECT_EQ(list.RunStatus(), pres::AnalysisRunStatus::kCompleted);
      ASSERT_EQ(list.Payload()->entries.size(), 2u);
      EXPECT_EQ(list.Payload()->literal_entries.size(), 2u);
      EXPECT_EQ(list.Selection(), std::optional<std::string>{ "C0:3-5" });
      EXPECT_NE(list.Csv("final").find("C0:3-6,"), std::string::npos);
      EXPECT_NE(list.Csv("final").find("# run_status: Discovery completed (list only)."), std::string::npos);
      EXPECT_TRUE(gui::CanRunFromModal(true, gui::GuiState::SimState::kDone, state.analysis_run_in_progress));
      EXPECT_EQ(state.sun.altitude, edited);
      observation.analysis = SettlementRows(99, true);
      source.result = observation.analysis;
      gui::SyncAnalysisRun(state, &observation, source);
      EXPECT_EQ(source.reads, 1) << "terminal results reject late polls";
      EXPECT_EQ(list.Payload()->info.snapshot_generation, 11u);
    };
    check();
  }
}

TEST_F(AnalyzeWorkspaceChain, FinalReadWithoutFirstPollCanCompleteEmptyOrReportUnavailable) {
  for (const bool empty : { false, true }) {
    const auto check = [&] {
      auto state = Scene();
      BeginSettlement(state, true);
      auto observation = CompletedAnalysisObservation();
      ControlledAnalysisSource source;
      source.drain = LUMICE_DrainResult{ 41, 41 };
      auto result = std::make_shared<pres::AnalysisListPayload>(*SettlementRows(12));
      if (empty) {
        result->entries.clear();
        result->literal_entries.clear();
        result->info.entry_count = 0;
      }
      source.result = result;
      gui::SyncAnalysisRun(state, &observation, source);
      EXPECT_FALSE(state.analysis_run_in_progress);
      EXPECT_EQ(state.analysis.list.RunStatus(), pres::AnalysisRunStatus::kCompleted);
      ASSERT_TRUE(state.analysis.list.Payload());
      EXPECT_EQ(state.analysis.list.Payload()->entries.size(), empty ? 0u : 1u);
    };
    check();
  }
  for (const bool drain_error : { false, true }) {
    const auto check = [&] {
      auto state = Scene();
      BeginSettlement(state);
      auto observation = CompletedAnalysisObservation();
      ControlledAnalysisSource source;
      source.drain = drain_error ? std::nullopt : std::optional<LUMICE_DrainResult>{ { 41, 41 } };
      gui::SyncAnalysisRun(state, &observation, source);
      EXPECT_FALSE(state.analysis_run_in_progress);
      EXPECT_FALSE(state.analysis.list.Payload());
      EXPECT_EQ(state.analysis.list.RunStatus(), pres::AnalysisRunStatus::kFailed);
      EXPECT_NE(
          state.analysis.list.Csv("failed").find("# run_status: Discovery final read failed: no result available."),
          std::string::npos);
      EXPECT_TRUE(gui::CanRunFromModal(true, gui::GuiState::SimState::kDone, state.analysis_run_in_progress));
      EXPECT_EQ(source.reads, drain_error ? 0 : 1);
    };
    check();
  }
}

TEST_F(AnalyzeWorkspaceChain, FailedOrRetiredFinalReadsPreserveSuccessfulPartialRecordsAndSelection) {
  for (const auto final :
       { std::shared_ptr<const pres::AnalysisListPayload>{}, SettlementRows(10), SettlementRows(11) }) {
    const auto check = [&] {
      auto state = Scene();
      BeginSettlement(state);
      auto& list = state.analysis.list;
      ASSERT_TRUE(gui::AdoptAnalysisSnapshot(state, SettlementRows(12, true)));
      const auto held = list.Payload();
      list.Select("C0:3-5");
      auto observation = CompletedAnalysisObservation();
      ControlledAnalysisSource source;
      source.drain = LUMICE_DrainResult{ 41, 41 };
      source.result = final;
      gui::SyncAnalysisRun(state, &observation, source);
      EXPECT_FALSE(state.analysis_run_in_progress);
      EXPECT_EQ(list.RunStatus(), pres::AnalysisRunStatus::kFailed);
      EXPECT_EQ(list.Payload(), held);
      EXPECT_TRUE(list.Selection());
      EXPECT_NE(list.Csv("failed").find("C0:3-6,"), std::string::npos);
      EXPECT_NE(list.Csv("failed").find("final read failed: last partial results retained"), std::string::npos);
      source.result = SettlementRows(99);
      observation.analysis = source.result;
      gui::SyncAnalysisRun(state, &observation, source);
      EXPECT_EQ(list.Payload(), held);
      EXPECT_EQ(source.reads, 1);
    };
    check();
  }
}

TEST_F(AnalyzeWorkspaceChain, OldObservationsAreIgnoredAndReplacementTerminatesWithoutAdoptingItsData) {
  for (const int replacement : { 0, 1, 2 }) {
    const auto check = [&] {
      auto state = Scene();
      BeginSettlement(state);
      auto& list = state.analysis.list;
      ASSERT_TRUE(gui::AdoptAnalysisSnapshot(state, SettlementRows(11)));
      const auto held = list.Payload();
      list.Select("C0:3-5");
      auto observation = CompletedAnalysisObservation();
      observation.analysis = SettlementRows(99);
      ControlledAnalysisSource source;
      source.result = observation.analysis;
      --observation.epoch;
      gui::SyncAnalysisRun(state, &observation, source);
      EXPECT_EQ(source.reads, 0);
      EXPECT_EQ(source.drains, 0);
      EXPECT_TRUE(state.analysis_run_in_progress);
      EXPECT_EQ(list.Payload(), held);
      observation.epoch = 41;
      if (replacement == 0) {
        source.drain = LUMICE_DrainResult{ 41, 42 };
      } else if (replacement == 1) {
        observation.session_kind = LUMICE_SESSION_RENDER;
      } else {
        observation.epoch = 42;
      }
      gui::SyncAnalysisRun(state, &observation, source);
      EXPECT_FALSE(state.analysis_run_in_progress);
      EXPECT_EQ(list.RunStatus(), pres::AnalysisRunStatus::kInterrupted);
      EXPECT_EQ(list.Payload(), held);
      EXPECT_TRUE(list.Selection());
      EXPECT_NE(list.Csv("replaced").find("interrupted by a replacement run"), std::string::npos);
      EXPECT_EQ(source.reads, 0);
    };
    check();
  }
}

TEST_F(AnalyzeWorkspaceChain, StoppingKeepsAdmissionClosedAndSettlesOnlyTheExplicitFinalPartialRead) {
  auto state = Scene();
  BeginSettlement(state);
  state.analysis.started = false;
  state.analysis.list.SetRunStatus(pres::AnalysisRunStatus::kStopping);
  auto observation = CompletedAnalysisObservation();
  ControlledAnalysisSource source;
  source.drain = LUMICE_DrainResult{ 41, 41 };
  source.result = SettlementRows(12);
  gui::SyncAnalysisRun(state, &observation, source);
  EXPECT_TRUE(state.analysis_run_in_progress);
  EXPECT_EQ(source.reads, 0);
  gui::FinishAnalysisRun(state, source.Read(), true);
  EXPECT_FALSE(state.analysis_run_in_progress);
  EXPECT_EQ(state.analysis.list.RunStatus(), pres::AnalysisRunStatus::kStopped);
  EXPECT_STREQ(state.analysis.list.RunStatusText(), "Discovery stopped: partial results.");
  EXPECT_TRUE(gui::CanRunFromModal(true, gui::GuiState::SimState::kDone, state.analysis_run_in_progress));
  EXPECT_NE(state.analysis.list.Csv("stopped").find("# run_status: Discovery stopped: partial results."),
            std::string::npos);
  const auto held = state.analysis.list.Payload();
  observation.analysis = SettlementRows(99);
  gui::SyncAnalysisRun(state, &observation, source);
  EXPECT_EQ(state.analysis.list.Payload(), held);
}

TEST_F(AnalyzeWorkspaceChain, SuccessfulAbsentReadIsDistinctFromReadFailure) {
  const auto destroy = [](LUMICE_Server* server) { LUMICE_DestroyServer(server); };
  const std::unique_ptr<LUMICE_Server, decltype(destroy)> server(LUMICE_CreateServer(), destroy);
  ASSERT_TRUE(server);
  for (const bool lamp : { false, true }) {
    const auto check = [&] {
      auto state = Scene();
      BeginSettlement(state, lamp);
      auto& list = state.analysis.list;
      // A new server exposes the same present=0 frame contract as a run stopped
      // before its first consumed batch, without relying on thread scheduling.
      const auto absent = list.ReadEntries(server.get(), {});
      ASSERT_TRUE(absent);
      EXPECT_FALSE(absent->info.present);
      EXPECT_TRUE(absent->entries.empty());
      EXPECT_TRUE(absent->literal_entries.empty());
      EXPECT_FALSE(list.ReadEntries(nullptr, {}));
      ASSERT_TRUE(list.Adopt(SettlementRows(12)));
      const auto held = list.Payload();
      EXPECT_FALSE(list.ApplyRead(absent));
      EXPECT_FALSE(list.RefreshEntries(server.get()));
      EXPECT_EQ(list.Payload(), held);
    };
    check();
  }
}

TEST_F(AnalyzeWorkspaceChain, StopWithoutFirstPayloadDistinguishesAbsentResultFromReadError) {
  for (const bool lamp : { false, true }) {
    for (const bool stopped : { false, true }) {
      for (const bool prior : { false, true }) {
        for (const bool read_error : { false, true }) {
          const auto check = [&] {
            auto state = Scene();
            BeginSettlement(state, lamp);
            auto& list = state.analysis.list;
            if (prior) {
              ASSERT_TRUE(gui::AdoptAnalysisSnapshot(state, SettlementRows(12)));
              list.Select("C0:3-5");
            }
            const auto held = list.Payload();
            const auto absent = std::make_shared<pres::AnalysisListPayload>();
            ControlledAnalysisSource source;
            source.result = read_error ? nullptr : absent;
            if (stopped) {
              state.analysis.started = false;
              list.SetRunStatus(pres::AnalysisRunStatus::kStopping);
              gui::FinishAnalysisRun(state, source.Read(), true);
            } else {
              source.drain = LUMICE_DrainResult{ 41, 41 };
              const auto observation = CompletedAnalysisObservation();
              gui::SyncAnalysisRun(state, &observation, source);
            }
            const bool cancelled_without_result = stopped && !prior && !read_error;
            const char* status = cancelled_without_result ? "Discovery stopped: no result available." :
                                 prior ? "Discovery final read failed: last partial results retained." :
                                         "Discovery final read failed: no result available.";
            EXPECT_EQ(list.RunStatus(),
                      cancelled_without_result ? pres::AnalysisRunStatus::kStopped : pres::AnalysisRunStatus::kFailed);
            EXPECT_STREQ(list.RunStatusText(), status);
            EXPECT_NE(list.Csv("settled").find(std::string("# run_status: ") + status), std::string::npos);
            EXPECT_EQ(list.Payload(), held);
            EXPECT_EQ(list.Selection().has_value(), prior);
            EXPECT_FALSE(state.analysis.started);
            EXPECT_FALSE(state.analysis_run_in_progress);
            EXPECT_TRUE(gui::CanRunFromModal(true, gui::GuiState::SimState::kDone, state.analysis_run_in_progress));
            EXPECT_EQ(source.reads, 1);
            const auto observation = CompletedAnalysisObservation();
            gui::SyncAnalysisRun(state, &observation, source);
            EXPECT_EQ(source.reads, 1);
            EXPECT_EQ(list.Payload(), held);
          };
          check();
        }
      }
    }
  }
}

TEST_F(AnalyzeWorkspaceChain, InspectorInputResolvesFrozenCoreIdAndNominalShapeNotLivePoolSlot) {
  auto state = Scene();
  const auto nominal = state.crystals[2];
  ASSERT_TRUE(Capture(state));
  state.analysis.list.Select("C0:3-5");
  ASSERT_EQ(state.analysis.capture->core_to_pool.at(0), 2);
  ASSERT_EQ(state.analysis.capture->core_to_pool.at(1), 1);
  EXPECT_EQ(state.analysis.capture->core_to_pool.size(), 2u);

  // Mutating/replacing the document after a result must not silently inspect
  // a different crystal with the same current slot number.
  state.crystals = { gui::CrystalConfig{} };
  state.layers = { gui::Layer{ 0, { gui::EntryCard{ 0 } } } };
  state.sun.altitude = -45;
  ASSERT_NE(state.analysis.list.SelectedEntry(), nullptr);
  EXPECT_EQ(state.analysis.list.RowLabel(*state.analysis.list.SelectedEntry()), "#2(3-5)");
  EXPECT_NE(state.analysis.list.Csv("frozen").find("#2(3-5),"), std::string::npos);
  std::string reason = "old refusal";
  const auto input = gui::AnalysisInspectorInput(state, reason);
  ASSERT_TRUE(input) << reason;
  EXPECT_TRUE(reason.empty());
  EXPECT_EQ(input->faces, std::vector<int>({ 3, 5 }));
  EXPECT_EQ(input->shape.kind, 0);
  EXPECT_DOUBLE_EQ(input->shape.height, static_cast<double>(nominal.height.center));
  for (int i = 0; i < 6; ++i) {
    EXPECT_DOUBLE_EQ(input->shape.face_distance[i], static_cast<double>(nominal.face_distance[i].center));
  }
  EXPECT_EQ(input->law.azimuth.type, LUMICE_DIST_UNIFORM);
  EXPECT_DOUBLE_EQ(input->law.azimuth.center, 15);
  EXPECT_DOUBLE_EQ(input->law.azimuth.spread, 360);
  EXPECT_EQ(input->law.latitude.type, LUMICE_DIST_NO_RANDOM);
  // The analytic capability uses latitude = 90 degrees - scene-wire zenith.
  EXPECT_DOUBLE_EQ(input->law.latitude.center, 90);
  EXPECT_DOUBLE_EQ(input->law.latitude.spread, 0);
  LUMICE_AnalyzeDensity* raw_density = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeDensityCreate(&input->law, &raw_density), LUMICE_OK);
  const pres::Density density(raw_density);
  EXPECT_DOUBLE_EQ(input->law.roll.center, -10);
  EXPECT_DOUBLE_EQ(input->law.roll.spread, 360);
  // Analytic sun is a source position, not the engine's incoming propagation.
  EXPECT_NEAR(input->sun[0], std::cos(23 * kPi / 180), 1e-14);
  EXPECT_NEAR(input->sun[1], 0, 1e-14);
  EXPECT_NEAR(input->sun[2], std::sin(23 * kPi / 180), 1e-14);
  EXPECT_EQ(input->symmetry, state.analysis.list.Parameters().symmetry);
  EXPECT_FLOAT_EQ(input->ensemble.height.center, nominal.height.center);
  EXPECT_FLOAT_EQ(input->ensemble.height.spread, nominal.height.spread);
  EXPECT_FLOAT_EQ(input->ensemble.zenith.center, nominal.zenith.mean);
  EXPECT_FLOAT_EQ(input->ensemble.azimuth.center, nominal.azimuth.mean);
  EXPECT_FLOAT_EQ(input->ensemble.roll.spread, nominal.roll.std);
  for (int i = 0; i < 6; ++i) {
    EXPECT_FLOAT_EQ(input->ensemble.face_distance[i].center, nominal.face_distance[i].center);
    EXPECT_FLOAT_EQ(input->ensemble.face_distance[i].spread, nominal.face_distance[i].spread);
  }
  EXPECT_DOUBLE_EQ(input->refractive_index, 1.31);
  EXPECT_EQ(input->wavelength_indices, std::vector<double>({ 1.307, 1.317 }));
}

TEST_F(AnalyzeWorkspaceChain, ParryLowerSlantedEntriesDoNotBecomeTheUpperSlantedArc) {
  auto state = Scene();
  auto& crystal = state.crystals[2];
  crystal.height = 1;
  for (auto& distance : crystal.face_distance) {
    distance = 1;
  }
  crystal.axis_preset = gui::AxisPreset::kParry;
  crystal.zenith = { gui::AxisDistType::kGauss, 90, 0 };
  crystal.azimuth = { gui::AxisDistType::kUniform, 0, 360 };
  crystal.roll = { gui::AxisDistType::kGauss, 0, 0 };
  state.sun.altitude = 20;
  ASSERT_TRUE(Capture(state, Result({ PathRow("C0:7-1", 0, { 7, 1 }), PathRow("C0:5-2", 0, { 5, 2 }),
                                      PathRow("C0:8-1", 0, { 8, 1 }), PathRow("C0:4-2", 0, { 4, 2 }) })));
  // In the Parry pose N3 is vertical. Faces 7/5 are the lower-slanted entries
  // (normal.z=-1/2); 8/4 are upper-slanted (+1/2). A basal exit has no vertical
  // normal. Snell therefore gives sky.z = sin(h) +/-
  // (sqrt(n*n-1+c*c)-c)/2, c=cos(entry incidence), separating the arcs absolutely.
  // The proper half-turn about N3 maps 7-1 to 5-2, and 8-1 to 4-2: each pair
  // occupies the same arc, not the opposite slanted-entry support.
  const double sun_z = std::sin(20 * kPi / 180);
  for (const auto* label : { "C0:7-1", "C0:5-2", "C0:8-1", "C0:4-2" }) {
    SCOPED_TRACE(label);
    pres::CurveSet curves;
    EXPECT_EQ(TraceSelectedPath(state, label, curves), LUMICE_OK);
    size_t nodes = 0;
    const bool lower = std::string(label) == "C0:7-1" || std::string(label) == "C0:5-2";
    const std::vector<int> mate = std::string(label) == "C0:7-1" ? std::vector<int>{ 5, 2 } :
                                  std::string(label) == "C0:5-2" ? std::vector<int>{ 7, 1 } :
                                  std::string(label) == "C0:8-1" ? std::vector<int>{ 4, 2 } :
                                                                   std::vector<int>{ 8, 1 };
    std::string reason;
    const auto input = gui::AnalysisInspectorInput(state, reason);
    if (!input) {
      ADD_FAILURE() << reason;
      return;
    }
    LUMICE_AnalyzePath* raw = nullptr;
    if (LUMICE_AnalyzePathCreate(&input->shape, mate.data(), 2, input->refractive_index, &raw) != LUMICE_OK) {
      ADD_FAILURE() << "Paired literal path unavailable";
      return;
    }
    pres::Path paired(raw);
    for (const auto& curve : curves.curves) {
      for (const auto& node : curve.nodes) {
        ++nodes;
        // n=1.31 gives an absolute separation >= (n-1)/2 = 0.155.
        EXPECT_GT(lower ? sun_z - node.sky[2] : node.sky[2] - sun_z, 0.15);
        // H_0 = diag(1,-1,-1): exact proper compensation R' = R H_0.
        // Expand the OTHER literal, not a copied output sky or a nearest-arc proxy.
        auto transported = node;
        transported.u[1] *= -1;
        transported.u[2] *= -1;
        for (int row = 0; row < 3; ++row) {
          transported.pose[3 * row + 1] *= -1;
          transported.pose[3 * row + 2] *= -1;
        }
        LUMICE_AnalyzeExpansion expansion{};
        EXPECT_EQ(LUMICE_AnalyzeExpandNode(paired.get(), &transported, &expansion), LUMICE_OK);
        if (expansion.direction_count <= 0) {
          ADD_FAILURE() << "Paired literal did not recover a native ray";
          return;
        }
        for (int row = 0; row < 3; ++row) {
          double sky = 0;
          for (int col = 0; col < 3; ++col) {
            sky -= transported.pose[3 * row + col] * expansion.directions[expansion.direction_count - 1][col];
          }
          EXPECT_NEAR(sky, node.sky[row], 1e-10);
        }
      }
    }
    EXPECT_GT(nodes, 0u);
  }
}

TEST_F(AnalyzeWorkspaceChain, PlateBasalEntryOneAppearsInTheUpperSkyAndEntryTwoIsUnlit) {
  auto state = Scene();
  auto& crystal = state.crystals[2];
  crystal.height = 1;
  for (auto& distance : crystal.face_distance) {
    distance = 1;
  }
  crystal.azimuth.mean = crystal.roll.mean = 0;
  state.sun.altitude = 20;
  ASSERT_TRUE(Capture(state, Result({ PathRow("C0:1-3", 0, { 1, 3 }), PathRow("C0:2-3", 0, { 2, 3 }) })));
  pres::CurveSet upper, unlit;
  ASSERT_EQ(TraceSelectedPath(state, "C0:1-3", upper), LUMICE_OK);
  ASSERT_EQ(TraceSelectedPath(state, "C0:2-3", unlit), LUMICE_OK);
  // Snell at the horizontal top face fixes the outgoing vertical component;
  // a vertical prism exit cannot change it. This is an absolute sky-position
  // oracle, not a forward/inverse round trip that also closes with both signs wrong.
  const double expected_z = std::sqrt(1.31 * 1.31 - 1 + std::pow(std::sin(20 * kPi / 180), 2));
  size_t nodes = 0;
  for (const auto& curve : upper.curves) {
    for (const auto& node : curve.nodes) {
      ++nodes;
      EXPECT_NEAR(node.sky[2], expected_z, 1e-10);
    }
  }
  EXPECT_GT(nodes, 0u);
  EXPECT_TRUE(unlit.curves.empty());  // The sun above the horizon cannot illuminate face 2.
}

TEST_F(AnalyzeWorkspaceChain, PyramidHandoffKeepsBothWedgesAndTheActualAxisLaw) {
  auto state = Scene();
  auto& pyramid = state.crystals[2];
  pyramid.type = gui::CrystalType::kPyramid;
  pyramid.height = 8;  // not the pyramid's prism height
  pyramid.prism_h = { gui::ShapeDistType::kGauss, 0.7f, 0.1f };
  pyramid.upper_h = 0.22f;
  pyramid.lower_h = 0.31f;
  pyramid.upper_alpha = 28;
  pyramid.lower_alpha = 35;
  pyramid.azimuth = { gui::AxisDistType::kGauss, 18, 4 };
  pyramid.zenith = { gui::AxisDistType::kGauss, 82, 2 };
  pyramid.roll = { gui::AxisDistType::kGauss, -7, 3 };
  const auto expected = pyramid;
  ASSERT_TRUE(Capture(state));
  state.analysis.list.Select("C0:3-5");
  state.crystals[2] = gui::CrystalConfig{};
  std::string reason;
  const auto input = gui::AnalysisInspectorInput(state, reason);
  ASSERT_TRUE(input) << reason;
  EXPECT_EQ(input->shape.kind, 1);
  EXPECT_DOUBLE_EQ(input->shape.height, static_cast<double>(expected.prism_h.center));
  EXPECT_DOUBLE_EQ(input->shape.upper_h, static_cast<double>(expected.upper_h.center));
  EXPECT_DOUBLE_EQ(input->shape.lower_h, static_cast<double>(expected.lower_h.center));
  EXPECT_DOUBLE_EQ(input->shape.upper_wedge_deg, 28);
  EXPECT_DOUBLE_EQ(input->shape.lower_wedge_deg, 35);
  EXPECT_DOUBLE_EQ(input->law.azimuth.center, 18);
  EXPECT_DOUBLE_EQ(input->law.azimuth.spread, 4);
  EXPECT_DOUBLE_EQ(input->law.latitude.center, 8);
  EXPECT_DOUBLE_EQ(input->law.latitude.spread, 2);
  EXPECT_DOUBLE_EQ(input->law.roll.center, -7);
  EXPECT_DOUBLE_EQ(input->law.roll.spread, 3);
  EXPECT_FALSE(state.analysis.inspector_open);
}

TEST_F(AnalyzeWorkspaceChain, InvalidCaptureMappingRefusesRatherThanFallingBackToCurrentCrystal) {
  auto state = Scene();
  ASSERT_TRUE(Capture(state));
  state.analysis.list.Select("C0:3-5");
  std::string reason;
  auto invalid = std::make_shared<gui::GuiState::RaypathAnalysisSession::Capture>(*state.analysis.capture);
  state.analysis.capture = invalid;
  invalid->core_to_pool.erase(0);
  EXPECT_FALSE(gui::AnalysisInspectorInput(state, reason));
  EXPECT_NE(reason.find("captured crystal"), std::string::npos);
  EXPECT_FALSE(gui::OpenAnalysisInspector(state));
  EXPECT_FALSE(state.analysis.inspector_open);
  const auto revision = gui::WorkspaceInspector().Revision();
  invalid->core_to_pool[0] = -1;
  EXPECT_FALSE(gui::AnalysisInspectorInput(state, reason));
  invalid->core_to_pool[0] = 99;
  EXPECT_FALSE(gui::AnalysisInspectorInput(state, reason));
  EXPECT_FALSE(gui::OpenAnalysisInspector(state));
  EXPECT_EQ(gui::WorkspaceInspector().Revision(), revision);
  EXPECT_TRUE(state.filters.empty());
}

TEST_F(AnalyzeWorkspaceChain, ChainIdentityKeepsEveryLayerButNeitherActionPretendsItIsOnePath) {
  auto state = Scene();
  auto row = PathRow("C0:3-5 -> C1:1-2");
  row.chain_len = 2;
  row.chain[1] = PathRow("unused", 1, { 1, 2 }).chain[0];
  ASSERT_TRUE(Capture(state, Result({ row })));
  state.analysis.list.Select(row.display);
  const auto chain = state.analysis.list.SelectedChain();
  ASSERT_TRUE(chain);
  ASSERT_EQ(chain->chain.size(), 2u);
  EXPECT_EQ(chain->chain[0].crystal_id, 0);
  EXPECT_EQ(chain->chain[0].faces, std::vector<int>({ 3, 5 }));
  EXPECT_EQ(chain->chain[1].crystal_id, 1);
  EXPECT_EQ(chain->chain[1].faces, std::vector<int>({ 1, 2 }));
  std::string reason;
  EXPECT_FALSE(gui::AnalysisInspectorInput(state, reason));
  EXPECT_NE(reason.find("multiple-scattering"), std::string::npos);
  const auto layers = state.layers;
  EXPECT_FALSE(gui::ExcludeAnalysisSelection(state));
  EXPECT_FALSE(gui::OpenAnalysisInspector(state));
  EXPECT_EQ(state.layers, layers);
  EXPECT_TRUE(state.filters.empty());
  EXPECT_FALSE(state.analysis.inspector_open);
}

TEST_F(AnalyzeWorkspaceChain, CaptureResetsOldResultButRetainsExplicitDiscoveryParametersAndCenter) {
  auto state = Scene();
  ASSERT_TRUE(Capture(state));
  auto& list = state.analysis.list;
  list.Select("C0:3-5");
  list.SetRegion(pres::AnalysisRegion::kPoint);
  list.SetConeCenter({ 0.5f, 0.5f, -0.70710677f }, true);
  list.SetDisplayRadius(3.5f);
  list.SetReadSymmetry(5);
  list.SetBudget(0.375f, false);
  const auto request = list.BuildRequest();
  state.analysis.message = "old write result";
  state.analysis.scroll_to = "C0:3-5";
  gui::CaptureAnalysisScene(state, request);
  EXPECT_TRUE(state.analysis.started);
  EXPECT_FALSE(list.Payload());
  EXPECT_FALSE(list.Selection());
  EXPECT_TRUE(state.analysis.message.empty());
  EXPECT_FALSE(state.analysis.scroll_to);
  EXPECT_EQ(list.Parameters().region, pres::AnalysisRegion::kPoint);
  EXPECT_TRUE(list.Parameters().cone_center_valid);
  EXPECT_EQ(list.Parameters().cone_center, (std::array<float, 3>{ 0.5f, 0.5f, -0.70710677f }));
  EXPECT_FLOAT_EQ(list.Parameters().display_radius_deg, 3.5f);
  EXPECT_EQ(list.Parameters().symmetry, 5);
  EXPECT_FLOAT_EQ(list.Parameters().ray_num_millions, 0.375f);
  EXPECT_EQ(request.ray_num, 375000);
  EXPECT_EQ(request.cone_ring_count, 30);
  EXPECT_NEAR(request.cone_radius_rad, 15 * kPi / 180, 1e-7);

  auto payload = Result();
  payload->entries_symmetry = 5;
  payload->analyzed_cone_center = { 1, 0, 0 };  // frame-side value is not authoritative
  ASSERT_TRUE(gui::AdoptAnalysisSnapshot(state, payload));
  ASSERT_TRUE(list.Payload());
  EXPECT_NE(list.Payload().get(), payload.get());
  EXPECT_EQ(list.Payload()->analyzed_cone_center, state.analysis.analyzed_cone_center);
  list.SetConeCenter({ 0, 1, 0 }, true);
  EXPECT_EQ(list.Payload()->analyzed_cone_center, (std::array<float, 3>{ 0.5f, 0.5f, -0.70710677f }));
  const auto held = list.Payload();
  EXPECT_FALSE(gui::AdoptAnalysisSnapshot(state, nullptr));
  EXPECT_FALSE(gui::AdoptAnalysisSnapshot(state, payload));
  EXPECT_EQ(list.Payload(), held);
}

TEST_F(AnalyzeWorkspaceChain, InspectCommandOwnsTheHandshakeNotSelectionOrSummaryEvaluation) {
  auto state = Scene();
  // A symmetric C01 scene gives the compact algebra summary a nonrandom oracle.
  for (auto& distance : state.crystals[2].face_distance) {
    distance = 1;
  }
  ASSERT_TRUE(Capture(state));
  const auto initial = gui::WorkspaceInspector().Revision();
  state.analysis.list.Select("C0:3-5");
  const auto summary = gui::AnalysisSelectionSummary(state);
  EXPECT_NE(summary.find("Wedge 60.000 deg"), std::string::npos);
  EXPECT_NE(summary.find("slab no"), std::string::npos);
  EXPECT_FALSE(state.analysis.inspector_open);
  EXPECT_FALSE(gui::WorkspaceInspector().Busy());
  EXPECT_EQ(gui::WorkspaceInspector().Revision(), initial);
  ASSERT_TRUE(gui::OpenAnalysisInspector(state));
  EXPECT_TRUE(state.analysis.inspector_open);
  EXPECT_TRUE(gui::WorkspaceInspector().Busy());  // pending, before any worker pump
  EXPECT_GT(gui::WorkspaceInspector().Revision(), initial);
  EXPECT_EQ(gui::WorkspaceInspector().Input().faces, std::vector<int>({ 3, 5 }));
  const auto opened = gui::WorkspaceInspector().Revision();
  state.analysis.list.Select("nonexistent row");
  EXPECT_FALSE(gui::OpenAnalysisInspector(state));
  EXPECT_EQ(gui::WorkspaceInspector().Revision(), opened);
  EXPECT_EQ(gui::WorkspaceInspector().Input().faces, std::vector<int>({ 3, 5 }));
  EXPECT_NE(state.analysis.message.find("Select a raypath"), std::string::npos);
}

TEST_F(AnalyzeWorkspaceChain, ExcludePreservesAnotherCrystalsImportedMatchAllOut) {
  auto original = Scene();
  for (auto& crystal : original.crystals) {
    crystal.height = crystal.height.center;
    for (auto& distance : crystal.face_distance) {
      distance = distance.center;
    }
  }
  gui::FilterConfig wildcard;
  wildcard.name = "Reject every ray from the other crystal";
  wildcard.action = 1;
  wildcard.SetRaypath(gui::RaypathParams{});
  original.filters = { wildcard };
  original.layers[0].entries[1].filter_id = 0;
  auto imported_json = nlohmann::json::parse(ExportedJson(original));
  // Grid import is intentionally unsupported; it is unrelated to this filter round trip.
  imported_json["render"][0].erase("grid");
  gui::GuiState state;
  ASSERT_TRUE(gui::DeserializeFromJson(imported_json.dump(), state));
  ASSERT_TRUE(state.layers[0].entries[1].filter_id);
  const auto slot = *state.layers[0].entries[1].filter_id;
  ASSERT_EQ(state.filters[slot].param.size(), 1u);
  ASSERT_EQ(state.filters[slot].param[0].factors.size(), 1u);
  ASSERT_TRUE(state.filters[slot].param[0].text.empty());
  const auto before = nlohmann::json::parse(ExportedJson(state));
  ASSERT_EQ(before["filter"][0]["type"], "none");
  ASSERT_EQ(before["filter"][0]["action"], "filter_out");
  ASSERT_TRUE(Capture(state));
  state.analysis.list.Select("C0:3-5");
  ASSERT_TRUE(gui::ExcludeAnalysisSelection(state));
  const auto after = nlohmann::json::parse(ExportedJson(state));
  auto before_entry = before["scene"]["scattering"][0]["entries"][1];
  auto after_entry = after["scene"]["scattering"][0]["entries"][1];
  ASSERT_TRUE(after_entry.contains("filter")) << after.dump();
  auto before_filter = before["filter"][before_entry["filter"].get<int>()];
  auto after_filter = after["filter"][after_entry["filter"].get<int>()];
  // Scene handles are assigned in first-reference order: the new A filter may
  // renumber B's handle. Compare B's resolved rule, not that incidental handle.
  before_entry.erase("filter");
  after_entry.erase("filter");
  before_filter.erase("id");
  after_filter.erase("id");
  EXPECT_EQ(after_entry, before_entry);
  EXPECT_EQ(after_filter, before_filter);
  ASSERT_EQ(state.filters[slot].param[0].factors.size(), 1u);
  EXPECT_TRUE(std::get<gui::RaypathParams>(state.filters[slot].param[0].factors[0]).raypath_text.empty());
}

TEST_F(AnalyzeWorkspaceChain, ExcludeAppendsWithoutNarrowingTheTargetsExistingMatchAllOut) {
  auto state = Scene();
  gui::FilterConfig wildcard;
  wildcard.name = "Already rejects every target ray";
  wildcard.action = 1;
  wildcard.SetRaypath(gui::RaypathParams{});
  state.filters = { wildcard };
  state.layers[0].entries[0].filter_id = 0;
  state.layers[1].entries[0].filter_id = 0;
  const auto before = nlohmann::json::parse(ExportedJson(state));
  ASSERT_EQ(before["filter"][0]["type"], "none");
  ASSERT_EQ(before["filter"][0]["action"], "filter_out");
  ASSERT_TRUE(Capture(state));
  state.analysis.list.Select("C0:3-5");
  ASSERT_TRUE(gui::ExcludeAnalysisSelection(state));
  const auto after = nlohmann::json::parse(ExportedJson(state));
  // The target's OR must still reach the match-all term. Merely comparing FilterConfig
  // text would accept a blank row whose zero factors silently remove that predicate.
  ASSERT_EQ(after["filter"].size(), 3u) << after.dump();
  EXPECT_EQ(after["filter"][0]["type"], "none");
  const auto root_id = after["scene"]["scattering"][0]["entries"][0]["filter"].get<int>();
  EXPECT_EQ(after["filter"][root_id]["action"], "filter_out");
  EXPECT_EQ(after["filter"][root_id]["composition"], nlohmann::json({ 0, 1 }));
  EXPECT_EQ(after["scene"]["scattering"][0]["entries"][1], before["scene"]["scattering"][0]["entries"][1]);
  ASSERT_EQ(state.filters[0].param.size(), 2u);
  EXPECT_EQ(state.filters[0].param[0].factors.size(), 1u);
  EXPECT_FALSE(state.filters[0].param[1].factors.empty());
}

TEST_F(AnalyzeWorkspaceChain, LampExcludePreservesInactiveLinkedPairsOnReturnToSun) {
  auto state = Scene();
  state.use_lamp = true;
  state.layers[1].entries[0].enabled = false;
  state.filters = { Filter("Inactive In", 0, { "1-2" }), Filter("Inactive Out", 1, { "1-3" }) };
  state.layers[1].entries.push_back(gui::EntryCard{ 2 });
  state.layers[1].entries.back().filter_id = 0;
  state.layers[1].entries.push_back(gui::EntryCard{ 1 });
  state.layers[1].entries.back().filter_id = 1;
  const auto inactive_in = state.filters[0];
  const auto inactive_out = state.filters[1];
  const auto layers = state.layers;
  const auto linked_count = [&] {
    int count = 0;
    for (const auto& layer : state.layers) {
      for (const auto& entry : layer.entries) {
        if (entry.crystal_id == 2 && entry.filter_id == state.layers[0].entries[0].filter_id) {
          ++count;
        }
      }
    }
    return count;
  };
  ASSERT_EQ(linked_count(), 2);
  ASSERT_TRUE(Capture(state));
  state.analysis.list.Select("C0:3-5");
  ASSERT_TRUE(gui::ExcludeAnalysisSelection(state));
  ASSERT_EQ(state.filters.size(), 3u);
  EXPECT_EQ(state.layers[0].entries[0].filter_id, 2);
  EXPECT_EQ(state.layers[1].entries[0].filter_id, 2);
  EXPECT_EQ(linked_count(), 2);
  EXPECT_EQ(state.filters[0], inactive_in);
  EXPECT_EQ(state.filters[1], inactive_out);
  EXPECT_EQ(state.layers[1].entries[1], layers[1].entries[1]);
  EXPECT_EQ(state.layers[1].entries[2], layers[1].entries[2]);
  EXPECT_FALSE(state.layers[0].entries[1].filter_id);
  EXPECT_FALSE(state.layers[1].entries[0].enabled);
  state.use_lamp = false;
  EXPECT_EQ(linked_count(), 2);
  EXPECT_EQ(state.layers[1].entries[0].filter_id, state.layers[0].entries[0].filter_id);
  EXPECT_FALSE(ExportedJson(state).empty());
}

TEST_F(AnalyzeWorkspaceChain, ExcludeTouchesAllReferencesToMappedCrystalAndProducesParsedSerializableRows) {
  auto state = Scene();
  state.layers[0].entries[0].proportion = 17;
  state.layers[1].entries[0].enabled = false;
  const auto crystals = state.crystals;
  const auto sun = state.sun.altitude;
  ASSERT_TRUE(Capture(state));
  state.analysis.list.Select("C0:3-5");
  state.dirty = false;
  state.committed_epoch = 9;
  state.display_epoch_floor = 2;
  ASSERT_TRUE(gui::ExcludeAnalysisSelection(state));
  ASSERT_EQ(state.filters.size(), 1u);
  EXPECT_EQ(state.filters[0].action, 1);
  EXPECT_FALSE(state.filters[0].param.empty());
  for (const auto& row : state.filters[0].param) {
    EXPECT_FALSE(row.text.empty());
    EXPECT_FALSE(row.factors.empty()) << row.text;
  }
  EXPECT_EQ(state.layers[0].entries[0].filter_id, 0);
  EXPECT_EQ(state.layers[1].entries[0].filter_id, 0);
  EXPECT_FALSE(state.layers[0].entries[1].filter_id);
  EXPECT_FLOAT_EQ(state.layers[0].entries[0].proportion, 17);
  EXPECT_FALSE(state.layers[1].entries[0].enabled);
  EXPECT_FLOAT_EQ(state.layers[0].probability, 0.2f);
  EXPECT_EQ(state.crystals, crystals);
  EXPECT_EQ(state.sun.altitude, sun);
  EXPECT_TRUE(state.dirty);
  EXPECT_EQ(state.display_epoch_floor, 9u);
  EXPECT_NE(state.analysis.message.find("Click Run in the top bar first, then Run Analyze"), std::string::npos);
  // A text-only row with an empty parse cache looks correct in the editor but
  // disappears when the same document crosses the real scene builder.
  const auto json = ExportedJson(state);
  ASSERT_FALSE(json.empty());
  EXPECT_NE(json.find("filter_out"), std::string::npos);
  EXPECT_NE(json.find("raypath"), std::string::npos);
}

TEST_F(AnalyzeWorkspaceChain, ExcludeAppendsToExistingOutAndCreatesOneSharedOutForUnfilteredReferences) {
  auto state = Scene();
  state.filters = { Filter("Existing out", 1, { "1-2", "entry:1 & len:2" }), Filter("Unrelated in", 0, { "3-7" }) };
  state.filters[0].sym_p = false;
  state.filters[0].sym_b = true;
  state.filters[0].sym_d = false;
  state.layers[0].entries[0].filter_id = 0;
  state.layers[0].entries[1].filter_id = 1;
  const auto unrelated = state.filters[1];
  ASSERT_TRUE(Capture(state));
  state.analysis.list.Select("C0:3-5");
  ASSERT_TRUE(gui::ExcludeAnalysisSelection(state));
  ASSERT_EQ(state.filters.size(), 3u);
  EXPECT_EQ(state.filters[1], unrelated);
  EXPECT_EQ(state.filters[0].name, "Existing out");
  EXPECT_FALSE(state.filters[0].sym_p);
  EXPECT_TRUE(state.filters[0].sym_b);
  EXPECT_FALSE(state.filters[0].sym_d);
  ASSERT_EQ(state.filters[0].param.size(), 3u);
  EXPECT_EQ(state.filters[0].param[0].text, "1-2");
  EXPECT_EQ(state.filters[0].param[1].text, "entry:1 & len:2");
  EXPECT_EQ(state.filters[0].param[2].text, "3-5");
  EXPECT_FALSE(state.filters[0].param[2].factors.empty());
  EXPECT_EQ(state.layers[0].entries[0].filter_id, 0);
  EXPECT_EQ(state.layers[0].entries[1].filter_id, 1);
  EXPECT_EQ(state.layers[1].entries[0].filter_id, 2);
  EXPECT_EQ(state.filters[2].action, 1);
}

TEST_F(AnalyzeWorkspaceChain, ExcludeKeepsDisabledCandidatesAndDeduplicatesOnlyActiveRows) {
  auto state = Scene();
  state.filters = { Filter("Candidates", 1, { "3-5", "1-2" }) };
  state.layers[0].entries[0].filter_id = 0;
  state.layers[1].entries[0].filter_id = 0;
  state.filters[0].param[0].participation.enabled = false;
  ASSERT_TRUE(Capture(state));
  state.analysis.list.Select("C0:3-5");
  const auto saved = state.filters[0].param;
  ASSERT_TRUE(gui::ExcludeAnalysisSelection(state));
  const auto& rows = state.filters[0].param;
  ASSERT_EQ(rows.size(), 3u);
  EXPECT_EQ(rows[0], saved[0]);
  EXPECT_EQ(rows[1], saved[1]);
  EXPECT_EQ(rows[2].text, "3-5");
  EXPECT_TRUE(rows[2].Active(false));
}

TEST_F(AnalyzeWorkspaceChain, ExcludeExtendsTheSoloSelectionNotTheMaskedChoices) {
  auto state = Scene();
  state.filters = { Filter("Candidates", 1, { "3-5", "1-2", "4-6" }) };
  state.layers[0].entries[0].filter_id = 0;
  state.layers[1].entries[0].filter_id = 0;
  state.filters[0].param[1].participation = { false, true };
  ASSERT_TRUE(Capture(state));
  state.analysis.list.Select("C0:3-5");
  ASSERT_TRUE(gui::ExcludeAnalysisSelection(state));
  const auto& rows = state.filters[0].param;
  ASSERT_EQ(rows.size(), 4u);
  EXPECT_FALSE(gui::HasFilterSolo(rows));
  EXPECT_FALSE(rows[0].participation.enabled);
  EXPECT_FALSE(rows[2].participation.enabled);
  auto expected = state;
  expected.filters[0] = Filter("Candidates", 1, { "1-2", "3-5" });
  EXPECT_FALSE(ExportedJson(state).empty());
  EXPECT_EQ(ExportedJson(state), ExportedJson(expected));
  ASSERT_FALSE(lumice::test::CommitSceneJson(state).is_null());
  EXPECT_EQ(lumice::test::CommitSceneJson(state), lumice::test::CommitSceneJson(expected));
}

TEST_F(AnalyzeWorkspaceChain, ExcludePreservesPendingSelectionAcrossSaveAndRestore) {
  auto source = Scene();
  source.filters = { Filter("Candidates", 1, { "3-5", "1-2" }) };
  source.layers[0].entries[0].filter_id = 0;
  source.layers[1].entries[0].filter_id = 0;
  auto& filter = source.filters[0];
  filter.sym_p = false;  // 4-6 must be distinct from 3-5.
  filter.param[1].participation.enabled = false;
  filter.param.push_back({ "3-", {}, { true, true } });

  lumice::test::TempDir dir;
  const auto path = dir.Path() / "pending.lmc";
  gui::LmcTexture texture;
  const auto reopen = [&](const gui::GuiState& input, gui::GuiState& output) {
    return gui::SaveLmcFile(path, input) && gui::LoadLmcFile(path, output, texture);
  };
  gui::GuiState loaded;
  ASSERT_TRUE(reopen(source, loaded));
  ASSERT_EQ(loaded.filters[0].param.size(), 2u);
  ASSERT_TRUE(loaded.filters[0].param[0].participation.restore_enabled);
  ASSERT_TRUE(gui::CompiledFilter(loaded.filters[0]).param.empty());
  const auto exclude = [](gui::GuiState& state) {
    ASSERT_TRUE(Capture(state, Result({ PathRow("C0:4-6", 0, { 4, 6 }) })));
    state.analysis.list.Select("C0:4-6");
    ASSERT_TRUE(gui::ExcludeAnalysisSelection(state));
  };
  auto candidates = Filter("Candidates", 1, { "3-5", "1-2", "4-6" });
  candidates.sym_p = false;
  candidates.param[0].participation = { false, false, true };
  const auto check = [&](const gui::GuiState& state, std::initializer_list<const char*> active) {
    EXPECT_EQ(state.filters[0], candidates);
    EXPECT_EQ(state.layers[0].entries[0].filter_id, 0);
    EXPECT_EQ(state.layers[1].entries[0].filter_id, 0);
    auto expected = state;
    expected.filters[0] = Filter("Candidates", 1, active);
    expected.filters[0].sym_p = false;
    ASSERT_FALSE(lumice::test::CommitSceneJson(state).is_null());
    EXPECT_EQ(lumice::test::CommitSceneJson(state), lumice::test::CommitSceneJson(expected));
    ASSERT_FALSE(lumice::test::CoreJson(state).empty());
    EXPECT_EQ(lumice::test::CoreJson(state), lumice::test::CoreJson(expected));
  };

  auto solo = loaded;
  solo.filters[0].param[1].participation.solo = true;
  ASSERT_NO_FATAL_FAILURE(exclude(solo));
  check(solo, { "1-2", "4-6" });
  candidates.param[1].participation.enabled = false;
  ASSERT_NO_FATAL_FAILURE(exclude(loaded));
  check(loaded, { "4-6" });
  ASSERT_NO_FATAL_FAILURE(exclude(loaded));  // Already active: no duplicate, no loss of pending switches.
  check(loaded, { "4-6" });
  gui::GuiState pending;
  ASSERT_TRUE(reopen(loaded, pending));
  check(pending, { "4-6" });
  gui::RestoreFilterSelection(pending.filters[0].param);
  candidates.param[0].participation = {};
  check(pending, { "3-5", "4-6" });
  gui::GuiState restored;
  ASSERT_TRUE(reopen(pending, restored));
  check(restored, { "3-5", "4-6" });
}

TEST_F(AnalyzeWorkspaceChain, ExcludeProtectsEvenAnEntirelyDisabledInFilter) {
  auto state = Scene();
  state.filters = { Filter("Candidates", 0, { "1-2" }) };
  state.layers[1].entries[0].filter_id = 0;
  state.filters[0].param[0].participation.enabled = false;
  ASSERT_TRUE(Capture(state));
  state.analysis.list.Select("C0:3-5");
  const auto filters = state.filters;
  EXPECT_FALSE(gui::ExcludeAnalysisSelection(state));
  EXPECT_NE(state.analysis.message.find("In filter"), std::string::npos);
  EXPECT_EQ(filters, state.filters);
}

TEST_F(AnalyzeWorkspaceChain, ExistingOutExclusionIsIdempotentAndDoesNotDirtyAnUnchangedDocument) {
  auto state = Scene();
  state.filters = { Filter("Already excluded", 1, { "3-5", "1-2" }) };
  state.layers[0].entries[0].filter_id = 0;
  state.layers[1].entries[0].filter_id = 0;
  ASSERT_TRUE(Capture(state));
  state.analysis.list.Select("C0:3-5");
  const auto filters = state.filters;
  const auto layers = state.layers;
  state.dirty = false;
  state.committed_epoch = 8;
  state.display_epoch_floor = 2;
  ASSERT_TRUE(gui::ExcludeAnalysisSelection(state));
  EXPECT_EQ(state.filters, filters);
  EXPECT_EQ(state.layers, layers);
  EXPECT_FALSE(state.dirty);
  EXPECT_EQ(state.display_epoch_floor, 2u);
  ASSERT_TRUE(gui::ExcludeAnalysisSelection(state));
  EXPECT_EQ(state.filters, filters);
  EXPECT_FALSE(state.dirty);
}

TEST_F(AnalyzeWorkspaceChain, ExcludeRefusalDoesNotPartiallyWriteAnInFilteredOrChangedScene) {
  auto state = Scene();
  state.filters = { Filter("Keep path", 0, { "1-2" }) };
  state.layers[1].entries[0].filter_id = 0;
  ASSERT_TRUE(Capture(state));
  state.analysis.list.Select("C0:3-5");
  const auto filters = state.filters;
  const auto layers = state.layers;
  state.dirty = false;
  EXPECT_FALSE(gui::ExcludeAnalysisSelection(state));
  EXPECT_NE(state.analysis.message.find("In filter"), std::string::npos);
  EXPECT_EQ(state.filters, filters);
  EXPECT_EQ(state.layers, layers);
  EXPECT_FALSE(state.dirty);

  state.filters[0].action = 1;
  // Removing the In obstacle still cannot authorize writing into a scene that
  // differs from the one that produced this histogram.
  const auto edited = state.filters;
  EXPECT_FALSE(gui::ExcludeAnalysisSelection(state));
  EXPECT_NE(state.analysis.message.find("scene changed"), std::string::npos);
  EXPECT_EQ(state.filters, edited);
  EXPECT_EQ(state.layers, layers);
  EXPECT_FALSE(state.dirty);
}

TEST_F(AnalyzeWorkspaceChain, ViewEditsDoNotMakeTheMeasuredDocumentStaleButPhysicalEditsDo) {
  auto state = Scene();
  ASSERT_TRUE(Capture(state));
  ASSERT_TRUE(state.analysis_result.analyzed_scene);
  const auto& measured = *state.analysis_result.analyzed_scene;
  state.renderer.fov = 72;
  state.renderer.elevation = 15;
  state.renderer.azimuth = 38;
  state.analysis.list.SetReadSymmetry(0);
  state.analysis.list.SetRegion(pres::AnalysisRegion::kPoint);
  state.analysis.list.SetConeCenter({ 0, 1, 0 }, true);
  state.analysis.list.SetDisplayRadius(1.5f);
  EXPECT_TRUE(measured.Matches(state));
  state.sun.altitude += 1;
  EXPECT_FALSE(measured.Matches(state));
  state.sun.altitude -= 1;
  EXPECT_TRUE(measured.Matches(state));
  state.layers[0].entries[0].proportion += 1;
  EXPECT_FALSE(measured.Matches(state));
  state.layers[0].entries[0].proportion -= 1;
  EXPECT_TRUE(measured.Matches(state));
  state.crystals[2].height.center += 0.1f;
  EXPECT_FALSE(measured.Matches(state));
}

TEST_F(AnalyzeWorkspaceChain, CsvAccountsForTheBoundedOtherBucketAndBothKindsOfUncertainty) {
  auto state = Scene();
  auto high = PathRow("C0:3-5");
  auto low = PathRow("C1:1-2", 1, { 1, 2 });
  low.energy = 30;
  low.count = 25;
  low.error_bound = 0;
  auto payload = Result({ low, high });
  payload->info.other_energy = 10;
  payload->info.other_count = 7;
  payload->info.truncated_chain_count = 4;
  ASSERT_TRUE(Capture(state, payload));
  const auto& list = state.analysis.list;
  EXPECT_DOUBLE_EQ(list.Display().display_total, 100);
  EXPECT_EQ(list.Display().display_order, std::vector<int>({ 1, 0 }));
  EXPECT_EQ(list.Display().display_cumulative_pct, std::vector<double>({ 60, 90 }));
  EXPECT_DOUBLE_EQ(list.OtherPct(), 10);
  const std::string csv = list.Csv("test-export");
  EXPECT_NE(csv.find("# exported_at: test-export\n"), std::string::npos);
  EXPECT_NE(csv.find("# region: whole sky\n"), std::string::npos);
  EXPECT_NE(csv.find("# symmetry: P|B|D\n"), std::string::npos);
  EXPECT_NE(csv.find("# total_rays: 132\n"), std::string::npos);
  EXPECT_NE(csv.find("# total_energy: 100\n"), std::string::npos);
  EXPECT_NE(csv.find("# record_full_hits: 4\n"), std::string::npos);
  EXPECT_NE(csv.find("Raypath,Energy,Cumulative %,+/-\n"), std::string::npos);
  EXPECT_NE(csv.find("#2(3-5),60.0000,60.0000,10.00 (-8.33)\n"), std::string::npos);
  EXPECT_NE(csv.find("#1(1-2),30.0000,90.0000,20.00\n"), std::string::npos);
  EXPECT_NE(csv.find("other (not recorded),10.0000,100.0000,-\n"), std::string::npos);
  EXPECT_LT(csv.find("#2(3-5),"), csv.find("#1(1-2),"));
  EXPECT_FALSE(state.analysis.list.SelectedChain());
  EXPECT_FALSE(state.analysis.inspector_open);
}

TEST_F(AnalyzeWorkspaceChain, ConeProjectionCsvUsesCapturedCenterAndRecordedRingsNotTheLivePick) {
  auto state = Scene();
  auto first = PathRow("C0:3-5");
  auto second = PathRow("C0:3-7", 0, { 3, 7 });
  first.ring_count = second.ring_count = 30;
  first.energy = 60;
  second.energy = 80;
  first.ring_energy[0] = 20;
  first.ring_energy[8] = 40;
  second.ring_energy[0] = 5;
  second.ring_energy[8] = 75;
  auto payload = Result({ first, second });
  payload->info.roi_mode = LUMICE_RAYPATH_ROI_CONE;
  payload->info.cone_ring_count = 30;
  payload->info.cone_radius_rad = static_cast<float>(15 * kPi / 180);
  payload->info.other_energy = 5;
  payload->info.other_count = 3;
  auto& list = state.analysis.list;
  list.SetRegion(pres::AnalysisRegion::kPoint);
  list.SetConeCenter({ -1, 0, 0 }, true);
  list.SetDisplayRadius(0.5f);
  ASSERT_TRUE(Capture(state, payload));
  const auto held = list.Payload();
  EXPECT_DOUBLE_EQ(list.Display().display_total, 30);
  EXPECT_EQ(list.Display().display_order.front(), 0);
  auto narrow = list.Csv("cone");
  EXPECT_DOUBLE_EQ(CsvMetadataNumber(narrow, "cone_centre_altitude_deg"), 0);
  EXPECT_DOUBLE_EQ(CsvMetadataNumber(narrow, "cone_centre_azimuth_deg"), 0);
  EXPECT_NE(narrow.find("# cone_rings_summed: 1 / 30"), std::string::npos);
  EXPECT_NE(narrow.find("#2(3-5),66.6667,66.6667,"), std::string::npos);
  list.SetConeCenter({ 0, -1, 0 }, true);
  list.SetDisplayRadius(15);
  const auto wide = list.Csv("cone");
  EXPECT_DOUBLE_EQ(CsvMetadataNumber(wide, "cone_centre_azimuth_deg"), 0);
  EXPECT_NE(wide.find("# cone_rings_summed: 30 / 30"), std::string::npos);
  EXPECT_DOUBLE_EQ(list.Display().display_total, 145);
  EXPECT_EQ(list.Display().display_order.front(), 1);
  EXPECT_EQ(list.Payload(), held);
  EXPECT_FALSE(state.analysis.started);
  EXPECT_FALSE(state.analysis.inspector_open);
}

TEST_F(AnalyzeWorkspaceChain, SameGenerationRereadPreservesLiteralSelectionButNewGenerationWithdrawsIt) {
  auto state = Scene();
  ASSERT_TRUE(Capture(state));
  auto& list = state.analysis.list;
  list.Select("C0:3-5");
  auto reread = Result();
  reread->entries_symmetry = 0;
  list.SetReadSymmetry(0);
  ASSERT_TRUE(list.ApplyRead(reread));
  ASSERT_TRUE(list.SelectedChain());
  EXPECT_EQ(list.SelectedChain()->symmetry, 0);
  EXPECT_EQ(list.SelectedChain()->chain[0].faces, std::vector<int>({ 3, 5 }));
  auto without_selected = Result({ PathRow("C0:3-7", 0, { 3, 7 }) });
  without_selected->entries_symmetry = 0;
  ASSERT_TRUE(list.ApplyRead(without_selected));
  EXPECT_TRUE(list.Selection());
  EXPECT_FALSE(list.SelectedEntry());
  std::string reason;
  EXPECT_FALSE(gui::AnalysisInspectorInput(state, reason));
  EXPECT_FALSE(gui::OpenAnalysisInspector(state));
  ASSERT_TRUE(gui::AdoptAnalysisSnapshot(state, Result({}, 13)));
  EXPECT_FALSE(list.Selection());
  EXPECT_FALSE(list.SelectedChain());
  EXPECT_TRUE(list.Payload()->entries.empty());
  EXPECT_FALSE(gui::ExcludeAnalysisSelection(state));
  EXPECT_TRUE(state.filters.empty());
}
}  // namespace

TEST_F(AnalyzeWorkspaceChain, LampCaptureRetainsSubmittedValuesAndNeverSuppliesASunInspector) {
  auto state = Scene();
  state.use_lamp = true;
  state.lamp.distance = 31;
  state.lamp.altitude = 17;
  state.lamp.radius = 0.42f;
  state.lamp.eye_height = 2.1f;
  state.lamp.range = 180;
  state.lamp.has_z_min = state.lamp.has_z_max = true;
  state.lamp.z_min = -2.1f;
  state.lamp.z_max = 26;
  state.lamp.extinction_per_km = 0.7f;
  state.lamp.beam_enabled = true;
  state.lamp.beam_half_angle = 33;
  state.lamp.beam_tilt = 14;
  state.lamp.beam_azimuth = -8;
  state.lamp.spectrum_index = gui::kCustomSpectrumIndex;
  state.lamp.custom_spectrum = { { 450, 0.25f }, { 600, 0.75f } };
  state.filters = { Filter("Captured Out", 1, { "3-5" }) };
  state.layers[0].entries[0].filter_id = 0;
  state.layers[0].entries[0].proportion = 31;
  state.layers[0].entries[1].proportion = 69;
  const auto expected = state.lamp;
  auto submitted = gui::BuildScene(state, gui::SceneIntent::kSimCommit);
  ASSERT_TRUE(submitted);
  const auto* submitted_address = submitted.get();
  const auto request = state.analysis.list.BuildRequest();
  gui::CaptureAnalysisScene(state, request, std::move(submitted), 73, 10);
  const auto capture = state.analysis.capture;
  ASSERT_TRUE(capture);
  EXPECT_EQ(capture->submitted_scene.get(), submitted_address);
  EXPECT_EQ(capture->epoch, 73u);
  EXPECT_EQ(capture->document.lamp, expected);
  LUMICE_LightGeometry geometry{};
  ASSERT_EQ(LUMICE_SceneGetLightGeometry(capture->submitted_scene.get(), &geometry), LUMICE_OK);
  EXPECT_EQ(geometry.type, LUMICE_LIGHT_LAMP);
  EXPECT_FLOAT_EQ(geometry.u.lamp.radius, 0.42f);
  EXPECT_FLOAT_EQ(geometry.u.lamp.distance, 31);
  EXPECT_FLOAT_EQ(geometry.u.lamp.altitude, 17);
  EXPECT_EQ(geometry.u.lamp.beam.enabled, 1);
  EXPECT_FLOAT_EQ(geometry.u.lamp.beam.half_angle, 33);
  EXPECT_FLOAT_EQ(geometry.u.lamp.beam.tilt, 14);
  EXPECT_FLOAT_EQ(geometry.u.lamp.beam.azimuth, -8);
  EXPECT_FLOAT_EQ(geometry.u.lamp.medium.range, 180);
  EXPECT_FLOAT_EQ(geometry.u.lamp.medium.extinction, 0.0007f);
  EXPECT_FLOAT_EQ(geometry.u.lamp.medium.z_min, -2.1f);
  EXPECT_FLOAT_EQ(geometry.u.lamp.medium.z_max, 26);
  EXPECT_EQ(capture->document.layers, state.layers);
  EXPECT_EQ(capture->document.filters, state.filters);
  size_t length = 0;
  ASSERT_EQ(LUMICE_SceneToJson(capture->submitted_scene.get(), nullptr, 0, &length), LUMICE_OK);
  std::vector<char> json_text(length + 1);
  ASSERT_EQ(LUMICE_SceneToJson(capture->submitted_scene.get(), json_text.data(), json_text.size(), &length), LUMICE_OK);
  const auto submitted_json = nlohmann::json::parse(json_text.data());
  EXPECT_EQ(submitted_json["scene"]["light_source"]["spectrum"].size(), 2u);
  EXPECT_EQ(submitted_json["scene"]["light_source"]["spectrum"][0]["wavelength"], 450);
  EXPECT_EQ(submitted_json["scene"]["light_source"]["spectrum"][1]["weight"], 0.75);
  EXPECT_EQ(submitted_json["scene"]["scattering"][0]["entries"].size(), 2u);
  EXPECT_EQ(submitted_json["scene"]["scattering"][0]["entries"][0]["proportion"], 31);
  EXPECT_EQ(submitted_json["scene"]["scattering"][0]["entries"][1]["proportion"], 69);
  EXPECT_EQ(submitted_json["filter"].size(), 1u);
  EXPECT_EQ(capture->request.ray_num, request.ray_num);
  EXPECT_EQ(capture->request.roi_mode, request.roi_mode);
  EXPECT_EQ(capture->request.cone_ring_count, request.cone_ring_count);
  auto late = Result();
  late->info.snapshot_generation = 10;
  EXPECT_FALSE(gui::AdoptAnalysisSnapshot(state, late));
  auto current = Result();
  current->info.snapshot_generation = 11;
  ASSERT_TRUE(gui::AdoptAnalysisSnapshot(state, current));
  ASSERT_TRUE(state.analysis.list.ApplyRead(state.analysis.list.Payload()));
  EXPECT_FALSE(state.analysis.list.Selection());
  state.analysis.list.Select("C0:3-5");
  const auto summary = gui::AnalysisSelectionSummary(state);
  EXPECT_NE(summary.find("Wedge"), std::string::npos);
  EXPECT_NE(summary.find("physical members"), std::string::npos);
  std::string reason;
  const auto outline = gui::AnalysisInspectorInput(state, reason);
  ASSERT_TRUE(outline && outline->lamp);
  EXPECT_DOUBLE_EQ(outline->lamp->distance, expected.distance);
  EXPECT_DOUBLE_EQ(outline->lamp->range, expected.range);
  EXPECT_DOUBLE_EQ(outline->lamp->low, expected.z_min);
  EXPECT_DOUBLE_EQ(outline->lamp->high, expected.z_max);
  EXPECT_TRUE(outline->lamp->beam_enabled);
  EXPECT_NEAR(outline->sun[2], std::sin(expected.altitude * 3.14159265358979323846 / 180), 1e-12);
  EXPECT_TRUE(gui::OpenAnalysisInspector(state));
  EXPECT_TRUE(gui::WorkspaceInspector().Capabilities().has_distance_profile);
  state.lamp = {};
  state.layers.clear();
  EXPECT_EQ(capture->document.lamp, expected);
  EXPECT_FALSE(capture->document.layers.empty());
  const auto frozen_input = gui::AnalysisInspectorInput(state, reason);
  ASSERT_TRUE(frozen_input && frozen_input->lamp);
  EXPECT_EQ(*frozen_input->lamp, *outline->lamp);
  EXPECT_EQ(frozen_input->sun, outline->sun);
  EXPECT_TRUE(gui::OpenAnalysisInspector(state));
  EXPECT_TRUE(state.analysis.list.Selection());
  EXPECT_TRUE(state.analysis.inspector_open);
  state.use_lamp = false;
  EXPECT_FALSE(gui::AnalysisInspectorInput(state, reason));
  EXPECT_FALSE(gui::OpenAnalysisInspector(state));
  EXPECT_NE(state.analysis.list.Csv("t").find("not Render-equivalent"), std::string::npos);
}

TEST_F(AnalyzeWorkspaceChain, LampInspectorFollowsOnlySettledRunsAndExplicitSelectionOverridesPendingFollow) {
  auto state = Scene();
  state.use_lamp = true;
  ASSERT_TRUE(Capture(state));
  state.analysis.list.Select("C0:3-5");
  ASSERT_TRUE(gui::OpenAnalysisInspector(state));
  auto& runtime = gui::WorkspaceInspector();
  const auto input = runtime.Input();
  const auto revision = runtime.Revision();
  state.lamp.distance += 5;
  gui::SyncPathPreview(state);
  EXPECT_TRUE(state.analysis.inspector_open);
  EXPECT_FALSE(gui::AnalysisPathPreviewActive());
  EXPECT_FALSE(runtime.Display().lamp_preview);
  EXPECT_EQ(runtime.Input().lamp->distance, input.lamp->distance);

  gui::CaptureAnalysisScene(state, state.analysis.list.BuildRequest(), {}, 2, 12);
  gui::SyncPathPreview(state);
  EXPECT_TRUE(state.analysis.inspector_open);
  EXPECT_EQ(runtime.Revision(), revision);
  auto partial = Result({}, 13);
  ASSERT_TRUE(gui::AdoptAnalysisSnapshot(state, partial));
  ASSERT_TRUE(state.analysis.list.ApplyRead(partial));
  gui::SyncPathPreview(state);
  EXPECT_EQ(runtime.Input().lamp->distance, input.lamp->distance);
  EXPECT_FALSE(state.analysis.list.Selection());
  auto completed = Result({ PathRow() }, 14);
  gui::FinishAnalysisRun(state, completed, false);
  gui::SyncPathPreview(state);
  ASSERT_TRUE(state.analysis.list.SelectedChain());
  EXPECT_TRUE(state.analysis.inspector_open);
  EXPECT_EQ(runtime.Input().lamp->distance, state.lamp.distance);
  EXPECT_GT(runtime.Revision(), revision);

  gui::CaptureAnalysisScene(state, state.analysis.list.BuildRequest(), {}, 3, 14);
  auto other = Result({ PathRow("other", 0, { 1, 2 }) }, 15);
  ASSERT_TRUE(gui::AdoptAnalysisSnapshot(state, other));
  ASSERT_TRUE(state.analysis.list.ApplyRead(other));
  state.analysis.list.Select("other");
  gui::SyncPathPreview(state);
  EXPECT_EQ(runtime.Input().faces, std::vector<int>({ 1, 2 }));
  gui::FinishAnalysisRun(state, Result({ PathRow() }, 16), false);
  gui::SyncPathPreview(state);
  EXPECT_FALSE(state.analysis.list.Selection());
  EXPECT_TRUE(state.analysis.inspector_open);
  EXPECT_TRUE(runtime.Input().faces.empty());
}

TEST_F(AnalyzeWorkspaceChain, LampRoiKeepsWholeSkyInspectionAndRerunPreservesClosedHostIntent) {
  for (const bool open : { false, true }) {
    SCOPED_TRACE(open);
    [&] {
      gui::ResetAnalyzeWorkspace(false);
      auto state = Scene();
      state.use_lamp = true;
      ASSERT_TRUE(Capture(state));
      state.analysis.list.Select("C0:3-5");
      ASSERT_TRUE(gui::OpenAnalysisInspector(state));
      auto& runtime = gui::WorkspaceInspector();
      auto slice = runtime.LampSlice();
      slice.lower_m = 3.75;
      slice.upper_m = 7.25;
      runtime.SetLampQuerySlice(slice);
      state.analysis.inspector_open = open;
      gui::SyncPathPreview(state);
      const auto revision = runtime.Revision();
      const auto payload = state.analysis.list.Payload();
      // These changes are discovery controls, not new physical path identities.
      state.analysis.list.SetRegion(pres::AnalysisRegion::kPoint);
      state.analysis.list.SetConeCenter({ 0, 0, 1 }, true);
      state.analysis.list.SetDisplayRadius(4);
      gui::SyncPathPreview(state);
      EXPECT_EQ(state.analysis.list.Selection(), "C0:3-5");
      EXPECT_EQ(state.analysis.list.Payload(), payload);
      EXPECT_EQ(runtime.Revision(), revision);
      EXPECT_EQ(runtime.LampSlice(), slice);
      EXPECT_TRUE(gui::AnalysisPathPreviewActive());
      EXPECT_EQ(state.analysis.inspector_open, open);
      gui::CaptureAnalysisScene(state, state.analysis.list.BuildRequest(), {}, 2, 12);
      gui::SyncPathPreview(state);
      EXPECT_FALSE(gui::AnalysisPathPreviewActive());
      EXPECT_FALSE(runtime.Display().lamp_preview);
      // Even changing ROI while the new run is pending must not revoke follow.
      state.analysis.list.SetRegion(pres::AnalysisRegion::kWholeSky);
      state.analysis.list.SetConeCenter({ 1, 0, 0 }, true);
      gui::SyncPathPreview(state);
      gui::FinishAnalysisRun(state, Result({ PathRow() }, 13), false);
      gui::SyncPathPreview(state);
      EXPECT_EQ(state.analysis.list.Selection(), "C0:3-5");
      EXPECT_EQ(state.analysis.inspector_open, open);
      EXPECT_TRUE(gui::AnalysisPathPreviewActive());
      EXPECT_TRUE(runtime.Display().lamp_preview);
      EXPECT_EQ(runtime.LampSlice(), slice);
    }();
  }
}

TEST_F(AnalyzeWorkspaceChain, LampInspectorStopFailureAndCloseCannotMasqueradeAsMissingOrReopen) {
  for (int terminal = 0; terminal < 4; ++terminal) {
    SCOPED_TRACE(terminal);
    [&] {
      gui::ResetAnalyzeWorkspace(false);
      auto state = Scene();
      state.use_lamp = true;
      ASSERT_TRUE(Capture(state));
      state.analysis.list.Select("C0:3-5");
      ASSERT_TRUE(gui::OpenAnalysisInspector(state));
      const auto faces = gui::WorkspaceInspector().Input().faces;
      gui::CaptureAnalysisScene(state, state.analysis.list.BuildRequest(), {}, 2, 12);
      if (terminal == 0) {
        gui::FinishAnalysisRun(state, Result({}, 13), true);
      } else if (terminal == 1) {
        gui::FinishAnalysisRun(state, {}, false);
      } else if (terminal == 2) {
        gui::InterruptAnalysisRun(state);
      } else {
        state.analysis.inspector_open = false;  // Close immediately before the final read.
        gui::FinishAnalysisRun(state, Result({ PathRow() }, 13), false);
      }
      gui::SyncPathPreview(state);
      EXPECT_EQ(state.analysis.inspector_open, terminal != 3);
      EXPECT_FALSE(state.analysis.list.Selection());
      EXPECT_FALSE(gui::AnalysisPathPreviewActive());
      if (terminal != 3) {
        EXPECT_EQ(gui::WorkspaceInspector().Input().faces, faces);
      }
    }();
  }
}

TEST_F(AnalyzeWorkspaceChain, LampEmptyHostsKeepPreferencesAndWithdrawOnDomainChangesWithoutReopening) {
  auto state = Scene();
  state.use_lamp = true;
  ASSERT_TRUE(Capture(state));
  state.analysis.list.Select("C0:3-5");
  ASSERT_TRUE(gui::OpenAnalysisInspector(state));
  auto& runtime = gui::WorkspaceInspector();
  runtime.Apply({ gui::InspectorEdit::Kind::kLampOutline, 0, 0, false });
  const auto display = runtime.Display();
  gui::CaptureAnalysisScene(state, state.analysis.list.BuildRequest(), {}, 2, 12);
  state.analysis.list.SetReadSymmetry(0);  // Withdraw while no partial frame exists.
  gui::SyncPathPreview(state);
  EXPECT_TRUE(state.analysis.inspector_open);
  EXPECT_TRUE(runtime.Input().faces.empty());
  auto final = Result({ PathRow() }, 13);
  final->entries_symmetry = 0;
  gui::FinishAnalysisRun(state, final, false);
  gui::SyncPathPreview(state);
  EXPECT_FALSE(state.analysis.list.Selection());
  EXPECT_TRUE(state.analysis.inspector_open);
  EXPECT_EQ(runtime.Display().lamp_outline, display.lamp_outline);
  state.analysis.list.Select("C0:3-5");
  gui::SyncPathPreview(state);
  EXPECT_FALSE(runtime.Input().faces.empty());
  state.analysis.list.Select(std::nullopt);
  gui::SyncPathPreview(state);
  EXPECT_TRUE(state.analysis.inspector_open);
  EXPECT_TRUE(runtime.Input().faces.empty());
  EXPECT_FALSE(runtime.SelectedLampResult());
  EXPECT_FALSE(runtime.LampQueryResult());
  state.use_lamp = false;
  gui::SyncPathPreview(state);
  EXPECT_FALSE(state.analysis.inspector_open);
}
