#include "analytic/lamp_outline.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "analytic/caustic_internal.hpp"
#include "analytic/dp_field.hpp"
#include "analytic/euler_pose.hpp"
#include "analytic/path_chain.hpp"

namespace lumice::analytic {
namespace {

using J = Jet<3>;
using so3::Copy3;
using so3::Cross3;
using so3::Dot3;
using so3::Norm3;
constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
constexpr int kHalvings = 24;                           // a quarter of a degree down to roundoff
constexpr double kTraceStep = 0.01;                     // bound curvature error in spherical seed coverage
constexpr double kSameLine = 2e-4;                      // radians: a seed this near a traced line is on it
constexpr double kSameCorner = 1e-5;                    // radians
constexpr double kKinkAngle = 3 * math::kDegreeToRadD;  // more turn than this in one step is looked into
constexpr double kClear = 1e-9;                         // a margin below this is the edge of the domain itself
constexpr double kLatticeEdge = 1.05;                   // just past the grazing circle at 1


struct Feature {
  LampLineKind kind;
  int step;
  // A line on the edge of the path's domain is read this far inside, in radians. The exit direction
  // moves like the square root of that distance at the critical angle, hence the smaller step there.
  double inset;
};

// What a line needs to know at one direction of the lamp.
struct Reading {
  double u[3]{};
  double v[3]{};     // the direction the eye sees, crystal frame
  double turn[9]{};  // dv/du, row-major
  double fold[3]{};  // K(u)
  double overlap = 1;
  double clearance = 0;  // the smallest optical margin
  bool open = false;     // every optical condition holds
};
struct Point : Reading {
  double overlap_gradient[3]{};
  ChainInterfaceDiagnostics<J> faces;
};
struct Node {
  double u[3]{};
  double tangent[3]{};
  Reading at;         // `inset` away from u
  double along[3]{};  // the tangent there
};
struct Curve {
  std::vector<Node> nodes;
  bool closed = false;
  std::vector<bool> novel;  // interval ownership, before vertical and distance branches
};

// Projects x on the plane across the unit vector u and returns its length.
double Tangential(const double u[3], double x[3]) {
  const double part = Dot3(u, x);
  for (int i = 0; i < 3; ++i) {
    x[i] -= part * u[i];
  }
  return Norm3(x);
}

class Outline {
 public:
  Outline(const FaceNormalTable& normals, const FacePolygonTable& polygons, const int* slots, int count, double index,
          const LampLaw& law, const double lamp[3], const LampOutlineOptions& options, LampOutline& output)
      : normals_(normals), slots_(slots), last_(count - 1), index_(index), law_(law), options_(options),
        output_(output), corridor_(normals, polygons, slots, count), screen_(BuildFoldScreen(normals, slots, count)),
        critical_cos_(std::sqrt(1 - 1 / (index * index))), lamp_sine_(lamp[2]) {
    double unfolded[3];
    WorldToBody(screen_.fold_matrix, normals.normal[slots[count - 1]], unfolded);
    for (int i = 0; i < 3; ++i) {
      unfolded[i] += normals.normal[slots[0]][i];
    }
    exact_slab_ = Norm3(unfolded) <= 64 * std::numeric_limits<double>::epsilon();
    fixed_verticals_ = SlabFixesVerticals();
    const double flat = std::hypot(lamp[0], lamp[1]);
    ahead_[0] = lamp[0] / flat;
    ahead_[1] = lamp[1] / flat;
    Copy3(normals.normal[slots[0]], lattice_[2]);
    Across(lattice_[2], lattice_[0], lattice_[1]);
  }

  void Run() {
    if (!Running()) {
      return;
    }
    // A spin-invariant slab can have a two-dimensional critical set whose
    // one-dimensional image is not isolated by the scalar sphere contour.
    // Preserve the non-collapsed optics and explicitly report the unresolved fold.
    const bool degenerate_fold = law_.spins && exact_slab_ && !CollapsedOperator() && SlabAxis(law_.axis);
    output_.unresolved += degenerate_fold;
    std::vector<Feature> features{ { LampLineKind::kFold, -1, 0 }, { LampLineKind::kEntryGrazing, 0, 1e-6 } };
    if (!exact_slab_) {
      features.push_back({ LampLineKind::kExitGrazing, last_, 1e-9 });  // a slab's exit is its entry again
    }
    for (int step = 1; step < last_; ++step) {
      features.push_back({ LampLineKind::kInternalTir, step, 0 });
      if (!options_.finite_faces) {
        features.push_back({ LampLineKind::kInternalGrazing, step, 1e-7 });
      }
    }
    if (options_.finite_faces) {
      features.push_back({ LampLineKind::kCorridorWall, -1, 1e-7 });
    }
    if (!Scan(features)) {
      return;
    }
    for (size_t k = output_.collapsed || degenerate_fold ? 1 : 0; k < features.size() && Running(); ++k) {
      // A latitude TIR circle in an axial reflection slab has K cross M*t
      // parallel to the spin axis. Its projected envelope normal is identically
      // zero, not a direction to normalize from floating-point residuals.
      if (features[k].kind == LampLineKind::kInternalTir && AxialReflection() &&
          Dot3(normals_.normal[slots_[0]], normals_.normal[slots_[1]]) == 0) {
        ++output_.unresolved;
        continue;
      }
      Trace(features[k], values_[k]);
    }
    for (size_t k = 0; k < corners_.size() && Running(); ++k) {
      DrawCorner(corners_[k]);
    }
  }

