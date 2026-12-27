#include "analytic/corridor_boundary.hpp"

#include <array>
#include <map>
#include <set>
#include <unordered_map>
#include <utility>

#include "analytic/caustic_internal.hpp"
#include "analytic/dp_boundary.hpp"

namespace lumice::analytic {
namespace {

using caustic_detail::DeltaAxis;
using caustic_detail::WrapAxis;
constexpr double kNan = std::numeric_limits<double>::quiet_NaN();

struct Sample {
  int admission_id = -1;
  double q[2]{};
  double u[3]{};
  double g = kNan;
  double d[2 * kMaxFaceCount]{};
  bool optical = false;
  bool available = false;
};

struct Vertex {
  Sample sample;
  std::vector<int> edges;
};
struct Edge {
  int a;
  int b;
  bool used = false;
};

class Tracer {
 public:
  Tracer(const FaceNormalTable& table, const FacePolygonTable& polygons, const int* slots, int count, double index,
         const double* sun, const PoseManifold& manifold, const BoundaryOptions& options, BoundaryTrace& output,
         bool grazing)
      : field_(table, polygons, slots, count, index), corridor_(table, polygons, slots, count), sun_(sun),
        manifold_(manifold), options_(options), output_(output), length_scale_(polygons.min_edge_length),
        grazing_(grazing), critical_cos_(std::sqrt(1 - 1 / (index * index))) {
    manifold.FreeAxes(axes_);
    if (grazing_) {
      const CausticContinuationParams params;
      const caustic_detail::Context2D context(table, slots, count, index, sun, manifold, axes_[0], axes_[1], params);
      exact_slab_ = context.exact_slab;
      double normals[kMaxFaceCount][3];
      IncidenceNormals(table, slots, count, normals);
      for (int step = 2; step < count - 1; ++step) {
        for (int prev = 1; prev < step; ++prev) {
          double sum[3];
          for (int i = 0; i < 3; ++i) {
            sum[i] = normals[step][i] + normals[prev][i];
          }
          constexpr double kNoise = 64 * std::numeric_limits<double>::epsilon();
          if (so3::Norm3(sum) <= kNoise) {
            opposed_gates_ = true;  // No open path can have both incidences positive.
          }
        }
      }
    }
  }

  bool Running() {
    if (output_.status != BoundaryStatus::kSampled) {
      return false;
    }
    if (caustic_detail::CheckStop(options_.stop)) {
      output_.status =
          options_.stop->Why() == StopReason::kDeadline ? BoundaryStatus::kDeadline : BoundaryStatus::kCancelled;
      return false;
    }
    if (output_.coverage.evaluations >= options_.max_evaluations) {
      output_.status = BoundaryStatus::kBudget;
      return false;
    }
    return true;
  }

  Sample Evaluate(const double q[2]) {
    Sample s;
    if (!Running()) {
      return s;
    }
    ++output_.coverage.evaluations;
    s.admission_id = next_sample_id_++;
    double param[3];
    for (int i = 0; i < 3; ++i) {
      param[i] = manifold_.axes[i].value;
    }
    for (int i = 0; i < 2; ++i) {
      s.q[i] = WrapAxis(q[i], Axis(i));
      if (!caustic_detail::InAxisBounds(q[i], Axis(i), options_.q_tolerance)) {
        return s;
      }
      param[axes_[i]] = s.q[i];
    }
    double pose[9];
    EulerPose(param[0], param[1], param[2], pose);
    WorldToBody(pose, sun_, s.u);
    if (grazing_) {
      // The signed incidence cosines continue smoothly through failed gates.
      // In particular, an invalid exit can still bracket a grazing limit.
      field_.DomainMarginsAt(s.u, s.d);
      s.available = true;
      return s;
    }
    const auto optical = field_.SampleOptical(s.u);
    std::copy_n(optical.margins, optical.margin_count, s.d);
    s.optical = optical.v_p;
    if (s.optical) {
      const double incident[] = { -s.u[0], -s.u[1], -s.u[2] };
      s.g = corridor_.OverlapMargin(incident, field_.RefractiveIndex());
      ++output_.coverage.corridor_evaluations;
    }
    s.available = true;
    return s;
  }

