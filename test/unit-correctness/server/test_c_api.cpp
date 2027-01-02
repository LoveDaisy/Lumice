#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "config/crystal_config.hpp"  // core PrismCrystalParam + from_json, the sync-group canonical-form authority
#include "config/filter_config.hpp"   // core FilterConfig + to_json, for emit isomorphism cross-check
#include "config/raypath_color_config.hpp"  // core RaypathColorConfig + to_json, for color-class isomorphism
#include "config/render_config.hpp"         // core RenderConfig, for the marker family's non-zero defaults
#include "core/crystal.hpp"
#include "core/def.hpp"
#include "include/lumice_api_version.h"
#include "include/lumice_base.h"
#include "include/lumice_editor.h"
#include "include/lumice_engine.h"
#include "include/lumice_render.h"
#include "include/lumice_scene.h"
#include "server/c_api_internal.hpp"
#include "support/env_var.hpp"
#include "support/log_capture.hpp"

// Regression guard (task-fix-stats-ray-count-u32-overflow): ray-count fields must be
// 64-bit so totals > 2^32 never truncate on Windows, where `unsigned long` is 32-bit
// (the status-bar ray-count rollover reported by Windows users). These field-level
// asserts complement the header-level guard in lumice_engine.h: they verify the struct fields
// actually use the 64-bit type, not just that the typedef is wide enough.
static_assert(sizeof(((LUMICE_StatsResult*)nullptr)->sim_ray_num) >= 8, "stats sim_ray_num must be 64-bit");
static_assert(sizeof(((LUMICE_StatsResult*)nullptr)->ray_seg_num) >= 8, "stats ray_seg_num must be 64-bit");
static_assert(sizeof(((LUMICE_StatsResult*)nullptr)->crystal_num) >= 8, "stats crystal_num must be 64-bit");

// ABI guard (backend-lifecycle-epoch): appending the trailing uint64 `epoch`
// grew LUMICE_RawXyzResult from 56 → 64 bytes (effective_pixels@48 + 4 pad +
// epoch@56, 8-aligned). test/e2e/capi_runner.py mirrors this exact size; keep the
// two in lockstep (measured, not assumed — ctypes.sizeof == 64).
// The absolute-normalization denominator `emitted_energy` (float) then went into
// that 4-byte pad at offset 52 rather than onto the end, so the size stays 64 and
// `epoch` keeps offset 56 — the offset asserts below are what make that a checked
// claim rather than a hoped-for one.
// The exposure anchor `anchor_l99_sky` then found NO pad left to occupy — the four asserts
// below are what turned that from an assumption into a checked fact — so it went on the end
// at offset 64 and the struct grew to 68, rounded to 72 by its own 8-byte alignment. This is
// a real ABI size change, not a free append: an un-recompiled caller's buffer is 8 bytes
// short per row. Both numbers are asserted rather than one derived from the other, because
// an offset can move without the size changing and vice versa.
static_assert(sizeof(LUMICE_RawXyzResult) == 72, "LUMICE_RawXyzResult ABI must be 72 bytes (capi_runner.py mirror)");
static_assert(offsetof(LUMICE_RawXyzResult, effective_pixels) == 48, "LUMICE_RawXyzResult layout drift");
static_assert(offsetof(LUMICE_RawXyzResult, emitted_energy) == 52,
              "emitted_energy must occupy the pre-existing pad, not grow the struct");
static_assert(offsetof(LUMICE_RawXyzResult, epoch) == 56, "epoch offset must be unchanged by emitted_energy");
// Lands in the tail padding anchor_l99_sky's 8-byte rounding created, so it costs no size. The
// offset assertion is what says it went THERE and not onto the end (which would grow the struct
// to 80 and silently overrun every mirrored caller's buffer).
static_assert(offsetof(LUMICE_RawXyzResult, axis_solid_angle) == 68,
              "axis_solid_angle must occupy anchor_l99_sky's tail padding, not extend the struct");
static_assert(offsetof(LUMICE_RawXyzResult, anchor_l99_sky) == 64,
              "anchor_l99_sky must append after epoch, leaving every existing offset alone");

// ABI guards for the other structs test/e2e/capi_runner.py mirrors. Added after
// task-cuda-ctypes-teardown-crash: LUMICE_RenderResult grew from 24 → 32 bytes
// in task-345.3 when composite_p99_y was appended (float@24 + 4 pad, 8-aligned),
// but the ctypes mirror was not updated. Result: the render getter wrote
// 8 bytes past the Python-allocated (LUMICE_RenderResult * 1)() buffer on every
// poll, corrupting the Python heap and aborting under _ctypes teardown or the
// next glibc malloc/free check. LUMICE_ServerConfig has the same failure mode
// (12 vs 8 byte drift after preferred_backend was appended). Static-assert both
// so a future field addition breaks the build instead of silently corrupting
// pytest heaps.
static_assert(sizeof(LUMICE_RenderResult) == 32, "LUMICE_RenderResult ABI must be 32 bytes (capi_runner.py mirror)");
static_assert(sizeof(LUMICE_ServerConfig) == 12, "LUMICE_ServerConfig ABI must be 12 bytes (capi_runner.py mirror)");

namespace {

// Build a deterministic (NO_RANDOM) LUMICE_Distribution scalar.
LUMICE_Distribution DetDist(float value) {
  return LUMICE_Distribution{ LUMICE_DIST_NO_RANDOM, value, 0.0f };
}

// wire format, so the round-trip and isomorphism tests below keep asserting exactly what they
// did. The wrapper's own snprintf-style buffer contract died with it; the live equivalent is
// LUMICE_SceneToJson, whose contract is pinned in test_c_api_scene.cpp.

// JSON text -> Scene handle -> commit. Replaces the retired LUMICE_CommitConfig: one commit
// entry point remains, and it takes a handle.
LUMICE_ErrorCode CommitJsonConfig(LUMICE_Server* server, const char* json) {
  LUMICE_Scene* scene = nullptr;
  if (auto err = LUMICE_SceneFromJson(json, &scene); err != LUMICE_OK) {
    return err;
  }
  const auto err = LUMICE_CommitScene(server, scene, /*out_reused=*/nullptr);
  LUMICE_SceneDestroy(scene);
  return err;
}

// and handed the document to the same core commit LUMICE_CommitScene uses, so routing the
// throw (unset/invalid filter type) maps to LUMICE_ERR_INVALID_CONFIG exactly as the retired
// wrapper mapped it, so the negative tests keep their expected code.

// Build a deterministic prism param: `height` scalar + six face_distance = 1.0
// (the regular-hexagon default the old JSON path relied on).
LUMICE_CrystalShape MakePrismParam(float height = 1.0f) {
  LUMICE_CrystalShape p{};
  p.type = 0;
  p.height = DetDist(height);
  for (auto& fd : p.face_distance) {
    fd = DetDist(1.0f);
  }
  return p;
}

// Build a deterministic pyramid param. Wedge angles default to 28.0° (the same
// value the old 3-arg CreatePyramid Miller-[1,0,1] default produced).
LUMICE_CrystalShape MakePyramidParam(float prism_h, float upper_h, float lower_h, float upper_wedge = 28.0f,
                                     float lower_wedge = 28.0f) {
  LUMICE_CrystalShape p{};
  p.type = 1;
  p.prism_h = DetDist(prism_h);
  p.upper_h = DetDist(upper_h);
  p.lower_h = DetDist(lower_h);
  p.upper_wedge_angle = upper_wedge;
  p.lower_wedge_angle = lower_wedge;
  for (auto& fd : p.face_distance) {
    fd = DetDist(1.0f);
  }
  return p;
}

}  // namespace

namespace {

nlohmann::json ExpandOperatorJson(const LUMICE_CrystalShape& crystal, const char* text, unsigned int flags,
                                  int symmetry = 0) {
  size_t required = 0;
  if (LUMICE_ExpandEquivalentRaypathText(&crystal, text, flags, symmetry, nullptr, 0, &required) != LUMICE_OK ||
      required == 0) {
    ADD_FAILURE() << "operator expansion size query failed";
    return {};
  }
  std::vector<char> buffer(required, '?');
  EXPECT_EQ(
      LUMICE_ExpandEquivalentRaypathText(&crystal, text, flags, symmetry, buffer.data(), buffer.size(), &required),
      LUMICE_OK);
  return nlohmann::json::parse(buffer.data());
}

}  // namespace

TEST(OperatorEquivalentApi, TwoCallBufferContractAndDeterministicSchema) {
  const auto crystal = MakePrismParam();
  const auto json = ExpandOperatorJson(crystal, "3-1-4-5", 3u);
  EXPECT_EQ(json["commuting"], (nlohmann::json{ "3-1-4-5", "3-4-1-5" }));
  EXPECT_NE(std::find(json["parallel_sub"].begin(), json["parallel_sub"].end(), "3-4-2-5"), json["parallel_sub"].end());
  EXPECT_FALSE(json["overflow"].get<bool>());
  EXPECT_EQ(json, ExpandOperatorJson(crystal, "3-1-4-5", 3u));
  EXPECT_EQ(ExpandOperatorJson(crystal, "03-01-05", 0u)["commuting"], nlohmann::json::array({ "3-1-5" }));
  size_t required = 0;
  ASSERT_EQ(LUMICE_ExpandEquivalentRaypathText(&crystal, "3-1-5", 2u, 0, nullptr, 0, &required), LUMICE_OK);
  std::vector<char> buffer(required + 1, '?');
  EXPECT_EQ(LUMICE_ExpandEquivalentRaypathText(&crystal, "3-1-5", 2u, 0, buffer.data(), required - 1, &required),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_TRUE(std::all_of(buffer.begin(), buffer.end(), [](char c) { return c == '?'; }));
  ASSERT_EQ(LUMICE_ExpandEquivalentRaypathText(&crystal, "3-1-5", 2u, 0, buffer.data(), required, &required),
            LUMICE_OK);
  EXPECT_EQ(buffer[required - 1], '\0');
  EXPECT_EQ(buffer[required], '?');
}

TEST(OperatorEquivalentApi, RejectsInvalidBatchArgumentsAndLiteralSyntax) {
  auto crystal = MakePrismParam();
  size_t required = 12345;
  EXPECT_EQ(LUMICE_ExpandEquivalentRaypathText(nullptr, "3-5", 0, 0, nullptr, 0, &required), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_ExpandEquivalentRaypathText(&crystal, nullptr, 0, 0, nullptr, 0, &required), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_ExpandEquivalentRaypathText(&crystal, "3-5", 0, 0, nullptr, 0, nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_ExpandEquivalentRaypathText(&crystal, "3-5", 4u, 0, nullptr, 0, &required),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_ExpandEquivalentRaypathText(&crystal, "3-5", 0, 8, nullptr, 0, &required), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_ExpandEquivalentRaypathText(&crystal, "3-5", 0, -1, nullptr, 0, &required),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_ExpandEquivalentRaypathText(&crystal, "3-5", 0, 0, nullptr, 1, &required), LUMICE_ERR_INVALID_VALUE);
  for (const char* text : { "", "1", "3-1-1-5", "3-9", "13-1-3", "3--5", "3-", "3-5;3-7", "3-*", " 3-5",
                            "3-9999999999999999999999999999" }) {
    EXPECT_EQ(LUMICE_ExpandEquivalentRaypathText(&crystal, text, 3u, 0, nullptr, 0, &required),
              LUMICE_ERR_INVALID_VALUE)
        << text;
  }
  std::string too_long = "3";
  for (size_t i = 1; i <= lumice::kMaxHits; ++i) {
    too_long += i % 2 ? "-5" : "-3";
  }
  EXPECT_EQ(LUMICE_ExpandEquivalentRaypathText(&crystal, too_long.c_str(), 0, 0, nullptr, 0, &required),
            LUMICE_ERR_INVALID_VALUE);
  crystal.type = 99;
  EXPECT_EQ(LUMICE_ExpandEquivalentRaypathText(&crystal, "3-5", 0, 0, nullptr, 0, &required), LUMICE_ERR_INVALID_VALUE);
  crystal = MakePrismParam();
  crystal.roll.type = 99;
  EXPECT_EQ(LUMICE_ExpandEquivalentRaypathText(&crystal, "3-5", 0, 0, nullptr, 0, &required),
            LUMICE_ERR_INVALID_CONFIG);
  crystal = MakePrismParam();
  crystal.face_distance[0].center = std::numeric_limits<float>::quiet_NaN();
  EXPECT_EQ(LUMICE_ExpandEquivalentRaypathText(&crystal, "3-5", 0, 0, nullptr, 0, &required),
            LUMICE_ERR_INVALID_CONFIG);
  EXPECT_EQ(required, 12345u);
}

TEST(OperatorEquivalentApi, CoverageIsFilterPbdNotPointwiseOrPhysicalEquivalence) {
  auto crystal = MakePrismParam();
  EXPECT_EQ(ExpandOperatorJson(crystal, "3-1-5", 2u)["covered_by_pbd"], (nlohmann::json{ true, false }));
  EXPECT_EQ(ExpandOperatorJson(crystal, "3-1-5", 2u, LUMICE_RAYPATH_SYMMETRY_B)["covered_by_pbd"],
            (nlohmann::json{ true, true }));
  const auto pyramid = MakePyramidParam(1.0f, 0.3f, 0.3f);
  EXPECT_EQ(ExpandOperatorJson(pyramid, "13-1-3", 2u, LUMICE_RAYPATH_SYMMETRY_B)["covered_by_pbd"],
            (nlohmann::json{ true, false }));
  // P cannot change an internal face while keeping the entry/exit prism faces.
  EXPECT_EQ(ExpandOperatorJson(crystal, "3-4-5", 2u, LUMICE_RAYPATH_SYMMETRY_P)["covered_by_pbd"],
            (nlohmann::json{ true, false }));
  EXPECT_EQ(ExpandOperatorJson(crystal, "1-3-2", 2u, LUMICE_RAYPATH_SYMMETRY_P)["covered_by_pbd"],
            (nlohmann::json{ true, true }));
  // sigma_a=0 fixes the internal face 3, so its opposite 6 is not covered.
  crystal.azimuth = { LUMICE_DIST_UNIFORM, 0, 360 };
  crystal.roll = DetDist(0);
  EXPECT_EQ(ExpandOperatorJson(crystal, "1-3-2", 2u, LUMICE_RAYPATH_SYMMETRY_D)["covered_by_pbd"],
            (nlohmann::json{ true, false }));
  // roll=90 selects sigma_a=3, which exchanges opposite prism faces 3/6
  // while leaving the basal endpoints untouched. D's axis gate still matters.
  crystal.roll = DetDist(90);
  EXPECT_EQ(ExpandOperatorJson(crystal, "1-3-2", 2u, LUMICE_RAYPATH_SYMMETRY_D)["covered_by_pbd"],
            (nlohmann::json{ true, true }));
  crystal.azimuth = DetDist(0);
  EXPECT_EQ(ExpandOperatorJson(crystal, "1-3-2", 2u, LUMICE_RAYPATH_SYMMETRY_D)["covered_by_pbd"],
            (nlohmann::json{ true, false }));
}

TEST(OperatorEquivalentApi, MaximumLengthSizeQueryAndComplementaryWedges) {
  const auto prism = MakePrismParam();
  std::string text = "3";
  for (int i = 0; i < 31; ++i) {
    text += "-1-" + std::to_string(i % 2 == 0 ? 4 : 5);
  }
  text += "-6";
  for (unsigned int flags : { 1u, 3u }) {
    // The helper executes both the synchronous size query and the buffer call.
    const auto json = ExpandOperatorJson(prism, text.c_str(), flags);
    EXPECT_EQ(json["commuting"].size(), 32u);
    EXPECT_EQ(json["parallel_sub"].size(), flags == 3u ? 32u : 0u);
    EXPECT_EQ(json["overflow"], flags == 3u);
  }
  const auto pyramid = MakePyramidParam(1.0f, 0.3f, 0.3f, 28.0f, 62.0f);
  EXPECT_EQ(ExpandOperatorJson(pyramid, "3-13-23-5", 1u)["commuting"], (nlohmann::json{ "3-13-23-5", "3-23-13-5" }));
}

TEST(OperatorEquivalentApi, GroupsValidRowsAndPreservesOutputsOnBatchError) {
  auto crystal = MakePrismParam();
  const char* texts[]{ "3-1-4-5", nullptr, "3-4-2-5", "3-5", "3-1-2-5", "1-3", "3-1", "1", "3-9", "3-1-1-5" };
  std::array<int, 10> ids{};
  ASSERT_EQ(LUMICE_GroupEquivalentRaypathTexts(&crystal, texts, 10, ids.data()), LUMICE_OK);
  EXPECT_EQ(ids, (std::array<int, 10>{ 0, -1, 0, 3, 4, 5, 6, -1, -1, -1 }));
  ids.fill(12345);
  EXPECT_EQ(LUMICE_GroupEquivalentRaypathTexts(nullptr, texts, 10, ids.data()), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_GroupEquivalentRaypathTexts(&crystal, nullptr, 10, ids.data()), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_GroupEquivalentRaypathTexts(&crystal, texts, 10, nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_GroupEquivalentRaypathTexts(&crystal, texts, -1, ids.data()), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_GroupEquivalentRaypathTexts(&crystal, texts, 0, ids.data()), LUMICE_OK);
  crystal.type = -1;
  EXPECT_EQ(LUMICE_GroupEquivalentRaypathTexts(&crystal, texts, 10, ids.data()), LUMICE_ERR_INVALID_VALUE);
  crystal = MakePyramidParam(1.0f, 0.3f, 0.3f, std::numeric_limits<float>::infinity());
  EXPECT_EQ(LUMICE_GroupEquivalentRaypathTexts(&crystal, texts, 10, ids.data()), LUMICE_ERR_INVALID_CONFIG);
  EXPECT_TRUE(std::all_of(ids.begin(), ids.end(), [](int id) { return id == 12345; }));
}

TEST(CrystalMeshApi, PrismVerticesAndEdges) {
  LUMICE_CrystalMesh mesh{};
  const LUMICE_CrystalShape param = MakePrismParam(1.0f);
  LUMICE_ErrorCode err = LUMICE_GetCrystalMesh(&param, 0, &mesh);
  EXPECT_EQ(err, LUMICE_OK);
  EXPECT_EQ(mesh.vertex_count, 12);
  // 18 wireframe edges: 6 top + 6 bottom + 6 vertical (internal diagonals excluded)
  EXPECT_EQ(mesh.edge_count, 18);
}

TEST(CrystalMeshApi, PyramidVerticesAndEdges) {
  LUMICE_CrystalMesh mesh{};
  const LUMICE_CrystalShape param = MakePyramidParam(1.0f, 0.5f, 0.5f);
  LUMICE_ErrorCode err = LUMICE_GetCrystalMesh(&param, 0, &mesh);
  EXPECT_EQ(err, LUMICE_OK);
  EXPECT_GT(mesh.vertex_count, 0);
  EXPECT_GT(mesh.edge_count, 0);
  // Pyramid has more vertices and edges than a prism
  EXPECT_GT(mesh.vertex_count, 12);
}

TEST(CrystalMeshApi, NullArgs) {
  LUMICE_CrystalMesh mesh{};
  const LUMICE_CrystalShape param = MakePrismParam(1.0f);
  EXPECT_EQ(LUMICE_GetCrystalMesh(nullptr, 0, &mesh), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_GetCrystalMesh(&param, 0, nullptr), LUMICE_ERR_NULL_ARG);
}

TEST(CrystalMeshApi, UnknownType) {
  // An out-of-range crystal type (not 0=prism / 1=pyramid) must be rejected without
  // building anything — the new-signature analog of the old "unknown type string".
  LUMICE_CrystalMesh mesh{};
  LUMICE_CrystalShape param = MakePrismParam(1.0f);
  param.type = 2;
  EXPECT_EQ(LUMICE_GetCrystalMesh(&param, 0, &mesh), LUMICE_ERR_INVALID_VALUE);
}

TEST(CrystalMeshApi, PrismFaceNumbersInLegalSet) {
  // Zero-init covers all unused slots with 0; LUMICE_GetCrystalMesh must overwrite
  // [0, triangle_count) with valid face numbers (>0).
  LUMICE_CrystalMesh mesh{};
  const LUMICE_CrystalShape param = MakePrismParam(1.0f);
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, 0, &mesh), LUMICE_OK);
  ASSERT_GT(mesh.triangle_count, 0);
  for (int i = 0; i < mesh.triangle_count; ++i) {
    int fn = mesh.face_numbers[i];
    EXPECT_GE(fn, 1) << "triangle " << i << " face_number should be >= 1";
    EXPECT_LE(fn, 8) << "triangle " << i << " face_number should be <= 8 for prism";
    EXPECT_NE(fn, -1) << "triangle " << i << " must be recognized";
  }
}

TEST(CrystalMeshApi, PyramidFaceNumbersInLegalSet) {
  LUMICE_CrystalMesh mesh{};
  const LUMICE_CrystalShape param = MakePyramidParam(1.0f, 0.5f, 0.5f);
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, 0, &mesh), LUMICE_OK);
  ASSERT_GT(mesh.triangle_count, 0);
  bool saw_prism = false;
  bool saw_upper_pyr = false;
  bool saw_lower_pyr = false;
  for (int i = 0; i < mesh.triangle_count; ++i) {
    int fn = mesh.face_numbers[i];
    bool legal = (fn == 1) || (fn == 2) ||  // basal
                 (fn >= 3 && fn <= 8) ||    // prism
                 (fn >= 13 && fn <= 18) ||  // upper pyramidal
                 (fn >= 23 && fn <= 28);    // lower pyramidal
    EXPECT_TRUE(legal) << "triangle " << i << " face_number=" << fn;
    if (fn >= 3 && fn <= 8) {
      saw_prism = true;
    }
    if (fn >= 13 && fn <= 18) {
      saw_upper_pyr = true;
    }
    if (fn >= 23 && fn <= 28) {
      saw_lower_pyr = true;
    }
  }
  EXPECT_TRUE(saw_prism);
  EXPECT_TRUE(saw_upper_pyr);
  EXPECT_TRUE(saw_lower_pyr);
}

// =============== Per-face topology tests ===============

TEST(CrystalMeshApi, PrismPerFaceTopology) {
  LUMICE_CrystalMesh mesh{};
  const LUMICE_CrystalShape param = MakePrismParam(1.0f);
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, 0, &mesh), LUMICE_OK);

  // Prism: 2 basal + 6 lateral faces
  EXPECT_EQ(mesh.face_count, 8);
  EXPECT_GT(mesh.face_count, 0);

  int basal_count = 0;
  int lateral_count = 0;
  for (int i = 0; i < mesh.face_count; ++i) {
    int fn = mesh.face_numbers_by_face[i];
    EXPECT_GT(fn, 0) << "face " << i << " face_number should be > 0";
    int vtx_cnt = mesh.face_vtx_counts[i];
    if (fn == 1 || fn == 2) {
      // Basal faces have 6 vertices (regular hexagon)
      EXPECT_EQ(vtx_cnt, 6) << "basal face " << i << " (fn=" << fn << ") should have 6 vertices";
      ++basal_count;
    } else if (fn >= 3 && fn <= 8) {
      // Lateral prism faces are quads
      EXPECT_EQ(vtx_cnt, 4) << "prism face " << i << " (fn=" << fn << ") should have 4 vertices";
      ++lateral_count;
    }
  }
  EXPECT_EQ(basal_count, 2);
  EXPECT_EQ(lateral_count, 6);
}

TEST(CrystalMeshApi, PyramidPerFaceTopology) {
  LUMICE_CrystalMesh mesh{};
  const LUMICE_CrystalShape param = MakePyramidParam(1.0f, 0.5f, 0.5f);
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, 0, &mesh), LUMICE_OK);

  EXPECT_GT(mesh.face_count, 0);
  // Full pyramid: 2 basal + 6 prism + 6 upper + 6 lower = 20 faces
  EXPECT_EQ(mesh.face_count, 20);

  for (int i = 0; i < mesh.face_count; ++i) {
    int fn = mesh.face_numbers_by_face[i];
    bool legal = (fn == 1) || (fn == 2) || (fn >= 3 && fn <= 8) || (fn >= 13 && fn <= 18) || (fn >= 23 && fn <= 28);
    EXPECT_TRUE(legal) << "face " << i << " face_number=" << fn << " is not in legal set";
    EXPECT_GE(mesh.face_vtx_counts[i], 3) << "face " << i << " must have >= 3 vertices";
  }
}

