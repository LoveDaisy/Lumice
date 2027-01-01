#ifndef LUMICE_PRESENTER_ANALYZE_VIEWMODEL_HPP_
#define LUMICE_PRESENTER_ANALYZE_VIEWMODEL_HPP_

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "include/lumice_analyze.h"
#include "include/lumice_editor.h"
#include "include/lumice_query.h"

namespace lumice {
namespace presenter {

// Scene zero-width axes are atoms; Analyze uses explicit pinned types and latitude.
// Return the canonical law without modifying the captured physical ensemble.
LUMICE_AnalyzeAxisLaw AxisLawFromScene(const LUMICE_CrystalParam& ensemble);

// Full-domain reference semantics, shared by Sun hints and Lamp manifolds.
bool FullTurn(const LUMICE_AnalyzeDistribution& distribution);
bool FullLatitude(const LUMICE_AnalyzeDistribution& distribution);

// Presentation hints only: the chosen manifold never changes the actual density law.
enum class Skeleton { kRandom, kPlate, kColumn, kParry, kLowitz };
struct SkeletonChoice {
  Skeleton family = Skeleton::kRandom;
  double roll_rad = 0;
};
SkeletonChoice RecommendSkeleton(const LUMICE_AnalyzeAxisLaw& law);
const char* SkeletonName(Skeleton family);

enum class CurveLayer { kFamily, kCaustic, kCollapsed, kFiber, kTir, kCount };
// Boundary contours are not legacy Curve/Profile inputs. Keep the actual result,
// literal member and clipped piece identity independently of branch/face/sky.
struct BoundaryPiece {
  std::shared_ptr<LUMICE_AnalyzeResult> source;
  int member_index = 0;
  LUMICE_AnalyzeBoundaryArc arc{};  // nodes cleared; owned below
  std::vector<LUMICE_AnalyzeBoundaryNode> nodes;
};
struct BoundaryTrace {
  int member_index = 0;
  LUMICE_ErrorCode error = LUMICE_OK;
  LUMICE_AnalyzeBoundaryTrace info{};
  std::vector<std::shared_ptr<const BoundaryPiece>> pieces;
};
const char* EventName(int kind);
const char* CurveName(int kind);
const char* TirName(int status);

struct CurveEvent {
  LUMICE_AnalyzeEvent value{};
  std::string label;
};
enum class FiberDomainMembership { kUnknown, kInFamily, kOffFamily };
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
  std::shared_ptr<const BoundaryPiece> tir;  // non-null only for a native TIR piece
  bool collapsed_fiber = false;              // Owned Q^2 samples, not an SO(3) discovery branch.
  FiberDomainMembership fiber_membership = FiberDomainMembership::kUnknown;
};
// Pose-space membership only; Euler coordinates stored on a curve are not authoritative.
bool PoseLiesInManifold(const double pose[9], const LUMICE_AnalyzeManifold& manifold, double tol = 1e-4);
FiberDomainMembership ClassifyFiberMembership(const Curve& curve, const LUMICE_AnalyzeManifold& manifold);
// Shared only within the presenter. Construct with TakeResult on a fresh owning
// slot, never on a copied C handle alias.
using AnalyzeResult = std::shared_ptr<LUMICE_AnalyzeResult>;
AnalyzeResult TakeResult(LUMICE_AnalyzeResult*& result);
struct MemberTrace;
// A copy shares the frozen raster, not a second pixel buffer.
// View() is empty before a successful query (including after call failure), but a
// successful pinned/stopped query has a view: its explanation survives the absent raster.
class SkyBrightnessMap {
 public:
  LUMICE_ErrorCode Query(const LUMICE_AnalyzePath* path, const LUMICE_AnalyzeDensity* density,
                         const std::array<double, 3>& sun, int samples,
                         const std::vector<LUMICE_AnalyzeSkyPixel>& pixels,
                         const LUMICE_AnalyzeControl* control = nullptr,
                         const LUMICE_AnalyzeBandOptions* options = nullptr);
  // Split the deterministic class sample budget evenly (at least one per member).
  // Multiplicity weights power, not the number of lattice samples performed.
  LUMICE_ErrorCode QueryClass(const LUMICE_AnalyzeCrystal& shape, const std::vector<MemberTrace>& members,
                              double refractive_index, const LUMICE_AnalyzeDensity* density,
                              const std::array<double, 3>& sun, int samples,
                              const std::vector<LUMICE_AnalyzeSkyPixel>& pixels,
                              const LUMICE_AnalyzeControl* control = nullptr,
                              const LUMICE_AnalyzeBandOptions* options = nullptr);
  // Expand a compact map into an image; absent/non-finite cells become unavailable (-1).
  void ScatterPixels(const std::vector<int>& indices, int raster_size);
  // Borrow until replacement/destruction of the last map owning this snapshot.
  std::optional<LUMICE_AnalyzeBandMap> View() const;