  bool Wall(int feature) const { return !grazing_ && feature == 0; }
  int MarginIndex(int feature) const { return grazing_ ? 2 * feature : 2 * feature + 1; }
  double Value(const Sample& s, int feature) const {
    if (Wall(feature)) {
      return s.g;
    }
    // Use the outward exit cosine, so the backward Snell root never forms an arc.
    const bool exit = grazing_ && feature == field_.SlotCount() - 1;
    return s.d[MarginIndex(feature)] - (exit ? critical_cos_ : 0.0);
  }
  double Scale(int feature) const { return Wall(feature) ? length_scale_ : 1.0; }
  int Sign(double value, int feature) const {
    // A roundoff band in the scalar's units, not an area or display threshold.
    const double noise = 64 * std::numeric_limits<double>::epsilon() * Scale(feature);
    return value > noise ? 1 : (value < -noise ? -1 : 0);
  }
  double Distance(const Sample& a, const Sample& b) const { return caustic_detail::Dist2D(a.q, b.q, Axis(0), Axis(1)); }
  Sample Between(const Sample& a, const Sample& b, double t) {
    const double q[] = { a.q[0] + t * DeltaAxis(b.q[0], a.q[0], Axis(0)),
                         a.q[1] + t * DeltaAxis(b.q[1], a.q[1], Axis(1)) };
    return Evaluate(q);
  }

  bool Gradient(const Sample& s, int feature, double grad[2]) {
    if (!Running()) {
      return false;
    }
    // Account for each derivative sweep too; a wall sweep performs one LP.
    ++output_.coverage.evaluations;
    using J = Jet<2>;
    J param[3];
    for (int i = 0; i < 3; ++i) {
      param[i] = J(manifold_.axes[i].value);
    }
    param[axes_[0]] = J::Variable(s.q[0], 0);
    param[axes_[1]] = J::Variable(s.q[1], 1);
    J pose[9];
    EulerPose(param[0], param[1], param[2], pose);
    const J sun[] = { J(sun_[0]), J(sun_[1]), J(sun_[2]) };
    J u[3];
    WorldToBody(pose, sun, u);
    double ambient[3];
    if (Wall(feature)) {
      const double incident[] = { -s.u[0], -s.u[1], -s.u[2] };
      const double g = corridor_.OverlapMargin(incident, field_.RefractiveIndex(), ambient);
      ++output_.coverage.corridor_evaluations;
      if (!std::isfinite(g)) {
        return false;
      }
      for (double& v : ambient) {
        v = -v;  // margin differentiates incident=-u
      }
    } else {
      MarginJet jet;
      field_.MarginsWithGradient(s.u, &jet);
      std::copy_n(jet.gradient[MarginIndex(feature)], 3, ambient);
    }
    for (int j = 0; j < 2; ++j) {
      grad[j] = 0;
      for (int i = 0; i < 3; ++i) {
        grad[j] += ambient[i] * u[i].v[j];
      }
    }
    return std::isfinite(grad[0]) && std::isfinite(grad[1]);
  }

  double RootPrecision(const Sample&) const {
    // Output sampling tolerance must not decide which competing optical gate wins.
    const double floor = 16 * std::numeric_limits<double>::epsilon();
    return grazing_ ? std::min(options_.q_tolerance, floor) : options_.q_tolerance;
  }

  bool Correct(Sample* s, int feature, double radius) {
    const Sample origin = *s;
    for (int i = 0; i < 16 && Running(); ++i) {
      if (!s->available || !std::isfinite(Value(*s, feature))) {
        return false;
      }
      double grad[2];
      if (!Gradient(*s, feature, grad)) {
        return false;
      }
      const double norm = std::hypot(grad[0], grad[1]);
      if (!(norm > 1e-12 * Scale(feature))) {
        return false;
      }
      const double displacement = Value(*s, feature) / norm;
      if (std::fabs(displacement) <= RootPrecision(*s)) {
        return true;
      }
      const double q[] = { s->q[0] - displacement * grad[0] / norm, s->q[1] - displacement * grad[1] / norm };
      *s = Evaluate(q);
      if (Distance(origin, *s) > radius) {
        return false;
      }
    }
    return false;
  }

  bool Root(Sample a, Sample b, int feature, Sample* out) {
    const auto finish = [&](const Sample& candidate) {
      *out = candidate;
      return !grazing_ || Correct(out, feature, Distance(a, b) + options_.q_tolerance);
    };
    if (Sign(Value(a, feature), feature) == 0) {
      return finish(a);
    }
    if (Sign(Value(b, feature), feature) == 0) {
      return finish(b);
    }
    for (int i = 0; i < 64 && Running(); ++i) {
      Sample m = Between(a, b, .5);
      if (!m.available || !std::isfinite(Value(m, feature))) {
        return false;  // an optical gap is never a wall crossing
      }
      if (Distance(a, b) <= options_.q_tolerance || Sign(Value(m, feature), feature) == 0) {
        return finish(m);
      }
      if ((Value(m, feature) > 0) == (Value(a, feature) > 0)) {
        a = m;
      } else {
        b = m;
      }
    }
    return false;
  }

  int GrazingGateCount() const { return field_.SlotCount() - (exact_slab_ ? 1 : 0); }

