#include "presenter/inspector_data.hpp"

#include <memory>
#include <utility>

namespace lumice {
namespace presenter {
bool InspectorCurveSelectable(const Curve& curve) {
  return !curve.nodes.empty() &&
         (curve.layer != CurveLayer::kFiber || (curve.fiber_branch && !curve.fiber_branch->incomplete));
}

namespace {
template <class T, void (*Destroy)(T**)>
struct Release {
  void operator()(T* p) const { Destroy(&p); }
};
using Path = std::unique_ptr<LUMICE_AnalyzePath, Release<LUMICE_AnalyzePath, LUMICE_AnalyzePathDestroy>>;
using Density = std::unique_ptr<LUMICE_AnalyzeDensity, Release<LUMICE_AnalyzeDensity, LUMICE_AnalyzeDensityDestroy>>;
struct Context {
  Path path;
  Density density;
  std::vector<Path> wavelengths;
  std::vector<const LUMICE_AnalyzePath*> wavelength_views;
};
LUMICE_ErrorCode MakePath(const InspectorInput& input, const std::vector<int>& faces, double n, Path& out) {
  LUMICE_AnalyzePath* raw = nullptr;
  const auto error = LUMICE_AnalyzePathCreate(&input.shape, faces.data(), static_cast<int>(faces.size()), n, &raw);
  out.reset(raw);
  return error;
}
LUMICE_ErrorCode MakeContext(const InspectorInput& input, const std::vector<int>& faces, Context& out) {
  auto error = MakePath(input, faces, input.refractive_index, out.path);
  if (error != LUMICE_OK) {
    return error;
  }
  LUMICE_AnalyzeDensity* raw = nullptr;
  error = LUMICE_AnalyzeDensityCreate(&input.law, &raw);
  out.density.reset(raw);
  if (error != LUMICE_OK) {
    return error;
  }
  for (double n : input.wavelength_indices) {
    Path path;
    error = MakePath(input, faces, n, path);
    if (error != LUMICE_OK) {
      return error;
    }
    out.wavelength_views.push_back(path.get());
    out.wavelengths.push_back(std::move(path));
  }
  return LUMICE_OK;
}
// Fetch the source again: the draw-ready polyline is not the profile's authority.
LUMICE_ErrorCode Source(const CurveSet& curves, int index, const MemberTrace*& member, LUMICE_AnalyzeCurve& source) {
  if (index < 0 || index >= static_cast<int>(curves.curves.size())) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  const auto& curve = curves.curves[index];
  if (curve.member_index < 0 || curve.member_index >= static_cast<int>(curves.members.size())) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  member = &curves.members[curve.member_index];
  if (!member->source) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return LUMICE_AnalyzeGetCurve(member->source.get(), curve.source_curve, &source);
}
template <class Details>
void Record(Details& out, LUMICE_ErrorCode error, const char* operation) {
  if (error != LUMICE_OK) {
    if (out.error == LUMICE_OK) {
      out.error = error;
    }
    out.notes.push_back(std::string(operation) + " failed (API error " + std::to_string(static_cast<int>(error)) + ")");
  }
}
void Decompose(const Context& context, NodeDetails& out) {
  LUMICE_AnalyzeDecomposition decomposition{};
  const auto error = LUMICE_AnalyzePathDecompose(context.path.get(), &decomposition);
  Record(out, error, "Path decomposition");
  if (error == LUMICE_OK) {
    out.decomposition = decomposition;
  }
}
void Blur(const Context& context, const InspectorInput& input, const LUMICE_AnalyzeNode& node, int kind,
          NodeDetails& out) {
  LUMICE_AnalyzePoseCovariance covariance{};
  auto error = LUMICE_AnalyzeComputePoseCovariance(context.density.get(), node.pose, &covariance);
  Record(out, error, "Pose covariance");
  if (error != LUMICE_OK) {
    return;
  }
  out.covariance = covariance;
  if (covariance.status != 0) {
    out.notes.push_back("Pose covariance unavailable (status " + std::to_string(covariance.status) +
                        "): " + (covariance.error ? covariance.error : "unspecified"));
    return;  // Never pass refused/zero-initialized covariance off as zero blur.
  }
  LUMICE_AnalyzeBlur blur{};
  error =
      LUMICE_AnalyzeSkyBlur(context.path.get(), input.sun.data(), node.pose, covariance.sigma_pose, &node, kind, &blur);
  Record(out, error, "Sky blur");
  if (error == LUMICE_OK) {
    out.raw_blur = blur;
    out.blur = SummarizeBlur(blur);
  }
}
void Chromatic(const Context& context, const InspectorInput& input, const LUMICE_AnalyzeNode& node, int kind,
               const LUMICE_AnalyzeManifold& manifold, int face_count, NodeDetails& out) {
  if (context.wavelengths.size() < 2) {
    out.notes.push_back("Chromatic correction not queried: two explicit refractive indices required");
    return;
  }
  // Position and every internal TIR turn remain separate even when a corrector
  // refuses the curve kind, branch, or optical domain. Do not relabel refusal as 0.
  for (int internal = -1; internal <= face_count - 2; ++internal) {
    if (internal == 0) {
      continue;
    }
    ChromaticData data;
    data.internal_index = internal;
    LUMICE_AnalyzeChromaticShift shift{};
    data.error =
        LUMICE_AnalyzeComputeChromaticShift(context.wavelengths.front().get(), context.wavelengths.back().get(), kind,
                                            &manifold, input.sun.data(), &node, internal, nullptr, &shift);
    Record(out, data.error, "Chromatic correction");
    if (data.error == LUMICE_OK) {
      data.raw = shift;
      data.summary = SummarizeChromatic(shift, internal);
    }
    out.chromatic.push_back(std::move(data));
  }
}
}  // namespace

LUMICE_ErrorCode QueryInspectorDecomposition(const InspectorInput& input, LUMICE_AnalyzeDecomposition& out) {
  Path path;
  const auto error = MakePath(input, input.faces, input.refractive_index, path);
  if (error != LUMICE_OK) {
    return error;
  }
  return LUMICE_AnalyzePathDecompose(path.get(), &out);
}

NodeDetails QueryNodeDetails(const InspectorInput& input, const CurveSet& curves, int curve, int node,
                             const LUMICE_AnalyzeManifold& manifold, const ProfileSummary* profile) {
  NodeDetails out;
  const MemberTrace* member = nullptr;
  LUMICE_AnalyzeCurve source{};
  auto error = Source(curves, curve, member, source);
  Record(out, error, "Native curve");
  if (error != LUMICE_OK) {
    return out;
  }
  if (node < 0 || node >= source.node_count) {
    Record(out, LUMICE_ERR_INVALID_VALUE, "Native node selection");
    return out;
  }
  Context context;
  error = MakeContext(input, member->faces, context);
  Record(out, error, "Inspector context");
  if (error != LUMICE_OK) {
    return out;
  }
  if (profile) {
    out.profile = *profile;
  } else {
    out.notes.push_back("Profile not supplied; no curve-wide profile query performed");
  }
  Decompose(context, out);
  const auto& native = source.nodes[node];
  LUMICE_AnalyzeExpansion expansion{};
  error = LUMICE_AnalyzeExpandNode(context.path.get(), &native, &expansion);
  Record(out, error, "Node expansion");
  if (error == LUMICE_OK) {
    out.expansion = expansion;  // recovery status remains authoritative, including refusal
  }
  Blur(context, input, native, source.kind, out);
  Chromatic(context, input, native, source.kind, manifold, static_cast<int>(member->faces.size()), out);
  return out;
}

LUMICE_ErrorCode QueryCurveDetails(const InspectorInput& input, const CurveSet& curves, int index,
                                   const LUMICE_AnalyzeManifold& manifold, CurveDetails& out, bool chromatic) {
  out = {};  // failed replacements never leave an old curve's successful payload
  const MemberTrace* member = nullptr;
  LUMICE_AnalyzeCurve source{};
  auto error = Source(curves, index, member, source);
  Record(out, error, "Native curve");
  if (error != LUMICE_OK) {
    return out.error;
  }
  Context context;
  error = MakeContext(input, member->faces, context);
  Record(out, error, "Inspector context");
  if (error != LUMICE_OK) {
    return out.error;
  }
  LUMICE_AnalyzeDecomposition decomposition{};
  error = LUMICE_AnalyzePathDecompose(context.path.get(), &decomposition);
  Record(out, error, "Path decomposition");
  if (error == LUMICE_OK) {
    out.decomposition = decomposition;
  }
  std::vector<ProfileSummary> profiles;
  error = ProfileCurve(curves, index, context.path.get(), context.density.get(), manifold, input.sun.data(),
                       context.wavelength_views, profiles, out.coverage);
  Record(out, error, "Curve profile");
  if (error == LUMICE_OK && profiles.size() != static_cast<std::size_t>(source.node_count)) {
    error = LUMICE_ERR_INVALID_VALUE;
    Record(out, error, "Profile/native node count mismatch");
  }
  const bool has_profiles = error == LUMICE_OK;
  out.nodes.reserve(source.node_count);
  for (int i = 0; i < source.node_count; ++i) {
    NodeDetails details;
    if (has_profiles) {
      details.profile = std::move(profiles[i]);
    }
    Blur(context, input, source.nodes[i], source.kind, details);
    if (chromatic) {
      Chromatic(context, input, source.nodes[i], source.kind, manifold, static_cast<int>(member->faces.size()),
                details);
    }
    if (out.error == LUMICE_OK && details.error != LUMICE_OK) {
      out.error = details.error;
    }
    out.nodes.push_back(std::move(details));
  }
  return out.error;
}

}  // namespace presenter
}  // namespace lumice