 private:
  struct Aggregate {
    LUMICE_AnalyzeBandMap view{};
    std::vector<double> brightness;
  };
  AnalyzeResult source_;
  std::shared_ptr<const Aggregate> aggregate_;
};

struct MemberTrace {
  std::vector<int> faces;
  LUMICE_AnalyzeTraceInfo info{};
  AnalyzeResult source;
  std::optional<LUMICE_AnalyzeFiberInfo> fiber_info;
  int multiplicity = 1;
};
struct CurveSet {
  // Sky-distinct representatives, including those with no visible curve. Each
  // retains its own literal C trace source; multiplicity counts equal-power members.
  std::vector<MemberTrace> members;
  std::vector<Curve> curves;
  std::vector<BoundaryTrace> boundaries;  // walls never enter selectable curves
  bool boundaries_attempted = false;
  int dimension = 0;
  bool point_query_required = false;
  bool stop_requested = false;  // unprocessed class members remain unsearched, not empty proofs
};

// Typed assembly of the C value view; retains point-image segments and exact events.
Curve AssembleCurve(const LUMICE_AnalyzeCurve& source, int member_index, int source_curve);
LUMICE_ErrorCode ExpandPhysicalMembers(const LUMICE_CrystalParam& crystal, const std::vector<int>& faces, int symmetry,
                                       std::vector<std::vector<int>>& members);
struct SkyDistinctMember {
  std::vector<int> faces;
  int multiplicity = 1;
};
// Physical C-API class, quotiented only by shape-and-pose-retained PROPER
// elements (identity sky action), clamped to the requested class; sorted by faces.
LUMICE_ErrorCode ExpandSkyDistinctMembers(const LUMICE_CrystalParam& crystal, const std::vector<int>& faces,
                                          int symmetry, std::vector<SkyDistinctMember>& members);
// Copies C borrows into draw-ready values and retains their immutable source for
// later Profile queries. Appends without collapsing coverage or branches.
LUMICE_ErrorCode AppendTrace(const AnalyzeResult& trace, const std::vector<int>& faces, CurveSet& out,
                             bool fiber = false);
// Sky-distinct representatives retain literal native traces; compatible chiral members
// reuse a native mirrored result, otherwise trace independently. Only dim=1/2 have a forward
// curve query; dim=3 deliberately asks for a sky point rather than inventing a locus.
LUMICE_ErrorCode TracePhysicalClass(const LUMICE_CrystalParam& ensemble, const LUMICE_AnalyzeCrystal& shape,
                                    const std::vector<int>& faces, int symmetry, double refractive_index,
                                    const double sun[3], const LUMICE_AnalyzeManifold& manifold, CurveSet& out,
                                    const LUMICE_AnalyzeFamilyOptions* family_options = nullptr,
                                    const LUMICE_AnalyzeCausticOptions* caustic_options = nullptr,
                                    const LUMICE_AnalyzeControl* control = nullptr);

struct OpticsSummary {
  double refractive_index = 0;
  bool valid = false;
  bool grazing_accuracy_note = false;
  double area = 0;
  int area_status = 0;
  // A confirmed empty finite corridor is zero area, not an optical refusal.
  bool AreaAvailable() const { return valid && (area_status == 0 || area_status == 3); }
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

// Evidence modifies each individual claim, never the entire report. MC stays an
// orthogonal annotation; a silent forward experiment cannot prove zero support.
enum class EvidenceState { kCertified, kFinite, kRefused, kUnevaluated };
enum class McAnnotation { kAgrees, kSilent, kConflicts, kNotRun };
struct Claim {
  EvidenceState state = EvidenceState::kFinite;
  McAnnotation mc = McAnnotation::kNotRun;
  std::string content, method, coverage, reason;
};
std::string SummarizeClaim(const Claim& claim);
// The same per-claim explanation chain consumes interior D_P terrain. No new
// report state taxonomy or heuristic visibility/brightness verdict is introduced.
LUMICE_ErrorCode ExplainTerrain(const AnalyzeResult& result, std::vector<Claim>& out);
LUMICE_ErrorCode QueryTerrain(const LUMICE_AnalyzePath* path, std::vector<Claim>& out,
                              const LUMICE_AnalyzeCriticalOptions* options = nullptr);

// Only the owner thread mutates this session. A worker holds its own ticket until
// it returns; cancel never destroys an in-flight worker's stop storage. The single
// atomic flag is the only cross-thread mutable state. No GUI clock or worker here.
struct QueryTicket {
  QueryTicket();
  std::uint64_t sequence = 0;
  std::string key;
  void RequestStop();
  const LUMICE_AnalyzeControl* Control() const { return control_.get(); }
  const LUMICE_QueryControl* SpatialControl() const { return spatial_control_.get(); }
  static int ShouldStop(void* context);