  int FeasibleSign(const Sample& s) const {
    if (!s.available) {
      return 0;
    }
    int sign = 1;
    for (int step = 0; step < GrazingGateCount(); ++step) {
      const int gate = Sign(Value(s, step), step);
      if (gate < 0) {
        return -1;
      }
      sign = std::min(sign, gate);
    }
    return sign;
  }

  bool JointApproach(const Sample& s, int feature) {
    double grad[2];
    if (!Gradient(s, feature, grad)) {
      return false;
    }
    const double norm = std::hypot(grad[0], grad[1]);
    if (!(norm > 1e-12)) {
      return false;
    }
    // A tied gate can open quadratically, or exclude the target's entire
    // positive side. Test all gates at the SAME Q points, including the target.
    // Separate per-gate probes (or first derivatives alone) cannot decide this.
    bool unresolved = false;
    for (int direction = 0; direction < 15 && Running(); ++direction) {
      const int turn = direction % 2 == 0 ? direction / 2 : -(direction + 1) / 2;
      const double angle = turn * math::kPiD / 16;
      const double cosine = std::cos(angle), sine = std::sin(angle);
      const double inward[] = { (cosine * grad[0] - sine * grad[1]) / norm,
                                (sine * grad[0] + cosine * grad[1]) / norm };
      // Locality is independent of the output tolerance and transverse chart
      // width. Only distance available ALONG this direction limits a witness.
      double radius = 1e-4;
      for (int j = 0; j < 2; ++j) {
        if (!Axis(j).periodic && inward[j] != 0) {
          const double bound = inward[j] > 0 ? Axis(j).max_val : Axis(j).min_val;
          radius = std::min(radius, .8 * (bound - s.q[j]) / inward[j]);
        }
      }
      if (!(radius > 0)) {
        continue;
      }
      bool approaching = true;
      double distance = radius;
      // Shrinking witnesses distinguish an approaching side from a remote
      // feasible region. This remains sampled evidence, not a completeness proof.
      for (int scale = 0; scale < 3; ++scale, distance *= .5) {
        const double q[] = { s.q[0] + distance * inward[0], s.q[1] + distance * inward[1] };
        const int sign = FeasibleSign(Evaluate(q));
        if (sign != 1) {
          // A quadratic gate can stay inside the double roundoff band even
          // at the available radius. That is unresolved, not a closed side.
          unresolved |= sign == 0;
          approaching = false;
          break;
        }
      }
      if (approaching) {
        return true;
      }
    }
    if (unresolved && Running()) {
      ++output_.coverage.unresolved_cells;
    }
    return false;
  }

  bool Admitted(const Sample& s, int feature) {
    if (!grazing_) {
      return ComputeAdmission(s, feature);
    }
    if (!Running() || !s.available) {
      return false;
    }
    const auto found = admissions_.find(s.admission_id);
    if (found != admissions_.end()) {
      return found->second;
    }
    const bool inside = ComputeAdmission(s, feature);
    if (Running()) {
      admissions_.emplace(s.admission_id, inside);
    }
    return inside;
  }

