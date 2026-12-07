#ifndef SRC_CORE_CRYSTAL_H_
#define SRC_CORE_CRYSTAL_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "core/crystal_kind.hpp"
#include "core/def.hpp"
#include "core/geo3d.hpp"
#include "core/random.hpp"

namespace lumice {

struct PrismCrystalParam;
struct PyramidCrystalParam;

/**
 * @brief Test whether @p face is a legal face number on the given crystal kind.
 *
 * Legal sets (matching the closed-form face-number tables in
 * geo3d_closedform.cpp):
 *   - kPrism:   {1, 2, 3, 4, 5, 6, 7, 8}
 *   - kPyramid: {1, 2, 3..8, 13..18, 23..28}
 *
 * Used by config/raypath_validation.cpp to enforce type-specific face-number
 * bounds before a raypath filter text is committed.
 *
 * @note The implementation deliberately enumerates all CrystalKind values and
 *       uses an unreachable/assert guard for unhandled kinds; new enum values
 *       must be added to the switch to avoid silent relaxation of validation.
 */
bool IsLegalFace(CrystalKind kind, int face);

/**
 * @brief Closed 2-manifold Euler-characteristic gate for a triangle mesh.
 *
 * Checks `V - E + F == 2` with `E = 3F/2` (each edge shared by exactly 2
 * triangles). This is a pure V/F predicate over an already-built mesh.
 *
 * @note It is no longer a factory gate. The closed-form representation decides
 *       validity while constructing (surviving contour corners >= 3, plus a
 *       non-degenerate height interval), so there is no "build a mesh, then
 *       check whether the build went wrong" step left to guard. What remains
 *       here is a test-only predicate for asserting the invariant against
 *       known inputs.
 *
 * @note Necessary but not sufficient: a self-intersecting mesh whose V/F
 *       counts happen to satisfy the Euler formula would pass. See
 *       doc/geometry/numerical-robustness.md for the argmax/relative-tolerance
 *       conventions this predicate follows.
 */
bool IsClosedTriMesh(size_t v, size_t f);

// Crystal's closed-form flat POD representation. Populated by the closed-form
// factory paths (CreatePrism / CreatePyramid, once relined onto
// ComputeClosedFormPrism / ComputeClosedFormPyramid — see plan Steps 2/3).
// `face_cnt == 0` sentinels "not populated" (custom-mesh path or
// default-constructed instance).
//
// Slot convention matches the corresponding ClosedFormXxxResult in
// core/geo3d_closedform.hpp:
//   - prism (face_cnt == 8):  slot 0/1 = basal (fn 1/2); slot 2+i = side (fn 3+i)
//   - pyramid (face_cnt == 20): slot 0/1 = basal; slot 2+i = prism side;
//     slot 8+i = upper cone (fn 13+i); slot 14+i = lower cone (fn 23+i).
//
// Max dims are dimensioned to the pyramid worst case. crystal.cpp carries a
// static_assert bridging these constants to the ClosedFormPyramid capacity so
// closed-form growth is caught at compile time, not silently truncated.
constexpr int kCrystalGeomMaxFaces = 20;
// Per-face CCW vertex capacity. The hexagonal pyramid/prism family's real worst
// case is 7 (measured: max present face_vtx_cnt over a 2M-sample fuzz spanning
// wide/negative/near-zero face distances + the known near-coincident-vertex
// inputs; basal ≤6-gon, cone faces inflate to 7 under irregular dist). 12 keeps
// a comfortable margin; the closed-form evaluator's AppendFaceVtx hard-aborts
// (never silently truncates) if a face ever exceeds kClosedFormPyramidMaxFaceVtx
// (== 12, kept in lockstep via the static_assert in crystal.cpp). This directly
// shrinks CrystalGeom's by-value copy cost (face_vtx dominates its footprint).
constexpr int kCrystalGeomMaxVtxPerFace = 12;

// The number of prism faces every crystal family this engine builds today has
// (6 sides, hexagonal): Crystal::fn_period_ for both prism and pyramid
// closed-form factories. It is the MODULUS of the prism face numbering (face
// 3+i, i in 0..5), not the crystal's rotational symmetry — a prism with
// face_distance [1, 1.2, 1, 1.2, 1, 1.2] still has six faces but only a
// three-fold axis. Which rotations and mirrors a crystal's shape really admits
// is GeometricSymmetry below.
constexpr int kHexagonalFnPeriod = 6;

// Which part of the hexagonal prism's D6h symmetry a crystal's SHAPE actually has — the geometric
// half of "may these two face sequences be merged under P/B/D". The request (FilterConfig::kSym*)
// and the orientation-ensemble conditions (detail::DeriveDSymmetryParams) are the other halves; a
// symmetry element takes part in a reduction only when all of them allow it. Deciding it from the
// requested bits alone merges raypaths that are not equivalent: on face_distance
// [1, 1.2, 1, 1.2, 1, 1.2] a 60° rotation swaps a near face for a far one, and P used to fold two
// rows 2.4× apart in energy into one.
//
// It describes the crystal ENSEMBLE a config draws from, not one drawn instance (see
// DeriveGeometricSymmetry): a prism whose six face distances are drawn i.i.d. is rotation-symmetric
// as an ensemble although no single draw is, and every consumer reduces over the ensemble.
//
// All three fields are produced together by DeriveGeometricSymmetry and must never be set one by
// one: a default-constructed value admits nothing (no reduction), which is the safe side.
struct GeometricSymmetry {
  // Smallest prism-face step k in {1, 2, 3, 6} such that rotating the faces by k maps the shape onto
  // itself; the P rotations allowed are the multiples of k. 1 = full six-fold, 6 = identity only.
  int p_step = kHexagonalFnPeriod;
  // Bit a (0..5) is set iff the vertical mirror sending prism face i to MirrorFaceIndex(i, a, 6)
  // maps the shape onto itself. D (whose mirror is sigma_a) is geometrically allowed iff bit sigma_a.
  uint8_t d_valid_sigma_mask = 0;
  // The horizontal mirror B (basal 1<->2, upper cone 13..18 <-> lower cone 23..28) maps the shape
  // onto itself. Always true for a prism; for a pyramid it needs matching cones.
  bool b_applicable = false;

  // Whether the shape admits the vertical mirror sigma_a (0..5); false for any other index.
  bool AllowsMirror(int sigma_a) const {
    return sigma_a >= 0 && sigma_a < kHexagonalFnPeriod && ((d_valid_sigma_mask >> sigma_a) & 1u) != 0;
  }