 private:
  std::atomic<bool> stop_{ false };
  std::shared_ptr<LUMICE_AnalyzeControl> control_;
  std::shared_ptr<LUMICE_QueryControl> spatial_control_;
};
class QuerySession {
 public:
  // Same-key cancellation is latched. Retry must be explicit. A different key
  // withdraws the old intent and makes every old completion unadoptable.
  std::shared_ptr<QueryTicket> Begin(std::string key, bool retry = false);
  void Cancel();
  bool Complete(const std::shared_ptr<QueryTicket>& ticket, AnalyzeResult result);
  void Reset();
  bool Outstanding() const { return outstanding_; }
  bool Cancelled() const { return cancelled_; }
  const AnalyzeResult& Result() const { return result_; }

 private:
  std::uint64_t next_sequence_ = 0;
  std::shared_ptr<QueryTicket> current_;
  AnalyzeResult result_;
  bool outstanding_ = false, cancelled_ = false;
};

struct FactorSample {
  int original_index = 0;
  double arclength_rad = 0;
  ProfileSummary profile;
  std::optional<double> area, transmission, inverse_jacobian, product;
  // Finite log survives linear-density underflow; -inf is no ordinary density,
  // +inf is divergent, NaN is unavailable. None is silently replaced by zero.
  double log_rho = 0;
};
struct FiberComponent {
  int member_index = 0, component_index = 0, seed_index = 0;
  bool closed = false;
  std::vector<FactorSample> samples;
  std::optional<double> integral;
  int skipped_segments = 0;
};
struct PointPayload {
  CurveSet traces;
  std::vector<FiberComponent> components;
  int incomplete_branches = 0;
  std::string text;
};
// Full-dimensional queries consume the pending point request; restricted-manifold
// forward curves do not impersonate a full-dimensional point payload. The caller
// supplies one real sky direction, independent of any display projection.
LUMICE_ErrorCode QuerySkyPoint(const CurveSet& paths, const LUMICE_AnalyzeCrystal& shape, double refractive_index,
                               const double sun[3], const std::array<double, 3>& sky, CurveSet& out,
                               const LUMICE_AnalyzeFiberOptions* options = nullptr,
                               const LUMICE_AnalyzeControl* control = nullptr);
FactorSample AssembleFactorSample(int original_index, double arclength_rad, const ProfileSummary& profile);
// Backward traces are reversed and joined once at the seed. Incomplete branches
// remain diagnostics, never ordinary components. Original x/index survives gaps.
LUMICE_ErrorCode ProfilePointPayload(const CurveSet& traces, const LUMICE_AnalyzeCrystal& shape,
                                     double refractive_index, const LUMICE_AnalyzeDensity* density, const double sun[3],
                                     PointPayload& out);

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
                                     CurveSet& out, const LUMICE_AnalyzeFiberOptions* options = nullptr,
                                     const LUMICE_AnalyzeControl* control = nullptr) const;

 private:
  void InvalidateIfChanged(SkeletonChoice before);
  SkeletonChoice recommendation_{};
  std::optional<SkeletonChoice> override_;
  CurveSet curves_;
  Cursor cursor_;
  std::array<bool, static_cast<int>(CurveLayer::kCount)> visible_{ { true, true, true, true, true } };
};

}  // namespace presenter
}  // namespace lumice
#endif  // LUMICE_PRESENTER_ANALYZE_VIEWMODEL_HPP_