  bool ComputeAdmission(const Sample& s, int feature) {
    if (grazing_) {
      // For n>1 the entry Snell discriminant is positive. On a certified slab
      // exit is the inverse of entry; their grazing loci coincide.
      if (!s.available) {
        return false;
      }
      // An exit contour still arrives through entry. Keep isolated zero-entry
      // endpoints on ClipEnd's positive-entry side, rather than publishing a
      // non-arriving ray as an exit node. Entry contours target that zero itself.
      if (feature != 0 && !(Value(s, 0) > 0)) {
        return false;
      }
      double grad[2];
      if (!Gradient(s, feature, grad)) {
        return false;
      }
      const double norm = std::hypot(grad[0], grad[1]);
      if (!(norm > 1e-12)) {
        return false;
      }
      const double displacement = std::fabs(Value(s, feature)) / norm;
      constexpr double kNoise = 64 * std::numeric_limits<double>::epsilon();
      double coordinate_error[2];
      for (int j = 0; j < 2; ++j) {
        coordinate_error[j] = RootPrecision(s) + 4 * std::numeric_limits<double>::epsilon() * std::fabs(s.q[j]);
      }
      const double error = displacement + std::hypot(coordinate_error[0], coordinate_error[1]);
      // Refraction's ambient Hessian is bounded by 1/(n^2*critical_cos).
      // Two unit-speed Euler axes give |u'|<=sqrt(2), |u''|<=2;
      // reflections preserve norms. This bounds every incidence's Q Hessian.
      const double n = field_.RefractiveIndex();
      const double curvature = 4 + 4 / (n * n * critical_cos_);
      bool tied = false;
      for (int step = 0; step < GrazingGateCount(); ++step) {
        if (step == feature) {
          continue;
        }
        const double value = Value(s, step);
        if (!std::isfinite(value)) {
          return false;
        }
        // The Lipschitz bound is only a fast exclusion from the tie band.
        if (value > kNoise + 2 * error + curvature * error * error) {
          continue;
        }
        double other[2];
        if (!Gradient(s, step, other)) {
          return false;
        }
        const double directional = std::fabs(other[0] * grad[0] + other[1] * grad[1]) / norm;
        const double uncertainty = kNoise + directional * displacement + std::fabs(other[0]) * coordinate_error[0] +
                                   std::fabs(other[1]) * coordinate_error[1] + curvature * error * error;
        if (value < -uncertainty) {
          return false;
        }
        if (value < -kNoise) {
          // Root displacement could change this sign. A remote inward witness
          // cannot resolve the root itself, so do not publish across that gap.
          ++output_.coverage.unresolved_cells;
          return false;
        }
        tied |= value <= uncertainty;
      }
      // Identically tangent entry/reflection has no strict joint witness.
      // ClipEnd still retains the admitted side of each isolated endpoint.
      return !tied || JointApproach(s, feature);
    }
    return s.available && s.optical && std::isfinite(s.g) && (feature == 0 || s.g > 0);
  }
  BoundaryEnd Rejection(const Sample& s, int feature) const {
    if (!s.optical || !std::isfinite(s.g)) {
      return BoundaryEnd::kOptical;
    }
    return feature == 0 ? BoundaryEnd::kUnresolved : BoundaryEnd::kCorridor;
  }
  BoundaryEnd Halt() const {
    if (output_.status == BoundaryStatus::kCancelled) {
      return BoundaryEnd::kCancelled;
    }
    return output_.status == BoundaryStatus::kDeadline ? BoundaryEnd::kDeadline : BoundaryEnd::kBudget;
  }

  bool GrazingNode(const Sample& s, int feature, PoseCurveNode& p) const {
    EulerPose(p.param[0], p.param[1], p.param[2], p.pose);
    std::copy_n(s.u, 3, p.u);
    const double incident[] = { -s.u[0], -s.u[1], -s.u[2] };
    const double identity[] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    double segments[3 * (kMaxFaceCount + 1)], factors[kMaxFaceCount], outgoing[3];
    PathOutputs detail{ {}, 0.0, segments, factors };
    const int last = field_.SlotCount() - 1;
    TracePathChain<double, ChainEvaluation::kEvaluateAll>(
        field_.table(), field_.slots(), field_.SlotCount(), field_.RefractiveIndex(), incident, identity, outgoing,
        &detail, nullptr, nullptr, exact_slab_ ? field_.fold().fold_matrix : nullptr);
    if (feature == last || (!exact_slab_ && s.d[2 * last + 1] <= 0)) {
      // At exit grazing the square root vanishes. Project the final internal
      // segment into the face even when the numerical root lies just outside.
      const double* normal = field_.table().normal[field_.slots()[last]];
      const double* inside = segments + 3 * last;
      const double cosine = so3::Dot3(inside, normal);
      for (int i = 0; i < 3; ++i) {
        outgoing[i] = inside[i] - cosine * normal[i];
      }
    }
    const double length = so3::Norm3(outgoing);
    if (!std::isfinite(length) || !(length > 0)) {
      return false;
    }
    for (double& x : outgoing) {
      x = -x / length;  // the sky points opposite to propagation
    }
    BodyToWorld(p.pose, outgoing, p.sky);
    p.sigma1 = p.sigma2 = p.sky_speed = kNan;
    return true;
  }

