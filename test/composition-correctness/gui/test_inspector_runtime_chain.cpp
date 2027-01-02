#include <gtest/gtest.h>

#include <chrono>

#include "analytic/path_intrinsic.hpp"
#include "gui/inspector_overlay_commands.hpp"
#include "gui/views/inspector_drawing.hpp"
#include "support/inspector_fixture.hpp"

namespace {
namespace gui = lumice::gui;
namespace vm = lumice::presenter;
namespace fixture = lumice::test;
using Kind = gui::InspectorEdit::Kind;

void ExpectLampNumber(double actual, double expected) {
  if (std::isnan(expected)) {
    EXPECT_TRUE(std::isnan(actual));
  } else {
    EXPECT_DOUBLE_EQ(actual, expected);
  }
}
void ExpectLampRatio(const LUMICE_LampRatio& actual, const LUMICE_LampRatio& expected) {
  ExpectLampNumber(actual.value, expected.value);
  ExpectLampNumber(actual.standard_error, expected.standard_error);
  EXPECT_EQ(actual.precision, expected.precision);
  EXPECT_EQ(actual.replications, expected.replications);
  EXPECT_EQ(actual.useful_replications, expected.useful_replications);
  EXPECT_EQ(actual.complement_useful_replications, expected.complement_useful_replications);
}
void ExpectLampMass(const LUMICE_LampMass& actual, const LUMICE_LampMass& expected) {
  EXPECT_DOUBLE_EQ(actual.y, expected.y);
  EXPECT_EQ(actual.events, expected.events);
  ExpectLampRatio(actual.contribution, expected.contribution);
  ExpectLampRatio(actual.fraction, expected.fraction);
}
void ExpectFullLampProfile(const vm::LampDistanceProfile& profile, const vm::LampPreview& full) {
  ASSERT_TRUE(profile.available);
  ASSERT_EQ(profile.interior.size() + 2, full.bin_count);
  ExpectLampMass(profile.summary.selected, full.summary.selected);
  ExpectLampMass(profile.lower_tail.mass, full.bins[0].mass);
  ExpectLampMass(profile.upper_tail.mass, full.bins[full.bin_count - 1].mass);
  EXPECT_DOUBLE_EQ(profile.summary.exposure, full.summary.exposure);
  EXPECT_EQ(profile.reference_slice.lower_m, 0);
  EXPECT_TRUE(std::isinf(profile.reference_slice.upper_m));
  EXPECT_FALSE(profile.reference_slice.complement);
  for (std::size_t i = 0; i < profile.interior.size(); ++i) {
    SCOPED_TRACE(i);
    const auto& point = profile.interior[i];
    const auto& bin = full.bins[i + 1];
    EXPECT_DOUBLE_EQ(point.lower_m, bin.lower_m);
    EXPECT_DOUBLE_EQ(point.upper_m, bin.upper_m);
    ExpectLampMass(point.mass, bin.mass);
    ExpectLampNumber(point.y_per_m, bin.y_per_m);
    ExpectLampNumber(point.contribution_per_m, bin.contribution_per_m);
    ExpectLampNumber(point.standard_error_per_m, bin.standard_error_per_m);
    const double width = bin.upper_m - bin.lower_m;
    ExpectLampNumber(point.fraction_per_m, bin.mass.fraction.value / width);
    ExpectLampNumber(point.fraction_standard_error_per_m, bin.mass.fraction.standard_error / width);
  }
}

TEST(InspectorRuntimeChain, LampReferenceSurvivesAxisBrushResetEmptyAndRapidSelectionChanges) {
  auto frozen = fixture::InspectorLampScene();
  auto input = fixture::InspectorPrism();
  input.lamp.emplace();
  gui::AnalyzeRuntime runtime;
  EXPECT_DOUBLE_EQ(runtime.Display().splits[1], 0.32);
  runtime.Open(input, 1, frozen);
  EXPECT_DOUBLE_EQ(runtime.Display().splits[1], 0.40);
  runtime.SetInspectorOpen(true);
  runtime.SetLampPreviewEnabled(false);
  EXPECT_NE(runtime.LampPreviewStatus().find("MC Path Preview hidden"), std::string::npos);
  EXPECT_NE(runtime.LampPreviewStatus().find("sampling on CPU"), std::string::npos);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_NE(runtime.LampPreviewStatus().find("MC sample complete"), std::string::npos);
  EXPECT_EQ(runtime.LampPreviewStatus().find("Ready"), std::string::npos);
  runtime.SetLampPreviewEnabled(true);
  const auto capture = runtime.SelectedLampResult();
  const auto reference = runtime.LampReferenceResult();
  ASSERT_TRUE(capture && reference);
  ASSERT_TRUE(reference->Layer().Valid());
  ASSERT_GT(reference->sky_max_per_sr, 0);
  auto verify = [&] {
    const auto full = vm::ReduceSelectedLamp(*capture, vm::ResetLampDistanceBrush(runtime.LampSlice()), nullptr);
    ASSERT_EQ(full.error, LUMICE_OK);
    ASSERT_TRUE(runtime.DistanceProfile());
    ExpectFullLampProfile(*runtime.DistanceProfile(), full);
    EXPECT_EQ(runtime.SelectedLampResult(), capture);
    EXPECT_EQ(runtime.LampReferenceResult(), reference);
    ASSERT_EQ(reference->sky_per_sr.size(), full.atlas.count);
    for (std::size_t i = 0; i < full.atlas.count; ++i) {
      EXPECT_DOUBLE_EQ(reference->sky_per_sr[i], full.atlas.sky_per_sr[i]);
    }
    EXPECT_DOUBLE_EQ(reference->sky_max_per_sr,
                     *std::max_element(full.atlas.sky_per_sr, full.atlas.sky_per_sr + full.atlas.count));
  };
  verify();
  const auto initial = runtime.LampQueryResult();
  auto slice = vm::BrushLampDistance(runtime.LampSlice(), 4.62342, 12.609);
  runtime.SetLampQuerySlice(slice);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  const auto selected = runtime.LampQueryResult();
  ASSERT_TRUE(selected);
  EXPECT_GT(selected->summary.selected.y, 0);
  EXPECT_LT(selected->summary.selected.y, initial->summary.selected.y);
  verify();
  runtime.Apply({ Kind::kDistanceScale, 0, 0, true });
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.LampSlice().lower_m, slice.lower_m);
  EXPECT_EQ(runtime.LampSlice().upper_m, slice.upper_m);
  verify();
  runtime.Apply({ Kind::kDistanceScale, 0, 0, false });
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  verify();
  runtime.Apply({ Kind::kDistanceReset });
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  verify();
  ExpectLampMass(runtime.LampQueryResult()->summary.selected, initial->summary.selected);
  // Empty selection is the complement of the complete physical distance domain.
  runtime.Apply({ Kind::kDistanceComplement, 0, 0, true });
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.LampQueryResult());
  EXPECT_EQ(runtime.LampQueryResult()->summary.selected.events, 0u);
  EXPECT_EQ(runtime.LampQueryResult()->summary.selected.y, 0);
  for (std::size_t i = 0; i < reference->sky_per_sr.size(); ++i) {
    EXPECT_EQ(runtime.LampQueryResult()->atlas.sky_per_sr[i], 0);
  }
  verify();
  runtime.SetLampQuerySlice(vm::ComplementLampDistance(slice, true));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  const auto other = runtime.LampQueryResult();
  ASSERT_TRUE(other);
  for (std::size_t i = 0; i < reference->sky_per_sr.size(); ++i) {
    EXPECT_NEAR(selected->atlas.sky_per_sr[i] + other->atlas.sky_per_sr[i], reference->sky_per_sr[i],
                1e-12 * std::max(1.0, reference->sky_per_sr[i]));
  }
  verify();
  // Replace live selection while an axis-triggered reduction is in flight.
  runtime.Apply({ Kind::kDistanceScale, 0, 0, true });
  auto latest = vm::BrushLampDistance(runtime.LampSlice(), 2, 7);
  runtime.SetLampQuerySlice(latest);
  latest = vm::BrushLampDistance(latest, 8, 15);
  latest.complement = false;
  runtime.SetLampQuerySlice(latest);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_TRUE(runtime.LampSlice() == latest);
  const auto direct = vm::ReduceSelectedLamp(*capture, latest, nullptr);
  ASSERT_EQ(direct.error, LUMICE_OK);
  ExpectLampMass(runtime.LampQueryResult()->summary.selected, direct.summary.selected);
  verify();
  // Force real mass into both tails and verify nonuniform metre widths.
  const double span = capture->summary.max_b_m - capture->summary.min_b_m;
  ASSERT_GT(span, 0);
  latest.distance_edges_m = { capture->summary.min_b_m + 0.25 * span, capture->summary.min_b_m + 0.30 * span,
                              capture->summary.min_b_m + 0.75 * span };
  runtime.SetLampQuerySlice(latest);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  const auto full = vm::ReduceSelectedLamp(*capture, vm::ResetLampDistanceBrush(latest), nullptr);
  ASSERT_EQ(full.error, LUMICE_OK);
  ASSERT_TRUE(runtime.DistanceProfile());
  ExpectFullLampProfile(*runtime.DistanceProfile(), full);
  EXPECT_GT(runtime.DistanceProfile()->lower_tail.mass.events, 0u);
  EXPECT_GT(runtime.DistanceProfile()->upper_tail.mass.events, 0u);
  // Both displayed axes must agree for unequal metre widths and a free selected interval.
  for (const auto& bin : runtime.DistanceProfile()->interior) {
    const double right_axis = 100 * bin.fraction_per_m;
    const double linked_left = 100 * bin.contribution_per_m / full.summary.selected.contribution.value;
    EXPECT_NEAR(right_axis, linked_left, 1e-12 * std::max(1.0, right_axis));
  }
  EXPECT_DOUBLE_EQ(runtime.LampQueryResult()->summary.selected.fraction.value,
                   runtime.LampQueryResult()->summary.selected.y / full.summary.selected.y);
  // A resample with identical external IDs must not reuse reference data from the old run.
  runtime.CancelLampPreview();
  EXPECT_FALSE(runtime.LampReferenceResult());
  EXPECT_FALSE(runtime.DistanceProfile());
  runtime.SetLampPreviewEnabled(false);
  runtime.RetryLampSample();
  EXPECT_FALSE(runtime.Display().lamp_preview);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.LampReferenceResult());
  EXPECT_NE(runtime.LampReferenceResult()->summary.run, reference->summary.run);
  EXPECT_NE(runtime.LampReferenceResult(), reference);
  runtime.Apply({ Kind::kSplit, 0, 0, false, { .74, .42, .5 } });
  runtime.Reset(true);
  EXPECT_DOUBLE_EQ(runtime.Display().splits[1], .32);
  runtime.Open(input, 2, frozen);
  EXPECT_DOUBLE_EQ(runtime.Display().splits[1], .42);
}

TEST(InspectorRuntimeChain, LampReferenceDistinguishesZeroPhotometryFromUnavailableAndCancelled) {
  auto frozen = fixture::InspectorLampScene();
  ASSERT_TRUE(frozen.scene);
  LUMICE_Scene* infrared = nullptr;
  ASSERT_EQ(LUMICE_SceneMergePatch(frozen.scene.get(),
                                   R"({"scene":{"light_source":{"spectrum":[{"wavelength":850,"weight":1}]}}})",
                                   &infrared, nullptr),
            LUMICE_OK);
  frozen.scene.reset(infrared, LUMICE_SceneDestroy);
  const auto capture = vm::CaptureSelectedLamp(frozen, { 3, 5 }, nullptr);
  ASSERT_EQ(capture.error, LUMICE_OK);
  ASSERT_TRUE(capture.summary.has_estimate);
  const auto reference = vm::MakeLampPathReference(capture, {}, nullptr);
  ASSERT_EQ(reference.error, LUMICE_OK);
  EXPECT_TRUE(reference.Layer().Valid());
  EXPECT_EQ(reference.sky_max_per_sr, 0);
  for (const auto& profile : reference.profiles) {
    EXPECT_TRUE(profile.available);
    for (const auto& bin : profile.interior) {
      EXPECT_EQ(bin.contribution_per_m, 0);
      EXPECT_TRUE(std::isnan(bin.fraction_per_m));
      EXPECT_TRUE(std::isnan(bin.standard_error_per_m));
      EXPECT_EQ(bin.mass.contribution.precision, LUMICE_LAMP_PRECISION_NO_USEFUL_SAMPLES);
      EXPECT_EQ(bin.mass.fraction.precision, LUMICE_LAMP_PRECISION_UNAVAILABLE);
    }
  }
  LUMICE_QueryControl* raw = nullptr;
  ASSERT_EQ(LUMICE_QueryControlCreate(&raw), LUMICE_OK);
  const std::shared_ptr<LUMICE_QueryControl> control(raw,
                                                     [](LUMICE_QueryControl* p) { LUMICE_QueryControlDestroy(&p); });
  LUMICE_QueryControlCancel(control.get());
  const auto stopped = vm::MakeLampPathReference(capture, {}, control.get());
  EXPECT_FALSE(stopped.Layer().Valid());
  EXPECT_FALSE(stopped.profiles[0].available);
  EXPECT_FALSE(stopped.profiles[1].available);
  EXPECT_TRUE(std::isnan(stopped.sky_max_per_sr));
  EXPECT_EQ(stopped.summary.status, LUMICE_LAMP_QUERY_CANCELLED);
}

