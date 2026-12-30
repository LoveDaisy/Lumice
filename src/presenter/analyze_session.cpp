#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "presenter/analyze_viewmodel.hpp"

namespace lumice {
namespace presenter {
namespace {
template <class T, void (*Destroy)(T**)>
struct Release {
  void operator()(T* value) const { Destroy(&value); }
};
using Path = std::unique_ptr<LUMICE_AnalyzePath, Release<LUMICE_AnalyzePath, LUMICE_AnalyzePathDestroy>>;

bool UnitDirection(const std::array<double, 3>& v) {
  double norm = 0;
  for (double x : v) {
    if (!std::isfinite(x)) {
      return false;
    }
    norm += x * x;
  }
  return std::abs(norm - 1) <= 1e-10;
}

const char* EvidenceName(EvidenceState state) {
  switch (state) {
    case EvidenceState::kCertified:
      return "certified";
    case EvidenceState::kFinite:
      return "finite";
    case EvidenceState::kRefused:
      return "refused";
    case EvidenceState::kUnevaluated:
      return "unevaluated";
  }
  return "unknown evidence";
}

const char* McName(McAnnotation mc) {
  switch (mc) {
    case McAnnotation::kAgrees:
      return "agrees: forward rendering has signal";
    case McAnnotation::kSilent:
      return "silent: no signal seen, not zero support";
    case McAnnotation::kConflicts:
      return "conflicts: check the model, implementation and comparison scope";
    case McAnnotation::kNotRun:
      return "not-run";
  }
  return "unknown MC annotation";
}

void Integrate(FiberComponent& component) {
  double integral = 0;
  bool available = false;
  for (size_t i = 1; i < component.samples.size(); ++i) {
    const auto& left = component.samples[i - 1];
    const double step = component.samples[i].arclength_rad - left.arclength_rad;
    if (left.product && std::isfinite(step) && step >= 0) {
      integral += *left.product * step;
      available = true;
    } else {
      ++component.skipped_segments;
    }
  }
  if (available && std::isfinite(integral)) {
    component.integral = integral;
  }
}
}  // namespace

std::string SummarizeClaim(const Claim& claim) {
  std::string text = std::string(EvidenceName(claim.state)) + ": ";
  if (claim.state == EvidenceState::kRefused || claim.state == EvidenceState::kUnevaluated) {
    text += claim.reason.empty() ? "reason unavailable" : claim.reason;
  } else {
    text += claim.content;
    text += "; method=" + (claim.method.empty() ? std::string("not supplied") : claim.method);
    if (claim.state == EvidenceState::kFinite) {
      text += "; coverage=" + (claim.coverage.empty() ? std::string("not supplied") : claim.coverage);
      text += "; a finite zero does not prove absence";
    }
  }
  text += "; MC ";
  text += McName(claim.mc);
  return text;
}

LUMICE_ErrorCode ExplainTerrain(const AnalyzeResult& result, std::vector<Claim>& out) {
  LUMICE_AnalyzeCriticalPoints terrain{};
  const auto error = LUMICE_AnalyzeGetCriticalPoints(result.get(), &terrain);
  if (error != LUMICE_OK) {
    return error;
  }
  std::ostringstream coverage;
  if (terrain.coverage_certified) {
    coverage << "constant slab algebra covers the whole degenerate critical set";
  } else {
    coverage << "sphere multistart: " << terrain.seeds_attempted << '/' << terrain.seeds_planned << " seeds, "
             << terrain.converged_seeds << " converged, " << terrain.failed_seeds << " failed, "
             << terrain.nonfinite_jets << " nonfinite jets; no completeness certificate";
  }
  std::vector<Claim> claims;
  for (int i = 0; i < terrain.point_count; ++i) {
    const auto& point = terrain.points[i];
    const char* names[]{ "minimum", "maximum", "saddle", "degenerate critical point", "unavailable classification" };
    std::ostringstream content;
    content << "Interior D_P " << (point.kind >= 0 && point.kind < 5 ? names[point.kind] : "unknown critical point")
            << ": deviation=" << point.value * 180 / 3.14159265358979323846 << " deg; Hessian eigenvalues=("
            << point.eigenvalues[0] << ", " << point.eigenvalues[1] << ")";
    if (point.singularity == 1) {
      content << "; finite jump for a smooth nonzero area weight";
    } else if (point.singularity == 2) {
      content << "; logarithmic divergence for a smooth nonzero area weight";
    } else {
      content << "; no nondegenerate jump/divergence classification";
    }
    content << "; not a visibility or arbitrary-density brightness claim";
    claims.push_back({ EvidenceState::kFinite,
                       McAnnotation::kNotRun,
                       content.str(),
                       "metric-regularized Riemannian Hessian inertia",
                       coverage.str(),
                       {} });
  }
  if (terrain.constant_field) {
    claims.push_back({ terrain.coverage_certified ? EvidenceState::kCertified : EvidenceState::kFinite,
                       McAnnotation::kNotRun,
                       "Constant D_P field=" + std::to_string(terrain.constant_value) +
                           " rad: critical set is not isolated; Hessian classification degenerate",
                       "constant slab algebra",
                       coverage.str(),
                       {} });
  } else if (claims.empty()) {
    claims.push_back({ EvidenceState::kFinite,
                       McAnnotation::kNotRun,
                       "No isolated interior critical point found",
                       "metric-regularized Riemannian Newton search",
                       coverage.str(),
                       {} });
  }
  if (terrain.status != 0) {
    claims.push_back({ EvidenceState::kRefused,
                       McAnnotation::kNotRun,
                       {},
                       {},
                       {},
                       terrain.status == 1 ? "cancelled: partial critical-terrain search" :
                                             "evaluation budget: partial critical-terrain search" });
  }
  out = std::move(claims);
  return LUMICE_OK;
}

LUMICE_ErrorCode QueryTerrain(const LUMICE_AnalyzePath* path, std::vector<Claim>& out,
                              const LUMICE_AnalyzeCriticalOptions* options) {
  LUMICE_AnalyzeResult* raw = nullptr;
  const auto error = LUMICE_AnalyzePathCriticalPoints(path, options, &raw);
  const auto result = TakeResult(raw);
  return error == LUMICE_OK ? ExplainTerrain(result, out) : error;
}

QueryTicket::QueryTicket() {
  LUMICE_AnalyzeControl* raw = nullptr;
  if (LUMICE_AnalyzeControlCreate(&raw) != LUMICE_OK) {
    throw std::runtime_error("could not allocate Analyze query control");
  }
  control_ =
      std::shared_ptr<LUMICE_AnalyzeControl>(raw, [](LUMICE_AnalyzeControl* p) { LUMICE_AnalyzeControlDestroy(&p); });
  LUMICE_QueryControl* spatial = nullptr;
  if (LUMICE_QueryControlCreate(&spatial) != LUMICE_OK) {
    throw std::runtime_error("could not allocate spatial query control");
  }
  spatial_control_ = { spatial, [](LUMICE_QueryControl* p) { LUMICE_QueryControlDestroy(&p); } };
}
void QueryTicket::RequestStop() {
  stop_.store(true, std::memory_order_relaxed);
  LUMICE_AnalyzeControlCancel(control_.get());
  LUMICE_QueryControlCancel(spatial_control_.get());
}
int QueryTicket::ShouldStop(void* context) {
  return context && static_cast<QueryTicket*>(context)->stop_.load(std::memory_order_relaxed);
}

std::shared_ptr<QueryTicket> QuerySession::Begin(std::string key, bool retry) {
  if (current_ && current_->key == key && !retry) {
    return {};  // level-trigger: no duplicate run and no automatic post-cancel retry
  }
  if (current_) {
    current_->RequestStop();
  }
  current_ = std::make_shared<QueryTicket>();
  current_->sequence = ++next_sequence_;
  current_->key = std::move(key);
  result_.reset();
  outstanding_ = true;
  cancelled_ = false;
  return current_;
}

void QuerySession::Cancel() {
  if (current_ && outstanding_) {
    current_->RequestStop();
    outstanding_ = false;
    cancelled_ = true;
  }
}

bool QuerySession::Complete(const std::shared_ptr<QueryTicket>& ticket, AnalyzeResult result) {
  if (!ticket || ticket != current_ || !outstanding_ || QueryTicket::ShouldStop(ticket.get()) || !result) {
    return false;
  }
  result_ = std::move(result);
  outstanding_ = false;
  return true;
}

void QuerySession::Reset() {
  if (current_) {
    current_->RequestStop();
  }
  current_.reset();
  result_.reset();
  outstanding_ = cancelled_ = false;
  // Sequence never rewinds across a document reset. A retained ticket is stale.
}

LUMICE_ErrorCode QuerySkyPoint(const CurveSet& paths, const LUMICE_AnalyzeCrystal& shape, double refractive_index,
                               const double sun[3], const std::array<double, 3>& sky, CurveSet& out,
                               const LUMICE_AnalyzeFiberOptions* options, const LUMICE_AnalyzeControl* control) {
  if (!paths.point_query_required || paths.dimension != 3 || !UnitDirection(sky)) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  CurveSet next;
  next.dimension = 3;
  for (const auto& member : paths.members) {
    LUMICE_AnalyzePath* raw_path = nullptr;
    auto error = LUMICE_AnalyzePathCreate(&shape, member.faces.data(), static_cast<int>(member.faces.size()),
                                          refractive_index, &raw_path);
    Path path(raw_path);
    if (error != LUMICE_OK) {
      return error;
    }
    // Identity is merely an additional discovery candidate, NOT a selected pose
    // or a claim that this sky point is the image of the identity rotation. The
    // C query always runs global discovery as well and reports hot-seed refusal.
    LUMICE_AnalyzeNode candidate{};
    candidate.pose[0] = candidate.pose[4] = candidate.pose[8] = 1;
    std::copy(sky.begin(), sky.end(), candidate.sky);
    LUMICE_AnalyzeResult* raw = nullptr;
    error = LUMICE_AnalyzeLinkFiberControlled(path.get(), sun, &candidate, options, control, &raw);
    auto result = TakeResult(raw);
    if (error != LUMICE_OK) {
      return error;
    }
    error = AppendTrace(result, member.faces, next, true);
    if (error != LUMICE_OK) {
      return error;
    }
    next.members.back().multiplicity = member.multiplicity;
    if (next.stop_requested) {
      break;
    }
  }
  out = std::move(next);
  return LUMICE_OK;
}

FactorSample AssembleFactorSample(int original_index, double arclength_rad, const ProfileSummary& profile) {
  FactorSample row;
  row.original_index = original_index;
  row.arclength_rad = arclength_rad;
  row.profile = profile;
  row.log_rho = profile.log_rho.value;
  if (profile.context_valid && profile.main.valid) {
    if (profile.main.AreaAvailable() && std::isfinite(profile.main.area)) {
      row.area = profile.main.area;
    }
    if (std::isfinite(profile.main.transmission)) {
      row.transmission = profile.main.transmission;
    }
  }
  if (profile.geometry.status == 1 && std::isfinite(profile.geometry.inverse_normal_jacobian)) {
    row.inverse_jacobian = profile.geometry.inverse_normal_jacobian;
  }
  if (row.area && row.transmission && row.inverse_jacobian && std::isfinite(profile.rho.value)) {
    const double product = profile.rho.value * *row.area * *row.transmission * *row.inverse_jacobian;
    if (std::isfinite(product)) {
      row.product = product;  // legal zero remains an available value
    }
  }
  return row;
}

LUMICE_ErrorCode ProfilePointPayload(const CurveSet& traces, const LUMICE_AnalyzeCrystal& shape,
                                     double refractive_index, const LUMICE_AnalyzeDensity* density, const double sun[3],
                                     PointPayload& out) {
  if (traces.dimension != 3 || traces.point_query_required || !density) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  PointPayload next;
  next.traces = traces;  // pins every input result for all subsequent Profile calls
  LUMICE_AnalyzeManifold manifold{};
  auto error = LUMICE_AnalyzeManifoldFamily(0, 0, &manifold);
  if (error != LUMICE_OK) {
    return error;
  }
  struct Branches {
    int forward = -1, backward = -1;
  };
  std::map<std::pair<int, int>, Branches> groups;
  for (int ci = 0; ci < static_cast<int>(traces.curves.size()); ++ci) {
    const auto& curve = traces.curves[ci];
    if (!curve.fiber_branch || curve.kind != LUMICE_ANALYZE_SKY_FIBER) {
      return LUMICE_ERR_INVALID_VALUE;
    }
    const auto& branch = *curve.fiber_branch;
    if (branch.incomplete) {
      ++next.incomplete_branches;
      continue;  // incomplete diagnostics are not ordinary component curves
    }
    auto& group = groups[{ curve.member_index, branch.component_index }];
    int& slot = branch.backward ? group.backward : group.forward;
    if (slot != -1) {
      return LUMICE_ERR_INVALID_VALUE;
    }
    slot = ci;
  }
  for (const auto& [key, branches] : groups) {
    if (branches.forward < 0 || key.first < 0 || key.first >= static_cast<int>(traces.members.size())) {
      return LUMICE_ERR_INVALID_VALUE;
    }
    const auto& forward = traces.curves[branches.forward];
    if (forward.nodes.empty()) {
      continue;
    }
    const auto& member = traces.members[key.first];
    LUMICE_AnalyzePath* raw_path = nullptr;
    error = LUMICE_AnalyzePathCreate(&shape, member.faces.data(), static_cast<int>(member.faces.size()),
                                     refractive_index, &raw_path);
    Path path(raw_path);
    if (error != LUMICE_OK) {
      return error;
    }
    FiberComponent component;
    component.member_index = key.first;
    component.component_index = key.second;
    component.closed = forward.coverage.closed != 0;
    double backward_length = 0;
    if (branches.backward >= 0 && !component.closed) {
      const auto& backward = traces.curves[branches.backward];
      std::vector<ProfileSummary> profiles;
      LUMICE_AnalyzeCoverage coverage{};
      error = ProfileCurve(traces, branches.backward, path.get(), density, manifold, sun, {}, profiles, coverage);
      if (error != LUMICE_OK) {
        return error;
      }
      if (!backward.nodes.empty()) {
        backward_length = backward.nodes.back().arclength;
      }
      // Seed 0 belongs to the forward branch. Retain every other original node,
      // even an unusable factor row: dropping it would bridge a data gap.
      for (int i = static_cast<int>(profiles.size()) - 1; i > 0; --i) {
        component.samples.push_back(AssembleFactorSample(static_cast<int>(component.samples.size()),
                                                         backward_length - backward.nodes[i].arclength, profiles[i]));
      }
    }
    component.seed_index = static_cast<int>(component.samples.size());
    std::vector<ProfileSummary> profiles;
    LUMICE_AnalyzeCoverage coverage{};
    error = ProfileCurve(traces, branches.forward, path.get(), density, manifold, sun, {}, profiles, coverage);
    if (error != LUMICE_OK) {
      return error;
    }
    for (size_t i = 0; i < profiles.size(); ++i) {
      component.samples.push_back(AssembleFactorSample(static_cast<int>(component.samples.size()),
                                                       backward_length + forward.nodes[i].arclength, profiles[i]));
    }
    Integrate(component);
    next.components.push_back(std::move(component));
  }
  std::ostringstream text;
  text << next.components.size() << " discovered fiber components; " << next.incomplete_branches
       << " incomplete branches (not drawn as components). Finite discovery is not a proof of absence. "
       << "SO(3) arclength rad; rho follows AnalyzeDensity's normalized Haar/free-coordinate convention; "
       << "no measure-consistent restricted-family contribution is asserted. Left-endpoint integral, "
       << "unusable segments skipped, never renormalized.";
  if (traces.stop_requested) {
    text << " Cancelled: partial search; remaining members are unevaluated.";
  }
  next.text = text.str();
  out = std::move(next);
  return LUMICE_OK;
}

}  // namespace presenter
}  // namespace lumice