  // A geometric locus point is never replaced by an adjacent open representative ray.
  bool Node(const Sample& s, int feature, BoundaryNode* out) {
    auto& n = *out;
    std::copy_n(s.q, 2, n.q);
    n.residual = Value(s, feature);
    n.corridor_margin = s.g;
    auto& p = n.geometry;
    for (int i = 0; i < 3; ++i) {
      p.param[i] = manifold_.axes[i].value;
    }
    p.param[axes_[0]] = s.q[0];
    p.param[axes_[1]] = s.q[1];
    if (grazing_) {
      return GrazingNode(s, feature, p);
    }
    double grad[2];
    if (!Gradient(s, feature, grad)) {
      return false;
    }
    // Reuse the existing exact-slab-aware projection and angular derivatives.
    CausticContinuationParams params;
    caustic_detail::Context2D context(field_.table(), field_.slots(), field_.SlotCount(), field_.RefractiveIndex(),
                                      sun_, manifold_, axes_[0], axes_[1], params);
    const auto projected = caustic_detail::Evaluate2DJet1(context, s.q, false);
    if (!projected.valid) {
      return false;
    }
    std::copy_n(projected.pose, 9, p.pose);
    std::copy_n(projected.sky, 3, p.sky);
    std::copy_n(s.u, 3, p.u);
    p.sigma1 = projected.sigma1;
    p.sigma2 = projected.sigma2;
    double cross[3];
    so3::Cross3(projected.x1, projected.x2, cross);
    n.sky_jacobian = so3::Dot3(p.sky, cross);
    const double norm = std::hypot(grad[0], grad[1]);
    if (norm > 1e-12 * Scale(feature)) {
      n.regular = true;
      for (int j = 0; j < 2; ++j) {
        n.positive_q[j] = grad[j] / norm;
      }
      // A selected LP subgradient need not enter the open wedge at a corner.
      // Verify both scalar sides rather than advertising a fabricated normal.
      n.side_probe_rad = std::max(64 * options_.q_tolerance, 64 * std::numeric_limits<double>::epsilon());
      for (int sign = 0; sign < 2; ++sign) {
        const double offset = sign == 0 ? -n.side_probe_rad : n.side_probe_rad;
        const double q[] = { s.q[0] + offset * n.positive_q[0], s.q[1] + offset * n.positive_q[1] };
        const auto side = Evaluate(q);
        n.side_values[sign] = Value(side, feature);
        n.regular &= side.available && side.optical && std::isfinite(side.g) && (feature == 0 || side.g > 0) &&
                     Sign(n.side_values[sign], feature) == (sign == 0 ? -1 : 1);
      }
      if (!Running()) {
        return false;
      }
      p.tangent[axes_[0]] = -n.positive_q[1];
      p.tangent[axes_[1]] = n.positive_q[0];
      for (int i = 0; i < 3; ++i) {
        n.positive_sky[i] = projected.x1[i] * n.positive_q[0] + projected.x2[i] * n.positive_q[1];
        n.sky_tangent[i] = -projected.x1[i] * n.positive_q[1] + projected.x2[i] * n.positive_q[0];
      }
      p.sky_speed = so3::Norm3(n.sky_tangent);
    }
    return true;
  }

  // Every raw mesh edge is refined on the scalar locus before clipping. A failed
  // correction is a gap, not a chord through an invalid or singular region.
  bool Refine(const Sample& a, const Sample& b, int feature, int depth, std::vector<Sample>* out) {
    Sample m = Between(a, b, .5);
    if (!Correct(&m, feature, Distance(a, b))) {
      ++output_.coverage.failed_projections;
      return false;
    }
    const double length = Distance(a, m) + Distance(m, b);
    if (length > options_.max_step) {
      if (depth >= options_.max_refinement) {
        ++output_.coverage.failed_projections;
        return false;
      }
      return Refine(a, m, feature, depth + 1, out) && Refine(m, b, feature, depth + 1, out);
    }
    out->push_back(m);  // midpoint probes also detect resolved clipping islands
    out->push_back(b);
    return true;
  }

  bool ClipEnd(Sample admitted, Sample refused, int feature, Sample* out) {
    for (int i = 0; i < 64 && Running(); ++i) {
      if (Distance(admitted, refused) <= options_.q_tolerance) {
        *out = admitted;  // one-sided limit, bracket uncertainty <= q_tolerance
        return true;
      }
      Sample m = Between(admitted, refused, .5);
      if (!Correct(&m, feature, Distance(admitted, refused))) {
        return false;
      }
      if (Admitted(m, feature)) {
        admitted = m;
      } else {
        refused = m;
      }
    }
    return false;
  }