TEST(InspectorRuntimeChain, LampInspectorSamplesAutomaticallyAndDistanceSlicesReuseOnlyTheLatestCapture) {
  auto frozen = fixture::InspectorLampScene();
  ASSERT_TRUE(frozen.scene);
  auto input = fixture::InspectorPrism();
  input.lamp.emplace();
  input.lamp->distance = 20;
  gui::AnalyzeRuntime runtime;
  runtime.SetInspectorOpen(false);
  runtime.SetMainSkyOpen(true);
  runtime.Open(input, 1, frozen);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Snapshot().lamp);
  const auto outline = runtime.Snapshot().lamp;
  EXPECT_TRUE(runtime.Capabilities().has_sky_raster);
  EXPECT_TRUE(runtime.Capabilities().has_distance_profile);
  EXPECT_FALSE(runtime.Display().lamp_preview);
  EXPECT_FALSE(runtime.SelectedLampResult());
  EXPECT_FALSE(runtime.LampQueryResult());
  runtime.SetInspectorOpen(true);
  EXPECT_FALSE(runtime.Display().lamp_preview);
  EXPECT_TRUE(runtime.SelectedLampBusy());
  runtime.SetLampPreviewEnabled(true);
  EXPECT_EQ(runtime.Snapshot().lamp, outline);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  const auto capture = runtime.SelectedLampResult();
  const auto whole = runtime.LampQueryResult();
  ASSERT_TRUE(capture && whole);
  ASSERT_EQ(capture->error, LUMICE_OK);
  ASSERT_EQ(capture->summary.status, LUMICE_SELECTED_LAMP_COMPLETE) << runtime.LampPreviewStatus();
  ASSERT_EQ(whole->summary.status, LUMICE_LAMP_QUERY_COMPLETE);
  ASSERT_GT(capture->summary.events, 0u);
  EXPECT_LE(capture->summary.retained_bytes, vm::SelectedLampCapture::kMemoryBytes);
  EXPECT_LE(whole->summary.payload_bytes, vm::LampPreview::kMemoryBytes);
  EXPECT_EQ(whole->summary.capture_id, 71);
  EXPECT_EQ(whole->summary.discovery_generation, 19);
  EXPECT_TRUE(runtime.PathRaster().Valid());
  EXPECT_EQ(runtime.PathRaster().layout, vm::SkyRasterLayout::kEqualSolidAngleAtlas);
  EXPECT_EQ(runtime.PathRaster().pixels, whole->atlas.sky_per_sr);
  EXPECT_FALSE(runtime.Snapshot().raster.requested);  // No MC owner in the analytic LRU snapshot.
  const auto whole_layer = runtime.PathRaster();
  vm::LampQuerySlice slice;
  slice.lower_m = 4;
  slice.upper_m = 10;
  slice.distance_edges_m = { 4, 10 };
  auto brush = fixture::InspectorCommand(Kind::kDistanceBrush);
  brush.vector = { slice.lower_m, slice.upper_m, 0 };
  runtime.Apply(brush);
  EXPECT_EQ(runtime.LampSlice().distance_edges_m, vm::LampQuerySlice{}.distance_edges_m);
  EXPECT_FALSE(runtime.SelectedLampBusy());
  EXPECT_TRUE(runtime.LampQueryBusy());
  EXPECT_FALSE(runtime.PathRaster().Valid());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.SelectedLampResult(), capture);
  EXPECT_NE(runtime.PathRaster().revision, whole_layer.revision);
  const auto selected = runtime.LampQueryResult();
  ASSERT_TRUE(selected);
  EXPECT_NE(selected, whole);
  EXPECT_EQ(selected->summary.run, whole->summary.run);
  EXPECT_EQ(selected->bin_count, 66u);
  EXPECT_EQ(selected->atlas.columns, 256u);
  EXPECT_EQ(selected->atlas.rows, 128u);
  ASSERT_TRUE(runtime.DistanceProfile());
  EXPECT_EQ(runtime.DistanceProfile()->summary.run, whole->summary.run);
  EXPECT_DOUBLE_EQ(runtime.DistanceProfile()->summary.selected.y, whole->summary.selected.y);
  EXPECT_EQ(runtime.PathRaster().pixels, selected->atlas.sky_per_sr);
  const auto oracle = vm::ReduceSelectedLamp(*capture, runtime.LampSlice(), nullptr);
  ASSERT_EQ(oracle.error, LUMICE_OK);
  ASSERT_EQ(oracle.atlas.count, selected->atlas.count);
  for (std::size_t pixel = 0; pixel < oracle.atlas.count; ++pixel) {
    EXPECT_DOUBLE_EQ(runtime.PathRaster().pixels[pixel], oracle.atlas.sky_per_sr[pixel]);
  }
  EXPECT_LE(selected->summary.selected.y, whole->summary.selected.y);
  EXPECT_DOUBLE_EQ(runtime.PathRaster().normalization_max, runtime.LampReferenceResult()->sky_max_per_sr);
  runtime.Apply({ Kind::kLampPreviewAuto, 0, 0, true });
  EXPECT_LT(runtime.PathRaster().normalization_max, 0);
  runtime.Apply({ Kind::kLampPreviewAuto, 0, 0, false });
  EXPECT_DOUBLE_EQ(runtime.PathRaster().normalization_max, runtime.LampReferenceResult()->sky_max_per_sr);
  EXPECT_FALSE(runtime.Busy());
  EXPECT_EQ(runtime.LampQueryResult(), selected);
  runtime.Apply({ Kind::kDistanceScale, 0, 0, true });
  EXPECT_TRUE(runtime.LampQueryBusy());
  EXPECT_FALSE(runtime.SelectedLampBusy());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.SelectedLampResult(), capture);
  EXPECT_EQ(runtime.LampSlice().lower_m, slice.lower_m);
  EXPECT_EQ(runtime.LampSlice().upper_m, slice.upper_m);
  ASSERT_TRUE(runtime.DistanceProfile());
  EXPECT_EQ(runtime.DistanceProfile()->reference_slice.distance_scale, vm::LampDistanceScale::kLog);
  EXPECT_GT(runtime.DistanceProfile()->interior.front().lower_m, 0);
  EXPECT_DOUBLE_EQ(runtime.DistanceProfile()->summary.selected.y, whole->summary.selected.y);
  const auto full_log = vm::ReduceSelectedLamp(*capture, vm::ResetLampDistanceBrush(runtime.LampSlice()), nullptr);
  ASSERT_EQ(full_log.error, LUMICE_OK);
  ASSERT_EQ(runtime.DistanceProfile()->interior.size() + 2, full_log.bin_count);
  for (std::size_t i = 0; i < runtime.DistanceProfile()->interior.size(); ++i) {
    EXPECT_DOUBLE_EQ(runtime.DistanceProfile()->interior[i].mass.y, full_log.bins[i + 1].mass.y) << i;
  }
  runtime.Apply({ Kind::kDistanceComplement, 0, 0, true });
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.LampQueryResult());
  EXPECT_NEAR(selected->summary.selected.y + runtime.LampQueryResult()->summary.selected.y, whole->summary.roi.y,
              1e-10 * whole->summary.roi.y);
  EXPECT_EQ(runtime.SelectedLampResult(), capture);
  EXPECT_EQ(runtime.Snapshot().lamp, outline);
  runtime.Apply({ Kind::kDistanceReset });
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.SelectedLampResult(), capture);
  EXPECT_DOUBLE_EQ(runtime.LampQueryResult()->summary.selected.y, whole->summary.roi.y);
  EXPECT_FALSE(runtime.LampSlice().complement);
  runtime.SetInspectorOpen(true);
  runtime.SetMainSkyOpen(false);
  runtime.Apply(brush);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_TRUE(runtime.PathRaster().Valid());
  EXPECT_EQ(runtime.SelectedLampResult(), capture);
  // A nominal analytic edit cannot alter the frozen physical capture identity.
  EXPECT_EQ(runtime.Input().ensemble.zenith.center, input.ensemble.zenith.center);
  runtime.SetLampPreviewEnabled(false);
  EXPECT_FALSE(runtime.PathRaster().Valid());
  EXPECT_EQ(runtime.SelectedLampResult(), capture);
  EXPECT_TRUE(runtime.LampQueryResult());
  EXPECT_TRUE(runtime.DistanceProfile());
  runtime.SetInspectorOpen(false);
  EXPECT_FALSE(runtime.SelectedLampResult());
  EXPECT_FALSE(runtime.LampQueryResult());
}

TEST(InspectorRuntimeChain, LampWorkersCancelIndependentlyAndFenceSupersededRowsAndScenes) {
  auto frozen = fixture::InspectorLampScene();
  ASSERT_TRUE(frozen.scene);
  auto input = fixture::InspectorPrism();
  input.lamp.emplace();
  gui::AnalyzeRuntime runtime;
  runtime.SetInspectorOpen(false);
  runtime.SetMainSkyOpen(true);
  runtime.Open(input, 1, frozen);
  runtime.SetLampPreviewEnabled(true);  // Starts despite the active analytic trace.
  EXPECT_TRUE(runtime.SelectedLampBusy());
  runtime.CancelLampPreview();
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_TRUE(runtime.LampPreviewCancelled());
  runtime.SetLampPreviewEnabled(false);  // Automatic canvas withdrawal is not retry authority.
  runtime.SetInspectorOpen(true);
  EXPECT_TRUE(runtime.LampPreviewCancelled());
  EXPECT_FALSE(runtime.SelectedLampBusy());
  EXPECT_FALSE(runtime.SelectedLampResult());
  EXPECT_FALSE(runtime.LampQueryResult());
  ASSERT_TRUE(runtime.Snapshot().lamp);  // Analytic work survived MC cancellation.
  runtime.SetInspectorOpen(false);
  const auto outline = runtime.Snapshot().lamp;
  runtime.SetLampPreviewEnabled(true);
  EXPECT_TRUE(runtime.SelectedLampBusy());
  auto next = input;
  next.faces = { 4, 6 };
  auto latest = frozen;
  latest.capture_id = 72;
  latest.discovery_generation = 20;
  const auto start = std::chrono::steady_clock::now();
  runtime.Open(next, 1, latest);
  EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::milliseconds(500));
  EXPECT_FALSE(runtime.SelectedLampResult());
  EXPECT_FALSE(runtime.LampQueryResult());
  EXPECT_FALSE(runtime.LampReferenceResult());
  EXPECT_FALSE(runtime.DistanceProfile());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.LampQueryResult());
  EXPECT_EQ(runtime.LampQueryResult()->summary.capture_id, 72);
  EXPECT_EQ(runtime.LampQueryResult()->summary.discovery_generation, 20);
  ASSERT_TRUE(runtime.LampReferenceResult());
  EXPECT_EQ(runtime.LampReferenceResult()->summary.capture_id, 72);
  EXPECT_EQ(runtime.LampReferenceResult()->summary.discovery_generation, 20);
  EXPECT_NE(runtime.Snapshot().lamp, outline);
  // Returning to a cached analytic row must retrace MC, never resurrect an old capture.
  runtime.Open(input, 1, frozen);
  EXPECT_FALSE(runtime.SelectedLampResult());
  EXPECT_FALSE(runtime.LampQueryResult());
  EXPECT_FALSE(runtime.LampReferenceResult());
  EXPECT_EQ(runtime.Snapshot().lamp, outline);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  auto slice = runtime.LampSlice();
  slice.complement = true;
  runtime.SetLampQuerySlice(slice);
  EXPECT_TRUE(runtime.LampQueryBusy());
  runtime.SetMainSkyOpen(false);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_FALSE(runtime.PathRaster().Valid());
  EXPECT_FALSE(runtime.LampQueryResult());
  runtime.SetMainSkyOpen(true);
  runtime.Cancel();
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_FALSE(runtime.SelectedLampResult());
  runtime.Open(fixture::InspectorPrism(), 2);
  EXPECT_FALSE(runtime.LampQueryResult());
  runtime.Reset();  // Joins the active Sun and spatial workers before releasing ownership.
  EXPECT_FALSE(runtime.Busy());
  EXPECT_FALSE(runtime.SelectedLampResult());
}

TEST(InspectorRuntimeChain, DiscoveryConeInspectsTheSameWholeSkyPath) {
  auto frozen = fixture::InspectorLampScene(200);
  ASSERT_TRUE(frozen.scene);
  frozen.roi.cone = 1;
  frozen.roi.outgoing_center[0] = -1;
  frozen.roi.radius_rad = .5f;
  auto input = fixture::InspectorPrism();
  input.lamp.emplace();
  gui::AnalyzeRuntime runtime;
  runtime.SetInspectorOpen(true);
  runtime.Open(input, 1, frozen);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.LampQueryResult());
  EXPECT_TRUE(runtime.LampQueryResult()->Layer().Valid());
  ASSERT_TRUE(runtime.DistanceProfile());
  const auto populated = [&] {
    std::size_t count = 0;
    for (const auto& bin : runtime.DistanceProfile()->interior) {
      count += bin.mass.events;
    }
    return count;
  };
  EXPECT_GT(populated(), 0u);
  EXPECT_GT(runtime.DistanceProfile()->interior.back().upper_m, 18);
  runtime.Apply({ Kind::kDistanceScale, 0, 0, true });
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_GT(populated(), 0u);
  runtime.Apply({ Kind::kDistanceScale, 0, 0, false });
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  const auto cone_capture = runtime.SelectedLampResult();
  const auto cone_query = runtime.LampQueryResult();
  frozen.roi = {};
  const auto whole_capture = vm::CaptureSelectedLamp(frozen, input.faces, nullptr);
  const auto whole_query = vm::ReduceSelectedLamp(whole_capture, {}, nullptr);
  ASSERT_EQ(whole_query.error, LUMICE_OK);
  EXPECT_EQ(cone_capture->summary.events, whole_capture.summary.events);
  EXPECT_DOUBLE_EQ(cone_query->summary.selected.y, whole_query.summary.selected.y);
  ASSERT_EQ(cone_query->atlas.count, whole_query.atlas.count);
  for (std::size_t i = 0; i < whole_query.atlas.count; ++i) {
    EXPECT_DOUBLE_EQ(cone_query->atlas.sky_per_sr[i], whole_query.atlas.sky_per_sr[i]);
  }
}

