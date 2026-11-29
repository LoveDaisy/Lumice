#ifndef LUMICE_PRESENTER_ANALYZE_VIEWMODEL_HPP_
#define LUMICE_PRESENTER_ANALYZE_VIEWMODEL_HPP_

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "include/lumice_analyze.h"
#include "include/lumice_editor.h"

namespace lumice {
namespace presenter {

// Presentation hints only: the chosen manifold never changes the actual density law.
enum class Skeleton { kRandom, kPlate, kColumn, kParry, kLowitz };
struct SkeletonChoice {
  Skeleton family = Skeleton::kRandom;
  double roll_rad = 0;
};
SkeletonChoice RecommendSkeleton(const LUMICE_AnalyzeAxisLaw& law);
const char* SkeletonName(Skeleton family);

enum class CurveLayer { kFamily, kCaustic, kCollapsed, kFiber, kCount };
const char* EventName(int kind);
const char* CurveName(int kind);

struct CurveEvent {
  LUMICE_AnalyzeEvent value{};
  std::string label;
};
struct Curve {
  int member_index = 0;
  int source_curve = 0;
  int kind = 0;
  CurveLayer layer = CurveLayer::kFamily;
  std::vector<LUMICE_AnalyzeNode> nodes;
  std::vector<LUMICE_AnalyzeSegment> segments;
  std::vector<CurveEvent> events;
  LUMICE_AnalyzeCoverage coverage{};
  std::optional<LUMICE_AnalyzeFiberBranch> fiber_branch;
};
// Shared only within the presenter. Construct with TakeResult on a fresh owning
// slot, never on a copied C handle alias.
using AnalyzeResult = std::shared_ptr<LUMICE_AnalyzeResult>;
AnalyzeResult TakeResult(LUMICE_AnalyzeResult*& result);
struct MemberTrace {
  std::vector<int> faces;
  LUMICE_AnalyzeTraceInfo info{};
  AnalyzeResult source;
  std::optional<LUMICE_AnalyzeFiberInfo> fiber_info;
};
struct CurveSet {
  // All distinct physical members, even those with no visible curve. Curves retain
  // provenance: geometrically coincident members are NOT duplicates of their measure.
  std::vector<MemberTrace> members;
  std::vector<Curve> curves;
  int dimension = 0;
  bool point_query_required = false;
};

// Typed assembly of the C value view; retains point-image segments and exact events.
Curve AssembleCurve(const LUMICE_AnalyzeCurve& source, int member_index, int source_curve);
LUMICE_ErrorCode ExpandPhysicalMembers(const LUMICE_CrystalParam& crystal, const std::vector<int>& faces, int symmetry,
                                       std::vector<std::vector<int>>& members);
// Copies C borrows into draw-ready values and retains their immutable source for
// later Profile queries. Appends without collapsing coverage or branches.
LUMICE_ErrorCode AppendTrace(const AnalyzeResult& trace, const std::vector<int>& faces, CurveSet& out,
                             bool fiber = false);
// All physical members are evaluated as literal paths. Only dim=1/2 have a forward
// curve query; dim=3 deliberately asks for a sky point rather than inventing a locus.
LUMICE_ErrorCode TracePhysicalClass(const LUMICE_CrystalParam& ensemble, const LUMICE_AnalyzeCrystal& shape,
                                    const std::vector<int>& faces, int symmetry, double refractive_index,
                                    const double sun[3], const LUMICE_AnalyzeManifold& manifold, CurveSet& out,
                                    const LUMICE_AnalyzeFamilyOptions* family_options = nullptr,
                                    const LUMICE_AnalyzeCausticOptions* caustic_options = nullptr);

struct OpticsSummary {
  double refractive_index = 0;
  bool valid = false;
  bool grazing_accuracy_note = false;
  double area = 0;
  int area_status = 0;
  double transmission = 0;
  std::vector<LUMICE_AnalyzeInterface> interfaces;
  std::string text;
};
struct ProfileSummary {
  bool context_valid = false;
  LUMICE_AnalyzeDensityValue rho{}, log_rho{};
  LUMICE_AnalyzeGeometry geometry{};
  OpticsSummary main;
  std::vector<OpticsSummary> wavelengths;
  std::string text;
};
ProfileSummary SummarizeProfile(const LUMICE_AnalyzeProfileNode& node);
// Uses the retained trace and source curve identity, not a reconstructed polyline.
LUMICE_ErrorCode ProfileCurve(const CurveSet& curves, int curve_index, const LUMICE_AnalyzePath* path,
                              const LUMICE_AnalyzeDensity* density, const LUMICE_AnalyzeManifold& manifold,
                              const double sun[3], const std::vector<const LUMICE_AnalyzePath*>& wavelengths,
                              std::vector<ProfileSummary>& out, LUMICE_AnalyzeCoverage& coverage);
struct BlurSummary {
  int status = 0;
  bool projection_available = false;
  bool azimuth_available = false;
  double major_deg = 0, minor_deg = 0;
  std::optional<double> perpendicular_deg, parallel_deg, azimuth_deg;
  std::string text;
};
BlurSummary SummarizeBlur(const LUMICE_AnalyzeBlur& blur);
struct ChromaticSummary {
  bool available = false;
  int red_status = 0, blue_status = 0;
  std::optional<double> separation_deg;
  std::string text;
};
// internal_index=-1 is position dispersion; >=1 is a particular internal TIR turn.
// Discrete multi-index optics are kept separate from this local position corrector.
ChromaticSummary SummarizeChromatic(const LUMICE_AnalyzeChromaticShift& shift, int internal_index);

struct NodeSelection {
  int curve = 0, node = 0;
};
struct Cursor {
  std::optional<NodeSelection> arc;
  std::optional<std::array<double, 3>> sky;
};

// Session owner: no scene persistence, dirty flags, server pushes or GUI clock.
// Adopt/skeleton changes invalidate result-bound cursors. Layer toggles never do.
class AnalyzeViewModel {
 public:
  const SkeletonChoice& Recommendation() const { return recommendation_; }
  SkeletonChoice EffectiveSkeleton() const { return override_.value_or(recommendation_); }
  bool HasSkeletonOverride() const { return override_.has_value(); }
  void SetRecommendation(const LUMICE_AnalyzeAxisLaw& law);
  void ChooseSkeleton(Skeleton family, double roll_rad = 0);
  void FollowRecommendation();
  LUMICE_ErrorCode Manifold(LUMICE_AnalyzeManifold& out) const;

  void Adopt(CurveSet curves);
  const CurveSet& Curves() const { return curves_; }
  bool LayerVisible(CurveLayer layer) const;
  void SetLayerVisible(CurveLayer layer, bool visible);
  const Cursor& Selection() const { return cursor_; }
  bool SelectArcNode(int curve, int node);
  void SelectSkyPoint(const std::array<double, 3>& sky);
  void ClearSelection();
  // Uses exactly the selected arc pose as the hot seed. Standalone sky selection
  // has no seed and does not pretend to have a corresponding arc node.
  LUMICE_ErrorCode LinkSelectedFiber(const LUMICE_AnalyzeCrystal& shape, double refractive_index, const double sun[3],
                                     CurveSet& out, const LUMICE_AnalyzeFiberOptions* options = nullptr) const;

 private:
  void InvalidateIfChanged(SkeletonChoice before);
  SkeletonChoice recommendation_{};
  std::optional<SkeletonChoice> override_;
  CurveSet curves_;
  Cursor cursor_;
  std::array<bool, static_cast<int>(CurveLayer::kCount)> visible_{ { true, true, true, true } };
};

}  // namespace presenter
}  // namespace lumice
#endif  // LUMICE_PRESENTER_ANALYZE_VIEWMODEL_HPP_