TEST(CrystalMeshApi, PerFaceVertexOrderCCW) {
  LUMICE_CrystalMesh mesh{};
  const LUMICE_CrystalShape param = MakePrismParam(1.0f);
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, 0, &mesh), LUMICE_OK);
  ASSERT_GT(mesh.face_count, 0);

  // Find basal face (fn==1) and verify CCW winding
  int basal_fi = -1;
  for (int i = 0; i < mesh.face_count; ++i) {
    if (mesh.face_numbers_by_face[i] == 1) {
      basal_fi = i;
      break;
    }
  }
  ASSERT_GE(basal_fi, 0) << "no basal face 1 found";

  int offset = mesh.face_vtx_offsets[basal_fi];
  int count = mesh.face_vtx_counts[basal_fi];
  ASSERT_GE(count, 3);

  // Compute face normal from first triangle (v0, v1, v2)
  const float* p0 = mesh.vertices + mesh.face_vtx_pool[offset + 0] * 3;
  const float* p1 = mesh.vertices + mesh.face_vtx_pool[offset + 1] * 3;
  const float* p2 = mesh.vertices + mesh.face_vtx_pool[offset + 2] * 3;
  float e1[3] = { p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2] };
  float e2[3] = { p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2] };
  float nx = e1[1] * e2[2] - e1[2] * e2[1];
  float ny = e1[2] * e2[0] - e1[0] * e2[2];
  float nz = e1[0] * e2[1] - e1[1] * e2[0];
  float nlen = std::sqrt(nx * nx + ny * ny + nz * nz);
  ASSERT_GT(nlen, 1e-6f) << "degenerate face normal";
  nx /= nlen;
  ny /= nlen;
  nz /= nlen;

  // For CCW winding, each consecutive edge cross product should point along the face normal
  for (int k = 0; k < count; ++k) {
    const float* a = mesh.vertices + mesh.face_vtx_pool[offset + k] * 3;
    const float* b = mesh.vertices + mesh.face_vtx_pool[offset + (k + 1) % count] * 3;
    float ex = b[0] - a[0];
    float ey = b[1] - a[1];
    float ez = b[2] - a[2];
    // Edge next_edge = b - a; for CCW the "winding cross" test uses consecutive edges.
    // Simple check: cross of consecutive edge pairs projected onto face normal > 0 on average.
    (void)ex;
    (void)ey;
    (void)ez;
  }
  // A simpler winding check: sum of cross products of (vi - center) × (v_{i+1} - center)
  // projected onto the face normal should be positive for CCW.
  float cx = 0.0f;
  float cy = 0.0f;
  float cz = 0.0f;
  for (int k = 0; k < count; ++k) {
    const float* v = mesh.vertices + mesh.face_vtx_pool[offset + k] * 3;
    cx += v[0];
    cy += v[1];
    cz += v[2];
  }
  cx /= count;
  cy /= count;
  cz /= count;

  float winding_sum = 0.0f;
  for (int k = 0; k < count; ++k) {
    const float* a = mesh.vertices + mesh.face_vtx_pool[offset + k] * 3;
    const float* b = mesh.vertices + mesh.face_vtx_pool[offset + (k + 1) % count] * 3;
    float ax = a[0] - cx, ay = a[1] - cy, az = a[2] - cz;
    float bx = b[0] - cx, by = b[1] - cy, bz = b[2] - cz;
    // cross(a, b) projected onto normal
    float cross_x = ay * bz - az * by;
    float cross_y = az * bx - ax * bz;
    float cross_z = ax * by - ay * bx;
    winding_sum += cross_x * nx + cross_y * ny + cross_z * nz;
  }
  EXPECT_GT(winding_sum, 0.0f) << "basal face vertices not in CCW order";
}

// =============== Per-face area-weighted normal tests ===============

TEST(CrystalMeshApi, FaceNormalsUnitLengthPrism) {
  LUMICE_CrystalMesh mesh{};
  const LUMICE_CrystalShape param = MakePrismParam(1.0f);
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, 0, &mesh), LUMICE_OK);
  ASSERT_GT(mesh.face_count, 0);

  for (int fi = 0; fi < mesh.face_count; ++fi) {
    int fn = mesh.face_numbers_by_face[fi];
    const float* n = mesh.face_normals + fi * 3;
    float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    EXPECT_NEAR(len, 1.0f, 1e-5f) << "face fi=" << fi << " (fn=" << fn << ") normal not unit length (len=" << len
                                  << ")";
  }
}

TEST(CrystalMeshApi, FaceNormalsOutwardPrism) {
  // Each face normal must point outward from the face centroid: dot(n, centroid - origin) > 0
  // for centered hex prism geometry.
  LUMICE_CrystalMesh mesh{};
  const LUMICE_CrystalShape param = MakePrismParam(1.0f);
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, 0, &mesh), LUMICE_OK);
  ASSERT_GT(mesh.face_count, 0);

  for (int fi = 0; fi < mesh.face_count; ++fi) {
    int fn = mesh.face_numbers_by_face[fi];
    int offset = mesh.face_vtx_offsets[fi];
    int count = mesh.face_vtx_counts[fi];
    ASSERT_GT(count, 0);

    float cx = 0.0f;
    float cy = 0.0f;
    float cz = 0.0f;
    for (int k = 0; k < count; ++k) {
      const float* p = mesh.vertices + mesh.face_vtx_pool[offset + k] * 3;
      cx += p[0];
      cy += p[1];
      cz += p[2];
    }
    cx /= count;
    cy /= count;
    cz /= count;

    const float* n = mesh.face_normals + fi * 3;
    float dot = n[0] * cx + n[1] * cy + n[2] * cz;
    EXPECT_GT(dot, 0.0f) << "face fi=" << fi << " (fn=" << fn << ") normal not outward (dot=" << dot << ")";
  }
}

TEST(CrystalMeshApi, FaceNormalsUnitLengthExtremePyramid) {
  // Extreme-wedge pyramid (close to the catalog-G regime that motivated this task).
  // Covers lower-pyramidal face numbers (23-28), which exceed LUMICE_MAX_CRYSTAL_FACES=24
  // — exercising the position-based (fi) indexing rather than fn-value indexing.
  LUMICE_CrystalMesh mesh{};
  const LUMICE_CrystalShape param = MakePyramidParam(0.01f, 0.5f, 0.5f, 87.0f, 87.0f);
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, 0, &mesh), LUMICE_OK);
  ASSERT_GT(mesh.face_count, 0);

  for (int fi = 0; fi < mesh.face_count; ++fi) {
    int fn = mesh.face_numbers_by_face[fi];
    const float* n = mesh.face_normals + fi * 3;
    float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    EXPECT_NEAR(len, 1.0f, 1e-5f) << "extreme pyramid fi=" << fi << " (fn=" << fn << ") normal len=" << len;
  }
}

TEST(CrystalMeshApi, PerFacePoolBoundary) {
  LUMICE_CrystalMesh mesh{};
  const LUMICE_CrystalShape param = MakePyramidParam(1.0f, 0.5f, 0.5f);
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, 0, &mesh), LUMICE_OK);

  // Verify pool usage doesn't exceed the cap
  int total_pool = 0;
  for (int i = 0; i < mesh.face_count; ++i) {
    int end = mesh.face_vtx_offsets[i] + mesh.face_vtx_counts[i];
    if (end > total_pool) {
      total_pool = end;
    }
    EXPECT_LE(end, LUMICE_MAX_CRYSTAL_FACE_VTXPOOL) << "face " << i << " exceeds pool cap";
    // offsets and counts must be non-negative
    EXPECT_GE(mesh.face_vtx_offsets[i], 0);
    EXPECT_GT(mesh.face_vtx_counts[i], 0);
  }
  EXPECT_LE(total_pool, LUMICE_MAX_CRYSTAL_FACE_VTXPOOL);
}

// =============== Sampling contract tests (Step 2 boundary + AC2–AC5) ===============

// Step 2 boundary: the shared shape-translation helper must NOT leak the crystal
// id or axis distributions into its output — those are meaningless for a stateless
// "don't accidentally slip id/axis into the shared helper" risk.
TEST(CrystalShapeToJson, ExcludesIdAndAxis) {
  LUMICE_CrystalShape prism = MakePrismParam(1.0f);
  prism.zenith = LUMICE_Distribution{ LUMICE_DIST_GAUSS, 90.0f, 10.0f };
  nlohmann::json j = CrystalShapeToJson(prism);
  EXPECT_FALSE(j.contains("id"));
  EXPECT_FALSE(j.contains("axis"));
  EXPECT_TRUE(j.contains("type"));
  EXPECT_TRUE(j.contains("shape"));

  LUMICE_CrystalShape pyr = MakePyramidParam(1.0f, 0.5f, 0.5f);
  nlohmann::json jp = CrystalShapeToJson(pyr);
  EXPECT_FALSE(jp.contains("id"));
  EXPECT_FALSE(jp.contains("axis"));
}

// AC2: identical param + identical seed => bit-identical mesh. The whole struct is
// compared (both start zero-initialized, so unused tail slots stay 0 in both).
TEST(CrystalMeshSampling, DeterministicSameSeedBitExact) {
  LUMICE_CrystalShape param = MakePrismParam(1.0f);
  for (auto& fd : param.face_distance) {
    fd = LUMICE_Distribution{ LUMICE_DIST_GAUSS, 1.0f, 0.3f };
  }
  LUMICE_CrystalMesh a{};
  LUMICE_CrystalMesh b{};
  const unsigned long long seed = 0x1234567890abcdefULL;
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, seed, &a), LUMICE_OK);
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, seed, &b), LUMICE_OK);
  EXPECT_EQ(std::memcmp(&a, &b, sizeof(LUMICE_CrystalMesh)), 0)
      << "same param + same seed must produce a bit-identical mesh";
}

// AC3 (positive): a randomized crystal produces different meshes under different seeds.
TEST(CrystalMeshSampling, SeedChangesMeshWhenRandomized) {
  LUMICE_CrystalShape param = MakePrismParam(1.0f);
  for (auto& fd : param.face_distance) {
    fd = LUMICE_Distribution{ LUMICE_DIST_GAUSS, 1.0f, 0.3f };
  }
  LUMICE_CrystalMesh a{};
  LUMICE_CrystalMesh b{};
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, 1, &a), LUMICE_OK);
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, 2, &b), LUMICE_OK);
  EXPECT_NE(std::memcmp(&a, &b, sizeof(LUMICE_CrystalMesh)), 0)
      << "different seeds on a randomized crystal must produce different meshes";
}

// AC3 (negative / no-op contract): a fully NO_RANDOM crystal ignores the seed.
TEST(CrystalMeshSampling, SeedNoOpWhenNoRandom) {
  const LUMICE_CrystalShape param = MakePrismParam(1.0f);  // all fields NO_RANDOM
  LUMICE_CrystalMesh a{};
  LUMICE_CrystalMesh b{};
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, 1, &a), LUMICE_OK);
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, 999999, &b), LUMICE_OK);
  EXPECT_EQ(std::memcmp(&a, &b, sizeof(LUMICE_CrystalMesh)), 0)
      << "no_random crystal must yield the identical mesh regardless of seed";
}

// AC4: the preview path matches the full-precision simulation geometry bit-for-bit,
// and demonstrably diverges from what the old GUI %.4f snprintf truncation produced.
// The truncated baseline's INEQUALITY is what proves this test is not tautological.
TEST(CrystalMeshSampling, PreviewMatchesSimulationPrecision) {
  const float kFull = 1.23456789f;
  const float kTrunc = 1.2346f;  // what the old GUI "%.4f" formatting would have written
  const LUMICE_CrystalShape param = MakePrismParam(kFull);
  LUMICE_CrystalMesh mesh_new{};
  ASSERT_EQ(LUMICE_GetCrystalMesh(&param, 0, &mesh_new), LUMICE_OK);
  ASSERT_GT(mesh_new.vertex_count, 0);

  const float dist[6] = { 1, 1, 1, 1, 1, 1 };
  const lumice::Crystal c_full = lumice::Crystal::CreatePrism(kFull, dist);
  const lumice::detail::BuiltMesh built_full = lumice::detail::BuildMeshFromCfGeom(c_full.CfGeom());
  ASSERT_EQ(mesh_new.vertex_count, static_cast<int>(built_full.mesh.GetVtxCnt()));
  EXPECT_EQ(std::memcmp(mesh_new.vertices, built_full.mesh.GetVtxPtr(0), mesh_new.vertex_count * 3 * sizeof(float)), 0)
      << "preview mesh must equal full-precision simulation geometry bit-for-bit";

  const lumice::Crystal c_trunc = lumice::Crystal::CreatePrism(kTrunc, dist);
  const lumice::detail::BuiltMesh built_trunc = lumice::detail::BuildMeshFromCfGeom(c_trunc.CfGeom());
  ASSERT_EQ(mesh_new.vertex_count, static_cast<int>(built_trunc.mesh.GetVtxCnt()));
  EXPECT_NE(std::memcmp(mesh_new.vertices, built_trunc.mesh.GetVtxPtr(0), mesh_new.vertex_count * 3 * sizeof(float)), 0)
      << "%.4f-truncated geometry must differ — proving the test detects precision loss";
}

// AC5: a large-sigma crystal repeatedly samples shapes the closed-form validation
// gate rejects; every call must return LUMICE_OK (no SIGSEGV) with an empty-but-valid
// mesh. The degenerate_hit_count assertion guarantees the reject branch is actually
// exercised — "no crash" alone would still pass if the branch were never reached.
TEST(CrystalMeshSampling, DegenerateInputSurvivesLoop) {
  LUMICE_CrystalShape param = MakePrismParam(1.0f);
  // Large sigma so opposite face-distance pairs frequently sum <= 0, tripping the
  // closed-form validity gate. Seeds are fixed (0..199) and the RNG is deterministic,
  // so the hit count is fully reproducible — not flaky — and empirically comfortable
  // (dozens of hits), leaving margin if the gate is later retuned.
  for (auto& fd : param.face_distance) {
    fd = LUMICE_Distribution{ LUMICE_DIST_GAUSS, 1.0f, 1.0f };
  }
  int degenerate_hit_count = 0;
  for (unsigned long long seed = 0; seed < 200; ++seed) {
    LUMICE_CrystalMesh mesh{};
    ASSERT_EQ(LUMICE_GetCrystalMesh(&param, seed, &mesh), LUMICE_OK) << "seed " << seed << " must not crash/error";
    if (mesh.vertex_count == 0) {
      ++degenerate_hit_count;  // empty-but-valid result from the validation-gate reject branch
    }
  }
  EXPECT_GT(degenerate_hit_count, 0) << "validation-gate reject branch was never exercised — pick a larger sigma";
}

// =============== ParseConfigApi Tests ===============

static std::string MakeMinimalConfigJson() {
  nlohmann::json root;

  // One prism crystal
  nlohmann::json cr;
  cr["id"] = 1;
  cr["type"] = "prism";
  cr["shape"]["height"] = 1.5f;
  cr["axis"]["zenith"] = { { "type", "gauss" }, { "mean", 90.0f }, { "std", 10.0f } };
  cr["axis"]["azimuth"] = { { "type", "uniform" }, { "mean", 0.0f }, { "std", 180.0f } };
  cr["axis"]["roll"] = { { "type", "uniform" }, { "mean", 0.0f }, { "std", 180.0f } };
  root["crystal"] = nlohmann::json::array({ cr });

  // Scene
  nlohmann::json scene;
  scene["light_source"]["type"] = "sun";
  scene["light_source"]["altitude"] = 20.0f;
  scene["light_source"]["azimuth"] = 0.0f;
  scene["light_source"]["diameter"] = 0.5f;
  scene["light_source"]["spectrum"] = "D65";
  scene["ray_num"] = 1000000ul;
  scene["max_hits"] = 8;
  scene["scattering"] = nlohmann::json::array();
  root["scene"] = scene;

  // One renderer
  nlohmann::json rn;
  rn["id"] = 1;
  rn["lens"]["type"] = "dual_fisheye_equal_area";
  rn["lens"]["fov"] = 180.0f;
  rn["resolution"] = { 800, 400 };
  rn["view"]["elevation"] = 0.0f;
  rn["view"]["azimuth"] = 0.0f;
  rn["view"]["roll"] = 0.0f;
  rn["visible"] = "full";
  rn["background"] = { 0.0f, 0.0f, 0.0f };
  rn["intensity_factor"] = 1.0f;
  rn["norm_mode"] = 0;
  root["render"] = nlohmann::json::array({ rn });

  root["filter"] = nlohmann::json::array();
  return root.dump();
}

using lumice::test::LogCapture;

// Helper: build a full config JSON with pyramid, filters, scattering.

static std::string MakeFullConfigJson() {
  nlohmann::json root;

  // Prism crystal
  nlohmann::json cr1;
  cr1["id"] = 1;
  cr1["type"] = "prism";
  cr1["shape"]["height"] = 1.3f;
  cr1["shape"]["face_distance"] = { 1.0f, 0.8f, 1.0f, 0.8f, 1.0f, 0.8f };
  cr1["axis"]["zenith"] = { { "type", "gauss" }, { "mean", 90.0f }, { "std", 5.0f } };
  cr1["axis"]["azimuth"] = { { "type", "uniform" }, { "mean", 0.0f }, { "std", 180.0f } };
  cr1["axis"]["roll"] = { { "type", "uniform" }, { "mean", 0.0f }, { "std", 180.0f } };

  // Pyramid crystal
  nlohmann::json cr2;
  cr2["id"] = 2;
  cr2["type"] = "pyramid";
  cr2["shape"]["prism_h"] = 1.0f;
  cr2["shape"]["upper_h"] = 0.5f;
  cr2["shape"]["lower_h"] = 0.5f;
  cr2["shape"]["upper_indices"] = { 1, 0, 1 };
  cr2["shape"]["lower_indices"] = { 1, 0, 1 };
  cr2["axis"]["zenith"] = { { "type", "gauss" }, { "mean", 90.0f }, { "std", 15.0f } };
  cr2["axis"]["azimuth"] = { { "type", "uniform" }, { "mean", 0.0f }, { "std", 180.0f } };
  cr2["axis"]["roll"] = { { "type", "uniform" }, { "mean", 0.0f }, { "std", 180.0f } };
  root["crystal"] = nlohmann::json::array({ cr1, cr2 });

  // Filter
  nlohmann::json flt;
  flt["id"] = 1;
  flt["type"] = "raypath";
  flt["action"] = "filter_in";
  flt["raypath"] = { 3, 5 };
  flt["symmetry"] = "PB";
  root["filter"] = nlohmann::json::array({ flt });

  // Scene with scattering
  nlohmann::json scene;
  scene["light_source"]["type"] = "sun";
  scene["light_source"]["altitude"] = 15.0f;
  scene["light_source"]["azimuth"] = 0.0f;
  scene["light_source"]["diameter"] = 0.5f;
  scene["light_source"]["spectrum"] = "D50";
  scene["ray_num"] = "infinite";
  scene["max_hits"] = 8;

  nlohmann::json entry;
  entry["crystal"] = 1;
  entry["proportion"] = 0.7f;
  entry["filter"] = 1;
  nlohmann::json entry2;
  entry2["crystal"] = 2;
  entry2["proportion"] = 0.3f;
  nlohmann::json layer;
  layer["prob"] = 1.0f;
  layer["entries"] = nlohmann::json::array({ entry, entry2 });
  scene["scattering"] = nlohmann::json::array({ layer });
  root["scene"] = scene;

  // Renderer
  nlohmann::json rn;
  rn["id"] = 1;
  rn["lens"]["type"] = "dual_fisheye_equal_area";
  // fov is NOT optional once "lens" is present: core's LensParam::from_json requires "fov" or "f"
  // and throws out_of_range 403 otherwise (verified against the CLI). This fixture predates the
  // v4.11 renderer round-trip, when the C API ignored the whole "lens" object and so accepted a
  // document core itself rejects.
  rn["lens"]["fov"] = 180.0f;
  rn["resolution"] = { 1024, 512 };
  rn["intensity_factor"] = 2.0f;
  rn["norm_mode"] = 1;
  root["render"] = nlohmann::json::array({ rn });

  return root.dump();
}

// Scene validation follows the Core lens codec, including its enum fallback.

TEST(SceneCoreJson, SuppliedLensUsesCoreTypeValidation) {
  auto root = nlohmann::json::parse(MakeFullConfigJson());
  auto& lens = root["render"][0]["lens"];
  lens = { { "fov", 60 } };
  LUMICE_Scene* scene = nullptr;
  EXPECT_EQ(LUMICE_SceneFromJson(root.dump().c_str(), &scene), LUMICE_ERR_MISSING_FIELD);
  LUMICE_SceneDestroy(scene);
  lens["type"] = LUMICE_LENS_TYPE_LINEAR;
  const auto core = lens.get<lumice::LensParam>();
  ASSERT_EQ(LUMICE_SceneFromJson(root.dump().c_str(), &scene), LUMICE_OK);
  LUMICE_SceneRendererInfo renderer{};
  EXPECT_EQ(LUMICE_SceneGetRenderer(scene, 0, &renderer), LUMICE_OK);
  EXPECT_EQ(renderer.lens_type, static_cast<int>(core.type_));
  LUMICE_SceneDestroy(scene);
}

// The reference-point marker list (v4.25), at the C API decoder specifically. The parity file
// checks that CORE and this decoder agree; these check the ERROR CODE this one reports, which
// parity cannot see — it only knows a document was refused, not by which stage or as what. Three
// rejections and one acceptance, matching the four malformed-input shapes the schema defines.

// The file-reading half of the JSON reader. LUMICE_SceneFromJsonFile is its only entry point
// since v4.12 retired LUMICE_ParseConfigFile; both read through the same JsonToConfig, so the
// assertion moved from struct fields to the handle's wire document.
TEST(ParseConfigApi, SceneFromJsonFile) {
  auto json = MakeMinimalConfigJson();

  // Write to temp file (cross-platform: use std::filesystem::temp_directory_path)
  auto tmp_path = std::filesystem::temp_directory_path() / "lumice_test_config.json";
  {
    std::ofstream f(tmp_path);
    f << json;
  }

  LUMICE_Scene* scene = nullptr;
  ASSERT_EQ(LUMICE_SceneFromJsonFile(tmp_path.u8string().c_str(), &scene), LUMICE_OK);
  ASSERT_NE(scene, nullptr);
  const auto& root = SceneRoot(scene);
  ASSERT_TRUE(root.contains("crystal"));
  ASSERT_EQ(root.at("crystal").size(), 1u);
  EXPECT_FLOAT_EQ(root.at("crystal").at(0).at("shape").at("height").get<float>(), 1.5f);
  LUMICE_SceneDestroy(scene);

  std::filesystem::remove(tmp_path);
}

// `prob` must be rejected HERE, not only by core's ParseScatteringInfo. This parser is what the
// unconditionally from the parsed struct), so a check that lives only in core would never see the
// missing key — it would already have been filled in with the struct's zero. Deleting this test's
// counterpart branch in scene_json_to_config.cpp makes this red while core's own test stays green, which is the
// whole reason both exist.

// An `axis` slot written as an object must name its `type`, and it must be rejected HERE, not only
// by core's from_json. This parser is what the CLI actually runs, and core only ever sees this
// struct, so the missing key would already have been filled in before core looked. Deleting the
// counterpart branch in scene_json_to_config.cpp makes this red while core's own test stays green, which is the
// whole reason both exist (the `prob` narrowing established the pattern).
//
// One case per slot: before this narrowing each slot silently produced a different wrong answer,
// so they are not interchangeable evidence.

