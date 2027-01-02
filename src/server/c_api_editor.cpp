// C API bridge for lumice_editor.h: the crystal-kind, axis-scalar, symmetry and raypath-text
// queries an editor asks without a server. LUMICE_GetCrystalMesh, the one editor function that
// needs the crystal sampler, lives in c_api_crystal_mesh.cpp. Registered at the scene layer.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "config/crystal_config.hpp"
#include "config/filter_config.hpp"
#include "config/raypath_validation.hpp"
#include "core/crystal.hpp"
#include "core/def.hpp"
#include "core/math.hpp"
#include "core/miller_wedge.hpp"
#include "include/lumice_editor.h"
#include "server/c_api_scene_internal.hpp"  // CrystalToJson
#include "util/logger.hpp"

namespace ns = lumice;

static nlohmann::json DistributionToJson(const LUMICE_Distribution& d) {
  if (d.type == LUMICE_DIST_NO_RANDOM) {
    return d.center;  // bare number; aligns with core Distribution::to_json for kNoRandom
  }
  nlohmann::json j;
  switch (d.type) {
    case LUMICE_DIST_UNIFORM:
      j["type"] = "uniform";
      break;
    case LUMICE_DIST_GAUSS:
      j["type"] = "gauss";
      break;
    case LUMICE_DIST_ZIGZAG:
      j["type"] = "zigzag";
      break;
    case LUMICE_DIST_LAPLACIAN:
      j["type"] = "laplacian";
      break;
    case LUMICE_DIST_GAUSS_LEGACY:
      j["type"] = "gauss_legacy";
      break;
    default:
      LOG_ERROR("Unknown LUMICE_Distribution.type: {}", d.type);
      j["type"] = "gauss";
      break;
  }
  j["mean"] = d.center;
  j["std"] = d.spread;
  return j;
}

static void WriteSyncGroupJson(nlohmann::json& shape_j, const int sync_group[LUMICE_SHAPE_SCALAR_COUNT],
                               ns::CrystalKind kind) {
  nlohmann::json sg = nlohmann::json::object();
  for (int slot = 0; slot < LUMICE_SHAPE_SCALAR_FACE_0; slot++) {
    // A null key means the slot does not apply to this type, so an inapplicable declaration never
    // reaches the wire in the first place.
    const char* key = ns::ShapeScalarSyncKeyName(kind, slot);
    if (key != nullptr && sync_group[slot] != 0) {
      sg[key] = sync_group[slot];
    }
  }
  bool any_face = false;
  for (int i = 0; i < 6; i++) {
    any_face = any_face || sync_group[LUMICE_SHAPE_SCALAR_FACE_0 + i] != 0;
  }
  const char* face_key = ns::ShapeScalarSyncKeyName(kind, LUMICE_SHAPE_SCALAR_FACE_0);
  if (any_face && face_key != nullptr) {
    // All six, zeros included — matching how face_distance itself serializes.
    sg[face_key] =
        std::vector<int>(sync_group + LUMICE_SHAPE_SCALAR_FACE_0, sync_group + LUMICE_SHAPE_SCALAR_FACE_0 + 6);
  }
  if (!sg.empty()) {
    shape_j["sync_group"] = sg;
  }
}