  void Publish(const std::vector<Sample>& samples, int feature, int branch, BoundaryEnd start, BoundaryEnd end) {
    if (samples.size() < 2) {
      return;
    }
    BoundaryArc arc;
    if (grazing_) {
      arc.kind = feature == 0 ? BoundaryKind::kEntryGrazing : BoundaryKind::kExitGrazing;
    } else {
      arc.kind = Wall(feature) ? BoundaryKind::kCorridorWall : BoundaryKind::kInternalTir;
    }
    arc.step = Wall(feature) ? -1 : feature;
    arc.face = Wall(feature) ? -1 : field_.table().face_number[field_.slots()[feature]];
    arc.branch = branch;
    arc.ends[0] = start;
    arc.ends[1] = end;
    for (const auto& s : samples) {
      BoundaryNode node;
      if (!Node(s, feature, &node)) {
        arc.ends[1] = Running() ? BoundaryEnd::kUnresolved : Halt();
        ++output_.coverage.failed_projections;
        break;
      }
      if (!arc.nodes.empty()) {
        const auto& prev = arc.nodes.back();
        node.geometry.arclength = prev.geometry.arclength + caustic_detail::Dist2D(prev.q, node.q, Axis(0), Axis(1));
        // Tangent orientation follows node order, not an arbitrary gradient rotation.
        const double dx = DeltaAxis(node.q[0], prev.q[0], Axis(0));
        const double dy = DeltaAxis(node.q[1], prev.q[1], Axis(1));
        if (dx * node.geometry.tangent[axes_[0]] + dy * node.geometry.tangent[axes_[1]] < 0) {
          for (double& t : node.geometry.tangent) {
            t = -t;
          }
          for (double& t : node.sky_tangent) {
            t = -t;
          }
        }
      }
      arc.nodes.push_back(node);
    }
    if (arc.nodes.size() >= 2) {
      if (arc.ends[0] == BoundaryEnd::kClosed && arc.ends[1] != BoundaryEnd::kClosed) {
        arc.ends[0] = BoundaryEnd::kUnresolved;
      }
      // Orient the first tangent consistently with its first edge too.
      auto& first = arc.nodes[0];
      const auto& second = arc.nodes[1];
      if (DeltaAxis(second.q[0], first.q[0], Axis(0)) * first.geometry.tangent[axes_[0]] +
              DeltaAxis(second.q[1], first.q[1], Axis(1)) * first.geometry.tangent[axes_[1]] <
          0) {
        for (double& t : first.geometry.tangent) {
          t = -t;
        }
        for (double& t : first.sky_tangent) {
          t = -t;
        }
      }
      output_.arcs.push_back(std::move(arc));
    }
  }

  BoundaryEnd MeshEnd(const Sample& s) const {
    for (int j = 0; j < 2; ++j) {
      if (!Axis(j).periodic && (std::fabs(s.q[j] - Axis(j).min_val) <= options_.q_tolerance ||
                                std::fabs(s.q[j] - Axis(j).max_val) <= options_.q_tolerance)) {
        return BoundaryEnd::kDomain;
      }
    }
    return BoundaryEnd::kUnresolved;
  }

  void EmitBranch(const std::vector<Sample>& raw, int feature, int branch, bool closed) {
    std::vector<Sample> fine;
    bool refined = true;
    const bool completed = boundary_detail::RefineWalk(
        raw, fine, [&] { return Running(); },
        [&](const Sample& a, const Sample& b) { return Refine(a, b, feature, 0, &fine); },
        [&] {
          EmitClipped(fine, feature, branch, MeshEnd(fine.front()), BoundaryEnd::kUnresolved);
          refined = false;
        });
    if (!completed) {
      return;
    }
    closed = closed && refined && fine.size() >= 3 && Distance(fine.front(), fine.back()) <= options_.q_tolerance;
    if (closed) {
      const auto refused =
          std::find_if(fine.begin(), fine.end(), [&](const Sample& s) { return !Admitted(s, feature); });
      if (refused != fine.end()) {
        // Put the arbitrary mesh-loop origin in the refused region. Otherwise
        // clipping would leave two artificial pieces labeled as closed ends.
        const size_t pivot = static_cast<size_t>(refused - fine.begin());
        fine.pop_back();  // duplicated loop origin
        std::rotate(fine.begin(), fine.begin() + static_cast<std::ptrdiff_t>(pivot % fine.size()), fine.end());
        fine.push_back(fine.front());
        closed = false;
      }
    }
    const auto begin = closed && refined ? BoundaryEnd::kClosed : MeshEnd(fine.front());
    const auto end = !Running() ? Halt() : (closed && refined ? BoundaryEnd::kClosed : MeshEnd(fine.back()));
    EmitClipped(fine, feature, branch, begin, end);
  }

  void EmitClipped(const std::vector<Sample>& fine, int feature, int branch, BoundaryEnd start, BoundaryEnd end) {
    std::vector<Sample> piece;
    bool previous_inside = false;
    for (size_t i = 0; i < fine.size() && Running(); ++i) {
      const auto& s = fine[i];
      const bool inside = Admitted(s, feature);
      if (!Running()) {
        break;
      }
      if (i > 0 && inside != previous_inside) {
        Sample endpoint;
        const bool ok =
            inside ? ClipEnd(s, fine[i - 1], feature, &endpoint) : ClipEnd(fine[i - 1], s, feature, &endpoint);
        if (!Running()) {
          Publish(piece, feature, branch, start, Halt());
          return;
        }
        const auto why = Rejection(inside ? fine[i - 1] : s, feature);
        if (!inside) {
          if (ok) {
            piece.push_back(endpoint);
          }
          Publish(piece, feature, branch, start, ok ? why : BoundaryEnd::kUnresolved);
          piece.clear();
        } else {
          start = ok ? why : BoundaryEnd::kUnresolved;
          if (ok) {
            piece.push_back(endpoint);
          }
        }
      }
      if (inside) {
        piece.push_back(s);
      }
      previous_inside = inside;
    }
    Publish(piece, feature, branch, start, Running() ? end : Halt());
  }