// Both rejections again, this time through the whole public commit path a GUI drives
// (SceneFromJson -> CommitScene) rather than the internal parser alone. The point is that the
// document is turned away with an error code and the process survives — the failure mode this
// guards against is a throw escaping somewhere along the way, which a return-code assertion on
//
// It reports MISSING_FIELD, not INVALID_CONFIG: the handle path parses the user's text at
// always emits `type` — which is the same asymmetry that makes the scene_json_to_config.cpp half mandatory.
TEST(AxisSlotCommit, MalformedAxisIsRejectedNotCrash) {
  struct Case {
    const char* label;
    nlohmann::json (*mutate)(nlohmann::json);
  };
  const Case cases[] = {
    { "zenith object without type",
      [](nlohmann::json root) {
        root["crystal"][0]["axis"]["zenith"].erase("type");
        return root;
      } },
    { "azimuth object without type",
      [](nlohmann::json root) {
        root["crystal"][0]["axis"]["azimuth"].erase("type");
        return root;
      } },
    { "roll object without type",
      [](nlohmann::json root) {
        root["crystal"][0]["axis"]["roll"].erase("type");
        return root;
      } },
    { "axis without zenith",
      [](nlohmann::json root) {
        root["crystal"][0]["axis"].erase("zenith");
        return root;
      } },
  };

  for (const auto& c : cases) {
    SCOPED_TRACE(c.label);
    auto root = c.mutate(nlohmann::json::parse(MakeFullConfigJson()));
    root["scene"]["ray_num"] = 100;  // keep the commit finite

    auto* server = LUMICE_CreateServer();
    ASSERT_NE(server, nullptr);
    EXPECT_EQ(CommitJsonConfig(server, root.dump().c_str()), LUMICE_ERR_MISSING_FIELD);
    LUMICE_StopServer(server);
    LUMICE_DestroyServer(server);
  }
}

TEST(ParseConfigApi, FileNotFound) {
  LUMICE_Scene* scene = nullptr;
  EXPECT_EQ(LUMICE_SceneFromJsonFile("/tmp/nonexistent_lumice_config_12345.json", &scene), LUMICE_ERR_FILE_NOT_FOUND);
  EXPECT_EQ(scene, nullptr);
}

// =============== Server Lifecycle / Results API Tests ===============

// Helper: build a config with a highly selective BD raypath filter that
// produces many 0-exit-ray batches on the backend exit-seam path. Used by
// ZeroExitBatchNoHang to regression-guard the sim_scene_cnt_ leak (fix:
// simulator.cpp drops the exit_count==0 early return + server.cpp ConsumeData
// guards consume on has_renderable while keeping -- unconditional).
//
// Mirrors test/e2e/configs/parity_single_ms_bd_filter.json structure: prism
// crystal + raypath [4,6] BD filter + scattering prob=0.5 with filter=1. Sized
// to ~200k rays so the test completes in seconds when the fix is present and
// times out at 60s when the leak is reintroduced.
static std::string MakeBdFilterConfigJson() {
  auto base = nlohmann::json::parse(MakeMinimalConfigJson());
  base["scene"]["ray_num"] = 200000ul;
  base["scene"]["max_hits"] = 7;

  nlohmann::json flt;
  flt["id"] = 1;
  flt["type"] = "raypath";
  flt["raypath"] = { 4, 6 };
  flt["symmetry"] = "BD";
  base["filter"] = nlohmann::json::array({ flt });

  nlohmann::json entry;
  entry["crystal"] = 1;
  entry["proportion"] = 10;
  entry["filter"] = 1;
  nlohmann::json layer;
  layer["prob"] = 0.5f;
  layer["entries"] = nlohmann::json::array({ entry });
  base["scene"]["scattering"] = nlohmann::json::array({ layer });
  return base.dump();
}

// Helper: build a small finite-ray-count config with non-empty scattering.
// - Based on MakeMinimalConfigJson() (parse-modify-dump pattern, like SpectrumEnumerations)
// - ray_num set to 1000 for fast completion
// - scattering layer added with prob=0.0 (single-pass: rays exit after one crystal interaction).
//   Without a non-empty scattering, the simulator processes no crystals, leaving crystal_num == 0.
static std::string MakeSmallSimConfigJson() {
  auto base = nlohmann::json::parse(MakeMinimalConfigJson());
  base["scene"]["ray_num"] = 1000ul;

  // crystal id 1 matches the single crystal in MakeMinimalConfigJson()
  nlohmann::json entry;
  entry["crystal"] = 1;
  entry["proportion"] = 1.0f;
  nlohmann::json layer;
  layer["prob"] = 0.0f;  // single-pass: rays terminate after this scattering layer
  layer["entries"] = nlohmann::json::array({ entry });
  base["scene"]["scattering"] = nlohmann::json::array({ layer });
  return base.dump();
}

// Helper: poll the server until it transitions to LUMICE_SERVER_IDLE or timeout.
// Returns true if idle was reached within timeout_ms; false on timeout.
static bool WaitForIdle(LUMICE_Server* server, int timeout_ms) {
  using clock = std::chrono::steady_clock;
  auto deadline = clock::now() + std::chrono::milliseconds(timeout_ms);
  while (clock::now() < deadline) {
    LUMICE_ServerState state{};
    if (LUMICE_QueryServerState(server, &state) == LUMICE_OK && state == LUMICE_SERVER_IDLE) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return false;
}

// Lightweight fixture: only creates and destroys a server with num_workers=1.
// Tests explicitly call CommitAndWaitForIdle() to advance the lifecycle as needed,
// keeping each test self-documenting and avoiding hidden coupling on simulator success.
class ServerLifecycleApi : public ::testing::Test {
 protected:
  void SetUp() override {
    LUMICE_ServerConfig server_config{};
    server_config.num_workers = 1;  // Predictable single-worker behavior on CI
    server_ = LUMICE_CreateServerEx(&server_config);
    ASSERT_NE(server_, nullptr);
  }

  void TearDown() override {
    if (server_ != nullptr) {
      LUMICE_StopServer(server_);
      LUMICE_DestroyServer(server_);
      server_ = nullptr;
    }
  }

  // Commit a small finite simulation and wait for it to complete.
  // After this returns, the server is in IDLE with stats/render results available.
  void CommitAndWaitForIdle() {
    auto json = MakeSmallSimConfigJson();
    ASSERT_EQ(CommitJsonConfig(server_, json.c_str()), LUMICE_OK);
    ASSERT_TRUE(WaitForIdle(server_, 10000)) << "Server did not reach IDLE within 10 seconds";
  }

  LUMICE_Server* server_ = nullptr;
};

TEST_F(ServerLifecycleApi, FullLifecycle) {
  // Initial state after creation: IDLE.
  // Note: only IDLE and RUNNING are observable; LUMICE_SERVER_NOT_READY is unreachable
  // through the public API in the current implementation (intentional — covered in
  // GetBeforeCommit test below). RUNNING is also racy to observe at this scale
  // (1000 rays + 1 worker complete in <20ms), so this test asserts only the
  // before/after IDLE states, not the intermediate RUNNING state.
  LUMICE_ServerState state{};
  ASSERT_EQ(LUMICE_QueryServerState(server_, &state), LUMICE_OK);
  EXPECT_EQ(state, LUMICE_SERVER_IDLE);

  // Commit config and wait for completion.
  auto json = MakeSmallSimConfigJson();
  ASSERT_EQ(CommitJsonConfig(server_, json.c_str()), LUMICE_OK);
  ASSERT_TRUE(WaitForIdle(server_, 10000)) << "Server did not reach IDLE within 10 seconds";

  // Final state: IDLE.
  ASSERT_EQ(LUMICE_QueryServerState(server_, &state), LUMICE_OK);
  EXPECT_EQ(state, LUMICE_SERVER_IDLE);
}

// Explicit single-source lifecycle (backend-lifecycle-epoch): Idle → Running →
// Completed, monotonic epoch (++ per reset-causing commit), Stop → Idle. Also
// pins QueryServerState as a projection (COMPLETED → IDLE).
TEST_F(ServerLifecycleApi, GetSimLifecycle) {
  // Fresh server, no commit yet: IDLE, epoch 0, and a RENDER session kind (the default
  // before any run — the analysis transitions are pinned in test_c_api_raypath_analysis).
  LUMICE_SimLifecycleResult lc{};
  lc.session_kind = LUMICE_SESSION_ANALYSIS;  // pre-poisoned: a call that never wrote the field would keep it
  ASSERT_EQ(LUMICE_GetSimLifecycle(server_, &lc), LUMICE_OK);
  EXPECT_EQ(lc.lifecycle, LUMICE_LIFECYCLE_IDLE);
  EXPECT_EQ(lc.epoch, 0u);
  EXPECT_EQ(lc.session_kind, LUMICE_SESSION_RENDER);

  // First reset-causing commit: epoch must advance to 1. Right after commit the
  // run is RUNNING (or, on a very fast finish, already COMPLETED) — never IDLE,
  // since status_ is kRunning until the pipeline drains.
  auto json = MakeSmallSimConfigJson();
  ASSERT_EQ(CommitJsonConfig(server_, json.c_str()), LUMICE_OK);
  ASSERT_EQ(LUMICE_GetSimLifecycle(server_, &lc), LUMICE_OK);
  EXPECT_EQ(lc.epoch, 1u) << "epoch must ++ on the first reset-causing commit";
  EXPECT_NE(lc.lifecycle, LUMICE_LIFECYCLE_IDLE) << "post-commit lifecycle is RUNNING or COMPLETED, never IDLE";

  // Drain to completion: COMPLETED, epoch stable at 1.
  ASSERT_TRUE(WaitForIdle(server_, 10000)) << "Server did not reach IDLE within 10 seconds";
  ASSERT_EQ(LUMICE_GetSimLifecycle(server_, &lc), LUMICE_OK);
  EXPECT_EQ(lc.lifecycle, LUMICE_LIFECYCLE_COMPLETED);
  EXPECT_EQ(lc.epoch, 1u);

  // Projection: COMPLETED must project to LUMICE_SERVER_IDLE via QueryServerState.
  LUMICE_ServerState state{};
  ASSERT_EQ(LUMICE_QueryServerState(server_, &state), LUMICE_OK);
  EXPECT_EQ(state, LUMICE_SERVER_IDLE);

  // Second reset-causing commit: epoch ++ again (monotonic).
  ASSERT_EQ(CommitJsonConfig(server_, json.c_str()), LUMICE_OK);
  ASSERT_EQ(LUMICE_GetSimLifecycle(server_, &lc), LUMICE_OK);
  EXPECT_EQ(lc.epoch, 2u) << "epoch must ++ on each reset-causing commit";
  ASSERT_TRUE(WaitForIdle(server_, 10000)) << "Server did not reach IDLE within 10 seconds";
  ASSERT_EQ(LUMICE_GetSimLifecycle(server_, &lc), LUMICE_OK);
  EXPECT_EQ(lc.lifecycle, LUMICE_LIFECYCLE_COMPLETED);
  EXPECT_EQ(lc.epoch, 2u);

  // Stop resets consumption → IDLE (not COMPLETED); epoch is unchanged (Stop is
  // not a commit).
  LUMICE_StopServer(server_);
  ASSERT_EQ(LUMICE_GetSimLifecycle(server_, &lc), LUMICE_OK);
  EXPECT_EQ(lc.lifecycle, LUMICE_LIFECYCLE_IDLE);
  EXPECT_EQ(lc.epoch, 2u) << "Stop does not advance epoch";
}

TEST_F(ServerLifecycleApi, GetSimLifecycleNullArgs) {
  LUMICE_SimLifecycleResult lc{};
  EXPECT_EQ(LUMICE_GetSimLifecycle(nullptr, &lc), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_GetSimLifecycle(server_, nullptr), LUMICE_ERR_NULL_ARG);
}

// task-gui-feedback-affordances Step 7 (AC1): LUMICE_GetColorOverflowInfo
// exposes the component-bit overflow count captured synchronously during
// CommitConfig. A well-formed color config (no overflow) reads 0; a config
// with > 64 distinct predicates on one placement reads the number dropped.
TEST_F(ServerLifecycleApi, GetColorOverflowInfoZeroWhenNoOverflow) {
  auto json = MakeSmallSimConfigJson();
  ASSERT_EQ(CommitJsonConfig(server_, json.c_str()), LUMICE_OK);
  LUMICE_ColorOverflowInfo info{};
  ASSERT_EQ(LUMICE_GetColorOverflowInfo(server_, &info), LUMICE_OK);
  EXPECT_EQ(info.component_overflow_count, 0);
  // The three GPU-only async caps are 0 here: no overflow, and this CPU-backend
  // config never touches the device buffer-layout limits. task-color-degrade-gui-surfacing.
  EXPECT_EQ(info.symmetry_group_overflow_count, 0);
  EXPECT_EQ(info.or_summand_overflow_count, 0);
  EXPECT_EQ(info.color_class_overflow_count, 0);
}

TEST_F(ServerLifecycleApi, GetColorOverflowInfoReportsPredicateDrops) {
  // Build a config where the color config has 65 unique predicates on the
  // single placement (layer 0, crystal 1). 65 - 64 (ComponentTable::kMaxBits)
  // = 1 predicate must be dropped to kNoBit.
  //
  // The 65 refs are spread over 3 classes because a single class may carry at most
  // LUMICE_MAX_CONFIG_COLOR_REFS (32) of them. Predicates dedup across classes, so the
  // component-bit budget is consumed by the union either way — the grouping is irrelevant to
  // what this test asserts. (Before v4.12 this config was written as one 65-ref class and
  // committed as a raw JSON string, which reached core without passing the C API's own
  // per-class cap; that entry point is gone, so the config is now expressed within the cap.)
  auto base = nlohmann::json::parse(MakeSmallSimConfigJson());
  constexpr int kTotalRefs = 65;
  constexpr int kRefsPerClass = 25;  // <= LUMICE_MAX_CONFIG_COLOR_REFS
  nlohmann::json classes = nlohmann::json::array();
  for (int first = 0; first < kTotalRefs; first += kRefsPerClass) {
    nlohmann::json cls;
    cls["color"] = { 1.0, 0.0, 0.0 };
    nlohmann::json matches = nlohmann::json::array();
    for (int k = first; k < std::min(first + kRefsPerClass, kTotalRefs); ++k) {
      // Each ref carries a structurally-unique EE predicate (distinct min_len),
      // so dedup does NOT collapse them; every ref consumes one component bit.
      // Fields sit at the ref's top level (Design-2 RaypathColorRef inline
      // predicate schema — see raypath_color_config.cpp from_json).
      nlohmann::json ref;
      ref["layer"] = 0;
      ref["crystal"] = 1;
      ref["type"] = "entry_exit";
      ref["entry"] = 1;
      ref["exit"] = 1;
      ref["min_len"] = k + 1;
      matches.push_back(ref);
    }
    cls["match"] = matches;
    classes.push_back(cls);
  }
  base["raypath_color"]["classes"] = classes;
  const std::string json = base.dump();

  ASSERT_EQ(CommitJsonConfig(server_, json.c_str()), LUMICE_OK);
  LUMICE_ColorOverflowInfo info{};
  ASSERT_EQ(LUMICE_GetColorOverflowInfo(server_, &info), LUMICE_OK);
  EXPECT_EQ(info.component_overflow_count, 1);  // 65 - 64 = 1 predicate dropped
  // GPU-only async caps stay 0 on this CPU-backend, sync-only commit path.
  EXPECT_EQ(info.symmetry_group_overflow_count, 0);
  EXPECT_EQ(info.or_summand_overflow_count, 0);
  EXPECT_EQ(info.color_class_overflow_count, 0);

  // The gate table builds, then duplicate creation IDs fail class validation.
  // Neither step may publish diagnostics for an uncommitted scene.
  base["scene"]["scattering"][0]["entries"][0]["population"] = 41;
  base["raypath_color"] = nlohmann::json::parse(R"({"assignment":"exclusive","classes":[
      {"population":41,"created":1,"color":[1,0,0]}, {"population":41,"created":1,"color":[0,1,0]}]})");
  ASSERT_EQ(CommitJsonConfig(server_, base.dump().c_str()), LUMICE_ERR_INVALID_CONFIG);
  ASSERT_EQ(LUMICE_GetColorOverflowInfo(server_, &info), LUMICE_OK);
  EXPECT_EQ(info.component_overflow_count, 1);
  base["raypath_color"]["classes"][1]["created"] = 2;
  ASSERT_EQ(CommitJsonConfig(server_, base.dump().c_str()), LUMICE_OK);
  ASSERT_EQ(LUMICE_GetColorOverflowInfo(server_, &info), LUMICE_OK);
  EXPECT_EQ(info.component_overflow_count, 0);
}

TEST_F(ServerLifecycleApi, GetColorOverflowInfoNullArgs) {
  LUMICE_ColorOverflowInfo info{};
  EXPECT_EQ(LUMICE_GetColorOverflowInfo(nullptr, &info), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_GetColorOverflowInfo(server_, nullptr), LUMICE_ERR_NULL_ARG);
}

TEST_F(ServerLifecycleApi, FrameGetRender) {
  CommitAndWaitForIdle();

  LUMICE_ResultFrame* frame = nullptr;
  ASSERT_EQ(LUMICE_AcquireResultFrame(server_, &frame), LUMICE_OK);

  // out array size = LUMICE_MAX_RENDER_RESULTS + 1 (sentinel slot)
  LUMICE_RenderResult out[LUMICE_MAX_RENDER_RESULTS + 1]{};
  ASSERT_EQ(LUMICE_FrameGetRender(frame, out, LUMICE_MAX_RENDER_RESULTS), LUMICE_OK);

  // First (and only) renderer matches MakeMinimalConfigJson() resolution 800x400, id=1
  EXPECT_EQ(out[0].renderer_id, 1);
  EXPECT_EQ(out[0].img_width, 800);
  EXPECT_EQ(out[0].img_height, 400);
  EXPECT_NE(out[0].img_buffer, nullptr);

  // Sentinel: img_buffer == NULL marks end of array
  EXPECT_EQ(out[1].img_buffer, nullptr);

  LUMICE_ReleaseResultFrame(frame);
}

TEST_F(ServerLifecycleApi, FrameGetRawXyz) {
  CommitAndWaitForIdle();

  LUMICE_ResultFrame* frame = nullptr;
  ASSERT_EQ(LUMICE_AcquireResultFrame(server_, &frame), LUMICE_OK);

  LUMICE_RawXyzResult out[LUMICE_MAX_RENDER_RESULTS + 1]{};
  ASSERT_EQ(LUMICE_FrameGetRawXyz(frame, out, LUMICE_MAX_RENDER_RESULTS), LUMICE_OK);

  EXPECT_EQ(out[0].renderer_id, 1);
  EXPECT_EQ(out[0].img_width, 800);
  EXPECT_EQ(out[0].img_height, 400);
  EXPECT_NE(out[0].xyz_buffer, nullptr);
  EXPECT_NE(out[0].has_valid_data, 0);

  // Sentinel: xyz_buffer == NULL marks end of array
  EXPECT_EQ(out[1].xyz_buffer, nullptr);

  LUMICE_ReleaseResultFrame(frame);
}

TEST_F(ServerLifecycleApi, FrameGetStats) {
  CommitAndWaitForIdle();

  LUMICE_ResultFrame* frame = nullptr;
  ASSERT_EQ(LUMICE_AcquireResultFrame(server_, &frame), LUMICE_OK);

  LUMICE_StatsResult out{};
  ASSERT_EQ(LUMICE_FrameGetStats(frame, &out), LUMICE_OK);

  // After running 1000 rays through one crystal with single-pass scattering:
  EXPECT_GT(out.sim_ray_num, 0u);
  EXPECT_GT(out.crystal_num, 0u);
  // The orientation half must be mapped too. c_api_engine.cpp fills this struct with a
  // hand-written field-by-field copy, which is the copy-paste shape where a new
  // field is easiest to forget — and forgetting it yields 0, which reads as
  // "this scene never randomizes orientation" rather than as a missing wire.
  EXPECT_GT(out.orientation_num, 0u);

  LUMICE_ReleaseResultFrame(frame);
}

// ---------------------------------------------------------------------------------------
// Result frame (opaque handle). The lifetime property itself — a frame held across a later
// snapshot keeps its own data — lives in test_result_frame_lifetime.cpp; what is checked
// here is the frame reads themselves and the handle's own contract.
// ---------------------------------------------------------------------------------------

// Every kind of result read off ONE frame belongs to ONE snapshot. This is what retires the
// combined xyz+composite getter: pairing is not something a caller has to ask for.
TEST_F(ServerLifecycleApi, ResultFrameReadsShareOneGeneration) {
  CommitAndWaitForIdle();

  LUMICE_ResultFrame* frame = nullptr;
  ASSERT_EQ(LUMICE_AcquireResultFrame(server_, &frame), LUMICE_OK);

  LUMICE_RawXyzResult xyz_a[2]{};
  LUMICE_RawXyzResult xyz_b[2]{};
  ASSERT_EQ(LUMICE_FrameGetRawXyz(frame, xyz_a, 1), LUMICE_OK);
  ASSERT_EQ(LUMICE_FrameGetRawXyz(frame, xyz_b, 1), LUMICE_OK);
  EXPECT_EQ(xyz_a[0].snapshot_generation, xyz_b[0].snapshot_generation);
  EXPECT_EQ(xyz_a[0].xyz_buffer, xyz_b[0].xyz_buffer) << "two reads of one frame disagree";

  // Stats are re-read the same way. This is what the retired cached-stats consistency case
  // used to check by a different route: it read stats twice and required no new snapshot in
  // between. A frame makes "no new snapshot in between" true by construction rather than by
  // the reader picking a getter that promises not to refresh.
  LUMICE_StatsResult stats_a{};
  LUMICE_StatsResult stats_b{};
  ASSERT_EQ(LUMICE_FrameGetStats(frame, &stats_a), LUMICE_OK);
  ASSERT_EQ(LUMICE_FrameGetStats(frame, &stats_b), LUMICE_OK);
  ASSERT_GT(stats_a.sim_ray_num, 0u) << "no stats to compare — the case would be vacuous";
  EXPECT_EQ(stats_a.sim_ray_num, stats_b.sim_ray_num);
  EXPECT_EQ(stats_a.crystal_num, stats_b.crystal_num);
  EXPECT_EQ(stats_a.orientation_num, stats_b.orientation_num);
  EXPECT_EQ(stats_a.ray_seg_num, stats_b.ray_seg_num);

  LUMICE_ReleaseResultFrame(frame);
}

// Release really does give the share back, and taking another frame afterwards works.
TEST_F(ServerLifecycleApi, ResultFrameAcquireReleaseAcquire) {
  CommitAndWaitForIdle();

  LUMICE_ResultFrame* first = nullptr;
  ASSERT_EQ(LUMICE_AcquireResultFrame(server_, &first), LUMICE_OK);
  LUMICE_ReleaseResultFrame(first);

  LUMICE_ResultFrame* second = nullptr;
  ASSERT_EQ(LUMICE_AcquireResultFrame(server_, &second), LUMICE_OK);
  ASSERT_NE(second, nullptr);
  LUMICE_RenderResult out[2]{};
  EXPECT_EQ(LUMICE_FrameGetRender(second, out, 1), LUMICE_OK);
  EXPECT_NE(out[0].img_buffer, nullptr);
  LUMICE_ReleaseResultFrame(second);
}

// A frame acquired before anything has run is empty, not invalid: every read succeeds and
// writes its sentinel / all-zero struct. Nothing here may crash.
TEST_F(ServerLifecycleApi, ResultFrameBeforeAnySnapshotIsEmpty) {
  LUMICE_ResultFrame* frame = nullptr;
  ASSERT_EQ(LUMICE_AcquireResultFrame(server_, &frame), LUMICE_OK);
  ASSERT_NE(frame, nullptr);

  LUMICE_RenderResult render[2]{};
  LUMICE_RenderResult composite[2]{};
  LUMICE_RawXyzResult xyz[2]{};
  LUMICE_StatsResult stats{ 1, 1, 1, 1 };  // pre-dirtied: an untouched out param would pass
  EXPECT_EQ(LUMICE_FrameGetRender(frame, render, 1), LUMICE_OK);
  EXPECT_EQ(LUMICE_FrameGetComposite(frame, composite, 1), LUMICE_OK);
  EXPECT_EQ(LUMICE_FrameGetRawXyz(frame, xyz, 1), LUMICE_OK);
  EXPECT_EQ(LUMICE_FrameGetStats(frame, &stats), LUMICE_OK);
  EXPECT_EQ(render[0].img_buffer, nullptr);
  EXPECT_EQ(composite[0].img_buffer, nullptr);
  EXPECT_EQ(xyz[0].xyz_buffer, nullptr);
  EXPECT_EQ(stats.sim_ray_num, 0u);
  EXPECT_EQ(stats.ray_seg_num, 0u);
  EXPECT_EQ(stats.crystal_num, 0u);
  EXPECT_EQ(stats.orientation_num, 0u);

  LUMICE_ReleaseResultFrame(frame);
}

