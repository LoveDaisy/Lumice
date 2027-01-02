#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include "presenter/analysis_list.hpp"

namespace lumice::presenter {
namespace {

std::shared_ptr<AnalysisListPayload> Payload(unsigned long long generation, const std::vector<double>& energies,
                                             int rings = 0, float cone_deg = 0) {
  auto payload = std::make_shared<AnalysisListPayload>();
  payload->info.present = 1;
  payload->info.snapshot_generation = generation;
  payload->info.roi_mode = rings ? LUMICE_RAYPATH_ROI_CONE : LUMICE_RAYPATH_ROI_FULL_SKY;
  payload->info.cone_ring_count = rings;
  payload->info.cone_radius_rad = cone_deg * kDeg2Rad;
  payload->info.entry_count = static_cast<int>(energies.size());
  for (size_t i = 0; i < energies.size(); ++i) {
    LUMICE_RaypathHistogramEntry entry{};
    entry.chain_len = 1;
    entry.chain[0].crystal_id = 0;
    entry.chain[0].segment_len = 2;
    entry.chain[0].segment[0] = static_cast<int>(i) + 1;
    entry.chain[0].segment[1] = static_cast<int>(i) + 2;
    std::snprintf(entry.display, sizeof(entry.display), "%d-%d", entry.chain[0].segment[0], entry.chain[0].segment[1]);
    entry.energy = energies[i];
    entry.count = 100 * (static_cast<LUMICE_RayCount>(i) + 1);
    entry.ring_count = rings;
    if (rings) {
      entry.ring_energy[i % static_cast<size_t>(rings)] = energies[i];
    }
    payload->entries.push_back(entry);
  }
  return payload;
}

LUMICE_CrystalShape Prism(bool parry = false) {
  LUMICE_CrystalShape crystal{};
  crystal.height.center = 1;
  for (auto& distance : crystal.face_distance) {
    distance.center = 1;
  }
  crystal.zenith = { LUMICE_DIST_GAUSS, 90, 0.3f };
  crystal.azimuth = { LUMICE_DIST_UNIFORM, 0, 360 };
  crystal.roll =
      parry ? LUMICE_Distribution{ LUMICE_DIST_GAUSS, 0, 0.3f } : LUMICE_Distribution{ LUMICE_DIST_UNIFORM, 0, 360 };
  return crystal;
}

// Pool 1 is referenced first (core id 0); pool 0 is core id 1, across two layers.
AnalysisDocumentValue Document() {
  AnalysisDocumentValue document;
  document.crystals = { Prism(), Prism() };
  document.layers = { { { 1, std::nullopt }, { 0, std::nullopt } }, { { 0, std::nullopt } } };
  return document;
}
std::shared_ptr<AnalysisListPayload> ExcludePayload(std::uint8_t symmetry = 3) {
  auto payload = Payload(1, { 5 });
  payload->entries_symmetry = symmetry;
  auto& segment = payload->entries[0].chain[0];
  segment.crystal_id = 1;
  segment.segment[0] = 3;
  segment.segment[1] = 5;
  // Deliberately different from the segment: filter tokens are structural faces,
  // never reparsed from the raw selection key or a GUI-facing label.
  return payload;
}

TEST(PresenterAnalysisList, ProgressEndsOnlyWhenTheOwnedResultSettles) {
  EXPECT_TRUE(AnalysisListInProgress(true, AnalysisRunStatus::kRunning));
  EXPECT_FALSE(AnalysisListInProgress(false, AnalysisRunStatus::kRunning));
  for (const bool started : { false, true }) {
    EXPECT_TRUE(AnalysisListInProgress(started, AnalysisRunStatus::kStopping));
    for (const auto terminal :
         { AnalysisRunStatus::kNotStarted, AnalysisRunStatus::kStopped, AnalysisRunStatus::kCompleted,
           AnalysisRunStatus::kFailed, AnalysisRunStatus::kInterrupted }) {
      EXPECT_FALSE(AnalysisListInProgress(started, terminal));
    }
  }
}

TEST(PresenterAnalysisList, OnlyStrictlyNewGenerationAdoptsAndClearsSelection) {
  AnalysisList list;
  EXPECT_FALSE(list.Adopt(nullptr));
  EXPECT_FALSE(list.Adopt(Payload(0, { 9 })));
  auto first = Payload(11, { 1, 5, 3 });
  ASSERT_TRUE(list.Adopt(first));
  EXPECT_EQ(list.Display().display_order, (std::vector<int>{ 1, 2, 0 }));
  EXPECT_DOUBLE_EQ(list.Display().display_total, 9);
  EXPECT_EQ(list.Display().display_ring_count, 0);
  list.Select("3-4");
  // Repeated polls, a fresh object with the same generation, and an older poll.
  for (const auto& same_or_older : { first, Payload(11, { 90 }), Payload(10, { 100 }) }) {
    EXPECT_FALSE(list.Adopt(same_or_older));
    EXPECT_EQ(list.Payload().get(), first.get());
    EXPECT_EQ(list.Selection(), std::optional<std::string>{ "3-4" });
    EXPECT_EQ(list.Display().display_order, (std::vector<int>{ 1, 2, 0 }));
  }
  ASSERT_TRUE(list.Adopt(Payload(12, { 4, 1 })));
  EXPECT_FALSE(list.Selection());
  EXPECT_EQ(list.Display().display_order, (std::vector<int>{ 0, 1 }));
  static_assert(std::is_const_v<std::remove_reference_t<decltype(*list.Payload())>>);
}

TEST(PresenterAnalysisList, ReadSymmetryAndGenerationDriveRefreshNotSelection) {
  AnalysisList list;
  EXPECT_EQ(list.Parameters().symmetry, 7);
  EXPECT_FALSE(list.EntriesNeedRefresh());
  ASSERT_TRUE(list.Adopt(Payload(7, { 1, 5, 3 })));
  EXPECT_TRUE(list.EntriesNeedRefresh());
  EXPECT_FALSE(list.RefreshEntries(nullptr));
  EXPECT_TRUE(list.EntriesNeedRefresh()) << "no server does not record a read attempt";
  ASSERT_TRUE(list.ApplyRead(Payload(7, { 1, 5, 3 })));
  EXPECT_FALSE(list.EntriesNeedRefresh());
  list.Select("2-3");
  list.SetReadSymmetry(LUMICE_RAYPATH_SYMMETRY_P);
  EXPECT_TRUE(list.EntriesNeedRefresh());
  auto reduced = Payload(8, { 4, 2 });
  reduced->entries_symmetry = LUMICE_RAYPATH_SYMMETRY_P;
  ASSERT_TRUE(list.ApplyRead(reduced));
  EXPECT_FALSE(list.EntriesNeedRefresh());
  EXPECT_EQ(list.Selection(), std::optional<std::string>{ "2-3" });
  EXPECT_EQ(list.SelectedEntry(), &reduced->entries[1]);
  // A successful read can be ahead of the poller's carried-forward generation.
  EXPECT_FALSE(list.Adopt(Payload(7, { 90 })));
  EXPECT_FALSE(list.Adopt(Payload(8, { 90 })));
  EXPECT_FALSE(list.ApplyRead(Payload(6, { 90 })));
  EXPECT_EQ(list.Payload().get(), reduced.get());
  // Same text key, now merged away: resolves to no row, never an old index.
  ASSERT_TRUE(list.ApplyRead(Payload(8, { 4 })));
  EXPECT_EQ(list.SelectedEntry(), nullptr);
  EXPECT_FALSE(list.SelectedChain());
  EXPECT_TRUE(list.EntriesNeedRefresh()) << "read under 7, requested under P";
  ASSERT_TRUE(list.Adopt(Payload(9, { 1 })));
  EXPECT_TRUE(list.EntriesNeedRefresh());
}

TEST(PresenterAnalysisList, SelectionCarriesAllLayersAndActualReadSymmetry) {
  AnalysisList list;
  EXPECT_FALSE(list.SelectedChain());
  auto payload = Payload(3, { 5 });
  auto& entry = payload->entries[0];
  entry.chain_len = 2;
  entry.chain[0] = { 1, { 1, 2 }, 2 };
  entry.chain[1] = { 4, { 3, 4, 5 }, 3 };
  std::snprintf(entry.display, sizeof(entry.display), "C1(1-2) -> C4(3-4-5)");
  payload->entries_symmetry = 3;
  ASSERT_TRUE(list.Adopt(payload));
  list.Select(entry.display);
  list.SetReadSymmetry(0);  // pending checkbox intent is NOT the row's identity
  const auto identity = list.SelectedChain();
  ASSERT_TRUE(identity);
  EXPECT_EQ(identity->symmetry, 3);
  ASSERT_EQ(identity->chain.size(), 2u);
  EXPECT_EQ(identity->chain[0].crystal_id, 1);
  EXPECT_EQ(identity->chain[0].faces, (std::vector<int>{ 1, 2 }));
  EXPECT_EQ(identity->chain[1].crystal_id, 4);
  EXPECT_EQ(identity->chain[1].faces, (std::vector<int>{ 3, 4, 5 }));
  list.Select(kRaypathAnalysisOtherRowLabel);
  EXPECT_EQ(list.SelectedEntry(), nullptr);
  EXPECT_FALSE(list.SelectedChain());
  EXPECT_EQ(list.ExcludeEligibility(Document()), AnalysisExcludeEligibility::kNoSelection);
}

TEST(PresenterAnalysisList, RadiusReprojectsImmutableRingsAndMovesRowsNotSelection) {
  AnalysisList list;
  auto payload = Payload(5, { 2, 9, 50, 60 }, 4, 4);
  payload->info.other_energy = 8;
  payload->info.other_count = 80;
  ASSERT_TRUE(list.Adopt(payload));
  EXPECT_EQ(list.Display().display_ring_count, 2) << "default 2 degrees is applied on adoption";
  EXPECT_DOUBLE_EQ(list.Display().display_total, 19);
  list.SetDisplayRadius(1);
  list.Select("1-2");
  EXPECT_EQ(list.Display().display_ring_count, 1);
  EXPECT_EQ(list.Display().display_order, (std::vector<int>{ 0, 1, 2, 3 }));
  EXPECT_DOUBLE_EQ(list.Display().display_total, 10);
  EXPECT_DOUBLE_EQ(list.Display().display_energy[2], 0);
  EXPECT_DOUBLE_EQ(list.Display().display_cumulative_pct.back(), 20);
  EXPECT_DOUBLE_EQ(list.OtherPct(), 80);
  list.SetDisplayRadius(4);
  EXPECT_EQ(list.Display().display_order, (std::vector<int>{ 3, 2, 1, 0 }));
  EXPECT_DOUBLE_EQ(list.Display().display_total, 129);
  EXPECT_NEAR(list.Display().display_cumulative_pct.back() + list.OtherPct(), 100, 1e-12);
  EXPECT_TRUE(
      std::is_sorted(list.Display().display_cumulative_pct.begin(), list.Display().display_cumulative_pct.end()));
  EXPECT_EQ(list.SelectedEntry(), &payload->entries[0]);
  EXPECT_EQ(list.Payload().get(), payload.get());
  EXPECT_DOUBLE_EQ(payload->entries[0].energy, 2);
  list.SetDisplayRadius(0.75f);
  EXPECT_EQ(list.Display().display_ring_count, 1);
  list.SetDisplayRadius(99);
  EXPECT_EQ(list.Display().display_ring_count, 4);
}

TEST(PresenterAnalysisList, TwoDirectionDomainRequestsKeepTheFullConeAndOwnBudget) {
  AnalysisList list;
  list.SeedBudget(33, true);
  list.SeedBudget(99, false);
  EXPECT_FLOAT_EQ(list.Parameters().ray_num_millions, 33);
  EXPECT_TRUE(list.Parameters().infinite);
  list.SetBudget(12.5f, false);
  list.SeedBudget(99, true);
  list.SetRegion(AnalysisRegion::kPoint);
  list.SetConeCenter({ 0.1f, 0.2f, -0.9f }, true);
  list.SetDisplayRadius(1);
  const auto request = list.BuildRequest();
  EXPECT_EQ(request.roi_mode, LUMICE_RAYPATH_ROI_CONE);
  EXPECT_FLOAT_EQ(request.cone_center[0], 0.1f);
  EXPECT_FLOAT_EQ(request.cone_center[2], -0.9f);
  EXPECT_NEAR(request.cone_radius_rad, 15 * kDeg2Rad, 1e-6f);
  EXPECT_EQ(request.cone_ring_count, 30);
  EXPECT_EQ(request.ray_num, 12500000u);
  EXPECT_EQ(request.infinite, 0);
  EXPECT_EQ(request.frame_view.width, 0);
  list.SetDisplayRadius(12);
  EXPECT_FLOAT_EQ(list.BuildRequest().cone_radius_rad, request.cone_radius_rad);
  EXPECT_EQ(list.BuildRequest().ray_num, request.ray_num);
  list.SetRegion(AnalysisRegion::kWholeSky);
  EXPECT_EQ(list.BuildRequest().roi_mode, LUMICE_RAYPATH_ROI_FULL_SKY);
  EXPECT_EQ(list.BuildRequest().ray_num, request.ray_num);
  EXPECT_EQ(list.BuildRequest().cone_ring_count, 0);
  EXPECT_EQ(list.Parameters().cone_center, (std::array<float, 3>{ 0.1f, 0.2f, -0.9f }));
}

TEST(PresenterAnalysisList, AllDocumentSwitchesResetButRevertRetainsSessionAndResult) {
  AnalysisList original;
  auto payload = Payload(7, { 5, 3 });
  ASSERT_TRUE(original.Adopt(payload));
  ASSERT_TRUE(original.ApplyRead(payload));
  original.Select("2-3");
  original.SetRegion(AnalysisRegion::kPoint);
  original.SetConeCenter({ 0, 0, -1 }, true);
  original.SetDisplayRadius(4);
  original.SetBudget(12, true);
  original.ResetDocument(AnalysisDocumentReset::kRevert);
  EXPECT_EQ(original.Payload().get(), payload.get());
  EXPECT_EQ(original.SelectedEntry(), &payload->entries[1]);
  EXPECT_FALSE(original.EntriesNeedRefresh());
  EXPECT_EQ(original.Parameters().region, AnalysisRegion::kPoint);
  EXPECT_FLOAT_EQ(original.Parameters().display_radius_deg, 4);
  EXPECT_TRUE(original.Parameters().infinite);
  for (const auto reason : { AnalysisDocumentReset::kNew, AnalysisDocumentReset::kOpenJson,
                             AnalysisDocumentReset::kOpenBlank, AnalysisDocumentReset::kOpenBaked }) {
    auto switched = original;
    switched.ResetDocument(reason);
    EXPECT_FALSE(switched.Payload());
    EXPECT_FALSE(switched.Selection());
    EXPECT_TRUE(switched.Display().display_order.empty());
    EXPECT_EQ(switched.Parameters().region, AnalysisRegion::kPoint);
    EXPECT_EQ(switched.Parameters().symmetry, 7);
    EXPECT_FALSE(switched.Parameters().cone_center_valid);
    EXPECT_FALSE(switched.Parameters().budget_initialized);
    EXPECT_FALSE(switched.EntriesNeedRefresh());
    switched.SeedBudget(99, false);
    EXPECT_FLOAT_EQ(switched.Parameters().ray_num_millions, 99);
    if (!switched.Adopt(payload)) {
      ADD_FAILURE() << "Fresh document did not adopt its first payload";
      continue;
    }
    EXPECT_TRUE(switched.EntriesNeedRefresh());
  }
}

TEST(PresenterAnalysisList, WholeSkyCsvMatchesRetainedLiteralIncludingOtherAndTakeover) {
  AnalysisList list;
  auto payload = Payload(8, { 1, 5, 3 });
  payload->info.other_energy = 3;
  payload->info.other_count = 30;
  payload->info.truncated_chain_count = 4;
  payload->entries[2].error_bound = 0.6;
  payload->entries_symmetry = LUMICE_RAYPATH_SYMMETRY_P | LUMICE_RAYPATH_SYMMETRY_D;
  ASSERT_TRUE(list.Adopt(payload));
  list.SetReadSymmetry(0);
  EXPECT_EQ(list.Csv("2026-09-13 10:30:00"),
            "# Lumice raypath analysis\n"
            "# exported_at: 2026-09-13 10:30:00\n"
            "# region: whole sky\n"
            "# symmetry: P|D\n"
            "# total_rays: 630\n"
            "# total_energy: 12\n"
            "# record_full_hits: 4\n"
            "Raypath,Energy,Cumulative %,+/-\n"
            "2-3,41.6667,41.6667,7.07\n"
            "3-4,25.0000,66.6667,5.77 (-20.00)\n"
            "1-2,8.3333,75.0000,10.00\n"
            "other (not recorded),25.0000,100.0000,-\n");
}

TEST(PresenterAnalysisList, ConeCsvUsesAnalyzedCentreAndShownRingsNotLiveIntent) {
  AnalysisList list;
  auto payload = Payload(9, { 2, 9, 50, 60 }, 4, 4);
  payload->info.other_energy = 8;
  payload->info.other_count = 80;
  payload->entries_symmetry = 0;
  payload->analyzed_cone_center = { 1, 0, 0 };
  ASSERT_TRUE(list.Adopt(payload));
  list.SetDisplayRadius(1);
  list.SetConeCenter({ 0, 0, -1 }, true);
  list.SetRegion(AnalysisRegion::kWholeSky);
  EXPECT_EQ(list.Csv("t"),
            "# Lumice raypath analysis\n"
            "# exported_at: t\n"
            "# region: point\n"
            "# cone_centre_altitude_deg: -0.00\n"
            "# cone_centre_azimuth_deg: -180.00\n"
            "# cone_request_radius_deg: 4.0\n"
            "# cone_display_radius_deg: 1.0\n"
            "# cone_rings_summed: 1 / 4\n"
            "# symmetry: no symmetry\n"
            "# total_rays: 1080\n"
            "# total_energy: 10\n"
            "# record_full_hits: 0\n"
            "Raypath,Energy,Cumulative %,+/-\n"
            "1-2,20.0000,20.0000,10.00\n"
            "other (not recorded),80.0000,100.0000,-\n");
}

TEST(PresenterAnalysisList, NoResultCsvAndRawChainCsvKeepTheirInterchangeSpelling) {
  AnalysisList list;
  EXPECT_EQ(list.Csv("t"),
            "# Lumice raypath analysis\n# exported_at: t\n"
            "# region: none (no result)\nRaypath,Energy,Cumulative %,+/-\n");
  auto payload = Payload(1, { 5 });
  std::snprintf(payload->entries[0].display, sizeof(payload->entries[0].display), "C1(3-5) -> C4(1-3)");
  ASSERT_TRUE(list.Adopt(payload));
  EXPECT_NE(list.Csv("t").find("C1(3-5) -> C4(1-3),100.0000,100.0000,10.00\n"), std::string::npos);
}

TEST(PresenterAnalysisList, FrozenPoolLabelsDriveDisplaySearchCsvAndExcludeWithoutChangingSelectionKeys) {
  AnalysisList list;
  // Dense core ids 0/1/2 refer to reordered, sparse stable pool ids 8/2/5.
  list.SetSceneDisplay({ { 0, 8 }, { 1, 2 }, { 2, 5 } }, { true, false, true });
  auto payload = Payload(1, { 5, 3 });
  auto& single = payload->entries[0];
  single.chain[0] = { 1, { 3, 5 }, 2 };
  std::snprintf(single.display, sizeof(single.display), "C1(3-5)");
  auto& chain = payload->entries[1];
  chain.chain_len = 3;
  chain.chain[0] = { 0, { 1, 3 }, 2 };
  chain.chain[1] = { 1, { 3, 5 }, 2 };
  chain.chain[2] = { 2, { 1, 2 }, 2 };
  std::snprintf(chain.display, sizeof(chain.display), "C0(1-3) -> (3-5) -> C2(1-2)");
  ASSERT_TRUE(list.Adopt(payload));
  EXPECT_EQ(list.RowLabel(single), "#2(3-5)");
  EXPECT_EQ(list.RowLabel(chain), "#8(1-3) -> (3-5) -> #5(1-2)");
  EXPECT_TRUE(list.MatchesSearch(single, "#2("));
  EXPECT_FALSE(list.MatchesSearch(single, "C1"));
  EXPECT_TRUE(list.MatchesSearch(chain, "(3-5) -> #5"));
  EXPECT_NE(list.Csv("t").find("#2(3-5),62.5000,"), std::string::npos);
  EXPECT_NE(list.Csv("t").find("#8(1-3) -> (3-5) -> #5(1-2),37.5000,"), std::string::npos);
  list.Select(single.display);
  EXPECT_EQ(list.SelectedEntry(), &single);
  list.SetReadSymmetry(0);
  auto reread = std::make_shared<AnalysisListPayload>(*payload);
  reread->entries_symmetry = 0;
  ASSERT_TRUE(list.ApplyRead(reread));
  EXPECT_EQ(list.Selection(), std::optional<std::string>{ "C1(3-5)" });
  EXPECT_EQ(list.RowLabel(*list.SelectedEntry()), "#2(3-5)");
  AnalysisDocumentValue document;
  document.crystals.resize(9, Prism());
  document.layers = { { { 8, {} }, { 2, {} }, { 5, {} } } };
  ASSERT_TRUE(list.Exclude(document));
  ASSERT_EQ(document.filters.size(), 1u);
  EXPECT_EQ(document.filters[0].name, "Exclude #2(3-5)");
  EXPECT_EQ(document.layers[0][1].filter_slot, 0);
  EXPECT_STREQ(single.display, "C1(3-5)") << "the immutable engine payload is not relabelled";
  list.SetSceneDisplay({ { 0, 8 }, { 1, 2 }, { 2, 5 } }, { false, false, false });
  EXPECT_EQ(list.RowLabel(single), "3-5");
  EXPECT_EQ(list.RowLabel(chain), "(1-3) -> (3-5) -> (1-2)");
  EXPECT_EQ(list.SelectedEntry(), &reread->entries[0]);
}

TEST(PresenterAnalysisList, MissingDisplayContextFallsBackToTheWholeRawLabel) {
  AnalysisList list;
  auto payload = Payload(1, { 5 });
  auto& entry = payload->entries[0];
  entry.chain_len = 2;
  entry.chain[0] = { 0, { 1, 3 }, 2 };
  entry.chain[1] = { 1, { 3, 5 }, 2 };
  std::snprintf(entry.display, sizeof(entry.display), "C0(1-3) -> C1(3-5)");
  ASSERT_TRUE(list.Adopt(payload));
  for (const auto& map :
       { std::map<int, int>{}, std::map<int, int>{ { 0, 8 } }, std::map<int, int>{ { 0, 8 }, { 1, -1 } } }) {
    list.SetSceneDisplay(map, { true, true });
    EXPECT_EQ(list.RowLabel(entry), entry.display);
    EXPECT_TRUE(list.MatchesSearch(entry, "c1"));
    EXPECT_NE(list.Csv("t").find(std::string(entry.display) + ','), std::string::npos);
  }
  list.SetSceneDisplay({ { 0, 8 }, { 1, 2 } }, { true });
  EXPECT_EQ(list.RowLabel(entry), entry.display) << "missing layer metadata does not partially relabel a chain";
}

TEST(PresenterAnalysisList, ExcludeDeniesEachUnsupportedCaseWithoutWriting) {
  AnalysisList list;
  auto document = Document();
  EXPECT_EQ(list.ExcludeEligibility(document), AnalysisExcludeEligibility::kNoSelection);
  auto payload = ExcludePayload();
  payload->entries[0].chain_len = 2;
  payload->entries[0].chain[1] = payload->entries[0].chain[0];
  ASSERT_TRUE(list.Adopt(payload));
  list.Select("1-2");
  EXPECT_EQ(list.ExcludeEligibility(document), AnalysisExcludeEligibility::kMultiSegment);
  EXPECT_FALSE(list.Exclude(document));
  auto single = ExcludePayload();
  single->info.snapshot_generation = 2;
  ASSERT_TRUE(list.Adopt(single));
  list.Select("1-2");
  auto missing = document;
  missing.layers = { { { 1, std::nullopt } } };
  EXPECT_EQ(list.ExcludeEligibility(missing), AnalysisExcludeEligibility::kCrystalNotInScene);
  EXPECT_FALSE(list.Exclude(missing));
  document.filters.push_back({ "keep", 0, 7, { "3-6" } });
  document.layers[1][0].filter_slot = 0;
  EXPECT_EQ(list.ExcludeEligibility(document), AnalysisExcludeEligibility::kEntryHasInFilter);
  EXPECT_FALSE(list.Exclude(document));
  ASSERT_EQ(document.filters.size(), 1u);
  EXPECT_EQ(document.filters[0].rows, (std::vector<std::string>{ "3-6" }));
  EXPECT_FALSE(document.layers[0][1].filter_slot);
  EXPECT_NE(std::string(AnalysisExcludeReason(list.ExcludeEligibility(document))).find("In filter"), std::string::npos);
  EXPECT_STREQ(AnalysisExcludeReason(AnalysisExcludeEligibility::kOk), "");
}

TEST(PresenterAnalysisList, ExcludeBindsAllUnfilteredEntriesAndUsesShownSymmetry) {
  AnalysisList list;
  ASSERT_TRUE(list.Adopt(ExcludePayload()));
  list.Select("1-2");
  list.SetReadSymmetry(7);
  auto document = Document();
  list.SetSceneDisplay({ { 0, 1 }, { 1, 0 } }, { true, false });
  ASSERT_TRUE(list.Exclude(document));
  ASSERT_EQ(document.filters.size(), 1u);
  EXPECT_EQ(document.filters[0].name, "Exclude #0(3-5)");
  EXPECT_EQ(document.filters[0].action, 1);
  EXPECT_EQ(document.filters[0].symmetry, 3);
  EXPECT_EQ(document.filters[0].rows, (std::vector<std::string>{ "3-5" }));
  EXPECT_EQ(document.layers[0][1].filter_slot, 0);
  EXPECT_EQ(document.layers[1][0].filter_slot, 0);
  EXPECT_FALSE(document.layers[0][0].filter_slot) << "core 1 is pool 0, not pool 1";
  ASSERT_TRUE(list.Exclude(document));
  EXPECT_EQ(document.filters.size(), 1u);
  EXPECT_EQ(document.filters[0].rows.size(), 1u);
  EXPECT_NE(list.Csv("t").find("#0(3-5),"), std::string::npos);
}

TEST(PresenterAnalysisList, EveryDistinctOutSlotAppendsOnceWithItsOwnSymmetry) {
  AnalysisList list;
  ASSERT_TRUE(list.Adopt(ExcludePayload(7)));
  list.Select("1-2");
  auto document = Document();
  document.filters = { { "first", 1, 1, { "3-6", "entry(1)&exit(2)" } }, { "second", 1, 2, { "1-3" } } };
  document.layers[0][1].filter_slot = 0;
  document.layers[1][0].filter_slot = 1;
  document.layers[1].push_back({ 0, 0 });  // a shared slot is not appended twice
  document.layers[1].push_back({ 0, std::nullopt });
  document.layers[1].push_back({ 0, std::nullopt });
  ASSERT_TRUE(list.Exclude(document));
  ASSERT_EQ(document.filters.size(), 3u);
  EXPECT_EQ(document.filters[0].rows, (std::vector<std::string>{ "3-6", "entry(1)&exit(2)", "3-5" }));
  EXPECT_EQ(document.filters[1].rows, (std::vector<std::string>{ "1-3", "3-5" }));
  EXPECT_EQ(document.filters[0].name, "first");
  EXPECT_EQ(document.filters[1].name, "second");
  EXPECT_EQ(document.filters[0].action, 1);
  EXPECT_EQ(document.filters[0].symmetry, 1);
  EXPECT_EQ(document.filters[1].symmetry, 2);
  EXPECT_EQ(document.filters[2].symmetry, 7);
  EXPECT_EQ(document.layers[1][2].filter_slot, 2);
  EXPECT_EQ(document.layers[1][3].filter_slot, 2);
  ASSERT_TRUE(list.Exclude(document));
  EXPECT_EQ(document.filters.size(), 3u);
  EXPECT_EQ(document.filters[0].rows.size(), 3u);
  EXPECT_EQ(document.filters[1].rows.size(), 2u);
  EXPECT_EQ(document.filters[2].rows.size(), 1u);
}

TEST(PresenterAnalysisList, PhysicalParryClassDoesNotExcludeItsDarkLabelRotations) {
  AnalysisList list;
  ASSERT_TRUE(list.Adopt(ExcludePayload(1)));
  list.Select("1-2");
  auto document = Document();
  document.crystals[0] = Prism(true);
  ASSERT_TRUE(list.Exclude(document));
  ASSERT_EQ(document.filters.size(), 1u);
  // Locked roll at zenith 90 admits no nontrivial P rotation: the lit 3-5
  // alone is the physical class. A P label filter would also drop dark 4-6.
  EXPECT_EQ(document.filters[0].symmetry, 0);
  EXPECT_EQ(document.filters[0].rows, (std::vector<std::string>{ "3-5" }));
  EXPECT_EQ(document.layers[0][1].filter_slot, document.layers[1][0].filter_slot);
}

TEST(PresenterAnalysisList, ThreeFoldShapeWritesOnlyThePhysicalRotationMembers) {
  AnalysisList list;
  ASSERT_TRUE(list.Adopt(ExcludePayload(1)));
  list.Select("1-2");
  auto document = Document();
  for (int i = 0; i < 6; ++i) {
    document.crystals[0].face_distance[i].center = i % 2 ? 1.2f : 1.0f;
  }
  ASSERT_TRUE(list.Exclude(document));
  ASSERT_EQ(document.filters.size(), 1u);
  EXPECT_EQ(document.filters[0].symmetry, 0);
  auto rows = document.filters[0].rows;
  std::sort(rows.begin(), rows.end());
  // Only 0/120/240-degree rotations preserve the alternating shape. The
  // 60-degree label rotations (4-6, 6-8, 8-4) must NOT be silently excluded.
  EXPECT_EQ(rows, (std::vector<std::string>{ "3-5", "5-7", "7-3" }));
  ASSERT_TRUE(list.Exclude(document));
  EXPECT_EQ(document.filters[0].rows.size(), 3u);
}

TEST(PresenterAnalysisList, ExpansionFailureFallsBackToLiteralAndDanglingSlotsAreNotRebound) {
  AnalysisList list;
  ASSERT_TRUE(list.Adopt(ExcludePayload(7)));
  list.Select("1-2");
  auto document = Document();
  document.crystals[0].type = -1;  // the editor capability refuses this expansion
  document.layers[1][0].filter_slot = 99;
  ASSERT_TRUE(list.Exclude(document));
  ASSERT_EQ(document.filters.size(), 1u);
  EXPECT_EQ(document.filters[0].symmetry, 0);
  EXPECT_EQ(document.filters[0].rows, (std::vector<std::string>{ "3-5" }));
  EXPECT_EQ(document.layers[0][1].filter_slot, 0);
  EXPECT_EQ(document.layers[1][0].filter_slot, 99);
}

TEST(PresenterAnalysisList, LampRoiPreservesSelectionWhileIdentityChangesRejectRetiredCompletions) {
  AnalysisList list;
  list.BeginCapture(true, 20);
  EXPECT_FALSE(list.Adopt(Payload(20, { 4 })));
  ASSERT_TRUE(list.Adopt(Payload(21, { 4 })));
  ASSERT_TRUE(list.ApplyRead(list.Payload()));
  EXPECT_FALSE(list.Selection());
  list.Select("1-2");
  const auto frozen = list.Payload();
  list.SetRegion(AnalysisRegion::kWholeSky);
  EXPECT_EQ(list.Selection(), "1-2");
  list.SetConeCenter({ 0, 0, 1 }, true);
  EXPECT_EQ(list.Selection(), "1-2");
  list.SetDisplayRadius(3);
  EXPECT_EQ(list.Selection(), "1-2");
  EXPECT_EQ(list.Payload(), frozen);
  list.Select("1-2");
  list.SetReadSymmetry(0);
  EXPECT_FALSE(list.Selection());
  EXPECT_FALSE(list.RefreshEntries(nullptr));
  EXPECT_EQ(list.Payload()->entries_symmetry, 7);
  list.Select("1-2");
  auto changed = Payload(21, { 4 });
  changed->entries_symmetry = 0;
  ASSERT_TRUE(list.ApplyRead(changed));
  EXPECT_FALSE(list.Selection());
  list.Select("1-2");
  ASSERT_TRUE(list.ApplyRead(Payload(22, { 4 })));
  EXPECT_FALSE(list.Selection());
  list.Select("1-2");
  ASSERT_TRUE(list.ApplyRead(Payload(22, {})));
  EXPECT_FALSE(list.Selection());
  EXPECT_FALSE(list.ApplyRead(Payload(20, { 8 })));
}

TEST(PresenterAnalysisList, LampOutFilterReceivesEveryPhysicalMemberWithoutChangingItsSymmetry) {
  AnalysisList list;
  list.BeginCapture(true);
  ASSERT_TRUE(list.Adopt(ExcludePayload(7)));
  list.Select("1-2");
  auto document = Document();
  document.filters = { { "literal out", 1, 0, { "1-3" } } };
  document.layers[0][1].filter_slot = 0;
  document.layers[1][0].filter_slot = 0;
  ASSERT_TRUE(list.Exclude(document));
  // P generates the six directed 60-degree refractions; D supplies their
  // reflected orbit. B adds no new words to this prism-only face sequence.
  // All twelve must be written literally, not just the displayed 3-5.
  const std::vector<std::string> expected{ "1-3", "3-5", "4-6", "5-7", "6-8", "7-3", "8-4",
                                           "5-3", "6-4", "7-5", "8-6", "3-7", "4-8" };
  auto actual = document.filters[0].rows;
  auto sorted_expected = expected;
  std::sort(actual.begin(), actual.end());
  std::sort(sorted_expected.begin(), sorted_expected.end());
  EXPECT_EQ(actual, sorted_expected);
  EXPECT_EQ(document.filters[0].symmetry, 0);
  ASSERT_TRUE(list.Exclude(document));
  EXPECT_EQ(document.filters[0].rows.size(), expected.size());
}

TEST(PresenterAnalysisList, LampAsymmetricPyramidNeverSubstitutesALabelOrbitForItsPhysicalClass) {
  AnalysisList list;
  list.BeginCapture(true);
  ASSERT_TRUE(list.Adopt(ExcludePayload(3)));
  list.Select("1-2");
  auto document = Document();
  auto& crystal = document.crystals[0];
  crystal = Prism(true);
  crystal.type = 1;
  crystal.prism_h.center = 1;
  crystal.upper_h.center = 0.7f;
  crystal.lower_h.center = 0.2f;
  crystal.upper_wedge_angle = 28;
  crystal.lower_wedge_angle = 35;
  for (int i = 0; i < 6; ++i) {
    crystal.face_distance[i].center = 1 + 0.1f * i;
  }
  ASSERT_TRUE(list.Exclude(document));
  ASSERT_EQ(document.filters.size(), 1u);
  EXPECT_EQ(document.filters[0].symmetry, 0);
  EXPECT_EQ(document.filters[0].rows, (std::vector<std::string>{ "3-5" }));
  document.filters[0].symmetry = 1;
  const auto before = document.filters[0].rows;
  EXPECT_EQ(list.ExcludeEligibility(document), AnalysisExcludeEligibility::kFilterClassMismatch);
  EXPECT_FALSE(list.Exclude(document));
  EXPECT_EQ(document.filters[0].rows, before);
}

}  // namespace
}  // namespace lumice::presenter

