#ifndef LUMICE_PRESENTER_INSPECTOR_DATA_HPP_
#define LUMICE_PRESENTER_INSPECTOR_DATA_HPP_

#include <limits>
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

// Display-only validity bound for the first-order tangent-space blur envelope.
inline constexpr double kMaxLinearBlurEnvelopeRad = 30.0 * 3.14159265358979323846 / 180.0;
bool InspectorBlurEnvelopeValid(const LUMICE_AnalyzeBlur& blur);

// Incomplete Fiber branches are diagnostics, not ordinary selectable components.
bool InspectorCurveSelectable(const Curve& curve);
bool InspectorPointImage(const Curve& curve);
// Native indices, stable within semantic groups; genuine arcs precede point images.
std::vector<int> InspectorCurveOrder(const std::vector<Curve>& curves);
std::string InspectorCurveLabel(const Curve& curve, int ordinal);
std::string InspectorCurveLabel(const std::vector<Curve>& curves, int index);
// Nearest native pose, not sky position (every pose on a fiber shares its sky).
int InspectorNearestPose(const Curve& curve, const LUMICE_AnalyzeNode& seed);
struct FiberFocus {
  std::optional<NodeSelection> selection;            // Native curve/node in PointPayload::traces.
  std::vector<std::optional<double>> contributions;  // Per-member multiplicity-weighted integrals.
};
// Finite discovered-component integrals, never node counts or nearest-arc proxies.
// Missing integrals rank below available ones; ties retain member/component/native order.
FiberFocus RankFiberContributions(const PointPayload& point);

// The lamp that lights the scene. Lengths share one unit; heights are measured from the eye.
struct InspectorLamp {
  std::optional<double> ground;
  bool beam_enabled = false;
  double distance = 0;
  double range = std::numeric_limits<double>::infinity();  // no crystals farther from the eye
  double low = -std::numeric_limits<double>::infinity(), high = std::numeric_limits<double>::infinity();
  friend bool operator==(const InspectorLamp& a, const InspectorLamp& b) {
    return a.ground == b.ground && a.distance == b.distance && a.range == b.range && a.low == b.low &&
           a.high == b.high && a.beam_enabled == b.beam_enabled;
  }
};
struct InspectorInput {
  LUMICE_AnalyzeCrystal shape{};
  LUMICE_AnalyzeAxisLaw law{};
  LUMICE_CrystalParam ensemble{};  // Frozen shape/axis distributions for physical symmetry gating.
  int symmetry = 0;
  std::vector<int> faces;
  double refractive_index = 1.31;
  std::array<double, 3> sun{};  // Toward the frozen source, including Lamp.
  std::optional<InspectorLamp> lamp;
  // Explicit n values, in caller order. All enter Profile; first/last are the
  // red/blue pair for the local chromatic corrector. Empty means main optics only.
  std::vector<double> wavelength_indices;
};
// Read-only optical limits. These never enter CurveSet::curves or Profile inputs.
struct GrazingOverlay {
  std::vector<BoundaryTrace> reports;
  bool incomplete = false;
};
// Null means eligible. Qualification uses the actual reference manifold, not its recommendation.
const char* InspectorGrazingUnavailable(const InspectorInput& input, const AnalyzeViewModel& model);
GrazingOverlay QueryInspectorGrazing(const InspectorInput& input, const LUMICE_AnalyzeManifold& manifold,
                                     const CurveSet& curves, QueryTicket* ticket = nullptr);
std::string InspectorGrazingStatus(const GrazingOverlay* overlay, int kind, bool busy);

// Worker-only Q^2 trace. Retrace each literal member; no mirror-result shortcut.
void QueryInspectorBoundaries(const InspectorInput& input, const LUMICE_AnalyzeManifold& manifold, CurveSet& curves,
                              QueryTicket* ticket = nullptr);
const char* BoundaryStatusName(int status);
const char* BoundaryEndName(int end);

// Where the light of the path ends in the sky, for the crystals the scene has: lines are cut where
// they leave its layer or range. The edges such a cut makes itself are not among them.
struct LampLine {
  int kind, member, step, face;
  std::vector<std::array<double, 3>> sky;
  std::vector<double> distance;  // eye to crystal, in the unit of InspectorLamp
};
struct LampReport {
  int member = 0;
  LUMICE_ErrorCode error = LUMICE_OK;
  LUMICE_AnalyzeLampOutline info{};
};
struct LampOverlay {
  std::vector<LampLine> lines;
  std::vector<LampReport> reports;
  bool incomplete = false;  // Failure, refusal or interruption; finite-grid coverage is separate.
  bool PartialCoverage() const;
  std::string Diagnostics() const;
};
LampOverlay QueryInspectorLamp(const InspectorInput& input, const LUMICE_AnalyzeManifold& manifold,
                               const CurveSet& curves, QueryTicket* ticket = nullptr);
// Lamp outlines consume literal physical members, not Sun caustic curves or
// Sun-sky equivalence classes. MC capture/reduction is independent of both.
LUMICE_ErrorCode PrepareInspectorLampPaths(const InspectorInput& input, const LUMICE_AnalyzeManifold& manifold,
                                           CurveSet& out);

