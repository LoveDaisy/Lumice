#include <gtest/gtest.h>

#include <limits>

// Foreign forwarding-header guards must never suppress the presenter authority.
#define LUMICE_GUI_USER_DEFAULTS_HPP
#define LUMICE_GUI_DEFAULTS_DIFF_HPP
#define LUMICE_GUI_CONFIG_SUMMARY_HPP
#define LUMICE_GUI_STATE_TIERS_HPP
#define LUMICE_GUI_AXIS_PRESETS_HPP
#define LUMICE_GUI_RAY_NUM_DOMAIN_HPP
#include "presenter/config_summary_presenter.hpp"
#include "presenter/defaults_presenter.hpp"
#include "presenter/ray_num_domain.hpp"
#undef LUMICE_GUI_CONFIG_SUMMARY_HPP
#undef LUMICE_GUI_STATE_TIERS_HPP
#undef LUMICE_GUI_AXIS_PRESETS_HPP
#undef LUMICE_GUI_RAY_NUM_DOMAIN_HPP
#undef LUMICE_GUI_USER_DEFAULTS_HPP
#undef LUMICE_GUI_DEFAULTS_DIFF_HPP
// Re-inclusion exercises the presenter's own full-file guard.
#include "presenter/defaults_presenter.hpp"
#include "presenter/wedge_feedback.hpp"
#include "support/user_defaults_test_env.hpp"