// Translate the stateless editor shape through the Core crystal schema.
nlohmann::json CrystalShapeToJson(const LUMICE_CrystalShape& cr) {
  nlohmann::json j;
  const auto kind = (cr.type == 0) ? ns::CrystalKind::kPrism : ns::CrystalKind::kPyramid;
  if (cr.type == 0) {
    j["type"] = "prism";
    j["shape"][ns::ShapeScalarSyncKeyName(kind, LUMICE_SHAPE_SCALAR_HEIGHT)] = DistributionToJson(cr.height);
  } else {
    j["type"] = "pyramid";
    j["shape"][ns::ShapeScalarSyncKeyName(kind, LUMICE_SHAPE_SCALAR_PRISM_H)] = DistributionToJson(cr.prism_h);
    j["shape"][ns::ShapeScalarSyncKeyName(kind, LUMICE_SHAPE_SCALAR_UPPER_H)] = DistributionToJson(cr.upper_h);
    j["shape"][ns::ShapeScalarSyncKeyName(kind, LUMICE_SHAPE_SCALAR_LOWER_H)] = DistributionToJson(cr.lower_h);
    j["shape"][ns::ShapeWedgeAngleKeyName(true)] = cr.upper_wedge_angle;
    j["shape"][ns::ShapeWedgeAngleKeyName(false)] = cr.lower_wedge_angle;
  }
  // face_distance: emit all 6 unconditionally (mirrors core crystal_config.cpp::to_json's
  // `j["face_distance"] = p.d_`). The "only when non-default" shortcut no longer fits now that
  // each element is a distribution (a NO_RANDOM 1.0 default vs a randomized 1.0 are different
  // wire forms), so always round-trip every element.
  nlohmann::json fd = nlohmann::json::array();
  for (int fi = 0; fi < 6; fi++) {
    fd.push_back(DistributionToJson(cr.face_distance[fi]));
  }
  j["shape"][ns::ShapeScalarSyncKeyName(kind, LUMICE_SHAPE_SCALAR_FACE_0)] = fd;
  // Only the keys applicable to this crystal type are emitted, so an inapplicable declaration
  // never reaches the wire in the first place (core's canonicalization zeroes such slots anyway,
  // as defense in depth).
  WriteSyncGroupJson(j["shape"], cr.sync_group, kind);
  return j;
}

// Symmetry queries additionally need the axis distributions.
nlohmann::json CrystalToJson(const LUMICE_CrystalShape& cr, int id) {
  nlohmann::json j = CrystalShapeToJson(cr);  // {"type","shape"} single-source translation
  j["id"] = id;
  j["axis"][ns::AxisScalarKeyName(ns::kAxisScalarZenith)] = DistributionToJson(cr.zenith);
  j["axis"][ns::AxisScalarKeyName(ns::kAxisScalarAzimuth)] = DistributionToJson(cr.azimuth);
  j["axis"][ns::AxisScalarKeyName(ns::kAxisScalarRoll)] = DistributionToJson(cr.roll);
  return j;
}


// =============== Crystal Kind ===============
// The three kind-taking predicates below share one shape, replacing the
// `(kind == PRISM) ? kPrism : kPyramid` ternary all three used to spell:
//
//   switch (kind) { case PRISM: …; case PYRAMID: …; }   // no `default:` label
//   <negative answer>                                    // out-of-contract value
//
// The missing `default:` is the point, not an omission. -Wswitch (in -Wall) fires at
// every one of these sites the moment LUMICE_CrystalKind gains a third enumerator, so
// an expansion cannot silently keep mapping the new kind onto Pyramid the way the
// ternary did. The trailing return then answers a value outside the enum — which no
// caller in this repo can produce (every one passes a literal or a ternary over the
// GUI's own two-valued CrystalType), and which C++ cannot even form without UB, but
// which a C caller passing an int can. Rejecting beats guessing "Pyramid" there.
int LUMICE_IsLegalFace(LUMICE_CrystalKind kind, int face) {
  switch (kind) {
    case LUMICE_CRYSTAL_PRISM:
      return ns::IsLegalFace(ns::CrystalKind::kPrism, face) ? 1 : 0;
    case LUMICE_CRYSTAL_PYRAMID:
      return ns::IsLegalFace(ns::CrystalKind::kPyramid, face) ? 1 : 0;
  }
  return 0;
}

int LUMICE_IsShapeScalarApplicable(LUMICE_CrystalKind kind, int slot) {
  switch (kind) {
    case LUMICE_CRYSTAL_PRISM:
      return ns::IsShapeScalarApplicable(ns::CrystalKind::kPrism, slot) ? 1 : 0;
    case LUMICE_CRYSTAL_PYRAMID:
      return ns::IsShapeScalarApplicable(ns::CrystalKind::kPyramid, slot) ? 1 : 0;
  }
  return 0;
}

const char* LUMICE_ShapeScalarSyncKeyName(LUMICE_CrystalKind kind, int slot) {
  switch (kind) {
    case LUMICE_CRYSTAL_PRISM:
      return ns::ShapeScalarSyncKeyName(ns::CrystalKind::kPrism, slot);
    case LUMICE_CRYSTAL_PYRAMID:
      return ns::ShapeScalarSyncKeyName(ns::CrystalKind::kPyramid, slot);
  }
  return nullptr;
}