TEST(InspectorRuntimeChain, LampOutlineUsesFrozenMetricBoundsWithoutSunDerivedPayloads) {
  const auto check = [](bool column, double latitude = 0) {
    SCOPED_TRACE(column ? "2-DOF fixed-tilt spin" : "1-DOF Parry");
    auto input = fixture::InspectorPrism();
    if (column) {
      input.law.roll = { 1, 0, 360 };
      input.ensemble.roll = { 1, 0, 360 };
      input.law.latitude.center = latitude;
      input.ensemble.zenith.center = 90 - latitude;
    }
    input.lamp = vm::InspectorLamp{};
    input.lamp->distance = 20;
    input.lamp->range = 70;
    input.lamp->low = -1;
    input.lamp->high = 15;
    gui::AnalyzeRuntime runtime;
    runtime.SetInspectorOpen(false);
    runtime.SetMainSkyOpen(true);
    runtime.SetBandSumEnabled(true);  // A Sun preference must not trigger Lamp resampling.
    runtime.Open(input, 91);
    ASSERT_TRUE(fixture::DrainInspector(runtime));
    ASSERT_TRUE(runtime.Snapshot().lamp);
    const auto overlay = runtime.Snapshot().lamp;
    ASSERT_FALSE(overlay->lines.empty());
    EXPECT_FALSE(overlay->incomplete);
    EXPECT_EQ(runtime.LampGeometryStatus().find("refused"), std::string::npos);
    if (overlay->PartialCoverage()) {
      EXPECT_NE(runtime.LampGeometryStatus().find("Outline (partial)"), std::string::npos);
    }
    bool warning = true;
    const gui::views::InspectorFrame frame{
      runtime.Model(), runtime.Input(), runtime.Snapshot(), runtime.Display(), runtime.LampGeometryStatus(),
      runtime.Busy()
    };
    gui::views::InspectorStatusText(frame, warning);
    EXPECT_FALSE(warning);
    EXPECT_NE(overlay->Diagnostics().find("unresolved"), std::string::npos);
    EXPECT_NE(overlay->Diagnostics().find("placement_continua"), std::string::npos);
    EXPECT_EQ(runtime.Model().Curves().dimension, column ? 2 : 1);
    ASSERT_FALSE(overlay->reports.empty());
    for (const auto& report : overlay->reports) {
      EXPECT_EQ(report.error, LUMICE_OK);
      EXPECT_EQ(report.info.globally_complete, 0);
      EXPECT_GT(report.info.evaluations, 0);
    }
    for (const auto& line : overlay->lines) {
      EXPECT_EQ(line.distance.size(), line.sky.size());
      for (size_t i = 0; i < line.sky.size(); ++i) {
        const double z = line.distance[i] * line.sky[i][2];
        EXPECT_LE(line.distance[i], 70 + 1e-9);
        EXPECT_GE(z, -1 - 1e-9);
        EXPECT_LE(z, 15 + 1e-9);
      }
    }
    EXPECT_FALSE(runtime.Snapshot().sphere);
    EXPECT_TRUE(runtime.Snapshot().profiles.empty());
    EXPECT_FALSE(runtime.Snapshot().raster.requested);
    EXPECT_FALSE(runtime.Model().Selection().arc);
    runtime.Apply({ Kind::kSkyPoint, 0, 0, false, { 1, 0, 0 } });
    runtime.Apply({ Kind::kProfile, static_cast<int>(gui::InspectorProfile::kFiber) });
    EXPECT_FALSE(runtime.Busy());
    EXPECT_FALSE(runtime.Model().Selection().sky);
    EXPECT_FALSE(runtime.Snapshot().fiber_sky);
    runtime.Apply({ Kind::kLampOutline });
    runtime.Apply({ Kind::kLampOutline, 0, 0, true });
    EXPECT_EQ(runtime.Snapshot().lamp, overlay);
    EXPECT_FALSE(runtime.Busy());
    input.lamp->distance = 40;
    input.lamp->range = 140;
    input.lamp->low = -2;
    input.lamp->high = 30;
    runtime.Open(input, 91);
    ASSERT_TRUE(fixture::DrainInspector(runtime));
    ASSERT_TRUE(runtime.Snapshot().lamp);
    EXPECT_NE(runtime.Snapshot().lamp, overlay);
    ASSERT_EQ(runtime.Snapshot().lamp->lines.size(), overlay->lines.size());
    EXPECT_NEAR(runtime.Snapshot().lamp->lines.front().distance.front(), 2 * overlay->lines.front().distance.front(),
                1e-8);
    input.lamp->low = 1;
    runtime.Open(input, 91);
    runtime.Apply({ Kind::kEyeAdjacent, 0, 0, true });
    EXPECT_FALSE(runtime.Display().eye_adjacent);
    runtime.Cancel();
    ASSERT_TRUE(fixture::DrainInspector(runtime));
    EXPECT_FALSE(runtime.Snapshot().lamp);
  };
  check(false);
  check(true);
  check(true, 25);
}

TEST(InspectorRuntimeChain, GrazingEligibilityAndStoppedCoverageUseTheMergedCapability) {
  auto input = fixture::InspectorPrism();
  vm::AnalyzeViewModel model;
  model.SetRecommendation(input.law);
  EXPECT_NE(vm::InspectorGrazingUnavailable(input, model), nullptr);
  model.ChooseSkeleton(vm::Skeleton::kColumn);
  EXPECT_EQ(vm::InspectorGrazingUnavailable(input, model), nullptr);
  auto commands = gui::inspector_overlays::Grazing({}, model, input);
  EXPECT_TRUE(commands[0].available && commands[1].available);
  EXPECT_FALSE(commands[0].selected || commands[1].selected);
  EXPECT_NE(std::string(commands[0].notice).find("finite aperture ignored"), std::string::npos);
  commands = gui::inspector_overlays::Grazing({}, model, input, false, "Lamp discovery only");
  EXPECT_FALSE(commands[0].available || commands[1].available);
  EXPECT_STREQ(commands[0].reason, "Lamp discovery only");
  input.faces = { 3 };
  EXPECT_NE(vm::InspectorGrazingUnavailable(input, model), nullptr);
  input.faces = { 3, 5 };
  for (auto family : { vm::Skeleton::kRandom, vm::Skeleton::kPlate, vm::Skeleton::kParry }) {
    model.ChooseSkeleton(family);
    EXPECT_NE(vm::InspectorGrazingUnavailable(input, model), nullptr);
  }
  model.ChooseSkeleton(vm::Skeleton::kLowitz);
  LUMICE_AnalyzeManifold manifold{};
  ASSERT_EQ(model.Manifold(manifold), LUMICE_OK);
  EXPECT_EQ(vm::InspectorGrazingUnavailable(input, model), nullptr);
  vm::CurveSet curves;
  vm::MemberTrace member;
  member.faces = input.faces;
  curves.members.push_back(member);
  vm::QueryTicket stopped;
  stopped.RequestStop();
  const auto result = vm::QueryInspectorGrazing(input, manifold, curves, &stopped);
  ASSERT_EQ(result.reports.size(), 1u);
  EXPECT_TRUE(result.incomplete);
  EXPECT_EQ(result.reports[0].error, LUMICE_OK);
  EXPECT_EQ(result.reports[0].info.status, LUMICE_ANALYZE_BOUNDARY_CANCELLED);
  EXPECT_EQ(result.reports[0].info.coverage.evaluations, 0);
  EXPECT_EQ(result.reports[0].info.coverage.globally_complete, 0);
}

TEST(InspectorRuntimeChain, GrazingIsLazyReadOnlyAndIndependentOfSelectionMemberAndProfile) {
  auto input = fixture::InspectorPrism();
  input.law.roll = { 1, 0, 360 };
  input.ensemble.roll = { 1, 0, 360 };
  input.symmetry = 6;
  gui::AnalyzeRuntime runtime;
  runtime.SetInspectorOpen(false);
  runtime.SetMainSkyOpen(true);
  runtime.Open(input, 11);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_FALSE(runtime.Snapshot().grazing);
  ASSERT_TRUE(runtime.Model().Selection().arc);
  const auto count = runtime.Model().Curves().curves.size();
  const auto source = runtime.Model().Curves().members.front().source;
  auto selection = *runtime.Model().Selection().arc;
  selection.node = (selection.node + 1) % runtime.Model().Curves().curves[selection.curve].nodes.size();
  const auto detail = runtime.Snapshot().profiles.at(selection.curve).nodes.size();
  const auto revision = runtime.Revision();
  runtime.Apply({ Kind::kEntryGrazing, 0, 0, true });
  ASSERT_TRUE(runtime.Busy());
  runtime.Apply({ Kind::kExitGrazing, 0, 0, true });
  runtime.Apply({ Kind::kArcNode, selection.curve, selection.node });
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Snapshot().grazing);
  EXPECT_FALSE(runtime.Snapshot().grazing->incomplete);
  EXPECT_EQ(runtime.Model().Curves().curves.size(), count);
  EXPECT_EQ(runtime.Model().Curves().members.front().source, source);
  EXPECT_EQ(runtime.Snapshot().profiles.at(selection.curve).nodes.size(), detail);
  EXPECT_EQ(runtime.Model().Selection().arc->curve, selection.curve);
  EXPECT_EQ(runtime.Model().Selection().arc->node, selection.node);
  EXPECT_EQ(runtime.Revision(), revision + 1);
  const auto overlay = runtime.Snapshot().grazing;
  int entry_count = 0, exit_count = 0;
  for (const auto& report : overlay->reports) {
    EXPECT_EQ(report.error, LUMICE_OK);
    EXPECT_EQ(report.info.coverage.globally_complete, 0);
    const auto& faces = runtime.Model().Curves().members[report.member_index].faces;
    vm::Path path;
    LUMICE_AnalyzePath* raw_path = nullptr;
    if (LUMICE_AnalyzePathCreate(&input.shape, faces.data(), static_cast<int>(faces.size()), input.refractive_index,
                                 &raw_path) != LUMICE_OK) {
      ADD_FAILURE() << "Failed to create the literal member path";
      continue;
    }
    path.reset(raw_path);
    LUMICE_AnalyzeDensity* raw_density = nullptr;
    if (LUMICE_AnalyzeDensityCreate(&input.law, &raw_density) != LUMICE_OK) {
      ADD_FAILURE() << "Failed to create the captured density";
      continue;
    }
    vm::Density density(raw_density);
    for (const auto& piece : report.pieces) {
      EXPECT_EQ(piece->member_index, report.member_index);
      EXPECT_EQ(piece->arc.nodes, nullptr);
      entry_count += piece->arc.kind == LUMICE_ANALYZE_ENTRY_GRAZING;
      exit_count += piece->arc.kind == LUMICE_ANALYZE_EXIT_GRAZING;
      LUMICE_AnalyzeBoundaryArc direct{};
      if (LUMICE_AnalyzeGetBoundaryArc(piece->source.get(), piece->arc.piece_index, &direct) != LUMICE_OK ||
          piece->nodes.empty() || piece->nodes.size() != static_cast<size_t>(direct.node_count)) {
        ADD_FAILURE() << "Owned grazing piece does not match its immutable C result";
        continue;
      }
      EXPECT_DOUBLE_EQ(piece->nodes.front().q[0], direct.nodes[0].q[0]);
      EXPECT_DOUBLE_EQ(piece->nodes.front().geometry.sky[2], direct.nodes[0].geometry.sky[2]);
      LUMICE_AnalyzeResult* raw = nullptr;
      EXPECT_EQ(LUMICE_AnalyzeTirProfileControlled(path.get(), piece->source.get(), piece->arc.piece_index,
                                                   density.get(), nullptr, nullptr, &raw),
                LUMICE_ERR_INVALID_VALUE);
      EXPECT_EQ(raw, nullptr);
    }
  }
  EXPECT_GT(entry_count, 0);
  EXPECT_GT(exit_count, 0);
  if (runtime.Model().Curves().members.size() > 1) {
    runtime.Apply({ Kind::kMember, 1 });
    ASSERT_TRUE(fixture::DrainInspector(runtime));
    EXPECT_EQ(runtime.Snapshot().active_member, 1);
    EXPECT_EQ(runtime.Snapshot().grazing, overlay);
  }
  runtime.Apply({ Kind::kEntryGrazing });
  EXPECT_TRUE(runtime.Display().exit_grazing);
  runtime.Apply({ Kind::kExitGrazing });
  EXPECT_EQ(runtime.Snapshot().grazing, overlay);
  EXPECT_FALSE(runtime.Busy());
}

TEST(InspectorRuntimeChain, GrazingWithdrawalReplacementGenerationAndClosureRejectStaleCompletion) {
  auto input = fixture::InspectorPrism();
  input.faces = { 3, 5, 1, 7 };
  input.law.roll = { 1, 0, 360 };
  input.ensemble.roll = { 1, 0, 360 };
  input.symmetry = 6;
  gui::AnalyzeRuntime runtime;
  runtime.SetInspectorOpen(false);
  runtime.Apply({ Kind::kSkyMap });  // Closure exercises grazing demand, without an unrelated BandSum raster.
  runtime.SetMainSkyOpen(true);
  runtime.Open(input, 21);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_GT(runtime.Model().Curves().members.size(), 1u);
  const auto settled_status = runtime.Status();
  runtime.Apply({ Kind::kEntryGrazing, 0, 0, true });
  ASSERT_TRUE(runtime.Busy());
  runtime.Apply({ Kind::kEntryGrazing });
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_FALSE(runtime.Busy());
  EXPECT_FALSE(runtime.Snapshot().grazing);
  EXPECT_EQ(runtime.Status(), settled_status);
  runtime.Apply({ Kind::kEntryGrazing, 0, 0, true });
  ASSERT_TRUE(runtime.Busy());
  runtime.Apply({ Kind::kMember, 1 });
  runtime.Apply({ Kind::kEntryGrazing });
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_FALSE(runtime.Snapshot().grazing);
  EXPECT_EQ(runtime.Snapshot().active_member, 1);
  runtime.Apply({ Kind::kExitGrazing, 0, 0, true });
  ASSERT_TRUE(runtime.Busy());
  runtime.SetMainSkyOpen(false);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_FALSE(runtime.Snapshot().grazing);
  runtime.SetMainSkyOpen(true);
  ASSERT_TRUE(runtime.Busy());
  runtime.Open(input, 22);
  runtime.SetMainSkyOpen(false);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_FALSE(runtime.Snapshot().grazing);
  runtime.SetMainSkyOpen(true);
  ASSERT_TRUE(runtime.Busy());
  input.faces = { 3, 6 };
  runtime.Open(input, 22);
  runtime.Apply({ Kind::kExitGrazing });
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Input().faces, input.faces);
  EXPECT_FALSE(runtime.Snapshot().grazing);
  runtime.SetMainSkyOpen(false);
  runtime.Apply({ Kind::kEntryGrazing, 0, 0, true });
  EXPECT_FALSE(runtime.Busy());
  runtime.SetInspectorOpen(true);  // Grazing demand wins before sphere/raster work.
  ASSERT_TRUE(runtime.Busy());
  runtime.SetInspectorOpen(false);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_FALSE(runtime.Snapshot().grazing);
  runtime.SetInspectorOpen(true);
  ASSERT_TRUE(runtime.Busy());
  runtime.Cancel();
  const auto stopped_status = runtime.Status();
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_FALSE(runtime.Snapshot().grazing);
  EXPECT_EQ(runtime.Status(), stopped_status);
  runtime.Open(input, 22);
  runtime.Reset();
  EXPECT_FALSE(runtime.Busy());
  EXPECT_FALSE(runtime.Snapshot().grazing);
}

