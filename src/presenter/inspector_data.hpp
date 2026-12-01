#ifndef LUMICE_PRESENTER_INSPECTOR_DATA_HPP_
#define LUMICE_PRESENTER_INSPECTOR_DATA_HPP_

#include <memory>

#include "presenter/analyze_viewmodel.hpp"

namespace lumice {
namespace presenter {

template <class T, void (*Destroy)(T**)>
struct Release {
  void operator()(T* p) const { Destroy(&p); }
};
using Path = std::unique_ptr<LUMICE_AnalyzePath, Release<LUMICE_AnalyzePath, LUMICE_AnalyzePathDestroy>>;
using Density = std::unique_ptr<LUMICE_AnalyzeDensity, Release<LUMICE_AnalyzeDensity, LUMICE_AnalyzeDensityDestroy>>;

// Incomplete Fiber branches are diagnostics, not ordinary selectable components.
bool InspectorCurveSelectable(const Curve& curve);

struct InspectorInput {
  LUMICE_AnalyzeCrystal shape{};
  LUMICE_AnalyzeAxisLaw law{};
  std::vector<int> faces;
  double refractive_index = 1.31;
  std::array<double, 3> sun{};
  // Explicit n values, in caller order. All enter Profile; first/last are the
  // red/blue pair for the local chromatic corrector. Empty means main optics only.
  std::vector<double> wavelength_indices;
};
struct ChromaticData {
  int internal_index = -1;  // -1 position; >=1 internal TIR onset, never merged
  LUMICE_ErrorCode error = LUMICE_OK;
  std::optional<LUMICE_AnalyzeChromaticShift> raw;
  std::optional<ChromaticSummary> summary;
};
struct NodeDetails {
  LUMICE_ErrorCode error = LUMICE_OK;  // first call error; numerical refusals stay in raw statuses
  std::vector<std::string> notes;
  std::optional<LUMICE_AnalyzeExpansion> expansion;
  std::optional<LUMICE_AnalyzeDecomposition> decomposition;
  std::optional<ProfileSummary> profile;
  std::optional<LUMICE_AnalyzePoseCovariance> covariance;
  std::optional<LUMICE_AnalyzeBlur> raw_blur;
  std::optional<BlurSummary> blur;
  std::vector<ChromaticData> chromatic;
};
struct CurveDetails {
  LUMICE_ErrorCode error = LUMICE_OK;
  std::vector<std::string> notes;
  std::optional<LUMICE_AnalyzeDecomposition> decomposition;
  LUMICE_AnalyzeCoverage coverage{};
  std::vector<NodeDetails> nodes;  // original source indices; no display resampling
};

// Uses input.faces when there is no selection. Selected queries instead use the
// literal member's faces and retained source_curve, not the input's class label.
LUMICE_ErrorCode QueryInspectorDecomposition(const InspectorInput& input, LUMICE_AnalyzeDecomposition& out);
// Optional profile is copied, not recomputed for every click. The caller supplies
// a profile from the same source/node/input. No profile is invented when absent.
NodeDetails QueryNodeDetails(const InspectorInput& input, const CurveSet& curves, int curve, int node,
                             const LUMICE_AnalyzeManifold& manifold, const ProfileSummary* profile = nullptr);
// One path/density/wavelength set and one exact ProfileCurve call per curve.
// Expansion and chromatic correctors are selected-node only.
LUMICE_ErrorCode QueryCurveDetails(const InspectorInput& input, const CurveSet& curves, int index,
                                   const LUMICE_AnalyzeManifold& manifold, CurveDetails& out);

}  // namespace presenter
}  // namespace lumice
#endif  // LUMICE_PRESENTER_INSPECTOR_DATA_HPP_
