#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <vector>

#include "config/config_manager.hpp"
#include "core/selected_lamp_detail.hpp"
#include "include/lumice_query.h"
#include "server/c_api_scene_internal.hpp"

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr const char* kScene = R"({"crystal":[{"id":7,"type":"prism","shape":{"height":0.3},
  "axis":{"zenith":{"type":"uniform","mean":90,"std":180}}}],"filter":[],"render":[],
  "scene":{"ray_num":2048,"max_hits":8,"light_source":{"type":"lamp","altitude":15,
    "azimuth":27,"distance":20,"radius":0.15,"range":0,"extinction":0,
    "spectrum":[{"wavelength":550.2,"weight":1.3}]},
    "scattering":[{"prob":0,"entries":[{"crystal":7,"proportion":1}]}]}})";

template <class T, void (*Release)(T**)>
struct Owner {
  T* value = nullptr;
  ~Owner() { Release(&value); }
  Owner() = default;
  Owner(const Owner&) = delete;
  Owner& operator=(const Owner&) = delete;
};
using Capture = Owner<LUMICE_SelectedLamp, LUMICE_SelectedLampDestroy>;
using Query = Owner<LUMICE_LampQuery, LUMICE_LampQueryDestroy>;
using Stream = Owner<LUMICE_LampPointStream, LUMICE_LampPointStreamDestroy>;
using Control = Owner<LUMICE_QueryControl, LUMICE_QueryControlDestroy>;

LUMICE_SelectedLampRequest CaptureRequest() {
  LUMICE_SelectedLampRequest r{};
  EXPECT_EQ(LUMICE_SelectedLampDefaults(&r), LUMICE_OK);
  r.capture_id = 71;
  r.discovery_generation = 19;
  r.crystal_id = 7;
  r.representative[0] = 3;
  r.representative[1] = 5;
  r.representative_count = 2;
  r.physical_symmetry = 7;
  r.roots_per_replication = 1024;
  r.memory_bytes = 64 * 1024 * 1024;
  return r;
}
LUMICE_LampQueryRequest QueryRequest() {
  LUMICE_LampQueryRequest r{};
  EXPECT_EQ(LUMICE_LampQueryDefaults(&r), LUMICE_OK);
  r.sky_columns = 8;
  r.sky_rows = 4;
  return r;
}
class CApiSelectedLamp : public testing::Test {
 protected:
  static void SetUpTestSuite() {
    ASSERT_EQ(LUMICE_SceneFromJson(kScene, &scene_), LUMICE_OK);
    auto r = CaptureRequest();
    ASSERT_EQ(LUMICE_SelectedLampRun(scene_, &r, nullptr, &source_), LUMICE_OK);
    ASSERT_EQ(LUMICE_SelectedLampGetSummary(source_, &summary_), LUMICE_OK);
    ASSERT_EQ(summary_.status, LUMICE_SELECTED_LAMP_COMPLETE);
    ASSERT_GT(summary_.events, 0u);
    // A separate native run with the same frozen input independently checks the
    // bridge's copies, geometry and units; run identities must still be distinct.
    lumice::SelectedLampRequest native;
    native.capture_id = r.capture_id;
    native.discovery_generation = r.discovery_generation;
    native.crystal_id = 7;
    native.representative = { 3, 5 };
    native.physical_symmetry = 7;
    native.roots_per_replication = r.roots_per_replication;
    native.memory_bytes = r.memory_bytes;
    reference_ = lumice::RunSelectedLamp(SceneRoot(scene_).get<lumice::ConfigManager>().scene_, native);
  }
  static void TearDownTestSuite() {
    reference_.reset();
    LUMICE_SelectedLampDestroy(&source_);
    LUMICE_SceneDestroy(scene_);
    scene_ = nullptr;
  }
  std::vector<LUMICE_LampQueryPoint> Points(const LUMICE_LampQuery* query) {
    Stream stream;
    EXPECT_EQ(LUMICE_LampPointStreamOpen(query, &stream.value), LUMICE_OK);
    std::vector<LUMICE_LampQueryPoint> result;
    LUMICE_LampPointPage page{};
    size_t calls = 0;
    do {
      LUMICE_LampQueryPoint buffer[17]{};
      EXPECT_EQ(LUMICE_LampPointStreamRead(stream.value, query, buffer, 17, 31, nullptr, &page), LUMICE_OK);
      EXPECT_LE(page.count, 17u);
      EXPECT_LE(page.scanned, 31u);
      result.insert(result.end(), buffer, buffer + page.count);
      ++calls;
    } while (page.status == LUMICE_LAMP_POINT_MORE && calls <= summary_.events + 1);
    EXPECT_EQ(page.status, LUMICE_LAMP_POINT_COMPLETE);
    return result;
  }
  static LUMICE_Scene* scene_;
  static LUMICE_SelectedLamp* source_;
  static LUMICE_SelectedLampSummary summary_;
  static std::shared_ptr<const lumice::SelectedLampResult> reference_;
};
LUMICE_Scene* CApiSelectedLamp::scene_ = nullptr;
LUMICE_SelectedLamp* CApiSelectedLamp::source_ = nullptr;
LUMICE_SelectedLampSummary CApiSelectedLamp::summary_{};
std::shared_ptr<const lumice::SelectedLampResult> CApiSelectedLamp::reference_;