TEST(InspectorRuntimeChain, TirPiecesKeepLiteralNativeProfilesRefusalsAndDisplayOnlyWalls) {
  auto input = fixture::InspectorPrism();
  input.faces = { 3, 5, 1, 7 };
  input.law.roll = { 1, 0, 360 };
  input.ensemble.roll = { 1, 0, 360 };
  gui::AnalyzeRuntime runtime;
  runtime.SetInspectorOpen(false);
  runtime.Open(input);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(120);
  while (runtime.Model().Curves().curves.empty() && runtime.Busy() && std::chrono::steady_clock::now() < deadline) {
    runtime.Poll();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  ASSERT_TRUE(runtime.Model().Selection().arc);
  const auto ordinary = *runtime.Model().Selection().arc;
  const int ordinary_node = static_cast<int>(runtime.Model().Curves().curves[ordinary.curve].nodes.size()) / 2;
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, ordinary.curve, ordinary_node));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Model().Selection().arc->curve, ordinary.curve);
  EXPECT_EQ(runtime.Model().Selection().arc->node, ordinary_node);
  ASSERT_TRUE(runtime.Model().Curves().boundaries_attempted);
  EXPECT_TRUE(runtime.Model().LayerVisible(vm::CurveLayer::kTir));
  EXPECT_FALSE(runtime.Display().corridor_walls);
  int f5 = -1, f1 = -1, wall_count = 0;
  for (const auto& trace : runtime.Model().Curves().boundaries) {
    EXPECT_EQ(trace.error, LUMICE_OK);
    EXPECT_EQ(trace.info.coverage.globally_complete, 0);
    for (const auto& piece : trace.pieces) {
      if (piece->arc.kind == LUMICE_ANALYZE_CORRIDOR_WALL) {
        ++wall_count;
        EXPECT_EQ(piece->arc.step, -1);
        EXPECT_EQ(piece->arc.face, -1);
      }
    }
  }
  for (int i = 0; i < static_cast<int>(runtime.Model().Curves().curves.size()); ++i) {
    const auto& c = runtime.Model().Curves().curves[i];
    if (!c.tir) {
      continue;
    }
    EXPECT_EQ(c.source_curve, -1);
    EXPECT_EQ(c.tir->arc.kind, LUMICE_ANALYZE_INTERNAL_TIR);
    if (c.tir->arc.face == 5) {
      f5 = i;
      EXPECT_EQ(c.tir->arc.step, 1);
    }
    if (c.tir->arc.face == 1) {
      f1 = i;
      EXPECT_EQ(c.tir->arc.step, 2);
    }
  }
  ASSERT_GT(wall_count, 0);
  ASSERT_GE(f5, 0);
  ASSERT_GE(f1, 0);
  const auto source = runtime.Model().Curves().curves[f5];
  ASSERT_GT(source.nodes.size(), 2u);
  const int node = static_cast<int>(source.nodes.size()) / 2;
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, f5, node));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Model().Selection().arc->curve, f5);
  EXPECT_EQ(runtime.Model().Selection().arc->node, node);
  const auto& profile = runtime.Snapshot().profiles.at(f5);
  EXPECT_EQ(profile.nodes.size(), source.nodes.size());
  EXPECT_EQ(profile.completed_nodes, static_cast<int>(source.nodes.size()));
  EXPECT_TRUE(vm::InspectorStepFactorsSupported(source, profile));
  ASSERT_TRUE(runtime.Snapshot().selected.profile);
  ASSERT_TRUE(runtime.Snapshot().selected.expansion);
  const auto& native = source.nodes[node];
  EXPECT_DOUBLE_EQ((*runtime.Model().Selection().sky)[2], native.sky[2]);
  // Independent C-API read at the retained piece, with the actual captured density.
  LUMICE_AnalyzePath* raw_path = nullptr;
  ASSERT_EQ(LUMICE_AnalyzePathCreate(&input.shape, input.faces.data(), 4, input.refractive_index, &raw_path),
            LUMICE_OK);
  vm::Path path(raw_path);
  LUMICE_AnalyzeDensity* raw_density = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeDensityCreate(&input.law, &raw_density), LUMICE_OK);
  vm::Density density(raw_density);
  LUMICE_AnalyzeResult* raw = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeTirProfileControlled(path.get(), source.tir->source.get(), source.tir->arc.piece_index,
                                               density.get(), nullptr, nullptr, &raw),
            LUMICE_OK);
  const auto result = vm::TakeResult(raw);
  LUMICE_AnalyzeTirProfile direct{};
  ASSERT_EQ(LUMICE_AnalyzeGetTirProfile(result.get(), &direct), LUMICE_OK);
  EXPECT_DOUBLE_EQ(profile.nodes[node].profile->main.area, direct.nodes[node].optics.area.value);
  EXPECT_DOUBLE_EQ(profile.nodes[node].profile->main.transmission, direct.nodes[node].optics.transmission);
  EXPECT_DOUBLE_EQ(profile.nodes[node].profile->log_rho.value, direct.nodes[node].log_rho.value);
  EXPECT_DOUBLE_EQ(profile.nodes[node].profile->geometry.inverse_normal_jacobian,
                   direct.nodes[node].inverse_abs_jacobian);
  EXPECT_DOUBLE_EQ(vm::InspectorStepFactor(profile, node, 1), direct.nodes[node].optics.interfaces[1].factor);
  LUMICE_AnalyzeExpansion expansion{};
  ASSERT_EQ(LUMICE_AnalyzeExpandNode(path.get(), &native, &expansion), LUMICE_OK);
  EXPECT_EQ(runtime.Snapshot().selected.expansion->ray.status, expansion.ray.status);
  LUMICE_AnalyzeManifold manifold{};
  ASSERT_EQ(runtime.Model().Manifold(manifold), LUMICE_OK);
  vm::QueryTicket cancelled;
  cancelled.RequestStop();
  vm::CurveDetails prefix;
  ASSERT_EQ(vm::QueryCurveDetails(input, runtime.Model().Curves(), f5, manifold, prefix, &cancelled), LUMICE_OK);
  EXPECT_TRUE(prefix.profile_stopped);
  EXPECT_EQ(prefix.completed_nodes, 0);
  EXPECT_EQ(prefix.nodes.size(), source.nodes.size());
  EXPECT_FALSE(prefix.nodes[0].profile);
  EXPECT_TRUE(std::isnan(vm::InspectorSample(source, prefix, 0, false).log_values[4]));
  int refused = -1;
  for (int i = 0; i < static_cast<int>(source.nodes.size()); ++i) {
    LUMICE_AnalyzeExpansion ray{};
    if (LUMICE_AnalyzeExpandNode(path.get(), &source.nodes[i], &ray) == LUMICE_OK && ray.ray.status != 0) {
      refused = i;
      break;
    }
  }
  ASSERT_GE(refused, 0);
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, f5, refused));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Snapshot().selected.profile);
  ASSERT_TRUE(runtime.Snapshot().selected.expansion);
  EXPECT_NE(runtime.Snapshot().selected.expansion->ray.status, 0);
  // Returning to a regular stored node never re-labels the refusal or a previous ray.
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, f5, node));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  auto walls = fixture::InspectorCommand(Kind::kCorridorWalls);
  walls.enabled = true;
  const auto revision = runtime.Revision();
  runtime.Apply(walls);
  EXPECT_EQ(runtime.Revision(), revision);
  EXPECT_EQ(runtime.Model().Selection().arc->node, node);
  auto hide = fixture::InspectorCommand(Kind::kLayer, static_cast<int>(vm::CurveLayer::kTir));
  runtime.Apply(hide);
  EXPECT_EQ(runtime.Model().Selection().arc->curve, f5);
  runtime.Apply(fixture::InspectorCommand(Kind::kPinStep, 1));
  EXPECT_EQ(runtime.Display().pinned_step, 1);
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, f1, 0));
  EXPECT_EQ(runtime.Display().pinned_step, -1);
  EXPECT_FALSE(gui::views::CurrentDetails(gui::views::InspectorFrame{
      runtime.Model(), runtime.Input(), runtime.Snapshot(), runtime.Display(), runtime.Status(), runtime.Busy() }));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Snapshot().detail_selection->curve, f1);
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, f5, 0));
  runtime.Cancel();
  input.shape.height = 0.3;
  input.ensemble.height.center = 0.3f;
  runtime.Open(input);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Input().shape.height, 0.3);
  EXPECT_FALSE(runtime.Cancelled());
  ASSERT_FALSE(runtime.Model().Curves().boundaries.empty());
  EXPECT_NE(runtime.Model().Curves().boundaries[0].pieces[0]->source, source.tir->source);
  // Lowitz is a different two-free-axis chart, not the Column result relabeled.
  input.law.latitude = { 1, 0, 360 };
  input.law.roll = { 0, 0, 0 };
  input.ensemble.zenith = { 1, 90, 360 };
  input.ensemble.roll = { 0, 0, 0 };
  runtime.Open(input);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_FALSE(runtime.Model().Curves().boundaries.empty());
  EXPECT_EQ(runtime.Model().Curves().boundaries[0].info.free_axes[0], 0);
  EXPECT_EQ(runtime.Model().Curves().boundaries[0].info.free_axes[1], 1);
}

TEST(InspectorRuntimeChain, StoppingBoundaryWorkRetainsItsOwnCoverageWithoutReplacingTheLiveCursor) {
  auto input = fixture::InspectorPrism();
  input.faces = { 3, 5, 1, 7 };
  input.law.roll = { 1, 0, 360 };
  input.ensemble.roll = { 1, 0, 360 };
  gui::AnalyzeRuntime runtime;
  runtime.SetInspectorOpen(false);
  runtime.Open(input);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(120);
  while (runtime.Model().Curves().curves.empty() && runtime.Busy() && std::chrono::steady_clock::now() < deadline) {
    runtime.Poll();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  ASSERT_TRUE(runtime.Model().Selection().arc);
  const auto selected = *runtime.Model().Selection().arc;
  // Poll has adopted the ordinary trace and started the independent boundary job,
  // but has not adopted that job. Cancel must retain its cancelled/completed coverage.
  runtime.Cancel();
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_TRUE(runtime.Cancelled());
  EXPECT_EQ(runtime.Status().find("Stopped"), 0u);
  EXPECT_EQ(runtime.Model().Selection().arc->curve, selected.curve);
  EXPECT_EQ(runtime.Model().Selection().arc->node, selected.node);
  EXPECT_TRUE(runtime.Model().Curves().boundaries_attempted);
  ASSERT_FALSE(runtime.Model().Curves().boundaries.empty());
  const auto& trace = runtime.Model().Curves().boundaries.front();
  EXPECT_EQ(trace.error, LUMICE_OK);
  EXPECT_TRUE(trace.info.status == LUMICE_ANALYZE_BOUNDARY_CANCELLED ||
              trace.info.status == LUMICE_ANALYZE_BOUNDARY_SAMPLED);
  EXPECT_EQ(trace.info.coverage.globally_complete, 0);
}

TEST(InspectorRuntimeChain, RandomRadialCatalogCursorAndFiberReturnKeepLiteralScale) {
  auto input = fixture::InspectorPrism(true);
  gui::AnalyzeRuntime runtime;
  runtime.Open(input);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Snapshot().radial);
  const auto radial = runtime.Snapshot().radial;
  EXPECT_EQ(radial->error, LUMICE_OK);
  ASSERT_FALSE(radial->bins.empty());
  EXPECT_EQ(radial->wavelength_bins.size(), radial->bins.size() * 2);
  ASSERT_GE(runtime.Snapshot().radial_feature, 0);
  const auto& feature = radial->features[runtime.Snapshot().radial_feature].value;
  EXPECT_EQ(feature.kind, 2);
  EXPECT_TRUE(feature.corridor_open);
  EXPECT_NEAR(feature.delta_rad * 180 / 3.141592653589793, 21.84, 0.1);
  ASSERT_TRUE(runtime.Snapshot().radial_pose);
  ASSERT_TRUE(runtime.Snapshot().radial_node);
  ASSERT_TRUE(runtime.Snapshot().selected.expansion);
  EXPECT_EQ(runtime.Snapshot().selected.expansion->ray.status, 0);
  const double saved = runtime.Snapshot().radial_delta_rad;
  auto cursor = fixture::InspectorCommand(Kind::kRadialCursor, -1);
  cursor.vector[0] = 30 * 3.141592653589793 / 180;
  runtime.Apply(cursor);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Snapshot().radial_node);
  const auto sky = *runtime.Snapshot().radial_sky;
  const double dot = sky[0] * input.sun[0] + sky[1] * input.sun[1] + sky[2] * input.sun[2];
  EXPECT_NEAR(std::acos(std::clamp(dot, -1.0, 1.0)), cursor.vector[0], 1e-8);
  const double scrubbed = runtime.Snapshot().radial_delta_rad;
  auto point = fixture::InspectorCommand(Kind::kSkyPoint);
  point.vector = sky;
  runtime.Apply(point);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Display().profile, gui::InspectorProfile::kFiber);
  runtime.Apply(fixture::InspectorCommand(Kind::kProfile, 0));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Display().profile, gui::InspectorProfile::kArc);
  EXPECT_DOUBLE_EQ(runtime.Snapshot().radial_delta_rad, scrubbed);
  EXPECT_NE(saved, scrubbed);
  EXPECT_EQ(runtime.Snapshot().radial, radial);
  EXPECT_TRUE(runtime.Snapshot().radial_node);

  for (const auto& faces : { std::vector<int>{ 3, 1, 5, 7 }, { 3, 1, 6 }, { 1, 3, 4, 2 }, { 1, 2 } }) {
    input.faces = faces;
    runtime.Open(input);
    if (!fixture::DrainInspector(runtime) || !runtime.Snapshot().radial) {
      ADD_FAILURE() << "Radial member did not complete";
      continue;
    }
    const auto& data = *runtime.Snapshot().radial;
    if (data.error != LUMICE_OK) {
      ADD_FAILURE() << "Radial API error " << data.error;
      continue;
    }
    const int kind = faces == std::vector<int>{ 3, 1, 5, 7 } ? 1 :
                     faces == std::vector<int>{ 3, 1, 6 }    ? 3 :
                     faces.size() == 2                       ? 0 :
                                                               2;
    const auto found = std::find_if(data.features.begin(), data.features.end(), [&](const auto& f) {
      return f.value.kind == kind && (faces != std::vector<int>{ 1, 3, 4, 2 } || f.value.onset_source == 5);
    });
    if (found == data.features.end()) {
      ADD_FAILURE() << "Missing kind " << kind;
      continue;
    }
    if (kind == 1) {
      EXPECT_NEAR(found->value.delta_rad, 3.141592653589793, 1e-8);
      EXPECT_FALSE(found->locus.empty());
    } else if (kind == 3) {
      EXPECT_EQ(found->value.color, 0);
      EXPECT_FALSE(found->value.corridor_open);
      EXPECT_TRUE(vm::RadialFeatureVisible(found->value, false));
    } else if (kind == 0) {
      EXPECT_TRUE(data.summary.rank_zero);
      EXPECT_NEAR(found->value.delta_rad, 0, 1e-12);
      EXPECT_TRUE(runtime.Snapshot().radial_pose);
    } else {
      EXPECT_NEAR(found->value.delta_rad * 180 / 3.141592653589793, 120, 1e-6);
      EXPECT_FALSE(found->value.corridor_open);
      EXPECT_FALSE(vm::RadialFeatureVisible(found->value, false));
      EXPECT_TRUE(vm::RadialFeatureVisible(found->value, true));
      const auto gaps = vm::RadialGaps(data);
      EXPECT_GT(std::max(gaps[0], gaps[1]), 0);
    }
  }
}