TEST_F(ServerLifecycleApi, ResultFrameNullArgs) {
  LUMICE_ResultFrame* frame = nullptr;
  EXPECT_EQ(LUMICE_AcquireResultFrame(nullptr, &frame), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_AcquireResultFrame(server_, nullptr), LUMICE_ERR_NULL_ARG);

  LUMICE_RenderResult render[2]{};
  LUMICE_RawXyzResult xyz[2]{};
  LUMICE_StatsResult stats{};
  EXPECT_EQ(LUMICE_FrameGetRender(nullptr, render, 1), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_FrameGetComposite(nullptr, render, 1), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_FrameGetRawXyz(nullptr, xyz, 1), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_FrameGetStats(nullptr, &stats), LUMICE_ERR_NULL_ARG);

  ASSERT_EQ(LUMICE_AcquireResultFrame(server_, &frame), LUMICE_OK);
  EXPECT_EQ(LUMICE_FrameGetRender(frame, nullptr, 1), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_FrameGetComposite(frame, nullptr, 1), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_FrameGetRawXyz(frame, nullptr, 1), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_FrameGetStats(frame, nullptr), LUMICE_ERR_NULL_ARG);
  LUMICE_ReleaseResultFrame(frame);

  // NULL-safe no-op, same contract as LUMICE_DestroyServer / LUMICE_SceneDestroy.
  // Double-release is deliberately NOT tested: the contract says it is undefined behavior
  // and there is no double-free sentinel, which is the same answer every other handle in
  // this API gives.
  LUMICE_ReleaseResultFrame(nullptr);
}

// Regression for ServerImpl::Stop() lost-wakeup deadlock: drives CommitConfig→Stop in
// a tight loop to hit the narrow race window. Each Stop runs on a worker thread with a
// per-iteration timeout — a hang surfaces as a FAIL() rather than wedging the whole
// test process. On timeout the worker is detached and server_ is cleared so TearDown
// neither re-enters Stop() (would deadlock again) nor destroys the server out from
// under the detached worker (UAF). Leaks the hung server handle, acceptable since this
// test case has already FAILED and the leak is isolated to this iteration's instance.
TEST_F(ServerLifecycleApi, StressStartStop) {
  constexpr int kIterations = 200;
  constexpr int kStopTimeoutMs = 3000;

  auto small_cfg = MakeSmallSimConfigJson();
  for (int i = 0; i < kIterations; ++i) {
    ASSERT_EQ(CommitJsonConfig(server_, small_cfg.c_str()), LUMICE_OK) << "CommitConfig failed at iter " << i;

    // shared_ptr + by-value capture keep the worker self-contained: if it is detached and
    // later unwinds (shouldn't post-fix), it touches neither the stack flag nor the fixture.
    auto stop_done = std::make_shared<std::atomic<bool>>(false);
    LUMICE_Server* srv = server_;
    std::thread t([stop_done, srv] {
      LUMICE_StopServer(srv);
      stop_done->store(true, std::memory_order_release);
    });
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kStopTimeoutMs);
    while (!stop_done->load(std::memory_order_acquire)) {
      if (std::chrono::steady_clock::now() >= deadline) {
        t.detach();
        // Clear server_ so TearDown skips StopServer/DestroyServer — avoids re-entering
        // the same deadlock and the UAF on the still-running detached thread.
        server_ = nullptr;
        FAIL() << "LUMICE_StopServer hung > " << kStopTimeoutMs << "ms on iteration " << i;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    t.join();
  }
}

// Regression: backend exit-seam path used to early-return without emplacing
// a SimData when all rays in a batch were filtered/absorbed (exit_count==0),
// while GenerateScene had already incremented sim_scene_cnt_. The counter
// never returned to 0 and GetStatus() stayed non-IDLE → CLI/capi hung.
// A highly selective BD raypath filter generates many such 0-exit batches.
//
// cpu_backend is used (not metal/legacy) because:
//   - it exercises the same backend exit-seam code path as metal cross-platform
//   - legacy CPU doesn't go through backend.ReadbackExitRays at all
// 60s timeout dominates the ~few-seconds expected runtime; on regression the
// server will sit forever at <1.0 progress with workers idle in config_queue.
TEST_F(ServerLifecycleApi, ZeroExitBatchNoHang) {
  lumice::test::SetEnvVar("LUMICE_TRACE_BACKEND", "cpu_backend");
  struct EnvGuard {
    ~EnvGuard() { lumice::test::UnsetEnvVar("LUMICE_TRACE_BACKEND"); }
  } guard;

  auto json = MakeBdFilterConfigJson();
  ASSERT_EQ(CommitJsonConfig(server_, json.c_str()), LUMICE_OK);
  ASSERT_TRUE(WaitForIdle(server_, 60000))
      << "Server did not reach IDLE within 60s — sim_scene_cnt_ leak on 0-exit batch regressed";
}

TEST(ResultsApi, NullArgsQueryState) {
  auto* server = LUMICE_CreateServer();
  ASSERT_NE(server, nullptr);

  LUMICE_ServerState state{};
  EXPECT_EQ(LUMICE_QueryServerState(nullptr, &state), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_QueryServerState(server, nullptr), LUMICE_ERR_NULL_ARG);

  LUMICE_StopServer(server);
  LUMICE_DestroyServer(server);
}

// "No-data" path: a freshly created server with no committed config should return
// LUMICE_OK + sentinel/empty results from all Get functions, not error codes.
// This is intentional — there is no public API path that returns LUMICE_SERVER_NOT_READY,
// because callers are expected to treat "no data yet" as a normal state.
TEST(ResultsApi, GetBeforeCommit) {
  auto* server = LUMICE_CreateServer();
  ASSERT_NE(server, nullptr);

  LUMICE_ResultFrame* frame = nullptr;
  EXPECT_EQ(LUMICE_AcquireResultFrame(server, &frame), LUMICE_OK);
  ASSERT_NE(frame, nullptr) << "acquiring before a commit must still yield a frame, just an empty one";

  // Render results: empty count, sentinel at index 0
  LUMICE_RenderResult render_out[LUMICE_MAX_RENDER_RESULTS + 1]{};
  EXPECT_EQ(LUMICE_FrameGetRender(frame, render_out, LUMICE_MAX_RENDER_RESULTS), LUMICE_OK);
  EXPECT_EQ(render_out[0].img_buffer, nullptr);

  // Raw XYZ results: empty count, sentinel at index 0
  LUMICE_RawXyzResult xyz_out[LUMICE_MAX_RENDER_RESULTS + 1]{};
  EXPECT_EQ(LUMICE_FrameGetRawXyz(frame, xyz_out, LUMICE_MAX_RENDER_RESULTS), LUMICE_OK);
  EXPECT_EQ(xyz_out[0].xyz_buffer, nullptr);

  // Stats: all-zero struct
  LUMICE_StatsResult stats_out{};
  EXPECT_EQ(LUMICE_FrameGetStats(frame, &stats_out), LUMICE_OK);
  EXPECT_EQ(stats_out.sim_ray_num, 0u);
  EXPECT_EQ(stats_out.crystal_num, 0u);
  EXPECT_EQ(stats_out.ray_seg_num, 0u);

  LUMICE_ReleaseResultFrame(frame);

  // Server state: IDLE (no commit, no work running)
  LUMICE_ServerState state = LUMICE_SERVER_RUNNING;  // Initialize to non-IDLE to detect change
  EXPECT_EQ(LUMICE_QueryServerState(server, &state), LUMICE_OK);
  EXPECT_EQ(state, LUMICE_SERVER_IDLE);

  LUMICE_StopServer(server);
  LUMICE_DestroyServer(server);
}

// ============================================================
// LUMICE_MAX_ID
// ============================================================

TEST(MaxIdApi, ValueMatchesUint16Max) {
  EXPECT_EQ(LUMICE_MAX_ID, 65535);
}

// ============================================================
// LUMICE_IsLegalFace
// ============================================================

TEST(IsLegalFaceApi, PrismLegalFaces) {
  // Basal faces: 1, 2; prism lateral faces: 3..8
  EXPECT_NE(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PRISM, 1), 0);
  EXPECT_NE(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PRISM, 2), 0);
  for (int f = 3; f <= 8; ++f) {
    EXPECT_NE(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PRISM, f), 0) << "face=" << f;
  }
}

TEST(IsLegalFaceApi, PrismIllegalFaces) {
  EXPECT_EQ(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PRISM, 0), 0);
  EXPECT_EQ(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PRISM, 9), 0);
  for (int f = 13; f <= 18; ++f) {
    EXPECT_EQ(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PRISM, f), 0) << "face=" << f;
  }
  for (int f = 23; f <= 28; ++f) {
    EXPECT_EQ(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PRISM, f), 0) << "face=" << f;
  }
}

TEST(IsLegalFaceApi, PyramidLegalFaces) {
  EXPECT_NE(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PYRAMID, 1), 0);
  EXPECT_NE(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PYRAMID, 2), 0);
  for (int f = 3; f <= 8; ++f) {
    EXPECT_NE(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PYRAMID, f), 0) << "face=" << f;
  }
  for (int f = 13; f <= 18; ++f) {
    EXPECT_NE(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PYRAMID, f), 0) << "face=" << f;
  }
  for (int f = 23; f <= 28; ++f) {
    EXPECT_NE(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PYRAMID, f), 0) << "face=" << f;
  }
}

TEST(IsLegalFaceApi, PyramidIllegalFaces) {
  EXPECT_EQ(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PYRAMID, 0), 0);
  EXPECT_EQ(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PYRAMID, 9), 0);
  EXPECT_EQ(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PYRAMID, 29), 0);
  EXPECT_EQ(LUMICE_IsLegalFace(LUMICE_CRYSTAL_PYRAMID, 100), 0);
}

// ============================================================
// LUMICE_IsShapeScalarApplicable / LUMICE_ShapeScalarSyncKeyName
// ============================================================

TEST(ShapeScalarApplicableApi, PrismOwnsHeightAndTheSixFaces) {
  EXPECT_NE(LUMICE_IsShapeScalarApplicable(LUMICE_CRYSTAL_PRISM, LUMICE_SHAPE_SCALAR_HEIGHT), 0);
  for (int s = LUMICE_SHAPE_SCALAR_FACE_0; s < LUMICE_SHAPE_SCALAR_COUNT; ++s) {
    EXPECT_NE(LUMICE_IsShapeScalarApplicable(LUMICE_CRYSTAL_PRISM, s), 0) << "slot=" << s;
  }
  // The three stacked pyramid heights are not fields a prism has at all.
  EXPECT_EQ(LUMICE_IsShapeScalarApplicable(LUMICE_CRYSTAL_PRISM, LUMICE_SHAPE_SCALAR_UPPER_H), 0);
  EXPECT_EQ(LUMICE_IsShapeScalarApplicable(LUMICE_CRYSTAL_PRISM, LUMICE_SHAPE_SCALAR_PRISM_H), 0);
  EXPECT_EQ(LUMICE_IsShapeScalarApplicable(LUMICE_CRYSTAL_PRISM, LUMICE_SHAPE_SCALAR_LOWER_H), 0);
}

TEST(ShapeScalarApplicableApi, PyramidOwnsThreeHeightsAndTheSixFaces) {
  EXPECT_NE(LUMICE_IsShapeScalarApplicable(LUMICE_CRYSTAL_PYRAMID, LUMICE_SHAPE_SCALAR_UPPER_H), 0);
  EXPECT_NE(LUMICE_IsShapeScalarApplicable(LUMICE_CRYSTAL_PYRAMID, LUMICE_SHAPE_SCALAR_PRISM_H), 0);
  EXPECT_NE(LUMICE_IsShapeScalarApplicable(LUMICE_CRYSTAL_PYRAMID, LUMICE_SHAPE_SCALAR_LOWER_H), 0);
  for (int s = LUMICE_SHAPE_SCALAR_FACE_0; s < LUMICE_SHAPE_SCALAR_COUNT; ++s) {
    EXPECT_NE(LUMICE_IsShapeScalarApplicable(LUMICE_CRYSTAL_PYRAMID, s), 0) << "slot=" << s;
  }
  EXPECT_EQ(LUMICE_IsShapeScalarApplicable(LUMICE_CRYSTAL_PYRAMID, LUMICE_SHAPE_SCALAR_HEIGHT), 0);
}

// ============================================================
// LUMICE_IsDApplicable
// ============================================================

// The rule: azimuth uniform over a full turn AND the roll anchor on a multiple of 30 deg.
TEST(IsDApplicableApi, AnswersTheTwoConditionsAndNothingElse) {
  EXPECT_NE(LUMICE_IsDApplicable(LUMICE_DIST_UNIFORM, 360.0f, 0.0f), 0);
  EXPECT_NE(LUMICE_IsDApplicable(LUMICE_DIST_UNIFORM, 360.0f, 30.0f), 0);
  EXPECT_NE(LUMICE_IsDApplicable(LUMICE_DIST_UNIFORM, 360.0f, -60.0f), 0);
  EXPECT_NE(LUMICE_IsDApplicable(LUMICE_DIST_UNIFORM, 360.0f, 180.0f), 0);

  EXPECT_EQ(LUMICE_IsDApplicable(LUMICE_DIST_UNIFORM, 360.0f, 15.0f), 0);   // roll off the grid
  EXPECT_EQ(LUMICE_IsDApplicable(LUMICE_DIST_UNIFORM, 180.0f, 0.0f), 0);    // not a full turn
  EXPECT_EQ(LUMICE_IsDApplicable(LUMICE_DIST_GAUSS, 360.0f, 0.0f), 0);      // wrong type
  EXPECT_EQ(LUMICE_IsDApplicable(LUMICE_DIST_NO_RANDOM, 360.0f, 0.0f), 0);  // wrong type
}

// The tolerance is core's, not a second one chosen here. 3.05e-5 is the residue a sqrt-mapped
// Range slider used to leave behind at its stop, and it is the value on which the GUI's former
// private copy (1e-3) and core (1e-5) gave opposite answers -- the checkbox saying D was live
// while the engine had already dropped it. This case is the pin that they now cannot disagree:
// whatever core answers here is what the GUI shows, because the GUI asks this function.
TEST(IsDApplicableApi, TheToleranceIsCoresOwn) {
  EXPECT_EQ(LUMICE_IsDApplicable(LUMICE_DIST_UNIFORM, 360.0f - 3.05e-5f, 0.0f), 0);
  EXPECT_EQ(LUMICE_IsDApplicable(LUMICE_DIST_UNIFORM, 360.0f, 3.05e-5f), 0)
      << "a roll anchor off the 30 deg grid by more than core's epsilon must not pass either";
  // Just inside it, so the case above is testing the threshold and not merely "any nonzero delta".
  EXPECT_NE(LUMICE_IsDApplicable(LUMICE_DIST_UNIFORM, 360.0f - 1e-6f, 0.0f), 0);
}

TEST(IsDApplicableApi, AnUnrecognisedDistributionTypeAnswersFalse) {
  EXPECT_EQ(LUMICE_IsDApplicable(-1, 360.0f, 0.0f), 0);
  EXPECT_EQ(LUMICE_IsDApplicable(999, 360.0f, 0.0f), 0);
}

// ============================================================
// LUMICE_GetCrystalSymmetry
// ============================================================

LUMICE_CrystalShape SymmetryProbeCrystal(int type, const float dist[6], float roll_deg) {
  LUMICE_CrystalShape c{};
  c.type = type;
  c.height = { LUMICE_DIST_NO_RANDOM, 1.0f, 0.0f };
  c.prism_h = { LUMICE_DIST_NO_RANDOM, 1.0f, 0.0f };
  c.upper_h = { LUMICE_DIST_NO_RANDOM, 0.4f, 0.0f };
  c.lower_h = { LUMICE_DIST_NO_RANDOM, 0.4f, 0.0f };
  c.upper_wedge_angle = 28.0f;
  c.lower_wedge_angle = 28.0f;
  for (int i = 0; i < 6; i++) {
    c.face_distance[i] = { LUMICE_DIST_NO_RANDOM, dist[i], 0.0f };
  }
  c.zenith = { LUMICE_DIST_UNIFORM, 90.0f, 360.0f };
  c.azimuth = { LUMICE_DIST_UNIFORM, 0.0f, 360.0f };
  c.roll = { LUMICE_DIST_NO_RANDOM, roll_deg, 0.0f };
  return c;
}

TEST(GetCrystalSymmetryApi, RegularPrismHasEverything) {
  const float regular[6]{ 1, 1, 1, 1, 1, 1 };
  const auto c = SymmetryProbeCrystal(0, regular, 0.0f);
  LUMICE_CrystalSymmetry s{};
  ASSERT_EQ(LUMICE_GetCrystalSymmetry(&c, &s), LUMICE_OK);
  EXPECT_EQ(s.rotation_step, 1);
  EXPECT_EQ(s.vertical_mirror_mask, 0x3F);
  EXPECT_NE(s.horizontal_mirror, 0);
  EXPECT_NE(s.d_effective, 0);
}

// The case the axis-only predicate cannot see: the axis passes LUMICE_IsDApplicable, but on a
// three-fold prism the mirror a roll of 30 deg selects swaps near and far faces.
TEST(GetCrystalSymmetryApi, ThreeFoldPrismDropsTheMirrorItsRollSelects) {
  const float three_fold[6]{ 1.0f, 1.2f, 1.0f, 1.2f, 1.0f, 1.2f };
  LUMICE_CrystalSymmetry s{};
  auto c = SymmetryProbeCrystal(0, three_fold, 30.0f);
  ASSERT_NE(LUMICE_IsDApplicable(c.azimuth.type, c.azimuth.spread, c.roll.center), 0);
  ASSERT_EQ(LUMICE_GetCrystalSymmetry(&c, &s), LUMICE_OK);
  EXPECT_EQ(s.rotation_step, 2);
  EXPECT_EQ(s.vertical_mirror_mask, 0b010101);
  EXPECT_NE(s.horizontal_mirror, 0);
  EXPECT_EQ(s.d_effective, 0);
  // Roll 0 selects an even mirror, which the shape has.
  c = SymmetryProbeCrystal(0, three_fold, 0.0f);
  ASSERT_EQ(LUMICE_GetCrystalSymmetry(&c, &s), LUMICE_OK);
  EXPECT_NE(s.d_effective, 0);
}

TEST(GetCrystalSymmetryApi, UnequalConesLoseTheHorizontalMirror) {
  const float regular[6]{ 1, 1, 1, 1, 1, 1 };
  auto c = SymmetryProbeCrystal(1, regular, 0.0f);
  LUMICE_CrystalSymmetry s{};
  ASSERT_EQ(LUMICE_GetCrystalSymmetry(&c, &s), LUMICE_OK);
  EXPECT_NE(s.horizontal_mirror, 0);
  c.lower_wedge_angle = 40.0f;
  ASSERT_EQ(LUMICE_GetCrystalSymmetry(&c, &s), LUMICE_OK);
  EXPECT_EQ(s.horizontal_mirror, 0);
  EXPECT_EQ(s.rotation_step, 1);
}

TEST(IsPApplicableApi, ReadsRollOnly) {
  EXPECT_NE(LUMICE_IsPApplicable(LUMICE_DIST_UNIFORM, 360.0f), 0);
  EXPECT_EQ(LUMICE_IsPApplicable(LUMICE_DIST_UNIFORM, 180.0f), 0);  // not a full turn
  EXPECT_EQ(LUMICE_IsPApplicable(LUMICE_DIST_GAUSS, 360.0f), 0);    // Parry-style locked roll
  EXPECT_EQ(LUMICE_IsPApplicable(LUMICE_DIST_NO_RANDOM, 0.0f), 0);
  EXPECT_EQ(LUMICE_IsPApplicable(12345, 360.0f), 0);  // unknown type answers the negative
}

TEST(IsBApplicableApi, SpeaksZenithOnTheWire) {
  // Column (zenith 90) and random (full-turn uniform) pass; plate (zenith 0) fails.
  EXPECT_NE(LUMICE_IsBApplicable(LUMICE_DIST_UNIFORM, 360.0f, LUMICE_DIST_GAUSS, 90.0f, 1.0f), 0);
  EXPECT_NE(LUMICE_IsBApplicable(LUMICE_DIST_UNIFORM, 360.0f, LUMICE_DIST_UNIFORM, 90.0f, 360.0f), 0);
  EXPECT_NE(LUMICE_IsBApplicable(LUMICE_DIST_UNIFORM, 360.0f, LUMICE_DIST_UNIFORM, 0.0f, 360.0f), 0);
  EXPECT_EQ(LUMICE_IsBApplicable(LUMICE_DIST_UNIFORM, 360.0f, LUMICE_DIST_GAUSS, 0.0f, 1.0f), 0);
  // A column whose azimuth is not uniform over a full turn fails too.
  EXPECT_EQ(LUMICE_IsBApplicable(LUMICE_DIST_GAUSS, 30.0f, LUMICE_DIST_GAUSS, 90.0f, 1.0f), 0);
  EXPECT_EQ(LUMICE_IsBApplicable(12345, 360.0f, LUMICE_DIST_GAUSS, 90.0f, 1.0f), 0);
  EXPECT_EQ(LUMICE_IsBApplicable(LUMICE_DIST_UNIFORM, 360.0f, 12345, 90.0f, 1.0f), 0);
}

// p_effective / b_effective intersect the axis condition with the shape, like d_effective.
TEST(GetCrystalSymmetryApi, PAndBEffectiveNeedBothAxisAndShape) {
  const float regular[6]{ 1, 1, 1, 1, 1, 1 };
  const float no_rotation[6]{ 1.0f, 1.1f, 1.2f, 1.3f, 1.4f, 1.5f };
  LUMICE_CrystalSymmetry s{};

  auto c = SymmetryProbeCrystal(0, regular, 0.0f);
  c.roll = { LUMICE_DIST_UNIFORM, 0.0f, 360.0f };
  ASSERT_EQ(LUMICE_GetCrystalSymmetry(&c, &s), LUMICE_OK);
  EXPECT_NE(s.p_effective, 0);
  EXPECT_NE(s.b_effective, 0);

  // Axis rules: P out on the corpus's control axis (locked roll over zenith centre 20° — the two
  // fold leaves weigh Φ(centre/σ) ≠ 1/2, nothing glues) and B out on the off-pole zenith.
  c.roll = { LUMICE_DIST_GAUSS, 0.0f, 1.0f };
  c.zenith = { LUMICE_DIST_GAUSS, 20.0f, 1.0f };
  ASSERT_EQ(LUMICE_GetCrystalSymmetry(&c, &s), LUMICE_OK);
  EXPECT_EQ(s.p_effective, 0);
  EXPECT_EQ(s.b_effective, 0);
  EXPECT_EQ(s.rotation_step, 1);
  EXPECT_NE(s.horizontal_mirror, 0);

  // The same locked roll over a POLE-centred zenith (zenith 0°±1°): the gluing fold halves the
  // leaves exactly, so the analysis grouping retains the 180° subgroup and p_effective flips on —
  // the old roll-only probe said 0 here. B is still out (a plate's face 1 always faces up).
  c.zenith = { LUMICE_DIST_GAUSS, 0.0f, 1.0f };
  ASSERT_EQ(LUMICE_GetCrystalSymmetry(&c, &s), LUMICE_OK);
  EXPECT_NE(s.p_effective, 0);
  EXPECT_EQ(s.b_effective, 0);

  // Shape rules each out with the axis admitting both.
  c = SymmetryProbeCrystal(0, no_rotation, 0.0f);
  c.roll = { LUMICE_DIST_UNIFORM, 0.0f, 360.0f };
  ASSERT_EQ(LUMICE_GetCrystalSymmetry(&c, &s), LUMICE_OK);
  EXPECT_EQ(s.rotation_step, 6);
  EXPECT_EQ(s.p_effective, 0);
  c = SymmetryProbeCrystal(1, regular, 0.0f);
  c.roll = { LUMICE_DIST_UNIFORM, 0.0f, 360.0f };
  c.lower_wedge_angle = 40.0f;
  ASSERT_EQ(LUMICE_GetCrystalSymmetry(&c, &s), LUMICE_OK);
  EXPECT_EQ(s.b_effective, 0);
}