 private:
  bool Running() {
    if (output_.status != BoundaryStatus::kSampled) {
      return false;
    }
    if (caustic_detail::CheckStop(options_.stop)) {
      output_.status =
          options_.stop->Why() == StopReason::kDeadline ? BoundaryStatus::kDeadline : BoundaryStatus::kCancelled;
      return false;
    }
    if (output_.evaluations >= options_.max_evaluations) {
      output_.status = BoundaryStatus::kBudget;
      return false;
    }
    return true;
  }

  static void Across(const double axis[3], double first[3], double second[3]) {
    const double pick[] = { std::fabs(axis[0]) < 0.6 ? 1.0 : 0.0, std::fabs(axis[0]) < 0.6 ? 0.0 : 1.0, 0 };
    Copy3(pick, first);
    Tangential(axis, first);
    so3::Normalize3(first);
    Cross3(axis, first, second);
  }

  Point Evaluate(const double direction[3]) {
    Point p;
    if (!Running()) {
      return p;
    }
    ++output_.evaluations;
    Copy3(direction, p.u);
    so3::Normalize3(p.u);
    const J pose[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    J incident[3], outgoing[3];
    for (int i = 0; i < 3; ++i) {
      incident[i] = -J::Variable(p.u[i], i);
    }
    double margins[kMaxFaceCount + 2];
    ChainDomain domain{ margins };
    p.open = TracePathChain<J, ChainEvaluation::kEvaluateAll>(normals_, slots_, last_ + 1, J(index_), incident, pose,
                                                              outgoing, nullptr, &domain, &p.faces,
                                                              exact_slab_ ? screen_.fold_matrix : nullptr);
    for (int i = 0; i < 3; ++i) {
      p.v[i] = -outgoing[i].a;
      for (int j = 0; j < 3; ++j) {
        p.turn[3 * i + j] = -outgoing[i].v[j];
      }
    }
    p.clearance = *std::min_element(margins, margins + domain.margin_count);
    double first[3], second[3], turned[2][3], area[3], across[3];
    Across(p.u, first, second);
    Turn(p, first, turned[0]);
    Turn(p, second, turned[1]);
    Cross3(turned[0], turned[1], area);
    const double determinant = Dot3(p.v, area);
    Copy3(p.v, across);
    Tangential(p.u, across);
    Turn(p, across, p.fold);
    for (int i = 0; i < 3; ++i) {
      p.fold[i] -= determinant * across[i];
    }
    if (exact_slab_ && last_ == 2) {
      // M=I-2nn^T: K=4(n.u)^2 (u-(n.u)n). The positive square
      // changes no fold zero or envelope plane; never subtract O(1) terms to obtain it.
      lamp_detail::ReflectionFoldDirection(normals_.normal[slots_[1]], p.u, p.fold);
    }
    if (options_.finite_faces) {
      const double body[] = { -p.u[0], -p.u[1], -p.u[2] };
      p.overlap = corridor_.OverlapMargin(body, index_, p.overlap_gradient);
      for (double& x : p.overlap_gradient) {
        x = -x;
      }
    }
    return p;
  }

  static void Turn(const Reading& p, const double x[3], double out[3]) {
    for (int i = 0; i < 3; ++i) {
      out[i] = Dot3(p.turn + 3 * i, x);
    }
  }

  // The fold condition as the sine of an angle, so that its zero has the same meaning everywhere.
  double Fold(const Reading& p) const {
    const double length = Norm3(p.fold);
    return length > 1e-12 ? Dot3(law_.axis, p.fold) / length : kNan;
  }

  double Value(const Feature& f, const Point& p) const {
    switch (f.kind) {
      case LampLineKind::kFold:
        return Fold(p);
      case LampLineKind::kCorridorWall:
        return p.overlap;
      case LampLineKind::kInternalTir:
        return -p.faces.discriminant[f.step].a;
      case LampLineKind::kExitGrazing:
        return p.faces.incidence[f.step].a - critical_cos_;  // the cosine keeps its sign, the root would not
      default:
        return p.faces.incidence[f.step].a;
    }
  }

  // Unit direction along the sphere in which the value grows, and how fast. Zero if there is none.
  double Rise(const Feature& f, const Point& p, double out[3]) {
    switch (f.kind) {
      case LampLineKind::kFold: {
        constexpr double kStep = 1e-6;
        double axes[2][3];
        Across(p.u, axes[0], axes[1]);
        out[0] = out[1] = out[2] = 0;
        for (const auto& axis : axes) {
          double side[2];
          for (int s = 0; s < 2; ++s) {
            const double sign = s == 0 ? -kStep : kStep;
            const double x[] = { p.u[0] + sign * axis[0], p.u[1] + sign * axis[1], p.u[2] + sign * axis[2] };
            side[s] = Fold(Evaluate(x));
          }
          for (int i = 0; i < 3; ++i) {
            out[i] += (side[1] - side[0]) / (2 * kStep) * axis[i];
          }
        }
        break;
      }
      case LampLineKind::kCorridorWall:
        Copy3(p.overlap_gradient, out);
        break;
      case LampLineKind::kInternalTir:
        for (int i = 0; i < 3; ++i) {
          out[i] = -p.faces.discriminant[f.step].v[i];
        }
        break;
      default:
        Copy3(p.faces.incidence[f.step].v, out);
    }
    const double length = Tangential(p.u, out);
    if (!(length > 1e-12) || !std::isfinite(length)) {
      return 0;
    }
    for (int i = 0; i < 3; ++i) {
      out[i] /= length;
    }
    return length;
  }

  bool Correct(const Feature& f, const double start[3], Node* out) {
    if (!Running()) {
      return false;
    }
    const double tolerance = f.kind == LampLineKind::kFold ? 1e-9 : 1e-12;
    double u[3], rise[3] = {};
    Copy3(start, u);
    so3::Normalize3(u);
    for (int i = 0; i < 12 && Running(); ++i) {
      const Point p = Evaluate(u);
      const double value = Value(f, p);
      const double slope = Rise(f, p, rise);
      if (!std::isfinite(value) || slope == 0) {
        return false;
      }
      const double shift = value / slope;
      if (std::fabs(shift) <= tolerance) {
        return Finish(f, p, rise, out);
      }
      if (std::fabs(shift) > 4 * options_.max_step) {
        return false;
      }
      for (int j = 0; j < 3; ++j) {
        u[j] -= shift * rise[j];
      }
      so3::Normalize3(u);
    }
    // Where two walls meet, the slope jumps and the steps above can hop between them.
    return f.kind == LampLineKind::kCorridorWall && Bracket(f, u, rise, out);
  }

  bool Bracket(const Feature& f, const double u[3], const double rise[3], Node* out) {
    double ends[2][3];
    for (int i = 0; i < 3; ++i) {
      ends[0][i] = u[i] - options_.max_step * rise[i];
      ends[1][i] = u[i] + options_.max_step * rise[i];
    }
    if (!(Value(f, Evaluate(ends[0])) < 0) || !(Value(f, Evaluate(ends[1])) > 0)) {
      return false;
    }
    Point p;
    for (int i = 0; i < 48 && Running(); ++i) {
      const double x[] = { (ends[0][0] + ends[1][0]) / 2, (ends[0][1] + ends[1][1]) / 2,
                           (ends[0][2] + ends[1][2]) / 2 };
      p = Evaluate(x);
      const double value = Value(f, p);
      if (!std::isfinite(value)) {
        return false;
      }
      Copy3(p.u, ends[value > 0 ? 1 : 0]);
    }
    double slope[3];
    return Rise(f, p, slope) != 0 && Finish(f, p, slope, out);
  }

  bool Finish(const Feature& f, const Point& p, const double rise[3], Node* out) {
    Copy3(p.u, out->u);
    Cross3(p.u, rise, out->tangent);
    if (f.inset == 0) {
      out->at = p;
      Copy3(out->tangent, out->along);
      return true;
    }
    const double x[] = { p.u[0] + f.inset * rise[0], p.u[1] + f.inset * rise[1], p.u[2] + f.inset * rise[2] };
    const Point inside = Evaluate(x);
    double there[3];
    if (Rise(f, inside, there) == 0) {
      return false;
    }
    out->at = inside;
    Cross3(inside.u, there, out->along);
    return true;
  }

  // A fold or a critical angle can hold all along the edge of the domain. That line is the edge's.
  static bool Admitted(const Feature& f, const Node& n) {
    return n.at.open && (f.inset > 0 || n.at.clearance > kClear) && n.at.overlap > 0;
  }

  bool Halve(const Feature& f, const Node& a, const Node& b, Node* out) {
    const double x[] = { a.u[0] + b.u[0], a.u[1] + b.u[1], a.u[2] + b.u[2] };
    return Correct(f, x, out);
  }

  // Follows the line until it closes or meets a condition that ends the path. A wall keeps its rising
  // side on the same hand, which carries the direction round corners. Smooth lines keep going ahead:
  // where two of them cross, the rising side changes hands.
  bool Follow(const Feature& f, const Node& seed, int direction, std::vector<Node>* out) {
    Node at = seed;
    const double max_step = std::min(options_.max_step, kTraceStep);
    double step = max_step, length = 0;
    while (Running() && out->size() < 20000) {
      double x[3];
      for (int i = 0; i < 3; ++i) {
        x[i] = at.u[i] + direction * step * at.tangent[i];
      }
      Node next;
      const bool found = Correct(f, x, &next);
      const double moved = found ? so3::AngleBetween(at.u, next.u) : 0;
      if (moved < 0.02 * step || moved > 2 * step) {
        step /= 2;
        if (step < 1e-7) {
          ++output_.unresolved;
          return false;
        }
        continue;
      }
      if (!Admitted(f, next)) {
        Node good = at, bad = next, middle;
        while (so3::AngleBetween(good.u, bad.u) > 1e-10 && Halve(f, good, bad, &middle)) {
          (Admitted(f, middle) ? good : bad) = middle;
        }
        out->push_back(good);
        if (f.kind != LampLineKind::kFold && f.kind != LampLineKind::kInternalTir) {
          AddCorner(good.at);
        }
        return false;
      }
      length += moved;
      if (f.kind != LampLineKind::kCorridorWall) {
        direction = Dot3(at.tangent, next.tangent) < 0 ? -direction : direction;
      } else if (so3::AngleBetween(at.tangent, next.tangent) > kKinkAngle) {
        FindKink(f, at, next);
      }
      if (length > 3 * step && so3::AngleBetween(next.u, seed.u) < 0.75 * step) {
        out->push_back(seed);
        return true;
      }
      out->push_back(next);
      at = next;
      step = std::min(max_step, 1.5 * step);
    }
    if (Running()) {
      ++output_.unresolved;  // continuation node cap
    }
    return false;
  }

  void FindKink(const Feature& f, Node a, Node b) {
    Node middle;
    while (so3::AngleBetween(a.u, b.u) > 1e-9 && Halve(f, a, b, &middle)) {
      if (!Admitted(f, middle)) {
        ++output_.unresolved;
        return;
      }
      const bool first = so3::AngleBetween(a.tangent, middle.tangent) > so3::AngleBetween(middle.tangent, b.tangent);
      (first ? b : a) = middle;
    }
    if (so3::AngleBetween(a.tangent, b.tangent) > kKinkAngle / 2) {
      AddCorner(a.at);
    }
  }

  void AddCorner(const Reading& at) {
    const auto same = [&](const Reading& c) { return so3::AngleBetween(c.u, at.u) < kSameCorner; };
    if (law_.spins && at.open && at.overlap > 0 && std::none_of(corners_.begin(), corners_.end(), same)) {
      corners_.push_back(at);
    }
  }

  void Lattice(double x, double y, double u[3]) const {
    const double r2 = x * x + y * y;
    for (int i = 0; i < 3; ++i) {
      u[i] = (2 * x * lattice_[0][i] + 2 * y * lattice_[1][i] + (1 - r2) * lattice_[2][i]) / (1 + r2);
    }
  }
  double Coordinate(int i) const { return kLatticeEdge * (2.0 * i / (options_.grid_n - 1) - 1); }

  bool AxialReflection() const {
    // The face normal and manifold axis can be independently rounded versions
    // of the same symmetry axis. Use the slab's eigenaxis predicate throughout.
    return exact_slab_ && last_ == 2 && law_.spins && SlabAxis(law_.axis);
  }

  bool SlabAxis(const double axis[3]) const {
    const double sign = (last_ - 1) % 2 ? -1 : 1;
    double turned[3];
    WorldToBody(screen_.fold_matrix, axis, turned);
    for (int i = 0; i < 3; ++i) {
      turned[i] -= sign * axis[i];
    }
    return Norm3(turned) <= 64 * std::numeric_limits<double>::epsilon();
  }

  bool SlabFixesVerticals() const {
    if (!exact_slab_) {
      return false;
    }
    const auto fixed = [&](const double e[3]) {
      double residual[3];
      WorldToBody(screen_.fold_matrix, e, residual);
      for (int i = 0; i < 3; ++i) {
        residual[i] -= e[i];
      }
      return Norm3(residual) <= 64 * std::numeric_limits<double>::epsilon();
    };
    if ((!law_.spins || law_.cosine != 0) && !fixed(law_.axis)) {
      return false;
    }
    if (law_.spins && law_.sine != 0) {
      double first[3], second[3];
      Across(law_.axis, first, second);
      return fixed(first) && fixed(second);
    }
    return true;
  }

  bool CollapsedOperator() const {
    if (!exact_slab_) {
      return false;
    }
    // A cancelled slab has v=M u. Its fold covector is
    // (M-det(M)I)(M u-(u.M u)u). With one yaw angle it vanishes
    // against e exactly when M^T e=det(M)e. A genuine cone of
    // verticals requires M=det(M)I. Use algebra, never a small sampled image.
    const double sign = (last_ - 1) % 2 ? -1 : 1;
    constexpr double kNoise = 64 * std::numeric_limits<double>::epsilon();
    if (law_.spins) {
      for (int i = 0; i < 9; ++i) {
        if (std::fabs(screen_.fold_matrix[i] - (i % 4 == 0 ? sign : 0)) > kNoise) {
          return false;
        }
      }
      return true;
    }
    return SlabAxis(law_.axis);
  }

  // One look at the lit half of the sphere. False if this light is never deviated.
  bool Scan(const std::vector<Feature>& features) {
    const int n = options_.grid_n;
    if (!Running()) {
      return false;
    }
    values_.assign(features.size(), std::vector<double>(static_cast<size_t>(n) * n, kNan));
    double across = 0;
    bool lit = false;
    for (int i = 0; i < n && Running(); ++i) {
      for (int j = 0; j < n && Running(); ++j) {
        const double x = Coordinate(i), y = Coordinate(j);
        if (std::hypot(x, y) > kLatticeEdge) {
          continue;
        }
        double u[3];
        Lattice(x, y, u);
        const Point p = Evaluate(u);
        for (size_t k = 0; k < features.size(); ++k) {
          values_[k][static_cast<size_t>(i) * n + j] = Value(features[k], p);
        }
        if (p.open && p.overlap > 0) {
          lit = true;
          double side[3];
          Copy3(p.v, side);
          const double length = Tangential(p.u, side);
          across = std::max(across, length);
        }
      }
    }
    if (!Running()) {
      return false;
    }
    output_.collapsed = lit && CollapsedOperator();
    return across > 1e-9;
  }

  bool CoveredByCurve(const Curve& curve, const double u[3], const double* tangent = nullptr) {
    for (size_t k = 1; k < curve.nodes.size() && Running(); ++k) {
      const double *a = curve.nodes[k - 1].u, *b = curve.nodes[k].u;
      double normal[3], projected[3];
      Cross3(a, b, normal);
      const double length = Norm3(normal);
      double gap = std::min(so3::AngleBetween(a, u), so3::AngleBetween(b, u));
      if (length > 1e-15) {
        for (double& x : normal) {
          x /= length;
        }
        const double height = Dot3(u, normal);
        for (int q = 0; q < 3; ++q) {
          projected[q] = u[q] - height * normal[q];
        }
        double first[3], second[3];
        Cross3(a, projected, first);
        Cross3(projected, b, second);
        if (Norm3(projected) > 0 && Dot3(first, normal) >= 0 && Dot3(second, normal) >= 0) {
          gap = std::asin(std::min(1.0, std::fabs(height)));
        }
      }
      // Seed capture is coarse; deleting an interval requires near-coincident
      // body arcs. Nearby contours can have different admissible placements.
      const double tolerance = tangent == nullptr ? kSameLine : 1e-8;
      if (gap < tolerance) {
        if (tangent == nullptr) {
          return true;
        }
        double along[3];
        const double arc = so3::AngleBetween(a, b);
        const double t = arc > 0 ? std::min(1.0, so3::AngleBetween(a, u) / arc) : 0;
        for (int q = 0; q < 3; ++q) {
          along[q] = (1 - t) * curve.nodes[k - 1].tangent[q] + t * curve.nodes[k].tangent[q];
        }
        const double scale = Norm3(along) * Norm3(tangent);
        if (scale > 0 && Dot3(along, tangent) > std::cos(kKinkAngle) * scale) {
          return true;
        }
      }
    }
    return false;
  }

  bool SharedInterval(const Node& a, const Node& b, const std::vector<Curve>& curves) {
    for (const auto& curve : curves) {
      bool shared = true;
      // A contact or crossing alone cannot own an interval. Compare both ends
      // and three interior locations. Stored tangents follow the field gradient,
      // independent of walking direction, so opposite domain sides stay distinct.
      for (int i = 0; i <= 4 && shared; ++i) {
        double u[3], tangent[3];
        for (int q = 0; q < 3; ++q) {
          u[q] = (1 - i / 4.0) * a.u[q] + (i / 4.0) * b.u[q];
        }
        so3::Normalize3(u);
        for (int q = 0; q < 3; ++q) {
          tangent[q] = (1 - i / 4.0) * a.tangent[q] + (i / 4.0) * b.tangent[q];
        }
        shared = CoveredByCurve(curve, u, tangent);
      }
      if (shared) {
        return true;
      }
    }
    return false;
  }

  void Trace(const Feature& f, const std::vector<double>& values) {
    const int n = options_.grid_n;
    std::vector<Curve> curves;
    const auto covered = [&](const double u[3]) {
      for (const auto& curve : curves) {
        if (CoveredByCurve(curve, u)) {
          return true;
        }
      }
      return false;
    };
    for (int i = 0; i < n; ++i) {
      for (int j = 0; j < n && Running(); ++j) {
        for (int way = 0; way < 2 && Running(); ++way) {
          const int ni = i + (way == 0), nj = j + (way == 1);
          if (ni >= n || nj >= n) {
            continue;
          }
          const double a = values[static_cast<size_t>(i) * n + j], b = values[static_cast<size_t>(ni) * n + nj];
          if (!std::isfinite(a) || !std::isfinite(b) || (a > 0) == (b > 0)) {
            continue;
          }
          double low[] = { Coordinate(i), Coordinate(j) }, high[] = { Coordinate(ni), Coordinate(nj) }, u[3];
          Node seed;
          const bool found = lamp_detail::RefineSeed([&] { return Running(); },
                                                     [&] {
                                                       const double x = (low[0] + high[0]) / 2,
                                                                    y = (low[1] + high[1]) / 2;
                                                       Lattice(x, y, u);
                                                       const double value = Value(f, Evaluate(u));
                                                       if (!std::isfinite(value)) {
                                                         return false;
                                                       }
                                                       double* end = (value > 0) == (a > 0) ? low : high;
                                                       end[0] = x;
                                                       end[1] = y;
                                                       return true;
                                                     },
                                                     [&] { return Correct(f, u, &seed); });
          if (!found || !Admitted(f, seed) || covered(seed.u)) {
            continue;
          }
          Curve curve;
          std::vector<Node> back;
          curve.closed = Follow(f, seed, 1, &curve.nodes);
          if (!curve.closed) {
            Follow(f, seed, -1, &back);
          }
          std::reverse(back.begin(), back.end());
          back.push_back(seed);
          back.insert(back.end(), curve.nodes.begin(), curve.nodes.end());
          curve.nodes = std::move(back);
          for (size_t k = 1; k < curve.nodes.size() && Running(); ++k) {
            curve.novel.push_back(!SharedInterval(curve.nodes[k - 1], curve.nodes[k], curves));
          }
          curves.push_back(std::move(curve));
        }
      }
    }
    for (const Curve& curve : curves) {
      DrawCurve(f, curve);
    }
  }

  // The verticals for which a point of the line is on the outline: the fixed one, or two if the
  // crystal also spins about an axis of its own.
  bool Vertical(const Feature& f, const Node& n, int side, double e[3]) const {
    if (!law_.spins) {
      Copy3(law_.axis, e);
      return side == 0;
    }
    double across[3];
    double scale = Norm3(n.at.fold);
    if (f.kind == LampLineKind::kFold) {
      Cross3(law_.axis, n.at.fold, across);
    } else {
      double run[3];
      Turn(n.at, n.along, run);
      scale *= Norm3(run);
      Cross3(n.at.fold, run, across);
      if (!(Norm3(across) > 1e-13 * scale)) {
        ++output_.unresolved;
        return false;
      }
    }
    // A projection at its arithmetic noise floor does not determine a vertical.
    // Double cross also keeps any resolved direction transverse to the axis;
    // subtracting its axial component can leave a residual parallel to the axis.
    double transverse[3];
    Cross3(law_.axis, across, transverse);
    Cross3(transverse, law_.axis, across);
    const double length = Norm3(across);
    if (!(length > 64 * std::numeric_limits<double>::epsilon() * scale) || !std::isfinite(length)) {
      ++output_.unresolved;
      return false;
    }
    const double sine = law_.sine * (side == 0 ? 1 : -1);
    for (int i = 0; i < 3; ++i) {
      e[i] = law_.cosine * law_.axis[i] + sine * across[i] / length;
    }
    return true;
  }

  // Finds the crystal on the sight line. In units of the way from lamp to crystal, the lamp is at
  // u + k v from the eye, and that has to come out at the lamp's altitude: a quadratic for k.
  // `signs` changes wherever a solution can appear or be lost: two of them meet, or k is 0 or infinite.
  bool Place(const Reading& at, const double e[3], int root, LampNode* out, int* signs, bool envelope = false) {
    if (!Running()) {
      return false;
    }
    ++output_.evaluations;
    if (!at.open || !(at.overlap > 0)) {
      return false;
    }
    double s = Dot3(e, at.u);
    double z = Dot3(e, at.v);
    if (envelope && AxialReflection()) {
      // The envelope vertical's transverse part is perpendicular to u.
      s = law_.cosine * Dot3(law_.axis, at.u);
      z = -s;
    }
    // For v=M u, M^T e=e makes s=z algebraically. At equal height there
    // is no isolated positive k: s(1+k)=0. Never divide roundoff by roundoff.
    if (fixed_verticals_) {
      z = s;
      if (lamp_sine_ == 0) {
        if (std::fabs(s) <= 64 * std::numeric_limits<double>::epsilon()) {
          ++output_.placement_continua;
          ++output_.unresolved;
          *signs = 4;
        }
        return false;
      }
    }
    if (lamp_sine_ == 0 && std::max(std::fabs(s), std::fabs(z)) <= 64 * std::numeric_limits<double>::epsilon()) {
      // Without a structural identity the tiny dot products cannot distinguish
      // an isolated root from a continuum. Preserve the uncertainty, not their ratio.
      ++output_.unresolved;
      *signs = -1;
      return false;
    }
    const auto roots = lamp_detail::SolveDistance(s, z, Dot3(at.u, at.v), lamp_sine_);
    *signs = roots.count + (roots.continuum ? 4 : 0) + (std::fabs(z) > std::fabs(lamp_sine_) ? 8 : 0) +
             (std::fabs(s) > std::fabs(lamp_sine_) ? 16 : 0);
    output_.placement_continua += roots.continuum;
    if (root >= roots.count) {
      return false;
    }
    const double k = roots.values[root];
    if (!(k > 0) || !std::isfinite(k)) {
      return false;
    }
    double x[3], y[3], p[3];
    Copy3(at.u, x);
    if (Tangential(e, x) > 1e-9) {
      so3::Normalize3(x);
      Cross3(e, x, y);
    } else {
      Across(e, x, y);
    }
    const double scale = std::max(1.0, k);
    for (int i = 0; i < 3; ++i) {
      p[i] = at.u[i] / scale + (k / scale) * at.v[i];
    }
    const double px = Dot3(p, x), py = Dot3(p, y), flat = std::hypot(px, py);
    if (!(flat > 0)) {
      return false;
    }
    for (int j = 0; j < 3; ++j) {
      const double forward = (px * x[j] + py * y[j]) / flat, left = (px * y[j] - py * x[j]) / flat;
      out->pose[j] = ahead_[0] * forward - ahead_[1] * left;
      out->pose[3 + j] = ahead_[1] * forward + ahead_[0] * left;
      out->pose[6 + j] = e[j];
    }
    BodyToWorld(out->pose, at.v, out->sky);
    Copy3(at.u, out->u);
    out->distance = (k / scale) / Norm3(p);
    return std::isfinite(out->sky[0]) && out->distance > 0 && out->distance < kLampMaxDistanceRatio;
  }

  void Lift() {
    if (pen_.nodes.size() > 1) {
      output_.lines.push_back(std::move(pen_));
    }
    pen_.nodes.clear();
  }

  // Draws one stretch, halving it until neighbours are close in the sky. An image that ends inside
  // the stretch is followed down to roundoff.
  template <class State, class Halver, class Show>
  void Draw(const State& a, const State& b, const Halver& halve, const Show& show, int depth) {
    if (!Running()) {
      return;
    }
    LampNode from, to;
    int before = 0, after = 0;
    const bool starts = show(a, &from, &before), ends = show(b, &to, &after);
    if (!starts && !ends && before == after) {
      Lift();
      return;
    }
    const double gap = starts && ends ? so3::AngleBetween(from.sky, to.sky) : math::kPiD;
    State middle;
    if (gap > options_.max_sky_step && depth < kHalvings && Running() && halve(a, b, &middle)) {
      Draw(a, middle, halve, show, depth + 1);
      Draw(middle, b, halve, show, depth + 1);
      return;
    }
    if (starts && pen_.nodes.empty()) {
      pen_.nodes.push_back(from);
    }
    if (gap > options_.max_sky_step) {
      ++output_.unresolved;
      Lift();
    }
    if (ends) {
      pen_.nodes.push_back(to);
    }
  }

  void Begin(LampLineKind kind, int step) {
    pen_.kind = kind;
    pen_.step = step;
    pen_.face = step < 0 ? -1 : normals_.face_number[slots_[step]];
    pen_.nodes.clear();
  }

  void DrawCurve(const Feature& f, const Curve& curve) {
    for (int side = 0; side < (law_.spins ? 2 : 1); ++side) {
      for (int root = 0; root < 2; ++root) {
        Begin(f.kind, f.step);
        const auto halve = [&](const Node& a, const Node& b, Node* out) {
          return Halve(f, a, b, out) && Admitted(f, *out);
        };
        const auto show = [&](const Node& n, LampNode* out, int* signs) {
          double e[3];
          return Admitted(f, n) && Vertical(f, n, side, e) && Place(n.at, e, root, out, signs, true);
        };
        for (size_t k = 1; k < curve.nodes.size() && Running(); ++k) {
          if (k - 1 >= curve.novel.size() || !curve.novel[k - 1]) {
            Lift();
            continue;
          }
          Draw(curve.nodes[k - 1], curve.nodes[k], halve, show, 0);
        }
        Lift();
      }
    }
  }

  void DrawCorner(const Reading& at) {
    double first[3], second[3];
    Across(law_.axis, first, second);
    const double sine = law_.sine;
    for (int root = 0; root < 2; ++root) {
      Begin(LampLineKind::kCorner, -1);
      const auto halve = [](double a, double b, double* out) {
        *out = (a + b) / 2;
        return true;
      };
      const auto show = [&](double angle, LampNode* out, int* signs) {
        double e[3];
        for (int i = 0; i < 3; ++i) {
          e[i] = law_.cosine * law_.axis[i] + sine * (std::cos(angle) * first[i] + std::sin(angle) * second[i]);
        }
        return Place(at, e, root, out, signs);
      };
      constexpr int kParts = 180;
      for (int k = 0; k < kParts && Running(); ++k) {
        Draw(2 * math::kPiD * k / kParts, 2 * math::kPiD * (k + 1) / kParts, halve, show, 0);
      }
      Lift();
    }
  }

  const FaceNormalTable& normals_;
  const int* slots_;
  int last_;
  double index_;
  LampLaw law_;
  const LampOutlineOptions& options_;
  LampOutline& output_;
  Corridor corridor_;
  FoldScreen screen_;
  bool exact_slab_ = false;
  bool fixed_verticals_ = false;
  double critical_cos_;
  double lamp_sine_;
  double ahead_[2]{};       // horizontal direction to the lamp
  double lattice_[3][3]{};  // two axes in the entry face, then its normal
  std::vector<std::vector<double>> values_;
  std::vector<Reading> corners_;
  LampLine pen_;
};

}  // namespace

void lamp_detail::ReflectionFoldDirection(const double normal[3], const double u[3], double out[3]) {
  if (Dot3(normal, u) == 0) {
    std::fill(out, out + 3, 0.0);
    return;
  }
  double across[3];
  Cross3(normal, u, across);
  Cross3(across, normal, out);
}

lamp_detail::DistanceRoots lamp_detail::SolveDistance(double s, double z, double uv, double lamp_sine) {
  DistanceRoots out;
  const auto add = [&](long double k, long double height_sign) {
    const int slot = out.count++;
    out.values[slot] = kNan;
    if (k > 0 && std::isfinite(k) && std::isfinite(static_cast<double>(k)) &&
        (lamp_sine == 0 || (lamp_sine > 0 ? height_sign > 0 : height_sign < 0))) {
      out.values[slot] = static_cast<double>(k);
    }
  };
  if (lamp_sine == 0) {
    // Squaring creates the repeated factor (s + k z)^2. Solve it ONCE, without
    // clustering nearby roots: an arbitrarily small nonzero height can have two.
    if (z != 0) {
      add(-static_cast<long double>(s) / z, 0);
    } else {
      out.continuum = s == 0;
    }
    return out;
  }
  // Normalize the height coefficients before squaring, including on platforms
  // where long double is double (MSVC). Tiny unequal heights remain two roots.
  const double scale = std::max({ std::fabs(s), std::fabs(z), std::fabs(lamp_sine) });
  const long double h = static_cast<long double>(lamp_sine) / scale, sh = static_cast<long double>(s) / scale,
                    zh = static_cast<long double>(z) / scale, c = uv;
  const long double a = zh * zh - h * h, b = sh * zh - h * h * c, d = sh * sh - h * h;
  const long double disc = sh * sh + zh * zh - 2 * sh * zh * c - h * h * (1 - c * c);
  if (a == 0) {
    if (b != 0) {
      add(-d / (2 * b), (zh * (sh * sh + h * h) - 2 * sh * h * h * c) / b);
    } else {
      out.continuum = d == 0;
    }
  } else if (disc >= 0) {
    const long double radical = std::sqrt(disc);
    const long double width = std::fabs(h) * radical;
    // (s + k*z)*a / |h| = |h|*(z*c-s) +/- z*sqrt(D).
    // Use this sign before k rounds onto the cancelling value -s/z.
    const long double center = std::fabs(h) * (zh * c - sh);
    const long double minus_sign = (center - zh * radical) / a;
    const long double plus_sign = (center + zh * radical) / a;
    const long double q = -b - (b >= 0 ? width : -width);
    if (radical == 0) {
      add(-b / a, center / a);
    } else {
      // For zero entry height, d=-h^2 can underflow even when its root is
      // representable. Divide one height factor first (long double may be double).
      const long double first = q / a, second = sh == 0 ? -h * (h / q) : d / q;
      // Fixed algebraic +/- identities across the contour; never merge in sky.
      if (b >= 0) {
        add(first, minus_sign);
        add(second, plus_sign);
      } else {
        add(second, minus_sign);
        add(first, plus_sign);
      }
    }
  }
  return out;
}

bool LampLawOf(const PoseManifold& manifold, LampLaw* law) {
  const PoseAxis &azimuth = manifold.axes[PoseManifold::kAxisAzimuth],
                 &zenith = manifold.axes[PoseManifold::kAxisZenith], &roll = manifold.axes[PoseManifold::kAxisRoll];
  if (law == nullptr || !manifold.IsValid() || !azimuth.free || !azimuth.periodic || (zenith.free && roll.free)) {
    return false;
  }
  const auto vertical = [&](double z, double out[3]) {
    const double sine = z == 0 || z == math::kPiD ? 0 : std::sin(z);
    const double cosine = z == math::kPiD / 2 ? 0 : std::cos(z);
    out[0] = sine * std::cos(roll.value);
    out[1] = -sine * std::sin(roll.value);
    out[2] = cosine;
  };
  *law = {};
  if (roll.free) {
    if (!roll.periodic) {
      return false;
    }
    law->axis[2] = 1;
    law->cosine = zenith.value == math::kPiD / 2 ? 0 : std::cos(zenith.value);
    law->sine = std::fabs(std::sin(zenith.value));
    law->spins = law->sine > 1e-9;
    if (!law->spins) {  // spinning about the vertical is what the azimuth does already
      law->axis[2] = law->cosine > 0 ? 1 : -1;
      law->cosine = 1;
      law->sine = 0;
    }
  } else if (zenith.free) {
    if (!zenith.periodic) {
      return false;
    }
    double upright[3], lying[3];
    vertical(0.0, upright);
    vertical(math::kPiD / 2, lying);
    Cross3(upright, lying, law->axis);
    law->cosine = 0;
    law->sine = 1;
    law->spins = true;
  } else {
    vertical(zenith.value, law->axis);
  }
  return true;
}

LampOutline TraceLampOutline(const FaceNormalTable& normals, const FacePolygonTable& polygons, const int* slots,
                             int slot_count, double refractive_index, const LampLaw& law, const double lamp[3],
                             const LampOutlineOptions& options) {
  LampOutline result;
  if (normals.slot_cnt < 1 || normals.slot_cnt > kMaxFaceSlots || slots == nullptr || lamp == nullptr ||
      slot_count < 2 || slot_count > kMaxFaceCount || !std::isfinite(refractive_index) || refractive_index <= 1 ||
      !ValidateUnitVector(lamp) || std::hypot(lamp[0], lamp[1]) < 1e-3 || !(std::fabs(Norm3(law.axis) - 1) < 1e-9) ||
      !(std::fabs(law.cosine) <= 1) || !(law.sine >= 0 && law.sine <= 1) ||
      std::fabs(law.cosine * law.cosine + law.sine * law.sine - 1) > 1e-14 ||
      (!law.spins && (law.cosine != 1 || law.sine != 0)) || options.grid_n < 8 || options.grid_n > 512 ||
      options.max_evaluations <= 0 || !(options.max_step > 1e-5) || !(options.max_step < 0.1) ||
      !(options.max_sky_step > 1e-5) || !(options.max_sky_step < 0.1) || !(polygons.min_edge_length > 0)) {
    return result;
  }
  for (int i = 0; i < slot_count; ++i) {
    if (slots[i] < 0 || slots[i] >= normals.slot_cnt || !normals.present[slots[i]]) {
      return result;
    }
  }
  result.status = BoundaryStatus::kSampled;
  Outline(normals, polygons, slots, slot_count, refractive_index, law, lamp, options, result).Run();
  return result;
}

}  // namespace lumice::analytic