TEST(InspectorRuntimeChain, SpectralEnrichmentFollowsCurrentIntentAcrossTraceAndUnifiedFiberAdoption) {
  auto input = fixture::InspectorPrism(true);
  input.faces = { 3, 1, 6 };
  input.law.latitude = { 0, 0, 0.1f };
  input.ensemble.zenith = { 0, 90, 0.1f };
  auto rgb = fixture::InspectorCommand(Kind::kRgb);
  rgb.enabled = true;
  gui::AnalyzeRuntime early;
  early.Open(input);
  early.Apply(rgb);  // Initial trace still has no adopted selection.
  ASSERT_TRUE(fixture::DrainInspector(early));
  const auto& profile = early.Snapshot().profiles.at(early.Model().Selection().arc->curve);
  EXPECT_TRUE(profile.collapsed_spectral_complete);
  EXPECT_EQ(profile.spectral_integrals.size(), profile.nodes.size());
  EXPECT_EQ(profile.spectral_events.size(), 4u);
  EXPECT_EQ(early.Snapshot().sphere->wavelength_kinks.size(), 2u);

  gui::AnalyzeRuntime late;
  late.Open(input);
  ASSERT_TRUE(fixture::DrainInspector(late));
  EXPECT_TRUE(late.Snapshot().sphere->wavelength_kinks.empty());
  EXPECT_FALSE(late.Snapshot().profiles.at(0).spectral_requested);
  auto density = fixture::InspectorCommand(Kind::kCollapsedDensity);
  density.enabled = true;
  late.Apply(density);
  ASSERT_TRUE(fixture::DrainInspector(late));
  EXPECT_TRUE(late.Snapshot().profiles.at(0).collapsed_density_complete);
  EXPECT_TRUE(late.Snapshot().profiles.at(0).spectral_integrals.empty());
  late.Apply(fixture::InspectorCommand(Kind::kProfile, 1));
  ASSERT_TRUE(fixture::DrainInspector(late));
  EXPECT_TRUE(late.Snapshot().collapsed->wavelength_integrals.empty());
  const auto selected = *late.Model().Selection().arc;
  const double coordinate = late.Model().Curves().curves[selected.curve].nodes[selected.node].arclength;
  late.Apply(rgb);
  ASSERT_TRUE(fixture::DrainInspector(late));
  const auto cursor = *late.Model().Selection().arc;
  const auto& curve = late.Model().Curves().curves[cursor.curve];
  EXPECT_TRUE(curve.collapsed_fiber);  // This trace's default node has no open SO(3) seed.
  EXPECT_TRUE(late.Snapshot().fiber_sky);
  EXPECT_TRUE(std::none_of(late.Model().Curves().curves.begin(), late.Model().Curves().curves.end(), [](const auto& c) {
    return c.kind == LUMICE_ANALYZE_SKY_FIBER && vm::InspectorCurveSelectable(c);
  }));
  EXPECT_NEAR(curve.nodes[cursor.node].arclength, coordinate, 1e-10);
  ASSERT_TRUE(late.Snapshot().selected.profile);
  EXPECT_EQ(late.Snapshot().selected.profile->wavelengths.size(), 2u);
  EXPECT_FALSE(late.Snapshot().profiles.at(0).collapsed_spectral_complete);
  const auto sphere = late.Snapshot().sphere;
  late.Apply(fixture::InspectorCommand(Kind::kRgb));
  late.Apply(rgb);
  EXPECT_FALSE(late.Busy());
  EXPECT_EQ(late.Snapshot().sphere, sphere);  // Warm toggles do not repeat a search.
  EXPECT_STREQ(gui::views::SpectralName(1, 3), "Comparison");
  EXPECT_EQ(gui::views::SpectralGlyph(1, 3), gui::components::EventKind::kDiamond);
}

TEST(InspectorRuntimeChain, CollapsedFiberReclassifiesIndependentSameSkyCacheBeforeAdoption) {
  auto input = fixture::InspectorPrism(true);
  input.faces = { 3, 5, 7, 4 };
  input.law.latitude = { 0, 0, 0 };
  input.ensemble.zenith = { 0, 90, 0 };
  gui::AnalyzeRuntime runtime;
  runtime.Open(input);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Model().Selection().arc);
  // Interior node 50 has both horizontal and tilted open native components;
  // the default peak (node 167) has only the horizontal component.
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, runtime.Model().Selection().arc->curve, 50));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  const auto origin = *runtime.Model().Selection().arc;
  ASSERT_EQ(runtime.Model().Curves().curves[origin.curve].kind, LUMICE_ANALYZE_COLLAPSED_2D);
  runtime.Apply(fixture::InspectorCommand(Kind::kPinStep, 0));
  runtime.Apply(fixture::InspectorCommand(Kind::kPreviewStep, 0));
  EXPECT_EQ(runtime.Display().pinned_step, -1);
  EXPECT_EQ(runtime.Display().preview_step, -1);
  const auto sky = runtime.Model().Selection().sky;
  ASSERT_TRUE(sky);
  auto pick = fixture::InspectorCommand(Kind::kSkyPoint);
  pick.vector = *sky;
  runtime.Apply(pick);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Snapshot().fiber_sky, sky);
  ASSERT_TRUE(std::any_of(runtime.Model().Curves().curves.begin(), runtime.Model().Curves().curves.end(),
                          [](const auto& curve) {
                            return curve.kind == LUMICE_ANALYZE_SKY_FIBER && vm::InspectorCurveSelectable(curve) &&
                                   curve.fiber_membership == vm::FiberDomainMembership::kUnknown;
                          }));
  // Equal sky coordinates do not certify the collapsed-origin branch semantics.
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, origin.curve, origin.node));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_EQ(runtime.Snapshot().fiber_sky, runtime.Model().Selection().sky);
  runtime.Apply(fixture::InspectorCommand(Kind::kProfile, 1));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Model().Selection().arc);
  ASSERT_TRUE(runtime.Snapshot().collapsed_origin);
  EXPECT_EQ(runtime.Snapshot().collapsed_origin->curve, origin.curve);
  EXPECT_EQ(runtime.Snapshot().collapsed_origin->node, origin.node);
  EXPECT_EQ(runtime.Snapshot().fiber_sky, sky);
  const auto curves = runtime.Model().Curves().curves;
  int family = -1, off = -1;
  for (const int i : vm::InspectorCurveOrder(curves)) {
    if (!vm::InspectorCurveSelectable(curves[i]) || curves[i].kind != LUMICE_ANALYZE_SKY_FIBER) {
      continue;
    }
    if (curves[i].fiber_membership == vm::FiberDomainMembership::kInFamily && family < 0) {
      family = i;
    }
    if (curves[i].fiber_membership == vm::FiberDomainMembership::kOffFamily && off < 0) {
      off = i;
    }
  }
  ASSERT_GE(family, 0);
  ASSERT_GE(off, 0);
  EXPECT_EQ(runtime.Model().Selection().arc->curve, family);
  for (int i : { family, off }) {
    runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, i, 0));
    if (!fixture::DrainInspector(runtime)) {
      ADD_FAILURE() << runtime.Status();
      return;
    }
    const auto& profile = runtime.Snapshot().profiles.at(i);
    EXPECT_EQ(runtime.Display().pinned_step, -1);
    EXPECT_TRUE(vm::InspectorStepFactorsSupported(curves[i], profile));
    runtime.Apply(fixture::InspectorCommand(Kind::kPinStep, 2));
    EXPECT_EQ(runtime.Display().pinned_step, 2);
    EXPECT_EQ(profile.error, LUMICE_OK);
    EXPECT_EQ(profile.nodes.size(), curves[i].nodes.size());
    EXPECT_TRUE(std::any_of(profile.nodes.begin(), profile.nodes.end(), [](const auto& node) {
      return node.profile && node.profile->geometry.status == 1 && node.profile->geometry.inverse_normal_jacobian > 0 &&
             node.profile->wavelengths.size() == 2;
    }));
  }
  runtime.Apply(fixture::InspectorCommand(Kind::kProfile, 0));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Model().Selection().arc->curve, origin.curve);
  EXPECT_EQ(runtime.Model().Selection().arc->node, origin.node);
  EXPECT_EQ(runtime.Model().Selection().sky, sky);
}

TEST(InspectorRuntimeChain, CollapsedFiberRetainsFallbackAfterEmptyIndependentSameSkyCache) {
  auto input = fixture::InspectorPrism(true);
  input.faces = { 3, 5, 7, 4 };
  input.law.latitude = { 0, 0, 0 };
  input.ensemble.zenith = { 0, 90, 0 };
  gui::AnalyzeRuntime runtime;
  runtime.Open(input);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Model().Selection().arc);
  // This interior node has a valid closed Q^2 section but no selectable SO(3) branch.
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, runtime.Model().Selection().arc->curve, 20));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  const auto origin = *runtime.Model().Selection().arc;
  const auto sky = runtime.Model().Selection().sky;
  ASSERT_TRUE(sky);
  auto pick = fixture::InspectorCommand(Kind::kSkyPoint);
  pick.vector = *sky;
  runtime.Apply(pick);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_EQ(runtime.Snapshot().fiber_sky, sky);
  ASSERT_EQ(gui::InspectorProfileCurveIndex(runtime.Model(), gui::InspectorProfile::kFiber, input.faces), -1);
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, origin.curve, origin.node));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_EQ(runtime.Snapshot().fiber_sky, runtime.Model().Selection().sky);
  ASSERT_TRUE(runtime.Snapshot().collapsed);
  ASSERT_FALSE(runtime.Snapshot().collapsed->curve.nodes.empty());
  EXPECT_FALSE(runtime.Snapshot().collapsed->summary.witness_open);
  runtime.Apply(fixture::InspectorCommand(Kind::kProfile, 1));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Model().Selection().arc);
  const auto selected = *runtime.Model().Selection().arc;
  const auto& curve = runtime.Model().Curves().curves[selected.curve];
  EXPECT_TRUE(curve.collapsed_fiber);
  EXPECT_EQ(curve.layer, vm::CurveLayer::kFiber);
  EXPECT_EQ(gui::InspectorProfileCurveIndex(runtime.Model(), gui::InspectorProfile::kFiber, input.faces),
            selected.curve);
  ASSERT_TRUE(runtime.Snapshot().collapsed_origin);
  EXPECT_EQ(runtime.Snapshot().collapsed_origin->curve, origin.curve);
  EXPECT_EQ(runtime.Snapshot().collapsed_origin->node, origin.node);
  EXPECT_EQ(runtime.Snapshot().fiber_sky, sky);
  const auto& profile = runtime.Snapshot().profiles.at(selected.curve);
  EXPECT_EQ(profile.error, LUMICE_OK);
  EXPECT_EQ(profile.nodes.size(), curve.nodes.size());
  EXPECT_TRUE(vm::InspectorStepFactorsSupported(curve, profile));
  runtime.Apply(fixture::InspectorCommand(Kind::kPinStep, 3));
  EXPECT_EQ(runtime.Display().pinned_step, 3);
  EXPECT_TRUE(std::isnan(vm::InspectorSample(curve, profile, selected.node, false).log_values[3]));
  ASSERT_TRUE(runtime.Snapshot().detail_selection);
  EXPECT_EQ(runtime.Snapshot().detail_selection->curve, selected.curve);
  EXPECT_EQ(runtime.Snapshot().detail_selection->node, selected.node);
  runtime.Apply(fixture::InspectorCommand(Kind::kProfile, 0));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Model().Selection().arc->curve, origin.curve);
  EXPECT_EQ(runtime.Model().Selection().arc->node, origin.node);
  EXPECT_EQ(runtime.Model().Selection().sky, sky);
}