  void Run() {
    if (!Running() || opposed_gates_) {
      return;
    }
    const int n = options_.grid_n;
    std::vector<Sample> grid;
    grid.reserve(std::min(static_cast<size_t>(n) * n, static_cast<size_t>(options_.max_evaluations)));
    for (int i = 0; i < n && Running(); ++i) {
      for (int j = 0; j < n && Running(); ++j) {
        const double q[] = { caustic_detail::GridCoord(i, n, Axis(0)), caustic_detail::GridCoord(j, n, Axis(1)) };
        grid.push_back(Evaluate(q));
      }
    }
    if (grid.size() != static_cast<size_t>(n) * n) {
      return;
    }
    int branch = 0;
    // Interior incidences still gate the path but are not traced as contours.
    const int features = grazing_ ? (exact_slab_ ? 1 : 2) : field_.SlotCount() - 1;
    for (int i_feature = 0; i_feature < features && Running(); ++i_feature) {
      const int feature = grazing_ && i_feature == 1 ? field_.SlotCount() - 1 : i_feature;
      // A copied root keeps its identity across rotation, the loop seam and
      // failed-refinement splits. New evaluations always get new identities,
      // even at nearby/equal Q. Different features never share decisions.
      // The cache lives for one feature of one query; its entries are bounded
      // by the evaluated samples, hence by max_evaluations. No spatial merging.
      admissions_.clear();
      std::vector<Vertex> vertices;
      std::vector<Edge> edges;
      std::map<std::pair<int, int>, int> roots;
      std::set<std::pair<int, int>> mesh_edges;
      auto root = [&](int a, int b) {
        if (Sign(Value(grid[a], feature), feature) == 0) {
          b = a;
        } else if (Sign(Value(grid[b], feature), feature) == 0) {
          a = b;
        }
        const auto key = std::minmax(a, b);
        const std::pair<int, int> id{ key.first, key.second };
        const auto found = roots.find(id);
        if (found != roots.end()) {
          return found->second;
        }
        Sample s;
        int index = -1;
        if (Root(grid[a], grid[b], feature, &s)) {
          index = static_cast<int>(vertices.size());
          vertices.push_back({ s, {} });
        } else {
          ++output_.coverage.failed_projections;
        }
        roots.emplace(id, index);
        return index;
      };
      auto triangle = [&](std::array<int, 3> ids) {
        bool any_optical = false;
        for (int id : ids) {
          any_optical |= grid[id].optical;
        }
        if (!grazing_ && !any_optical) {
          return;
        }
        std::array<int, 3> signs;
        int zeros = 0;
        for (int k = 0; k < 3; ++k) {
          const double value = Value(grid[ids[k]], feature);
          if (!std::isfinite(value)) {
            ++output_.coverage.unresolved_cells;
            return;
          }
          signs[k] = Sign(value, feature);
          zeros += signs[k] == 0;
        }
        // Grazing edges belong to the positive (approaching) triangle.
        // A zero plateau still has no unique contour.
        if (zeros >= (grazing_ ? 3 : 2)) {
          ++output_.coverage.degenerate_cells;
          return;  // zero platforms/edges are not ordinary curves
        }
        std::vector<int> hits;
        for (int k = 0; k < 3; ++k) {
          const int l = (k + 1) % 3;
          const int owner = grazing_ ? 1 : -1;
          if (signs[k] * signs[l] < 0 || (signs[k] == 0 && signs[l] == owner) || (signs[l] == 0 && signs[k] == owner)) {
            const int v = root(ids[k], ids[l]);
            if (v < 0) {
              return;
            }
            if (std::find(hits.begin(), hits.end(), v) == hits.end()) {
              hits.push_back(v);
            }
          }
        }
        if (hits.size() != 2) {
          return;
        }
        if (!mesh_edges.emplace(std::min(hits[0], hits[1]), std::max(hits[0], hits[1])).second) {
          return;
        }
        const int e = static_cast<int>(edges.size());
        edges.push_back({ hits[0], hits[1], false });
        for (int v : hits) {
          vertices[v].edges.push_back(e);
        }
      };
      const int cells0 = Axis(0).periodic ? n : n - 1;
      const int cells1 = Axis(1).periodic ? n : n - 1;
      for (int i = 0; i < cells0 && Running(); ++i) {
        for (int j = 0; j < cells1 && Running(); ++j) {
          const int a = i * n + j, b = ((i + 1) % n) * n + j;
          const int c = ((i + 1) % n) * n + (j + 1) % n, d = i * n + (j + 1) % n;
          const double values[] = { Value(grid[a], feature), Value(grid[b], feature), Value(grid[c], feature),
                                    Value(grid[d], feature) };
          if (std::all_of(std::begin(values), std::end(values), [](double v) { return std::isfinite(v); })) {
            const int sa = Sign(values[0], feature), sb = Sign(values[1], feature);
            const int sc = Sign(values[2], feature), sd = Sign(values[3], feature);
            if (sa * sb < 0 && sa == sc && sb == sd) {
              // Four alternating corners: a diagonal would silently choose a
              // saddle pairing. Leave a reported gap instead of merging arms.
              ++output_.coverage.unresolved_cells;
              continue;
            }
          }
          triangle({ a, b, c });
          triangle({ a, c, d });
        }
      }
      auto walk = [&](int start, int edge) {
        std::vector<Sample> raw;
        int v = start;
        raw.push_back(vertices[v].sample);
        while (!edges[edge].used && Running()) {
          auto& e = edges[edge];
          e.used = true;
          v = e.a == v ? e.b : e.a;
          raw.push_back(vertices[v].sample);
          if (v == start || vertices[v].edges.size() != 2) {
            break;  // intersections/corners with ambiguous connectivity stay split
          }
          const auto& next = vertices[v].edges;
          edge = next[0] == edge ? next[1] : next[0];
        }
        if (raw.size() >= 2) {
          EmitBranch(raw, feature, branch++, v == start);
        }
      };
      // Open chains and junction arms first; remaining edges are simple loops.
      for (size_t v = 0; v < vertices.size() && Running(); ++v) {
        if (vertices[v].edges.size() != 2) {
          for (int e : vertices[v].edges) {
            if (!edges[e].used) {
              walk(static_cast<int>(v), e);
            }
          }
        }
      }
      for (size_t e = 0; e < edges.size() && Running(); ++e) {
        if (!edges[e].used) {
          walk(edges[e].a, static_cast<int>(e));
        }
      }
    }
  }