// Clips sampled outline segments in metric position space; never adds cap curves.
void AppendClippedLampLine(const LUMICE_AnalyzeLampLine& line, int member, const InspectorLamp& lamp,
                           std::vector<LampLine>& lines);
LUMICE_ErrorCode InspectorLampManifold(const InspectorInput& input, const AnalyzeViewModel& model,
                                       LUMICE_AnalyzeManifold& manifold);
const char* InspectorLampUnavailable(const InspectorInput& input, const AnalyzeViewModel& model);
bool InspectorEyeAdjacentAvailable(const InspectorInput& input);
const char* InspectorLampNotice(const InspectorInput& input);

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
  std::optional<LUMICE_AnalyzeCollapsedSummary> collapsed;
  std::vector<ChromaticData> chromatic;
};
struct CurveDetails {
  LUMICE_ErrorCode error = LUMICE_OK;
  std::vector<std::string> notes;
  std::optional<LUMICE_AnalyzeDecomposition> decomposition;
  LUMICE_AnalyzeCoverage coverage{};
  bool collapsed_density_complete = false, collapsed_spectral_complete = false, spectral_requested = false;
  std::vector<NodeDetails> nodes;  // original source indices; no display resampling
  std::vector<std::vector<LUMICE_AnalyzeCollapsedSummary>> spectral_integrals;
  std::vector<LUMICE_AnalyzeSpectralTirEvent> spectral_events;  // Member/branch owned by this profile's curve key.
  LUMICE_ErrorCode spectral_error = LUMICE_OK;
  bool spectral_stopped = false;
  int completed_nodes = 0;
  bool profile_stopped = false;     // independent of the source boundary trace coverage
  std::vector<int> sheet_geometry;  // TIR: unavailable / regular / rank-degenerate
};

LUMICE_ErrorCode QueryCollapsedLineDensity(const InspectorInput& input, const CurveSet& curves, int curve,
                                           const LUMICE_AnalyzeManifold& manifold, CurveDetails& out,
                                           QueryTicket* ticket, bool spectral = false);
// Left slots are rho, A, T, geometry and Total; only explicit poles override NaN gaps.
struct InspectorPlotSample {
  std::array<double, 5> log_values;
  double red_transmission, blue_transmission, log_ratio;
  std::array<bool, 5> divergent{};
};
const char* InspectorPoleContext(const Curve& curve);
// Projection only: indices always address the unchanged native curve/profile arrays.
struct InspectorPlotLayout {
  struct Slot {
    int native_index;
    double display_x;
    int other_index = -1;  // Interpolated seam ink only; never a query node.
    double mix = 0;
    bool connect = false;
  };
  std::vector<Slot> slots;
  double origin = 0, length = 0, seam = 0;
  bool closed = false, reversed = false;
  int peak = -1;
  double DisplayX(double native_x) const;
  int NativeIndex(double display_x) const;
};
InspectorPlotLayout MakeInspectorPlotLayout(const Curve& curve, const std::vector<InspectorPlotSample>& samples,
                                            int fallback = 0);
InspectorPlotSample InspectorSample(const Curve& curve, const CurveDetails& data, int node, bool weighted,
                                    std::optional<double> section_weight = std::nullopt);
// Single-pose capability, including the sampled Q^2 fallback but not its aggregate Arc.
bool InspectorStepFactorsSupported(const Curve& curve, const CurveDetails& data);
// Literal interface index, never a face-id lookup. NaN means missing; physical zero is 0.
double InspectorStepFactor(const CurveDetails& data, int node, int step);
// Apply the same native/seam projection as all other factors. Zero breaks log ink.
double InspectorStepLogValue(const CurveDetails& data, const InspectorPlotLayout::Slot& slot, int step);
struct InspectorLogAxis {
  double lower, upper;
  double Normalize(double log_value) const { return (log_value - lower) / (upper - lower); }
};
InspectorLogAxis InspectorLeftAxis(const std::vector<InspectorPlotSample>& samples,
                                   const std::vector<double>& arclengths, unsigned factors, bool full);
// Input/output are display x and normalized log y; clip before converting to float pixels.
bool ClipInspectorSegment(std::array<double, 2>& a, std::array<double, 2>& b);
double InspectorRatioSpan(const std::vector<InspectorPlotSample>& samples);
std::string FiberReachabilityMessage(const LUMICE_AnalyzeFiberInfo& info);

struct CollapsedSection {
  Curve curve;
  CurveDetails profile;
  LUMICE_AnalyzeCollapsedSummary summary{};
  std::vector<LUMICE_AnalyzeCollapsedSummary> wavelength_integrals;
  int witness = -1;
  double period = 0;  // Native fiber period; zero for a nonperiodic section.
  std::vector<double> throughput;
};
// Display-only reorder/trim: retain internal optical gaps and native pose/profile alignment.
void FrameCollapsedSection(CollapsedSection& section);
int CollapsedSectionCursor(const CollapsedSection& section, double coordinate);
LUMICE_ErrorCode QueryCollapsedSection(const InspectorInput& input, const CurveSet& curves, int curve, int node,
                                       const LUMICE_AnalyzeManifold& manifold, CollapsedSection& out,
                                       QueryTicket* ticket = nullptr, bool spectral = false);