TEST(InspectorRuntimeChain, RefusedQ2SpectrumRetainsTheBaselineFiberOrigin) {
  auto input = fixture::InspectorPrism(true);
  input.faces = { 3, 1, 6 };
  input.law.latitude = { 0, 0, 0.1f };
  input.wavelength_indices = { -1 };
  gui::AnalyzeRuntime runtime;
  runtime.Open(input);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  runtime.Apply(fixture::InspectorCommand(Kind::kProfile, 1));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Snapshot().collapsed_origin);
  auto rgb = fixture::InspectorCommand(Kind::kRgb);
  rgb.enabled = true;
  runtime.Apply(rgb);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Snapshot().collapsed_origin);
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, runtime.Model().Selection().arc->curve, 0));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_TRUE(runtime.Snapshot().collapsed_origin);
}

TEST(InspectorRuntimeChain, SpectralFiniteCorridorMatchesIndependentGeometry) {
  auto input = fixture::InspectorPrism();
  input.shape.height = input.ensemble.height.center = 0.2;
  input.faces = { 3, 5, 7, 4 };
  input.law.roll = { 0, 44, 0 };
  input.ensemble.roll = { 0, 44, 0 };
  input.sun = { 0.5, 0, std::sqrt(0.75) };
  input.wavelength_indices = { 1.306, 1.317 };
  gui::AnalyzeRuntime runtime;
  runtime.Open(input);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Model().Selection().arc);
  const int ci = runtime.Model().Selection().arc->curve;
  const auto& nodes = runtime.Model().Curves().curves[ci].nodes;
  const auto& profile = runtime.Snapshot().profiles.at(ci);
  lumice::analytic::CrystalShape shape;
  shape.height = 0.2;
  std::fill_n(shape.face_distance, 6, 1.0);
  lumice::analytic::PathIntrinsic red(shape, input.faces, 1.306), blue(shape, input.faces, 1.317);
  bool cutoff = false;
  const auto check = [&](size_t i) {
    ASSERT_TRUE(profile.nodes[i].profile);
    const auto& p = *profile.nodes[i].profile;
    ASSERT_EQ(p.wavelengths.size(), 2u);
    if (!p.wavelengths[0].valid || !p.wavelengths[1].valid) {
      return;
    }
    // Direct finite clipping, independent of Profile's summarization and GUI transport.
    const double incident[]{ -nodes[i].u[0], -nodes[i].u[1], -nodes[i].u[2] };
    const auto r = red.corridor().Evaluate(incident, 1.306), b = blue.corridor().Evaluate(incident, 1.317);
    EXPECT_NEAR(p.wavelengths[0].area, r.value, 2e-11);
    EXPECT_NEAR(p.wavelengths[1].area, b.value, 2e-11);
    cutoff |= r.value > 1e-5 && b.value == 0;
  };
  for (size_t i = 0; i < nodes.size(); ++i) {
    check(i);
  }
  EXPECT_TRUE(cutoff);
}

TEST(InspectorRuntimeChain, NativeCursorProfilesAndDisplayOnlyEditsKeepTheQueryIdentity) {
  gui::AnalyzeRuntime runtime;
  runtime.Open(fixture::InspectorPrism());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_FALSE(runtime.Model().Curves().curves.empty()) << runtime.Status();
  ASSERT_TRUE(runtime.Model().Selection().arc);
  const auto first = *runtime.Model().Selection().arc;
  const auto& curve = runtime.Model().Curves().curves[first.curve];
  ASSERT_GT(curve.nodes.size(), 2u);
  ASSERT_TRUE(runtime.Snapshot().detail_selection);
  ASSERT_TRUE(runtime.Snapshot().selected.profile);
  ASSERT_TRUE(runtime.Snapshot().selected.expansion);
  EXPECT_EQ(runtime.Snapshot().selected.profile->wavelengths.size(), 2u);
  ASSERT_TRUE(runtime.Snapshot().sphere);
  EXPECT_EQ(runtime.Snapshot().sphere->error, LUMICE_OK);
  EXPECT_EQ(runtime.Snapshot().sphere->boundary_status, 0);
  const auto sphere = runtime.Snapshot().sphere;
  EXPECT_FALSE(runtime.Snapshot().raster.requested);
  EXPECT_FALSE(runtime.Snapshot().raster.map.View());
  EXPECT_NE(runtime.BandSumStatus().find("not requested"), std::string::npos);
  runtime.SetBandSumEnabled(true);
  EXPECT_TRUE(runtime.Snapshot().raster.requested);
  EXPECT_NE(runtime.BandSumStatus().find("pending"), std::string::npos);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  const auto raster = runtime.Snapshot().raster.map.View();
  ASSERT_TRUE(raster);
  EXPECT_TRUE(raster->pinned);
  EXPECT_EQ(raster->pixel_count, 0);
  EXPECT_NE(runtime.BandSumStatus().find("pinned"), std::string::npos);
  for (int i = 0; i < 3; ++i) {
    runtime.SetBandSumEnabled(false);
    runtime.SetBandSumEnabled(true);
    EXPECT_FALSE(runtime.Busy());
    EXPECT_TRUE(runtime.Snapshot().raster.map.View());
  }

  const auto revision = runtime.Revision();
  runtime.Apply(fixture::InspectorCommand(Kind::kPinStep, 0));
  EXPECT_EQ(runtime.Display().pinned_step, 0);
  runtime.Apply(fixture::InspectorCommand(Kind::kPreviewStep, 1));
  EXPECT_EQ(runtime.Display().preview_step, 1);
  runtime.Apply(fixture::InspectorCommand(Kind::kPinStep, 1));
  EXPECT_EQ(runtime.Display().pinned_step, 1);
  runtime.Apply(fixture::InspectorCommand(Kind::kPinStep, 1));
  EXPECT_EQ(runtime.Display().pinned_step, -1);
  runtime.Apply(fixture::InspectorCommand(Kind::kPinStep, 0));
  runtime.SetInspectorOpen(false);
  EXPECT_EQ(runtime.Display().preview_step, -1);
  EXPECT_EQ(runtime.Display().pinned_step, 0);
  for (auto kind : { Kind::kInfo, Kind::kCrystalFrame, Kind::kRange, Kind::kRgb, Kind::kFactor, Kind::kSphereContours,
                     Kind::kSphereTir, Kind::kSphereTrajectory, Kind::kSphereReset }) {
    runtime.Apply(fixture::InspectorCommand(kind, 1));
    EXPECT_EQ(runtime.Revision(), revision);
    EXPECT_FALSE(runtime.Busy());
    if (!runtime.Model().Selection().arc) {
      ADD_FAILURE() << "Display-only edit lost the shared cursor";
      continue;
    }
    EXPECT_EQ(runtime.Model().Selection().arc->curve, first.curve);
    EXPECT_EQ(runtime.Model().Selection().arc->node, first.node);
  }
  auto layer = fixture::InspectorCommand(Kind::kLayer, static_cast<int>(curve.layer));
  layer.enabled = false;
  runtime.Apply(layer);
  EXPECT_FALSE(runtime.Model().LayerVisible(curve.layer));
  EXPECT_EQ(runtime.Revision(), revision);
  EXPECT_EQ(runtime.Model().Selection().arc->node, first.node);

  const int node = static_cast<int>(curve.nodes.size() / 2);
  const auto expected_sky =
      std::array<double, 3>{ curve.nodes[node].sky[0], curve.nodes[node].sky[1], curve.nodes[node].sky[2] };
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, first.curve, node));
  ASSERT_TRUE(runtime.Model().Selection().sky);
  EXPECT_EQ(*runtime.Model().Selection().sky, expected_sky);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Snapshot().detail_selection);
  EXPECT_EQ(runtime.Snapshot().detail_selection->node, node);
  EXPECT_EQ(runtime.Model().Selection().arc->node, node);
  const auto after = runtime.Revision();
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, first.curve, node));
  EXPECT_EQ(runtime.Revision(), after);          // stationary held scrub is not a new query
  EXPECT_EQ(runtime.Snapshot().sphere, sphere);  // cursor and raster work never re-query the sphere
  EXPECT_EQ(runtime.Display().pinned_step, 0);
  EXPECT_EQ(runtime.Display().preview_step, -1);
  runtime.Open(fixture::InspectorPrism(), 1);
  EXPECT_EQ(runtime.Display().pinned_step, -1);
  EXPECT_EQ(runtime.Display().preview_step, -1);
}

TEST(InspectorRuntimeChain, CancelReplaceAndResetNeverAdoptTheWithdrawnWorker) {
  gui::AnalyzeRuntime runtime;
  runtime.Open(fixture::InspectorPrism(true));
  const auto old_revision = runtime.Revision();
  runtime.Cancel();
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_TRUE(runtime.Cancelled());
  EXPECT_GT(runtime.Revision(), old_revision);
  EXPECT_FALSE(runtime.Snapshot().raster.map.View());
  EXPECT_TRUE(runtime.Model().Curves().members.empty());
  runtime.Open(fixture::InspectorPrism());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Model().Selection().arc);
  const auto prior_source = runtime.Model().Curves().members[0].source;
  runtime.Apply(fixture::InspectorCommand(Kind::kRetry));
  auto replacement = fixture::InspectorPrism();
  replacement.faces = { 1, 6, 2 };  // C13: a different literal path, not another label of 3-5
  runtime.Open(replacement);        // withdraws the old future without joining on the owner thread
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_FALSE(runtime.Model().Curves().members.empty());
  EXPECT_EQ(runtime.Model().Curves().members[0].faces, replacement.faces);
  EXPECT_NE(runtime.Model().Curves().members[0].source, prior_source);
  runtime.Reset();
  EXPECT_FALSE(runtime.Busy());
  EXPECT_FALSE(runtime.Model().Selection().sky);
  EXPECT_TRUE(runtime.Model().Curves().members.empty());
  EXPECT_TRUE(runtime.Snapshot().profiles.empty());
  EXPECT_TRUE(runtime.Snapshot().terrain.empty());
  EXPECT_FALSE(runtime.Snapshot().sphere);
}

TEST(InspectorRuntimeChain, SameEffectiveSkeletonOverrideSurvivesInFlightCompletionWithoutChangingDensity) {
  gui::AnalyzeRuntime runtime;
  runtime.SetBandSumEnabled(true);
  const auto input = fixture::InspectorPrism();
  runtime.Open(input);
  const auto family = runtime.Model().EffectiveSkeleton().family;
  const auto before = runtime.Revision();
  runtime.Apply(fixture::InspectorCommand(Kind::kSkeleton, static_cast<int>(family)));
  EXPECT_TRUE(runtime.Model().HasSkeletonOverride());
  EXPECT_EQ(runtime.Revision(), before);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_TRUE(runtime.Model().HasSkeletonOverride());
  EXPECT_EQ(runtime.Input().law.latitude.type, input.law.latitude.type);
  EXPECT_EQ(runtime.Input().law.roll.spread, input.law.roll.spread);
  const auto selected = runtime.Model().Selection().arc;
  runtime.Apply(fixture::InspectorCommand(Kind::kFollow));
  EXPECT_FALSE(runtime.Model().HasSkeletonOverride());
  EXPECT_EQ(runtime.Revision(), before);
  ASSERT_TRUE(selected);
  EXPECT_EQ(runtime.Model().Selection().arc->node, selected->node);
  runtime.Apply(fixture::InspectorCommand(Kind::kSkeleton, static_cast<int>(vm::Skeleton::kRandom)));
  EXPECT_FALSE(runtime.Model().Selection().arc);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_TRUE(runtime.Model().Curves().point_query_required);
  EXPECT_EQ(runtime.Model().Curves().dimension, 3);
  EXPECT_TRUE(runtime.Model().Curves().curves.empty());
  const auto raster = runtime.Snapshot().raster.map.View();
  ASSERT_TRUE(raster);
  EXPECT_TRUE(raster->pinned);  // changing a reference manifold never unpins the true measure
}

TEST(InspectorRuntimeChain, ContinuousBandSumAndRankZeroRetainTheirPhysicalPayload) {
  gui::AnalyzeRuntime runtime;
  runtime.SetBandSumEnabled(true);
  auto input = fixture::InspectorPrism(true);
  input.faces = { 1, 2 };  // C14 geometry with continuous axes: rank zero is NOT empty brightness.
  input.wavelength_indices.clear();
  runtime.Open(input);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  const auto map = runtime.Snapshot().raster.map.View();
  ASSERT_TRUE(map) << runtime.Status();
  EXPECT_FALSE(map->pinned);
  EXPECT_FALSE(map->truncated);
  EXPECT_TRUE(map->rank_zero);
  EXPECT_GT(map->mass, 0);
  EXPECT_TRUE(std::isfinite(map->mass_error));
  ASSERT_GT(map->point_mass_pixel, -1);
  EXPECT_GT(map->brightness[map->point_mass_pixel], 0);
  std::vector<int> indices;
  const auto pixels = gui::InspectorSkyPixels(&indices, input.sun[2] < 0);
  double mass = 0;
  for (size_t i = 0; i < pixels.size(); ++i) {
    mass += std::max(0.0, map->brightness[indices[i]]) * pixels[i].solid_angle;
  }
  EXPECT_NEAR(mass, map->mass, map->mass * 1e-12);
  EXPECT_FALSE(runtime.Model().Selection().arc);
  runtime.SetBandSumEnabled(false);
  runtime.SetBandSumEnabled(true);
  EXPECT_FALSE(runtime.Busy());
  EXPECT_EQ(runtime.Snapshot().raster.map.View()->brightness, map->brightness);
  runtime.Open(fixture::InspectorPrism());
  runtime.Open(input);
  ASSERT_TRUE(runtime.Snapshot().raster.map.View());  // available before the withdrawn future drains
  EXPECT_EQ(runtime.Snapshot().raster.map.View()->brightness, map->brightness);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Snapshot().raster.map.View()->brightness, map->brightness);
}