  bool operator==(const GeometricSymmetry& o) const {
    return p_step == o.p_step && d_valid_sigma_mask == o.d_valid_sigma_mask && b_applicable == o.b_applicable;
  }
  bool operator!=(const GeometricSymmetry& o) const { return !(*this == o); }
};

// Whether D acts on a crystal at all: the orientation ensemble's condition (d_applicable, from
// detail::DeriveDSymmetryParams) AND the shape admitting that ensemble's mirror sigma_a. The one
// place the two halves meet — the reductions (Crystal, detail::ReduceBuffer) and the C API's
// LUMICE_GetCrystalSymmetry (what the GUI's D hint reads) all ask this, so a hint cannot say D is
// live on a crystal the engine does not reduce under it.
inline bool DMirrorActive(bool d_applicable, int sigma_a, const GeometricSymmetry& g) {
  return d_applicable && g.AllowsMirror(sigma_a);
}

// The subset of the P rotations {Rz(k*60°) about the c-axis : k in 0..5} that the orientation
// ensemble's actual measure retains: bit k set iff the measure is invariant under right-Rz(k*60°).
// Bit 0 (the identity) is always set. The set is closed under composition (invariance under g^i
// and g^j implies invariance under g^(i+j)), so every derivation yields a SUBGROUP of Z6 — and
// Z6's subgroups are exactly the multiples of one step in {1, 2, 3, 6}, which is the form the
// reductions consume: the P modulus is GeneratorStep(), so a retained {0, 3} (the gluing lemma's
// half-turn) merges rotations in 180° strides where a Full() set merges all six.
struct PRotationSet {
  uint8_t bits = 0x01;

  static constexpr PRotationSet Full() { return { 0x3F }; }
  static constexpr PRotationSet Identity() { return { 0x01 }; }
  // The subgroup generated by `step` (the multiples of step); step must divide 6, so step 6 is
  // the identity.
  static constexpr PRotationSet FromStep(int step) {
    uint8_t b = 0x01;
    for (int k = step; k > 0 && k < 6; k += step) {
      b = static_cast<uint8_t>(b | (1u << k));
    }
    return { b };
  }

  void Keep(int k) { bits = static_cast<uint8_t>(bits | (1u << k)); }
  bool Keeps(int k) const { return ((bits >> k) & 1u) != 0; }
  // The generating step of the subgroup: the gcd of the set bit positions, with the identity-only
  // set {0} spelled 6 and the full set spelled 1.
  int GeneratorStep() const;
  // Whether any non-identity rotation survives, i.e. whether P merges anything at all.
  bool NonTrivial() const { return *this != Identity(); }
  bool operator==(const PRotationSet& o) const { return bits == o.bits; }
  bool operator!=(const PRotationSet& o) const { return bits != o.bits; }
};

// The full D6h: what every regular hexagonal prism and symmetric pyramid has. Named so that a
// caller that means the full group says so instead of relying on a default.
constexpr GeometricSymmetry kFullHexagonalSymmetry{ 1, 0x3F, true };

// Image of prism face i (0-based, i.e. face number 3+i) under the vertical mirror sigma_a, over a
// face numbering of `period` faces. The one formula every σ-mirror site uses (Crystal's reduction and
// expansion, detail::ReduceBuffer, DeriveGeometricSymmetry's mirror test).
constexpr int MirrorFaceIndex(int i, int sigma_a, int period) {
  return ((sigma_a - i) % period + period) % period;
}

// The single authority for GeometricSymmetry: whether the joint distribution of the config's shape
// scalars (heights, the six face distances; sync groups included — a group's members all take its
// leader's draw) is invariant under each prism-face rotation / vertical mirror, and under swapping
// the upper and lower cones. For a config whose scalars are all kNoRandom this is plain value
// equality, at the closed-form geometry's relative tolerance. Consumed by MakeCrystal (stamped on
// every drawn instance), Crystal::CreatePrism / CreatePyramid (their values wrapped as kNoRandom),
// and the server's read-time histogram reduction, which holds only the config (a CrystalParam
// variant: std::visit onto these two overloads).
GeometricSymmetry DeriveGeometricSymmetry(const PrismCrystalParam& param);
GeometricSymmetry DeriveGeometricSymmetry(const PyramidCrystalParam& param);

// Whether face number `face` can bound a crystal this config draws — false only when it is certain
// that NO draw has that face, e.g. a prism face whose face_distance pushes it past its neighbours'
// corner ([2, 1, 2, 1, 2, 1] leaves faces 3, 5 and 7 zero-wide). A filter naming such a face can
// never match through it, whatever its symmetry: the shape's own symmetries map absent faces onto
// absent faces. This is a diagnostic, and it answers true whenever it cannot be sure:
//   * every shape scalar must be kNoRandom or kUniform (a bounded, exactly known support); any
//     other type answers true;
//   * the shape is evaluated once, by the closed-form geometry, at the corner of the scalars'
//     support most favourable to the face: its own distance at its minimum, every other distance
//     at its maximum, the cone heights at their maximum — except the one whose basal face is asked
//     about, at its minimum (a full cone reaches its apex and cuts that basal face away);
//   * sync groups are ignored — pinning shared draws together could only rule out more corners,
//     so the answer can err toward "exists" but never toward "absent".
// A face number not legal for the crystal kind answers true (legality is checked elsewhere).
bool CouldFaceExist(const PrismCrystalParam& param, IdType face);
bool CouldFaceExist(const PyramidCrystalParam& param, IdType face);

// Whether a filter naming `face` with P/B/D bits `symmetry` can match any ray through it on this
// crystal: CouldFaceExist for `face` OR for any face its label orbit reaches (LabelEquivalentFaces,
// with D's ensemble half from `axis`, as FilterSpec::Create derives it). A filter's P/B/D is a
// label equivalence, so "3-6, symmetry P" on face_distance [2, 1, 2, 1, 2, 1] matches through the
// present faces 4, 6 and 8 although faces 3, 5 and 7 have no area. The one rule behind the
// scene-parse warning and LUMICE_CouldFilterMatchFace.
bool CouldFilterMatchFace(const PrismCrystalParam& param, const AxisDistribution& axis, IdType face, uint8_t symmetry);
bool CouldFilterMatchFace(const PyramidCrystalParam& param, const AxisDistribution& axis, IdType face,
                          uint8_t symmetry);

struct CrystalGeom {
  int face_cnt = 0;
  // Plane coefficients (a, b, c, d) so a·x + b·y + c·z + d ≤ 0 is the bounded
  // half-space. Layout mirrors FillHexCrystalCoef's output.
  float plane_coef[kCrystalGeomMaxFaces * 4]{};
  // Unit outward normals per face slot.
  float face_normal[kCrystalGeomMaxFaces * 3]{};
  // Face-number constants (parametric, per IsLegalFace convention).
  int face_number[kCrystalGeomMaxFaces]{};
  // face_present[slot]: whether this slot bounds the body.
  bool face_present[kCrystalGeomMaxFaces]{};
  // Per-face CCW vertex count. 0 iff face_present[slot] is false.
  int face_vtx_cnt[kCrystalGeomMaxFaces]{};
  // Per-face CCW vertex coords, packed as (x, y, z) triples in
  // face_vtx[slot * kCrystalGeomMaxVtxPerFace * 3 + k * 3 + xyz].
  float face_vtx[kCrystalGeomMaxFaces * kCrystalGeomMaxVtxPerFace * 3]{};
};

constexpr unsigned int kRaypathExpandCommuting = 1u;
constexpr unsigned int kRaypathExpandParallelSub = 2u;
constexpr size_t kMaxEquivalentRaypaths = 64;

struct OperatorEquivalentRaypaths {
  bool valid = false;
  std::vector<std::vector<IdType>> commuting;
  std::vector<std::vector<IdType>> parallel_sub;
  // Flattened in commuting, then parallel_sub order; includes the original.
  std::vector<bool> covered_by_pbd;
  bool overflow = false;
};

// Geometry normals, including parametric slots with no area, are the authority.
// This is directional operator equivalence, not geometric/optical feasibility.
// L1-a uses commuting adjacent generators; L1-b substitutes parallel planes.
// Invalid input returns valid=false with empty arrays. Endpoints never change.
OperatorEquivalentRaypaths ExpandOperatorEquivalentRaypaths(const CrystalGeom& geometry,
                                                            const std::vector<IdType>& path, unsigned int flags,
                                                            uint8_t filter_symmetry, const AxisDistribution& axis,
                                                            const GeometricSymmetry& shape);

// Invalid rows receive -1. Other rows name the earliest matching representative,
// comparing row-major O(3) products pairwise at 1e-5, never quantized hash keys.
std::vector<int> GroupOperatorEquivalentRaypaths(const CrystalGeom& geometry,
                                                 const std::vector<std::vector<IdType>>& paths);

// Offsets/heights do not affect normals. These obtain the family's parametric
// normal slots from the production geometry with a nondegenerate reference body.
CrystalGeom OperatorRaypathGeometry(const PrismCrystalParam& param);
CrystalGeom OperatorRaypathGeometry(const PyramidCrystalParam& param);

enum class CrystalType {
  kUnknown,
  kPrism,
  kIrregularPrism,
  kPyramid_H3,    // NOLINT(readability-identifier-naming)
  kPyramid_I2H3,  // NOLINT(readability-identifier-naming)
  kPyramid_I4H3,  // NOLINT(readability-identifier-naming)
  kPyramid_A2H3,  // NOLINT(readability-identifier-naming)
  kIrregularPyramid,
  kPyramidStackHalf,
  kCubicPyramid,
  kCustom,
};


class Crystal;
using CrystalPtrS = std::shared_ptr<Crystal>;
using CrystalPtrU = std::unique_ptr<Crystal>;

/**
 * @brief Crystal geometry representation and operations
 * @details This class represents a crystal via its closed-form flat-POD geometry
 *          (`cf_geom_`: planes + face-present mask + per-face CCW corners) plus
 *          the polygon-face data derived from it (normals, plane distances, and
 *          face numbers for slab traversal). The class no longer stores a
 *          triangle mesh: entry-point sampling consumes `cf_geom_` corners
 *          directly, and the only triangulating consumer (C-API geometry export)
 *          builds a `Mesh` on demand via `detail::BuildMeshFromCfGeom`.
 */
class Crystal {
 public:
  /**
   * @brief Create a hexagonal prism crystal
   * @param h Height-to-diameter ratio (h/a), where h is the prism height and a is the base diameter
   * @return A Crystal object representing the prism
   * @note The crystal uses default face distances [1,1,1,1,1,1] for a regular hexagon
   */
  static Crystal CreatePrism(float h);