using SpherePoint = std::array<double, 3>;
struct SphereBoundaryPiece {
  int margin = 0, great_circle = 0;
  SpherePoint circle_normal{};
  std::vector<SpherePoint> points;
  std::vector<double> values;
  std::vector<int> coincident;
};
struct SphereCorner {
  SpherePoint position{};
  double value = 0, residual = 0;
  int incoming = 0, outgoing = 0;
  std::vector<int> margins, tangent, transversal, coincident;
};
struct SphereKinkArc {
  std::vector<SpherePoint> points;
  std::vector<double> values;
  int closed = 0;
  std::array<int, 2> end_gates{};
};
struct SphereKink {
  int step = 0, margin = 0, coverage = 0, status = 0, failed_seeds = 0;
  std::string note;
  std::vector<SphereKinkArc> arcs;
};
struct SphereContour {
  double level = 0;  // radians; independent short polylines, never joined across gaps
  std::vector<SpherePoint> points;
};
struct SphereGridSample {
  SpherePoint u{};
  double value = std::numeric_limits<double>::quiet_NaN();
};
struct SphereGrid {
  int width = 0;
  std::vector<SphereGridSample> samples;
};
// Linear interpolation on the retained coarse grid; display approximation, not a solver.
std::vector<SphereContour> ExtractSphereContour(const SphereGrid& grid, double delta_rad);

struct RadialFeature {
  LUMICE_AnalyzeRandomRadialFeature value{};  // Pointer fields are cleared; locus owns the samples.
  std::vector<SpherePoint> locus;
};
struct RandomRadialData {
  LUMICE_ErrorCode error = LUMICE_OK;
  LUMICE_AnalyzeRandomRadial summary{};  // Pointer fields are cleared; vectors own the payload.
  std::vector<LUMICE_AnalyzeRandomRadialBin> bins;
  std::vector<LUMICE_AnalyzeRandomRadialWavelengthBin> wavelength_bins;
  std::vector<RadialFeature> features;
};
RandomRadialData QueryRandomRadial(const InspectorInput& input, QueryTicket* ticket = nullptr);
bool RadialFeatureVisible(const LUMICE_AnalyzeRandomRadialFeature& feature, bool optical_bounds);
// Index of the nearest open critical ring within a quarter degree, or -1.
int RadialCoincidentRing(const RandomRadialData& data, double bound_rad);
std::array<double, 2> RadialGaps(const RandomRadialData& data);
std::string RadialFeatureLabel(const RandomRadialData& data, int feature);
using RadialPose = std::array<double, 9>;
std::optional<RadialPose> BuildRadialMeridianPose(const SpherePoint& witness_u, const SpherePoint& d_out_body,
                                                  const SpherePoint& sun,
                                                  const std::optional<RadialPose>& prev_pose = {});
struct RadialNode {
  std::optional<LUMICE_AnalyzeNode> node;
  NodeDetails details;
};
// ExpandNode needs only u. All exact ray/optics reads stay on the query worker.
RadialNode QueryRadialNode(const InspectorInput& input, const RandomRadialData& data, double delta_rad, int feature,
                           const std::optional<RadialPose>& prev_pose = {}, QueryTicket* ticket = nullptr);

struct SphereData {
  LUMICE_ErrorCode error = LUMICE_OK;
  std::vector<std::string> notes;
  bool cancelled = false, spectral_requested = false;
  SpherePoint entry_normal{}, default_target{};
  int boundary_status = -1;  // -1 not available; otherwise the API's walker status
  std::string boundary_message;
  std::vector<SphereBoundaryPiece> boundary_pieces;
  std::vector<SphereCorner> corners;
  std::vector<LUMICE_AnalyzeExtremum> extrema;
  std::vector<SphereKink> kinks;
  std::vector<std::vector<SphereKink>> wavelength_kinks;
  int critical_status = -1, critical_coverage_certified = 0;
  std::vector<LUMICE_AnalyzeCriticalPoint> critical_points;
  bool constant_field = false;
  double constant_value = 0;
  // Describes coarse sampling, not a completeness certificate or a zero-field claim.
  std::string contour_status = "Contours unavailable";
  std::vector<SphereContour> contours;
  SphereGrid grid;
};
// Owns every copied result; cancellation is polled between queries, grid rows and
// contour levels, and passed into the critical search's cooperative callback.
SphereData QueryInspectorSphere(const InspectorInput& input, QueryTicket* ticket = nullptr);
void QuerySphereSpectrum(const InspectorInput& input, SphereData& out, QueryTicket* ticket);
void QueryCurveSpectrum(const InspectorInput& input, const CurveSet& curves, int index,
                        const LUMICE_AnalyzeManifold& manifold, CurveDetails& out, QueryTicket* ticket);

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
                                   const LUMICE_AnalyzeManifold& manifold, CurveDetails& out,
                                   QueryTicket* ticket = nullptr);

}  // namespace presenter
}  // namespace lumice
#endif  // LUMICE_PRESENTER_INSPECTOR_DATA_HPP_