 private:
  const PoseAxis& Axis(int i) const { return manifold_.axes[axes_[i]]; }
  DeviationField field_;
  Corridor corridor_;
  const double* sun_;
  const PoseManifold& manifold_;
  const BoundaryOptions& options_;
  BoundaryTrace& output_;
  double length_scale_;
  bool grazing_;
  double critical_cos_;
  bool exact_slab_ = false;
  bool opposed_gates_ = false;
  int axes_[3]{};
  int next_sample_id_ = 0;
  std::unordered_map<int, bool> admissions_;
};

BoundaryTrace TraceBoundaries(const FaceNormalTable& normals, const FacePolygonTable& polygons, const int* slots,
                              int slot_count, double refractive_index, const double sun[3],
                              const PoseManifold& manifold, const BoundaryOptions& options, bool grazing) {
  BoundaryTrace result;
  if (!slots || !sun || slot_count < 2 || slot_count > kMaxFaceCount || !manifold.IsValid() ||
      manifold.Dimension() != 2 || !std::isfinite(refractive_index) || refractive_index <= 1 ||
      !std::isfinite(so3::Norm3(sun)) || std::fabs(so3::Norm3(sun) - 1) > 1e-10 || options.grid_n < 3 ||
      options.grid_n > 2048 || options.max_evaluations <= 0 || options.max_refinement < 0 ||
      options.max_refinement > 30 || !std::isfinite(options.max_step) || options.max_step <= 0 ||
      !std::isfinite(options.q_tolerance) || options.q_tolerance < 1e-12 || options.q_tolerance >= options.max_step ||
      !(polygons.min_edge_length > 0)) {
    return result;
  }
  for (int i = 0; i < slot_count; ++i) {
    if (slots[i] < 0 || slots[i] >= normals.slot_cnt || !normals.present[slots[i]]) {
      return result;
    }
  }
  result.status = BoundaryStatus::kSampled;
  result.coverage.grid_n = options.grid_n;
  Tracer tracer(normals, polygons, slots, slot_count, refractive_index, sun, manifold, options, result, grazing);
  tracer.Run();
  return result;
}

}  // namespace

BoundaryTrace TraceCorridorBoundaries(const FaceNormalTable& normals, const FacePolygonTable& polygons,
                                      const int* slots, int slot_count, double refractive_index, const double sun[3],
                                      const PoseManifold& manifold, const BoundaryOptions& options) {
  return TraceBoundaries(normals, polygons, slots, slot_count, refractive_index, sun, manifold, options, false);
}

BoundaryTrace TraceGrazingBoundaries(const FaceNormalTable& normals, const FacePolygonTable& polygons, const int* slots,
                                     int slot_count, double refractive_index, const double sun[3],
                                     const PoseManifold& manifold, const BoundaryOptions& options) {
  return TraceBoundaries(normals, polygons, slots, slot_count, refractive_index, sun, manifold, options, true);
}

}  // namespace lumice::analytic
