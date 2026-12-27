#ifndef LUMICE_ANALYTIC_LAMP_OUTLINE_HPP_
#define LUMICE_ANALYTIC_LAMP_OUTLINE_HPP_

// Where one path's light ends in the sky when it comes from a lamp nearby.
//
// Every crystal along a sight line sees the lamp in a direction of its own, so a path that draws a
// curve under the sun fills an area under a lamp. The area ends on lines of two sorts: folds, where
// its image turns back on itself, and images of the crystals for which the path itself ends.
//
// A state is the pair (u, e): u points from the crystal to the lamp, e up, both in the crystal
// frame. The orientation law restricts e alone. Let v(u) be the direction in which the eye sees the
// light, G = dv/du, w the part of v across u, and
//   K(u) = G w - det(G) w.
// A small turn t of the crystal can be made up by sliding it along the sight line, so that its image
// stays where it is, exactly when t.K(u) = 0. With one free angle the crystal turns about e only;
// with two also about an axis a fixed in it, and e.a is fixed. The lines are then
//   fold, one angle    e.K(u) = 0
//   fold, two angles   a.K(u) = 0 and e.K(u) = 0
//   end, one angle     b(u) = 0, b any condition that ends the path
//   end, two angles    b(u) = 0 and e in the plane of a and K x (G t), t tangent to b(u) = 0
//   corner, two angles two ends at the same u, any e the law allows
// None of this knows the lamp. It enters last, in closed form and through its altitude alone: the
// sight line, the way to the lamp and the vertical fix the distance, and the distance the azimuth.
//
// Lines for crystals right at the eye are not among these. They are the sun's own lines with the
// sun in the lamp's direction.

#include <array>
#include <vector>

#include "analytic/corridor_boundary.hpp"
#include "analytic/pose_curve.hpp"

namespace lumice::analytic {

// Adapted from GalliumBoride/Lumice 25fc27f345; derivation and limits:
// doc/raypath/lamp-outline.md.
// Finite numerical domain in observer-to-lamp distance units, not a physical range.
inline constexpr double kLampMaxDistanceRatio = 1000;

namespace lamp_detail {
// Correction may consume the coordinates only after every bisection completed.
// Callbacks also permit deterministic stop injection at the refinement boundary.
template <class Running, class Bisect, class Correct>
bool RefineSeed(const Running& running, const Bisect& bisect, const Correct& correct) {
  for (int i = 0; i < 20; ++i) {
    if (!running() || !bisect()) {
      return false;
    }
  }
  return running() && correct();
}

// Direction of the single-reflection slab covector, with its positive square factored out.
void ReflectionFoldDirection(const double normal[3], const double u[3], double out[3]);

struct DistanceRoots {
  std::array<double, 2> values{};  // k = observer/crystal distance divided by lamp/crystal distance
  int count = 0;                   // real algebraic slots; inadmissible slots contain NaN
  bool continuum = false;
};
// Solves the height equation, marking nonpositive / wrong-sign roots inadmissible.
DistanceRoots SolveDistance(double s, double z, double uv, double lamp_sine);
}  // namespace lamp_detail

enum class LampLineKind {
  kFold,
  kCorridorWall,
  kInternalTir,
  kEntryGrazing,
  kExitGrazing,
  kCorner,
  kInternalGrazing,  // only for unbounded faces: a finite face closes the corridor before it is grazed
};

// The directions the vertical can take in the crystal frame.
struct LampLaw {
  bool spins = false;  // two free angles: e.axis = cosine. One: e = axis.
  double axis[3]{};
  double cosine = 1;
  double sine = 0;  // retained independently: cosine can round to +/-1 near a pole
};

// The law of a manifold with a free azimuth and at most one more free angle that goes all the way
// round. False for any other.
bool LampLawOf(const PoseManifold& manifold, LampLaw* law);

struct LampNode {
  double sky[3]{};      // the direction the light is seen in
  double distance = 0;  // eye to crystal, where the eye to the lamp is 1
  double u[3]{};        // crystal to lamp, crystal frame
  double pose[9]{};     // crystal frame to world
};

struct LampLine {
  LampLineKind kind = LampLineKind::kFold;
  int step = -1;  // literal index in the sequence, for total reflection and grazing
  int face = -1;
  std::vector<LampNode> nodes;
};

struct LampOutlineOptions {
  int grid_n = 160;  // seeds are looked for on a square grid over the lit half of the sphere
  double max_step = 0.25 * math::kDegreeToRadD;     // along a line on the sphere
  double max_sky_step = 0.5 * math::kDegreeToRadD;  // between neighbours in the sky
  int max_evaluations = 4000000;                    // optical evaluations + distance placements, hard cap
  bool finite_faces = true;                         // false: faces without edges, so only the optics end a path
  const DiscoveryStop* stop = nullptr;
};

struct LampOutline {
  BoundaryStatus status = BoundaryStatus::kInvalidInput;
  std::vector<LampLine> lines;
  // Algebraic slab-operator collapse, with a sampled open witness. Not a small-image threshold.
  bool collapsed = false;
  int evaluations = 0;
  int placement_continua = 0;      // no isolated distance; omitted from the line output
  bool globally_complete = false;  // finite seeding never certifies global coverage
  int unresolved = 0;              // abandoned walks / known non-isolated folds; finite seeding can miss more
};

// `lamp` is the unit vector from the eye to the lamp, not within 1e-3 rad of the zenith or nadir.
// Tables and slots as for TraceCorridorBoundaries.
LampOutline TraceLampOutline(const FaceNormalTable& normals, const FacePolygonTable& polygons, const int* slots,
                             int slot_count, double refractive_index, const LampLaw& law, const double lamp[3],
                             const LampOutlineOptions& options = {});

}  // namespace lumice::analytic

#endif  // LUMICE_ANALYTIC_LAMP_OUTLINE_HPP_
