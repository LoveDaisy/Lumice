#include "analytic/curve_profile.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

#include "analytic/caustic_internal.hpp"
#include "analytic/jet2.hpp"
#include "analytic/path_chain.hpp"
#include "analytic/path_fiber.hpp"

namespace lumice::analytic {
namespace {

constexpr double kEps = std::numeric_limits<double>::epsilon();
constexpr double kRelativeRoundoff = 64.0 * kEps;

bool ValidOptions(const CurveProfileOptions& o) {
  return std::isfinite(o.context_tolerance) && o.context_tolerance >= kRelativeRoundoff &&
         o.context_tolerance <= 1e-3 && std::isfinite(o.grazing_discriminant) && o.grazing_discriminant > 0.0 &&
         o.grazing_discriminant <= 1.0 && std::isfinite(o.rank_relative_tolerance) &&
         o.rank_relative_tolerance >= kRelativeRoundoff && o.rank_relative_tolerance < 1.0;
}

bool CorrectDimension(PoseCurveKind kind, const PoseManifold& manifold) {
  if (kind == PoseCurveKind::kSkyFiber) {
    return true;
  }
  return manifold.IsValid() && manifold.Dimension() == (kind == PoseCurveKind::kFamily1D ? 1 : 2);
}

bool InManifold(const PoseManifold& manifold, const double param[3], double tolerance) {
  for (int i = 0; i < 3; ++i) {
    const auto& axis = manifold.axes[i];
    if (!std::isfinite(param[i])) {
      return false;
    }
    if (!axis.free && std::abs(param[i] - axis.value) > tolerance) {
      return false;
    }
    if (axis.free && !axis.periodic && (param[i] < axis.min_val || param[i] > axis.max_val)) {
      return false;
    }
  }
  return true;
}

bool ValidNode(const PoseCurveNode& node, bool so3_context, const PoseManifold& manifold, const double sun[3],
               double tolerance) {
  if (!ValidateRotation(node.pose) || !ValidateUnitVector(node.u) || !ValidateUnitVector(node.sky)) {
    return false;
  }
  double u[3];
  WorldToBody(node.pose, sun, u);
  for (int i = 0; i < 3; ++i) {
    if (std::abs(u[i] - node.u[i]) > tolerance) {
      return false;
    }
  }
  if (!so3_context) {
    if (!InManifold(manifold, node.param, tolerance)) {
      return false;
    }
    double pose[9];
    EulerPose(node.param[0], node.param[1], node.param[2], pose);
    for (int i = 0; i < 9; ++i) {
      if (std::abs(pose[i] - node.pose[i]) > tolerance) {
        return false;
      }
    }
  }
  return true;
}

enum class ProfileEvaluation { kLegacyCurve, kTirBoundary };

ProfileOptics OpticalAt(const PathIntrinsic& path, const double u[3], const CurveProfileOptions& options,
                        double* outgoing_body = nullptr,
                        ProfileEvaluation evaluation = ProfileEvaluation::kLegacyCurve) {
  ProfileOptics out;
  const auto& field = path.field();
  const int count = field.SlotCount();
  out.refractive_index = field.RefractiveIndex();
  if (evaluation == ProfileEvaluation::kLegacyCurve) {
    const FieldSample sample = path.EvaluateU(u);
    out.valid = sample.v_p;
    out.transmission = sample.t_p;
  }
  out.area = path.EvaluateAreaU(u);
  out.interfaces.resize(static_cast<size_t>(count));
  const double incident[3] = { -u[0], -u[1], -u[2] };
  const double identity[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
  double directions[3 * (kMaxFaceCount + 1)]{};
  double factors[kMaxFaceCount]{};
  PathOutputs detail{};
  detail.segment_directions = directions;
  detail.interface_transmittances = factors;
  double outgoing[3];
  ChainInterfaceDiagnostics<double> diag;
  const bool valid = TracePathChain(field.table(), field.slots(), count, out.refractive_index, incident, identity,
                                    outgoing, &detail, nullptr, &diag);
  if (evaluation == ProfileEvaluation::kTirBoundary) {
    // One evaluation owns validity, factors AND their product. A second instantiation
    // (e.g. the field's kEvaluateAll) can round differently near critical sqrt(d).
    out.valid = valid;
    out.transmission = valid ? detail.fresnel_transmission : 0.0;
  }
  if (valid && outgoing_body) {
    std::copy_n(outgoing, 3, outgoing_body);
  }
  // Partial prefix diagnostics survive a later optical refusal; its coefficients are only available
  // if that interface's factor was actually evaluated (a failed gate precedes the factor).
  for (int i = 0; i < count; ++i) {
    auto& face = out.interfaces[static_cast<size_t>(i)];
    if (i >= diag.reached) {
      continue;
    }
    face.reached = true;
    face.incidence = diag.incidence[i];
    face.discriminant = diag.discriminant[i];
    face.factor_available = valid || i < diag.reached - 1;
    if (face.factor_available) {
      face.factor = factors[i];
    }
    if (i == 0 || i == count - 1) {
      face.tir = ProfileTirState::kNotInternal;
    } else if (std::isfinite(face.discriminant) && face.incidence > 0.0) {
      face.tir = face.discriminant < 0.0 ? ProfileTirState::kTotal :
                 face.discriminant > 0.0 ? ProfileTirState::kPartial :
                                           ProfileTirState::kCritical;
    }
  }
  if (count >= 2) {
    for (int i : { 0, count - 1 }) {
      if (i < diag.reached && std::isfinite(diag.discriminant[i]) &&
          diag.discriminant[i] < options.grazing_discriminant) {
        out.grazing_accuracy_note = true;
      }
    }
  }
  return out;
}

CurveProfileNode PhysicsAt(const PoseCurveNode& node, bool so3_context, const PathIntrinsic& path,
                           const AxisPoseDensity& density, const PoseManifold& manifold, const double sun[3],
                           const std::vector<const PathIntrinsic*>& wavelengths, const CurveProfileOptions& options,
                           ProfileEvaluation evaluation = ProfileEvaluation::kLegacyCurve) {
  CurveProfileNode value;
  std::array<double, 9> pose;
  std::copy_n(node.pose, 9, pose.begin());
  value.rho = density.Evaluate(pose);
  value.log_rho = density.LogDensity(pose);
  value.context_valid = ValidNode(node, so3_context, manifold, sun, options.context_tolerance);
  if (!value.context_valid) {
    return value;
  }
  double outgoing_body[3];
  value.main = OpticalAt(path, node.u, options, outgoing_body, evaluation);
  if (value.main.valid && evaluation == ProfileEvaluation::kLegacyCurve) {
    double outgoing[3];
    BodyToWorld(node.pose, outgoing_body, outgoing);
    for (int i = 0; i < 3; ++i) {
      if (std::abs(node.sky[i] + outgoing[i]) > options.context_tolerance) {
        value.context_valid = false;
      }
    }
  }
  for (const auto* wavelength : wavelengths) {
    value.wavelengths.push_back(OpticalAt(*wavelength, node.u, options));
  }
  if (wavelengths.empty() && evaluation == ProfileEvaluation::kLegacyCurve) {
    value.wavelengths.push_back(value.main);
  }
  return value;
}

// Free-coordinate sky tensor. The same evaluator supplies both the fold coefficient and the
// chromatic corrector's desingularized defining equation; no finite-difference path exists.
struct SkyTensor {
  bool valid = false;
  Jet2<2> sky[3];
  Jet2<2> interfaces[kMaxFaceCount];
  double j_reg = 0.0;
  double grad_reg[2]{};
};

SkyTensor TensorAt(const FaceNormalTable& table, const int* slots, int slot_count, double index,
                   const PoseManifold& manifold, const double sun[3], const double param[3]) {
  SkyTensor out;
  int axes[3];
  const int dim = manifold.FreeAxes(axes);
  Jet2<2> angle[3] = { param[0], param[1], param[2] };
  for (int i = 0; i < dim && i < 2; ++i) {
    angle[axes[i]] = Jet2<2>::Variable(param[axes[i]], i);
  }
  Jet2<2> pose[9];
  EulerPose(angle[0], angle[1], angle[2], pose);
  const Jet2<2> incident[3] = { -sun[0], -sun[1], -sun[2] };
  Jet2<2> outgoing[3];
  ChainInterfaceDiagnostics<Jet2<2>> diag;
  if (!TracePathChain(table, slots, slot_count, Jet2<2>(index), incident, pose, outgoing, nullptr, nullptr, &diag)) {
    return out;
  }
  double x[3], a[3], b[3];
  for (int i = 0; i < 3; ++i) {
    out.sky[i] = -outgoing[i];
    x[i] = out.sky[i].a;
    a[i] = out.sky[i].v[0];
    b[i] = out.sky[i].v[1];
    if (!std::isfinite(x[i]) || !std::isfinite(a[i]) || !std::isfinite(b[i])) {
      return out;
    }
    for (int j = 0; j < dim; ++j) {
      for (int k = 0; k < dim; ++k) {
        if (!std::isfinite(out.sky[i].h[j][k])) {
          return out;
        }
      }
    }
  }
  for (int i = 0; i < slot_count; ++i) {
    out.interfaces[i] = diag.discriminant[i];
  }
  double cross[3];
  so3::Cross3(a, b, cross);
  const double j = so3::Dot3(x, cross);
  const Jet2<2> w = slot_count >= 2 ? diag.discriminant[0] * diag.discriminant[slot_count - 1] : Jet2<2>(1.0);
  out.j_reg = w.a * j;
  for (int k = 0; k < dim; ++k) {
    double da[3], db[3], dcross1[3], dcross2[3];
    for (int i = 0; i < 3; ++i) {
      da[i] = out.sky[i].h[0][k];
      db[i] = out.sky[i].h[1][k];
    }
    so3::Cross3(da, b, dcross1);
    so3::Cross3(a, db, dcross2);
    // sky_q . (sky_q0 x sky_q1) vanishes algebraically for k=0,1.
    out.grad_reg[k] = w.v[k] * j + w.a * (so3::Dot3(x, dcross1) + so3::Dot3(x, dcross2));
  }
  out.valid = std::isfinite(out.j_reg) && std::isfinite(out.grad_reg[0]) && std::isfinite(out.grad_reg[1]);
  return out;
}

SkyTensor TensorAt(const PathIntrinsic& path, const PoseManifold& manifold, const double sun[3],
                   const double param[3]) {
  const auto& f = path.field();
  return TensorAt(f.table(), f.slots(), f.SlotCount(), f.RefractiveIndex(), manifold, sun, param);
}

ProfileGeometry FoldGeometry(const SkyTensor& jet, const CurveProfileOptions& options) {
  ProfileGeometry out;
  out.status = ProfileGeometryStatus::kUnavailable;
  if (!jet.valid) {
    return out;
  }
  double a[3], b[3], x[3];
  for (int i = 0; i < 3; ++i) {
    a[i] = jet.sky[i].v[0];
    b[i] = jet.sky[i].v[1];
    x[i] = jet.sky[i].a;
  }
  const double g00 = so3::Dot3(a, a), g01 = so3::Dot3(a, b), g11 = so3::Dot3(b, b);
  const double theta = 0.5 * std::atan2(2.0 * g01, g00 - g11);
  const double c = std::cos(theta), s = std::sin(theta);
  const double kernel[2] = { -s, c };
  double image[3], residual[3];
  for (int i = 0; i < 3; ++i) {
    image[i] = c * a[i] + s * b[i];
    residual[i] = -s * a[i] + c * b[i];
  }
  out.sigma1 = so3::Norm3(image);
  out.sigma2 = so3::Norm3(residual);
  if (!(out.sigma1 > 0.0)) {
    out.status = ProfileGeometryStatus::kDegenerate;
    return out;
  }
  if (out.sigma2 / out.sigma1 > options.rank_relative_tolerance) {
    out.status = ProfileGeometryStatus::kNotCaustic;
    return out;
  }
  for (double& v : image) {
    v /= out.sigma1;
  }
  so3::Cross3(x, image, out.sky_normal.data());
  const double normal_length = so3::Norm3(out.sky_normal.data());
  if (!(normal_length > 0.0)) {
    out.status = ProfileGeometryStatus::kDegenerate;
    return out;
  }
  for (double& v : out.sky_normal) {
    v /= normal_length;
  }
  out.kernel = { kernel[0], kernel[1] };
  double beta = 0.0;
  for (int i = 0; i < 3; ++i) {
    double contraction = 0.0;
    for (int j = 0; j < 2; ++j) {
      for (int k = 0; k < 2; ++k) {
        contraction += kernel[j] * jet.sky[i].h[j][k] * kernel[k];
      }
    }
    beta += 0.5 * out.sky_normal[static_cast<size_t>(i)] * contraction;
  }
  out.lateral_beta = beta;
  // Euler angles are radians; below this scale the lateral curvature is numerically
  // unresolved. Test before inversion, including at isolated cusps on ordinary arcs.
  if (std::abs(beta) <= 1e-9 * std::max(1.0, out.sigma1)) {
    out.status = ProfileGeometryStatus::kDegenerate;
    return out;
  }
  out.fold_concentration = 1.0 / (out.sigma1 * std::sqrt(std::abs(beta)));
  out.status = ProfileGeometryStatus::kAvailable;
  return out;
}

ProfileGeometry GeometryAt(const PathIntrinsic& path, const PoseCurveNode& node, PoseCurveKind kind,
                           const PoseManifold& manifold, const double sun[3], const CurveProfileOptions& options) {
  ProfileGeometry out;
  if (kind == PoseCurveKind::kSkyFiber) {
    const auto& field = path.field();
    const double incident[3] = { -sun[0], -sun[1], -sun[2] };
    const auto diag = EvaluatePathDiagnostics(field.table(), field.slots(), field.SlotCount(), field.RefractiveIndex(),
                                              incident, node.pose);
    out.status = ProfileGeometryStatus::kUnavailable;
    if (diag.jacobian.available) {
      out.sigma1 = diag.jacobian.singular_values[0];
      out.sigma2 = diag.jacobian.singular_values[1];
      out.inverse_normal_jacobian = 1.0 / diag.jacobian.value;
      out.status = diag.jacobian.value > 0.0 ? ProfileGeometryStatus::kAvailable : ProfileGeometryStatus::kDegenerate;
    }
    return out;
  }
  if (kind == PoseCurveKind::kFamily1D) {
    out.status = ProfileGeometryStatus::kUnavailable;
    int axes[3];
    manifold.FreeAxes(axes);
    const auto& field = path.field();
    const auto jet =
        caustic_detail::Evaluate1DAtPose(field.table(), field.slots(), field.SlotCount(), field.RefractiveIndex(), sun,
                                         node.param, axes[0], nullptr, false);
    if (jet.valid) {
      out.sigma1 = jet.sky_speed;
      out.sigma2 = 0.0;
      // A stationary point can coincide with an optical boundary without an interior
      // sign flip (and hence without a stationary event). Never invert numerical zero.
      out.status = out.sigma1 > caustic_detail::NumericalZeroSigmaFloor(jet.margin.min_effective_margin) ?
                       ProfileGeometryStatus::kAvailable :
                       ProfileGeometryStatus::kDegenerate;
      if (out.status == ProfileGeometryStatus::kAvailable) {
        out.inverse_normal_jacobian = 1.0 / out.sigma1;
      }
    }
    return out;
  }
  if (kind != PoseCurveKind::kCaustic2D) {
    return out;
  }
  return FoldGeometry(TensorAt(path, manifold, sun, node.param), options);
}

bool ValidChromaticOptions(const ProfileChromaticOptions& o) {
  return std::isfinite(o.parameter_tolerance) && o.parameter_tolerance >= kRelativeRoundoff &&
         o.parameter_tolerance <= 1e-3 && std::isfinite(o.max_travel) && o.max_travel > 0.0 &&
         o.max_travel <= math::kPiD && o.maximum_iterations > 0 && o.maximum_iterations <= 128;
}

void UpdateNode(PoseCurveNode* node, const double sun[3], const SkyTensor& jet) {
  EulerPose(node->param[0], node->param[1], node->param[2], node->pose);
  WorldToBody(node->pose, sun, node->u);
  for (int i = 0; i < 3; ++i) {
    node->sky[i] = jet.sky[i].a;
  }
}

}  // namespace

ProfileGeometry EvaluateCausticGeometry(const FaceNormalTable& table, const int* slots, int slot_count, double index,
                                        const PoseManifold& manifold, const double sun[3], const PoseCurveNode& node) {
  return FoldGeometry(TensorAt(table, slots, slot_count, index, manifold, sun, node.param), {});
}

CurveProfile EvaluateCurveProfile(const PoseCurve& curve, const PathIntrinsic& main_path,
                                  const AxisPoseDensity& density, const PoseManifold& manifold, const double sun[3],
                                  const std::vector<const PathIntrinsic*>& wavelengths,
                                  const CurveProfileOptions& options) {
  if (!ValidOptions(options) || !ValidateUnitVector(sun) || !CorrectDimension(curve.kind, manifold)) {
    throw std::invalid_argument("CurveProfile requires valid options, unit sun and a compatible manifold");
  }
  for (const auto* path : wavelengths) {
    if (!path || path->faces() != main_path.faces()) {
      throw std::invalid_argument("CurveProfile wavelengths require the same literal path");
    }
  }
  CurveProfile out;
  out.kind = curve.kind;
  out.coverage = curve.coverage;
  out.nodes.reserve(curve.nodes.size());
  for (const auto& node : curve.nodes) {
    auto value = PhysicsAt(node, curve.kind == PoseCurveKind::kSkyFiber, main_path, density, manifold, sun, wavelengths,
                           options);
    if (value.context_valid) {
      const int index = static_cast<int>(&node - curve.nodes.data());
      const bool point_image =
          (curve.kind == PoseCurveKind::kCaustic2D || curve.kind == PoseCurveKind::kFamily1D) &&
          std::any_of(curve.segments.begin(), curve.segments.end(), [&](const CurveSegment& s) {
            return s.kind == CurveSegmentKind::kPointImage && s.start_idx <= index && index <= s.end_idx;
          });
      // A constant-sky pose fiber has no one-dimensional image Jacobian or fold factor.
      if (point_image) {
        value.geometry.status = ProfileGeometryStatus::kNotApplicable;
      } else {
        value.geometry = GeometryAt(main_path, node, curve.kind, manifold, sun, options);
      }
    } else {
      value.geometry.status = ProfileGeometryStatus::kInvalidNode;
    }
    out.nodes.push_back(std::move(value));
  }
  return out;
}

TirProfile EvaluateTirProfile(const BoundaryArc& arc, const PathIntrinsic& path, const AxisPoseDensity& density,
                              const PoseManifold& manifold, const double sun[3], const CurveProfileOptions& options,
                              const DiscoveryStop* stop) {
  if (arc.kind != BoundaryKind::kInternalTir || !ValidOptions(options) || !ValidateUnitVector(sun) ||
      !manifold.IsValid() || manifold.Dimension() != 2) {
    throw std::invalid_argument("TIR profile requires an internal TIR piece and valid Q2 context/options");
  }
  TirProfile out;
  const auto& field = path.field();
  int axes[3];
  manifold.FreeAxes(axes);
  const CausticContinuationParams params;
  const caustic_detail::Context2D context(field.table(), field.slots(), field.SlotCount(), field.RefractiveIndex(), sun,
                                          manifold, axes[0], axes[1], params);
  out.nodes.reserve(arc.nodes.size());
  for (const auto& boundary : arc.nodes) {
    if (caustic_detail::CheckStop(stop)) {
      out.stop_requested = true;
      break;
    }
    const auto& node = boundary.geometry;
    // Validate sky with the SAME exact-slab-aware projection that produced the boundary.
    // Raw exit Snell cancellation loses sqrt(eps) near grazing even with exact pose/u;
    // it is still the optical-factor authority, but not a competing sky/context authority.
    auto value = PhysicsAt(node, false, path, density, manifold, sun, {}, options, ProfileEvaluation::kTirBoundary);
    const auto projected = caustic_detail::Evaluate2DJet1(context, boundary.q, false);
    value.context_valid &= projected.valid;
    if (projected.valid) {
      for (int k = 0; k < 3; ++k) {
        value.context_valid &= std::abs(projected.sky[k] - node.sky[k]) <= options.context_tolerance;
      }
    }
    auto& geometry = value.geometry;
    geometry.status = ProfileGeometryStatus::kUnavailable;
    geometry.sigma1 = node.sigma1;
    geometry.sigma2 = node.sigma2;
    if (!value.context_valid) {
      geometry.status = ProfileGeometryStatus::kInvalidNode;
    } else if (std::isfinite(boundary.sky_jacobian) && std::isfinite(node.sigma1) && std::isfinite(node.sigma2)) {
      if (!(node.sigma1 > 0) || node.sigma2 / node.sigma1 <= options.rank_relative_tolerance ||
          boundary.sky_jacobian == 0) {
        geometry.status = ProfileGeometryStatus::kDegenerate;
      } else {
        geometry.status = ProfileGeometryStatus::kAvailable;
        geometry.inverse_normal_jacobian = 1 / std::abs(boundary.sky_jacobian);
      }
    }
    out.nodes.push_back(std::move(value));
  }
  return out;
}

void RefineFiberPoseCurve(PoseCurve* curve, const PathIntrinsic& path, const double sun[3], const double sky[3],
                          const ContinuationParams& continuation, const CurveRefinementParams& params,
                          const AxisPoseDensity* density) {
  if (curve->kind != PoseCurveKind::kSkyFiber || curve->nodes.size() < 2) {
    return;
  }
  const auto& f = path.field();
  const double incident[3] = { -sun[0], -sun[1], -sun[2] }, target[3] = { -sky[0], -sky[1], -sky[2] };
  const IcePathMap map(f.table(), f.slots(), f.SlotCount(), f.RefractiveIndex(), incident);
  const auto chart = MakeTargetChart(target);
  const double tau = continuation.residual_tolerance + continuation.relative_residual_tolerance;
  auto interpolate = [&](const PoseCurveNode& left, const PoseCurveNode& right,
                         double t) -> std::optional<PoseCurveNode> {
    double relative[9], delta[3], step[9], raw[9];
    so3::MatTMul(left.pose, right.pose, relative);
    so3::Log(relative, delta);
    for (double& v : delta) {
      v *= t;
    }
    so3::Exp(delta, step);
    so3::MatMul(left.pose, step, raw);
    PoseCurveNode node;
    const double residual = NewtonCorrect(map, chart, tau * kNewtonStopFraction, raw, node.pose);
    double outgoing[3];
    if (!(residual <= tau) || !TracePathChain(f.table(), f.slots(), f.SlotCount(), f.RefractiveIndex(), incident,
                                              node.pose, outgoing, nullptr, nullptr)) {
      return std::nullopt;
    }
    double error[3];
    for (int k = 0; k < 3; ++k) {
      error[k] = outgoing[k] - target[k];
      node.sky[k] = -outgoing[k];
    }
    const double span = so3::Distance(left.pose, right.pose);
    const double a = so3::Distance(left.pose, node.pose), b = so3::Distance(node.pose, right.pose);
    if (!(so3::Norm3(error) <= tau && a > 1e-6 && b > 1e-6 && a < span && b < span)) {
      return std::nullopt;
    }
    WorldToBody(node.pose, sun, node.u);
    PoseToEulerRad(node.pose, node.param);
    node.arclength = left.arclength + t * (right.arclength - left.arclength);
    return node;
  };
  auto channels = [&](const PoseCurveNode& node) {
    const auto optics = OpticalAt(path, node.u, {});
    const auto geometry = GeometryAt(path, node, curve->kind, {}, sun, {});
    return std::array<double, 4>{ optics.area.value, optics.transmission, geometry.inverse_normal_jacobian,
                                  std::numeric_limits<double>::quiet_NaN() };
  };
  auto event_value = [&](const PoseCurveNode& node, int index) {
    const auto optics = OpticalAt(path, node.u, {});
    return index < 0 ? optics.area.value : optics.interfaces[static_cast<size_t>(index)].discriminant;
  };
  std::map<double, PoseCurveNode> roots;
  auto locate = [&](const PoseCurveNode& left, const PoseCurveNode& right, int index, const PoseCurveNode& coarse_left,
                    const PoseCurveNode& coarse_right) {
    const double value = event_value(left, index);
    const auto positive = [&](double v) { return v > 0.0; };
    if (!std::isfinite(value) || !std::isfinite(event_value(right, index)) ||
        positive(value) == positive(event_value(right, index))) {
      return;
    }
    double lo = 0, hi = 1;
    PoseCurveNode root = positive(value) ? right : left;  // keep the zero-area side of a cutoff
    for (int i = 0; i < 40; ++i) {
      const double t = 0.5 * (lo + hi);
      const double s = left.arclength + t * (right.arclength - left.arclength);
      auto mid = interpolate(coarse_left, coarse_right,
                             (s - coarse_left.arclength) / (coarse_right.arclength - coarse_left.arclength));
      if (!mid) {
        break;
      }
      const double v = event_value(*mid, index);
      if (!std::isfinite(v)) {
        return;
      }
      if (index >= 0 || !positive(v)) {
        root = *mid;
      }
      (positive(v) == positive(value) ? lo : hi) = t;
    }
    CurveEvent event;
    event.kind = index < 0 ? CurveEventKind::kCorridorCutoff : CurveEventKind::kTirOnset;
    event.detail_index = index;
    event.arclength = root.arclength;
    std::copy_n(root.pose, 9, event.pose);
    std::copy_n(root.param, 3, event.param);
    std::copy_n(root.sky, 3, event.sky);
    roots.emplace(root.arclength, root);
    curve->events.push_back(event);
  };
  // Probe beyond endpoint signs: finite corridors can open and close within one coarse step.
  // The overlap-margin peak search also exposes lobes narrower than the section spacing.
  for (size_t i = 1; i < curve->nodes.size(); ++i) {
    const auto& left = curve->nodes[i - 1];
    const auto& right = curve->nodes[i];
    std::map<double, PoseCurveNode> probes{ { 0, left }, { 1, right } };
    for (int j = 1; j < 16; ++j) {
      if (auto mid = interpolate(left, right, j / 16.0)) {
        probes.emplace(j / 16.0, *mid);
      }
    }
    auto margin = [&](const PoseCurveNode& node) {
      const double body[3] = { -node.u[0], -node.u[1], -node.u[2] };
      return path.corridor().OverlapMargin(body, f.RefractiveIndex());
    };
    // One-sided brackets at coarse nodes cover both adjoining sections (also at a closed seam).
    // Excluding their endpoints would lose peaks closer to a node than the section spacing.
    for (auto p = probes.begin(); p != probes.end(); ++p) {
      const auto before = p == probes.begin() ? p : std::prev(p);
      const auto after = std::next(p) == probes.end() ? p : std::next(p);
      if (event_value(p->second, -1) > 0 || (before != p && margin(p->second) <= margin(before->second)) ||
          (after != p && margin(p->second) <= margin(after->second))) {
        continue;
      }
      double lo = before->first, hi = after->first;
      for (int j = 0; j < 24; ++j) {
        const double a = lo + (hi - lo) / 3, b = hi - (hi - lo) / 3;
        const auto a_node = interpolate(left, right, a), b_node = interpolate(left, right, b);
        if (!a_node || !b_node) {
          break;
        }
        if (margin(*a_node) < margin(*b_node)) {
          lo = a;
        } else {
          hi = b;
        }
      }
      if (auto peak = interpolate(left, right, 0.5 * (lo + hi)); peak && event_value(*peak, -1) > 0) {
        probes.emplace(0.5 * (lo + hi), *peak);
      }
    }
    for (auto l = probes.begin(), r = std::next(l); r != probes.end(); l = r++) {
      locate(l->second, r->second, -1, left, right);
      for (int k = 1; k < f.SlotCount() - 1; ++k) {
        locate(l->second, r->second, k, left, right);
      }
    }
  }
  CurveRefinementCallbacks cb;
  cb.midpoint = [&](const PoseCurveNode& a, const PoseCurveNode& b) { return interpolate(a, b, 0.5); };
  cb.quantities = channels;
  cb.event_node = [&](const CurveEvent& e) -> std::optional<PoseCurveNode> {
    const auto it = roots.find(e.arclength);
    return it == roots.end() ? std::nullopt : std::optional<PoseCurveNode>(it->second);
  };
  cb.distance = [](const PoseCurveNode& a, const PoseCurveNode& b) { return so3::Distance(a.pose, b.pose); };
  RefinePoseCurve(curve, cb, params, density);
  std::stable_sort(curve->events.begin(), curve->events.end(),
                   [](const CurveEvent& a, const CurveEvent& b) { return a.arclength < b.arclength; });
  std::vector<CurveSegment> segments;
  for (const auto& segment : curve->segments) {
    int start = segment.start_idx;
    for (int i = start + 1; i <= segment.end_idx; ++i) {
      const bool cutoff = std::any_of(curve->events.begin(), curve->events.end(), [&](const CurveEvent& e) {
        return e.kind == CurveEventKind::kCorridorCutoff && e.arclength == curve->nodes[i].arclength;
      });
      if (cutoff || i == segment.end_idx) {
        const int middle = (start + i) / 2;
        const auto mid = cb.midpoint(curve->nodes[middle], curve->nodes[middle + 1]);
        segments.push_back({ start, i, segment.kind, event_value(mid ? *mid : curve->nodes[middle], -1) > 0 });
        start = i;
      }
    }
  }
  curve->segments = std::move(segments);
}

CurveProfileNode EvaluateCollapsedSampleProfile(PoseCurveNode& node, bool main_valid, const double fallback_sky[3],
                                                const PathIntrinsic& path, const AxisPoseDensity& density,
                                                const PoseManifold& manifold, const double sun[3],
                                                const std::vector<const PathIntrinsic*>& wavelengths) {
  if (main_valid) {
    const auto& f = path.field();
    const auto jet = caustic_detail::Evaluate1DAlongTangent(f.table(), f.slots(), f.SlotCount(), f.RefractiveIndex(),
                                                            sun, node.param, node.tangent, nullptr, false, false);
    node.sigma1 = node.sky_speed = jet.valid ? jet.sky_speed : std::numeric_limits<double>::quiet_NaN();
  }
  PoseCurve sample;
  sample.kind = PoseCurveKind::kCollapsed2D;
  sample.nodes.push_back(node);
  if (!main_valid && ValidateRotation(node.pose)) {
    // Context-only placeholder: the published sample keeps its unavailable sky.
    std::copy_n(fallback_sky, 3, sample.nodes.front().sky);
  }
  auto profile = EvaluateCurveProfile(sample, path, density, manifold, sun, wavelengths).nodes.front();
  if (profile.wavelengths.empty()) {
    for (const auto* wavelength : wavelengths) {
      ProfileOptics value;
      value.refractive_index = wavelength->field().RefractiveIndex();
      profile.wavelengths.push_back(std::move(value));
    }
  }
  profile.context_valid = main_valid && profile.context_valid;
  return profile;
}

ProfileExpansion ExpandProfileNode(const PathIntrinsic& path, const PoseCurveNode& node) {
  ProfileExpansion out;
  if (!ValidateUnitVector(node.u)) {
    return out;
  }
  CorridorDiagnostics diag;
  out.area = path.EvaluateAreaU(node.u, &diag);
  if (out.area.status != EntryMeasureStatus::kOk) {
    return out;
  }
  const auto& field = path.field();
  const int count = field.SlotCount();
  const double incident[3] = { -node.u[0], -node.u[1], -node.u[2] };
  const double identity[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
  double directions[3 * (kMaxFaceCount + 1)];
  double factors[kMaxFaceCount];
  PathOutputs detail{};
  detail.segment_directions = directions;
  detail.interface_transmittances = factors;
  if (!EvaluatePath(field.table(), field.slots(), count, field.RefractiveIndex(), incident, identity, &detail)) {
    return out;
  }
  out.status = path.RecoverRepresentativePath(diag, &out.path);
  if (out.status == RecoveryStatus::kOk) {
    out.interface_factors.assign(factors, factors + count);
    for (int i = 0; i <= count; ++i) {
      out.directions.push_back({ directions[3 * i], directions[3 * i + 1], directions[3 * i + 2] });
    }
  }
  return out;
}

ProfileChromaticPoint RetraceProfileSeed(const PathIntrinsic& path, PoseCurveKind kind, const PoseManifold& manifold,
                                         const double sun[3], const PoseCurveNode& seed, int internal_index,
                                         const ProfileChromaticOptions& options) {
  ProfileChromaticPoint out;
  out.node = seed;
  if (kind != PoseCurveKind::kFamily1D && kind != PoseCurveKind::kCaustic2D) {
    out.status = ProfileSolveStatus::kUnsupported;
    return out;
  }
  const bool valid_index =
      internal_index == -1 || (internal_index >= 1 && internal_index < path.field().SlotCount() - 1);
  if (!ValidChromaticOptions(options) || !ValidateUnitVector(sun) || !CorrectDimension(kind, manifold) ||
      !ValidNode(seed, kind == PoseCurveKind::kSkyFiber, manifold, sun, CurveProfileOptions{}.context_tolerance) ||
      !valid_index) {
    return out;
  }
  int axes[3];
  const int dim = manifold.FreeAxes(axes);
  double section[2]{};
  if (dim == 2 && internal_index == -1) {
    section[0] = seed.tangent[axes[0]];
    section[1] = seed.tangent[axes[1]];
    const double norm = std::hypot(section[0], section[1]);
    if (!(norm > 0.0) || !std::isfinite(norm)) {
      return out;
    }
    section[0] /= norm;
    section[1] /= norm;
  }
  out.status = ProfileSolveStatus::kIterationLimit;
  // A corrected node is a new point, not an accepted continuation sample: inherited differential
  // diagnostics must not masquerade as recomputed ones.
  out.node.sky_speed = out.node.sigma1 = out.node.sigma2 = std::numeric_limits<double>::quiet_NaN();
  out.node.arclength = std::numeric_limits<double>::quiet_NaN();
  for (int iteration = 0; iteration < options.maximum_iterations; ++iteration) {
    out.iterations = iteration + 1;
    EulerPose(out.node.param[0], out.node.param[1], out.node.param[2], out.node.pose);
    WorldToBody(out.node.pose, sun, out.node.u);
    std::fill_n(out.node.sky, 3, std::numeric_limits<double>::quiet_NaN());
    if (!InManifold(manifold, out.node.param, CurveProfileOptions{}.context_tolerance)) {
      out.status = ProfileSolveStatus::kOutsideDomain;
      return out;
    }
    const auto jet = TensorAt(path, manifold, sun, out.node.param);
    if (!jet.valid) {
      out.status = ProfileSolveStatus::kOpticallyInvalid;
      return out;
    }
    UpdateNode(&out.node, sun, jet);
    double delta[2]{};
    if (dim == 1) {
      if (internal_index >= 0) {
        const auto& d = jet.interfaces[internal_index];
        if (!std::isfinite(d.v[0]) || d.v[0] == 0.0) {
          out.status = ProfileSolveStatus::kDegenerate;
          return out;
        }
        delta[0] = -d.a / d.v[0];
      }
    } else {
      const double a = jet.grad_reg[0], b = jet.grad_reg[1];
      double c, d, residual;
      if (internal_index >= 0) {
        const auto& disc = jet.interfaces[internal_index];
        c = disc.v[0];
        d = disc.v[1];
        residual = disc.a;
      } else {
        c = section[0];
        d = section[1];
        residual =
            c * (out.node.param[axes[0]] - seed.param[axes[0]]) + d * (out.node.param[axes[1]] - seed.param[axes[1]]);
      }
      const double scale = std::hypot(a, b) * std::hypot(c, d);
      const double det = a * d - b * c;
      if (!std::isfinite(scale) || !std::isfinite(det) || !(scale > 0.0) ||
          std::abs(det) <= kRelativeRoundoff * scale) {
        out.status = ProfileSolveStatus::kDegenerate;
        return out;
      }
      delta[0] = (-jet.j_reg * d + b * residual) / det;
      delta[1] = (-a * residual + jet.j_reg * c) / det;
    }
    out.correction_rad = std::hypot(delta[0], delta[1]);
    if (!std::isfinite(out.correction_rad)) {
      out.status = ProfileSolveStatus::kDegenerate;
      return out;
    }
    if (out.correction_rad <= options.parameter_tolerance) {
      out.status = ProfileSolveStatus::kConverged;
      return out;
    }
    if (out.travelled_rad + out.correction_rad > options.max_travel) {
      out.status = ProfileSolveStatus::kTravelLimit;
      return out;
    }
    if (iteration + 1 == options.maximum_iterations) {
      return out;
    }
    for (int i = 0; i < dim; ++i) {
      out.node.param[axes[i]] += delta[i];
    }
    out.travelled_rad += out.correction_rad;
  }
  return out;
}

ProfileChromaticDisplacement ProfileChromaticShift(const PathIntrinsic& red, const PathIntrinsic& blue,
                                                   PoseCurveKind kind, const PoseManifold& manifold,
                                                   const double sun[3], const PoseCurveNode& seed, int internal_index,
                                                   const ProfileChromaticOptions& options) {
  ProfileChromaticDisplacement out;
  if (red.faces() != blue.faces()) {
    return out;
  }
  out.red = RetraceProfileSeed(red, kind, manifold, sun, seed, internal_index, options);
  out.blue = RetraceProfileSeed(blue, kind, manifold, sun, seed, internal_index, options);
  out.available = out.red.status == ProfileSolveStatus::kConverged && out.blue.status == ProfileSolveStatus::kConverged;
  if (out.available) {
    for (int i = 0; i < 3; ++i) {
      out.dx[static_cast<size_t>(i)] = out.blue.node.sky[i] - out.red.node.sky[i];
    }
    out.angle_rad = so3::AngleBetween(out.red.node.sky, out.blue.node.sky);
  }
  return out;
}

ProfileFiberLink LinkProfileFiber(IceDiscovery& discovery, const PoseCurveNode& node,
                                  const ProfileFiberOptions& options, const DiscoveryStop* stop) {
  ProfileFiberLink out;
  if (!ValidateRotation(node.pose) || !ValidateUnitVector(node.sky) || !ValidateParams(options.continuation) ||
      options.sample_count < 2 || !std::isfinite(options.band_half_width) || options.band_half_width <= 0.0 ||
      options.band_half_width > math::kPiD || !std::isfinite(options.cluster_radius) || options.cluster_radius <= 0.0 ||
      options.cluster_radius > math::kPiD || !std::isfinite(options.dedup_distance) || options.dedup_distance <= 0.0 ||
      options.dedup_distance > math::kPiD) {
    return out;
  }
  if (stop && stop->Stopped()) {
    out.stop_requested = true;
    out.status = ProfileFiberStatus::kStopped;
    return out;
  }
  const double target[3] = { -node.sky[0], -node.sky[1], -node.sky[2] };
  double corrected[9];
  out.hot_seed_admitted = discovery.Admit(MakeTargetChart(target), options.continuation, node.pose, corrected);
  out.output = discovery.Discover(target, options.sample_count, options.band_half_width, node.pose, 1,
                                  options.cluster_radius, options.dedup_distance, options.continuation, stop);
  out.stop_requested = stop && stop->Stopped();
  if (out.hot_seed_admitted && !out.stop_requested) {
    out.output.reach_status = DiscoveryReachStatus::kBandHasCandidates;
  }
  if (out.hot_seed_admitted) {
    for (size_t i = 0; i < out.output.components.size(); ++i) {
      const auto& component = out.output.components[i];
      if (so3::Distance(corrected, component.seed) < options.dedup_distance ||
          DistanceToCurve(corrected, component.forward) < options.dedup_distance ||
          DistanceToCurve(corrected, component.backward) < options.dedup_distance) {
        out.hot_component = static_cast<int>(i);
        out.status = ProfileFiberStatus::kConverged;
        return out;
      }
    }
  }
  out.status = stop && stop->Stopped() ? ProfileFiberStatus::kStopped :
               out.hot_seed_admitted   ? ProfileFiberStatus::kNotConverged :
                                         ProfileFiberStatus::kSeedRejected;
  return out;
}

}  // namespace lumice::analytic