TEST(InspectorRuntimeChain, StandaloneSkyAndHotSeedFibersKeepTheirOwnNativeSources) {
  gui::AnalyzeRuntime runtime;
  runtime.Open(fixture::InspectorPrism());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Model().Selection().arc);
  const auto arc = *runtime.Model().Selection().arc;
  const auto& curve = runtime.Model().Curves().curves[arc.curve];
  const int middle = static_cast<int>(curve.nodes.size() / 2);
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, arc.curve, middle));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  const auto sky = *runtime.Model().Selection().sky;
  runtime.Apply(fixture::InspectorCommand(Kind::kProfile, 1));
  EXPECT_EQ(runtime.Display().profile, gui::InspectorProfile::kFiber);
  EXPECT_TRUE(runtime.Busy());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Display().profile, gui::InspectorProfile::kFiber);
  EXPECT_EQ(runtime.Snapshot().fiber_sky, std::make_optional(sky));
  ASSERT_TRUE(runtime.Model().Selection().arc);
  // First completion selects the native Fiber seed and loads its profile without a plot click.
  const auto& automatic_curves = runtime.Model().Curves().curves;
  const auto automatic = std::find_if(automatic_curves.begin(), automatic_curves.end(), [](const auto& item) {
    return item.layer == vm::CurveLayer::kFiber && vm::InspectorCurveSelectable(item);
  });
  ASSERT_NE(automatic, automatic_curves.end());
  const int automatic_index = static_cast<int>(automatic - automatic_curves.begin());
  EXPECT_EQ(runtime.Model().Selection().arc->curve, automatic_index);
  EXPECT_EQ(runtime.Model().Selection().arc->node, 0);
  const auto automatic_profile = runtime.Snapshot().profiles.find(automatic_index);
  ASSERT_NE(automatic_profile, runtime.Snapshot().profiles.end());
  EXPECT_EQ(automatic_profile->second.error, LUMICE_OK);
  EXPECT_EQ(automatic_profile->second.nodes.size(), automatic->nodes.size());
  EXPECT_TRUE(
      std::any_of(automatic_profile->second.nodes.begin(), automatic_profile->second.nodes.end(), [](const auto& node) {
        return node.profile && node.profile->geometry.status == 1 &&
               std::isfinite(node.profile->geometry.inverse_normal_jacobian);
      }));
  const auto automatic_curve = *automatic;
  std::vector<vm::InspectorPlotSample> plot_samples;
  for (int i = 0; i < static_cast<int>(automatic_curve.nodes.size()); ++i) {
    plot_samples.push_back(vm::InspectorSample(automatic_curve, automatic_profile->second, i, false));
  }
  const auto layout = vm::MakeInspectorPlotLayout(automatic_curve, plot_samples);
  double display_span = 0, native_span = 0;
  for (size_t i = 1; i < layout.slots.size(); ++i) {
    display_span += layout.slots[i].connect ? layout.slots[i].display_x - layout.slots[i - 1].display_x : 0;
  }
  for (const auto& segment : automatic_curve.segments) {
    native_span +=
        automatic_curve.nodes[segment.end_idx].arclength - automatic_curve.nodes[segment.start_idx].arclength;
  }
  EXPECT_NEAR(display_span, native_span, 1e-12);
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, automatic_index, -1));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  const auto centered = *runtime.Model().Selection().arc;
  EXPECT_EQ(centered.node, automatic_curve.coverage.closed ? layout.peak : 0);
  const auto& member = runtime.Model().Curves().members[automatic_curve.member_index];
  LUMICE_AnalyzeCurve native{};
  ASSERT_EQ(LUMICE_AnalyzeGetCurve(member.source.get(), automatic_curve.source_curve, &native), LUMICE_OK);
  EXPECT_DOUBLE_EQ(native.nodes[centered.node].arclength, automatic_curve.nodes[centered.node].arclength);
  EXPECT_EQ(runtime.Snapshot().detail_selection->node, centered.node);
  const auto first_members = runtime.Model().Curves().members.size();
  ASSERT_FALSE(runtime.Snapshot().point.traces.members.empty());
  const auto first_source = runtime.Snapshot().point.traces.members.front().source;
  runtime.Apply(fixture::InspectorCommand(Kind::kProfile, 0));
  runtime.Apply(fixture::InspectorCommand(Kind::kProfile, 1));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Model().Curves().members.size(), first_members);
  EXPECT_EQ(runtime.Snapshot().point.traces.members.front().source, first_source);
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, arc.curve, middle));
  EXPECT_GT(first_members, 1u);
  EXPECT_FALSE(runtime.Snapshot().point.traces.members.empty());
  ASSERT_TRUE(runtime.Snapshot().point.traces.members.front().fiber_info);
  EXPECT_TRUE(runtime.Snapshot().point.traces.members.front().fiber_info->hot_seed_admitted);

  runtime.Apply(fixture::InspectorCommand(Kind::kFiber));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Model().Curves().members.size(), first_members);  // replacement, not accumulated old sources
  auto independent = fixture::InspectorCommand(Kind::kSkyPoint);
  independent.vector = sky;
  runtime.Apply(independent);  // independent even on a restricted reference skeleton
  EXPECT_EQ(runtime.Display().profile, gui::InspectorProfile::kFiber);
  EXPECT_TRUE(runtime.Snapshot().point.components.empty());
  EXPECT_TRUE(runtime.Snapshot().point.traces.members.empty());
  for (const auto& pending_curve : runtime.Model().Curves().curves) {
    EXPECT_NE(pending_curve.layer, vm::CurveLayer::kFiber);
  }
  EXPECT_FALSE(runtime.Model().Selection().arc);
  EXPECT_EQ(*runtime.Model().Selection().sky, sky);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Model().Selection().arc);  // Auto-focus is a discovered native Fiber, never an invented seed.
  ASSERT_TRUE(runtime.Snapshot().detail_selection);
  ASSERT_FALSE(runtime.Snapshot().point.traces.members.empty());
  ASSERT_TRUE(runtime.Snapshot().point.traces.members.front().fiber_info);
  EXPECT_FALSE(runtime.Snapshot().point.traces.members.front().fiber_info->hot_seed_admitted);

  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, arc.curve, middle + 1));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  const auto changed_sky = runtime.Model().Selection().sky;
  runtime.Apply(fixture::InspectorCommand(Kind::kProfile, 1));
  EXPECT_TRUE(runtime.Busy());
  EXPECT_FALSE(runtime.Snapshot().fiber_sky);
  EXPECT_TRUE(runtime.Snapshot().note.empty());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Snapshot().fiber_sky, changed_sky);
  EXPECT_EQ(runtime.Display().profile, gui::InspectorProfile::kFiber);

  int fiber_index = -1;
  const auto& curves = runtime.Model().Curves().curves;
  for (int i = 0; i < static_cast<int>(curves.size()); ++i) {
    if (curves[i].layer == vm::CurveLayer::kFiber && vm::InspectorCurveSelectable(curves[i])) {
      fiber_index = i;
      break;
    }
  }
  ASSERT_GE(fiber_index, 0);
  runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, fiber_index, 0));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Snapshot().detail_selection);
  EXPECT_EQ(runtime.Snapshot().detail_selection->curve, fiber_index);
  EXPECT_TRUE(runtime.Snapshot().selected.expansion);
  EXPECT_TRUE(runtime.Snapshot().selected.profile);
  const auto& fiber = runtime.Model().Curves().curves[fiber_index];
  ASSERT_TRUE(fiber.fiber_branch);
  ASSERT_TRUE(runtime.Model().Curves().members[fiber.member_index].source);
  const auto revision = runtime.Revision();
  runtime.Apply(fixture::InspectorCommand(Kind::kCrystalFrame, 1));
  EXPECT_EQ(runtime.Revision(), revision);
  EXPECT_EQ(runtime.Model().Selection().arc->curve, fiber_index);
  runtime.Apply(fixture::InspectorCommand(Kind::kProfile, 0));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Display().profile, gui::InspectorProfile::kArc);
  EXPECT_EQ(runtime.Model().Selection().arc->curve, arc.curve);
  EXPECT_EQ(runtime.Model().Selection().arc->node, middle + 1);
  // Back is valid even before a seedless sky query finishes or discovers a component.
  independent.vector = sky;
  runtime.Apply(independent);
  runtime.Apply(fixture::InspectorCommand(Kind::kProfile, 0));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Display().profile, gui::InspectorProfile::kArc);
  EXPECT_EQ(runtime.Model().Selection().arc->curve, arc.curve);
  EXPECT_EQ(runtime.Model().Selection().arc->node, middle + 1);
}

TEST(InspectorRuntimeChain, SkyPickDuringInitialTraceAndOrthogonalTerrainBothSurvive) {
  gui::AnalyzeRuntime runtime;
  runtime.SetBandSumEnabled(true);
  runtime.Open(fixture::InspectorPrism());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Model().Selection().arc);
  const auto selection = *runtime.Model().Selection().arc;
  const auto& curve = runtime.Model().Curves().curves[selection.curve];
  const auto& seed = curve.nodes[curve.nodes.size() / 2];
  const std::array<double, 3> sky{ seed.sky[0], seed.sky[1], seed.sky[2] };
  runtime.Open(fixture::InspectorPrism(true));
  auto pick = fixture::InspectorCommand(Kind::kSkyPoint);
  pick.vector = sky;
  runtime.Apply(pick);  // no base result yet: the pending trace must retain this sky intent
  const auto revision = runtime.Revision();
  auto terrain = fixture::InspectorCommand(Kind::kTerrain);
  terrain.enabled = true;
  runtime.Apply(terrain);
  EXPECT_EQ(runtime.Revision(), revision);  // terrain may not cancel the independent point request
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_TRUE(runtime.Model().Curves().point_query_required);
  ASSERT_TRUE(runtime.Model().Selection().arc);
  ASSERT_TRUE(runtime.Model().Selection().sky);
  double alignment = 0;
  for (int i = 0; i < 3; ++i) {
    alignment += (*runtime.Model().Selection().sky)[i] * sky[i];
  }
  EXPECT_GT(alignment, 0.99999);
  EXPECT_FALSE(runtime.Snapshot().point.traces.members.empty());
  EXPECT_FALSE(runtime.Snapshot().terrain.empty());
  const auto map = runtime.Snapshot().raster.map.View();
  ASSERT_TRUE(map);
  EXPECT_FALSE(map->pinned);
  EXPECT_FALSE(map->truncated);
  EXPECT_EQ(map->pixel_count, gui::InspectorRaster::kWidth * gui::InspectorRaster::kHeight);
}

TEST(InspectorRuntimeChain, CursorAndTerrainRequestsCannotStarveBandSumOrRewindTheCursor) {
  gui::AnalyzeRuntime runtime;
  runtime.Open(fixture::InspectorPrism());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Model().Selection().arc);
  const int curve = runtime.Model().Selection().arc->curve;
  ASSERT_GT(runtime.Model().Curves().curves[curve].nodes.size(), 2u);
  runtime.SetBandSumEnabled(true);
  auto terrain = fixture::InspectorCommand(Kind::kTerrain);
  terrain.enabled = true;
  runtime.Apply(terrain);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  int node = 0;
  // Keep issuing newer cursor revisions until the independent raster is adopted.
  while (!runtime.Snapshot().raster.map.View() && std::chrono::steady_clock::now() < deadline) {
    node = 1 - node;
    runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, curve, node));
    runtime.Poll();
    std::this_thread::yield();
  }
  ASSERT_TRUE(runtime.Snapshot().raster.map.View()) << runtime.BandSumStatus();
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Snapshot().detail_selection);
  EXPECT_EQ(runtime.Snapshot().detail_selection->node, node);
  EXPECT_EQ(runtime.Model().Selection().arc->node, node);
  EXPECT_FALSE(runtime.Snapshot().terrain.empty());
}

TEST(InspectorRuntimeChain, SupersessionCoalescesWithoutWaitingAndCancelledIdentityCanResume) {
  gui::AnalyzeRuntime runtime;
  auto input = fixture::InspectorPrism();
  runtime.Open(input);
  const auto start = std::chrono::steady_clock::now();
  for (int i = 1; i <= 128; ++i) {
    runtime.Open(input, i);  // no Poll: all replacements must coalesce behind the one future
  }
  EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::milliseconds(500));
  EXPECT_TRUE(runtime.Model().Curves().members.empty());
  const auto revision = runtime.Revision();
  runtime.Open(input, 128);
  EXPECT_EQ(runtime.Revision(), revision);
  runtime.Cancel();
  runtime.Open(input, 128);
  EXPECT_FALSE(runtime.Cancelled());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_FALSE(runtime.Model().Curves().members.empty());
  const auto source = runtime.Model().Curves().members[0].source;
  runtime.Open(input, 128);
  EXPECT_FALSE(runtime.Busy());
  EXPECT_EQ(runtime.Model().Curves().members[0].source, source);
}

TEST(InspectorRuntimeChain, CacheKeysEveryInputValueAndEffectiveSkeletonWithoutLosingPreferences) {
  gui::AnalyzeRuntime runtime;
  const auto input = fixture::InspectorPrism();
  runtime.Open(input, 7);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_FALSE(runtime.Model().Curves().members.empty());
  const auto source = runtime.Model().Curves().members[0].source;
  auto layer = fixture::InspectorCommand(Kind::kLayer, static_cast<int>(vm::CurveLayer::kFamily));
  layer.enabled = false;
  runtime.Apply(layer);
  const auto check_miss = [&](const auto& change) {
    auto changed = input;
    change(changed);
    runtime.Open(changed, 7);
    EXPECT_TRUE(runtime.Model().Curves().members.empty());
    runtime.Open(input, 7);
    EXPECT_FALSE(runtime.Model().LayerVisible(vm::CurveLayer::kFamily));
    ASSERT_FALSE(runtime.Model().Curves().members.empty());
    EXPECT_EQ(runtime.Model().Curves().members[0].source, source);
  };
  check_miss([](auto& in) { in.faces = { 1, 6, 2 }; });
  check_miss([](auto& in) { in.symmetry = 2; });
  check_miss([](auto& in) { in.ensemble.zenith.spread += 1; });
  check_miss([](auto& in) { in.ensemble.face_distance[0].spread += 1; });
  check_miss([](auto& in) { in.ensemble.sync_group[0] = 1; });
  check_miss([](auto& in) { in.wavelength_indices.push_back(1.34); });
  check_miss([](auto& in) { in.shape.kind = 1; });
  for (int i = 0; i < 15; ++i) {
    check_miss([&](auto& in) {
      double* values[]{ &in.shape.height,
                        &in.shape.upper_h,
                        &in.shape.lower_h,
                        &in.shape.upper_wedge_deg,
                        &in.shape.lower_wedge_deg,
                        &in.shape.face_distance[0],
                        &in.shape.face_distance[1],
                        &in.shape.face_distance[2],
                        &in.shape.face_distance[3],
                        &in.shape.face_distance[4],
                        &in.shape.face_distance[5],
                        &in.refractive_index,
                        &in.sun[0],
                        &in.sun[1],
                        &in.sun[2] };
      *values[i] += 0.01;
    });
  }
  for (int i = 0; i < 9; ++i) {
    check_miss([&](auto& in) {
      LUMICE_AnalyzeDistribution* axes[]{ &in.law.azimuth, &in.law.latitude, &in.law.roll };
      auto& axis = *axes[i / 3];
      if (i % 3 == 0) {
        axis.type = (axis.type + 1) % 6;
      } else if (i % 3 == 1) {
        axis.center += 1;
      } else {
        axis.spread += 1;
      }
    });
  }
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  runtime.Apply(fixture::InspectorCommand(Kind::kSkeleton, static_cast<int>(vm::Skeleton::kRandom)));
  EXPECT_TRUE(runtime.Model().Curves().members.empty());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  runtime.Apply(fixture::InspectorCommand(Kind::kFollow));
  EXPECT_FALSE(runtime.Busy());
  EXPECT_EQ(runtime.Model().Curves().members[0].source, source);
}