TEST_F(CApiSelectedLamp, DefaultsAndBoundedCapture) {
  LUMICE_SelectedLampRequest r{};
  ASSERT_EQ(LUMICE_SelectedLampDefaults(&r), LUMICE_OK);
  EXPECT_EQ(r.seed, 73u);
  EXPECT_EQ(r.replications, 8u);
  EXPECT_EQ(r.roots_per_replication, 2048u);
  EXPECT_EQ(r.batch_roots, 256u);
  EXPECT_EQ(r.memory_bytes, 32u * 1024 * 1024);
  EXPECT_EQ(r.sampling, LUMICE_SELECTED_LAMP_AUTO);
  EXPECT_EQ(r.crystal_id, -1);
  EXPECT_EQ(r.representative_count, 0u);
  auto q = QueryRequest();
  EXPECT_EQ(q.distance_edge_count, 5u);
  EXPECT_DOUBLE_EQ(q.distance_edges_m[2], 10);
  EXPECT_TRUE(std::isinf(q.upper_m));
  EXPECT_DOUBLE_EQ(q.sky_rotation[4], 1);
  EXPECT_EQ(summary_.capture_id, 71u);
  EXPECT_EQ(summary_.discovery_generation, 19u);
  EXPECT_EQ(summary_.has_estimate, 1);
  EXPECT_EQ(summary_.complete_render_decomposition, 0);
  EXPECT_LE(summary_.used_bytes, summary_.retained_bytes);
  EXPECT_LE(summary_.retained_bytes, CaptureRequest().memory_bytes);
  EXPECT_NE(summary_.run, reference_->RunId());
  EXPECT_EQ(summary_.events, reference_->EventCount());
  EXPECT_EQ(summary_.batches, reference_->BatchCount());
  EXPECT_DOUBLE_EQ(summary_.y, reference_->SumY());
  EXPECT_DOUBLE_EQ(summary_.exposure, reference_->Exposure());
  EXPECT_DOUBLE_EQ(summary_.estimate_y, summary_.y / summary_.exposure);
  const auto& bounds = reference_->DistanceBounds();
  EXPECT_DOUBLE_EQ(summary_.min_b_m, bounds.min_b_m);
  EXPECT_DOUBLE_EQ(summary_.max_b_m, bounds.max_b_m);
  EXPECT_DOUBLE_EQ(summary_.y_p01_b_m, bounds.y_p01_b_m);
  EXPECT_DOUBLE_EQ(summary_.y_p99_b_m, bounds.y_p99_b_m);
}