  /**
   * @brief Create a hexagonal prism crystal with custom face distances
   * @param h Height-to-diameter ratio (h/a)
   * @param fd Face distance array [d1, d2, d3, d4, d5, d6], optional. If nullptr, uses default [1,1,1,1,1,1]
   * @return A Crystal object representing the prism
   * @note Face distance is the ratio of actual face distance to a regular hexagon distance
   * @warning The fd array must contain exactly 6 elements if provided
   */
  static Crystal CreatePrism(float h, const float* fd);

  /**
   * @brief CreatePrism(h, fd) carrying a given geometric symmetry instead of deriving it from h/fd.
   * @note For MakeCrystal: a drawn instance must carry its ENSEMBLE's symmetry (see
   *       GeometricSymmetry), which its own drawn values almost never show.
   */
  static Crystal CreatePrism(float h, const float* fd, const GeometricSymmetry& ensemble_symmetry);

  /**
   * @brief Create a hexagonal pyramid crystal
   * @param h1 Upper pyramid segment relative height (h1/H1), range [0.0, 1.0]
   * @param h2 Prism segment height ratio (h2/a)
   * @param h3 Lower pyramid segment relative height (h3/H3), range [0.0, 1.0]
   * @return A Crystal object representing the pyramid
   * @note Uses default Miller indices [1,0,1] for both upper and lower pyramid segments
   */
  static Crystal CreatePyramid(float h1, float h2, float h3);

  /**
   * @brief Create a hexagonal pyramid crystal with wedge angles
   * @param upper_alpha Upper pyramid wedge angle in degrees (angle between pyramidal face and c-axis)
   * @param lower_alpha Lower pyramid wedge angle in degrees
   * @param h1 Upper pyramid segment relative height (h1/H1)
   * @param h2 Prism segment height ratio (h2/a)
   * @param h3 Lower pyramid segment relative height (h3/H3)
   * @param dist Face distance array [d1, d2, d3, d4, d5, d6], must not be nullptr
   * @return A Crystal object representing the pyramid
   * @note Wedge angles outside [0.1°, 89.9°] cause the corresponding pyramid segment to be skipped
   */
  static Crystal CreatePyramid(float upper_alpha, float lower_alpha,  // wedge angle (degrees)
                               float h1, float h2, float h3,          // height
                               const float* dist);                    // face distance

  /**
   * @brief The wedge-angle CreatePyramid carrying a given geometric symmetry; see the CreatePrism
   *        overload of the same shape.
   */
  static Crystal CreatePyramid(float upper_alpha, float lower_alpha,  // wedge angle (degrees)
                               float h1, float h2, float h3,          // height
                               const float* dist,                     // face distance
                               const GeometricSymmetry& ensemble_symmetry);