namespace lumice::presenter {
TEST(PresenterAnalysisList, LampFollowUsesStableCrystalAndCompletePhysicalClassRatherThanTextOrRow) {
  auto document = Document();
  AnalysisList old;
  old.BeginCapture(true);
  old.SetSceneDisplay({ { 1, 0 } }, {});
  const auto original = ExcludePayload(1);
  ASSERT_TRUE(old.Adopt(original));
  ASSERT_TRUE(old.ApplyRead(original));
  old.Select(original->entries[0].display);
  const auto identity = old.SelectedLampIdentity(document);
  ASSERT_TRUE(identity);
  ASSERT_EQ(identity->crystal_pool, 0);
  ASSERT_GT(identity->members.size(), 1u);

  AnalysisList next;
  next.BeginCapture(true);
  next.SetReadSymmetry(1);
  // First-reference numbering changed; pool identity did not. The wrong crystal
  // deliberately retains exactly the old text, while the physical rotation has new text.
  next.SetSceneDisplay({ { 0, 0 }, { 1, 1 } }, {});
  auto rows = ExcludePayload(1);
  rows->entries.push_back(rows->entries.front());
  auto& correct = rows->entries.back();
  correct.chain[0].crystal_id = 0;
  correct.chain[0].segment[0] = 4;
  correct.chain[0].segment[1] = 6;
  std::snprintf(correct.display, sizeof(correct.display), "new-representative");
  ASSERT_TRUE(next.Adopt(rows));
  ASSERT_TRUE(next.ApplyRead(rows));
  auto match = next.FindLampPath(*identity, document);
  ASSERT_EQ(match.status, LampPathMatchStatus::kMatched);
  EXPECT_EQ(match.selection, "new-representative");

  auto duplicate = std::make_shared<AnalysisListPayload>(*rows);
  duplicate->entries.push_back(correct);
  ASSERT_TRUE(next.ApplyRead(duplicate));
  EXPECT_EQ(next.FindLampPath(*identity, document).status, LampPathMatchStatus::kAmbiguous);

  auto split = std::make_shared<AnalysisListPayload>(*rows);
  split->entries_symmetry = 0;
  next.SetReadSymmetry(0);
  ASSERT_TRUE(next.ApplyRead(split));
  EXPECT_EQ(next.FindLampPath(*identity, document).status, LampPathMatchStatus::kAmbiguous);

  auto absent = std::make_shared<AnalysisListPayload>(*rows);
  absent->entries.resize(1);  // Same name/word, different crystal.
  absent->entries_symmetry = 0;
  ASSERT_TRUE(next.ApplyRead(absent));
  EXPECT_EQ(next.FindLampPath(*identity, document).status, LampPathMatchStatus::kMissing);
  next.SetReadSymmetry(7);
  EXPECT_EQ(next.FindLampPath(*identity, document).status, LampPathMatchStatus::kUnavailable);
}

TEST(PresenterAnalysisList, LampFollowHonorsAsymmetricShapeAndFaceOrder) {
  auto document = Document();
  document.crystals[0].face_distance[0].center = 1.2f;
  AnalysisList list;
  list.BeginCapture(true);
  list.SetSceneDisplay({ { 1, 0 } }, {});
  auto payload = ExcludePayload(0);
  list.SetReadSymmetry(0);
  ASSERT_TRUE(list.Adopt(payload));
  ASSERT_TRUE(list.ApplyRead(payload));
  list.Select(payload->entries[0].display);
  const auto identity = list.SelectedLampIdentity(document);
  ASSERT_TRUE(identity);
  auto reverse = std::make_shared<AnalysisListPayload>(*payload);
  std::swap(reverse->entries[0].chain[0].segment[0], reverse->entries[0].chain[0].segment[1]);
  ASSERT_TRUE(list.ApplyRead(reverse));
  EXPECT_EQ(list.FindLampPath(*identity, document).status, LampPathMatchStatus::kMissing);
  auto rotate = std::make_shared<AnalysisListPayload>(*payload);
  rotate->entries_symmetry = 1;
  list.SetReadSymmetry(1);
  rotate->entries[0].chain[0].segment[0] = 4;
  rotate->entries[0].chain[0].segment[1] = 6;
  ASSERT_TRUE(list.ApplyRead(rotate));
  EXPECT_EQ(list.FindLampPath(*identity, document).status, LampPathMatchStatus::kMissing);
  rotate = std::make_shared<AnalysisListPayload>(*rotate);
  rotate->entries[0].chain_len = 2;
  ASSERT_TRUE(list.ApplyRead(rotate));
  EXPECT_EQ(list.FindLampPath(*identity, document).status, LampPathMatchStatus::kUnavailable);
}
}  // namespace lumice::presenter