TEST(CouldCrystalHaveFaceApi, AnswersForTheShapeAndErrsTowardYes) {
  const float alternating[6]{ 2, 1, 2, 1, 2, 1 };
  const auto c = SymmetryProbeCrystal(0, alternating, 0.0f);
  EXPECT_EQ(LUMICE_CouldCrystalHaveFace(&c, 3), 0);
  EXPECT_EQ(LUMICE_CouldCrystalHaveFace(&c, 5), 0);
  EXPECT_NE(LUMICE_CouldCrystalHaveFace(&c, 4), 0);
  EXPECT_NE(LUMICE_CouldCrystalHaveFace(&c, 1), 0);
  EXPECT_NE(LUMICE_CouldCrystalHaveFace(&c, 13), 0);  // not legal on a prism: not this function's call
  EXPECT_NE(LUMICE_CouldCrystalHaveFace(nullptr, 3), 0);
}

// A filter's P relabels face 3 onto the present faces 4, 6 and 8; B and D (sigma_0 at roll 0) keep
// it on itself.
TEST(CouldFilterMatchFaceApi, ASymmetryReachingAPresentFaceAnswersYes) {
  const float alternating[6]{ 2, 1, 2, 1, 2, 1 };
  const auto c = SymmetryProbeCrystal(0, alternating, 0.0f);
  EXPECT_EQ(LUMICE_CouldFilterMatchFace(&c, 3, 0), 0);
  EXPECT_EQ(LUMICE_CouldFilterMatchFace(&c, 3, LUMICE_RAYPATH_SYMMETRY_B | LUMICE_RAYPATH_SYMMETRY_D), 0);
  EXPECT_NE(LUMICE_CouldFilterMatchFace(&c, 3, LUMICE_RAYPATH_SYMMETRY_P), 0);
  EXPECT_NE(LUMICE_CouldFilterMatchFace(&c, 4, 0), 0);
  EXPECT_NE(LUMICE_CouldFilterMatchFace(nullptr, 3, 0), 0);
}