TEST(InspectorRuntimeChain, EightEntryLruIsClearedByNewGenerationAndReset) {
  gui::AnalyzeRuntime runtime;
  const auto input = [](int key) {
    auto value = fixture::InspectorPrism();
    value.refractive_index += key * 0.001;
    return value;
  };
  runtime.Open(input(0), 7);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_FALSE(runtime.Model().Curves().members.empty());
  const auto source = runtime.Model().Curves().members[0].source;
  const auto sphere = runtime.Snapshot().sphere;
  ASSERT_TRUE(sphere);
  for (int key = 1; key < 8; ++key) {
    runtime.Open(input(key), 7);
    EXPECT_FALSE(runtime.Snapshot().sphere);
    if (!fixture::DrainInspector(runtime)) {
      ADD_FAILURE() << "Path trace failed to drain";
      return;
    }
  }
  runtime.Open(input(0), 7);  // touch oldest; path 1 is now the eviction candidate
  EXPECT_FALSE(runtime.Busy());
  EXPECT_EQ(runtime.Snapshot().sphere, sphere);
  EXPECT_EQ(runtime.Model().Curves().members[0].source, source);
  runtime.Open(input(8), 7);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  runtime.Open(input(0), 7);
  EXPECT_FALSE(runtime.Busy());
  EXPECT_EQ(runtime.Snapshot().sphere, sphere);
  runtime.Open(input(1), 7);
  EXPECT_FALSE(runtime.Snapshot().sphere);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  runtime.Open(input(0), 8);
  EXPECT_FALSE(runtime.Snapshot().sphere);
  runtime.Open(input(0), 7);  // returning to an old generation cannot resurrect its cache
  EXPECT_FALSE(runtime.Snapshot().sphere);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_NE(runtime.Snapshot().sphere, sphere);
  runtime.Reset();
  EXPECT_FALSE(runtime.Snapshot().sphere);
  runtime.Open(input(0), 7);
  EXPECT_TRUE(runtime.Model().Curves().members.empty());
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_NE(runtime.Model().Curves().members[0].source, source);
}

TEST(InspectorRuntimeChain, SphereAdoptionIsEpochFencedAndCannotRewindANewerCursor) {
  gui::AnalyzeRuntime runtime;
  runtime.Open(fixture::InspectorPrism());
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
  while (!runtime.Model().Selection().arc && runtime.Busy() && std::chrono::steady_clock::now() < deadline) {
    runtime.Poll();
    std::this_thread::yield();
  }
  ASSERT_TRUE(runtime.Model().Selection().arc);
  const int curve = runtime.Model().Selection().arc->curve;
  ASSERT_GT(runtime.Model().Curves().curves[curve].nodes.size(), 2u);
  int node = 0;
  while (!runtime.Snapshot().sphere && std::chrono::steady_clock::now() < deadline) {
    node = 1 - node;
    runtime.Apply(fixture::InspectorCommand(Kind::kArcNode, curve, node));
    runtime.Poll();
    std::this_thread::yield();
  }
  ASSERT_TRUE(runtime.Snapshot().sphere);
  EXPECT_EQ(runtime.Model().Selection().arc->node, node);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Snapshot().detail_selection);
  EXPECT_EQ(runtime.Snapshot().detail_selection->node, node);
  const auto old_sphere = runtime.Snapshot().sphere;
  auto replacement = fixture::InspectorPrism();
  replacement.faces = { 1, 2 };
  runtime.Apply(fixture::InspectorCommand(Kind::kRetry));
  runtime.Open(replacement);
  EXPECT_FALSE(runtime.Snapshot().sphere);
  EXPECT_DOUBLE_EQ(runtime.Display().sphere_yaw, 0);
  EXPECT_DOUBLE_EQ(runtime.Display().sphere_pitch, 0);
  EXPECT_DOUBLE_EQ(runtime.Display().sphere_zoom, 1);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_TRUE(runtime.Snapshot().sphere);
  EXPECT_NE(runtime.Snapshot().sphere, old_sphere);
  EXPECT_TRUE(runtime.Snapshot().sphere->constant_field);
  EXPECT_TRUE(runtime.Snapshot().sphere->contours.empty());
}

TEST(InspectorRuntimeChain, PhysicalMembersShareWeightedRasterButKeepTheirOwnFiberCursorAndSphere) {
  gui::AnalyzeRuntime runtime;
  auto input = fixture::InspectorPrism();
  input.faces = { 4, 1 };
  input.law.latitude = input.law.roll = { 2, 0, 2 };
  input.ensemble.zenith = { 2, 90, 2 };
  input.ensemble.roll = { 2, 0, 2 };
  input.wavelength_indices.clear();
  runtime.Open(input);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_EQ(runtime.Model().Curves().members.size(), 1u);
  const auto literal_source = runtime.Model().Curves().members[0].source;
  input.symmetry = 6;
  runtime.Open(input);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_EQ(runtime.Model().Curves().members.size(), 2u);
  EXPECT_NE(runtime.Model().Curves().members[0].source, literal_source);
  EXPECT_EQ(runtime.Model().Curves().members[1].faces, (std::vector<int>{ 4, 2 }));
  EXPECT_EQ(runtime.Model().Curves().members[1].multiplicity, 2);
  int side_curve = -1;
  for (int i = 0; i < static_cast<int>(runtime.Model().Curves().curves.size()); ++i) {
    const auto& curve = runtime.Model().Curves().curves[i];
    if (curve.member_index == 1 && curve.nodes.size() > 2) {
      side_curve = i;
      break;
    }
  }
  ASSERT_GE(side_curve, 0);
  const auto& curve = runtime.Model().Curves().curves[side_curve];
  const auto& seed = curve.nodes[curve.nodes.size() / 2];
  auto point = fixture::InspectorCommand(Kind::kSkyPoint);
  point.vector = { seed.sky[0], seed.sky[1], seed.sky[2] };
  runtime.Apply(point);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  ASSERT_EQ(runtime.Snapshot().point.traces.members.size(), 2u);
  ASSERT_TRUE(runtime.Model().Selection().arc);
  EXPECT_EQ(runtime.Snapshot().active_member, 1);
  EXPECT_EQ(runtime.Display().profile, gui::InspectorProfile::kFiber);
  const auto selected = *runtime.Model().Selection().arc;
  EXPECT_EQ(runtime.Model().Curves().members[runtime.Model().Curves().curves[selected.curve].member_index].faces,
            (std::vector<int>{ 4, 2 }));
  ASSERT_TRUE(runtime.Snapshot().selected.expansion);
  ASSERT_TRUE(runtime.Snapshot().selected.profile);
  ASSERT_TRUE(runtime.Snapshot().sphere);
  const auto side_sphere = runtime.Snapshot().sphere;
  EXPECT_EQ(runtime.Snapshot().spheres.at({ 4, 2 }), side_sphere);
  ASSERT_FALSE(side_sphere->boundary_pieces.empty());
  for (const auto& piece : side_sphere->boundary_pieces) {
    for (const auto& u : piece.points) {
      EXPECT_GT(u[2], 0);  // Exit basal 2 requires downward internal propagation, hence positive body source z.
    }
  }
  runtime.Apply(fixture::InspectorCommand(Kind::kMember, 0));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Snapshot().active_member, 0);
  ASSERT_TRUE(runtime.Snapshot().sphere);
  EXPECT_NE(runtime.Snapshot().sphere, side_sphere);
  for (const auto& piece : runtime.Snapshot().sphere->boundary_pieces) {
    for (const auto& u : piece.points) {
      EXPECT_LT(u[2], 0);  // Basal 1 is the opposite body hemisphere, not merely a different cached pointer.
    }
  }
  runtime.Apply(fixture::InspectorCommand(Kind::kMember, 1));
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Snapshot().sphere, side_sphere);  // Per-literal reuse, no U_P relabeling.
  const auto focused = *runtime.Model().Selection().arc;
  runtime.SetBandSumEnabled(true);
  ASSERT_TRUE(fixture::DrainInspector(runtime));
  EXPECT_EQ(runtime.Model().Selection().arc->curve, focused.curve);
  const auto map = runtime.Snapshot().raster.map.View();
  ASSERT_TRUE(map);
  ASSERT_FALSE(map->pinned);
  ASSERT_FALSE(map->truncated);
  EXPECT_EQ(map->completed_samples, 65536);
  LUMICE_AnalyzeDensity* raw_density = nullptr;
  ASSERT_EQ(LUMICE_AnalyzeDensityCreate(&input.law, &raw_density), LUMICE_OK);
  vm::Density density(raw_density);
  std::vector<int> indices;
  const auto pixels = gui::InspectorSkyPixels(&indices, input.sun[2] < 0);
  const LUMICE_AnalyzeBandOptions options{ 0.85 * 3.14159265358979323846 / 180, 1 };
  std::vector<double> expected(map->pixel_count, -1);
  for (int index : indices)
    expected[index] = 0;
  for (const auto& member : runtime.Model().Curves().members) {
    if (member.fiber_info) {
      continue;
    }
    LUMICE_AnalyzePath* raw = nullptr;
    if (LUMICE_AnalyzePathCreate(&input.shape, member.faces.data(), static_cast<int>(member.faces.size()),
                                 input.refractive_index, &raw) != LUMICE_OK) {
      ADD_FAILURE() << "Literal oracle path failed";
      return;
    }
    vm::Path path(raw);
    vm::SkyBrightnessMap literal;
    if (literal.Query(path.get(), density.get(), input.sun, 32768, pixels, nullptr, &options) != LUMICE_OK ||
        !literal.View() || literal.View()->pixel_count != static_cast<int>(pixels.size())) {
      ADD_FAILURE() << "Literal oracle raster unavailable";
      return;
    }
    for (size_t i = 0; i < pixels.size(); ++i) {
      expected[indices[i]] += member.multiplicity * literal.View()->brightness[i];
    }
  }
  for (int pixel = 0; pixel < map->pixel_count; ++pixel) {
    if (std::isnan(expected[pixel])) {
      EXPECT_EQ(map->brightness[pixel], -1);  // Unavailable in either member stays unavailable.
    } else {
      EXPECT_DOUBLE_EQ(map->brightness[pixel], expected[pixel]);
    }
  }
  EXPECT_EQ(runtime.Model().Curves().members.size(), 4u);  // Two base + two Fiber sources, not truncated.
}

TEST(InspectorRuntimeChain, RasterGridHasIsotropicPolesOverlapAndRoundTrips) {
  using Grid = lumice::DualFisheyeGrid;
  std::vector<int> indices;
  const auto pixels = gui::InspectorSkyPixels(&indices);
  EXPECT_LT(pixels.size(), Grid::kWidth * Grid::kHeight);
  EXPECT_GT(pixels.size(), 24000u);
  double area = 0;
  for (size_t i = 0; i < pixels.size(); ++i) {
    const auto& pixel = pixels[i];
    area += pixel.solid_angle;
    EXPECT_GT(pixel.solid_angle, 0);
    const auto& v = pixel.centre;
    EXPECT_NEAR(v[0] * v[0] + v[1] * v[1] + v[2] * v[2], 1, 1e-12);
    const bool lower = indices[i] % Grid::kWidth >= Grid::kSide;
    if ((v[2] < 0) == lower) {
      const auto xy = Grid::Project(v);
      EXPECT_NEAR(xy[0], indices[i] % Grid::kWidth + 0.5, 1e-11);
      EXPECT_NEAR(xy[1], indices[i] / Grid::kWidth + 0.5, 1e-11);
    }
  }
  // Overlap is deliberately counted twice, not claimed to be new physical sky area.
  EXPECT_GT(area, 4 * 3.14159265358979323846);
  EXPECT_LT(area, 4 * 3.14159265358979323846 * 1.08);
  const auto pole = Grid::Direction(64, 64, false);
  const auto x = Grid::Direction(65, 64, false), y = Grid::Direction(64, 65, false);
  EXPECT_NEAR(x[2], y[2], 1e-15);
  EXPECT_GT(std::acos(x[2] * pole[2]) * 180 / 3.14159265358979323846, 1.0);
  EXPECT_LT(std::acos(x[2] * pole[2]) * 180 / 3.14159265358979323846, 1.5);
  for (double z : { -1e-6, 0., 1e-6 }) {
    const double sky[]{ std::sqrt(1 - z * z), 0, z };
    const auto xy = Grid::Project(sky);
    const auto back = Grid::Direction(xy[0] - (z < 0 ? Grid::kSide : 0), xy[1], z < 0);
    for (int k = 0; k < 3; ++k)
      EXPECT_NEAR(back[k], sky[k], 1e-12);
  }
}
}  // namespace