namespace lumice::gui {
namespace {
using lumice::test_user_defaults::FreshOverlayDir;
using lumice::test_user_defaults::ScopedUserConfigSource;
const DefaultDiffRow* FindRow(const DefaultsPresenter& model, const char* key) {
  for (const auto& row : model.Rows())
    if (row.key_path == key)
      return &row;
  return nullptr;
}
}  // namespace
TEST(DefaultsPresenter, DiffMembershipAndValueEditsHaveSeparateAnchors) {
  SceneDocument scene;
  scene.sun.altitude = 37;
  DefaultsPresenter model;
  model.Open(scene, nlohmann::json::object());
  ASSERT_NE(FindRow(model, "sun.altitude"), nullptr);
  EXPECT_TRUE(model.Checked("sun.altitude"));
  EXPECT_FALSE(model.MembershipEdited("sun.altitude"));
  EXPECT_FALSE(model.ValueEdited(*FindRow(model, "sun.altitude")));
  scene.sun.altitude = 38;
  model.Refresh(scene);
  EXPECT_TRUE(model.ValueEdited(*FindRow(model, "sun.altitude")));
  model.SetChecked("sun.altitude", false);
  EXPECT_TRUE(model.MembershipEdited("sun.altitude"));
  nlohmann::json next;
  ASSERT_TRUE(model.Preview(scene, next));
  EXPECT_FALSE(next.contains("sun"));
}
TEST(DefaultsPresenter, CommitPersistsAllNamespacesAndReanchorsThenResetIsStaged) {
  const auto dir = FreshOverlayDir("presenter_commit");
  ScopedUserConfigSource source(UserConfigSource::kExplicitDir, dir);
  SceneDocument scene;
  scene.sun.altitude = 41;
  DefaultsPresenter model;
  model.Open(scene, nlohmann::json::object());
  WriteAxisPresetMeanToDoc(model.Working(), AxisPreset::kColumn, AxisSlot::kAzimuth, 120);
  WriteAxisPresetStdToDoc(model.Working(), AxisPreset::kColumn, AxisSlot::kZenith, 0.3f);
  WriteAxisPresetTypeToDoc(model.Working(), AxisPreset::kColumn, AxisSlot::kRoll, AxisDistType::kGauss);
  WriteWedgePresetsToDoc(model.Working(), { { 2, 0, 3 } });
  WriteWorkerCountToDoc(model.Working(), 7);
  EXPECT_FALSE(ReadActiveOverlayDoc().contains("sun"));
  ASSERT_TRUE(model.Commit(scene));
  const auto disk = ReadActiveOverlayDoc();
  EXPECT_EQ(disk["sun"]["altitude"], 41);
  EXPECT_EQ(ReadWorkerCountFromDoc(disk), 7);
  EXPECT_EQ(ReadWedgePresetsFromDoc(disk).size(), 1u);
  EXPECT_EQ(ReadAxisPresetMeanFromDoc(disk, AxisPreset::kColumn, AxisSlot::kAzimuth), 120);
  EXPECT_EQ(GetUserAxisPresetStdOverride(AxisPreset::kColumn, AxisSlot::kZenith), 0.3f);
  EXPECT_FALSE(model.MembershipEdited("sun.altitude"));
  EXPECT_FALSE(model.ValueEdited(*FindRow(model, "sun.altitude")));
  model.ResetRows();
  EXPECT_TRUE(ReadActiveOverlayDoc().contains("sun"));
  ASSERT_TRUE(model.Commit(scene));
  const auto reset = ReadActiveOverlayDoc();
  EXPECT_FALSE(reset.contains("sun"));
  EXPECT_EQ(ReadWorkerCountFromDoc(reset), 7);
  EXPECT_EQ(ReadWedgePresetsFromDoc(reset).size(), 1u);
  EXPECT_EQ(ReadAxisPresetStdFromDoc(reset, AxisPreset::kColumn, AxisSlot::kZenith), 0.3f);
}
TEST(DefaultsPresenter, FailedCommitPreservesWorkingAndCacheAndReopenDiscards) {
  ScopedUserConfigSource source(UserConfigSource::kDisabled);
  SceneDocument scene;
  DefaultsPresenter model;
  model.Open(scene, nlohmann::json::object());
  const auto previous = GetUserAxisPresetStdOverride(AxisPreset::kColumn, AxisSlot::kZenith);
  WriteAxisPresetStdToDoc(model.Working(), AxisPreset::kColumn, AxisSlot::kZenith, 2.5f);
  const auto pending = model.Working();
  EXPECT_FALSE(model.Commit(scene));
  EXPECT_EQ(model.Working(), pending);
  EXPECT_EQ(GetUserAxisPresetStdOverride(AxisPreset::kColumn, AxisSlot::kZenith), previous);
  model.Open(scene, nlohmann::json::object());
  EXPECT_FALSE(ReadAxisPresetStdFromDoc(model.Working(), AxisPreset::kColumn, AxisSlot::kZenith));
}
TEST(DefaultsPresenter, StoredEqualsFactoryStillStartsCheckedAndMalformedRootNormalizes) {
  SceneDocument scene;
  DefaultsPresenter model;
  model.Open(scene, { { "sun", { { "altitude", scene.sun.altitude } } } });
  const auto* row = FindRow(model, "sun.altitude");
  ASSERT_NE(row, nullptr);
  EXPECT_TRUE(row->has_saved_override);
  EXPECT_TRUE(model.Checked("sun.altitude"));
  model.Open(scene, nlohmann::json::array());
  EXPECT_TRUE(model.Snapshot().is_object());
}
TEST(DefaultsPresenter, PresetResolutionAndWedgeEditsStayInTheTransaction) {
  SceneDocument scene;
  DefaultsPresenter model;
  model.Open(scene, nlohmann::json::object());
  const int minimum = std::numeric_limits<int>::min();
  EXPECT_EQ(FormatMillerIndices(minimum, minimum, minimum), "{-2147483648,-2147483648,4294967296,-2147483648}");
  const auto& entry = kAxisPresets[0];
  EXPECT_FALSE(model.HasPresetOverride(entry.id));
  WriteAxisPresetMeanToDoc(model.Working(), entry.id, AxisSlot::kAzimuth, 123);
  EXPECT_TRUE(model.HasPresetOverride(entry.id));
  EXPECT_EQ(model.PresetDist(entry, AxisSlot::kAzimuth).mean, 123);
  EXPECT_EQ(model.PresetDist(entry, AxisSlot::kAzimuth).std, FactoryAxisDist(entry, AxisSlot::kAzimuth).std);
  EXPECT_FALSE(model.SetWedge(std::nullopt, { 1, 0, 1 }));
  EXPECT_FALSE(model.SetWedge(std::nullopt, { 2, 1, 3 }));
  ASSERT_TRUE(model.SetWedge(std::nullopt, { 2, 0, 3 }));
  EXPECT_FALSE(model.SetWedge(std::nullopt, { 2, 0, 3 }));
  const auto previous = model.Working();
  EXPECT_FALSE(model.SetWedge(0, { 0, 0, 3 }));
  EXPECT_FALSE(model.SetWedge(4, { 3, 0, 2 }));
  EXPECT_EQ(model.Working(), previous);
  ASSERT_TRUE(model.SetWedge(0, { 3, 0, 2 }));
  const auto saved = ReadWedgePresetsFromDoc(model.Working());
  ASSERT_EQ(saved.size(), 1u);
  EXPECT_EQ(saved[0].h, 3);
  EXPECT_TRUE(model.Snapshot().empty());
}
}  // namespace lumice::gui