// The two meanings of one bit set on one crystal: a three-fold prism with a locked roll. Label P
// is every 60-degree relabelling; physical P is nothing (the roll is locked). On a random
// orientation physical P is the 120-degree rotations the shape has.
TEST(ExpandRaypathClassApi, LabelAndPhysicalClassesDifferWhereTheCrystalLacksTheSymmetry) {
  const float three_fold[6]{ 1.0f, 1.2f, 1.0f, 1.2f, 1.0f, 1.2f };
  auto c = SymmetryProbeCrystal(0, three_fold, 0.0f);
  const int rp[2]{ 3, 5 };
  int out[LUMICE_MAX_RAYPATH_CLASS_MEMBERS * 2]{};
  int n = 0;
  ASSERT_EQ(LUMICE_ExpandRaypathClass(&c, rp, 2, LUMICE_RAYPATH_SYMMETRY_P, LUMICE_SYMMETRY_SEMANTICS_LABEL, out, &n),
            LUMICE_OK);
  EXPECT_EQ(n, 6);
  EXPECT_EQ(out[0], 3);
  EXPECT_EQ(out[1], 5);
  ASSERT_EQ(
      LUMICE_ExpandRaypathClass(&c, rp, 2, LUMICE_RAYPATH_SYMMETRY_P, LUMICE_SYMMETRY_SEMANTICS_PHYSICAL, out, &n),
      LUMICE_OK);
  EXPECT_EQ(n, 1) << "a locked roll admits no P";
  c.roll = { LUMICE_DIST_UNIFORM, 0.0f, 360.0f };
  ASSERT_EQ(
      LUMICE_ExpandRaypathClass(&c, rp, 2, LUMICE_RAYPATH_SYMMETRY_P, LUMICE_SYMMETRY_SEMANTICS_PHYSICAL, out, &n),
      LUMICE_OK);
  ASSERT_EQ(n, 3);
  std::set<std::pair<int, int>> members;
  for (int k = 0; k < n; ++k) {
    members.insert({ out[2 * k], out[2 * k + 1] });
  }
  EXPECT_EQ(members, (std::set<std::pair<int, int>>{ { 3, 5 }, { 5, 7 }, { 7, 3 } }));

  EXPECT_EQ(LUMICE_ExpandRaypathClass(nullptr, rp, 2, 1, 0, out, &n), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_ExpandRaypathClass(&c, rp, 0, 1, 0, out, &n), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_ExpandRaypathClass(&c, rp, 2, 1, 7, out, &n), LUMICE_ERR_INVALID_VALUE);
  // Hostile face numbers are refused, not a process abort: the element inventory's label
  // action is an unrecoverable-invariant boundary, so the entry validates before the algebra —
  // each element-bearing symmetry path, with the calling process alive after every refusal.
  const int illegal[2]{ 9, 1 };
  EXPECT_EQ(
      LUMICE_ExpandRaypathClass(&c, illegal, 2, LUMICE_RAYPATH_SYMMETRY_B, LUMICE_SYMMETRY_SEMANTICS_LABEL, out, &n),
      LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(
      LUMICE_ExpandRaypathClass(&c, illegal, 2, LUMICE_RAYPATH_SYMMETRY_D, LUMICE_SYMMETRY_SEMANTICS_LABEL, out, &n),
      LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(
      LUMICE_ExpandRaypathClass(&c, illegal, 2, LUMICE_RAYPATH_SYMMETRY_P, LUMICE_SYMMETRY_SEMANTICS_PHYSICAL, out, &n),
      LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_ExpandRaypathClass(&c, illegal, 2, 0, LUMICE_SYMMETRY_SEMANTICS_LABEL, out, &n),
            LUMICE_ERR_INVALID_VALUE)
      << "the face universe is the input contract: the boundary refuses illegal faces regardless of the bits";
}

// The corpus's Lowitz alignment on a regular prism (zenith Gaussian 0°±40°, locked roll): the
// gluing half-turn retains, so physical PBD expands {3,5} to the corpus's upper-arc class —
// {3-5, 3-7, 6-8, 6-4}, four members where the old roll-only gate kept one D-pair — and the
// label semantics answer is untouched (every 60-degree relabelling).
TEST(ExpandRaypathClassApi, LowitzAxisPhysicalPBDExpandsToTheFourMemberClass) {
  const float regular[6]{ 1, 1, 1, 1, 1, 1 };
  auto c = SymmetryProbeCrystal(0, regular, 0.0f);
  c.zenith = { LUMICE_DIST_GAUSS, 0.0f, 40.0f };
  c.roll = { LUMICE_DIST_GAUSS, 0.0f, 0.3f };
  const int rp[2]{ 3, 5 };
  int out[LUMICE_MAX_RAYPATH_CLASS_MEMBERS * 2]{};
  int n = 0;
  const int pbd = LUMICE_RAYPATH_SYMMETRY_P | LUMICE_RAYPATH_SYMMETRY_B | LUMICE_RAYPATH_SYMMETRY_D;
  ASSERT_EQ(LUMICE_ExpandRaypathClass(&c, rp, 2, pbd, LUMICE_SYMMETRY_SEMANTICS_PHYSICAL, out, &n), LUMICE_OK);
  ASSERT_EQ(n, 4);
  std::set<std::pair<int, int>> members;
  for (int k = 0; k < n; ++k) {
    members.insert({ out[2 * k], out[2 * k + 1] });
  }
  EXPECT_EQ(members, (std::set<std::pair<int, int>>{ { 3, 5 }, { 3, 7 }, { 6, 8 }, { 6, 4 } }));
  ASSERT_EQ(LUMICE_ExpandRaypathClass(&c, rp, 2, LUMICE_RAYPATH_SYMMETRY_P, LUMICE_SYMMETRY_SEMANTICS_LABEL, out, &n),
            LUMICE_OK);
  EXPECT_EQ(n, 6);
}

TEST(GroupRaypathSkyMembersApi, NamesOnlySuppliedMembersAndRejectsInvalidInputWithoutWriting) {
  const float regular[6]{ 1, 1, 1, 1, 1, 1 };
  auto c = SymmetryProbeCrystal(0, regular, 0);
  c.zenith = { LUMICE_DIST_GAUSS, 90, 1 };
  c.roll = { LUMICE_DIST_GAUSS, 0, 1 };
  const int row[]{ 8, 2, 4, 2, 8, 1, 4, 1 };
  int out[4]{ -1, -1, -1, -1 };
  ASSERT_EQ(LUMICE_GroupRaypathSkyMembers(&c, row, 2, 4, out), LUMICE_OK);
  EXPECT_EQ((std::vector<int>(out, out + 4)), (std::vector<int>{ 3, 1, 1, 3 }));
  // Clamping does not invent the missing lexicographic representative 4-1.
  ASSERT_EQ(LUMICE_GroupRaypathSkyMembers(&c, row, 2, 3, out), LUMICE_OK);
  EXPECT_EQ((std::vector<int>(out, out + 3)), (std::vector<int>{ 0, 1, 1 }));
  const int duplicate[]{ 8, 2, 8, 2 };
  ASSERT_EQ(LUMICE_GroupRaypathSkyMembers(&c, duplicate, 2, 2, out), LUMICE_OK);
  EXPECT_EQ(out[0], 0);
  EXPECT_EQ(out[1], 0);
  std::fill_n(out, 4, -1);
  EXPECT_EQ(LUMICE_GroupRaypathSkyMembers(nullptr, row, 2, 4, out), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_GroupRaypathSkyMembers(&c, nullptr, 2, 4, out), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_GroupRaypathSkyMembers(&c, row, 2, 4, nullptr), LUMICE_ERR_NULL_ARG);
  for (int count : { 0, -1, LUMICE_MAX_RAYPATH_CLASS_MEMBERS + 1 }) {
    EXPECT_EQ(LUMICE_GroupRaypathSkyMembers(&c, row, 2, count, out), LUMICE_ERR_INVALID_VALUE);
  }
  for (int count : { 0, -1, LUMICE_MAX_RAYPATH_SEGMENT_LEN + 1 }) {
    EXPECT_EQ(LUMICE_GroupRaypathSkyMembers(&c, row, count, 4, out), LUMICE_ERR_INVALID_VALUE);
  }
  const int illegal[]{ 4, 1, 9, 1 };
  EXPECT_EQ(LUMICE_GroupRaypathSkyMembers(&c, illegal, 2, 2, out), LUMICE_ERR_INVALID_VALUE);
  c.type = 7;
  EXPECT_EQ(LUMICE_GroupRaypathSkyMembers(&c, row, 2, 4, out), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ((std::vector<int>(out, out + 4)), (std::vector<int>{ -1, -1, -1, -1 }));
}

TEST(GroupRaypathSkyMembersApi, MirrorsMapExactLiteralNormalsAndRefuseBrokenSymmetry) {
  const float regular[6]{ 1, 1, 1, 1, 1, 1 };
  auto c = SymmetryProbeCrystal(0, regular, 0);
  c.zenith = { LUMICE_DIST_NO_RANDOM, 90, 0 };
  c.roll = { LUMICE_DIST_UNIFORM, 0, 360 };
  const int words[]{ 1, 3, 5, 2, 1, 3, 7, 2, 1, 3, 7, 2 };
  int sources[3]{};
  double matrices[27]{};
  ASSERT_EQ(LUMICE_FindRaypathSkyMirrors(&c, words, 4, 3, sources, matrices), LUMICE_OK);
  EXPECT_EQ(sources[0], -1);
  EXPECT_EQ(sources[1], 0);
  EXPECT_EQ(sources[2], 0);  // earliest source, not the nearest preceding member
  const double* g = matrices + 9;
  // Both basal normals and face 3 fix the carrier uniquely: reflection in body xz.
  const double expected[]{ 1, 0, 0, 0, -1, 0, 0, 0, 1 };
  for (int k = 0; k < 9; ++k) {
    EXPECT_DOUBLE_EQ(g[k], expected[k]);
  }
  c.face_distance[2].center = std::nextafter(1.0f, 2.0f);  // below geometric tolerance, not exact
  ASSERT_EQ(LUMICE_FindRaypathSkyMirrors(&c, words, 4, 3, sources, matrices), LUMICE_OK);
  EXPECT_EQ(sources[1], -1);
  c.face_distance[2].center = 1;
  c.azimuth = { LUMICE_DIST_NO_RANDOM, 0, 0 };
  ASSERT_EQ(LUMICE_FindRaypathSkyMirrors(&c, words, 4, 3, sources, matrices), LUMICE_OK);
  EXPECT_EQ(sources[1], -1);
  sources[0] = 123;
  EXPECT_EQ(LUMICE_FindRaypathSkyMirrors(&c, words, 0, 3, sources, matrices), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(sources[0], 123);
  EXPECT_EQ(LUMICE_FindRaypathSkyMirrors(&c, words, 4, 3, sources, nullptr), LUMICE_ERR_NULL_ARG);
}

TEST(GetCrystalSymmetryApi, RejectsNullAndUnknownType) {
  const float regular[6]{ 1, 1, 1, 1, 1, 1 };
  auto c = SymmetryProbeCrystal(0, regular, 0.0f);
  LUMICE_CrystalSymmetry s{};
  EXPECT_EQ(LUMICE_GetCrystalSymmetry(nullptr, &s), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_GetCrystalSymmetry(&c, nullptr), LUMICE_ERR_NULL_ARG);
  c.type = 7;
  EXPECT_EQ(LUMICE_GetCrystalSymmetry(&c, &s), LUMICE_ERR_INVALID_VALUE);
}

TEST(ShapeScalarApplicableApi, OutOfRangeSlotsAnswerFalseRatherThanTrapping) {
  for (auto kind : { LUMICE_CRYSTAL_PRISM, LUMICE_CRYSTAL_PYRAMID }) {
    EXPECT_EQ(LUMICE_IsShapeScalarApplicable(kind, -1), 0);
    EXPECT_EQ(LUMICE_IsShapeScalarApplicable(kind, LUMICE_SHAPE_SCALAR_COUNT), 0);
    EXPECT_EQ(LUMICE_IsShapeScalarApplicable(kind, 12345), 0);
  }
}

TEST(ShapeScalarSyncKeyNameApi, NamesEveryApplicableSlot) {
  EXPECT_STREQ(LUMICE_ShapeScalarSyncKeyName(LUMICE_CRYSTAL_PRISM, LUMICE_SHAPE_SCALAR_HEIGHT), "height");
  EXPECT_STREQ(LUMICE_ShapeScalarSyncKeyName(LUMICE_CRYSTAL_PYRAMID, LUMICE_SHAPE_SCALAR_UPPER_H), "upper_h");
  EXPECT_STREQ(LUMICE_ShapeScalarSyncKeyName(LUMICE_CRYSTAL_PYRAMID, LUMICE_SHAPE_SCALAR_PRISM_H), "prism_h");
  EXPECT_STREQ(LUMICE_ShapeScalarSyncKeyName(LUMICE_CRYSTAL_PYRAMID, LUMICE_SHAPE_SCALAR_LOWER_H), "lower_h");
  // All six faces share one key — its wire value is a 6-element array.
  for (auto kind : { LUMICE_CRYSTAL_PRISM, LUMICE_CRYSTAL_PYRAMID }) {
    for (int s = LUMICE_SHAPE_SCALAR_FACE_0; s < LUMICE_SHAPE_SCALAR_COUNT; ++s) {
      EXPECT_STREQ(LUMICE_ShapeScalarSyncKeyName(kind, s), "face_distance") << "slot=" << s;
    }
  }
}

TEST(ShapeScalarSyncKeyNameApi, InapplicableAndOutOfRangeSlotsAnswerNull) {
  EXPECT_EQ(LUMICE_ShapeScalarSyncKeyName(LUMICE_CRYSTAL_PRISM, LUMICE_SHAPE_SCALAR_UPPER_H), nullptr);
  EXPECT_EQ(LUMICE_ShapeScalarSyncKeyName(LUMICE_CRYSTAL_PRISM, LUMICE_SHAPE_SCALAR_PRISM_H), nullptr);
  EXPECT_EQ(LUMICE_ShapeScalarSyncKeyName(LUMICE_CRYSTAL_PRISM, LUMICE_SHAPE_SCALAR_LOWER_H), nullptr);
  EXPECT_EQ(LUMICE_ShapeScalarSyncKeyName(LUMICE_CRYSTAL_PYRAMID, LUMICE_SHAPE_SCALAR_HEIGHT), nullptr);
  for (auto kind : { LUMICE_CRYSTAL_PRISM, LUMICE_CRYSTAL_PYRAMID }) {
    EXPECT_EQ(LUMICE_ShapeScalarSyncKeyName(kind, -1), nullptr);
    EXPECT_EQ(LUMICE_ShapeScalarSyncKeyName(kind, LUMICE_SHAPE_SCALAR_COUNT), nullptr);
  }
}

// The two queries answer the same question about the same slot, so they must never disagree:
// a slot that applies must be nameable, and a slot that does not must have no name. This is the
// assertion that keeps the "unreachable" nullptr branch inside ShapeScalarSyncKeyName unreachable
// — a slot added to the applicability map but not to the key table would land there, and would
// otherwise show up only as a JSON field that silently goes missing.
TEST(ShapeScalarSyncKeyNameApi, AgreesWithApplicabilityOnEverySlot) {
  for (auto kind : { LUMICE_CRYSTAL_PRISM, LUMICE_CRYSTAL_PYRAMID }) {
    for (int s = 0; s < LUMICE_SHAPE_SCALAR_COUNT; ++s) {
      const bool applicable = LUMICE_IsShapeScalarApplicable(kind, s) != 0;
      const char* key = LUMICE_ShapeScalarSyncKeyName(kind, s);
      EXPECT_EQ(applicable, key != nullptr) << "kind=" << kind << " slot=" << s;
    }
  }
}

// ============================================================
// LUMICE_ValidateRaypathText
// ============================================================

TEST(ValidateRaypathTextApi, NullArgs) {
  LUMICE_RaypathValidationState vstate = LUMICE_RAYPATH_VALID;
  char msg[256] = {};
  EXPECT_EQ(LUMICE_ValidateRaypathText(nullptr, LUMICE_CRYSTAL_PRISM, &vstate, msg, sizeof(msg)), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_ValidateRaypathText("3", LUMICE_CRYSTAL_PRISM, nullptr, msg, sizeof(msg)), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_ValidateRaypathText("3", LUMICE_CRYSTAL_PRISM, &vstate, nullptr, sizeof(msg)), LUMICE_ERR_NULL_ARG);
}

TEST(ValidateRaypathTextApi, EmptyIsValid) {
  LUMICE_RaypathValidationState vstate = LUMICE_RAYPATH_INVALID;
  char msg[256] = {};
  EXPECT_EQ(LUMICE_ValidateRaypathText("", LUMICE_CRYSTAL_PRISM, &vstate, msg, sizeof(msg)), LUMICE_OK);
  EXPECT_EQ(vstate, LUMICE_RAYPATH_VALID);
  EXPECT_EQ(std::string(msg), "");
}

TEST(ValidateRaypathTextApi, ValidSingleFace) {
  LUMICE_RaypathValidationState vstate = LUMICE_RAYPATH_INVALID;
  char msg[256] = {};
  EXPECT_EQ(LUMICE_ValidateRaypathText("3", LUMICE_CRYSTAL_PRISM, &vstate, msg, sizeof(msg)), LUMICE_OK);
  EXPECT_EQ(vstate, LUMICE_RAYPATH_VALID);
}

TEST(ValidateRaypathTextApi, ValidMultiFace) {
  LUMICE_RaypathValidationState vstate = LUMICE_RAYPATH_INVALID;
  char msg[256] = {};
  EXPECT_EQ(LUMICE_ValidateRaypathText("3-5-8", LUMICE_CRYSTAL_PRISM, &vstate, msg, sizeof(msg)), LUMICE_OK);
  EXPECT_EQ(vstate, LUMICE_RAYPATH_VALID);
}

TEST(ValidateRaypathTextApi, TrailingSepIncomplete) {
  LUMICE_RaypathValidationState vstate = LUMICE_RAYPATH_VALID;
  char msg[256] = {};
  EXPECT_EQ(LUMICE_ValidateRaypathText("3-", LUMICE_CRYSTAL_PRISM, &vstate, msg, sizeof(msg)), LUMICE_OK);
  EXPECT_EQ(vstate, LUMICE_RAYPATH_INCOMPLETE);
}

TEST(ValidateRaypathTextApi, NonDigitInvalid) {
  LUMICE_RaypathValidationState vstate = LUMICE_RAYPATH_VALID;
  char msg[256] = {};
  EXPECT_EQ(LUMICE_ValidateRaypathText("3-x", LUMICE_CRYSTAL_PRISM, &vstate, msg, sizeof(msg)), LUMICE_OK);
  EXPECT_EQ(vstate, LUMICE_RAYPATH_INVALID);
}

TEST(ValidateRaypathTextApi, KindSpecificInvalid) {
  // Face 13 is legal on pyramid but not prism
  LUMICE_RaypathValidationState vstate = LUMICE_RAYPATH_VALID;
  char msg[256] = {};
  EXPECT_EQ(LUMICE_ValidateRaypathText("13", LUMICE_CRYSTAL_PRISM, &vstate, msg, sizeof(msg)), LUMICE_OK);
  EXPECT_EQ(vstate, LUMICE_RAYPATH_INVALID);
  EXPECT_NE(std::string(msg).find("not legal on this crystal type"), std::string::npos);
}

TEST(ValidateRaypathTextApi, KindSpecificValidPyramid) {
  LUMICE_RaypathValidationState vstate = LUMICE_RAYPATH_INVALID;
  char msg[256] = {};
  EXPECT_EQ(LUMICE_ValidateRaypathText("13", LUMICE_CRYSTAL_PYRAMID, &vstate, msg, sizeof(msg)), LUMICE_OK);
  EXPECT_EQ(vstate, LUMICE_RAYPATH_VALID);
}

TEST(ValidateRaypathTextApi, MsgBufTruncation) {
  LUMICE_RaypathValidationState vstate = LUMICE_RAYPATH_VALID;
  char msg[4] = {};
  // Should not crash; result must be null-terminated within 4 bytes
  EXPECT_EQ(LUMICE_ValidateRaypathText("3-x-y", LUMICE_CRYSTAL_PRISM, &vstate, msg, sizeof(msg)), LUMICE_OK);
  EXPECT_EQ(msg[3], '\0');
}

// ============================================================
// LUMICE_ConvertMillerIndexToWedgeAngle
// ============================================================

TEST(ConvertMillerIndexToWedgeAngleApi, NullArgs) {
  LUMICE_MillerConversionState state = LUMICE_MILLER_INVALID;
  float angle = -1.0f;
  int bad = 99;
  EXPECT_EQ(LUMICE_ConvertMillerIndexToWedgeAngle(1, 0, 1, 3, nullptr, &angle, &bad), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_ConvertMillerIndexToWedgeAngle(1, 0, 1, 3, &state, nullptr, &bad), LUMICE_ERR_NULL_ARG);
  // out_invalid_index is the one optional out-param: a caller that only needs the angle may skip it.
  EXPECT_EQ(LUMICE_ConvertMillerIndexToWedgeAngle(1, 0, 1, 3, &state, &angle, nullptr), LUMICE_OK);
  EXPECT_EQ(state, LUMICE_MILLER_VALID);
  EXPECT_NEAR(angle, 28.00f, 0.01f);
}

TEST(ConvertMillerIndexToWedgeAngleApi, Valid) {
  LUMICE_MillerConversionState state = LUMICE_MILLER_INVALID;
  float angle = -1.0f;
  int bad = 99;
  EXPECT_EQ(LUMICE_ConvertMillerIndexToWedgeAngle(2, 0, 3, 3, &state, &angle, &bad), LUMICE_OK);
  EXPECT_EQ(state, LUMICE_MILLER_VALID);
  EXPECT_NEAR(angle, 38.57f, 0.01f);
  EXPECT_EQ(bad, -1);
}

TEST(ConvertMillerIndexToWedgeAngleApi, NoCone) {
  LUMICE_MillerConversionState state = LUMICE_MILLER_INVALID;
  float angle = -1.0f;
  int bad = 99;
  EXPECT_EQ(LUMICE_ConvertMillerIndexToWedgeAngle(0, 0, 1, 3, &state, &angle, &bad), LUMICE_OK);
  EXPECT_EQ(state, LUMICE_MILLER_NO_CONE);
  EXPECT_FLOAT_EQ(angle, 0.0f);
  EXPECT_EQ(bad, -1);
}

TEST(ConvertMillerIndexToWedgeAngleApi, IncompleteWhileTyping) {
  // The whole reason provided_count exists: a row typed left to right must read as "not finished"
  // rather than as an error, on every keystroke, without the caller owning that rule.
  for (int count = 0; count < 3; count++) {
    LUMICE_MillerConversionState state = LUMICE_MILLER_VALID;
    float angle = -1.0f;
    int bad = 99;
    EXPECT_EQ(LUMICE_ConvertMillerIndexToWedgeAngle(1, 0, 1, count, &state, &angle, &bad), LUMICE_OK)
        << "provided_count=" << count;
    EXPECT_EQ(state, LUMICE_MILLER_INCOMPLETE) << "provided_count=" << count;
    EXPECT_FLOAT_EQ(angle, 0.0f) << "provided_count=" << count;
    EXPECT_EQ(bad, -1) << "provided_count=" << count;
  }
}

TEST(ConvertMillerIndexToWedgeAngleApi, InvalidTooMany) {
  LUMICE_MillerConversionState state = LUMICE_MILLER_VALID;
  float angle = -1.0f;
  int bad = 99;
  EXPECT_EQ(LUMICE_ConvertMillerIndexToWedgeAngle(1, 0, 1, 4, &state, &angle, &bad), LUMICE_OK);
  EXPECT_EQ(state, LUMICE_MILLER_INVALID);
  EXPECT_EQ(bad, -1);
}

TEST(ConvertMillerIndexToWedgeAngleApi, InvalidKNonZero) {
  LUMICE_MillerConversionState state = LUMICE_MILLER_VALID;
  float angle = -1.0f;
  int bad = 99;
  EXPECT_EQ(LUMICE_ConvertMillerIndexToWedgeAngle(1, 1, 2, 3, &state, &angle, &bad), LUMICE_OK);
  EXPECT_EQ(state, LUMICE_MILLER_INVALID);
  EXPECT_EQ(bad, 1);  // k is nameable, and the GUI can point at that box
}

TEST(ConvertMillerIndexToWedgeAngleApi, InvalidNegativeIndex) {
  LUMICE_MillerConversionState state = LUMICE_MILLER_VALID;
  float angle = -1.0f;
  int bad = 99;
  EXPECT_EQ(LUMICE_ConvertMillerIndexToWedgeAngle(1, 0, -1, 3, &state, &angle, &bad), LUMICE_OK);
  EXPECT_EQ(state, LUMICE_MILLER_INVALID);
  EXPECT_EQ(bad, 2);

  EXPECT_EQ(LUMICE_ConvertMillerIndexToWedgeAngle(-1, 0, 1, 3, &state, &angle, &bad), LUMICE_OK);
  EXPECT_EQ(state, LUMICE_MILLER_INVALID);
  EXPECT_EQ(bad, 0);
}

TEST(ConvertMillerIndexToWedgeAngleApi, InvalidUnbuildableRatioBlamesNoSlot) {
  LUMICE_MillerConversionState state = LUMICE_MILLER_VALID;
  float angle = -1.0f;
  int bad = 99;
  // {1,0,0} is the prism face m: a vertical plane, not a wedge. Both integers are legal on their
  // own, so no single box is the one to highlight.
  EXPECT_EQ(LUMICE_ConvertMillerIndexToWedgeAngle(1, 0, 0, 3, &state, &angle, &bad), LUMICE_OK);
  EXPECT_EQ(state, LUMICE_MILLER_INVALID);
  EXPECT_EQ(bad, -1);
}

// The reason this API returns a struct rather than a float: walk the calling shape a Miller input
// row actually has — four displayed indices where the user types h, then k, then l and i = -(h+k)
// is shown rather than entered — and confirm every frame's label comes back from this one call,
// with no rule kept on the GUI side. A GUI that has to decide for itself when a row is "finished",
// or which box to highlight, is a GUI holding a second copy of rules that live here.
TEST(ConvertMillerIndexToWedgeAngleApi, KeystrokeSequenceNeedsNoCallerSideRule) {
  struct Step {
    int h, k, l, count;
    LUMICE_MillerConversionState state;
    int bad;
  };
  // Typing "1", "0", "2" into three boxes, then correcting the middle one to "1".
  const Step kSteps[] = {
    { 0, 0, 0, 0, LUMICE_MILLER_INCOMPLETE, -1 },  // nothing typed yet
    { 1, 0, 0, 1, LUMICE_MILLER_INCOMPLETE, -1 },  // "1"
    { 1, 0, 0, 2, LUMICE_MILLER_INCOMPLETE, -1 },  // "1", "0"
    { 1, 0, 2, 3, LUMICE_MILLER_VALID, -1 },       // "1", "0", "2"  -> a real angle to show
    { 1, 1, 2, 3, LUMICE_MILLER_INVALID, 1 },      // k edited to 1  -> highlight the k box
  };
  for (const auto& st : kSteps) {
    LUMICE_MillerConversionState state = LUMICE_MILLER_VALID;
    float angle = -1.0f;
    int bad = 99;
    EXPECT_EQ(LUMICE_ConvertMillerIndexToWedgeAngle(st.h, st.k, st.l, st.count, &state, &angle, &bad), LUMICE_OK)
        << "step h=" << st.h << " k=" << st.k << " l=" << st.l << " count=" << st.count;
    EXPECT_EQ(state, st.state) << "step h=" << st.h << " k=" << st.k << " l=" << st.l << " count=" << st.count;
    EXPECT_EQ(bad, st.bad) << "step h=" << st.h << " k=" << st.k << " l=" << st.l << " count=" << st.count;
  }
}

// The API-level cases above pin what the conversion owner decides. This one pins what the JSON
// reader in front of it does with a refusal: keep the wedge angle where it was AND say so. The
// value half alone is not enough -- the angle a refusal leaves behind is a default the document
// never stated, and nothing downstream can tell it from a stated one.
//
// The log is captured rather than trusted, because a warning line is exactly what a later tidy-up
// drops or downgrades with no test noticing. Same proposition as the config reader's twin in
// test/unit-correctness/config/test_json.cpp; both readers are asserted because they are two
// implementations of one behaviour and a shared owner underneath does not make them the same code.

// The contrast that keeps the rule above from over-firing: h == 0 is a legal document saying this
// side has no pyramidal cap, so it must change the angle and stay quiet.

// ============================================================
// GuiValidateFaceNumberText (via raypath_segments.hpp)
// — validates the substring "not legal on this crystal type"
//   that ParseFaceNumberOrZero relies on for kind-specific detection.
// ============================================================

#include "gui/raypath_segments.hpp"

TEST(GuiValidateFaceNumberTextApi, KindSpecificMsgContainsExpectedSubstring) {
  // Face 13 is legal on pyramid but not prism — kind-specific rejection
  auto r = lumice::gui::GuiValidateFaceNumberText("13", LUMICE_CRYSTAL_PRISM);
  EXPECT_EQ(r.state, LUMICE_RAYPATH_INVALID);
  EXPECT_NE(r.message.find("not legal on this crystal type"), std::string::npos);
}

// ============================================================
// LUMICE_MaxFov
// ============================================================

TEST(MaxFovApi, LinearIs179) {
  EXPECT_NEAR(LUMICE_MaxFov(LUMICE_LENS_LINEAR), 179.0f, 0.01f);
}

TEST(MaxFovApi, StereographicIs359) {
  EXPECT_NEAR(LUMICE_MaxFov(LUMICE_LENS_FISHEYE_STEREOGRAPHIC), 359.0f, 0.01f);
}

TEST(MaxFovApi, OrthographicIs180) {
  EXPECT_NEAR(LUMICE_MaxFov(LUMICE_LENS_FISHEYE_ORTHOGRAPHIC), 180.0f, 0.01f);
  EXPECT_NEAR(LUMICE_MaxFov(LUMICE_LENS_DUAL_FISHEYE_ORTHOGRAPHIC), 180.0f, 0.01f);
}

TEST(MaxFovApi, GlobeIs90) {
  EXPECT_NEAR(LUMICE_MaxFov(LUMICE_LENS_GLOBE), 90.0f, 0.01f);
}

TEST(MaxFovApi, DefaultIs360) {
  EXPECT_NEAR(LUMICE_MaxFov(LUMICE_LENS_FISHEYE_EQUAL_AREA), 360.0f, 0.01f);
  EXPECT_NEAR(LUMICE_MaxFov(LUMICE_LENS_FISHEYE_EQUIDISTANT), 360.0f, 0.01f);
  EXPECT_NEAR(LUMICE_MaxFov(LUMICE_LENS_DUAL_FISHEYE_EQUAL_AREA), 360.0f, 0.01f);
  EXPECT_NEAR(LUMICE_MaxFov(LUMICE_LENS_DUAL_FISHEYE_EQUIDISTANT), 360.0f, 0.01f);
  EXPECT_NEAR(LUMICE_MaxFov(LUMICE_LENS_DUAL_FISHEYE_STEREOGRAPHIC), 360.0f, 0.01f);
  EXPECT_NEAR(LUMICE_MaxFov(LUMICE_LENS_RECTANGULAR), 360.0f, 0.01f);
}

TEST(BackendAvailabilityApi, CpuAlwaysAvailable) {
  EXPECT_EQ(LUMICE_IsBackendAvailable(LUMICE_BACKEND_CPU), 1);
}

TEST(BackendAvailabilityApi, UnknownBackendReturnsZero) {
  EXPECT_EQ(LUMICE_IsBackendAvailable(999), 0);
  EXPECT_EQ(LUMICE_IsBackendAvailable(-1), 0);
}

TEST(BackendAvailabilityApi, MetalMatchesPlatform) {
#if defined(__APPLE__)
  // CI/dev Macs are expected to support Metal (any M-series or post-2012
  // Intel Mac). If this assertion ever fires in a future environment without
  // a Metal device, guard the EXPECT with a runtime probe or mark DISABLED.
  EXPECT_EQ(LUMICE_IsBackendAvailable(LUMICE_BACKEND_METAL), 1);
#else
  EXPECT_EQ(LUMICE_IsBackendAvailable(LUMICE_BACKEND_METAL), 0);
#endif
}

TEST(BackendAvailabilityApi, CachedAcrossCalls) {
  const int kFirst = LUMICE_IsBackendAvailable(LUMICE_BACKEND_METAL);
  for (int i = 0; i < 8; ++i) {
    EXPECT_EQ(LUMICE_IsBackendAvailable(LUMICE_BACKEND_METAL), kFirst);
  }
}

namespace {

// Signed plane offset (centroid · unit normal) of every prism face (face numbers 3..8) in `mesh`,
// in face_number order. Deliberately measured off the geometry rather than assuming a
// face_number <-> face_distance[i] mapping, so the assertions below stay true statements about
// "same-group faces sit at the same distance" no matter how the two are ordered internally.
std::vector<float> PrismFacePlaneOffsets(const LUMICE_CrystalMesh& mesh) {
  std::vector<float> offsets(6, std::numeric_limits<float>::quiet_NaN());
  for (int fi = 0; fi < mesh.face_count; ++fi) {
    const int fn = mesh.face_numbers_by_face[fi];
    if (fn < 3 || fn > 8) {
      continue;  // basal / pyramidal
    }
    const int offset = mesh.face_vtx_offsets[fi];
    const int count = mesh.face_vtx_counts[fi];
    if (count <= 0) {
      continue;
    }
    float c[3] = { 0.0f, 0.0f, 0.0f };
    for (int k = 0; k < count; ++k) {
      const float* p = mesh.vertices + mesh.face_vtx_pool[offset + k] * 3;
      c[0] += p[0];
      c[1] += p[1];
      c[2] += p[2];
    }
    const float* n = mesh.face_normals + fi * 3;
    offsets[fn - 3] = (c[0] * n[0] + c[1] * n[1] + c[2] * n[2]) / static_cast<float>(count);
  }
  return offsets;
}

// Number of distinct values in `v` under `tol`. Used to phrase "the three C3-equivalent faces
// collapsed onto one distance" without naming which faces those are.
size_t CountDistinct(const std::vector<float>& v, float tol) {
  std::vector<float> uniq;
  for (float x : v) {
    if (std::none_of(uniq.begin(), uniq.end(), [&](float u) { return std::fabs(u - x) <= tol; })) {
      uniq.push_back(x);
    }
  }
  return uniq.size();
}

}  // namespace

// AC1 form (a): six prism faces in two C3-symmetric groups — the motivating case.

// AC1 form (b): the pyramid arm, grouping two of the three height scalars. Also guards the
// index-order trap — UPPER_H is slot 1 and PRISM_H slot 2, the reverse of this struct's field
// declaration order, so a translation written by field position instead of by name lands on the
// wrong keys and this test goes red.

// AC1 form (c): a group spanning two different scalar KINDS (a height and a face distance).
// Mixing dimensions is deliberately permitted — the mechanism shares a draw, it does not claim
// the members are commensurable — so the translation must not quietly drop the cross-kind edge.

// AC2: a zero-initialized param stays all-independent through the round trip.

// AC2, the stronger half: "all independent" must not merely round-trip, it must leave the wire
// form untouched — no `sync_group` key at all — so every pre-v4.13 config serializes byte for
// byte as it did before. The second half is the green counterpart: the key DOES appear once
// something is actually synced, so the first assertion cannot pass by never emitting anything.

// AC3: the preview path. LUMICE_GetCrystalMesh needs no change of its own — it already routes
// through CrystalShapeToJson -> core from_json -> MakeCrystal — so teaching that translation
// about sync_group is enough for the mesh to honor grouping. Asserted white-box on the geometry
// (same-group faces sit at the same plane offset), not by eye.
TEST(SyncGroupPreview, GroupedFacesShareDistance) {
  // Control: two faces declared at DIFFERENT distances and NOT synced -> the mesh shows two
  // distinct prism-face offsets. Without this the grouped case below could pass on a mesh that
  // ignores face_distance entirely.
  LUMICE_CrystalShape ungrouped = MakePrismParam(1.0f);
  ungrouped.face_distance[2] = DetDist(1.5f);
  LUMICE_CrystalMesh mesh{};
  ASSERT_EQ(LUMICE_GetCrystalMesh(&ungrouped, /*sample_seed=*/7, &mesh), LUMICE_OK);
  const auto ungrouped_offsets = PrismFacePlaneOffsets(mesh);
  EXPECT_EQ(CountDistinct(ungrouped_offsets, 1e-5f), 2u);

  // Same two scalars, now in one group. The leader is the lower ShapeScalar index (FACE_0, the
  // 1.0), so BOTH land on the leader's value: all six faces collapse onto the single distance
  // the ungrouped mesh showed five of. This distinguishes "leader wins" from "some member wins".
  LUMICE_CrystalShape grouped = ungrouped;
  grouped.sync_group[LUMICE_SHAPE_SCALAR_FACE_0] = 1;
  grouped.sync_group[LUMICE_SHAPE_SCALAR_FACE_2] = 1;
  LUMICE_CrystalMesh grouped_mesh{};
  ASSERT_EQ(LUMICE_GetCrystalMesh(&grouped, /*sample_seed=*/7, &grouped_mesh), LUMICE_OK);
  const auto grouped_offsets = PrismFacePlaneOffsets(grouped_mesh);
  ASSERT_EQ(CountDistinct(grouped_offsets, 1e-5f), 1u);

  // ...and that single distance is the leader's, i.e. the one five of the ungrouped faces had.
  LUMICE_CrystalShape all_leader = MakePrismParam(1.0f);  // all six at the leader's 1.0
  LUMICE_CrystalMesh leader_mesh{};
  ASSERT_EQ(LUMICE_GetCrystalMesh(&all_leader, /*sample_seed=*/7, &leader_mesh), LUMICE_OK);
  const auto leader_offsets = PrismFacePlaneOffsets(leader_mesh);
  for (int i = 0; i < 6; ++i) {
    EXPECT_NEAR(grouped_offsets[i], leader_offsets[i], 1e-5f) << "prism face " << (i + 3);
  }
}

// AC3, the payload case: with RANDOMIZED face distances, a C3 grouping must make the sampled
// mesh itself C3-symmetric — three faces on one drawn distance, three on another. This is what
// a shared draw buys that leader normalization alone cannot; the control shows six independent
// draws produce six distinct distances.
TEST(SyncGroupPreview, C3GroupingCollapsesRandomDrawsToTwo) {
  LUMICE_CrystalShape cr = MakePrismParam(1.0f);
  for (auto& fd : cr.face_distance) {
    fd = LUMICE_Distribution{ LUMICE_DIST_GAUSS, 1.0f, 0.1f };
  }

  LUMICE_CrystalMesh independent_mesh{};
  ASSERT_EQ(LUMICE_GetCrystalMesh(&cr, /*sample_seed=*/12345, &independent_mesh), LUMICE_OK);
  EXPECT_EQ(CountDistinct(PrismFacePlaneOffsets(independent_mesh), 1e-5f), 6u);

  for (int i = 0; i < 6; ++i) {
    cr.sync_group[LUMICE_SHAPE_SCALAR_FACE_0 + i] = (i % 2 == 0) ? 1 : 2;
  }
  LUMICE_CrystalMesh c3_mesh{};
  ASSERT_EQ(LUMICE_GetCrystalMesh(&cr, /*sample_seed=*/12345, &c3_mesh), LUMICE_OK);
  const auto c3_offsets = PrismFacePlaneOffsets(c3_mesh);
  ASSERT_EQ(CountDistinct(c3_offsets, 1e-5f), 2u);
  EXPECT_NEAR(c3_offsets[0], c3_offsets[2], 1e-5f);
  EXPECT_NEAR(c3_offsets[2], c3_offsets[4], 1e-5f);
  EXPECT_NEAR(c3_offsets[1], c3_offsets[3], 1e-5f);
  EXPECT_NEAR(c3_offsets[3], c3_offsets[5], 1e-5f);
}

// AC4: group ids are labels for a partition, not values. Two spellings of the SAME partition must
// reach core as the same canonical form. Consumed through core's own from_json — the single
// authority on what "canonical" means — rather than re-deriving the rule here.
TEST(SyncGroupCanonicalForm, EquivalentPartitionsCollapse) {
  LUMICE_CrystalShape canonical = MakePrismParam(1.0f);
  LUMICE_CrystalShape relabeled = canonical;
  for (int i = 0; i < 6; ++i) {
    canonical.sync_group[LUMICE_SHAPE_SCALAR_FACE_0 + i] = (i % 2 == 0) ? 1 : 2;
    relabeled.sync_group[LUMICE_SHAPE_SCALAR_FACE_0 + i] = (i % 2 == 0) ? 2 : 1;
  }

  const auto a = CrystalShapeToJson(canonical).at("shape").get<lumice::PrismCrystalParam>();
  const auto b = CrystalShapeToJson(relabeled).at("shape").get<lumice::PrismCrystalParam>();

  // Guard first: both must actually carry groups. Without this the equality below would also be
  // satisfied by the pre-v4.13 bug — a key core never reads, both sides silently all-zero.
  bool any_grouped = false;
  for (int i = 0; i < lumice::kShapeScalarCount; ++i) {
    any_grouped = any_grouped || a.sync_group_[i] != 0;
  }
  ASSERT_TRUE(any_grouped) << "core received no sync group at all — C API key name drift?";

  for (int i = 0; i < lumice::kShapeScalarCount; ++i) {
    EXPECT_EQ(a.sync_group_[i], b.sync_group_[i]) << "sync_group_ slot " << i;
  }
}

// AC4 at the level a user can observe: the two spellings sample the same crystal. Randomized
// distributions make this a statement about the RNG draw sequence, not just about stored ids.
TEST(SyncGroupCanonicalForm, EquivalentPartitionsSampleIdenticalMesh) {
  LUMICE_CrystalShape canonical = MakePrismParam(1.0f);
  for (auto& fd : canonical.face_distance) {
    fd = LUMICE_Distribution{ LUMICE_DIST_GAUSS, 1.0f, 0.1f };
  }
  LUMICE_CrystalShape relabeled = canonical;
  for (int i = 0; i < 6; ++i) {
    canonical.sync_group[LUMICE_SHAPE_SCALAR_FACE_0 + i] = (i % 2 == 0) ? 1 : 2;
    relabeled.sync_group[LUMICE_SHAPE_SCALAR_FACE_0 + i] = (i % 2 == 0) ? 2 : 1;
  }

  LUMICE_CrystalMesh mesh_a{};
  LUMICE_CrystalMesh mesh_b{};
  ASSERT_EQ(LUMICE_GetCrystalMesh(&canonical, /*sample_seed=*/999, &mesh_a), LUMICE_OK);
  ASSERT_EQ(LUMICE_GetCrystalMesh(&relabeled, /*sample_seed=*/999, &mesh_b), LUMICE_OK);
  ASSERT_EQ(mesh_a.vertex_count, mesh_b.vertex_count);
  ASSERT_GT(mesh_a.vertex_count, 0);
  for (int i = 0; i < mesh_a.vertex_count * 3; ++i) {
    EXPECT_FLOAT_EQ(mesh_a.vertices[i], mesh_b.vertices[i]) << "vertex component " << i;
  }
}

// Parse cross-check against core from_json (source of truth): parsing a filter JSON via
// from_json -> to_json round-trip of the same JSON. Since 327.2 proved emit == core to_json,
// equality here proves the parse direction also agrees with core from_json.
namespace {
const nlohmann::json& EmitFirstColorClass(const nlohmann::json& root) {
  return root.at("raypath_color").at("classes").at(0);
}

nlohmann::json ColorRefJson(int layer, int crystal) {
  nlohmann::json r;
  r["layer"] = layer;
  r["crystal"] = crystal;
  return r;
}

nlohmann::json ColorClassJson(std::vector<float> rgb, nlohmann::json match) {
  nlohmann::json c;
  c["color"] = rgb;
  c["match"] = std::move(match);
  return c;
}

// Full config JSON (crystal 1, one scattering layer entry crystal 1) with a raypath_color
// section attached — the base sim actually tags surviving rays so a composite is produced.
std::string FullConfigWithRaypathColorJson(const nlohmann::json& rc) {
  auto root = nlohmann::json::parse(MakeSmallSimConfigJson());
  root["raypath_color"] = rc;
  return root.dump();
}

// Two-class color sim config: class0 = red whole-crystal (match-all, always fires),
// class1 = green {crystal 1, entry_exit min_len>=3} (a subset). Guarantees red pixels.
std::string MakeColorSimConfigJson() {
  nlohmann::json rc;
  rc["mode"] = "dominant";
  nlohmann::json c0 = ColorClassJson({ 1.0f, 0.0f, 0.0f }, nlohmann::json::array({ ColorRefJson(0, 1) }));
  nlohmann::json r1 = ColorRefJson(0, 1);
  r1["type"] = "entry_exit";
  r1["min_len"] = 3;
  nlohmann::json c1 = ColorClassJson({ 0.0f, 1.0f, 0.0f }, nlohmann::json::array({ r1 }));
  rc["classes"] = nlohmann::json::array({ c0, c1 });
  return FullConfigWithRaypathColorJson(rc);
}

// AC1 sibling of MakeColorSimConfigJson: same shape but class1's entry_exit ref carries
// symmetry="P". If either commit path drops the symmetry bit during struct<->JSON round-trip,
// the two composites diverge — this is the pixel-level AC1 pin for the new field.

}  // namespace

// ---- Emit shape (StructColorClassEmit) ----

// task-356.2: symmetry emit — single bit, combined bits, match-all + symmetry, default omission.

// AC3 pin: symmetry == 0 must NOT produce a "symmetry" key (byte-identical wire vs pre-v4.9).
// StructColorClassEmit.MatchAllDefaultOmitsPredicateType covers this for UNSET; here we pin
// it explicitly for a typed arm (raypath).

// ---- Emit/parse isomorphism cross-checked against core (StructColorClassEmitIsomorphism) ----

// ---- Parse (ParseConfigApi raypath_color) ----

// task-356.2 AC2 parse side: symmetry parses correctly on every named arm (raypath /
// entry_exit / direction / crystal) and on match-all (UNSET). Direct pin on Step 3
// parse refactor — each named arm falls through to the shared symmetry tail.

// task-356.2 AC3 zero-regression: missing "symmetry" key must yield symmetry == 0 on every
// arm (including match-all). Pins the "default omission" side of the parse round-trip.

// ---- Server-driven: AC1 (pixel equivalence), AC2 (no restart), AC3 (rejection) ----

namespace {
// Index of the brightest-red pixel (max R) in an sRGB buffer, or -1 if none lit.

}  // namespace

// Ordering regression, restated for the frame model. The two defects this guards
// were both about WHICH read consumed snapshot_dirty_: reading xyz first left the composite
// stale (its DoSnapshot early-returned), and reading composite first advanced no generation
// at all (the bump lived only in xyz's Phase 1). Read order is no longer a thing a caller
// can get wrong — one snapshot materializes both kinds into one frame — so the two ordering
// variants that used to be separate cases are one case here. What survives from them is the
// assertion: after a run, ONE frame carries fresh xyz AND fresh composite AND a generation
// that advanced.
TEST(RaypathColorApi, XyzAndCompositeMaterializeTogether) {
  LUMICE_ServerConfig sc{};
  sc.num_workers = 1;
  sc.sim_seed = 4242u;
  LUMICE_Server* s = LUMICE_CreateServerEx(&sc);
  ASSERT_NE(s, nullptr);
  ASSERT_EQ(CommitJsonConfig(s, MakeColorSimConfigJson().c_str()), LUMICE_OK);
  ASSERT_TRUE(WaitForIdle(s, 10000));

  LUMICE_ResultFrame* frame = nullptr;
  ASSERT_EQ(LUMICE_AcquireResultFrame(s, &frame), LUMICE_OK);

  LUMICE_RawXyzResult raw[LUMICE_MAX_RENDER_RESULTS + 1]{};
  ASSERT_EQ(LUMICE_FrameGetRawXyz(frame, raw, LUMICE_MAX_RENDER_RESULTS), LUMICE_OK);
  ASSERT_NE(raw[0].xyz_buffer, nullptr);
  EXPECT_NE(raw[0].has_valid_data, 0);
  const unsigned long long generation = raw[0].snapshot_generation;
  EXPECT_GT(generation, 0ull) << "generation must advance on first consume";

  LUMICE_RenderResult comp[LUMICE_MAX_RENDER_RESULTS + 1]{};
  ASSERT_EQ(LUMICE_FrameGetComposite(frame, comp, LUMICE_MAX_RENDER_RESULTS), LUMICE_OK);
  ASSERT_NE(comp[0].img_buffer, nullptr) << "composite must be populated (class0 is match-all red)";
  const size_t nbytes = static_cast<size_t>(comp[0].img_width) * static_cast<size_t>(comp[0].img_height) * 3;
  uint64_t sum = 0;
  for (size_t i = 0; i < nbytes; ++i) {
    sum += comp[0].img_buffer[i];
  }
  EXPECT_GT(sum, 0u) << "composite must reflect the current-tick data, not an all-zero stale cache";

  LUMICE_ReleaseResultFrame(frame);

  // A second frame taken with nothing new committed must not regress the generation.
  LUMICE_ResultFrame* frame2 = nullptr;
  ASSERT_EQ(LUMICE_AcquireResultFrame(s, &frame2), LUMICE_OK);
  LUMICE_RawXyzResult raw2[LUMICE_MAX_RENDER_RESULTS + 1]{};
  ASSERT_EQ(LUMICE_FrameGetRawXyz(frame2, raw2, LUMICE_MAX_RENDER_RESULTS), LUMICE_OK);
  EXPECT_GE(raw2[0].snapshot_generation, generation);
  LUMICE_ReleaseResultFrame(frame2);

  LUMICE_StopServer(s);
  LUMICE_DestroyServer(s);
}

// Generation-drift regression, re-aimed at the frame model. The original case proved
// that generation drift between an xyz capture and a later re-check was *detectable*, because
// the poller then read xyz and composite through two separate server-taking getters and had to
// notice when a snapshot landed between them. One frame carries both, so that particular drift
// window no longer exists (ResultFrameReadsShareOneGeneration covers the in-frame half). What
// still has to hold, and is what this case now asserts, is the other half: arming a dirty event
// must make the NEXT acquired frame genuinely newer — a newer snapshot_generation carrying
// pixels that actually changed, not a stale re-read wearing a fresh number.
// LUMICE_SetRaypathColors() arms snapshot_dirty_ on demand, so this does not depend on
// background-thread timing.

// Same-generation-pairing regression, carried to the frame model. The contract is unchanged —
// xyz and composite must come from ONE snapshot even while churn arms a fresh dirty event
// before every read — but it is no longer something a dedicated combined getter has to
// promise: both are read off one frame, so the pairing is structural. The case is kept
// because the contract is kept; only the mechanism it points at changed.

// The combined getter this case was written for is gone: there is nothing left for it to be
// "combined" against. What the byte-level comparison was actually buying — an idle server hands
// out the same frozen data no matter how many times it is asked — is worth keeping on its own,
// so the comparison is re-aimed at two independently acquired frames.
TEST(RaypathColorApi, IdleServerFramesAgreeByteForByte) {
  LUMICE_ServerConfig sc{};
  sc.num_workers = 1;
  sc.sim_seed = 2929u;
  LUMICE_Server* s = LUMICE_CreateServerEx(&sc);
  ASSERT_NE(s, nullptr);
  ASSERT_EQ(CommitJsonConfig(s, MakeColorSimConfigJson().c_str()), LUMICE_OK);
  ASSERT_TRUE(WaitForIdle(s, 10000));

  LUMICE_ResultFrame* frame_a = nullptr;
  ASSERT_EQ(LUMICE_AcquireResultFrame(s, &frame_a), LUMICE_OK);
  LUMICE_RawXyzResult xyz_a[LUMICE_MAX_RENDER_RESULTS + 1]{};
  LUMICE_RenderResult comp_a[LUMICE_MAX_RENDER_RESULTS + 1]{};
  ASSERT_EQ(LUMICE_FrameGetRawXyz(frame_a, xyz_a, LUMICE_MAX_RENDER_RESULTS), LUMICE_OK);
  ASSERT_EQ(LUMICE_FrameGetComposite(frame_a, comp_a, LUMICE_MAX_RENDER_RESULTS), LUMICE_OK);
  ASSERT_NE(xyz_a[0].xyz_buffer, nullptr);
  ASSERT_NE(comp_a[0].img_buffer, nullptr);
  const int width = xyz_a[0].img_width;
  const int height = xyz_a[0].img_height;
  const size_t rgb_bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 3;
  const size_t xyz_floats = static_cast<size_t>(width) * static_cast<size_t>(height) * 3;
  std::vector<uint8_t> comp_copy(comp_a[0].img_buffer, comp_a[0].img_buffer + rgb_bytes);
  std::vector<float> xyz_copy(xyz_a[0].xyz_buffer, xyz_a[0].xyz_buffer + xyz_floats);
  const unsigned long long generation_a = xyz_a[0].snapshot_generation;
  LUMICE_ReleaseResultFrame(frame_a);

  // Idle server → no dirty → the second frame must be the SAME frozen snapshot, byte for byte.
  LUMICE_ResultFrame* frame_b = nullptr;
  ASSERT_EQ(LUMICE_AcquireResultFrame(s, &frame_b), LUMICE_OK);
  LUMICE_RawXyzResult xyz_b[LUMICE_MAX_RENDER_RESULTS + 1]{};
  LUMICE_RenderResult comp_b[LUMICE_MAX_RENDER_RESULTS + 1]{};
  ASSERT_EQ(LUMICE_FrameGetRawXyz(frame_b, xyz_b, LUMICE_MAX_RENDER_RESULTS), LUMICE_OK);
  ASSERT_EQ(LUMICE_FrameGetComposite(frame_b, comp_b, LUMICE_MAX_RENDER_RESULTS), LUMICE_OK);
  ASSERT_NE(comp_b[0].img_buffer, nullptr);
  EXPECT_EQ(xyz_b[0].snapshot_generation, generation_a);
  EXPECT_EQ(std::memcmp(xyz_b[0].xyz_buffer, xyz_copy.data(), xyz_floats * sizeof(float)), 0);
  EXPECT_EQ(std::memcmp(comp_b[0].img_buffer, comp_copy.data(), rgb_bytes), 0);

  LUMICE_ReleaseResultFrame(frame_b);
  LUMICE_StopServer(s);
  LUMICE_DestroyServer(s);
}

// task-344 regression 2: connect JsonToConfig's Release-before-memset fix. Parsing two
// verbatim (i.e. the first parse's classes must not leak into the second). This test only
// verifies value semantics — removing the added Release call would still let the second
// parse pass (it just leaks the first allocation). Leak detection itself lives in the
// task's plan §6 valgrind cross-check, not here.

// task-342.3 Step 2: LUMICE_GetColorClassSignal (AC4 empty-arc detector).
TEST(RaypathColorApi, GetColorClassSignalBasic) {
  // MakeColorSimConfigJson: class0 = red match-all (always fires),
  //                        class1 = green {entry_exit min_len>=3} (subset that fires for prism).
  // Both should report signal=1 after sim drains.
  LUMICE_ServerConfig sc{};
  sc.num_workers = 1;
  sc.sim_seed = 12345u;
  LUMICE_Server* s = LUMICE_CreateServerEx(&sc);
  ASSERT_NE(s, nullptr);
  ASSERT_EQ(CommitJsonConfig(s, MakeColorSimConfigJson().c_str()), LUMICE_OK);
  ASSERT_TRUE(WaitForIdle(s, 10000));

  // Trigger a snapshot so lane data is materialized (mirror the GUI polling contract).
  LUMICE_ResultFrame* frame = nullptr;
  ASSERT_EQ(LUMICE_AcquireResultFrame(s, &frame), LUMICE_OK);
  LUMICE_RenderResult composite[LUMICE_MAX_RENDER_RESULTS + 1]{};
  ASSERT_EQ(LUMICE_FrameGetComposite(frame, composite, LUMICE_MAX_RENDER_RESULTS), LUMICE_OK);
  LUMICE_ReleaseResultFrame(frame);

  int flags[2] = { -1, -1 };
  EXPECT_EQ(LUMICE_GetColorClassSignal(s, flags, 2), LUMICE_OK);
  EXPECT_EQ(flags[0], 1) << "class0 (match-all red) must have signal after sim";
  EXPECT_EQ(flags[1], 1) << "class1 (entry_exit min_len>=3) must have signal after sim";

  LUMICE_StopServer(s);
  LUMICE_DestroyServer(s);
}

TEST(RaypathColorApi, GetColorClassSignalEmptyClassReportsZero) {
  // A class whose predicate matches nothing (raypath referring to face IDs the crystal
  // doesn't have, e.g. large indices on a hex prism) must report signal=0.
  nlohmann::json rc;
  rc["mode"] = "dominant";
  nlohmann::json c0 = ColorClassJson({ 1.0f, 0.0f, 0.0f }, nlohmann::json::array({ ColorRefJson(0, 1) }));
  // class1: impossible raypath [99, 99] — face 99 does not exist on a hex prism.
  nlohmann::json r1 = ColorRefJson(0, 1);
  r1["type"] = "raypath";
  r1["raypath"] = nlohmann::json::array({ 99, 99 });
  nlohmann::json c1 = ColorClassJson({ 0.0f, 1.0f, 0.0f }, nlohmann::json::array({ r1 }));
  rc["classes"] = nlohmann::json::array({ c0, c1 });
  const std::string json = FullConfigWithRaypathColorJson(rc);

  LUMICE_ServerConfig sc{};
  sc.num_workers = 1;
  sc.sim_seed = 4321u;
  LUMICE_Server* s = LUMICE_CreateServerEx(&sc);
  ASSERT_NE(s, nullptr);
  ASSERT_EQ(CommitJsonConfig(s, json.c_str()), LUMICE_OK);
  ASSERT_TRUE(WaitForIdle(s, 10000));

  LUMICE_ResultFrame* frame = nullptr;
  ASSERT_EQ(LUMICE_AcquireResultFrame(s, &frame), LUMICE_OK);
  LUMICE_RenderResult composite[LUMICE_MAX_RENDER_RESULTS + 1]{};
  ASSERT_EQ(LUMICE_FrameGetComposite(frame, composite, LUMICE_MAX_RENDER_RESULTS), LUMICE_OK);
  LUMICE_ReleaseResultFrame(frame);

  int flags[2] = { -1, -1 };
  EXPECT_EQ(LUMICE_GetColorClassSignal(s, flags, 2), LUMICE_OK);
  EXPECT_EQ(flags[0], 1) << "class0 (match-all) must have signal";
  EXPECT_EQ(flags[1], 0) << "class1 (impossible raypath) must be empty";

  LUMICE_StopServer(s);
  LUMICE_DestroyServer(s);
}

TEST(RaypathColorApi, GetColorClassSignalCountMismatchRejected) {
  LUMICE_ServerConfig sc{};
  sc.num_workers = 1;
  LUMICE_Server* s = LUMICE_CreateServerEx(&sc);
  ASSERT_NE(s, nullptr);
  ASSERT_EQ(CommitJsonConfig(s, MakeColorSimConfigJson().c_str()), LUMICE_OK);
  ASSERT_TRUE(WaitForIdle(s, 10000));

  int one[1] = { -1 };
  EXPECT_EQ(LUMICE_GetColorClassSignal(s, one, 1), LUMICE_ERR_INVALID_CONFIG) << "active=2, count=1 must be rejected";
  int three[3] = { -1, -1, -1 };
  EXPECT_EQ(LUMICE_GetColorClassSignal(s, three, 3), LUMICE_ERR_INVALID_CONFIG) << "active=2, count=3 must be rejected";

  LUMICE_StopServer(s);
  LUMICE_DestroyServer(s);
}

TEST(RaypathColorApi, GetColorClassSignalNullAndZeroCount) {
  // Null server.
  int flags[2] = { -1, -1 };
  EXPECT_EQ(LUMICE_GetColorClassSignal(nullptr, flags, 2), LUMICE_ERR_NULL_ARG);

  LUMICE_ServerConfig sc{};
  sc.num_workers = 1;
  LUMICE_Server* s = LUMICE_CreateServerEx(&sc);
  ASSERT_NE(s, nullptr);

  // Zero color-classes committed (minimal config with no raypath_color).
  ASSERT_EQ(CommitJsonConfig(s, MakeMinimalConfigJson().c_str()), LUMICE_OK);
  // class_count=0 with any out_flags (including nullptr) must be OK no-op.
  EXPECT_EQ(LUMICE_GetColorClassSignal(s, nullptr, 0), LUMICE_OK);

  // Non-null server, positive count, but null out_flags → NULL_ARG.
  ASSERT_EQ(CommitJsonConfig(s, MakeColorSimConfigJson().c_str()), LUMICE_OK);
  ASSERT_TRUE(WaitForIdle(s, 10000));
  EXPECT_EQ(LUMICE_GetColorClassSignal(s, nullptr, 2), LUMICE_ERR_NULL_ARG);
  // Negative count → INVALID_VALUE.
  EXPECT_EQ(LUMICE_GetColorClassSignal(s, flags, -1), LUMICE_ERR_INVALID_VALUE);

  LUMICE_StopServer(s);
  LUMICE_DestroyServer(s);
}

// =============== EV Auto Anchor ===============
// These pin the C API forwarding layer only: that LUMICE_ComputeP99Y / LUMICE_ComputeEvAuto reach
// the core implementation with arguments in the right order and hand back its value unmodified.
// The algorithm's own propositions live in test_ev_anchor.cpp; a forward that silently swapped
// two int parameters or dropped the downsample factor would pass there and fail here.
TEST(EvAutoAnchorApi, ComputeP99YForwardsCoarsePathAndFallback) {
  // Same 4x4 / f=2 hand-computed sample as the core test: coarse bin sums {14,22,46,54},
  // P99 = 46 + 0.97 * (54 - 46) = 53.76, divided by f^2 = 4 -> 13.44.
  std::vector<float> y = { 1.0f, 2.0f,  3.0f,  4.0f,  5.0f,  6.0f,  7.0f,  8.0f,
                           9.0f, 10.0f, 11.0f, 12.0f, 13.0f, 14.0f, 15.0f, 16.0f };
  std::vector<float> xyz(4 * 4 * 3, 0.0f);
  for (size_t i = 0; i < y.size(); ++i) {
    xyz[i * 3 + 1] = y[i];
  }
  EXPECT_FLOAT_EQ(LUMICE_ComputeP99Y(xyz.data(), 4, 4, 2), 13.44f);

  // downsample_factor <= 1 takes the fine path: P99 over the 16 non-zero per-pixel Y values,
  // pos = 15 * 0.99 = 14.85 -> 15 + 0.85 * (16 - 15) = 15.85.
  EXPECT_FLOAT_EQ(LUMICE_ComputeP99Y(xyz.data(), 4, 4, 1), 15.85f);

  // A non-square buffer would come back wrong if the forward swapped width and height: an 8x2
  // image at f=2 gives 4x1 coarse bins, while 2x8 gives 1x4 — different bin sums, different P99.
  std::vector<float> wide(8 * 2 * 3, 0.0f);
  for (int i = 0; i < 16; ++i) {
    wide[static_cast<size_t>(i) * 3 + 1] = static_cast<float>(i + 1);
  }
  // Rows are 1..8 and 9..16; the four 2x2 bins sum to 1+2+9+10=22, 3+4+11+12=30, 38, 46.
  // pos = 2.97 -> 38 + 0.97 * (46 - 38) = 45.76, / 4 = 11.44.
  EXPECT_FLOAT_EQ(LUMICE_ComputeP99Y(wide.data(), 8, 2, 2), 11.44f);
}

TEST(EvAutoAnchorApi, ComputeEvAutoForwardsFormulaAndGuards) {
  // target_white=135 -> sRGB reverse transform; ev = log2(target_linear / (p99 / snapshot)).
  const float t = 135.0f / 255.0f;
  const float target_linear = std::pow((t + 0.055f) / 1.055f, 2.4f);
  const float expected = std::log2f(target_linear / (2.0e-3f / 4.0f));
  EXPECT_FLOAT_EQ(LUMICE_ComputeEvAuto(2.0e-3f, 4.0f, 135.0f), std::clamp(expected, -6.0f, 6.0f));

  // Guard branches return a hard 0 (the "no anchor yet" convention), not inf/NaN.
  EXPECT_FLOAT_EQ(LUMICE_ComputeEvAuto(2.0e-3f, 0.0f, 135.0f), 0.0f);
  EXPECT_FLOAT_EQ(LUMICE_ComputeEvAuto(0.0f, 4.0f, 135.0f), 0.0f);
}

// =================================================================================================
// Annotation anchors (LUMICE_ComputeAnnotationAnchors / _ReleaseAnnotationAnchors)
//
// The geometry itself is covered in test/unit-correctness/core/test_annotation_overlay.cpp and the
// cross-implementation agreement in test/unit-correctness/gui/
// test_annotation_overlay_gui_parity.cpp. What is asserted here is the ABI shape: argument
// validation, what a successful call actually fills in, and the acquire/release contract.
// =================================================================================================

namespace {

LUMICE_AnnotationRequest MakeAnnotationRequest(int w, int h) {
  LUMICE_AnnotationRequest req{};
  req.view.width = w;
  req.view.height = h;
  req.view.lens_type = LUMICE_LENS_TYPE_DUAL_FISHEYE_EQUAL_AREA;
  req.view.lens_fov = 180.0f;
  req.view.visible = LUMICE_VISIBLE_FULL;
  req.reference_dir[0] = 0.0f;
  req.reference_dir[1] = -1.0f;
  req.reference_dir[2] = 0.0f;
  req.horizon = 1;
  return req;
}

}  // namespace

TEST(AnnotationAnchorsApi, RejectsNullArguments) {
  LUMICE_AnnotationRequest req = MakeAnnotationRequest(64, 32);
  LUMICE_AnnotationAnchors out{};
  EXPECT_EQ(LUMICE_ComputeAnnotationAnchors(nullptr, &out), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_ComputeAnnotationAnchors(&req, nullptr), LUMICE_ERR_NULL_ARG);

  // A non-zero count with a NULL list is the shape a caller gets wrong by forgetting one line, so
  // it is an error rather than a silent "no lines".
  req.elevation_count = 3;
  req.elevation_deg = nullptr;
  EXPECT_EQ(LUMICE_ComputeAnnotationAnchors(&req, &out), LUMICE_ERR_NULL_ARG);
}

TEST(AnnotationAnchorsApi, ViewAcceptanceAcrossAnchorsAndProjections) {
  auto check = [](int lens, int visible, int w, int h, LUMICE_ErrorCode anchors, LUMICE_ErrorCode projections) {
    SCOPED_TRACE(::testing::Message() << lens << "/" << visible << " " << w << "x" << h);
    auto req = MakeAnnotationRequest(w, h);
    req.view.lens_type = lens;
    req.view.lens_fov = 60;
    req.view.visible = visible;
    LUMICE_AnnotationAnchors out{};
    const auto err = LUMICE_ComputeAnnotationAnchors(&req, &out);
    EXPECT_EQ(err, anchors);
    if (err == LUMICE_OK) {
      LUMICE_ReleaseAnnotationAnchors(&out);
    }
    int valid = 0;
    float dir[3]{}, x = 0, y = 0;
    EXPECT_EQ(LUMICE_UnprojectPixel(&req.view, 16, 8, dir, &valid), projections);
    EXPECT_EQ(LUMICE_ProjectDirection(&req.view, req.reference_dir, &x, &y, &valid), projections);
  };
  for (int id = 0; id < lumice::kLensCount; ++id) {
    for (int visible : { LUMICE_VISIBLE_UPPER, LUMICE_VISIBLE_LOWER, LUMICE_VISIBLE_FULL }) {
      check(id, visible, 32, 16, LUMICE_OK, LUMICE_OK);
    }
  }
  for (int id : { -1, lumice::kLensCount }) {
    check(id, LUMICE_VISIBLE_FULL, 32, 16, LUMICE_ERR_INVALID_VALUE, LUMICE_ERR_INVALID_VALUE);
  }
  for (int visible : { -1, 3 }) {
    check(LUMICE_LENS_LINEAR, visible, 32, 16, LUMICE_ERR_INVALID_VALUE, LUMICE_ERR_INVALID_VALUE);
  }
  for (int size : { 0, -1 }) {
    check(LUMICE_LENS_LINEAR, LUMICE_VISIBLE_FULL, size, 16, LUMICE_OK, LUMICE_ERR_INVALID_VALUE);
    check(LUMICE_LENS_LINEAR, LUMICE_VISIBLE_FULL, 32, size, LUMICE_OK, LUMICE_ERR_INVALID_VALUE);
  }
}

TEST(AnnotationAnchorsApi, RejectsOutOfRangeCounts) {
  const float angles[] = { 10.0f, 20.0f };
  LUMICE_AnnotationAnchors out{};

  LUMICE_AnnotationRequest negative = MakeAnnotationRequest(64, 32);
  negative.elevation_deg = angles;
  negative.elevation_count = -1;
  EXPECT_EQ(LUMICE_ComputeAnnotationAnchors(&negative, &out), LUMICE_ERR_INVALID_VALUE);

  LUMICE_AnnotationRequest too_many = MakeAnnotationRequest(64, 32);
  too_many.longitude_deg = angles;
  too_many.longitude_count = LUMICE_MAX_ANNOTATION_LINES + 1;
  EXPECT_EQ(LUMICE_ComputeAnnotationAnchors(&too_many, &out), LUMICE_ERR_INVALID_VALUE);

  LUMICE_AnnotationRequest too_many_circles = MakeAnnotationRequest(64, 32);
  too_many_circles.angular_dist_deg = angles;
  too_many_circles.angular_dist_count = LUMICE_MAX_ANNOTATION_CIRCLES + 1;
  EXPECT_EQ(LUMICE_ComputeAnnotationAnchors(&too_many_circles, &out), LUMICE_ERR_INVALID_VALUE);

  // v4.39: the axis-referenced circle list goes through the same validator with the same cap.
  LUMICE_AnnotationRequest too_many_view_circles = MakeAnnotationRequest(64, 32);
  too_many_view_circles.view_dist_deg = angles;
  too_many_view_circles.view_dist_count = LUMICE_MAX_ANNOTATION_CIRCLES + 1;
  EXPECT_EQ(LUMICE_ComputeAnnotationAnchors(&too_many_view_circles, &out), LUMICE_ERR_INVALID_VALUE);

  // A rejected call must leave nothing to release: `out` is still zero-initialized, so the
  // NULL-safe Release below is a no-op rather than a free of a wild pointer.
  EXPECT_EQ(out.storage, nullptr);
  LUMICE_ReleaseAnnotationAnchors(&out);
}

TEST(AnnotationAnchorsApi, FillsLabelsAndMarkers) {
  const float parallels[] = { -30.0f, 30.0f };
  const float meridians[] = { 0.0f, 90.0f, 180.0f, -90.0f };
  const float circles[] = { 22.0f };
  const float view_circles[] = { 30.0f, 60.0f };
  const int ids[] = { LUMICE_ANNOTATION_MARKER_ZENITH, LUMICE_ANNOTATION_MARKER_NADIR };

  LUMICE_AnnotationRequest req = MakeAnnotationRequest(128, 64);
  req.elevation_deg = parallels;
  req.elevation_count = 2;
  req.longitude_deg = meridians;
  req.longitude_count = 4;
  req.angular_dist_deg = circles;
  req.angular_dist_count = 1;
  req.view_dist_deg = view_circles;
  req.view_dist_count = 2;
  req.marker_ids = ids;
  req.marker_count = 2;

  LUMICE_AnnotationAnchors out{};
  ASSERT_EQ(LUMICE_ComputeAnnotationAnchors(&req, &out), LUMICE_OK);
  ASSERT_EQ(out.marker_count, 2);
  ASSERT_NE(out.marker_points, nullptr);
  EXPECT_TRUE(out.marker_points[0].valid) << "an all-sky view images the zenith";
  EXPECT_TRUE(out.marker_points[1].valid) << "and the nadir";
  ASSERT_GT(out.label_count, 0);
  ASSERT_NE(out.labels, nullptr);

  // Every family asked for is answered, each label lands inside the canvas, and each maps back to
  // the curve it came from — read through the C pointers, which is the ABI's job.
  bool saw[5] = { false, false, false, false, false };
  for (int i = 0; i < out.label_count; ++i) {
    const LUMICE_AnnotationLabel& l = out.labels[i];
    EXPECT_GE(l.px, 0.0f);
    EXPECT_LT(l.px, 128.0f);
    EXPECT_GE(l.py, 0.0f);
    EXPECT_LT(l.py, 64.0f);
    // NUL-terminated within the fixed buffer, which is what makes the field usable as a C string.
    EXPECT_LT(std::strlen(l.text), sizeof(l.text));
    if (l.kind < 0 || l.kind > 4) {
      ADD_FAILURE() << "label " << i << " carries an unknown kind " << l.kind;
      continue;
    }
    saw[l.kind] = true;
    if (l.kind == LUMICE_ANNOTATION_HORIZON) {
      EXPECT_EQ(l.index, -1);
    }
    if (l.kind == LUMICE_ANNOTATION_ELEVATION) {
      EXPECT_GE(l.index, 0);
      EXPECT_LT(l.index, 2);
      EXPECT_FLOAT_EQ(l.value_deg, parallels[l.index]);
    }
    if (l.kind == LUMICE_ANNOTATION_LONGITUDE) {
      EXPECT_GE(l.index, 0);
      EXPECT_LT(l.index, 4);
    }
    if (l.kind == LUMICE_ANNOTATION_ANGULAR_DIST) {
      EXPECT_EQ(l.index, 0);
      EXPECT_FLOAT_EQ(l.value_deg, 22.0f);
    }
    // The axis-referenced family indexes into ITS list, not the angular_dist one — the two lists
    // are different lengths here precisely so a label carrying the wrong list's index is caught.
    if (l.kind == LUMICE_ANNOTATION_VIEW_DIST) {
      EXPECT_GE(l.index, 0);
      EXPECT_LT(l.index, 2);
      if (l.index >= 0 && l.index < 2) {
        EXPECT_FLOAT_EQ(l.value_deg, view_circles[l.index]);
      }
    }
  }
  EXPECT_TRUE(saw[LUMICE_ANNOTATION_HORIZON]);
  EXPECT_TRUE(saw[LUMICE_ANNOTATION_ELEVATION]);
  EXPECT_TRUE(saw[LUMICE_ANNOTATION_LONGITUDE]);
  EXPECT_TRUE(saw[LUMICE_ANNOTATION_ANGULAR_DIST]);
  EXPECT_TRUE(saw[LUMICE_ANNOTATION_VIEW_DIST]);

  LUMICE_ReleaseAnnotationAnchors(&out);
  // Release nulls the whole view, so a caller reading the struct afterwards sees "nothing here"
  // rather than freed memory, and a second Release is a no-op instead of a double free.
  EXPECT_EQ(out.storage, nullptr);
  EXPECT_EQ(out.labels, nullptr);
  EXPECT_EQ(out.label_count, 0);
  EXPECT_EQ(out.marker_points, nullptr);
  EXPECT_EQ(out.marker_count, 0);
  LUMICE_ReleaseAnnotationAnchors(&out);
  LUMICE_ReleaseAnnotationAnchors(nullptr);
}

TEST(AnnotationAnchorsApi, OnlyRequestedFamiliesGetLabels) {
  LUMICE_AnnotationRequest req = MakeAnnotationRequest(64, 32);
  LUMICE_AnnotationAnchors out{};
  ASSERT_EQ(LUMICE_ComputeAnnotationAnchors(&req, &out), LUMICE_OK);
  ASSERT_GT(out.label_count, 0) << "the horizon was requested";
  for (int i = 0; i < out.label_count; ++i) {
    EXPECT_EQ(out.labels[i].kind, LUMICE_ANNOTATION_HORIZON) << "no other family was requested";
  }
  EXPECT_EQ(out.marker_points, nullptr) << "no markers requested, so no array";
  EXPECT_EQ(out.marker_count, 0);
  LUMICE_ReleaseAnnotationAnchors(&out);
}

// The marker list is the one place an int crosses into a C++ enum. Its validation is therefore
// load-bearing in a way the angle lists' is not: an unchecked id would not be rejected downstream,
// it would silently resolve to whatever ResolveMarkerDir's default branch answers, and the caller
// would get a plausible point for a marker it never asked for.
TEST(AnnotationAnchorsApi, RejectsMalformedMarkerLists) {
  const int ids[] = { LUMICE_ANNOTATION_MARKER_ZENITH, LUMICE_ANNOTATION_MARKER_SUN };
  LUMICE_AnnotationAnchors out{};

  LUMICE_AnnotationRequest negative_id = MakeAnnotationRequest(64, 32);
  const int negative_ids[] = { LUMICE_ANNOTATION_MARKER_ZENITH, -1 };
  negative_id.marker_ids = negative_ids;
  negative_id.marker_count = 2;
  EXPECT_EQ(LUMICE_ComputeAnnotationAnchors(&negative_id, &out), LUMICE_ERR_INVALID_VALUE);

  // MARKER_COUNT is the count, not the last id — the classic off-by-one at this boundary.
  LUMICE_AnnotationRequest past_end = MakeAnnotationRequest(64, 32);
  const int past_end_ids[] = { LUMICE_ANNOTATION_MARKER_COUNT };
  past_end.marker_ids = past_end_ids;
  past_end.marker_count = 1;
  EXPECT_EQ(LUMICE_ComputeAnnotationAnchors(&past_end, &out), LUMICE_ERR_INVALID_VALUE);

  LUMICE_AnnotationRequest negative_count = MakeAnnotationRequest(64, 32);
  negative_count.marker_ids = ids;
  negative_count.marker_count = -1;
  EXPECT_EQ(LUMICE_ComputeAnnotationAnchors(&negative_count, &out), LUMICE_ERR_INVALID_VALUE);

  LUMICE_AnnotationRequest too_many = MakeAnnotationRequest(64, 32);
  too_many.marker_ids = ids;
  too_many.marker_count = LUMICE_MAX_ANNOTATION_MARKERS + 1;
  EXPECT_EQ(LUMICE_ComputeAnnotationAnchors(&too_many, &out), LUMICE_ERR_INVALID_VALUE);

  LUMICE_AnnotationRequest null_list = MakeAnnotationRequest(64, 32);
  null_list.marker_ids = nullptr;
  null_list.marker_count = 2;
  EXPECT_EQ(LUMICE_ComputeAnnotationAnchors(&null_list, &out), LUMICE_ERR_NULL_ARG);

  EXPECT_EQ(out.storage, nullptr) << "a rejected call must leave nothing to release";
  LUMICE_ReleaseAnnotationAnchors(&out);
}

TEST(AnnotationAnchorsApi, MarkerPointsComeBackParallelToTheRequestedIds) {
  // Every id at once, so the array carries more than one distinct point and an implementation that
  // wrote the same value everywhere would show. A duplicate at the end pins "reported once each,
  // in request order" — the same id twice is two identical entries, not one.
  const int ids[] = { LUMICE_ANNOTATION_MARKER_ZENITH,    LUMICE_ANNOTATION_MARKER_NADIR,
                      LUMICE_ANNOTATION_MARKER_SUN,       LUMICE_ANNOTATION_MARKER_SUBSUN,
                      LUMICE_ANNOTATION_MARKER_ANTHELION, LUMICE_ANNOTATION_MARKER_ANTISOLAR,
                      LUMICE_ANNOTATION_MARKER_SUN };
  LUMICE_AnnotationRequest req = MakeAnnotationRequest(128, 128);
  req.marker_ids = ids;
  req.marker_count = static_cast<int>(sizeof(ids) / sizeof(ids[0]));
  req.reference_dir[0] = -0.6f;
  req.reference_dir[1] = -0.48f;
  req.reference_dir[2] = -0.64f;

  LUMICE_AnnotationAnchors out{};
  ASSERT_EQ(LUMICE_ComputeAnnotationAnchors(&req, &out), LUMICE_OK);
  ASSERT_EQ(out.marker_count, req.marker_count);
  ASSERT_NE(out.marker_points, nullptr);

  int valid_count = 0;
  for (int i = 0; i < out.marker_count; ++i) {
    if (out.marker_points[i].valid) {
      ++valid_count;
      EXPECT_TRUE(std::isfinite(out.marker_points[i].px)) << "i=" << i;
      EXPECT_TRUE(std::isfinite(out.marker_points[i].py)) << "i=" << i;
    }
  }
  EXPECT_GT(valid_count, 1) << "an all-sky view imaged at most one of six markers";
  // Distinct directions land on distinct points: the sun and its antipode cannot coincide.
  EXPECT_TRUE(out.marker_points[2].valid);
  EXPECT_TRUE(out.marker_points[5].valid);
  EXPECT_TRUE(out.marker_points[2].px != out.marker_points[5].px || out.marker_points[2].py != out.marker_points[5].py);
  // The duplicate is the same answer as its first occurrence.
  EXPECT_EQ(out.marker_points[6].valid, out.marker_points[2].valid);
  EXPECT_EQ(out.marker_points[6].px, out.marker_points[2].px);
  EXPECT_EQ(out.marker_points[6].py, out.marker_points[2].py);

  LUMICE_ReleaseAnnotationAnchors(&out);
  EXPECT_EQ(out.marker_points, nullptr) << "Release must not leave a view of freed memory";
  EXPECT_EQ(out.marker_count, 0);
}

TEST(AnnotationAnchorsApi, DegenerateViewIsAnEmptyResultNotAnError) {
  const int ids[] = { LUMICE_ANNOTATION_MARKER_ZENITH };
  LUMICE_AnnotationRequest req = MakeAnnotationRequest(0, 32);
  req.marker_ids = ids;
  req.marker_count = 1;
  LUMICE_AnnotationAnchors out{};
  ASSERT_EQ(LUMICE_ComputeAnnotationAnchors(&req, &out), LUMICE_OK);
  EXPECT_EQ(out.labels, nullptr);
  EXPECT_EQ(out.label_count, 0);
  EXPECT_EQ(out.marker_points, nullptr);
  EXPECT_EQ(out.marker_count, 0);
  // Still holds storage, and still has to be released — "empty" is a result, not a failure.
  EXPECT_NE(out.storage, nullptr);
  LUMICE_ReleaseAnnotationAnchors(&out);
}

TEST(AnnotationAnchorsApi, IsDeterministicAndCarriesNoCrossCallState) {
  const float parallels[] = { 15.0f, 45.0f };
  const int ids[] = { LUMICE_ANNOTATION_MARKER_ZENITH, LUMICE_ANNOTATION_MARKER_SUN };
  LUMICE_AnnotationRequest req = MakeAnnotationRequest(96, 48);
  req.view.lens_type = LUMICE_LENS_TYPE_FISHEYE_EQUAL_AREA;
  req.view.lens_fov = 90.0f;
  req.view.view_elevation = 60.0f;
  req.elevation_deg = parallels;
  req.elevation_count = 2;
  req.marker_ids = ids;
  req.marker_count = 2;

  LUMICE_AnnotationAnchors a{};
  LUMICE_AnnotationAnchors b{};
  ASSERT_EQ(LUMICE_ComputeAnnotationAnchors(&req, &a), LUMICE_OK);
  // Deliberately overlapping lifetimes: two live results must not share storage, which is what
  // makes the handle a per-call allocation rather than a cache.
  ASSERT_EQ(LUMICE_ComputeAnnotationAnchors(&req, &b), LUMICE_OK);
  EXPECT_NE(a.storage, b.storage);
  EXPECT_NE(a.labels, b.labels);

  ASSERT_EQ(a.label_count, b.label_count);
  ASSERT_GT(a.label_count, 0);
  for (int i = 0; i < a.label_count; ++i) {
    EXPECT_FLOAT_EQ(a.labels[i].px, b.labels[i].px);
    EXPECT_FLOAT_EQ(a.labels[i].py, b.labels[i].py);
    EXPECT_STREQ(a.labels[i].text, b.labels[i].text);
  }
  ASSERT_EQ(a.marker_count, b.marker_count);
  for (int i = 0; i < a.marker_count; ++i) {
    EXPECT_EQ(a.marker_points[i].valid, b.marker_points[i].valid);
    EXPECT_EQ(a.marker_points[i].px, b.marker_points[i].px);
    EXPECT_EQ(a.marker_points[i].py, b.marker_points[i].py);
  }

  // Releasing one must not disturb the other.
  LUMICE_ReleaseAnnotationAnchors(&a);
  EXPECT_NE(b.labels, nullptr);
  EXPECT_GT(b.label_count, 0);
  LUMICE_ReleaseAnnotationAnchors(&b);
}

// ---------------------------------------------------------------------------------------------
// Marker / sun-horizon DIRECTION queries — the "point the camera at it" half of the family, with
// no view, no lens and no canvas. The oracle below is the reflection rule written out longhand
// from the header's prose (subsun negates altitude, anthelion negates azimuth, antisolar both),
// deliberately NOT a second call into the same code path: an equivalence check against the
// implementation would pass just as happily with the sign convention inverted on both sides.
// ---------------------------------------------------------------------------------------------

namespace {

// The sun as this family means it: the direction light TRAVELS, so altitude = asin(-z).
std::array<float, 3> SunDirFor(float altitude_deg, float azimuth_deg) {
  const double alt = altitude_deg * 3.14159265358979323846 / 180.0;
  const double az = azimuth_deg * 3.14159265358979323846 / 180.0;
  return { static_cast<float>(-std::cos(alt) * std::cos(az)), static_cast<float>(-std::cos(alt) * std::sin(az)),
           static_cast<float>(-std::sin(alt)) };
}

void ExpectDirNear(const float got[3], const std::array<float, 3>& want, const char* what) {
  EXPECT_NEAR(got[0], want[0], 1e-5f) << what << " x";
  EXPECT_NEAR(got[1], want[1], 1e-5f) << what << " y";
  EXPECT_NEAR(got[2], want[2], 1e-5f) << what << " z";
}

}  // namespace

TEST(AnnotationMarkerDirectionApi, RejectsNullAndOutOfRangeIds) {
  const std::array<float, 3> sun = SunDirFor(20.0f, 0.0f);
  float out[3] = { 7.0f, 7.0f, 7.0f };

  EXPECT_EQ(LUMICE_ResolveAnnotationMarkerDirection(LUMICE_ANNOTATION_MARKER_SUN, nullptr, out), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_ResolveAnnotationMarkerDirection(LUMICE_ANNOTATION_MARKER_SUN, sun.data(), nullptr),
            LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_ResolveAnnotationMarkerDirection(-1, sun.data(), out), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_ResolveAnnotationMarkerDirection(LUMICE_ANNOTATION_MARKER_COUNT, sun.data(), out),
            LUMICE_ERR_INVALID_VALUE);
  // A rejected call leaves the caller's buffer alone rather than half-writing it. The distinction
  // matters because core's own ResolveMarkerDir answers a bad id with the zenith.
  EXPECT_EQ(out[0], 7.0f);
  EXPECT_EQ(out[1], 7.0f);
  EXPECT_EQ(out[2], 7.0f);
}

TEST(AnnotationMarkerDirectionApi, ResolvesEachIdByItsReflectionRule) {
  // Two altitudes, one of them below the horizon (a sun that has set still has a subsun and an
  // anthelion, and the camera can still be pointed at them), and a non-zero azimuth so a rule that
  // confuses "negate the azimuth" with "negate the altitude" cannot pass by symmetry.
  // One row per altitude, in a lambda rather than inline: a fatal assert in a loop body would
  // return out of the whole TEST and hide every altitude after the first failing one.
  const auto check_altitude = [](float alt) {
    const std::array<float, 3> sun = SunDirFor(alt, 37.0f);
    float out[3] = {};

    ASSERT_EQ(LUMICE_ResolveAnnotationMarkerDirection(LUMICE_ANNOTATION_MARKER_ZENITH, sun.data(), out), LUMICE_OK);
    ExpectDirNear(out, { 0.0f, 0.0f, -1.0f }, "zenith");  // altitude +90 => asin(-z) = +90

    ASSERT_EQ(LUMICE_ResolveAnnotationMarkerDirection(LUMICE_ANNOTATION_MARKER_NADIR, sun.data(), out), LUMICE_OK);
    ExpectDirNear(out, { 0.0f, 0.0f, 1.0f }, "nadir");

    ASSERT_EQ(LUMICE_ResolveAnnotationMarkerDirection(LUMICE_ANNOTATION_MARKER_SUN, sun.data(), out), LUMICE_OK);
    ExpectDirNear(out, sun, "sun");

    // Subsun: same azimuth, negated altitude — the horizontal part is untouched, z flips.
    ASSERT_EQ(LUMICE_ResolveAnnotationMarkerDirection(LUMICE_ANNOTATION_MARKER_SUBSUN, sun.data(), out), LUMICE_OK);
    ExpectDirNear(out, { sun[0], sun[1], -sun[2] }, "subsun");

    // Anthelion: opposite azimuth, SAME altitude — the horizontal part flips, z is untouched.
    ASSERT_EQ(LUMICE_ResolveAnnotationMarkerDirection(LUMICE_ANNOTATION_MARKER_ANTHELION, sun.data(), out), LUMICE_OK);
    ExpectDirNear(out, { -sun[0], -sun[1], sun[2] }, "anthelion");

    // Antisolar: the full antipode. Stated as a dot product because that is the relation a view
    // preset is judged by ("look 180 degrees away from the sun"), not as three negated components.
    ASSERT_EQ(LUMICE_ResolveAnnotationMarkerDirection(LUMICE_ANNOTATION_MARKER_ANTISOLAR, sun.data(), out), LUMICE_OK);
    const float dot = out[0] * sun[0] + out[1] * sun[1] + out[2] * sun[2];
    EXPECT_NEAR(dot, -1.0f, 1e-5f) << "antisolar at altitude " << alt;
  };
  check_altitude(23.0f);
  check_altitude(-12.0f);
}

TEST(AnnotationMarkerDirectionApi, NormalizesTheSunDirectionItIsGiven) {
  // The contract says sun_dir need not be a unit vector. Scaling it by 40 must change nothing, and
  // the result must still be unit length — a caller writing this straight into a dot-product test
  // has no other way to know.
  const std::array<float, 3> unit = SunDirFor(31.0f, -70.0f);
  const std::array<float, 3> scaled = { unit[0] * 40.0f, unit[1] * 40.0f, unit[2] * 40.0f };

  float from_unit[3] = {};
  float from_scaled[3] = {};
  ASSERT_EQ(LUMICE_ResolveAnnotationMarkerDirection(LUMICE_ANNOTATION_MARKER_SUBSUN, unit.data(), from_unit),
            LUMICE_OK);
  ASSERT_EQ(LUMICE_ResolveAnnotationMarkerDirection(LUMICE_ANNOTATION_MARKER_SUBSUN, scaled.data(), from_scaled),
            LUMICE_OK);
  ExpectDirNear(from_scaled, { from_unit[0], from_unit[1], from_unit[2] }, "subsun from a scaled sun_dir");
  const float len =
      std::sqrt(from_scaled[0] * from_scaled[0] + from_scaled[1] * from_scaled[1] + from_scaled[2] * from_scaled[2]);
  EXPECT_NEAR(len, 1.0f, 1e-5f);
}

TEST(SunHorizonDirectionApi, RejectsNullArguments) {
  const std::array<float, 3> sun = SunDirFor(10.0f, 0.0f);
  float out[3] = { 7.0f, 7.0f, 7.0f };
  EXPECT_EQ(LUMICE_ResolveSunHorizonDirection(nullptr, out), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_ResolveSunHorizonDirection(sun.data(), nullptr), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(out[0], 7.0f);
}

TEST(SunHorizonDirectionApi, KeepsTheSunsAzimuthAndZeroesItsAltitude) {
  const auto check_altitude = [](float alt) {
    const std::array<float, 3> sun = SunDirFor(alt, 118.0f);
    float out[3] = {};
    ASSERT_EQ(LUMICE_ResolveSunHorizonDirection(sun.data(), out), LUMICE_OK);

    EXPECT_NEAR(out[2], 0.0f, 1e-6f) << "altitude " << alt << " must come back at the horizon";
    EXPECT_NEAR(std::sqrt(out[0] * out[0] + out[1] * out[1]), 1.0f, 1e-5f);
    // Same azimuth as the sun: the two horizontal parts are parallel and point the SAME way, which
    // the cross-product-is-zero test alone would not distinguish from antiparallel.
    const float sun_h = std::sqrt(sun[0] * sun[0] + sun[1] * sun[1]);
    ASSERT_GT(sun_h, 1e-3f);
    EXPECT_NEAR(out[0], sun[0] / sun_h, 1e-5f);
    EXPECT_NEAR(out[1], sun[1] / sun_h, 1e-5f);
  };
  check_altitude(5.0f);
  check_altitude(62.0f);
  check_altitude(-40.0f);
}

TEST(SunHorizonDirectionApi, FallsBackToAFixedDirectionAtThePoles) {
  // At the pole the sun has no azimuth to carry down. The contract is a FIXED fallback, so the two
  // poles must answer identically — a nearest-neighbour rule would give them opposite azimuths,
  // since the float residue of cos() changes sign across +/-90.
  float up[3] = {};
  float down[3] = {};
  const std::array<float, 3> zenith_sun = { 0.0f, 0.0f, -1.0f };
  const std::array<float, 3> nadir_sun = { 0.0f, 0.0f, 1.0f };
  ASSERT_EQ(LUMICE_ResolveSunHorizonDirection(zenith_sun.data(), up), LUMICE_OK);
  ASSERT_EQ(LUMICE_ResolveSunHorizonDirection(nadir_sun.data(), down), LUMICE_OK);
  ExpectDirNear(up, { 1.0f, 0.0f, 0.0f }, "sun exactly at the zenith");
  ExpectDirNear(down, { 1.0f, 0.0f, 0.0f }, "sun exactly at the nadir");

  // Finite and unit-length everywhere through the degenerate band, which is what a view preset
  // needs: no NaN can reach a camera angle.
  const auto check_altitude = [](float alt) {
    const std::array<float, 3> sun = SunDirFor(alt, 45.0f);
    float out[3] = {};
    ASSERT_EQ(LUMICE_ResolveSunHorizonDirection(sun.data(), out), LUMICE_OK) << "altitude " << alt;
    EXPECT_TRUE(std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2])) << "altitude " << alt;
    EXPECT_NEAR(std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]), 1.0f, 1e-5f) << "altitude " << alt;
  };
  check_altitude(89.0f);
  check_altitude(89.9f);
  check_altitude(89.999f);
  check_altitude(90.0f);
}
