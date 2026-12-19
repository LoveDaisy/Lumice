#include <gtest/gtest.h>

#include <limits>
#include <nlohmann/json.hpp>
#include <type_traits>

#include "gui/file_io.hpp"
#include "gui/gui_state_reconcile.hpp"
#include "presenter/shape_scalar_domain.hpp"
#include "support/gui/presenter_harness.hpp"
#include "support/gui/scene_builder.hpp"

namespace lumice::gui {
namespace {

std::string EngineJson(const GuiState& state) {
  std::string result;
  std::string warning;
  EXPECT_TRUE(BuildExportJsonOrWarn(state, &result, &warning)) << warning;
  return result;
}

GuiState ThreeEntries() {
  return test::SceneBuilder().Empty().Crystal({}).Crystal({}).Crystal({}).Layer().Entry(0).Entry(1).Entry(2).Build();
}

TEST(StableIdPool, ErasurePreservesKeysOrderAndNeverReusesIdentity) {
  static_assert(!std::is_convertible_v<EntryId, LayerId>);
  static_assert(!std::is_convertible_v<CrystalId, FilterId>);
  StableIdPool<CrystalId, std::string> pool;
  const auto a = pool.Insert("a");
  const auto b = pool.Insert("b");
  const auto c = pool.Insert("c");
  EXPECT_TRUE(pool.Erase(b));
  EXPECT_FALSE(pool.Contains(b));
  EXPECT_EQ(pool[a], "a");
  EXPECT_EQ(pool[c], "c");
  const auto d = pool.Insert("d");
  EXPECT_GT(d.value, c.value);
  EXPECT_EQ(pool.Values(), (std::vector<std::string>{ "a", "c", "d" }));
  EXPECT_FALSE(pool.Erase(b));
  EXPECT_FALSE(pool.Contains(CrystalId{ 1ull << 40 }));
  EXPECT_FALSE(pool.Erase(CrystalId{ 1ull << 40 }));
  EXPECT_THROW(pool[b], std::out_of_range);
  auto copy = pool;
  copy[c] = "changed";
  EXPECT_EQ(pool[c], "c");
}

TEST(EntryEditorPresenter, LampRejectsDormantMutationsAndKeepsSharedCrystalSemantics) {
  auto s = ThreeEntries();
  s.layers.push_back(s.layers[0]);
  s.EnsureEntityIds();
  auto presenter = test::EntryPresenter(s);
  const auto first = s.layers[0].entries[0].id;
  const auto dormant = s.layers[1].entries[0].id;
  ASSERT_TRUE(presenter.Select(dormant));
  s.use_lamp = true;
  const auto before = SerializeGuiStateJson(s);
  EXPECT_FALSE(ScatteringSequenceEditable(s));
  EXPECT_TRUE(ScatteringLayerEditable(s, 0));
  EXPECT_FALSE(ScatteringLayerEditable(s, 1));
  EXPECT_FALSE(presenter.Select(dormant));
  EXPECT_EQ(presenter.AddEntry(s.layers[1].id), EntryId{});
  EXPECT_FALSE(presenter.DeleteEntry(dormant));
  EXPECT_FALSE(presenter.DuplicateEntry(dormant));
  EXPECT_FALSE(presenter.ReorderEntry(dormant, 2));
  EXPECT_FALSE(presenter.LinkEntry(dormant, first));
  EXPECT_FALSE(presenter.LinkEntry(first, s.layers[1].entries[1].id));
  EXPECT_FALSE(presenter.UnlinkEntry(dormant));
  EXPECT_FALSE(presenter.SetEnabled(dormant, false));
  EXPECT_FALSE(presenter.SetProportion(dormant, 37));
  EXPECT_FALSE(presenter.SetAxis(1, { AxisDistType::kUniform, 90, 360 }));
  EXPECT_FALSE(presenter.SetShapeScalar(LUMICE_SHAPE_SCALAR_HEIGHT, { ShapeDistType::kNoRandom, 5, 0 }));
  presenter.ResetShape();
  presenter.ResetAxis({ AxisDist{}, AxisDist{}, AxisDist{} });
  presenter.SetFilter(FilterConfig{});
  presenter.RemoveFilter();
  EXPECT_EQ(SerializeGuiStateJson(s), before);
  ASSERT_TRUE(presenter.Select(first));
  EXPECT_TRUE(presenter.SetShapeScalar(LUMICE_SHAPE_SCALAR_HEIGHT, { ShapeDistType::kNoRandom, 5, 0 }));
  EXPECT_FLOAT_EQ(s.crystals[s.Find(dormant)->crystal_id].height.center, 5);
  s.use_lamp = false;
  EXPECT_TRUE(ScatteringSequenceEditable(s));
  EXPECT_TRUE(presenter.Select(dormant));
  EXPECT_TRUE(presenter.SetProportion(dormant, 37));
  EXPECT_TRUE(presenter.UnlinkEntry(dormant));
  EXPECT_NE(s.Find(first)->crystal_id, s.Find(dormant)->crystal_id);
}

TEST(EntryEditorPresenter, AddsIndependentEntryAndPublishesSelectionAndCreation) {
  auto s = InitDefaultState();
  auto presenter = test::EntryPresenter(s);
  const auto first = s.layers[0].entries[0];
  const auto added = presenter.AddEntry(s.layers[0].id);
  ASSERT_NE(added, first.id);
  ASSERT_NE(s.Find(added), nullptr);
  EXPECT_NE(s.Find(added)->crystal_id, first.crystal_id);
  EXPECT_EQ(s.active_entry, added);
  EXPECT_EQ(s.last_created_entry, added);
  EXPECT_EQ(s.created_entry_seq, 1u);
  EXPECT_EQ(presenter.ActiveEntry(), s.Find(added));
  EXPECT_EQ(presenter.AddEntry(LayerId{ 9999 }), EntryId{});
  EXPECT_FALSE(presenter.Select(EntryId{ 9999 }));
  EXPECT_EQ(s.created_entry_seq, 1u);
}

TEST(EntryEditorPresenter, DuplicateAlwaysSelectsWholeIndependentCopyBelowSource) {
  // No selection, source selected, another entry selected: all have the same command semantics.
  for (int selection : { -1, 0, 2 }) {
    auto s = ThreeEntries();
    auto presenter = test::EntryPresenter(s);
    const auto source_id = s.layers[0].entries[0].id;
    auto& source = *s.Find(source_id);
    source.enabled = false;
    source.proportion = 23.5f;
    s.crystals[source.crystal_id].name = "Source";
    FilterConfig filter;
    filter.name = "Draft plus rule";
    filter.param = { CompileSummand("3-5", LUMICE_CRYSTAL_PRISM), CompileSummand("3-5-", LUMICE_CRYSTAL_PRISM) };
    source.filter_id = static_cast<int>(s.filters.Insert(filter).value);
    const EntryCard before = source;
    if (selection >= 0) {
      presenter.Select(s.layers[0].entries[selection].id);
    }
    const auto copy_id = presenter.DuplicateEntry(source_id);
    if (!copy_id) {
      ADD_FAILURE() << "Duplicate failed for selection " << selection;
      continue;
    }
    const auto& copy = *s.Find(*copy_id);
    EXPECT_EQ(s.Locate(*copy_id).entry_idx, 1);
    EXPECT_EQ(copy.enabled, before.enabled);
    EXPECT_EQ(copy.proportion, before.proportion);
    EXPECT_NE(copy.crystal_id, before.crystal_id);
    EXPECT_NE(copy.filter_id, before.filter_id);
    EXPECT_EQ(s.crystals[copy.crystal_id], s.crystals[before.crystal_id]);
    if (!copy.filter_id) {
      ADD_FAILURE() << "Duplicate lost the source filter for selection " << selection;
      continue;
    }
    EXPECT_EQ(s.filters[*copy.filter_id], filter);
    EXPECT_TRUE(s.filters[*copy.filter_id].param[1].factors.empty());
    EXPECT_EQ(s.active_entry, *copy_id);
    EXPECT_EQ(s.last_created_entry, *copy_id);
    EXPECT_EQ(s.created_entry_seq, 1u);
    s.crystals[copy.crystal_id].name = "Copy";
    s.filters[*copy.filter_id].name = "Independent";
    EXPECT_EQ(s.crystals[before.crystal_id].name, "Source");
    EXPECT_EQ(s.filters[*before.filter_id].name, filter.name);
  }
}

TEST(EntryEditorPresenter, ReorderPreservesSelectionPickIdentityAndEveryEntry) {
  auto s = ThreeEntries();
  auto presenter = test::EntryPresenter(s);
  const auto a = s.layers[0].entries[0].id;
  const auto b = s.layers[0].entries[1].id;
  const auto c = s.layers[0].entries[2].id;
  presenter.Select(b);
  s.armed_mode.Arm(LinkPick{ (c).value });
  ASSERT_TRUE(presenter.ReorderEntry(a, 2));
  EXPECT_EQ(s.layers[0].entries[0].id, b);
  EXPECT_EQ(s.layers[0].entries[1].id, c);
  EXPECT_EQ(s.layers[0].entries[2].id, a);
  EXPECT_EQ(s.active_entry, b);
  EXPECT_EQ(s.LinkSource(), c);
  ASSERT_TRUE(presenter.ReorderEntry(a, 0));
  EXPECT_EQ(s.layers[0].entries[0].id, a);
  EXPECT_FALSE(presenter.ReorderEntry(a, -1));
  EXPECT_FALSE(presenter.ReorderEntry(a, 3));
  EXPECT_FALSE(presenter.ReorderEntry(EntryId{ 999 }, 0));
}

TEST(EntryEditorPresenter, DeleteChoosesNextThenPreviousAndGuardsLastEntry) {
  auto s = ThreeEntries();
  auto presenter = test::EntryPresenter(s);
  const auto a = s.layers[0].entries[0].id;
  const auto b = s.layers[0].entries[1].id;
  const auto c = s.layers[0].entries[2].id;
  presenter.Select(b);
  s.armed_mode.Arm(LinkPick{ (b).value });
  ASSERT_TRUE(presenter.DeleteEntry(b));
  EXPECT_EQ(s.active_entry, c);
  EXPECT_FALSE(s.LinkSource());
  ASSERT_TRUE(presenter.DeleteEntry(c));
  EXPECT_EQ(s.active_entry, a);
  EXPECT_FALSE(presenter.DeleteEntry(a));
  EXPECT_FALSE(presenter.DeleteEntry(b));
  const auto fresh = presenter.AddEntry(s.layers[0].id);
  EXPECT_GT(fresh.value, c.value);
  ASSERT_TRUE(presenter.DeleteEntry(fresh));
  EXPECT_EQ(s.active_entry, a);
}

TEST(EntryEditorPresenter, LinkAndUnlinkShareOnlyPoolValuesNotPrivateScalars) {
  auto s = ThreeEntries();
  auto presenter = test::EntryPresenter(s);
  const auto source = s.layers[0].entries[0].id;
  const auto target = s.layers[0].entries[2].id;
  s.Find(target)->proportion = 17.0f;
  s.Find(target)->enabled = false;
  FilterConfig filter;
  filter.SetRaypath({ "3-5" });
  s.Find(source)->filter_id = static_cast<int>(s.filters.Insert(filter).value);
  EXPECT_TRUE(presenter.LinkEntry(target, source));
  EXPECT_FALSE(presenter.LinkEntry(target, source));
  EXPECT_EQ(s.Find(target)->crystal_id, s.Find(source)->crystal_id);
  EXPECT_EQ(s.Find(target)->filter_id, s.Find(source)->filter_id);
  EXPECT_EQ(s.Find(target)->proportion, 17.0f);
  EXPECT_FALSE(s.Find(target)->enabled);
  EXPECT_TRUE(presenter.UnlinkEntry(target));
  EXPECT_NE(s.Find(target)->crystal_id, s.Find(source)->crystal_id);
  EXPECT_NE(s.Find(target)->filter_id, s.Find(source)->filter_id);
  EXPECT_FALSE(presenter.UnlinkEntry(target));
}

TEST(EntryEditorPresenter, LegacyConstructionAssignsUniqueIdsWithoutChangingValues) {
  auto s = ThreeEntries();
  const auto original = s.layers[0].entries[0].id;
  s.layers.push_back(s.layers[0]);
  s.EnsureEntityIds();
  EXPECT_EQ(s.layers[0].entries[0].id, original);
  EXPECT_NE(s.layers[0].id, s.layers[1].id);
  EXPECT_NE(s.layers[0].entries[0].id, s.layers[1].entries[0].id);
  const auto ids = s.layers;
  s.EnsureEntityIds();
  EXPECT_EQ(s.layers[1].entries[0].id, ids[1].entries[0].id);
}

TEST(EntryFilterDraft, InvalidTextHasNoCompiledPrefixAndSurvivesSelectionAndDuplicate) {
  auto s = ThreeEntries();
  auto presenter = test::EntryPresenter(s);
  const auto source = s.layers[0].entries[0].id;
  FilterConfig filter;
  for (const char* text : { "3-5-", "entry:", "3-5 & garbage" }) {
    const auto row = CompileSummand(text, LUMICE_CRYSTAL_PRISM);
    EXPECT_EQ(row.text, text);
    if (std::string(text) != "entry:") {
      EXPECT_TRUE(row.factors.empty());
    }
  }
  filter.param = { CompileSummand("3-5-", LUMICE_CRYSTAL_PRISM) };
  s.Find(source)->filter_id = static_cast<int>(s.filters.Insert(filter).value);
  presenter.Select(source);
  presenter.Select(s.layers[0].entries[1].id);
  EXPECT_EQ(s.filters[*s.Find(source)->filter_id].param[0].text, "3-5-");
  const auto copy = presenter.DuplicateEntry(source);
  ASSERT_TRUE(copy);
  EXPECT_EQ(s.filters[*s.Find(*copy)->filter_id].param[0].text, "3-5-");
}

TEST(EntryFilterDraft, DirtyEngineAndProjectSaveIgnoreUncompiledDraftRows) {
  auto s = InitDefaultState();
  const std::string engine_before = EngineJson(s);
  s.last_committed_state = GuiState::ConfigSnapshot::From(s);
  FilterConfig filter;
  filter.param = { CompileSummand("3-5-", LUMICE_CRYSTAL_PRISM) };
  SetFilter(s, s.layers[0].entries[0], filter);
  auto effects = ReconcileGuiEffects(s);
  EXPECT_FALSE(effects.need_resim);
  EXPECT_FALSE(effects.need_hard_reset);
  EXPECT_EQ(EngineJson(s), engine_before);
  const auto saved = SerializeGuiStateJson(s);
  EXPECT_EQ(saved.find("3-5-"), std::string::npos);
  GuiState loaded;
  ASSERT_TRUE(DeserializeGuiStateJson(saved, loaded));
  EXPECT_EQ(EngineJson(loaded), engine_before);
  auto& stored = s.filters[*s.layers[0].entries[0].filter_id];
  stored.param[0] = CompileSummand("3-5", LUMICE_CRYSTAL_PRISM);
  effects = ReconcileGuiEffects(s);
  EXPECT_TRUE(effects.need_resim);
  EXPECT_TRUE(effects.need_hard_reset);
  s.last_committed_state = GuiState::ConfigSnapshot::From(s);
  stored.param.push_back(CompileSummand("3-", LUMICE_CRYSTAL_PRISM));
  EXPECT_FALSE(ReconcileGuiEffects(s).need_resim);
  const auto clean_json = EngineJson(s);
  stored.param.back().text = "3-5-";
  EXPECT_FALSE(ReconcileGuiEffects(s).need_resim);
  EXPECT_EQ(EngineJson(s), clean_json);
}


TEST(EntryEditorEditing, LiveCrystalAndPrivateScalarsHaveNoCopyBackBoundary) {
  auto s = test::SceneBuilder().Build();
  auto p = test::EntryPresenter(s);
  const auto id = s.layers[0].entries[0].id;
  ASSERT_TRUE(p.Select(id));
  ASSERT_EQ(p.ActiveCrystal(), &s.crystals[s.Find(id)->crystal_id]);
  p.ActiveCrystal()->name = "Edited";
  ASSERT_TRUE(p.SetProportion(id, -5));
  EXPECT_EQ(s.Find(id)->proportion, 0);
  ASSERT_TRUE(p.SetProportion(id, 200));
  EXPECT_EQ(s.Find(id)->proportion, 100);
  EXPECT_FALSE(p.SetProportion(id, std::numeric_limits<float>::quiet_NaN()));
  ASSERT_TRUE(p.SetEnabled(id, false));
  EXPECT_FALSE(s.Find(id)->enabled);
  EXPECT_EQ(s.crystals[s.Find(id)->crystal_id].name, "Edited");
}

TEST(EntryEditorEditing, ShapeDomainClampsUserProposalsAndResetKeepsMetadataAndAxis) {
  auto s = test::SceneBuilder().Build();
  auto p = test::EntryPresenter(s);
  p.Select(s.layers[0].entries[0].id);
  auto* c = p.ActiveCrystal();
  c->name = "Keep";
  c->axis_preset = AxisPreset::kCustom;
  c->zenith.mean = 42;
  c->type = CrystalType::kPyramid;
  for (int slot = 0; slot < LUMICE_SHAPE_SCALAR_COUNT; ++slot) {
    const auto& d = ShapeScalarDomainFor(slot);
    ShapeDist proposal;
    proposal.center = -1;
    proposal.spread = 200;
    proposal.type = ShapeDistType::kUniform;
    p.SetShapeScalar(slot, proposal);
    EXPECT_FLOAT_EQ(ShapeScalarAt(*c, slot).center, d.min_value);
    EXPECT_FLOAT_EQ(ShapeScalarAt(*c, slot).spread, d.max_value);
    proposal.center = 200;
    proposal.type = ShapeDistType::kNoRandom;
    p.SetShapeScalar(slot, proposal);
    EXPECT_FLOAT_EQ(ShapeScalarAt(*c, slot).center, d.max_value);
    EXPECT_FLOAT_EQ(ShapeScalarAt(*c, slot).spread, 0);
  }
  EXPECT_FALSE(p.SetShapeScalar(-1, {}));
  p.ResetShape();
  const CrystalConfig defaults;
  for (int slot = 0; slot < LUMICE_SHAPE_SCALAR_COUNT; ++slot) {
    EXPECT_EQ(ShapeScalarAt(*c, slot), ShapeScalarAt(defaults, slot));
  }
  EXPECT_EQ(c->name, "Keep");
  EXPECT_EQ(c->axis_preset, AxisPreset::kCustom);
  EXPECT_EQ(c->zenith.mean, 42);
  EXPECT_EQ(c->type, CrystalType::kPyramid);
}

TEST(EntryEditorEditing, ShapeSyncJoinPropagatesOnlyApplicableMembersAndKeepsDormantValues) {
  auto s = test::SceneBuilder().Build();
  auto p = test::EntryPresenter(s);
  p.Select(s.layers[0].entries[0].id);
  auto& c = *p.ActiveCrystal();
  c.height.center = 4;
  c.height.sync_group = 1;  // hand-authored membership still participates in the physical group
  c.upper_h.sync_group = 1;
  c.upper_h.center = 0.3f;
  JoinSyncGroup(c, LUMICE_SHAPE_SCALAR_FACE_0, 1);
  EXPECT_EQ(c.face_distance[0].center, 4);
  EXPECT_EQ(FindGroupLeaderSlot(c, 1, -1), LUMICE_SHAPE_SCALAR_HEIGHT);
  auto proposal = c.face_distance[0];
  proposal.center = 1.5f;
  p.SetShapeScalar(LUMICE_SHAPE_SCALAR_FACE_0, proposal);
  EXPECT_EQ(c.height.center, 1.5f);
  EXPECT_EQ(c.upper_h.center, 0.3f);
  EXPECT_FALSE(IsShapeScalarSyncable(c.type, LUMICE_SHAPE_SCALAR_HEIGHT));
  EXPECT_EQ(NextUnusedSyncGroup(c), 2);
}

TEST(EntryEditorEditing, AxisChoiceRemembersPerCrystalAndCustomRenamesWithoutInventingDefinition) {
  auto s = ThreeEntries();
  auto p = test::EntryPresenter(s);
  EntryEditorView view;
  const auto first = s.layers[0].entries[0].id;
  p.Select(first);
  auto& c = *p.ActiveCrystal();
  c.zenith.mean = 23;
  const AxisTriple original{ c.zenith, c.azimuth, c.roll };
  const AxisTriple plate{ { { AxisDistType::kGauss, 0, 1 }, kAzFullUniform, kRollFreeUniform } };
  EXPECT_FALSE(p.ChooseAxisPreset(AxisPreset::kRandom, plate, view));
  EXPECT_TRUE(view.axis_memory.empty());
  ASSERT_TRUE(p.ChooseAxisPreset(AxisPreset::kPlate, plate, view));
  EXPECT_EQ(c.zenith, plate[0]);
  ASSERT_TRUE(p.ChooseAxisPreset(AxisPreset::kCustom, std::nullopt, view));
  EXPECT_EQ(c.zenith, plate[0]);
  c.zenith.mean = 67;
  p.ChooseAxisPreset(AxisPreset::kRandom, original, view);
  EXPECT_EQ(c.zenith, original[0]);
  p.ChooseAxisPreset(AxisPreset::kCustom, std::nullopt, view);
  EXPECT_EQ(c.zenith.mean, 67);
  p.Select(s.layers[0].entries[1].id);
  p.ChooseAxisPreset(AxisPreset::kPlate, plate, view);
  EXPECT_EQ(p.ActiveCrystal()->zenith, plate[0]);
  p.Select(first);
  EXPECT_EQ(p.ActiveCrystal()->zenith.mean, 67);
}

TEST(EntryEditorEditing, AxisDistributionBoundsAreSharedByEveryEditingRoute) {
  auto s = test::SceneBuilder().Build();
  auto p = test::EntryPresenter(s);
  p.Select(s.layers[0].entries[0].id);
  for (int type = 0; type < static_cast<int>(AxisDistType::kCount); ++type) {
    const auto t = static_cast<AxisDistType>(type);
    p.SetAxis(0, { t, 500, 500 });
    EXPECT_EQ(p.ActiveCrystal()->zenith.mean, 180);
    EXPECT_EQ(p.ActiveCrystal()->zenith.std, AxisSpreadMax(t));
    p.SetAxis(2, { t, 500, -1 });
    EXPECT_EQ(p.ActiveCrystal()->roll.mean, 360);
    EXPECT_EQ(p.ActiveCrystal()->roll.std, 0);
  }
  EXPECT_FALSE(p.SetAxis(3, {}));
}

TEST(EntryFilterRows, BlankAffordancesCarryOnlyIdentityAndRawDraftLivesInDocument) {
  auto s = test::SceneBuilder().Build();
  auto p = test::EntryPresenter(s);
  p.Select(s.layers[0].entries[0].id);
  EntryEditorView view;
  auto rows = p.FilterRows(view);
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_FALSE(p.ActiveFilter());
  const auto uid = rows[0].uid;
  rows[0].text = "3-5-";
  rows.push_back({ view.next_row_uid++, uid, "  " });
  p.EditFilterRows(rows, view);
  ASSERT_NE(p.ActiveFilter(), nullptr);
  EXPECT_EQ(p.ActiveFilter()->param[0].text, "3-5-");
  EXPECT_TRUE(p.ActiveFilter()->param[0].factors.empty());
  EXPECT_EQ(p.FilterRows(view).size(), 2u);
  // No text mirror: an outside writer replaces the same row while this view remains alive.
  s.filters[*p.ActiveEntry()->filter_id].param[0] = CompileSummand("3-7", LUMICE_CRYSTAL_PRISM);
  rows = p.FilterRows(view);
  EXPECT_EQ(rows[0].uid, uid);
  EXPECT_EQ(rows[0].text, "3-7");
  rows[0].text = "";
  p.EditFilterRows(rows, view);
  EXPECT_FALSE(p.ActiveFilter());
  EXPECT_EQ(p.FilterRows(view).size(), 2u);
}

TEST(EntryFilterRows, InactiveEditsPreserveImportedWildcardsAcrossRowInsertions) {
  auto s = test::SceneBuilder().Build();
  auto p = test::EntryPresenter(s);
  p.Select(s.layers[0].entries[0].id);
  FilterConfig f;
  f.SetRaypath(RaypathParams{});
  p.SetFilter(f);
  EntryEditorView view;
  auto rows = p.FilterRows(view);
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_EQ(rows[0].text, "entry:");
  const auto baseline = EngineJson(s);
  rows.insert(rows.begin(), { view.next_row_uid++, UINT64_MAX, "", { false, false } });
  p.EditFilterRows(rows, view);
  rows = p.FilterRows(view);
  EXPECT_EQ(rows.front().participation, FilterParticipation{});
  rows.front().text = "3-5";
  rows.front().participation.enabled = false;
  p.EditFilterRows(rows, view);
  ASSERT_EQ(p.ActiveFilter()->param.size(), 2u);
  EXPECT_FALSE(p.ActiveFilter()->param[0].participation.enabled);
  EXPECT_EQ(EngineJson(s), baseline);
}

TEST(EntryFilterRows, LinkedFilterCreationEditingAndRemovalKeepTheShareAtomic) {
  auto s = ThreeEntries();
  auto p = test::EntryPresenter(s);
  const auto a = s.layers[0].entries[0].id, b = s.layers[0].entries[1].id;
  ASSERT_TRUE(p.LinkEntry(b, a));
  p.Select(a);
  EntryEditorView view;
  auto rows = p.FilterRows(view);
  rows[0].text = "3-5 & len:2";
  p.EditFilterRows(rows, view);
  EXPECT_EQ(s.Find(a)->filter_id, s.Find(b)->filter_id);
  ASSERT_NE(p.ActiveFilter(), nullptr);
  EXPECT_EQ(p.ActiveFilter()->param[0].factors.size(), 2u);
  rows[0].text = "garbage";
  p.EditFilterRows(rows, view);
  EXPECT_TRUE(p.ActiveFilter()->param[0].factors.empty());
  p.RemoveFilter();
  EXPECT_FALSE(s.Find(a)->filter_id);
  EXPECT_FALSE(s.Find(b)->filter_id);
}

TEST(EntryEquivalentRows, ResidualIdentityAndVerbatimReplacementDoNotMergeDifferentPredicates) {
  const std::string text = " entry:1 & 3-1-4-5 & len:4 ";
  const auto row = DescribeEquivalentRow(text, LUMICE_CRYSTAL_PRISM);
  ASSERT_EQ(row.path, "3-1-4-5");
  EXPECT_TRUE(row.endpoints);
  EXPECT_EQ(ReplaceEquivalentPath(text, row, "3-4-1-5"), " entry:1 & 3-4-1-5 & len:4 ");
  EXPECT_EQ(row.residual, DescribeEquivalentRow("len:4 & 3-4-1-5 & entry:1", LUMICE_CRYSTAL_PRISM).residual);
  EXPECT_NE(row.residual, DescribeEquivalentRow("len:5 & 3-4-1-5 & entry:1", LUMICE_CRYSTAL_PRISM).residual);
  EXPECT_TRUE(DescribeEquivalentRow("3-1-", LUMICE_CRYSTAL_PRISM).path.empty());
  EXPECT_TRUE(DescribeEquivalentRow("3-5;3-7", LUMICE_CRYSTAL_PRISM).path.empty());
  EXPECT_TRUE(DescribeEquivalentRow("3-5 & 4-6", LUMICE_CRYSTAL_PRISM).path.empty());
}


TEST(EntryEquivalentRows, ExpansionFlagsAndPbdCoverageComeFromTheEngineOwner) {
  LUMICE_CrystalParam crystal{};
  FillCrystalParam(CrystalConfig{}, &crystal);
  const auto expanded = ExpandEquivalentPaths(crystal, "3-1-4-5", LUMICE_RAYPATH_EXPAND_COMMUTING, 0);
  ASSERT_TRUE(expanded.available);
  EXPECT_FALSE(expanded.overflow);
  EXPECT_NE(std::find(expanded.paths.begin(), expanded.paths.end(), "3-4-1-5"), expanded.paths.end());
  EXPECT_EQ(expanded.paths.size(), expanded.covered_by_pbd.size());
  const auto with_pbd =
      ExpandEquivalentPaths(crystal, "3-1-4-5", LUMICE_RAYPATH_EXPAND_COMMUTING,
                            LUMICE_RAYPATH_SYMMETRY_P | LUMICE_RAYPATH_SYMMETRY_B | LUMICE_RAYPATH_SYMMETRY_D);
  ASSERT_TRUE(with_pbd.available);
  EXPECT_EQ(with_pbd.paths, expanded.paths);
  const auto parallel = ExpandEquivalentPaths(crystal, "3-1-4-5", LUMICE_RAYPATH_EXPAND_PARALLEL_SUB, 0);
  ASSERT_TRUE(parallel.available);
  EXPECT_NE(parallel.paths, expanded.paths);
  const auto invalid = ExpandEquivalentPaths(crystal, "3-1-", LUMICE_RAYPATH_EXPAND_COMMUTING, 0);
  EXPECT_FALSE(invalid.available);
}

TEST(EntryEquivalentRows, OverflowCapacityAndRowCapsRefuseTheWholeInsertion) {
  EXPECT_EQ(EquivalentInsertionRefusal(1, { "3-5" }, false), nullptr);
  EXPECT_NE(EquivalentInsertionRefusal(1, { "3-5" }, true), nullptr);
  EXPECT_NE(EquivalentInsertionRefusal(kMaxSummandRows, { "3-5" }, false), nullptr);
  EXPECT_EQ(EquivalentInsertionRefusal(kMaxSummandRows - 1, { "3-5" }, false), nullptr);
  EXPECT_NE(EquivalentInsertionRefusal(1, { std::string(kFilterTextCapacity, '1') }, false), nullptr);
  const SumOfProducts rows{ CompileSummand("entry:2 & 3-5;3-7", LUMICE_CRYSTAL_PRISM),
                            CompileSummand("3-8-", LUMICE_CRYSTAL_PRISM) };
  EXPECT_TRUE(HasEquivalentPath(rows, "3-5", LUMICE_CRYSTAL_PRISM));
  EXPECT_TRUE(HasEquivalentPath(rows, "3-7", LUMICE_CRYSTAL_PRISM));
  EXPECT_FALSE(HasEquivalentPath(rows, "3-8", LUMICE_CRYSTAL_PRISM));
}

TEST(EntrySceneCodec, ArbitraryWireIdsAndSparseRuntimeKeysRemapToCompactExportIds) {
  auto original = ThreeEntries();
  FilterConfig rule;
  rule.SetRaypath({ "3-5" });
  SetFilter(original, original.layers[0].entries[0], rule);
  auto wire = nlohmann::json::parse(EngineJson(original));
  std::map<int, int> crystal_ids;
  int next_id = 700003;
  for (auto& crystal : wire["crystal"]) {
    crystal_ids[crystal["id"].get<int>()] = next_id;
    crystal["id"] = next_id;
    next_id += 123457;
  }
  std::map<int, int> filter_ids;
  for (auto& filter : wire["filter"]) {
    const int id = filter["id"];
    filter_ids[id] = 900001 + id;
    filter["id"] = filter_ids[id];
  }
  for (auto& entry : wire["scene"]["scattering"][0]["entries"]) {
    entry["crystal"] = crystal_ids.at(entry["crystal"].get<int>());
    const int fid = entry.value("filter", -1);
    if (fid >= 0) {
      entry["filter"] = filter_ids.at(fid);
    }
  }
  GuiState loaded;
  ASSERT_TRUE(DeserializeFromJson(wire.dump(), loaded));
  ASSERT_EQ(loaded.layers[0].entries.size(), 3u);
  EXPECT_EQ(loaded.layers[0].id.value, 1u);
  EXPECT_EQ(loaded.layers[0].entries[0].id.value, 1u);
  EXPECT_EQ(loaded.layers[0].entries[2].id.value, 3u);
  EXPECT_EQ(EngineJson(loaded), EngineJson(original));

  // Old pool-shaped project JSON uses the same arbitrary IDs with legacy reference key names.
  auto legacy = nlohmann::json{ { "crystals", wire["crystal"] },
                                { "filters", wire["filter"] },
                                { "scattering", wire["scene"]["scattering"] } };
  for (auto& filter : legacy["filters"]) {
    filter["type"] = "sop";
    filter["summands"] = { "3-5" };
  }
  for (auto& entry : legacy["scattering"][0]["entries"]) {
    entry["crystal_id"] = entry["crystal"];
    entry["filter_id"] = entry.value("filter", -1);
  }
  GuiState old_project;
  ASSERT_TRUE(DeserializeGuiStateJson(legacy.dump(), old_project));
  EXPECT_EQ(old_project.layers[0].entries.size(), 3u);
  EXPECT_EQ(old_project.filters.size(), 1u);
  EXPECT_EQ(old_project.layers[0].entries[2].id.value, 3u);

  auto presenter = test::EntryPresenter(loaded);
  const auto removed = loaded.layers[0].entries[1];
  ASSERT_TRUE(presenter.DeleteEntry(removed.id));
  ASSERT_TRUE(loaded.crystals.Erase(CrystalId{ static_cast<uint64_t>(removed.crystal_id) }));
  const auto exported = nlohmann::json::parse(EngineJson(loaded));
  ASSERT_EQ(exported["crystal"].size(), 2u);
  EXPECT_EQ(exported["crystal"][0]["id"], 0);
  EXPECT_EQ(exported["crystal"][1]["id"], 1);
  GuiState roundtrip;
  ASSERT_TRUE(DeserializeGuiStateJson(SerializeGuiStateJson(loaded), roundtrip));
  EXPECT_EQ(EngineJson(roundtrip), EngineJson(loaded));
}

}  // namespace
}  // namespace lumice::gui