const char* LUMICE_ShapeWedgeAngleKeyName(int upper) {
  return ns::ShapeWedgeAngleKeyName(upper != 0);
}

const char* LUMICE_ShapeIndicesKeyName(int upper) {
  return ns::ShapeIndicesKeyName(upper != 0);
}


// =============== Axis Scalars ===============
// The wire indices are passed straight through to core's, so they must BE core's. A silent
// mismatch would hand every caller a neighbouring key rather than an error.
static_assert(LUMICE_AXIS_SCALAR_ZENITH == ns::kAxisScalarZenith &&
                  LUMICE_AXIS_SCALAR_AZIMUTH == ns::kAxisScalarAzimuth &&
                  LUMICE_AXIS_SCALAR_ROLL == ns::kAxisScalarRoll && LUMICE_AXIS_SCALAR_COUNT == ns::kAxisScalarCount,
              "LUMICE_AXIS_SCALAR_* must mirror core's AxisScalar enum");

const char* LUMICE_AxisScalarKeyName(int slot) {
  return ns::AxisScalarKeyName(slot);
}

// LUMICE_DIST_* -> core's DistributionType for the three symmetry-applicability predicates below.
// Spelled as a switch rather than a cast: the header promises only that LUMICE_DIST_* stays
// self-consistent, not that it stays numerically equal to core's DistributionType. Every other
// wire-enum translation in this file (LUMICE_DIST_* above, LUMICE_LENS_TYPE_*) goes through an
// explicit switch for the same reason. False on an unrecognised value, which each caller answers
// with the negative, matching LUMICE_IsLegalFace / LUMICE_IsShapeScalarApplicable.
static bool WireDistType(int wire, ns::DistributionType* out) {
  switch (wire) {
    case LUMICE_DIST_NO_RANDOM:
      *out = ns::DistributionType::kNoRandom;
      return true;
    case LUMICE_DIST_UNIFORM:
      *out = ns::DistributionType::kUniform;
      return true;
    case LUMICE_DIST_GAUSS:
      *out = ns::DistributionType::kGaussian;
      return true;
    case LUMICE_DIST_ZIGZAG:
      *out = ns::DistributionType::kZigzag;
      return true;
    case LUMICE_DIST_LAPLACIAN:
      *out = ns::DistributionType::kLaplacian;
      return true;
    case LUMICE_DIST_GAUSS_LEGACY:
      *out = ns::DistributionType::kGaussianLegacy;
      return true;
    default:
      return false;
  }
}

int LUMICE_IsDApplicable(int azimuth_dist_type, float azimuth_full_range_deg, float roll_anchor_deg) {
  ns::DistributionType az_type{};
  if (!WireDistType(azimuth_dist_type, &az_type)) {
    return 0;
  }
  return ns::detail::IsDApplicableParams(az_type, azimuth_full_range_deg, roll_anchor_deg) ? 1 : 0;
}

int LUMICE_IsPApplicable(int roll_dist_type, float roll_full_range_deg) {
  ns::DistributionType roll_type{};
  if (!WireDistType(roll_dist_type, &roll_type)) {
    return 0;
  }
  return ns::detail::IsPApplicableParams(roll_type, roll_full_range_deg) ? 1 : 0;
}

int LUMICE_IsBApplicable(int azimuth_dist_type, float azimuth_full_range_deg, int zenith_dist_type,
                         float zenith_center_deg, float zenith_full_range_deg) {
  ns::DistributionType az_type{};
  ns::DistributionType zenith_type{};
  if (!WireDistType(azimuth_dist_type, &az_type) || !WireDistType(zenith_dist_type, &zenith_type)) {
    return 0;
  }
  // The wire speaks zenith, core's predicate latitude (= 90 - zenith) — the conversion core's own
  // axis from_json makes. The spread is a width and does not change.
  return ns::detail::IsBApplicableParams(az_type, azimuth_full_range_deg, zenith_type, 90.0f - zenith_center_deg,
                                         zenith_full_range_deg) ?
             1 :
             0;
}