  /**
   * @brief Create a hexagonal pyramid crystal with wedge angles (default face distances)
   * @param upper_alpha Upper pyramid wedge angle in degrees
   * @param lower_alpha Lower pyramid wedge angle in degrees
   * @param h1 Upper pyramid segment relative height (h1/H1)
   * @param h2 Prism segment height ratio (h2/a)
   * @param h3 Lower pyramid segment relative height (h3/H3)
   * @return A Crystal object representing the pyramid
   */
  static Crystal CreatePyramid(float upper_alpha, float lower_alpha,  // wedge angle (degrees)
                               float h1, float h2, float h3);         // height

  /**
   * @brief Create a hexagonal pyramid crystal with custom Miller indices
   * @param upper_i1 Upper pyramid Miller index i1
   * @param upper_i4 Upper pyramid Miller index i4
   * @param lower_i1 Lower pyramid Miller index i1
   * @param lower_i4 Lower pyramid Miller index i4
   * @param h1 Upper pyramid segment relative height (h1/H1)
   * @param h2 Prism segment height ratio (h2/a)
   * @param h3 Lower pyramid segment relative height (h3/H3)
   * @param dist Face distance array [d1, d2, d3, d4, d5, d6], must not be nullptr
   * @return A Crystal object representing the pyramid
   * @note Miller indices represent (i1, 0, -i1, i4). If i1 == 0, the corresponding pyramid segment is skipped.
   */
  static Crystal CreatePyramid(int upper_i1, int upper_i4, int lower_i1, int lower_i4,  // Miller index
                               float h1, float h2, float h3,                            // height
                               const float* dist);                                      // face distance

  /**
   * @brief Default constructor
   * @note Creates an empty crystal: `CfGeom().face_cnt == 0`, no face slots
   *       present, `PolygonFaceCount() == 0`, null normal/distance tables,
   *       `FnPeriod() == -1`, `config_id_ == kInvalidId`.
   * @note This is NOT a placeholder-only state. `CreatePrism` / `CreatePyramid`
   *       return a bytewise-identical instance whenever the closed-form
   *       validity gate rejects their input, and `MakeCrystal` feeds that gate
   *       randomized height / face-distance draws — so a consumer holding a
   *       `Crystal` built through the normal factory path must treat "empty" as
   *       a reachable input rather than an impossible one. The state and that
   *       equivalence are pinned by the `EmptyCrystalContract` tests in
   *       test/unit-correctness/core/test_crystal.cpp.
   */
  Crystal();

  Crystal(const Crystal& other);
  Crystal(Crystal&& other) noexcept;
  ~Crystal() = default;

  Crystal& operator=(const Crystal& other);
  Crystal& operator=(Crystal&& other) noexcept;

  /**
   * @brief Get face number for a given polygon face index
   * @param poly_idx Polygon face index (0..PolygonFaceCount()-1)
   * @return Face number (for raypath symmetry); kInvalidId if @p poly_idx is out of range
   */
  IdType GetFn(IdType poly_idx) const;

  /**
   * @brief Get the face-number period used for symmetry reductions.
   * @return Period (typically 6 for hexagonal prism/pyramid); negative for custom crystals
   *         where symmetry reductions do not apply.
   */
  int FnPeriod() const { return fn_period_; }

  /**
   * @brief The subgroup of D6h this crystal's shape (ensemble) admits; see GeometricSymmetry.
   * @note Meaningless when FnPeriod() < 0 (no reduction applies at all).
   */
  const GeometricSymmetry& GeomSymmetry() const { return geom_symmetry_; }

  /**
   * @brief Reduce raypath using symmetry
   * @param rp Raypath (face index sequence)
   * @param symmetry Symmetry flags (P, B, D)
   * @return Reduced raypath
   *
   * Knows no orientation ensemble, so it assumes the conservative answer for every element:
   * D, P and B are all treated as not admitted by the ensemble (no reduction at all). A caller
   * that holds an axis distribution uses the full overload with detail::DeriveDSymmetryParams
   * and DeriveSymmetryGating.
   */
  std::vector<IdType> ReduceRaypath(const std::vector<IdType>& rp, uint8_t symmetry) const;

  /**
   * @brief Reduce raypath using symmetry with explicit D parameters
   * @param rp Raypath (face index sequence)
   * @param symmetry Symmetry flags (P, B, D)
   * @param sigma_a σ-mirror parameter (0..5); ignored when d_applicable=false
   * @param d_applicable Whether the orientation ensemble admits D (detail::IsDApplicable)
   * @param p_retained The P rotations the ensemble's measure retains (DeriveSymmetryGating)
   * @param b_applicable Whether the orientation ensemble admits B (detail::IsBApplicable)
   * @return Reduced raypath
   *
   * The ensemble halves are what DeriveSymmetryGating derives; the shape's halves are
   * GeomSymmetry(). An element acts only when the request, its ensemble half and the shape allow
   * it — for P the shape intersection is inside p_retained already (the derivation's), so the
   * rotation strides are p_retained.GeneratorStep().
   */
  std::vector<IdType> ReduceRaypath(const std::vector<IdType>& rp, uint8_t symmetry, int sigma_a, bool d_applicable,
                                    PRotationSet p_retained, bool b_applicable) const;
  // The reduction rule itself lives in the free function ReduceRaypathByPeriod below; this
  // member supplies the crystal's fn_period_ and GeomSymmetry() and nothing else.

  /**
   * @brief Expand raypath using symmetry
   * @param rp Raypath (face index sequence)
   * @param symmetry Symmetry flags (P, B, D)
   * @return Expanded raypaths (all symmetric variants)
   *
   * Same conservative ensemble assumption as the two-argument ReduceRaypath: nothing expands.
   */
  std::vector<std::vector<IdType>> ExpandRaypath(const std::vector<IdType>& rp, uint8_t symmetry) const;

  /**
   * @brief Expand raypath using symmetry with explicit D parameters
   * @param rp Raypath (face index sequence)
   * @param symmetry Symmetry flags (P, B, D)
   * @param sigma_a σ-mirror parameter (0..5); ignored when d_applicable=false
   * @param d_applicable Whether the orientation ensemble admits D (detail::IsDApplicable)
   * @param p_retained The P rotations the ensemble's measure retains (DeriveSymmetryGating)
   * @param b_applicable Whether the orientation ensemble admits B (detail::IsBApplicable)
   * @return Expanded raypaths (all symmetric variants)
   */
  std::vector<std::vector<IdType>> ExpandRaypath(const std::vector<IdType>& rp, uint8_t symmetry, int sigma_a,
                                                 bool d_applicable, PRotationSet p_retained, bool b_applicable) const;