TEST_F(CApiSelectedLamp, FullSkyAtlasWith64AdaptiveDistanceBins) {
  LUMICE_LampQueryRequest request{};
  ASSERT_EQ(LUMICE_LampQueryDefaults(&request), LUMICE_OK);
  request.sky_columns = 256;
  request.sky_rows = 128;
  double edges[65];
  for (size_t i = 0; i < 65; ++i) {
    edges[i] = std::exp(std::log(summary_.y_p01_b_m) + std::log(summary_.y_p99_b_m / summary_.y_p01_b_m) * i / 64);
  }
  request.distance_edges_m = edges;
  request.distance_edge_count = 65;
  Query query;
  ASSERT_EQ(LUMICE_LampQueryRun(source_, &request, nullptr, &query.value), LUMICE_OK);
  LUMICE_LampQuerySummary summary{};
  ASSERT_EQ(LUMICE_LampQueryGetSummary(query.value, &summary), LUMICE_OK);
  ASSERT_EQ(summary.status, LUMICE_LAMP_QUERY_COMPLETE);
  EXPECT_EQ(summary.has_estimate, 1);
  EXPECT_LE(summary.payload_bytes, request.memory_bytes);
  LUMICE_LampSkyAtlas atlas{};
  ASSERT_EQ(LUMICE_LampQueryGetSkyAtlas(query.value, &atlas), LUMICE_OK);
  ASSERT_EQ(atlas.count, size_t(LUMICE_LAMP_SKY_MAX_CELLS));
  ASSERT_NE(atlas.sky, nullptr);
  ASSERT_NE(atlas.sky_per_sr, nullptr);
  EXPECT_EQ(atlas.columns, 256u);
  EXPECT_EQ(atlas.rows, 128u);
  double sky_y = 0;
  size_t sky_events = 0;
  for (size_t i = 0; i < atlas.count; ++i) {
    sky_y += atlas.sky[i].y;
    sky_events += atlas.sky[i].events;
  }
  EXPECT_NEAR(sky_y, summary.selected.y, summary.selected.y * 2e-12);
  EXPECT_EQ(sky_events, summary_.events);
  const LUMICE_LampDistanceBin* bins = nullptr;
  size_t count = 0;
  ASSERT_EQ(LUMICE_LampQueryGetDistanceBins(query.value, &bins, &count), LUMICE_OK);
  ASSERT_EQ(count, 66u);
  RecordProperty("pod_adapter_bytes",
                 static_cast<int>(atlas.count * sizeof(LUMICE_LampMass) + count * sizeof(LUMICE_LampDistanceBin)));
  double distance_y = 0;
  for (size_t i = 0; i < count; ++i) {
    distance_y += bins[i].mass.y;
  }
  EXPECT_NEAR(distance_y, summary.selected.y, summary.selected.y * 2e-12);
  request.sky_rows = 129;
  Query invalid;
  EXPECT_EQ(LUMICE_LampQueryRun(source_, &request, nullptr, &invalid.value), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(invalid.value, nullptr);
}

TEST_F(CApiSelectedLamp, ReductionConservesRawPointMassAndExposesDensities) {
  Query all;
  auto request = QueryRequest();
  ASSERT_EQ(LUMICE_LampQueryRun(source_, &request, nullptr, &all.value), LUMICE_OK);
  const auto raw = Points(all.value);
  ASSERT_EQ(raw.size(), summary_.events);
  for (size_t i = 0; i < raw.size(); ++i) {
    const auto& p = raw[i];
    const auto& native = reference_->EventAt(i);
    EXPECT_EQ(p.event, i);
    EXPECT_EQ(p.run, summary_.run);
    EXPECT_DOUBLE_EQ(p.y, native.y);
    EXPECT_DOUBLE_EQ(p.b, native.placement.b);
    EXPECT_NEAR(p.position[0], p.b * p.sky[0], std::abs(p.position[0]) * 1e-7 + 1e-7);
  }
  LUMICE_LampSelectionPlane plane{ { 1, 0, 0 }, 5 };
  request.planes = &plane;
  request.plane_count = 1;
  request.lower_m = 4;
  request.upper_m = 18;
  request.identity_limit = 0;
  request.discovery = { 1, 71, 19, 9, 2.5, 3.5 };
  const double rotation[]{ 0, -1, 0, 1, 0, 0, 0, 0, 1 };
  std::copy_n(rotation, 9, request.sky_rotation);
  Query selected;
  ASSERT_EQ(LUMICE_LampQueryRun(source_, &request, nullptr, &selected.value), LUMICE_OK);
  LUMICE_LampQuerySummary s{};
  ASSERT_EQ(LUMICE_LampQueryGetSummary(selected.value, &s), LUMICE_OK);
  ASSERT_EQ(s.status, LUMICE_LAMP_QUERY_COMPLETE);
  EXPECT_EQ(s.run, summary_.run);
  EXPECT_EQ(s.retained_identities, 0u);
  EXPECT_EQ(s.discovery.chain_overflow, 9u);
  EXPECT_DOUBLE_EQ(s.discovery.other_y, 3.5);
  long double expected = 0;
  size_t count = 0;
  for (const auto& p : raw) {
    if (p.b >= 4 && p.b < 18 && p.position[0] <= 5) {
      expected += p.y;
      ++count;
    }
  }
  EXPECT_NEAR(s.selected.y, double(expected), summary_.y * 2e-12);
  EXPECT_EQ(s.selected.events, count);
  EXPECT_EQ(Points(selected.value).size(), count);
  EXPECT_NEAR(s.selected.y + s.complement.y, s.roi.y, summary_.y * 2e-12);
  EXPECT_NEAR(s.roi.y, summary_.y, summary_.y * 2e-12);
  EXPECT_NEAR(s.selected.contribution.value, s.selected.y / s.exposure, 1e-14);
  EXPECT_NEAR(s.selected.fraction.value, s.selected.y / s.roi.y, 1e-14);
  EXPECT_EQ(s.selected.contribution.replications, 8u);
  EXPECT_EQ(s.selected.contribution.precision, LUMICE_LAMP_PRECISION_ESTIMATED);
  EXPECT_TRUE(std::isfinite(s.selected.contribution.standard_error));
  const LUMICE_LampDistanceBin* bins = nullptr;
  size_t bins_count = 0;
  ASSERT_EQ(LUMICE_LampQueryGetDistanceBins(selected.value, &bins, &bins_count), LUMICE_OK);
  ASSERT_EQ(bins_count, request.distance_edge_count + 1);
  EXPECT_TRUE(std::isnan(bins[0].y_per_m));
  EXPECT_TRUE(std::isnan(bins[bins_count - 1].standard_error_per_m));
  EXPECT_TRUE(std::isinf(bins[bins_count - 1].upper_m));
  double integrated = bins[0].mass.y + bins[bins_count - 1].mass.y;
  for (size_t i = 1; i + 1 < bins_count; ++i) {
    const auto& b = bins[i];
    const double width = b.upper_m - b.lower_m;
    EXPECT_TRUE(std::isfinite(b.y_per_m));
    EXPECT_DOUBLE_EQ(b.y_per_m, b.mass.y / width);
    EXPECT_DOUBLE_EQ(b.contribution_per_m, b.mass.contribution.value / width);
    if (std::isfinite(b.mass.contribution.standard_error)) {
      EXPECT_DOUBLE_EQ(b.standard_error_per_m, b.mass.contribution.standard_error / width);
    } else {
      EXPECT_TRUE(std::isnan(b.standard_error_per_m));
      EXPECT_NE(b.mass.contribution.precision, LUMICE_LAMP_PRECISION_ESTIMATED);
    }
    integrated += b.y_per_m * width;
  }
  EXPECT_NEAR(integrated, s.selected.y, summary_.y * 2e-12);
  LUMICE_LampSkyAtlas atlas{};
  ASSERT_EQ(LUMICE_LampQueryGetSkyAtlas(selected.value, &atlas), LUMICE_OK);
  ASSERT_EQ(atlas.count, 32u);
  ASSERT_NE(atlas.sky_per_sr, nullptr);
  EXPECT_NEAR(atlas.cell_steradians * atlas.count, 4 * kPi, 1e-13);
  std::vector<long double> masses(atlas.count, 0);
  for (const auto& p : raw) {
    if (!(p.b >= 4 && p.b < 18 && p.position[0] <= 5)) {
      continue;
    }
    const double norm = std::sqrt(p.sky[0] * p.sky[0] + p.sky[1] * p.sky[1] + p.sky[2] * p.sky[2]);
    const double longitude = std::atan2(p.sky[0], -p.sky[1]);
    const auto col = std::min(size_t((longitude + kPi) / (2 * kPi) * atlas.columns), atlas.columns - 1);
    const auto row = std::min(size_t((p.sky[2] / norm + 1) * .5 * atlas.rows), atlas.rows - 1);
    masses[row * atlas.columns + col] += p.y;
  }
  double sky_total = 0;
  for (size_t i = 0; i < atlas.count; ++i) {
    EXPECT_NEAR(atlas.sky[i].y, double(masses[i]), summary_.y * 2e-12);
    EXPECT_NEAR(atlas.sky_per_sr[i], atlas.sky[i].contribution.value / atlas.cell_steradians, 1e-14);
    sky_total += atlas.sky[i].y;
  }
  EXPECT_NEAR(sky_total, s.selected.y, summary_.y * 2e-12);
  request.complement = 1;
  Query complement;
  ASSERT_EQ(LUMICE_LampQueryRun(source_, &request, nullptr, &complement.value), LUMICE_OK);
  LUMICE_LampQuerySummary c{};
  ASSERT_EQ(LUMICE_LampQueryGetSummary(complement.value, &c), LUMICE_OK);
  EXPECT_DOUBLE_EQ(c.selected.y, s.complement.y);
  EXPECT_DOUBLE_EQ(c.complement.y, s.selected.y);
}

TEST_F(CApiSelectedLamp, RetainedResultsStaleViewAndReplayGeometry) {
  LUMICE_Scene* scene = nullptr;
  ASSERT_EQ(LUMICE_SceneFromJson(kScene, &scene), LUMICE_OK);
  Capture source;
  const auto capture = CaptureRequest();
  ASSERT_EQ(LUMICE_SelectedLampRun(scene, &capture, nullptr, &source.value), LUMICE_OK);
  LUMICE_SceneDestroy(scene);
  Query query, other;
  const auto q = QueryRequest();
  ASSERT_EQ(LUMICE_LampQueryRun(source.value, &q, nullptr, &query.value), LUMICE_OK);
  ASSERT_EQ(LUMICE_LampQueryRun(source.value, &q, nullptr, &other.value), LUMICE_OK);
  Stream stream;
  ASSERT_EQ(LUMICE_LampPointStreamOpen(query.value, &stream.value), LUMICE_OK);
  LUMICE_SelectedLampDestroy(&source.value);
  LUMICE_LampQueryPoint point{};
  LUMICE_LampPointPage page{};
  ASSERT_EQ(LUMICE_LampPointStreamRead(stream.value, other.value, &point, 1, 1, nullptr, &page), LUMICE_OK);
  EXPECT_EQ(page.status, LUMICE_LAMP_POINT_STALE_VIEW);
  EXPECT_EQ(page.count, 0u);
  ASSERT_EQ(LUMICE_LampPointStreamRead(stream.value, query.value, &point, 1, 1, nullptr, &page), LUMICE_OK);
  ASSERT_EQ(page.count, 1u);
  EXPECT_EQ(point.event, 0u);
  LUMICE_SelectedLampReplay replay{};
  ASSERT_EQ(LUMICE_SelectedLampInspectEvent(source_, summary_.run, 0, .25, nullptr, &replay), LUMICE_OK);
  ASSERT_EQ(replay.status, LUMICE_LAMP_REPLAY_READY);
  ASSERT_EQ(replay.valid, 1);
  const auto detail = lumice::RecoverSelectedLampDetail(*reference_, { reference_->RunId(), 0 }, { 71, 19 });
  ASSERT_EQ(detail.status, lumice::SelectedLampDetailStatus::kReady);
  ASSERT_EQ(replay.count, detail.count);
  ASSERT_GT(replay.mesh.vertex_count, 0);
  EXPECT_GT(replay.mesh.edge_count, 0);
  for (int i = 0; i < 9; ++i) {
    EXPECT_DOUBLE_EQ(replay.pose[i], detail.event.placement.pose.m[i]);
  }
  for (int f = 0; f < replay.mesh.face_count; ++f) {
    bool found = false;
    for (int slot = 0; slot < detail.geometry.body.face_cnt; ++slot) {
      if (detail.geometry.body.face_present[slot] &&
          detail.geometry.body.face_number[slot] == replay.mesh.face_numbers_by_face[f]) {
        found = true;
        for (int j = 0; j < 3; ++j) {
          EXPECT_FLOAT_EQ(replay.mesh.face_normals[f * 3 + j], detail.geometry.body.face_normal[slot * 3 + j]);
        }
      }
    }
    EXPECT_TRUE(found);
  }
  EXPECT_DOUBLE_EQ(replay.wavelength, 550.2f);
  EXPECT_DOUBLE_EQ(replay.optical_weight, detail.crossings[detail.count - 1].outgoing_weight);
  for (size_t i = 0; i < replay.count; ++i) {
    const auto body = detail.crossings[i].point;
    const double components[]{ body.x, body.y, body.z };
    for (size_t j = 0; j < 3; ++j) {
      double offset = 0;
      for (size_t k = 0; k < 3; ++k) {
        offset += double(detail.event.placement.pose.m[j * 3 + k]) * components[k];
      }
      EXPECT_DOUBLE_EQ(replay.body_points[i][j], components[j]);
      EXPECT_DOUBLE_EQ(replay.points[i][j], detail.position[j] + .25 * offset);
      EXPECT_DOUBLE_EQ(replay.crystal_position[j], detail.position[j]);
      EXPECT_DOUBLE_EQ(replay.source[j], detail.source[j]);
    }
    EXPECT_EQ(replay.literal[i], detail.optical.literal[i]);
  }
  EXPECT_DOUBLE_EQ(replay.outgoing[0], -double(reference_->EventAt(0).placement.sky.x));
  ASSERT_EQ(LUMICE_SelectedLampInspectEvent(source_, summary_.run + 1, 0, 1, nullptr, &replay), LUMICE_OK);
  EXPECT_EQ(replay.status, LUMICE_LAMP_REPLAY_STALE_IDENTITY);
  EXPECT_EQ(replay.valid, 0);
  EXPECT_EQ(replay.count, 0u);
  ASSERT_EQ(LUMICE_SelectedLampInspectEvent(source_, summary_.run, summary_.events, 1, nullptr, &replay), LUMICE_OK);
  EXPECT_EQ(replay.status, LUMICE_LAMP_REPLAY_STALE_IDENTITY);
  LUMICE_LampPointStreamCancel(stream.value);
  ASSERT_EQ(LUMICE_LampPointStreamRead(stream.value, query.value, &point, 1, 1, nullptr, &page), LUMICE_OK);
  EXPECT_EQ(page.status, LUMICE_LAMP_POINT_CANCELLED);
}

TEST_F(CApiSelectedLamp, PrearmedControlCancelsAllStagesAndDestroyClearsSlots) {
  Control control;
  ASSERT_EQ(LUMICE_QueryControlCreate(&control.value), LUMICE_OK);
  EXPECT_EQ(LUMICE_QueryControlCreate(&control.value), LUMICE_ERR_INVALID_VALUE);
  LUMICE_QueryControlCancel(control.value);
  LUMICE_QueryControlCancel(control.value);
  Capture stopped;
  const auto request = CaptureRequest();
  ASSERT_EQ(LUMICE_SelectedLampRun(scene_, &request, control.value, &stopped.value), LUMICE_OK);
  LUMICE_SelectedLampSummary summary{};
  ASSERT_EQ(LUMICE_SelectedLampGetSummary(stopped.value, &summary), LUMICE_OK);
  EXPECT_EQ(summary.status, LUMICE_SELECTED_LAMP_CANCELLED);
  EXPECT_EQ(summary.has_estimate, 0);
  EXPECT_TRUE(std::isnan(summary.estimate_y));
  Query query, cancelled;
  const auto q = QueryRequest();
  ASSERT_EQ(LUMICE_LampQueryRun(source_, &q, control.value, &cancelled.value), LUMICE_OK);
  LUMICE_LampQuerySummary reduced{};
  ASSERT_EQ(LUMICE_LampQueryGetSummary(cancelled.value, &reduced), LUMICE_OK);
  EXPECT_EQ(reduced.status, LUMICE_LAMP_QUERY_CANCELLED);
  EXPECT_EQ(reduced.has_estimate, 0);
  ASSERT_EQ(LUMICE_LampQueryRun(source_, &q, nullptr, &query.value), LUMICE_OK);
  Stream stream;
  ASSERT_EQ(LUMICE_LampPointStreamOpen(query.value, &stream.value), LUMICE_OK);
  LUMICE_LampQueryPoint point{};
  point.y = -1;
  LUMICE_LampPointPage page{};
  ASSERT_EQ(LUMICE_LampPointStreamRead(stream.value, query.value, &point, 1, 31, control.value, &page), LUMICE_OK);
  EXPECT_EQ(page.status, LUMICE_LAMP_POINT_CANCELLED);
  EXPECT_EQ(page.count, 0u);
  EXPECT_DOUBLE_EQ(point.y, -1);
  LUMICE_SelectedLampReplay replay{};
  ASSERT_EQ(LUMICE_SelectedLampInspectEvent(source_, summary_.run, 0, 1, control.value, &replay), LUMICE_OK);
  EXPECT_EQ(replay.status, LUMICE_LAMP_REPLAY_CANCELLED);
  EXPECT_EQ(replay.valid, 0);
  LUMICE_QueryControlDestroy(&control.value);
  EXPECT_EQ(control.value, nullptr);
  LUMICE_LampPointStreamDestroy(&stream.value);
  EXPECT_EQ(stream.value, nullptr);
  LUMICE_LampQueryDestroy(&query.value);
  EXPECT_EQ(query.value, nullptr);
  LUMICE_SelectedLampDestroy(&stopped.value);
  EXPECT_EQ(stopped.value, nullptr);
}

TEST_F(CApiSelectedLamp, MemoryCoverageAndSourceFailuresHaveNamedStatuses) {
  auto r = CaptureRequest();
  r.memory_bytes = 1;
  Capture limited;
  ASSERT_EQ(LUMICE_SelectedLampRun(scene_, &r, nullptr, &limited.value), LUMICE_OK);
  LUMICE_SelectedLampSummary summary{};
  ASSERT_EQ(LUMICE_SelectedLampGetSummary(limited.value, &summary), LUMICE_OK);
  EXPECT_EQ(summary.status, LUMICE_SELECTED_LAMP_MEMORY_LIMIT);
  EXPECT_TRUE(std::isnan(summary.min_b_m));
  EXPECT_TRUE(std::isnan(summary.max_b_m));
  EXPECT_TRUE(std::isnan(summary.y_p01_b_m));
  EXPECT_TRUE(std::isnan(summary.y_p99_b_m));
  Query incomplete;
  auto q = QueryRequest();
  ASSERT_EQ(LUMICE_LampQueryRun(limited.value, &q, nullptr, &incomplete.value), LUMICE_OK);
  LUMICE_LampQuerySummary s{};
  ASSERT_EQ(LUMICE_LampQueryGetSummary(incomplete.value, &s), LUMICE_OK);
  EXPECT_EQ(s.status, LUMICE_LAMP_QUERY_SOURCE_INCOMPLETE);
  Stream unavailable;
  ASSERT_EQ(LUMICE_LampPointStreamOpen(incomplete.value, &unavailable.value), LUMICE_OK);
  LUMICE_LampQueryPoint point{};
  LUMICE_LampPointPage page{};
  ASSERT_EQ(LUMICE_LampPointStreamRead(unavailable.value, incomplete.value, &point, 1, 1, nullptr, &page), LUMICE_OK);
  EXPECT_EQ(page.status, LUMICE_LAMP_POINT_UNAVAILABLE);
  const LUMICE_LampDistanceBin* bins = nullptr;
  size_t count = 99;
  ASSERT_EQ(LUMICE_LampQueryGetDistanceBins(incomplete.value, &bins, &count), LUMICE_OK);
  EXPECT_EQ(bins, nullptr);
  EXPECT_EQ(count, 0u);
  q.memory_bytes = 1;
  Query low;
  ASSERT_EQ(LUMICE_LampQueryRun(source_, &q, nullptr, &low.value), LUMICE_OK);
  ASSERT_EQ(LUMICE_LampQueryGetSummary(low.value, &s), LUMICE_OK);
  EXPECT_EQ(s.status, LUMICE_LAMP_QUERY_MEMORY_LIMIT);
  LUMICE_Scene* solar = nullptr;
  const auto solar_error = LUMICE_SceneMergePatch(
      scene_, R"({"scene":{"light_source":{"type":"sun","altitude":0,"azimuth":0,"diameter":0}}})", &solar, nullptr);
  ASSERT_NE(solar, nullptr);
  r = CaptureRequest();
  Capture unsupported;
  const auto run_error = LUMICE_SelectedLampRun(solar, &r, nullptr, &unsupported.value);
  LUMICE_SceneDestroy(solar);
  ASSERT_EQ(solar_error, LUMICE_OK);
  ASSERT_EQ(run_error, LUMICE_OK);
  ASSERT_EQ(LUMICE_SelectedLampGetSummary(unsupported.value, &summary), LUMICE_OK);
  EXPECT_EQ(summary.status, LUMICE_SELECTED_LAMP_UNSUPPORTED);
  EXPECT_EQ(summary.has_estimate, 0);
  r.sampling = LUMICE_SELECTED_LAMP_ORDINARY;
  r.replications = 1;
  r.roots_per_replication = 128;
  Capture ordinary;
  ASSERT_EQ(LUMICE_SelectedLampRun(scene_, &r, nullptr, &ordinary.value), LUMICE_OK);
  ASSERT_EQ(LUMICE_SelectedLampGetSummary(ordinary.value, &summary), LUMICE_OK);
  EXPECT_EQ(summary.status, LUMICE_SELECTED_LAMP_COMPLETE);
  r = CaptureRequest();
  r.roi = { 1, { 0, 0, 1 }, .5f };
  Capture cone;
  ASSERT_EQ(LUMICE_SelectedLampRun(scene_, &r, nullptr, &cone.value), LUMICE_OK);
  q = QueryRequest();
  Query wide;
  ASSERT_EQ(LUMICE_LampQueryRun(cone.value, &q, nullptr, &wide.value), LUMICE_OK);
  ASSERT_EQ(LUMICE_LampQueryGetSummary(wide.value, &s), LUMICE_OK);
  EXPECT_EQ(s.status, LUMICE_LAMP_QUERY_COVERAGE_UNAVAILABLE);
  q.roi = r.roi;
  Query narrow;
  ASSERT_EQ(LUMICE_LampQueryRun(cone.value, &q, nullptr, &narrow.value), LUMICE_OK);
  ASSERT_EQ(LUMICE_LampQueryGetSummary(narrow.value, &s), LUMICE_OK);
  EXPECT_EQ(s.status, LUMICE_LAMP_QUERY_COMPLETE);
  LUMICE_LampSkyAtlas atlas{};
  ASSERT_EQ(LUMICE_LampQueryGetSkyAtlas(narrow.value, &atlas), LUMICE_OK);
  EXPECT_EQ(atlas.sky_per_sr, nullptr);
}

TEST_F(CApiSelectedLamp, InvalidArgumentsAndNullContracts) {
  Capture capture;
  Query query;
  Stream stream;
  auto r = CaptureRequest();
  auto q = QueryRequest();
  EXPECT_EQ(LUMICE_QueryControlCreate(nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_SelectedLampDefaults(nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_LampQueryDefaults(nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_SelectedLampRun(nullptr, &r, nullptr, &capture.value), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_SelectedLampRun(scene_, nullptr, nullptr, &capture.value), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_SelectedLampRun(scene_, &r, nullptr, nullptr), LUMICE_ERR_NULL_ARG);
  auto* original = source_;
  EXPECT_EQ(LUMICE_SelectedLampRun(scene_, &r, nullptr, &original), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(original, source_);
  r.representative_count = LUMICE_QUERY_MAX_HITS + 1;
  EXPECT_EQ(LUMICE_SelectedLampRun(scene_, &r, nullptr, &capture.value), LUMICE_ERR_INVALID_VALUE);
  r = CaptureRequest();
  r.physical_symmetry = 256;
  EXPECT_EQ(LUMICE_SelectedLampRun(scene_, &r, nullptr, &capture.value), LUMICE_ERR_INVALID_VALUE);
  r = CaptureRequest();
  r.seed = 0;
  EXPECT_EQ(LUMICE_SelectedLampRun(scene_, &r, nullptr, &capture.value), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(capture.value, nullptr);
  EXPECT_EQ(LUMICE_LampQueryRun(nullptr, &q, nullptr, &query.value), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_LampQueryRun(source_, nullptr, nullptr, &query.value), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_LampQueryRun(source_, &q, nullptr, nullptr), LUMICE_ERR_NULL_ARG);
  q.distance_edges_m = nullptr;
  EXPECT_EQ(LUMICE_LampQueryRun(source_, &q, nullptr, &query.value), LUMICE_ERR_NULL_ARG);
  q = QueryRequest();
  q.plane_count = 1;
  EXPECT_EQ(LUMICE_LampQueryRun(source_, &q, nullptr, &query.value), LUMICE_ERR_NULL_ARG);
  q = QueryRequest();
  q.sky_rotation[0] = -1;
  EXPECT_EQ(LUMICE_LampQueryRun(source_, &q, nullptr, &query.value), LUMICE_ERR_INVALID_VALUE);
  q = QueryRequest();
  const double edges[]{ 2, 1 };
  q.distance_edges_m = edges;
  q.distance_edge_count = 2;
  EXPECT_EQ(LUMICE_LampQueryRun(source_, &q, nullptr, &query.value), LUMICE_ERR_INVALID_VALUE);
  q = QueryRequest();
  q.discovery = { 1, 72, 19, 0, 0, 0 };
  EXPECT_EQ(LUMICE_LampQueryRun(source_, &q, nullptr, &query.value), LUMICE_ERR_INVALID_VALUE);
  q = QueryRequest();
  ASSERT_EQ(LUMICE_LampQueryRun(source_, &q, nullptr, &query.value), LUMICE_OK);
  auto* retained = query.value;
  EXPECT_EQ(LUMICE_LampQueryRun(source_, &q, nullptr, &query.value), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(query.value, retained);
  EXPECT_EQ(LUMICE_LampPointStreamOpen(nullptr, &stream.value), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_LampPointStreamOpen(query.value, nullptr), LUMICE_ERR_NULL_ARG);
  ASSERT_EQ(LUMICE_LampPointStreamOpen(query.value, &stream.value), LUMICE_OK);
  EXPECT_EQ(LUMICE_LampPointStreamOpen(query.value, &stream.value), LUMICE_ERR_INVALID_VALUE);
  LUMICE_LampQueryPoint point{};
  LUMICE_LampPointPage page{};
  EXPECT_EQ(LUMICE_LampPointStreamRead(nullptr, query.value, &point, 1, 1, nullptr, &page), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_LampPointStreamRead(stream.value, nullptr, &point, 1, 1, nullptr, &page), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_LampPointStreamRead(stream.value, query.value, nullptr, 1, 1, nullptr, &page), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_LampPointStreamRead(stream.value, query.value, &point, 0, 1, nullptr, &page),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_LampPointStreamRead(stream.value, query.value, &point, LUMICE_LAMP_POINT_MAX_POINTS + 1, 1, nullptr,
                                       &page),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_LampPointStreamRead(stream.value, query.value, &point, 1, 0, nullptr, &page),
            LUMICE_ERR_INVALID_VALUE);
  LUMICE_SelectedLampSummary summary{};
  LUMICE_LampQuerySummary s{};
  LUMICE_LampSkyAtlas atlas{};
  const LUMICE_LampDistanceBin* bins = nullptr;
  size_t count = 99;
  EXPECT_EQ(LUMICE_SelectedLampGetSummary(nullptr, &summary), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_SelectedLampGetSummary(source_, nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_LampQueryGetSummary(nullptr, &s), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_LampQueryGetSummary(query.value, nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_LampQueryGetDistanceBins(nullptr, &bins, &count), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(count, 0u);
  EXPECT_EQ(LUMICE_LampQueryGetDistanceBins(query.value, nullptr, &count), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_LampQueryGetDistanceBins(query.value, &bins, nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_LampQueryGetSkyAtlas(nullptr, &atlas), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_LampQueryGetSkyAtlas(query.value, nullptr), LUMICE_ERR_NULL_ARG);
  LUMICE_SelectedLampReplay replay{};
  EXPECT_EQ(LUMICE_SelectedLampInspectEvent(nullptr, 0, 0, 1, nullptr, &replay), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_SelectedLampInspectEvent(source_, 0, 0, 1, nullptr, nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_SelectedLampInspectEvent(source_, summary_.run, 0, 0, nullptr, &replay), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_SelectedLampInspectEvent(source_, summary_.run, 0, std::numeric_limits<double>::infinity(), nullptr,
                                            &replay),
            LUMICE_ERR_INVALID_VALUE);
  LUMICE_QueryControlCancel(nullptr);
  LUMICE_QueryControlDestroy(nullptr);
  LUMICE_SelectedLampDestroy(nullptr);
  LUMICE_LampQueryDestroy(nullptr);
  LUMICE_LampPointStreamCancel(nullptr);
  LUMICE_LampPointStreamDestroy(nullptr);
}
}  // namespace