LUMICE_ErrorCode LUMICE_GetCrystalSymmetry(const LUMICE_CrystalShape* crystal, LUMICE_CrystalSymmetry* out) {
  if (!crystal || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (crystal->type != 0 && crystal->type != 1) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  // The same wire -> core translation a committed scene takes (CrystalToJson, then core's
  // from_json, which also canonicalizes the sync groups), so the answer is about the crystal the
  // engine would build.
  ns::CrystalConfig config;
  try {
    config = CrystalToJson(*crystal, 0).get<ns::CrystalConfig>();
  } catch (...) {
    return LUMICE_ERR_INVALID_CONFIG;
  }
  const ns::GeometricSymmetry g =
      std::visit([](const auto& param) { return ns::DeriveGeometricSymmetry(param); }, config.param_);
  const auto d = ns::detail::DeriveDSymmetryParams(config.axis_);
  out->rotation_step = g.p_step;
  out->vertical_mirror_mask = g.d_valid_sigma_mask;
  out->horizontal_mirror = g.b_applicable ? 1 : 0;
  out->d_effective = ns::DMirrorActive(d.d_applicable, d.sigma_a, g) ? 1 : 0;
  // The one derivation the reductions read (crystal.cpp's DeriveSymmetryGating, kPhysical): P
  // acts in the analysis list's physical grouping iff the retained rotation set keeps a
  // non-identity element — the measure's roll periodicity and gluing half-turn intersected with
  // the shape's rotations. B when the ensemble admits it and the shape has the horizontal mirror.
  // Unlike the old inline roll-only probe, a pole-symmetric zenith over a locked roll reports
  // P (its 180° subgroup merges) — see lumice_api_version.h's ledger.
  const ns::SymmetryGating gating = ns::DeriveSymmetryGating(ns::SymmetrySemantics::kPhysical, g, config.axis_);
  out->p_effective = gating.p_retained.NonTrivial() ? 1 : 0;
  out->b_effective = (gating.b_applicable && g.b_applicable) ? 1 : 0;
  return LUMICE_OK;
}


int LUMICE_CouldCrystalHaveFace(const LUMICE_CrystalShape* crystal, int face) {
  if (!crystal || (crystal->type != 0 && crystal->type != 1) || face < 0 || face > 255) {
    return 1;
  }
  // The same wire -> core translation LUMICE_GetCrystalSymmetry takes.
  ns::CrystalConfig config;
  try {
    config = CrystalToJson(*crystal, 0).get<ns::CrystalConfig>();
  } catch (...) {
    return 1;
  }
  const auto fn = static_cast<ns::IdType>(face);
  return std::visit([fn](const auto& param) { return ns::CouldFaceExist(param, fn); }, config.param_) ? 1 : 0;
}

int LUMICE_CouldFilterMatchFace(const LUMICE_CrystalShape* crystal, int face, int symmetry) {
  if (!crystal || (crystal->type != 0 && crystal->type != 1) || face < 0 || face > 255) {
    return 1;
  }
  // The same wire -> core translation LUMICE_GetCrystalSymmetry takes.
  ns::CrystalConfig config;
  try {
    config = CrystalToJson(*crystal, 0).get<ns::CrystalConfig>();
  } catch (...) {
    return 1;
  }
  const auto fn = static_cast<ns::IdType>(face);
  const auto sym =
      static_cast<uint8_t>(symmetry & (ns::FilterConfig::kSymP | ns::FilterConfig::kSymB | ns::FilterConfig::kSymD));
  return std::visit([&](const auto& param) { return ns::CouldFilterMatchFace(param, config.axis_, fn, sym); },
                    config.param_) ?
             1 :
             0;
}


LUMICE_ErrorCode LUMICE_ExpandRaypathClass(const LUMICE_CrystalShape* crystal, const int* faces, int face_count,
                                           int symmetry, int semantics, int* out_faces, int* out_member_count) {
  if (!crystal || !faces || !out_faces || !out_member_count) {
    return LUMICE_ERR_NULL_ARG;
  }
  // Bounded by core's kMaxHits, not by its public spelling LUMICE_MAX_RAYPATH_SEGMENT_LEN: that
  // macro lives in lumice_engine.h, a layer above this bridge. The engine bridge pins the two equal
  // with a static_assert, so this is the same number, not a second opinion about it.
  if ((crystal->type != 0 && crystal->type != 1) || face_count < 1 || face_count > static_cast<int>(ns::kMaxHits) ||
      (semantics != LUMICE_SYMMETRY_SEMANTICS_LABEL && semantics != LUMICE_SYMMETRY_SEMANTICS_PHYSICAL)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  // The same wire -> core translation LUMICE_GetCrystalSymmetry takes.
  ns::CrystalConfig config;
  try {
    config = CrystalToJson(*crystal, 0).get<ns::CrystalConfig>();
  } catch (...) {
    return LUMICE_ERR_INVALID_CONFIG;
  }
  const ns::GeometricSymmetry shape =
      std::visit([](const auto& param) { return ns::DeriveGeometricSymmetry(param); }, config.param_);
  const ns::SymmetryGating gating = ns::DeriveSymmetryGating(
      semantics == LUMICE_SYMMETRY_SEMANTICS_LABEL ? ns::SymmetrySemantics::kLabel : ns::SymmetrySemantics::kPhysical,
      shape, config.axis_);
  const auto d = ns::detail::DeriveDSymmetryParams(config.axis_);
  // Hostile caller input is refused before the algebra: the element inventory's label action
  // answers an illegal face number with an unrecoverable invariant, so the faces are checked
  // against the crystal kind's own legal set here — the same boundary discipline the
  // local-class and interpretive-point faces apply at their entries.
  const ns::CrystalKind kind = std::holds_alternative<ns::PrismCrystalParam>(config.param_) ? ns::CrystalKind::kPrism :
                                                                                              ns::CrystalKind::kPyramid;
  for (int i = 0; i < face_count; ++i) {
    if (!ns::IsLegalFace(kind, faces[i])) {
      return LUMICE_ERR_INVALID_VALUE;
    }
  }
  std::vector<ns::IdType> rp;
  rp.reserve(static_cast<size_t>(face_count));
  for (int i = 0; i < face_count; ++i) {
    rp.push_back(static_cast<ns::IdType>(faces[i]));
  }
  const auto sym =
      static_cast<uint8_t>(symmetry & (ns::FilterConfig::kSymP | ns::FilterConfig::kSymB | ns::FilterConfig::kSymD));
  std::vector<std::vector<ns::IdType>> members;
  for (auto& m : ns::ExpandRaypathByPeriod(rp, sym, d.sigma_a, d.d_applicable, gating.p_retained, gating.b_applicable,
                                           ns::kHexagonalFnPeriod, gating.geom)) {
    if (std::find(members.begin(), members.end(), m) == members.end()) {
      members.push_back(std::move(m));
    }
  }
  // ExpandRaypathByPeriod yields at most 6 x 2 x 2 sequences; the cap is a guard, not a truncation.
  const size_t n = std::min(members.size(), static_cast<size_t>(LUMICE_MAX_RAYPATH_CLASS_MEMBERS));
  for (size_t k = 0; k < n; ++k) {
    for (int i = 0; i < face_count; ++i) {
      out_faces[k * static_cast<size_t>(face_count) + static_cast<size_t>(i)] = static_cast<int>(members[k][i]);
    }
  }
  *out_member_count = static_cast<int>(n);
  return LUMICE_OK;
}

static LUMICE_ErrorCode FindSkyMembers(const LUMICE_CrystalShape* crystal, const int* member_faces, int face_count,
                                       int member_count, int* out_representatives, double* mirror_matrices) {
  if (!crystal || !member_faces || !out_representatives) {
    return LUMICE_ERR_NULL_ARG;
  }
  if ((crystal->type != 0 && crystal->type != 1) || face_count < 1 || face_count > static_cast<int>(ns::kMaxHits) ||
      member_count < 1 || member_count > LUMICE_MAX_RAYPATH_CLASS_MEMBERS) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  ns::CrystalConfig config;
  try {
    config = CrystalToJson(*crystal, 0).get<ns::CrystalConfig>();
  } catch (...) {
    return LUMICE_ERR_INVALID_CONFIG;
  }
  const ns::CrystalKind kind = crystal->type == 0 ? ns::CrystalKind::kPrism : ns::CrystalKind::kPyramid;
  std::vector<std::vector<ns::IdType>> row;
  for (int m = 0; m < member_count; ++m) {
    std::vector<ns::IdType> word;
    for (int i = 0; i < face_count; ++i) {
      const int face = member_faces[m * face_count + i];
      if (!ns::IsLegalFace(kind, face)) {
        return LUMICE_ERR_INVALID_VALUE;
      }
      word.push_back(static_cast<ns::IdType>(face));
    }
    row.push_back(std::move(word));
  }
  const auto shape = std::visit([](const auto& param) { return ns::DeriveGeometricSymmetry(param); }, config.param_);
  auto elements = ns::DeriveRetainedElements(shape, config.axis_);
  elements.erase(
      std::remove_if(elements.begin(), elements.end(),
                     [&](const ns::CrystalElement& e) {
                       // A sky-map quotient requires exact captured parameters, not the
                       // geometric gate's tolerance-only symmetry. Preserve that refusal.
                       const auto same = [](const auto& a, const auto& b) {
                         return a.type == b.type && a.center == b.center && a.spread == b.spread;
                       };
                       for (int i = 0; i < 6; ++i) {
                         if (!same(crystal->face_distance[i], crystal->face_distance[e.ApplyToFace(3 + i) - 3])) {
                           return true;
                         }
                       }
                       return crystal->type == 1 && e.ApplyToFace(1) == 2 &&
                              (!same(crystal->upper_h, crystal->lower_h) ||
                               crystal->upper_wedge_angle != crystal->lower_wedge_angle);
                     }),
      elements.end());
  if (mirror_matrices) {
    // Retained elements form a subgroup: composing an improper carrier with a retained
    // proper rotation is already represented here. Match literal words, not orbit names.
    for (int m = 0; m < member_count; ++m) {
      out_representatives[m] = -1;
      std::fill_n(mirror_matrices + 9 * m, 9, 0.0);
      for (int s = 0; s < m && out_representatives[m] < 0; ++s) {
        for (const auto& e : elements) {
          if (!e.IsProper() && std::equal(row[s].begin(), row[s].end(), row[m].begin(),
                                          [&](ns::IdType a, ns::IdType b) { return e.ApplyToFace(a) == b; })) {
            out_representatives[m] = s;
            e.BodyMatrix(mirror_matrices + 9 * m);
            break;
          }
        }
      }
    }
    return LUMICE_OK;
  }
  elements.erase(
      std::remove_if(elements.begin(), elements.end(), [](const ns::CrystalElement& e) { return !e.IsProper(); }),
      elements.end());
  std::vector<int> representatives;
  for (const auto& word : row) {
    const auto canonical = ns::ReduceRaypathByPeriod(word, elements, ns::kHexagonalFnPeriod, row);
    representatives.push_back(static_cast<int>(std::find(row.begin(), row.end(), canonical) - row.begin()));
  }
  std::copy(representatives.begin(), representatives.end(), out_representatives);
  return LUMICE_OK;
}

LUMICE_ErrorCode LUMICE_GroupRaypathSkyMembers(const LUMICE_CrystalShape* crystal, const int* member_faces,
                                               int face_count, int member_count, int* out_representatives) {
  return FindSkyMembers(crystal, member_faces, face_count, member_count, out_representatives, nullptr);
}

LUMICE_ErrorCode LUMICE_FindRaypathSkyMirrors(const LUMICE_CrystalShape* crystal, const int* member_faces,
                                              int face_count, int member_count, int* out_mirror_source,
                                              double* out_mirror_matrices) {
  if (!out_mirror_matrices) {
    return LUMICE_ERR_NULL_ARG;
  }
  return FindSkyMembers(crystal, member_faces, face_count, member_count, out_mirror_source, out_mirror_matrices);
}

namespace {

static_assert(LUMICE_RAYPATH_EXPAND_COMMUTING == ns::kRaypathExpandCommuting &&
                  LUMICE_RAYPATH_EXPAND_PARALLEL_SUB == ns::kRaypathExpandParallelSub &&
                  LUMICE_MAX_EQUIVALENT_RAYPATHS == ns::kMaxEquivalentRaypaths,
              "operator expansion constants must match core");

LUMICE_ErrorCode OperatorCrystalConfig(const LUMICE_CrystalShape& crystal, ns::CrystalConfig* out) {
  if (crystal.type != 0 && crystal.type != 1) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  const auto valid_dist = [](const LUMICE_Distribution& d) {
    ns::DistributionType type{};
    return WireDistType(d.type, &type) && std::isfinite(d.center) && std::isfinite(d.spread) && d.spread >= 0;
  };
  if (!valid_dist(crystal.zenith) || !valid_dist(crystal.azimuth) || !valid_dist(crystal.roll) ||
      (crystal.type == 0 && !valid_dist(crystal.height)) ||
      (crystal.type == 1 &&
       (!valid_dist(crystal.prism_h) || !valid_dist(crystal.upper_h) || !valid_dist(crystal.lower_h) ||
        !std::isfinite(crystal.upper_wedge_angle) || !std::isfinite(crystal.lower_wedge_angle) ||
        crystal.upper_wedge_angle < 0 || crystal.upper_wedge_angle > 90 || crystal.lower_wedge_angle < 0 ||
        crystal.lower_wedge_angle > 90))) {
    return LUMICE_ERR_INVALID_CONFIG;
  }
  for (const auto& d : crystal.face_distance) {
    if (!valid_dist(d)) {
      return LUMICE_ERR_INVALID_CONFIG;
    }
  }
  try {
    *out = CrystalToJson(crystal, 0).get<ns::CrystalConfig>();
  } catch (...) {
    return LUMICE_ERR_INVALID_CONFIG;
  }
  return LUMICE_OK;
}

// Deliberately narrower than filter syntax: no wildcard or alternative denotes
// a literal word. Bound accumulation before it can overflow, even on long tokens.
bool OperatorLiteralPath(const char* text, ns::CrystalKind kind, std::vector<ns::IdType>* out) {
  out->clear();
  if (!text) {
    return false;
  }
  while (*text) {
    if (*text < '0' || *text > '9' || out->size() == ns::kMaxHits) {
      return false;
    }
    int face = 0;
    while (*text >= '0' && *text <= '9') {
      face = 10 * face + (*text++ - '0');
      if (face > 28) {
        return false;
      }
    }
    if (!ns::IsLegalFace(kind, face) || (!out->empty() && out->back() == face)) {
      return false;
    }
    out->push_back(static_cast<ns::IdType>(face));
    if (*text == '\0') {
      break;
    }
    if (*text++ != '-' || *text == '\0') {
      return false;
    }
  }
  return out->size() >= 2;
}

std::vector<std::string> OperatorPathTexts(const std::vector<std::vector<ns::IdType>>& paths) {
  std::vector<std::string> result;
  for (const auto& path : paths) {
    std::string text;
    for (auto face : path) {
      if (!text.empty()) {
        text += '-';
      }
      text += std::to_string(face);
    }
    result.push_back(std::move(text));
  }
  return result;
}

}  // namespace

LUMICE_ErrorCode LUMICE_ExpandEquivalentRaypathText(const LUMICE_CrystalShape* crystal, const char* text,
                                                    unsigned int flags, int filter_symmetry, char* out_json,
                                                    size_t json_buf_size, size_t* out_required_size) {
  if (!crystal || !text || !out_required_size) {
    return LUMICE_ERR_NULL_ARG;
  }
  if ((!out_json && json_buf_size != 0) ||
      (flags & ~(LUMICE_RAYPATH_EXPAND_COMMUTING | LUMICE_RAYPATH_EXPAND_PARALLEL_SUB)) != 0 ||
      (filter_symmetry & ~(ns::sym::kSymP | ns::sym::kSymB | ns::sym::kSymD)) != 0) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  ns::CrystalConfig config;
  if (const auto error = OperatorCrystalConfig(*crystal, &config); error != LUMICE_OK) {
    return error;
  }
  std::vector<ns::IdType> path;
  if (!OperatorLiteralPath(text, crystal->type == 0 ? ns::CrystalKind::kPrism : ns::CrystalKind::kPyramid, &path)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  const auto result = std::visit(
      [&](const auto& param) {
        return ns::ExpandOperatorEquivalentRaypaths(ns::OperatorRaypathGeometry(param), path, flags,
                                                    static_cast<uint8_t>(filter_symmetry), config.axis_,
                                                    ns::DeriveGeometricSymmetry(param));
      },
      config.param_);
  if (!result.valid) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  const nlohmann::ordered_json json{ { "commuting", OperatorPathTexts(result.commuting) },
                                     { "parallel_sub", OperatorPathTexts(result.parallel_sub) },
                                     { "covered_by_pbd", result.covered_by_pbd },
                                     { "overflow", result.overflow } };
  const std::string encoded = json.dump();
  *out_required_size = encoded.size() + 1;
  if (!out_json) {
    return LUMICE_OK;
  }
  if (json_buf_size < *out_required_size) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  std::memcpy(out_json, encoded.c_str(), *out_required_size);
  return LUMICE_OK;
}

LUMICE_ErrorCode LUMICE_GroupEquivalentRaypathTexts(const LUMICE_CrystalShape* crystal, const char* const* texts,
                                                    int count, int* out_group_ids) {
  if (!crystal || !texts || !out_group_ids) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (count < 0) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  ns::CrystalConfig config;
  if (const auto error = OperatorCrystalConfig(*crystal, &config); error != LUMICE_OK) {
    return error;
  }
  std::vector<std::vector<ns::IdType>> paths(static_cast<size_t>(count));
  const auto kind = crystal->type == 0 ? ns::CrystalKind::kPrism : ns::CrystalKind::kPyramid;
  for (int i = 0; i < count; ++i) {
    if (!OperatorLiteralPath(texts[i], kind, &paths[i])) {
      paths[i].clear();
    }
  }
  const auto geometry = std::visit([](const auto& param) { return ns::OperatorRaypathGeometry(param); }, config.param_);
  const auto groups = ns::GroupOperatorEquivalentRaypaths(geometry, paths);
  std::copy(groups.begin(), groups.end(), out_group_ids);
  return LUMICE_OK;
}

// =============== Raypath Validation ===============
LUMICE_ErrorCode LUMICE_ValidateRaypathText(const char* text, LUMICE_CrystalKind kind,
                                            LUMICE_RaypathValidationState* out_state, char* out_msg,
                                            size_t msg_buf_size) {
  if (!text || !out_state || !out_msg) {
    return LUMICE_ERR_NULL_ARG;
  }
  // Two-value enum: extend to switch+assert when CrystalKind expands.
  auto core_kind = (kind == LUMICE_CRYSTAL_PRISM) ? ns::CrystalKind::kPrism : ns::CrystalKind::kPyramid;
  auto r = ns::ValidateRaypathText(std::string(text), core_kind);
  switch (r.state) {
    case ns::RaypathValidation::kValid:
      *out_state = LUMICE_RAYPATH_VALID;
      break;
    case ns::RaypathValidation::kIncomplete:
      *out_state = LUMICE_RAYPATH_INCOMPLETE;
      break;
    case ns::RaypathValidation::kInvalid:
      *out_state = LUMICE_RAYPATH_INVALID;
      break;
    default:
      assert(false);
      *out_state = LUMICE_RAYPATH_INVALID;
      return LUMICE_ERR_UNKNOWN;
  }
  if (msg_buf_size > 0) {
    std::snprintf(out_msg, msg_buf_size, "%s", r.message.c_str());
  }
  return LUMICE_OK;
}

LUMICE_ErrorCode LUMICE_ConvertMillerIndexToWedgeAngle(int h, int k, int l, int provided_count,
                                                       LUMICE_MillerConversionState* out_state, float* out_angle_deg,
                                                       int* out_invalid_index) {
  if (!out_state || !out_angle_deg) {
    return LUMICE_ERR_NULL_ARG;
  }
  auto r = ns::ConvertMillerIndexToWedgeAngle(h, k, l, provided_count);
  switch (r.state) {
    case ns::MillerConversionState::kValid:
      *out_state = LUMICE_MILLER_VALID;
      break;
    case ns::MillerConversionState::kNoCone:
      *out_state = LUMICE_MILLER_NO_CONE;
      break;
    case ns::MillerConversionState::kIncomplete:
      *out_state = LUMICE_MILLER_INCOMPLETE;
      break;
    case ns::MillerConversionState::kInvalid:
      *out_state = LUMICE_MILLER_INVALID;
      break;
    default:
      assert(false);
      *out_state = LUMICE_MILLER_INVALID;
      return LUMICE_ERR_UNKNOWN;
  }
  *out_angle_deg = r.wedge_angle_deg;
  if (out_invalid_index) {
    *out_invalid_index = r.invalid_index;
  }
  return LUMICE_OK;
}
