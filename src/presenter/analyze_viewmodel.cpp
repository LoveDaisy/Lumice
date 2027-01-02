#include "presenter/analyze_viewmodel.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <memory>
#include <sstream>
#include <utility>

#include "presenter/inspector_data.hpp"

namespace lumice {
namespace presenter {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDegrees = 180 / kPi;
using Result = std::unique_ptr<LUMICE_AnalyzeResult, Release<LUMICE_AnalyzeResult, LUMICE_AnalyzeResultDestroy>>;

std::ostringstream Text() {
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << std::setprecision(8);
  return out;
}
CurveLayer Layer(int kind) {
  switch (kind) {
    case LUMICE_ANALYZE_CAUSTIC_2D:
      return CurveLayer::kCaustic;
    case LUMICE_ANALYZE_COLLAPSED_2D:
      return CurveLayer::kCollapsed;
    case LUMICE_ANALYZE_SKY_FIBER:
      return CurveLayer::kFiber;
    default:
      return CurveLayer::kFamily;
  }
}
const char* GeometryName(int status) {
  switch (status) {
    case 0:
      return "not applicable";
    case 1:
      return "available";
    case 2:
      return "invalid node";
    case 3:
      return "unavailable";
    case 4:
      return "not a caustic";
    case 5:
      return "degenerate";
    default:
      return "unknown geometry status";
  }
}
std::string DensityNotes(unsigned int flags) {
  if (flags == 0) {
    return "none";
  }
  const char* notes[]{ "invalid pose",        "undefined pole",          "near pole",     "cusp", "azimuth required",
                       "quadrature accuracy", "circular mean undefined", "unbounded peak" };
  std::string out;
  for (unsigned int i = 0; i < 8; ++i) {
    if (flags & (1u << i)) {
      if (!out.empty()) {
        out += ", ";
      }
      out += notes[i];
    }
  }
  return out.empty() ? "unknown flags" : out;
}
OpticsSummary SummarizeOptics(const LUMICE_AnalyzeOptics& optics) {
  OpticsSummary out;
  out.refractive_index = optics.refractive_index;
  out.valid = optics.valid != 0;
  out.grazing_accuracy_note = optics.grazing_accuracy_note != 0;
  out.area = optics.area.value;
  out.area_status = optics.area.status;
  out.transmission = optics.transmission;
  if (optics.interface_count > 0) {
    out.interfaces.assign(optics.interfaces, optics.interfaces + optics.interface_count);
  }
  auto text = Text();
  text << "n=" << out.refractive_index << ": ";
  if (out.valid) {
    text << "A=" << out.area << " (status " << out.area_status << "), T=" << out.transmission;
  } else {
    text << "optics unavailable";
  }
  if (out.grazing_accuracy_note) {
    text << "; grazing accuracy note";
  }
  for (int i = 0; i < optics.interface_count; ++i) {
    const auto& face = optics.interfaces[i];
    text << "; interface " << i << ": " << TirName(face.tir);
    if (!face.reached) {
      text << " (not reached)";
    }
    if (face.factor_available) {
      text << ", factor=" << face.factor;
    }
  }
  out.text = text.str();
  return out;
}
}  // namespace

const char* TirName(int status) {
  switch (status) {
    case 1:
      return "partial reflection";
    case 2:
      return "critical reflection";
    case 3:
      return "total internal reflection";
    case 4:
      return "not an internal reflection";
    default:
      return "unavailable";
  }
}

LUMICE_AnalyzeAxisLaw AxisLawFromScene(const LUMICE_CrystalShape& ensemble) {
  const auto convert = [](const LUMICE_Distribution& axis) {
    // The scene sampler treats zero width as constant. Analyze requires that
    // atom explicitly; a zero-width stochastic law is not a continuous density.
    return LUMICE_AnalyzeDistribution{ axis.spread == 0 ? LUMICE_DIST_NO_RANDOM : axis.type, axis.center, axis.spread };
  };
  LUMICE_AnalyzeAxisLaw law{ convert(ensemble.azimuth), convert(ensemble.zenith), convert(ensemble.roll) };
  law.latitude.center = 90.0f - ensemble.zenith.center;
  return law;
}

bool FullTurn(const LUMICE_AnalyzeDistribution& distribution) {
  return distribution.type == LUMICE_DIST_UNIFORM && distribution.spread == 360;
}

bool FullLatitude(const LUMICE_AnalyzeDistribution& distribution) {
  return FullTurn(distribution) || (distribution.type == LUMICE_DIST_UNIFORM && distribution.spread == 180);
}

SkeletonChoice RecommendSkeleton(const LUMICE_AnalyzeAxisLaw& law) {
  // Deliberately conservative, threshold-free preset hint, NOT a concentration
  // classifier: canonical latitude centers select a reference; custom centers
  // retain the full random reference unless a roll anchor suggests Lowitz.
  // This does not assert that a broad/noncanonical law lies on the reference.
  const bool full_latitude = FullLatitude(law.latitude);
  const bool roll_anchored = !FullTurn(law.roll);
  const double roll = static_cast<double>(law.roll.center) / kDegrees;
  if (full_latitude && !roll_anchored) {
    return {};
  }
  if (law.latitude.center == 90 && !full_latitude) {
    return { roll_anchored ? Skeleton::kLowitz : Skeleton::kPlate, roll_anchored ? roll : 0 };
  }
  if (law.latitude.center == 0 && !full_latitude) {
    return { roll_anchored ? Skeleton::kParry : Skeleton::kColumn, roll_anchored ? roll : 0 };
  }
  return roll_anchored ? SkeletonChoice{ Skeleton::kLowitz, roll } : SkeletonChoice{};
}
const char* SkeletonName(Skeleton family) {
  switch (family) {
    case Skeleton::kRandom:
      return "Random";
    case Skeleton::kPlate:
      return "Plate";
    case Skeleton::kColumn:
      return "Column";
    case Skeleton::kParry:
      return "Parry";
    case Skeleton::kLowitz:
      return "Lowitz";
  }
  return "Unknown skeleton";
}
const char* EventName(int kind) {
  switch (kind) {
    case LUMICE_ANALYZE_OPTICAL_BOUNDARY:
      return "Optical boundary";
    case LUMICE_ANALYZE_DOMAIN_BOUNDARY:
      return "Parameter domain boundary";
    case LUMICE_ANALYZE_CORRIDOR_CUTOFF:
      return "Finite-crystal corridor cutoff";
    case LUMICE_ANALYZE_TIR_ONSET:
      return "Total internal reflection onset";
    case LUMICE_ANALYZE_CUSP:
      return "Caustic cusp";
    case LUMICE_ANALYZE_STATIONARY_POINT:
      return "Stationary sky point";
    case LUMICE_ANALYZE_LOCUS_SINGULARITY:
      return "Locus singularity";
    default:
      return "Unknown event";
  }
}
const char* CurveName(int kind) {
  switch (kind) {
    case LUMICE_ANALYZE_FAMILY_1D:
      return "Family trajectory";
    case LUMICE_ANALYZE_CAUSTIC_2D:
      return "Caustic locus";
    case LUMICE_ANALYZE_COLLAPSED_2D:
      return "Collapsed sky image";
    case LUMICE_ANALYZE_SKY_FIBER:
      return "Sky-point fiber";
    default:
      return "Unknown curve";
  }
}

LUMICE_ErrorCode ExpandPhysicalMembers(const LUMICE_CrystalShape& crystal, const std::vector<int>& faces, int symmetry,
                                       std::vector<std::vector<int>>& members) {
  if (faces.empty() || faces.size() > LUMICE_ANALYZE_MAX_FACES) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  std::vector<int> expanded(LUMICE_MAX_RAYPATH_CLASS_MEMBERS * faces.size());
  int count = 0;
  const auto error = LUMICE_ExpandRaypathClass(&crystal, faces.data(), static_cast<int>(faces.size()), symmetry,
                                               LUMICE_SYMMETRY_SEMANTICS_PHYSICAL, expanded.data(), &count);
  if (error != LUMICE_OK) {
    return error;
  }
  std::vector<std::vector<int>> next;
  for (int i = 0; i < count; ++i) {
    next.emplace_back(expanded.begin() + i * faces.size(), expanded.begin() + (i + 1) * faces.size());
  }
  members = std::move(next);
  return LUMICE_OK;
}

LUMICE_ErrorCode ExpandSkyDistinctMembers(const LUMICE_CrystalShape& crystal, const std::vector<int>& faces,
                                          int symmetry, std::vector<SkyDistinctMember>& members) {
  std::vector<std::vector<int>> raw;
  const auto error = ExpandPhysicalMembers(crystal, faces, symmetry, raw);
  if (error != LUMICE_OK) {
    return error;
  }
  std::vector<int> flattened;
  for (const auto& word : raw) {
    flattened.insert(flattened.end(), word.begin(), word.end());
  }
  std::vector<int> representatives(raw.size());
  const auto group_error = LUMICE_GroupRaypathSkyMembers(&crystal, flattened.data(), static_cast<int>(faces.size()),
                                                         static_cast<int>(raw.size()), representatives.data());
  if (group_error != LUMICE_OK) {
    return group_error;
  }
  std::map<std::vector<int>, int> counts;
  for (int index : representatives) {
    ++counts[raw[index]];
  }
  std::vector<SkyDistinctMember> next;
  for (const auto& entry : counts) {
    next.push_back({ entry.first, entry.second });
  }
  members = std::move(next);
  return LUMICE_OK;
}

Curve AssembleCurve(const LUMICE_AnalyzeCurve& source, int member_index, int source_curve) {
  Curve curve;
  curve.member_index = member_index;
  curve.source_curve = source_curve;
  curve.kind = source.kind;
  curve.layer = Layer(source.kind);
  curve.coverage = source.coverage;
  if (source.node_count > 0) {
    curve.nodes.assign(source.nodes, source.nodes + source.node_count);
  }
  if (source.segment_count > 0) {
    curve.segments.assign(source.segments, source.segments + source.segment_count);
  }
  for (int ei = 0; ei < source.event_count; ++ei) {
    const auto& event = source.events[ei];
    auto label = Text();
    label << EventName(event.kind);
    if (event.detail_index >= 0) {
      label << " [" << event.detail_index << "]";
    }
    curve.events.push_back({ event, label.str() });
  }
  return curve;
}

AnalyzeResult TakeResult(LUMICE_AnalyzeResult*& result) {
  return AnalyzeResult(std::exchange(result, nullptr), Release<LUMICE_AnalyzeResult, LUMICE_AnalyzeResultDestroy>{});
}

LUMICE_ErrorCode SkyBrightnessMap::Query(const LUMICE_AnalyzePath* path, const LUMICE_AnalyzeDensity* density,
                                         const std::array<double, 3>& sun, int samples,
                                         const std::vector<LUMICE_AnalyzeSkyPixel>& pixels,
                                         const LUMICE_AnalyzeControl* control,
                                         const LUMICE_AnalyzeBandOptions* options) {
  source_.reset();
  aggregate_.reset();
  if (pixels.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  LUMICE_AnalyzeResult* raw = nullptr;
  const auto err = LUMICE_AnalyzeBandSumWithOptions(path, density, sun.data(), samples, pixels.data(),
                                                    static_cast<int>(pixels.size()), options, control, &raw);
  if (err == LUMICE_OK) {
    source_ = TakeResult(raw);
  }
  return err;
}

LUMICE_ErrorCode SkyBrightnessMap::QueryClass(const LUMICE_AnalyzeCrystal& shape,
                                              const std::vector<MemberTrace>& members, double refractive_index,
                                              const LUMICE_AnalyzeDensity* density, const std::array<double, 3>& sun,
                                              int samples, const std::vector<LUMICE_AnalyzeSkyPixel>& pixels,
                                              const LUMICE_AnalyzeControl* control,
                                              const LUMICE_AnalyzeBandOptions* options) {
  source_.reset();
  aggregate_.reset();
  if (members.empty() || members.size() > LUMICE_MAX_RAYPATH_CLASS_MEMBERS || pixels.empty() || samples <= 0 ||
      pixels.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  auto next = std::make_shared<Aggregate>();
  auto& sum = next->view;
  sum.rank_zero = sum.mass_converged = 1;
  sum.point_mass_pixel = -1;
  next->brightness.assign(pixels.size(), 0);
  for (const auto& member : members) {
    if (member.faces.empty() || member.faces.size() > LUMICE_ANALYZE_MAX_FACES || member.multiplicity < 1) {
      return LUMICE_ERR_INVALID_VALUE;
    }
    LUMICE_AnalyzePath* raw_path = nullptr;
    auto error = LUMICE_AnalyzePathCreate(&shape, member.faces.data(), static_cast<int>(member.faces.size()),
                                          refractive_index, &raw_path);
    Path path(raw_path);
    if (error != LUMICE_OK) {
      return error;
    }
    SkyBrightnessMap literal;
    // A fixed class budget prevents a 24-member request multiplying UI latency.
    const int member_samples = std::max(1, samples / static_cast<int>(members.size()));
    error = literal.Query(path.get(), density, sun, member_samples, pixels, control, options);
    if (error != LUMICE_OK) {
      return error;
    }
    const auto view = literal.View();
    if (!view) {
      return LUMICE_ERR_INVALID_VALUE;
    }
    sum.completed_samples += view->completed_samples;
    sum.pinned |= view->pinned;
    sum.truncated |= view->truncated;
    sum.rank_zero &= view->rank_zero;
    sum.mass_converged &= view->mass_converged;
    sum.density_flags |= view->density_flags;
    sum.mass += member.multiplicity * view->mass;
    sum.mass_error += member.multiplicity * view->mass_error;
    if (view->rank_zero) {
      sum.point_mass_pixel = view->point_mass_pixel;
    }
    if (view->pixel_count == static_cast<int>(pixels.size()) && view->brightness) {
      for (size_t i = 0; i < pixels.size(); ++i) {
        next->brightness[i] += member.multiplicity * view->brightness[i];
      }
    } else if (!view->pinned && !view->truncated) {
      sum.truncated = 1;  // never publish a partial class as a complete raster
    }
  }
  if (!sum.rank_zero) {
    sum.point_mass_pixel = -1;
  }
  if (sum.pinned || sum.truncated) {
    next->brightness.clear();
    sum.mass = sum.mass_error = std::numeric_limits<double>::quiet_NaN();
    sum.mass_converged = 0;
  }
  sum.pixel_count = static_cast<int>(next->brightness.size());
  sum.brightness = next->brightness.empty() ? nullptr : next->brightness.data();
  aggregate_ = std::move(next);
  return LUMICE_OK;
}

void SkyBrightnessMap::ScatterPixels(const std::vector<int>& indices, int raster_size) {
  const auto view = View();
  if (!view || !view->brightness || view->pixel_count != static_cast<int>(indices.size())) {
    return;
  }
  auto next = std::make_shared<Aggregate>();
  next->view = *view;
  next->brightness.assign(raster_size, -1.0);
  for (size_t i = 0; i < indices.size(); ++i) {
    const double value = view->brightness[i];
    next->brightness.at(indices[i]) = std::isfinite(value) && value >= 0 ? value : -1.0;
  }
  if (view->point_mass_pixel >= 0) {
    next->view.point_mass_pixel = indices.at(view->point_mass_pixel);
  }
  next->view.pixel_count = raster_size;
  next->view.brightness = next->brightness.data();
  source_.reset();
  aggregate_ = std::move(next);
}

std::optional<LUMICE_AnalyzeBandMap> SkyBrightnessMap::View() const {
  if (aggregate_) {
    return aggregate_->view;
  }
  LUMICE_AnalyzeBandMap map{};
  if (LUMICE_AnalyzeGetBandMap(source_.get(), &map) != LUMICE_OK) {
    return std::nullopt;
  }
  return map;
}

LUMICE_ErrorCode AppendTrace(const AnalyzeResult& trace, const std::vector<int>& faces, CurveSet& out, bool fiber) {
  MemberTrace member;
  member.faces = faces;
  member.source = trace;
  auto error = LUMICE_AnalyzeGetTraceInfo(trace.get(), &member.info);
  if (error != LUMICE_OK) {
    return error;
  }
  std::vector<Curve> curves;
  if (fiber) {
    LUMICE_AnalyzeFiberInfo info{};
    error = LUMICE_AnalyzeGetFiberInfo(trace.get(), &info);
    if (error != LUMICE_OK) {
      return error;
    }
    member.fiber_info = info;
  }
  for (int ci = 0; ci < member.info.curve_count; ++ci) {
    LUMICE_AnalyzeCurve source{};
    error = LUMICE_AnalyzeGetCurve(trace.get(), ci, &source);
    if (error != LUMICE_OK) {
      return error;
    }
    auto curve = AssembleCurve(source, static_cast<int>(out.members.size()), ci);
    if (fiber) {
      LUMICE_AnalyzeFiberBranch branch{};
      error = LUMICE_AnalyzeGetFiberBranch(trace.get(), ci, &branch);
      if (error != LUMICE_OK) {
        return error;
      }
      curve.fiber_branch = branch;
    }
    curves.push_back(std::move(curve));
  }
  out.stop_requested = out.stop_requested || member.info.stop_requested;
  out.members.push_back(std::move(member));
  for (auto& curve : curves) {
    out.curves.push_back(std::move(curve));
  }
  return LUMICE_OK;
}

LUMICE_ErrorCode TracePhysicalClass(const LUMICE_CrystalShape& ensemble, const LUMICE_AnalyzeCrystal& shape,
                                    const std::vector<int>& faces, int symmetry, double refractive_index,
                                    const double sun[3], const LUMICE_AnalyzeManifold& manifold, CurveSet& out,
                                    const LUMICE_AnalyzeFamilyOptions* family_options,
                                    const LUMICE_AnalyzeCausticOptions* caustic_options,
                                    const LUMICE_AnalyzeControl* control) {
  CurveSet next;
  auto error = LUMICE_AnalyzeManifoldValidate(&manifold, &next.dimension);
  if (error != LUMICE_OK) {
    return error;
  }
  const auto* law = next.dimension == 1 ? (family_options ? family_options->density_law : nullptr) :
                                          (caustic_options ? caustic_options->density_law : nullptr);
  const auto scene_law = AxisLawFromScene(ensemble);
  const auto matches = [](const LUMICE_AnalyzeDistribution& density, const LUMICE_AnalyzeDistribution& axis) {
    return density.type == axis.type && density.center == axis.center && density.spread == axis.spread;
  };
  const bool shared_law = !law || (matches(law->azimuth, scene_law.azimuth) &&
                                   matches(law->latitude, scene_law.latitude) && matches(law->roll, scene_law.roll));
  std::vector<SkyDistinctMember> members;
  if (shared_law) {
    error = ExpandSkyDistinctMembers(ensemble, faces, symmetry, members);
  } else {
    // The ensemble still owns class membership. A different refinement law cannot justify reuse.
    std::vector<std::vector<int>> raw;
    error = ExpandPhysicalMembers(ensemble, faces, symmetry, raw);
    for (const auto& word : raw) {
      members.push_back({ word, 1 });
    }
  }
  if (error != LUMICE_OK) {
    return error;
  }
  next.point_query_required = next.dimension == 3;
  std::vector<int> words;
  for (const auto& member : members) {
    words.insert(words.end(), member.faces.begin(), member.faces.end());
  }
  std::vector<int> mirror_sources(members.size(), -1);
  std::vector<double> mirror_matrices(9 * members.size());
  if (shared_law && !members.empty()) {
    error =
        LUMICE_FindRaypathSkyMirrors(&ensemble, words.data(), static_cast<int>(faces.size()),
                                     static_cast<int>(members.size()), mirror_sources.data(), mirror_matrices.data());
    if (error != LUMICE_OK) {
      return error;
    }
  }
  // Dim=0 is a pose, not a 1D curve. Caller can EvaluateU/ExpandNode that pose.
  for (size_t index = 0; index < members.size(); ++index) {
    const auto& member = members[index];
    const auto& word = member.faces;
    LUMICE_AnalyzePath* raw_path = nullptr;
    error = LUMICE_AnalyzePathCreate(&shape, word.data(), static_cast<int>(word.size()), refractive_index, &raw_path);
    Path path(raw_path);
    if (error != LUMICE_OK) {
      return error;
    }
    if (next.dimension == 0 || next.dimension == 3) {
      next.members.push_back({ word, {}, {}, {}, member.multiplicity });
      continue;
    }
    LUMICE_AnalyzeResult* raw_trace = nullptr;
    int compatible = 0;
    if (mirror_sources[index] >= 0) {
      error = LUMICE_AnalyzeMirrorResult(next.members[static_cast<size_t>(mirror_sources[index])].source.get(),
                                         &manifold, sun, mirror_matrices.data() + 9 * index, &compatible, &raw_trace);
      if (error != LUMICE_OK) {
        return error;
      }
    }
    if (!compatible) {
      error = next.dimension == 1 ? LUMICE_AnalyzeTraceFamily1DControlled(path.get(), sun, &manifold, family_options,
                                                                          control, &raw_trace) :
                                    LUMICE_AnalyzeTraceCausticLocusControlled(path.get(), sun, &manifold,
                                                                              caustic_options, control, &raw_trace);
    }
    const auto trace = TakeResult(raw_trace);
    if (error != LUMICE_OK) {
      return error;
    }
    error = AppendTrace(trace, word, next);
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

ProfileSummary SummarizeProfile(const LUMICE_AnalyzeProfileNode& node) {
  ProfileSummary out;
  out.context_valid = node.context_valid != 0;
  out.rho = node.rho;
  out.log_rho = node.log_rho;
  out.geometry = node.geometry;
  out.main = SummarizeOptics(node.main);
  for (int i = 0; i < node.wavelength_count; ++i) {
    out.wavelengths.push_back(SummarizeOptics(node.wavelengths[i]));
  }
  auto text = Text();
  text << (out.context_valid ? "Pose context valid" : "Pose context unavailable") << "; rho=" << out.rho.value
       << " (flags " << out.rho.flags << ": " << DensityNotes(out.rho.flags) << "), log(rho)=" << out.log_rho.value
       << " (flags " << out.log_rho.flags << ": " << DensityNotes(out.log_rho.flags) << "); " << out.main.text;
  text << "; geometry " << GeometryName(out.geometry.status) << " (status " << out.geometry.status << ")";
  if (out.geometry.status == 1) {
    if (!std::isnan(out.geometry.inverse_normal_jacobian)) {
      text << ", inverse normal Jacobian=" << out.geometry.inverse_normal_jacobian;
    }
    if (!std::isnan(out.geometry.fold_concentration)) {
      text << ", fold concentration (free Euler dq, not Haar)=" << out.geometry.fold_concentration;
    }
  }
  for (const auto& wavelength : out.wavelengths) {
    text << "\n" << wavelength.text;
  }
  out.text = text.str();
  return out;
}
LUMICE_ErrorCode ProfileCurve(const CurveSet& curves, int curve_index, const LUMICE_AnalyzePath* path,
                              const LUMICE_AnalyzeDensity* density, const LUMICE_AnalyzeManifold& manifold,
                              const double sun[3], const std::vector<const LUMICE_AnalyzePath*>& wavelengths,
                              std::vector<ProfileSummary>& out, LUMICE_AnalyzeCoverage& coverage) {
  if (curve_index < 0 || curve_index >= static_cast<int>(curves.curves.size())) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  const auto& curve = curves.curves[curve_index];
  if (curve.member_index < 0 || curve.member_index >= static_cast<int>(curves.members.size())) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  const auto& member = curves.members[curve.member_index];
  LUMICE_AnalyzeResult* raw = nullptr;
  auto error = LUMICE_AnalyzeProfile(path, member.source.get(), curve.source_curve, density, &manifold, sun,
                                     wavelengths.data(), static_cast<int>(wavelengths.size()), nullptr, &raw);
  Result result(raw);
  if (error != LUMICE_OK) {
    return error;
  }
  const LUMICE_AnalyzeProfileNode* nodes = nullptr;
  int count = 0;
  LUMICE_AnalyzeCoverage next_coverage{};
  error = LUMICE_AnalyzeGetProfile(result.get(), &nodes, &count, &next_coverage);
  if (error != LUMICE_OK) {
    return error;
  }
  std::vector<ProfileSummary> summaries;
  summaries.reserve(count);
  for (int i = 0; i < count; ++i) {
    summaries.push_back(SummarizeProfile(nodes[i]));
  }
  out = std::move(summaries);
  coverage = next_coverage;
  return LUMICE_OK;
}

BlurSummary SummarizeBlur(const LUMICE_AnalyzeBlur& blur) {
  BlurSummary out;
  out.status = blur.status;
  out.projection_available = blur.status == 0 && blur.projection_available;
  out.azimuth_available = blur.status == 0 && blur.azimuth_available;
  out.major_deg = blur.sigma_major * kDegrees;
  out.minor_deg = blur.sigma_minor * kDegrees;
  auto text = Text();
  if (blur.status != 0) {
    text << "Sky blur unavailable (status " << blur.status << "): " << (blur.error ? blur.error : "unspecified");
  } else {
    // A large principal sensitivity can coexist with a narrow or unavailable
    // perpendicular projection. Qualify the model independently of envelope eligibility.
    text << "Sky blur (linear, 1-sigma)\n"
         << "Local first-order tangent-plane sensitivity, not a physical full-sky width.\n"
         << "major=" << out.major_deg << " deg\nminor=" << out.minor_deg << " deg";
    if (out.azimuth_available) {
      out.azimuth_deg = blur.major_azimuth * kDegrees;
      text << "\nazimuth=" << *out.azimuth_deg << " deg";
    } else {
      text << "\nNo distinguished principal azimuth";
    }
    if (out.projection_available) {
      out.perpendicular_deg = blur.sigma_perp * kDegrees;
      out.parallel_deg = blur.sigma_parallel * kDegrees;
      text << "\nperpendicular=" << *out.perpendicular_deg << " deg\nparallel=" << *out.parallel_deg << " deg";
      if (std::isfinite(blur.sigma_perp) && blur.sigma_perp > kMaxLinearBlurEnvelopeRad) {
        text << "\nPerpendicular exceeds 30 deg display bound (envelope hidden).";
      }
    } else {
      text << "\nCurve-normal/tangent projection unavailable";
    }
  }
  out.text = text.str();
  return out;
}
ChromaticSummary SummarizeChromatic(const LUMICE_AnalyzeChromaticShift& shift, int internal_index) {
  ChromaticSummary out;
  out.available = shift.available != 0;
  out.red_status = shift.red.status;
  out.blue_status = shift.blue.status;
  auto text = Text();
  if (internal_index < 0) {
    text << "Red-blue position dispersion";
  } else {
    text << "Red-blue TIR onset shift at internal interface " << internal_index;
  }
  if (out.available) {
    out.separation_deg = shift.angle_rad * kDegrees;
    text << ": " << *out.separation_deg << " deg";
  } else {
    text << " unavailable (red status " << out.red_status << ", blue status " << out.blue_status << ")";
  }
  text << "; local same-seed correction, not global discovery";
  out.text = text.str();
  return out;
}

void AnalyzeViewModel::InvalidateIfChanged(SkeletonChoice before) {
  const auto after = EffectiveSkeleton();
  if (before.family != after.family || before.roll_rad != after.roll_rad) {
    Adopt({});
  }
}
void AnalyzeViewModel::SetRecommendation(const LUMICE_AnalyzeAxisLaw& law) {
  const auto before = EffectiveSkeleton();
  recommendation_ = RecommendSkeleton(law);
  InvalidateIfChanged(before);
}
void AnalyzeViewModel::ChooseSkeleton(Skeleton family, double roll_rad) {
  const auto before = EffectiveSkeleton();
  override_ = SkeletonChoice{ family, (family == Skeleton::kParry || family == Skeleton::kLowitz) ? roll_rad : 0 };
  InvalidateIfChanged(before);
}
void AnalyzeViewModel::FollowRecommendation() {
  const auto before = EffectiveSkeleton();
  override_.reset();
  InvalidateIfChanged(before);
}
LUMICE_ErrorCode AnalyzeViewModel::Manifold(LUMICE_AnalyzeManifold& out) const {
  const auto choice = EffectiveSkeleton();
  return LUMICE_AnalyzeManifoldFamily(static_cast<int>(choice.family), choice.roll_rad, &out);
}
void AnalyzeViewModel::Adopt(CurveSet curves) {
  curves_ = std::move(curves);
  ClearSelection();
}
bool AnalyzeViewModel::LayerVisible(CurveLayer layer) const {
  const int index = static_cast<int>(layer);
  return index >= 0 && index < static_cast<int>(visible_.size()) && visible_[index];
}
void AnalyzeViewModel::SetLayerVisible(CurveLayer layer, bool visible) {
  const int index = static_cast<int>(layer);
  if (index >= 0 && index < static_cast<int>(visible_.size())) {
    visible_[index] = visible;
  }
}
bool AnalyzeViewModel::SelectArcNode(int curve, int node) {
  if (curve < 0 || curve >= static_cast<int>(curves_.curves.size()) || node < 0 ||
      node >= static_cast<int>(curves_.curves[curve].nodes.size())) {
    return false;
  }
  const auto& source = curves_.curves[curve].nodes[node];
  cursor_.arc = NodeSelection{ curve, node };
  cursor_.sky = std::array<double, 3>{ source.sky[0], source.sky[1], source.sky[2] };
  return true;
}
void AnalyzeViewModel::SelectSkyPoint(const std::array<double, 3>& sky) {
  cursor_.arc.reset();
  cursor_.sky = sky;
}
void AnalyzeViewModel::ClearSelection() {
  cursor_ = {};
}
LUMICE_ErrorCode AnalyzeViewModel::LinkSelectedFiber(const LUMICE_AnalyzeCrystal& shape, double refractive_index,
                                                     const double sun[3], CurveSet& out,
                                                     const LUMICE_AnalyzeFiberOptions* options,
                                                     const LUMICE_AnalyzeControl* control) const {
  if (!cursor_.arc) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  const auto& curve = curves_.curves[cursor_.arc->curve];
  if (curve.member_index < 0 || curve.member_index >= static_cast<int>(curves_.members.size())) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  const auto& word = curves_.members[curve.member_index].faces;
  const auto& seed = curve.nodes[cursor_.arc->node];
  LUMICE_AnalyzePath* raw_path = nullptr;
  auto error =
      LUMICE_AnalyzePathCreate(&shape, word.data(), static_cast<int>(word.size()), refractive_index, &raw_path);
  Path path(raw_path);
  if (error != LUMICE_OK) {
    return error;
  }
  LUMICE_AnalyzeResult* raw = nullptr;
  error = LUMICE_AnalyzeLinkFiberControlled(path.get(), sun, &seed, options, control, &raw);
  const auto result = TakeResult(raw);
  if (error != LUMICE_OK) {
    return error;
  }
  CurveSet next;
  next.dimension = 3;
  const auto append_error = AppendTrace(result, word, next, true);
  if (append_error == LUMICE_OK) {
    next.members.back().multiplicity = curves_.members[curve.member_index].multiplicity;
    out = std::move(next);
  }
  return append_error;
}

}  // namespace presenter
}  // namespace lumice