  /**
   * @brief Get refractive index for a given wavelength
   * @param wl Wavelength in nanometers
   * @return Refractive index
   */
  float GetRefractiveIndex(float wl) const;

  size_t PolygonFaceCount() const;
  const float* GetPolygonFaceNormal() const;
  const float* GetPolygonFaceDist() const;

  // Closed-form flat POD accessor. Returns cf_geom_.face_cnt == 0 for a
  // default-constructed instance (including the degenerate-factory
  // short-circuit); > 0 for closed-form prism/pyramid crystals.
  const CrystalGeom& CfGeom() const { return cf_geom_; }

  IdType config_id_ = kInvalidId;

 private:
  // Populate poly_face_data_ (normals + plane distances) and poly_face_fn_
  // (per-polygon-face face number) directly from cf_geom_. The closed-form
  // output already carries the parametric face-number and per-slot presence;
  // there is nothing to reverse-engineer (no argmax reversal, no triangle
  // mesh). See crystal.cpp for the design rationale.
  void PopulateFromCfGeom();
  // Shared closed-form prism entry point behind both CreatePrism overloads.
  // Runs ComputeClosedFormPrism → 386.2 validity gate → CrystalGeom adapter →
  // fan-triangulation → PopulateFromCfGeom. Returns an empty crystal when the
  // gate rejects (matches the legacy RejectMalformed downstream contract).
  // `symmetry` null: derive GeometricSymmetry from h/dist themselves.
  static Crystal MakePrismClosedForm(float h, const float dist[6], const GeometricSymmetry* symmetry,
                                     const char* factory);

  // Same shape for the pyramid family, entered from the alpha overload
  // (Miller-index overload delegates through the alpha overload today, so this
  // single entry covers both public paths). Uses the direct-wedge closed-form
  // evaluator; the validity gate is "≥4 present face slots" (see
  // IsValidClosedFormPyramid in crystal.cpp).
  static Crystal MakePyramidClosedForm(float upper_alpha, float lower_alpha, float h1, float h2, float h3,
                                       const float dist[6], const GeometricSymmetry* symmetry, const char* factory);

  int fn_period_ = -1;  // for raypath symmetry
  // Set together with fn_period_ by the two closed-form factories, as a whole (derived, or the
  // ensemble's handed in by MakeCrystal); never field by field. Default admits nothing, which
  // no reduction reads anyway: every reduction path returns early on fn_period_ < 0 first.
  GeometricSymmetry geom_symmetry_{};

  // Polygon face data for per-plane intersection
  size_t poly_face_cnt_ = 0;
  std::unique_ptr<float[]> poly_face_data_;  // single allocation: n(3*cnt) + d(cnt)
  float* poly_face_n_ = nullptr;             // unit normals, 3 * poly_face_cnt_
  float* poly_face_d_ = nullptr;             // plane distances, poly_face_cnt_

  // Face-number per polygon face — direct parametric constant from
  // cf_geom_.face_number[slot], populated by PopulateFromCfGeom. Fully replaces
  // the previous "poly_face_tri_id_[poly] → fn_map_[tri]" two-hop reversal:
  // fn is now stored directly at its natural key (polygon face) rather than
  // reconstructed from an argmax-selected representative triangle.
  std::unique_ptr<IdType[]> poly_face_fn_;

  // Closed-form flat POD geometry. Populated by CreatePrism/CreatePyramid.
  // face_cnt == 0 for a default-constructed instance. Embedded by value (POD) —
  // copy/move ctors pick it up trivially via the member-wise path in the
  // initializer lists in crystal.cpp.
  CrystalGeom cf_geom_{};
};


// The raypath symmetry reduction — the ONE authority for the canonical form of a face sequence
// under a P/B/D bit set (FilterConfig::kSym*), stated over the face-number period rather than
// over a Crystal so a caller holding only the period can reduce without constructing one. The
// server's read-time histogram merge is that caller (server/raypath_histogram_consumer.hpp): it
// reduces recorded finest chains under whatever symmetry the reader asks for, long after the
// crystals of the run are gone. Crystal::ReduceRaypath forwards here with its own fn_period_ and
// GeomSymmetry().
//
// `fn_period` is the number of prism faces (6 for every crystal family the engine builds today —
// kHexagonalFnPeriod above); a negative period means "no symmetry defined" and the input is
// returned as is, as is the input under
// symmetry == FilterConfig::kSymNone. `sigma_a` and `d_applicable` are the axis-derived D
// parameters (detail::ComputeSigmaA / detail::IsDApplicable); `p_retained` and `b_applicable`
// are the orientation ensemble's P-rotation set and B condition (DeriveSymmetryGating's answer,
// already intersected with the shape where the set came from there) — the ensemble's halves.
// `geom` is the crystal's shape symmetry, the other half: P rotates only when the P bit is set
// and `p_retained` keeps a non-identity rotation; D is applied only when the D bit is set,
// d_applicable is true AND geom admits mirror sigma_a; B only when the B bit is set, b_applicable
// AND geom.b_applicable. The reduced element set is the request intersected with what the
// ensemble and the geometry allow — never more. This entry BUILDS that generator inventory and
// delegates to the element-set form below: one naming authority, the lexicographic minimum of
// rp's orbit (the bit-spelled closed form's byte contract is pinned by the three-encoding
// equivalence sweep in test_filter_spec.cpp; the buffer twin detail::ReduceBuffer and the device
// filter copy spell the same closed form for their frozen hot paths).
std::vector<IdType> ReduceRaypathByPeriod(const std::vector<IdType>& rp, uint8_t symmetry, int sigma_a,
                                          bool d_applicable, PRotationSet p_retained, bool b_applicable, int fn_period,
                                          const GeometricSymmetry& geom);

// The inverse view of ReduceRaypathByPeriod — every face sequence the same arguments fold onto
// `rp` (rp itself first; duplicates possible when an element fixes rp) — and the ONE expansion
// algorithm: Crystal::ExpandRaypath forwards here with its own fn_period_ and GeomSymmetry(), a
// caller that means the label regime passes DeriveSymmetryGating(SymmetrySemantics::kLabel, ...).
std::vector<std::vector<IdType>> ExpandRaypathByPeriod(const std::vector<IdType>& rp, uint8_t symmetry, int sigma_a,
                                                       bool d_applicable, PRotationSet p_retained, bool b_applicable,
                                                       int fn_period, const GeometricSymmetry& geom);

// The faces a filter's P/B/D (the SymmetrySemantics::kLabel regime) treats as equivalent to
// `face`, `face` first, each once: the orbit of the length-1 raypath {face} under
// ExpandRaypathByPeriod with the label gating, so it holds no permutation formula of its own.
// `sigma_a` / `d_applicable` are D's ensemble half (detail::DeriveDSymmetryParams).
std::vector<IdType> LabelEquivalentFaces(IdType face, uint8_t symmetry, int sigma_a, bool d_applicable);

// ---- the element algebra: one D6h group member, three views ---------------------------------
//
// The P/B/D bits and their per-bit gates (SymmetryGating above) name GENERATORS; a local class is
// an orbit under whole GROUP ELEMENTS, and the composite B·σ_a half-turn is one element no bit
// pattern names (its label action mixes D's prism reflection with B's basal/cone swap, and its
// pose compensation reflects roll and zenith where neither generator's does both). So the
// local-class algebra (doc/raypath/raypath-symmetry.md) is stated per element, and the element
// carries its three views together:
//   * the LABEL view — ApplyToFace, the face-number permutation the crystal-frame action
//     induces (the transported face number, same bands as the bit generators' actions);
//   * the MATRIX view — BodyMatrix, the crystal-frame orthogonal map itself (row-major, acting
//     on body-frame column vectors; det = +1 or −1 as IsProper says);
//   * the POSE/SKY views — for a PROPER element the compensation R·gᵀ keeps every world ray
//     segment-for-segment (the sibling member carries the same light at the SAME sky direction),
//     while an IMPROPER element needs the world mirror M whose plane contains the sun (the one
//     reflection fixing the incident light), sends world rays to their mirror images, and
//     therefore moves the sky point: σ_g = identity for proper, M for improper. CompensatedPose
//     and ElementFixesSkyDirection are those two views' closed forms.
// Every construction derives from one geometric fact — face 3's normal sits at crystal-frame
// azimuth 0 (kHexFaceCos[0] = 1), prism face 3+i at i·60°, the basal faces at ±z — and from the
// same phase tables the closed-form geometry uses, so the three views cannot drift apart: the
// tests pin ApplyToFace against the matrix acting on the closed-form normals.
struct CrystalElement {
  enum class Family : uint8_t {
    kIdentity,            // the trivial element
    kCAxisRotation,       // P_k: right-rotation Rz(k·60°) about the c-axis (proper)
    kHorizontalHalfTurn,  // H_a: 180° about the horizontal axis at azimuth a·30° = B·σ_a (proper)
    kVerticalMirror,      // σ_a: vertical mirror plane at azimuth a·30° (improper)
    kRotoMirror,          // S_k: σ_h·Rz(k·60°) (improper; k = 3 is the inversion)
  };
  Family family = Family::kIdentity;
  int index = 0;  // k or a; always 0..5 (kIdentity ignores it)

  bool IsProper() const;  // det = +1: the compensation stays in SO(3), the sky action is identity
  bool IsIdentity() const { return family == Family::kIdentity; }
  // The label view. `face` must be a legal face number (1, 2, 3..8, 13..18, 23..28 — the
  // IsLegalFace universe); anything else is an unrecoverable invariant.
  IdType ApplyToFace(IdType face) const;
  // The matrix view: the element's crystal-frame orthogonal map, det = IsProper() ? +1 : −1.
  void BodyMatrix(double out[9]) const;

  bool operator==(const CrystalElement& o) const { return family == o.family && index == o.index; }
  bool operator!=(const CrystalElement& o) const { return !(*this == o); }
};

// All 24 D6h elements, family-major in the fixed order identity, P_0..P_5, H_0..H_5, σ_0..σ_5,
// S_0..S_5 (P_0 IS the identity, so the list has no duplicate and 24 entries).
std::vector<CrystalElement> AllCrystalElements();

// The pose view: the compensated orientation R' that lets member gP realize member P's world
// rays — R·gᵀ for a proper element (same sky direction), M·R·gᵀ for an improper one, where M is
// the world vertical mirror at azimuth `sun_azimuth_rad` (the only world reflection that fixes
// the sun, hence the only one the mirrored scene may use). Row-major, like every pose on this
// chain. This is a matrix-level contract by design: the closed-form angle maps (az+180°,
// 180°−zen, −roll−60a for H_a and friends) hold in the canonical zenith interval and degenerate
// at the poles, while the matrix form is exact everywhere; consumers that need angles extract
// them from R' afterwards.
void CompensatedPose(const CrystalElement& element, const double pose[9], double sun_azimuth_rad, double out[9]);

// The sky view: whether the element's sky action σ_g fixes `direction` (a world unit vector —
// the sky point a member would have to carry light at). Always true for a proper element;
// otherwise `direction` must lie in the sun's vertical plane (azimuth ≡ sun azimuth or the
// antipode, or either pole, which every vertical plane contains). The 1e-12 band is the
// azimuth-wrap rounding allowance (sin(±π) and sin(±2π) round to ≤ 2.5e-16, a genuine off-plane
// azimuth of 1e-9 rad reads ≥ 1e-9·cos(altitude)), the same calibre the pose identities use.
bool ElementFixesSkyDirection(const CrystalElement& element, const double direction[3], double sun_azimuth_rad);

// ---- the per-element retention halves (the physical regime, per element) --------------------
//
// The per-bit gates (DeriveSymmetryGating's physical answer) are these two halves' PROJECTIONS:
// the old P answer is exactly the per-element P set under the shape intersection, the old B
// answer is S_0's, and the old D answer is σ_ComputeSigmaA's — the per-element set adds the
// composites (H_a) and the mirrors the anchor does not name without changing any old bit. Each
// element's measure condition decomposes along T_g's three angle slots onto the existing
// per-bit family predicates (raypath-elements.md §5): azimuth uniform where T_g shifts or
// reflects the azimuth (H_a, σ_a, S_k — P_k poses no azimuth condition), zenith symmetric
// about 90° where T_g reflects it (H_a, S_k), and a roll shift or reflection condition that is
// the roll half of P or of D's anchor respectively. The shape half reads the same
// GeometricSymmetry the per-bit gates read.

// The measure half: is the orientation ensemble's measure invariant under the element's pose
// compensation T_g? Closed-form per family, no sampling.
bool MeasureRetainsElement(const CrystalElement& element, const AxisDistribution& axis_dist);

// The shape half: does the crystal's shape (as an ensemble) map onto itself under the element?
bool ShapeAdmitsElement(const CrystalElement& element, const GeometricSymmetry& shape);

// The physical regime's per-element answer: the elements admitted by BOTH halves, in
// AllCrystalElements()' fixed order. This is the set a local class's orbit, naming and transport
// consume; the per-bit SymmetryGating stays the old consumers' authority and its projections are
// pinned equal to this set's per-family subsets.
std::vector<CrystalElement> DeriveRetainedElements(const GeometricSymmetry& shape, const AxisDistribution& axis_dist);

// The naming authority's element-set form — the ONE reduction the per-bit overload above
// delegates to as well: the lexicographic minimum of `rp`'s orbit under the given elements'
// label actions (the orbit IS the local class; the minimum is its representative). This form is
// what a local class consumes (an element set is not expressible as P/B/D bits).
// `fn_period < 0` or an empty element set returns `rp` unchanged.
std::vector<IdType> ReduceRaypathByPeriod(const std::vector<IdType>& rp, const std::vector<CrystalElement>& elements,
                                          int fn_period);

// The row-scoped form of the same authority: the orbit minimum CLAMPED to `row` — a partial-bit
// row's member list is a strict subset of the orbit, and the class (the issue's definition:
// "within the selected row's member range") lives inside that clamp. The local-class resolver
// calls exactly this; it owns only the sky-fixing selection, no naming rule of its own.
std::vector<IdType> ReduceRaypathByPeriod(const std::vector<IdType>& rp, const std::vector<CrystalElement>& elements,
                                          int fn_period, const std::vector<std::vector<IdType>>& row);

// The first element in AllCrystalElements()' fixed order whose label action maps `from` onto `to`
// face-for-face (same size, same band structure) AND whose sky action fixes `direction` — the
// same-sky-point carrier a correspondence such as the point face's density-ratio reference needs.
// A proper element's σ_g is the identity and fixes every direction; an improper one's σ_g is the
// sun's vertical mirror, which fixes `direction` exactly when the direction lies in that plane —
// so a mirror legally carries the correspondence when the clicked point sits in the sun's
// vertical plane, and is refused exactly when its sky action would move the point. False (out
// untouched) when no such element exists: the two sequences are not one group image at this sky
// point, and no transported pose corresponds them. Deterministic: the inventory's order is the
// tie-break, the same rule the local-class resolver's transport facts use.
bool FindLabelMappingElement(const std::vector<IdType>& from, const std::vector<IdType>& to, const double direction[3],
                             double sun_azimuth_rad, CrystalElement* out);

namespace detail {
// Internal — not part of public API.

// On-demand triangulation of a CrystalGeom: deduped 3D vertex pool + fixed-fan
// triangle indices, plus a per-triangle "which face slot it came from" table
// (len == mesh.GetTriangleCnt()). Fan rule (v0, v[i-1], v[i]) matches
// detail::BuildEntrySubTris and the T1 analytic oracle. This is the *only*
// triangulating path left; it is a pure function of cf_geom_, called on the
// cold path only (C-API geometry export + white-box tests), never in the
// MakeCrystal hot path.
struct BuiltMesh {
  Mesh mesh;
  std::vector<int> tri_face_slot;
};
BuiltMesh BuildMeshFromCfGeom(const CrystalGeom& g);

// Returns true if roll's anchor slot (Distribution::center, whatever the type calls it) is a
// multiple of 30° within FloatEqual precision.
bool IsRollAnchorAtMultipleOf30(float roll_anchor_deg);

// Returns true if roll_mean_deg is a multiple of 30° (within FloatEqual precision).
bool IsRollMeanAtMultipleOf30(const AxisDistribution& d);

// Compute σ-mirror parameter a (0..5) from roll_mean_deg.
// Formula: n = ((int)round(roll_mean / 30.0f) % 6 + 6) % 6; a = (6 - n) % 6.
int ComputeSigmaA(float roll_mean_deg);

// D applicability over the three raw quantities the rule actually reads, and nothing else:
// azimuth's distribution type, azimuth's full range in degrees, and roll's anchor slot in degrees.
// This is the owner; IsDApplicable(const AxisDistribution&) below is a projection onto it.
//
// Stated this way so a caller holding the fields but not an AxisDistribution can ask directly.
// That caller is the C API's LUMICE_IsDApplicable, added so the GUI stops carrying its own
// transcription of this rule — the copy in symmetry_ui.cpp had drifted to a 1e-3 tolerance against
// core's 1e-5, which on a 3.05e-5 azimuth-range residue made the checkbox say D was live while the
// engine had already dropped it. The alternative shape (a wrapper that fills a stand-in
// AxisDistribution and calls the struct form) would put "which fields are read" in a comment
// rather than in a signature, and nothing would catch it going stale.
bool IsDApplicableParams(DistributionType azimuth_type, float azimuth_full_range_deg, float roll_anchor_deg);

// Returns true if D symmetry is applicable for the given axis distribution.
// Requires azimuth full-360° uniform AND roll mean at a multiple of 30°.
bool IsDApplicable(const AxisDistribution& d);

// The two D-symmetry parameters every symmetry-reduction call site derives from an axis
// distribution, in the fixed order IsDApplicable() then (if applicable) ComputeSigmaA() —
// shared so FilterSpec::Create and MakeChainIdLayerContext cannot drift against each other.
struct DSymmetryParams {
  bool d_applicable = false;
  int sigma_a = 0;
};
DSymmetryParams DeriveDSymmetryParams(const AxisDistribution& d);

// The orientation-ensemble halves of P and B — the counterparts of IsDApplicable. A symmetry
// element may merge two face sequences only when the orientation ENSEMBLE maps each onto the
// other with equal weight; the shape admitting it (GeometricSymmetry) is necessary but not enough.
// These are the ensemble's halves, and are not GeometricSymmetry::b_applicable (the shape's half
// of B): an element acts only when the request, its ensemble condition and the shape all allow it.
//
// P (a 60° rotation about the c-axis) is a pure shift of the roll angle, so it holds iff roll's
// distribution is invariant under a 60° shift. Of this repo's DistributionTypes only a uniform
// over a full turn is — the same primitive IsDApplicableParams reads for azimuth, called directly
// rather than through AxisDistribution::IsRollRotationallySymmetric, which answers a different
// question (+180° invariance for the full-sphere fast path) that merely has the same answer today.
// Azimuth plays no part: a Parry arc's azimuth is uniform, its roll is locked, and 3-5 carries
// light while its 60° image 4-6 carries none.
//
// This is the physical P gating's SOURCE A (the roll density's own periodicity), stated at its
// Z6 extreme: the per-element derivation lives in DeriveSymmetryGating, which intersects the
// roll's retained rotations with the gluing lemma's half-turn (GluingRetainsHalfTurn below) and
// the shape's rotations into a PRotationSet. L1 and the C API's LUMICE_IsPApplicable keep asking
// the full-turn question, so the symbol and its answer stay exactly as they were.
bool IsPApplicableParams(DistributionType roll_type, float roll_full_range_deg);
bool IsPApplicable(const AxisDistribution& d);

// Source B of the physical P gating (the gluing lemma): the orientation measure's invariance under
// the 180° rotation, Rz(3*60°). A raw sample whose latitude crosses a pole is folded back with
// azimuth AND roll shifted by 180° (the LUT flip + ComposeAxisAngles' +π — the same rotation
// re-expressed in-chart), so an axis position's roll density is the weighted sum of the two
// pole-leaves' roll densities, one of them half-turned; when the two leaves carry equal weight the
// sum is 180°-periodic for ANY roll density. Equal weight holds iff
//   * azimuth is a full-turn uniform (otherwise the leaves' azimuth factors weight them
//     per-position), and
//   * the latitude density is symmetric about a pole (core latitude centre ±90°, the wire zenith
//     0°/180° pair) with non-degenerate support — and only a latitude path that actually folds can
//     glue at all, so the answer is derived from lat_path::SelectLatPath (kFullSphere and kNoRandom
//     never fold, kNoRandom least of all: a locked zenith feeds one leaf only). A zero-width
//     pole-centred family is that same locked-zenith physical state — every sample sits on the
//     pole, nothing ever crosses it — and is excluded like kNoRandom.
// Enumerated per DistributionType like IsBApplicableParams; kZigzag answers false until someone
// decides its tilt-90° case otherwise (conservative, a missed merge is safe, a wrong one is not).
bool GluingRetainsHalfTurn(const AxisDistribution& d);


// B (the horizontal mirror: basal 1<->2, upper cone <-> lower cone) relabels the same physical
// crystal with its c-axis reversed, i.e. orientation (zenith, azimuth) against
// (180° - zenith, azimuth + 180°). It holds iff the ensemble weighs the two equally, which this
// predicate accepts when BOTH:
//   * azimuth is invariant under a 180° shift — conservatively, uniform over a full turn. Not in
//     the first statement of the rule ("zenith symmetric about 90°"), and measured to matter: a
//     column (zenith 90°) with a Gaussian azimuth lights 3-2 at 1.98% and 3-1 at 0.00%;
//   * zenith is symmetric about 90°, i.e. core's latitude (= 90° - zenith) symmetric about 0°:
//     either a full-turn uniform (a random orientation, symmetric about every point), or a
//     distribution symmetric about its own centre (fixed value, uniform, Gaussian, Laplacian)
//     whose centre is 0°. kZigzag folds |A·sin + B| and is not symmetric about its tilt offset in
//     general, so it answers false; so does any type added later until someone decides otherwise.
// Roll plays no part. A plate (zenith 0°) fails: face 1 is always the one facing up.
// The arguments are the raw fields the rule reads, like IsDApplicableParams: `latitude_*` are
// core's latitude slot (centre = 90° - zenith), not the wire's zenith — the C API converts.
bool IsBApplicableParams(DistributionType azimuth_type, float azimuth_full_range_deg, DistributionType latitude_type,
                         float latitude_center_deg, float latitude_full_range_deg);
bool IsBApplicable(const AxisDistribution& d);
}  // namespace detail

// Which of the two symmetry regimes a P/B/D reduction means. There is no default and nothing is
// inferred from "was a shape / an ensemble passed": every call site names its regime, because the
// two used to share one implicit derivation, and narrowing it for one consumer silently changed the
// other.
//   * kLabel — what a FILTER's P/B/D means: a pure relabelling of the hexagonal face numbering.
//     P is the label C6 (period 6), B the label sigma_h (basal 1<->2, cone 13..18 <-> 23..28),
//     whatever the crystal's actual shape and orientation ensemble. On a low-symmetry shape this
//     can merge raypaths that are not physically equivalent; that is the user's stated intent when
//     they tick the box, and the GUI says so (LUMICE_GetCrystalSymmetry feeds that hint only).
//   * kPhysical — what the raypath-analysis panel's grouping means: one row is one physical class,
//     so an element merges only when the crystal's real GeometricSymmetry AND the orientation
//     ensemble (detail::IsPApplicable / IsBApplicable) both admit it.
// D is the same in both regimes (roll mean at a multiple of 30°, uniform full-turn azimuth): its
// ensemble half, detail::DeriveDSymmetryParams, is computed by every caller unconditionally and is
// deliberately not part of SymmetryGating. D's SHAPE half (d_valid_sigma_mask) is part of `geom`.
enum class SymmetrySemantics {
  kLabel,
  kPhysical,
};

// The (shape, P-measure, B-ensemble) triple a reduction gates on, besides D's ensemble half.
// `p_retained` is the physical regime's retained-rotation set: the measure's own periodicities
// (DeriveSymmetryGating intersects them with the shape's) — the label regime passes Full() and
// the reductions consume its GeneratorStep() as the P modulus.
//
// The struct carries the three frozen per-bit fields only. The same authority's EXACT layer — the
// per-element preservation answers, CLOSED UNDER COMPOSITION (the per-family predicates can miss a
// composite whose canonical form names no single anchor, e.g. σ_0·P_3 = σ_3 on a pole-folded axis)
// and sorted in AllCrystalElements()' fixed order — is not materialized on this struct: it is the
// directly callable DeriveRetainedElements(shape, axis) (kPhysical domain) / AllCrystalElements()
// (kLabel), evaluated by the consumers that actually read per-element answers.
struct SymmetryGating {
  GeometricSymmetry geom;
  PRotationSet p_retained;
  bool b_applicable;
};

// The one authority translating a SymmetrySemantics into the gating a reduction reads. kLabel
// ignores both `shape_geom` and `axis_dist` and answers the full D6h with P and B admitted;
// kPhysical answers `shape_geom` with the ensemble's retained P rotations and its B condition.
// One producer, two contracts: the per-bit fields keep the old consumers' exact frozen semantics
// (their approximation clauses included), the element derivations (DeriveRetainedElements /
// AllCrystalElements — the same inputs, evaluated by whoever reads per-element answers) answer
// exactly and conservatively — where the two disagree (a kZigzag roll's anchor-position vs its
// unproven reflection symmetry) the divergence is deliberate and documented in
// doc/raypath/raypath-elements.md.
SymmetryGating DeriveSymmetryGating(SymmetrySemantics semantics, const GeometricSymmetry& shape_geom,
                                    const AxisDistribution& axis_dist);


}  // namespace lumice

#endif  // SRC_CORE_CRYSTAL_H_
