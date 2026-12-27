#ifndef LUMICE_ANALYZE_H_
#define LUMICE_ANALYZE_H_

// Literal-path mathematics for Analyze. No scene, GUI, routing or symmetry expansion.
#include "lumice_base.h"

#ifdef __cplusplus
extern "C" {
#endif

// Angles are radians except distribution parameters (latitude, NOT zenith) and fields
// suffixed _deg. Matrices are row-major body->world, sky=-outgoing and sun points
// TOWARD the light source. Crystal lengths use the engine's reference length unit.
//
// Create/query calls borrow input only during the call. Each returned result owns an
// immutable snapshot, independent of its input path/density/result lifetimes. Getters
// may overlap; path calls must be externally serialized (kernel corridor/lazy caches).
// Borrowed arrays/strings are read-only and valid until THAT result is destroyed.
// Using a borrow after its result's Destroy is UB; releasing an input path is safe.
// Destroy takes an owning pointer SLOT, clears it and is NULL-safe/idempotent on that
// slot. Copied handle aliases do not own another share: use after Destroy or Destroy
// through an alias is UB. Complete all calls/borrow uses before Destroy. No registry.
// Output handle slots must initially be NULL; failure leaves them NULL. A live slot
// is rejected unchanged, never overwritten. Output PODs are initialized to zero before
// work (an exceptional failure can retain partial output; ignore outputs on call failure).
// Exceptions never cross C. Error codes describe call failure; numeric solver/refusal
// statuses, NaNs, density flags and incomplete coverage are DATA, not fabricated success.
#define LUMICE_ANALYZE_MAX_FACES 64

typedef struct LUMICE_AnalyzePath_ LUMICE_AnalyzePath;
typedef struct LUMICE_AnalyzeDensity_ LUMICE_AnalyzeDensity;
typedef struct LUMICE_AnalyzeResult_ LUMICE_AnalyzeResult;
typedef struct LUMICE_AnalyzeControl_ LUMICE_AnalyzeControl;
typedef struct LUMICE_AnalyzeAxisLaw_ LUMICE_AnalyzeAxisLaw;
// One-way cancellation shared with the existing analytic StopToken. Cancel may
// run on any thread while the handle lives. Queries borrow it only during the
// call; finish every query/Cancel before Destroy. NULL control means no stop.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeControlCreate(LUMICE_AnalyzeControl** out);
LUMICE_API void LUMICE_AnalyzeControlCancel(LUMICE_AnalyzeControl* control);
LUMICE_API void LUMICE_AnalyzeControlDestroy(LUMICE_AnalyzeControl** control);

// One literal path at the path handle's refractive index, no class sum or exposure.
// Directions point OUT toward the sky (not propagation). Supply unit centre and four
// cyclic corners of each spherical quadrilateral, and its positive solid angle in sr.
// Output order is input order; no particular projection or rectangular layout is required.
#define LUMICE_ANALYZE_MAX_BAND_SAMPLES 10000000

typedef struct LUMICE_AnalyzeSkyPixel_ {
  double centre[3], corners[4][3], solid_angle;
} LUMICE_AnalyzeSkyPixel;

typedef struct LUMICE_AnalyzeBandMap_ {
  // Physical power / sr per unit incident irradiance, at the input crystal scale.
  // Non-finite values are unavailable/singular, not black pixels. The first cell
  // containing the sun receives mass / solid_angle for a point-image path.
  const double* brightness;
  int pixel_count;
  int completed_samples;            // lattice samples, not a certificate of pixel convergence
  int pinned, truncated;            // no raster for a singular pose law or an interrupted query
  int rank_zero, point_mass_pixel;  // index -1 if not placed
  double mass, mass_error;          // complete rank zero only: total power and last twist-quadrature change
  int mass_converged;               // lattice mean or met the twist refinement criterion; not an error bound
  unsigned int density_flags;       // union of AnalyzeDensityValue flags from evaluated poses
} LUMICE_AnalyzeBandMap;

LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeBandSum(const LUMICE_AnalyzePath* path, const LUMICE_AnalyzeDensity* density,
                                                  const double sun[3], int sample_count,
                                                  const LUMICE_AnalyzeSkyPixel* pixels, int pixel_count,
                                                  const LUMICE_AnalyzeControl* control, LUMICE_AnalyzeResult** out);
// Optional visualization bandwidth. Defaults are the strict corner boxcar. A positive
// minimum recentres the band on the pixel; smooth_kernel (0 or 1) selects a tent with
// exact clipped-support normalization. Rank-zero point power/placement is unchanged.
// min_half_width_rad must be finite, >=0 and <pi. NULL options means strict defaults.
typedef struct LUMICE_AnalyzeBandOptions_ {
  double min_half_width_rad;
  int smooth_kernel;
} LUMICE_AnalyzeBandOptions;
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeBandDefaults(LUMICE_AnalyzeBandOptions* out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeBandSumWithOptions(const LUMICE_AnalyzePath* path,
                                                             const LUMICE_AnalyzeDensity* density, const double sun[3],
                                                             int sample_count, const LUMICE_AnalyzeSkyPixel* pixels,
                                                             int pixel_count, const LUMICE_AnalyzeBandOptions* options,
                                                             const LUMICE_AnalyzeControl* control,
                                                             LUMICE_AnalyzeResult** out);

LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetBandMap(const LUMICE_AnalyzeResult* result, LUMICE_AnalyzeBandMap* out);

// kind: 0 prism, 1 pyramid. height is the prism section's height. The six face distances
// must be finite and float-representable; negative values are allowed (configuration semantics).
// Prism-only unused pyramid fields must be zero.
typedef struct LUMICE_AnalyzeCrystal_ {
  int kind;
  double height, face_distance[6];
  double upper_h, lower_h, upper_wedge_deg, lower_wedge_deg;
} LUMICE_AnalyzeCrystal;

typedef struct LUMICE_AnalyzeDecomposition_ {
  double fold_matrix[9], entry_normal[3], unfolded_exit_normal[3];
  double fold_dot, wedge_angle, cosine_tolerance;
  int slab, identity, has_fixed_axis;
  double fixed_axis[3];  // improper M: -1 eigenvector; unavailable near degenerate rotations
} LUMICE_AnalyzeDecomposition;

typedef struct LUMICE_AnalyzeFieldSample_ {
  double d_p, d_value, d_p_grazing, d_p_exit_limit, a_p, t_p;
  int v_p;
  int location;                                  // 0 interior, 1 boundary, 2 exterior
  double margins[2 * LUMICE_ANALYZE_MAX_FACES];  // entry cos/disc, internal cos/TIR, exit cos/disc; TIR positive=total
  int margin_count;
  double validity_margins[LUMICE_ANALYZE_MAX_FACES + 2];  // excludes internal TIR discriminants
  int validity_count;
} LUMICE_AnalyzeFieldSample;

typedef struct LUMICE_AnalyzeFieldJet_ {
  double value, tangent_gradient[3], tangent_basis[2][3], hessian[2][2], d_p_dn;
  double margins[2 * LUMICE_ANALYZE_MAX_FACES], margins_dn[2 * LUMICE_ANALYZE_MAX_FACES];
  int margin_count;  // Riemannian Hessian in returned basis; derivatives also include index n
} LUMICE_AnalyzeFieldJet;

typedef struct LUMICE_AnalyzeArea_ {
  double value, area_perp_internal;
  int status;  // 0 ok, 1 entry backface, 2 exit critical angle, 3 corridor empty
} LUMICE_AnalyzeArea;

typedef struct LUMICE_AnalyzeRay_ {
  LUMICE_AnalyzeArea area;
  int status;  // recovery: 0 ok, 1 not evaluated, 2 degenerate; no approximate path on refusal
  double contacts[LUMICE_ANALYZE_MAX_FACES][3];
  int contact_count;
} LUMICE_AnalyzeRay;

typedef struct LUMICE_AnalyzeBoundaryPiece_ {
  int margin, great_circle;
  double circle_normal[3];
  const double* points;  // point_count x 3
  const double* values;  // D_P at those points
  int point_count;
  const int* coincident;
  int coincident_count;
} LUMICE_AnalyzeBoundaryPiece;

typedef struct LUMICE_AnalyzeCorner_ {
  double position[3], value, residual;
  int incoming, outgoing;
  const int *margins, *tangent, *transversal, *coincident;
  int margin_count, tangent_count, transversal_count, coincident_count;
} LUMICE_AnalyzeCorner;

typedef struct LUMICE_AnalyzeExtremum_ {
  double position[3], value;
  int kind;  // 0 minimum, 1 maximum, 2 saddle, 3 degenerate
  int strict, corner;
} LUMICE_AnalyzeExtremum;

typedef struct LUMICE_AnalyzeBoundary_ {
  int status;  // 0 ok; nonzero is a boundary walker refusal, message gives the reason
  const char* message;
  const LUMICE_AnalyzeBoundaryPiece* pieces;
  int piece_count;
  const LUMICE_AnalyzeCorner* corners;
  int corner_count;
  const LUMICE_AnalyzeExtremum* extrema;  // in WALK order, not sorted by value
  int extremum_count;
  double first_point[3];
  int has_plateau;
  double plateau_value;
} LUMICE_AnalyzeBoundary;

typedef struct LUMICE_AnalyzeKinkArc_ {
  const double *points, *values;  // 3N and N
  int point_count, closed, end_gates[2];
} LUMICE_AnalyzeKinkArc;

typedef struct LUMICE_AnalyzeKink_ {
  int step, margin;
  double refractive_index;
  int coverage;  // 0 closed-form authority, 1 marched UNCERTIFIED (even with zero failed seeds)
  int has_normal;
  double normal[3];
  const LUMICE_AnalyzeKinkArc* arcs;
  int arc_count, failed_seeds, status;
  const char* note;
} LUMICE_AnalyzeKink;

// D_P terrain on the body sphere. This is an interior multistart root search, NOT a
// completeness proof. Boundary extrema remain in AnalyzePathBoundary. Classifications
// concern pushforward of smooth NONZERO area weight, not arbitrary pose densities.
typedef struct LUMICE_AnalyzeCriticalOptions_ {
  int seed_count, maximum_iterations, maximum_evaluations;
  double gradient_relative_tolerance, hessian_relative_tolerance, maximum_step, dedup_distance;
  // Called synchronously at cooperative poll sites, nonzero latches cancellation.
  // Callback/context are borrowed only for this call, never stored in the result.
  // The callback must not throw; synchronize any state shared with another thread.
  int (*should_stop)(void* context);
  void* stop_context;
} LUMICE_AnalyzeCriticalOptions;
typedef struct LUMICE_AnalyzeCriticalPoint_ {
  double u[3], value, eigenvalues[2], gradient_norm, relative_threshold;
  int kind;         // 0 minimum, 1 maximum, 2 saddle, 3 degenerate, 4 unavailable
  int singularity;  // 0 unavailable, 1 finite jump, 2 logarithmic divergence
} LUMICE_AnalyzeCriticalPoint;
typedef struct LUMICE_AnalyzeCriticalPoints_ {
  int status;                                 // 0 finished, 1 cooperatively stopped, 2 evaluation budget exhausted
  const LUMICE_AnalyzeCriticalPoint* points;  // owned by this result, frozen at publication
  int point_count;
  int seeds_planned, seeds_attempted, converged_seeds, failed_seeds, exterior_seeds;
  int nonfinite_jets, evaluations;
  int coverage_certified;  // 0 for multistart; 1 only for the constant slab algebra
  int constant_field;      // no-reflection slab M=I: entire critical set degenerate, no isolated points
  double constant_value;   // meaningful only when constant_field=1
} LUMICE_AnalyzeCriticalPoints;
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeCriticalDefaults(LUMICE_AnalyzeCriticalOptions* out);
// NULL options choose defaults, with no cancellation callback.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzePathCriticalPoints(const LUMICE_AnalyzePath* path,
                                                             const LUMICE_AnalyzeCriticalOptions* options,
                                                             LUMICE_AnalyzeResult** out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetCriticalPoints(const LUMICE_AnalyzeResult* result,
                                                            LUMICE_AnalyzeCriticalPoints* out);

// Path construction accepts 1..64 present literal faces and finite refractive_index > 1.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzePathCreate(const LUMICE_AnalyzeCrystal* crystal, const int* faces,
                                                     int face_count, double refractive_index, LUMICE_AnalyzePath** out);
LUMICE_API void LUMICE_AnalyzePathDestroy(LUMICE_AnalyzePath** path);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzePathDecompose(const LUMICE_AnalyzePath* path,
                                                        LUMICE_AnalyzeDecomposition* out);
// Unit body source u. Jets are optional; their invalid/outside-domain NaNs are retained.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzePathEvaluateU(const LUMICE_AnalyzePath* path, const double u[3],
                                                        LUMICE_AnalyzeFieldSample* sample, LUMICE_AnalyzeFieldJet* jet);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzePathRecover(const LUMICE_AnalyzePath* path, const double u[3],
                                                      LUMICE_AnalyzeRay* out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzePathBoundary(const LUMICE_AnalyzePath* path, LUMICE_AnalyzeResult** out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetBoundary(const LUMICE_AnalyzeResult* result, LUMICE_AnalyzeBoundary* out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzePathKinks(const LUMICE_AnalyzePath* path, LUMICE_AnalyzeResult** out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetKinks(const LUMICE_AnalyzeResult* result, const LUMICE_AnalyzeKink** out,
                                                   int* count);
LUMICE_API void LUMICE_AnalyzeResultDestroy(LUMICE_AnalyzeResult** result);

// Euler axes: azimuth, zenith, roll. A free periodic axis spans exactly 2*pi;
// zenith is nonperiodic in [0,pi]. Pinned axes read only value.
typedef struct LUMICE_AnalyzePoseAxis_ {
  int free_axis;
  double value, min_val, max_val;
  int periodic;
} LUMICE_AnalyzePoseAxis;
typedef struct LUMICE_AnalyzeManifold_ {
  LUMICE_AnalyzePoseAxis axes[3];
} LUMICE_AnalyzeManifold;
// family: 0 random, 1 plate, 2 column, 3 Parry, 4 Lowitz. roll_rad used for 3/4.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeManifoldFamily(int family, double roll_rad, LUMICE_AnalyzeManifold* out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeManifoldValidate(const LUMICE_AnalyzeManifold* manifold, int* dimension);

typedef enum LUMICE_AnalyzeCurveKind_ {
  LUMICE_ANALYZE_FAMILY_1D,
  LUMICE_ANALYZE_CAUSTIC_2D,
  LUMICE_ANALYZE_COLLAPSED_2D,
  LUMICE_ANALYZE_SKY_FIBER
} LUMICE_AnalyzeCurveKind;
typedef enum LUMICE_AnalyzeEventKind_ {
  LUMICE_ANALYZE_OPTICAL_BOUNDARY,
  LUMICE_ANALYZE_DOMAIN_BOUNDARY,
  LUMICE_ANALYZE_CORRIDOR_CUTOFF,
  LUMICE_ANALYZE_TIR_ONSET,
  LUMICE_ANALYZE_CUSP,
  LUMICE_ANALYZE_STATIONARY_POINT,
  LUMICE_ANALYZE_LOCUS_SINGULARITY
} LUMICE_AnalyzeEventKind;

typedef struct LUMICE_AnalyzeNode_ {
  double param[3], pose[9], u[3], sky[3], tangent[3];
  double sky_speed, sigma1, sigma2, arclength;
  // tangent: Euler parameter tangent except for SKY_FIBER, where it is right-so(3).
  // arclength is parameter/so(3) length, NOT sky arclength.
} LUMICE_AnalyzeNode;
typedef struct LUMICE_AnalyzeSegment_ {
  int start_idx, end_idx;  // inclusive
  int kind;                // 0 arc, 1 point image
  int corridor_open;
} LUMICE_AnalyzeSegment;
typedef struct LUMICE_AnalyzeEvent_ {
  int kind;
  double arclength, param[3], pose[9], sky[3];
  int detail_index;  // margin, Euler axis, internal path position, or -1
} LUMICE_AnalyzeEvent;
typedef struct LUMICE_AnalyzeCoverage_ {
  int seed_grid_n, closed, budget_truncated, unresolved_singularities, failed_seeds;
} LUMICE_AnalyzeCoverage;
typedef struct LUMICE_AnalyzeCurve_ {
  int kind;
  const LUMICE_AnalyzeNode* nodes;
  int node_count;
  const LUMICE_AnalyzeSegment* segments;
  int segment_count;
  const LUMICE_AnalyzeEvent* events;
  int event_count;
  LUMICE_AnalyzeCoverage coverage;
} LUMICE_AnalyzeCurve;
typedef struct LUMICE_AnalyzeTraceInfo_ {
  int curve_count, generic_rank, stop_requested;
  LUMICE_AnalyzeCoverage coverage;
} LUMICE_AnalyzeTraceInfo;

// Optional density_law is borrowed only during tracing/refinement (latitude, NOT zenith).
// NULL retains density-free refinement; Defaults clears it. Does not change the manifold.
typedef struct LUMICE_AnalyzeFamilyOptions_ {
  int scan_samples;
  double max_step, min_step, max_turning_angle, speed_tol, stationary_tol;
  int bisection_iters, max_nodes_per_branch;
  const LUMICE_AnalyzeAxisLaw* density_law;
} LUMICE_AnalyzeFamilyOptions;
typedef struct LUMICE_AnalyzeCausticOptions_ {
  int seed_grid_n;
  double rank_tol, residual_tol, grad_tol, speed_tol, pole_tol;
  double initial_step, min_step, max_step, max_turning_angle, event_slowdown_margin;
  int max_newton_iters, max_steps_per_branch, max_curves;
  double dedup_tol, closure_tol;
  int bisection_iters;
  const LUMICE_AnalyzeAxisLaw* density_law;  // same borrow/default contract as FamilyOptions
} LUMICE_AnalyzeCausticOptions;
// NULL options select kernel defaults. Use Defaults before overriding individual fields.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeTraceDefaults(LUMICE_AnalyzeFamilyOptions* family,
                                                        LUMICE_AnalyzeCausticOptions* caustic);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeTraceFamily1D(const LUMICE_AnalyzePath* path, const double sun[3],
                                                        const LUMICE_AnalyzeManifold* manifold,
                                                        const LUMICE_AnalyzeFamilyOptions* options,
                                                        LUMICE_AnalyzeResult** out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeTraceCausticLocus(const LUMICE_AnalyzePath* path, const double sun[3],
                                                            const LUMICE_AnalyzeManifold* manifold,
                                                            const LUMICE_AnalyzeCausticOptions* options,
                                                            LUMICE_AnalyzeResult** out);
// Controlled variants add only cooperative cancellation; numerical options,
// frozen-result ownership and partial-stop reporting are otherwise identical.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeTraceFamily1DControlled(const LUMICE_AnalyzePath* path, const double sun[3],
                                                                  const LUMICE_AnalyzeManifold* manifold,
                                                                  const LUMICE_AnalyzeFamilyOptions* options,
                                                                  const LUMICE_AnalyzeControl* control,
                                                                  LUMICE_AnalyzeResult** out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeTraceCausticLocusControlled(
    const LUMICE_AnalyzePath* path, const double sun[3], const LUMICE_AnalyzeManifold* manifold,
    const LUMICE_AnalyzeCausticOptions* options, const LUMICE_AnalyzeControl* control, LUMICE_AnalyzeResult** out);
// Mirrors a native trace using an improper body carrier G from FindRaypathSkyMirrors.
// R'=S_sun*R*G^T, u'=G*u, sky'=S_sun*sky; S_sun fixes sun and world z.
// sun and manifold must match the source trace inputs; the result does not record them.
// Checks all node/event poses against the supplied manifold and the exact Euler chart.
// Unsupported carriers or out-of-domain poses return OK with compatible=0 and *out=NULL;
// malformed matrices, sun or manifold return INVALID_VALUE. All pointers are required.
// Success sets compatible=1 and returns an independently owned trace, usable by all native
// curve/profile/spectrum/collapsed queries. Source may be destroyed immediately afterwards.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeMirrorResult(const LUMICE_AnalyzeResult* source,
                                                       const LUMICE_AnalyzeManifold* manifold, const double sun[3],
                                                       const double mirror_matrix[9], int* out_compatible,
                                                       LUMICE_AnalyzeResult** out);

// Trace and fiber results share this getter. For fibers generic_rank=-1 (not measured),
// seed_grid_n=0 (no Euler grid), stop_requested mirrors FiberInfo, closed/budget flags
// are ORs across all published curves (stop also truncates), and counts are summed.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetTraceInfo(const LUMICE_AnalyzeResult* result,
                                                       LUMICE_AnalyzeTraceInfo* out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetCurve(const LUMICE_AnalyzeResult* result, int curve_index,
                                                   LUMICE_AnalyzeCurve* out);

// type: 0 pinned, 1 uniform FULL width, 2 Gaussian stddev, 3 zigzag amplitude,
// 4 Laplacian scale, 5 GaussianLegacy stddev. Parameters match production float storage.
typedef struct LUMICE_AnalyzeDistribution_ {
  int type;
  float center, spread;
} LUMICE_AnalyzeDistribution;
struct LUMICE_AnalyzeAxisLaw_ {
  LUMICE_AnalyzeDistribution azimuth, latitude, roll;
};
// Density is relative to normalized Haar probability (free coordinates only for pinned
// supports). Exact continuum target, not the production sampler's finite inverse LUT.
// Flags: 1 invalid pose, 2 undefined pole, 4 near pole, 8 cusp, 16 azimuth required,
// 32 quadrature accuracy, 64 circular mean undefined, 128 unbounded peak. Never clamp.
typedef struct LUMICE_AnalyzeDensityValue_ {
  double value;
  unsigned int flags;
} LUMICE_AnalyzeDensityValue;
typedef struct LUMICE_AnalyzeVariances_ {
  double azimuth, latitude, roll;  // rad^2, centered latitude and circular angular variances
  unsigned int flags;
} LUMICE_AnalyzeVariances;
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeDensityCreate(const LUMICE_AnalyzeAxisLaw* law, LUMICE_AnalyzeDensity** out);
LUMICE_API void LUMICE_AnalyzeDensityDestroy(LUMICE_AnalyzeDensity** density);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeDensityEvaluate(const LUMICE_AnalyzeDensity* density, const double pose[9],
                                                          LUMICE_AnalyzeDensityValue* rho,
                                                          LUMICE_AnalyzeDensityValue* log_rho);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeDensityVariances(const LUMICE_AnalyzeDensity* density,
                                                           LUMICE_AnalyzeVariances* out);

typedef struct LUMICE_AnalyzeInterface_ {
  double incidence, discriminant, factor;  // internal disc NEGATIVE=total (opposite field margin sign)
  int reached, factor_available;
  int tir;  // 0 unavailable, 1 partial, 2 critical, 3 total, 4 not internal
} LUMICE_AnalyzeInterface;
typedef struct LUMICE_AnalyzeOptics_ {
  double refractive_index;
  int valid, grazing_accuracy_note;
  double transmission;
  LUMICE_AnalyzeArea area;
  const LUMICE_AnalyzeInterface* interfaces;
  int interface_count;
} LUMICE_AnalyzeOptics;
typedef struct LUMICE_AnalyzeGeometry_ {
  int status;  // 0 not applicable, 1 available, 2 invalid node, 3 unavailable, 4 not caustic, 5 degenerate
  double inverse_normal_jacobian, lateral_beta, fold_concentration, sigma1, sigma2;
  double kernel[2], sky_normal[3];
  // Caustic coefficient uses free Euler dq measure, NOT Haar.
  // FAMILY_1D: dt/ds_sky = 1/sigma1 along the single free Euler coordinate (sigma2=0).
  // SKY_FIBER: SO(3) coarea normal factor 1/J_perp. Stationary 1D speed leaves the factor NaN.
} LUMICE_AnalyzeGeometry;
typedef struct LUMICE_AnalyzeProfileNode_ {
  int context_valid;
  LUMICE_AnalyzeDensityValue rho, log_rho;
  LUMICE_AnalyzeOptics main;
  const LUMICE_AnalyzeOptics* wavelengths;
  int wavelength_count;
  LUMICE_AnalyzeGeometry geometry;
} LUMICE_AnalyzeProfileNode;
typedef struct LUMICE_AnalyzeProfileOptions_ {
  double context_tolerance, grazing_discriminant, rank_relative_tolerance;
} LUMICE_AnalyzeProfileOptions;
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeProfileDefaults(LUMICE_AnalyzeProfileOptions* out);
// Each wavelength is an explicit n (no wavelength interpolation/derivatives at TIR).
// Paths must have identical crystal shape and literal faces. Empty list = main only.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeProfile(const LUMICE_AnalyzePath* path, const LUMICE_AnalyzeResult* curves,
                                                  int curve_index, const LUMICE_AnalyzeDensity* density,
                                                  const LUMICE_AnalyzeManifold* manifold, const double sun[3],
                                                  const LUMICE_AnalyzePath* const* wavelengths, int wavelength_count,
                                                  const LUMICE_AnalyzeProfileOptions* options,
                                                  LUMICE_AnalyzeResult** out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetProfile(const LUMICE_AnalyzeResult* result,
                                                     const LUMICE_AnalyzeProfileNode** nodes, int* count,
                                                     LUMICE_AnalyzeCoverage* coverage);

// Fixed reference curve, NOT chromatic retracing; comparison shape/order as Profile.
// These spectral queries ship Controlled-only; control=NULL is the uncontrolled behavior.
// Empty list scans main (index -1). Partial events survive stop; no completeness claim.
// Attribution: 0 curve pose, 1 shared reference fiber (numerical evidence), 2 witness only.
// Direction: 0 total->partial, 1 partial->total along increasing traced arclength.
typedef struct LUMICE_AnalyzeSpectralTirEvent_ {
  LUMICE_AnalyzeNode node;
  int internal_step_index, face_id, wavelength_index;
  double refractive_index;
  int transition_direction, attribution;
} LUMICE_AnalyzeSpectralTirEvent;
typedef struct LUMICE_AnalyzeSpectralTir_ {
  const LUMICE_AnalyzeSpectralTirEvent* events;
  int event_count, stop_requested;
} LUMICE_AnalyzeSpectralTir;
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeScanCurveTirControlled(
    const LUMICE_AnalyzePath* path, const LUMICE_AnalyzeResult* curves, int curve_index,
    const LUMICE_AnalyzeManifold* manifold, const double sun[3], const LUMICE_AnalyzePath* const* wavelengths,
    int wavelength_count, const LUMICE_AnalyzeControl* control, LUMICE_AnalyzeResult** out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetSpectralTir(const LUMICE_AnalyzeResult* result,
                                                         LUMICE_AnalyzeSpectralTir* out);
// Native COLLAPSED_2D base node retains its chart; comparisons share reference fiber measure.
// Unavailable density/speed is NaN; flags/budget_truncated retain refusals/cancellation.
typedef struct LUMICE_AnalyzeCollapsedSummary_ {
  int available, corridor_open, witness_open, is_plateau, budget_truncated, open_lobe_count, evaluations;
  double integral, average, weighted_integral, line_density;
  unsigned int density_flags;
  // Integral of A J df, its whole-fiber mean <A>, and <AT>/<A> (NaN for zero area).
  double area_integral, area_average, effective_transmission;
} LUMICE_AnalyzeCollapsedSummary;
// Reads the already-computed unweighted trace summary without evaluating the fiber again.
// Density-weighted values are unavailable here; EvaluateCollapsedFiber supplies them on demand.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetCurveCollapsedSummary(const LUMICE_AnalyzeResult* curves, int curve_index,
                                                                   int node_index, LUMICE_AnalyzeCollapsedSummary* out);
typedef struct LUMICE_AnalyzeCollapsedFiber_ {
  LUMICE_AnalyzeCollapsedSummary main;
  const LUMICE_AnalyzeCollapsedSummary* wavelengths;
  int wavelength_count, sample_count, witness_index;
  const double* open_intervals;  // interval_count x 2, reference fiber coordinates
  int interval_count;
} LUMICE_AnalyzeCollapsedFiber;
typedef struct LUMICE_AnalyzeCollapsedSample_ {
  LUMICE_AnalyzeNode node;
  LUMICE_AnalyzeProfileNode profile;
  double coordinate, weight;
  int corridor_open;
} LUMICE_AnalyzeCollapsedSample;
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeEvaluateCollapsedFiberControlled(
    const LUMICE_AnalyzePath* path, const LUMICE_AnalyzeResult* curves, int curve_index, int node_index,
    const LUMICE_AnalyzeDensity* density, const LUMICE_AnalyzeManifold* manifold, const double sun[3],
    const LUMICE_AnalyzePath* const* wavelengths, int wavelength_count, const LUMICE_AnalyzeControl* control,
    LUMICE_AnalyzeResult** out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetCollapsedFiber(const LUMICE_AnalyzeResult* result,
                                                            LUMICE_AnalyzeCollapsedFiber* out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetCollapsedFiberSample(const LUMICE_AnalyzeResult* result, int sample_index,
                                                                  LUMICE_AnalyzeCollapsedSample* out);

typedef struct LUMICE_AnalyzeExpansion_ {
  LUMICE_AnalyzeRay ray;
  double directions[LUMICE_ANALYZE_MAX_FACES + 1][3];  // body propagation: incident, internal legs, outgoing
  int direction_count;
  double interface_factors[LUMICE_ANALYZE_MAX_FACES];
  int interface_count;
} LUMICE_AnalyzeExpansion;
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeExpandNode(const LUMICE_AnalyzePath* path, const LUMICE_AnalyzeNode* node,
                                                     LUMICE_AnalyzeExpansion* out);

typedef struct LUMICE_AnalyzeChromaticOptions_ {
  double parameter_tolerance, max_travel;
  int maximum_iterations;
} LUMICE_AnalyzeChromaticOptions;
typedef struct LUMICE_AnalyzeChromaticPoint_ {
  int status;  // 0 converged, 1 invalid, 2 unsupported, 3 optical, 4 outside domain,
               // 5 degenerate, 6 travel limit, 7 iteration limit
  LUMICE_AnalyzeNode node;
  double correction_rad, travelled_rad;
  int iterations;
} LUMICE_AnalyzeChromaticPoint;
typedef struct LUMICE_AnalyzeChromaticShift_ {
  LUMICE_AnalyzeChromaticPoint red, blue;
  int available;
  double dx[3], angle_rad;  // blue.sky-red.sky (Cartesian chord) and angular separation
} LUMICE_AnalyzeChromaticShift;
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeChromaticDefaults(LUMICE_AnalyzeChromaticOptions* out);
// internal_index=-1: geometric position shift; 1..N-2: TIR onset shift.
// Same-seed local correctors, NOT global discovery; collapsed/fiber kinds refuse.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeComputeChromaticShift(
    const LUMICE_AnalyzePath* red, const LUMICE_AnalyzePath* blue, int kind, const LUMICE_AnalyzeManifold* manifold,
    const double sun[3], const LUMICE_AnalyzeNode* seed, int internal_index,
    const LUMICE_AnalyzeChromaticOptions* options, LUMICE_AnalyzeChromaticShift* out);

// Hot seed PLUS global band discovery. Incomplete candidates are retained, not silently dropped.
// Classified components expose one curve each: open arcs join reversed backward to forward,
// sharing one seed, with SO(3) arclength measured from the backward boundary. Incomplete
// forward/backward diagnostic traces remain independent curves with their original provenance.
typedef struct LUMICE_AnalyzeFiberOptions_ {
  int sample_count, maximum_steps, maximum_evaluations;
  double band_half_width, cluster_radius, dedup_distance;
  const LUMICE_AnalyzeAxisLaw* density_law;  // borrowed during call; NULL/Defaults = density-free refinement
} LUMICE_AnalyzeFiberOptions;
typedef struct LUMICE_AnalyzeFiberInfo_ {
  int status;  // 0 converged, 1 invalid, 2 seed rejected, 3 not converged, 4 stopped
  int hot_seed_admitted, stop_requested, hot_component;
  int component_count, incomplete_count, pool_count, extra_seed_count, raw_cluster_count, admissible_count;
  int dedup_merged, arc_stitched, arc_backward_failed, arc_backward_closed_anomaly;
  int incomplete_unnamed_event, incomplete_not_converged;
  // Sampled evidence from the existing lattice; NOT continuous reachability guarantees.
  int optical_valid_count, optical_band_count, closed_corridor_band_count, zero_transmission_band_count;
  double target_deviation_rad, optical_deviation_min_rad, optical_deviation_max_rad;  // range NaN if no valid optics
  int reach_status;  // 0 unknown (unfinished or no resolved refusal), 1 optical infeasible, 2 outside deflection range,
                     // 3 corridor closed in band, 4 zero transmission in band, 5 band has candidates
} LUMICE_AnalyzeFiberInfo;
typedef struct LUMICE_AnalyzeFiberBranch_ {
  int incomplete, component_index, backward, status, reason, cause;
  // Classified curves have backward=0; status/reason describe the forward termination.
  // Both open-arc endpoint events are retained. Incomplete curves keep their trace direction.
  // status: 0 closed, 1 event terminated, 2 numerical failure, 3 budget exhausted.
  // reason: 0 closed loop, 1 TIR, 2 branch boundary, 3 path infeasible, 4 visibility,
  // 5 chart boundary, 6 rank loss, 7 topology ambiguity, 8 corrector, 9 linear solve,
  // 10 nonfinite, 11 step underflow, 12 invalid input, 13 step budget,
  // 14 arclength budget, 15 evaluation budget.
  // cause: -1 classified; otherwise 0 backward failed, 1 backward closed anomaly,
  // 2 unnamed event, 3 not converged. component_index indexes the appropriate group.
} LUMICE_AnalyzeFiberBranch;
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeFiberDefaults(LUMICE_AnalyzeFiberOptions* out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeLinkFiber(const LUMICE_AnalyzePath* path, const double sun[3],
                                                    const LUMICE_AnalyzeNode* seed,
                                                    const LUMICE_AnalyzeFiberOptions* options,
                                                    LUMICE_AnalyzeResult** out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeLinkFiberControlled(const LUMICE_AnalyzePath* path, const double sun[3],
                                                              const LUMICE_AnalyzeNode* seed,
                                                              const LUMICE_AnalyzeFiberOptions* options,
                                                              const LUMICE_AnalyzeControl* control,
                                                              LUMICE_AnalyzeResult** out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetFiberInfo(const LUMICE_AnalyzeResult* result,
                                                       LUMICE_AnalyzeFiberInfo* out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetFiberBranch(const LUMICE_AnalyzeResult* result, int curve_index,
                                                         LUMICE_AnalyzeFiberBranch* out);

typedef struct LUMICE_AnalyzePoseCovariance_ {
  int status;            // 0 ok, 1 invalid, 2 unsupported azimuth, 3 moment unavailable, 4 path invalid, 5 nonfinite
  const char* error;     // static diagnostic string, never freed
  double sigma_pose[9];  // right-trivialized R exp([omega]x), rad^2
  int pole_marginal;     // exact pole uses RAW marginal second moment, not centered variance
} LUMICE_AnalyzePoseCovariance;
typedef struct LUMICE_AnalyzeBlur_ {
  int status;
  const char* error;  // static diagnostic string
  double sky[3], basis[2][3], j_sky[2][3], sigma_sky[2][2];
  double sigma_major, sigma_minor, major_azimuth;
  int azimuth_available;  // isotropic ellipse has no distinguished principal azimuth
  int projection_available;
  double sigma_perp, sigma_parallel;  // stddev radians; unavailable at point images
} LUMICE_AnalyzeBlur;
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeComputePoseCovariance(const LUMICE_AnalyzeDensity* density,
                                                                const double pose[9],
                                                                LUMICE_AnalyzePoseCovariance* out);
// source direction sun; covariance is a finite symmetric PSD right-so(3) tensor.
// Optional node projects its correctly interpreted tangent; no node => no projection.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeSkyBlur(const LUMICE_AnalyzePath* path, const double sun[3],
                                                  const double pose[9], const double sigma_pose[9],
                                                  const LUMICE_AnalyzeNode* node, int curve_kind,
                                                  LUMICE_AnalyzeBlur* out);

// Haar-uniform Random SO(3) reduction. No sun direction, density or class expansion.
// Counts must be positive (adaptive_min_kept may be zero); adaptive_lattice_n >= lattice_n.
// include_chromatic_edges is 0/1. NULL options select defaults. Comparison paths must
// have identical shape/literal faces, ordered red to blue; count zero permits NULL.
typedef struct LUMICE_AnalyzeRandomRadialOptions_ {
  int lattice_n, adaptive_lattice_n, adaptive_min_kept, bin_count;
  int include_chromatic_edges;
} LUMICE_AnalyzeRandomRadialOptions;

typedef struct LUMICE_AnalyzeRandomRadialBin_ {
  double delta_lo_rad, delta_hi_rad, delta_center_rad;
  double radiance, mean_area, effective_transmission;
  int sample_count, has_witness;
  double witness_u[3], witness_area, witness_transmission;
} LUMICE_AnalyzeRandomRadialBin;
typedef struct LUMICE_AnalyzeRandomRadialWavelengthBin_ {
  double radiance, effective_transmission;
} LUMICE_AnalyzeRandomRadialWavelengthBin;

typedef struct LUMICE_AnalyzeRandomRadialFeature_ {
  int kind;  // 0 point mass, 1 pole singularity, 2 critical ring, 3 chromatic edge ring
  double delta_rad;
  int onset_location;  // 0 interior, 1 boundary
  int onset_source;    // 0 minimum, 1 maximum, 2 saddle, 3 degenerate, 4 slab axis,
                       // 5 slab circle, 6 boundary extremum, 7 corner
  int onset_profile;   // 0 finite jump, 1 log, 2 inverse sqrt, 3 cone point,
                       // 4 crease, 5 boundary onset, 6 degenerate
  double gradient_norm;
  int has_measure_limit;
  double measure_limit;
  int multiplicity, corridor_open, has_witness;
  double witness_u[3], witness_area, witness_transmission;
  const double* locus_u;  // locus_count x 3 open sampled points, not connected arcs
  int locus_count;
  double mass;  // point mass only: total Haar mean A*T, not radiance
  int has_chromatic_match;
  double delta_red_rad, delta_blue_rad, shift_rad, spread_rad, contrast, lit_fraction;
  int color;                        // 0 blue, 1 red, 2 white, 3 none
  int source_kind;                  // chromatic only: 0 weight kink, 1 moving gate
  int visible_by_default_snapshot;  // legacy Diagnose criterion, never a catalog filter
} LUMICE_AnalyzeRandomRadialFeature;

typedef struct LUMICE_AnalyzeRandomRadial_ {
  int rank_zero, has_optical_domain, has_corridor_open;
  double optical_min_rad, optical_max_rad, corridor_min_rad, corridor_max_rad;
  double domain_min_rad, domain_max_rad;
  int lattice_used, optical_samples, kept_samples;
  int adaptive_refined, boundary_complete, chromatic_complete, stop_requested;
  const LUMICE_AnalyzeRandomRadialBin* bins;
  int bin_count;
  // Flat wavelength-major storage: [wavelength_index * bin_count + bin_index].
  const LUMICE_AnalyzeRandomRadialWavelengthBin* wavelength_bins;
  int wavelength_count;
  const LUMICE_AnalyzeRandomRadialFeature* features;
  int feature_count;
} LUMICE_AnalyzeRandomRadial;

// Power/sr per unit incident irradiance: mean(A*T in bin) divided by its exact
// spherical-zone solid angle. mean_area is conditional on kept samples; effective
// transmission is sum(A*T)/sum(A), NaN without area. Zero-width (Dirac) bins have
// NaN radiance. Optical bounds use boundary/focus; unavailable bounds are NaN.
// Corridor bounds are finite-lattice extrema, NOT a continuous completeness claim.
// lattice_used/optical_samples/kept_samples describe the final (possibly refined)
// scan. A stop retains counters but publishes no partial bins/features. boundary_complete
// describes the boundary walk only (rank zero bypasses it); interior Newton is numerical.
// chromatic_complete is zero when edge assessment was not requested, inapplicable or refused.
// All arrays, including nested loci, belong to the result, not the input handles.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeRandomRadialDefaults(LUMICE_AnalyzeRandomRadialOptions* out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeRandomRadialControlled(
    const LUMICE_AnalyzePath* path, const LUMICE_AnalyzePath* const* wavelengths, int wavelength_count,
    const LUMICE_AnalyzeRandomRadialOptions* options, const LUMICE_AnalyzeControl* control, LUMICE_AnalyzeResult** out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetRandomRadial(const LUMICE_AnalyzeResult* result,
                                                          LUMICE_AnalyzeRandomRadial* out);

// Q^2 geometric contours, NOT caustics or legacy Curve/Profile inputs (v5.02).
// All queries below are controlled-only; NULL control means no cancellation.
typedef enum LUMICE_AnalyzeBoundaryKind_ {
  LUMICE_ANALYZE_CORRIDOR_WALL = 0,
  LUMICE_ANALYZE_INTERNAL_TIR = 1,
  LUMICE_ANALYZE_ENTRY_GRAZING = 2,
  LUMICE_ANALYZE_EXIT_GRAZING = 3
} LUMICE_AnalyzeBoundaryKind;
typedef enum LUMICE_AnalyzeBoundaryEnd_ {
  LUMICE_ANALYZE_BOUNDARY_CLOSED = 0,
  LUMICE_ANALYZE_BOUNDARY_DOMAIN = 1,
  LUMICE_ANALYZE_BOUNDARY_OPTICAL = 2,
  LUMICE_ANALYZE_BOUNDARY_CORRIDOR = 3,
  LUMICE_ANALYZE_BOUNDARY_UNRESOLVED = 4,
  LUMICE_ANALYZE_BOUNDARY_BUDGET_END = 5,
  LUMICE_ANALYZE_BOUNDARY_CANCELLED_END = 6,
  LUMICE_ANALYZE_BOUNDARY_DEADLINE_END = 7
} LUMICE_AnalyzeBoundaryEnd;
typedef enum LUMICE_AnalyzeBoundaryStatus_ {
  LUMICE_ANALYZE_BOUNDARY_SAMPLED = 0,
  LUMICE_ANALYZE_BOUNDARY_INVALID = 1,
  LUMICE_ANALYZE_BOUNDARY_BUDGET = 2,
  LUMICE_ANALYZE_BOUNDARY_CANCELLED = 3,
  LUMICE_ANALYZE_BOUNDARY_DEADLINE = 4
} LUMICE_AnalyzeBoundaryStatus;
typedef struct LUMICE_AnalyzeBoundaryOptions_ {
  int grid_n, max_evaluations;
  double max_step, q_tolerance;  // radians
  int max_refinement;
} LUMICE_AnalyzeBoundaryOptions;
typedef struct LUMICE_AnalyzeBoundaryCoverage_ {
  int grid_n, evaluations, corridor_evaluations;
  int unresolved_cells, degenerate_cells, failed_projections;
  int globally_complete;  // always 0: subcell loops/tangencies can escape this sampled search
} LUMICE_AnalyzeBoundaryCoverage;
typedef struct LUMICE_AnalyzeBoundaryNode_ {
  LUMICE_AnalyzeNode geometry;
  double q[2];                       // free_axes order, radians; geometry.arclength = shortest-chart chord sum (rad)
  double residual, corridor_margin;  // wall residual/margin: length; TIR residual: dimensionless
  double positive_q[2];              // unit dq direction toward g>0 (wall) or total reflection (TIR)
  int regular;                       // ONLY both scalar side probes resolved; does NOT certify sky rank or ray recovery
  double side_probe_rad, side_values[2];   // negative/positive probe; field TIR sign, opposite optics disc
  double positive_sky[3], sky_tangent[3];  // unnormalized dF images, not a sky normal or bright side
  double sky_jacobian;                     // signed F dot (F_q1 x F_q2), not curve speed
} LUMICE_AnalyzeBoundaryNode;
typedef struct LUMICE_AnalyzeBoundaryArc_ {
  int piece_index;               // independent result-local index; clipped pieces can share branch
  int kind, step, face, branch;  // literal step, entry=0; wall step/face=-1
  int ends[2];                   // LUMICE_AnalyzeBoundaryEnd
  const LUMICE_AnalyzeBoundaryNode* nodes;
  int node_count;
} LUMICE_AnalyzeBoundaryArc;
typedef struct LUMICE_AnalyzeBoundaryTrace_ {
  int status, piece_count;                // SAMPLED with zero pieces is not a completeness certificate
  int free_axes[2];                       // 0 azimuth, 1 zenith, 2 roll
  LUMICE_AnalyzeBoundaryOptions options;  // effective sampling/refinement budgets, separate from work counters
  LUMICE_AnalyzeBoundaryCoverage coverage;
} LUMICE_AnalyzeBoundaryTrace;
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeBoundaryDefaults(LUMICE_AnalyzeBoundaryOptions* out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeTraceCorridorBoundariesControlled(
    const LUMICE_AnalyzePath* path, const double sun[3], const LUMICE_AnalyzeManifold* manifold,
    const LUMICE_AnalyzeBoundaryOptions* options, const LUMICE_AnalyzeControl* control, LUMICE_AnalyzeResult** out);
// Entry and exit reference contours for paths with >=2 faces, partial reflections allowed.
// No finite-aperture test. Exact parallel slabs report coincident limits at entry.
// Residual is the signed incidence cosine (minus critical cosine at exit). Only
// geometry.param/pose/u/sky/arclength, q and residual are meaningful on these
// one-sided limits. regular is false. No ray, profile or flux is implied.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeTraceGrazingBoundariesControlled(
    const LUMICE_AnalyzePath* path, const double sun[3], const LUMICE_AnalyzeManifold* manifold,
    const LUMICE_AnalyzeBoundaryOptions* options, const LUMICE_AnalyzeControl* control, LUMICE_AnalyzeResult** out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetBoundaryTrace(const LUMICE_AnalyzeResult* result,
                                                           LUMICE_AnalyzeBoundaryTrace* out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetBoundaryArc(const LUMICE_AnalyzeResult* result, int piece_index,
                                                         LUMICE_AnalyzeBoundaryArc* out);

// Where one path's light ends in the sky when it comes from a lamp nearby (v5.08). Crystals
// along a sight line see such a lamp in different directions, so the light fills an area where
// the sun would draw a curve. Lines for crystals right at the eye are the sun's own, with the
// sun in the lamp's direction, and are not repeated here.
typedef enum LUMICE_AnalyzeLampLineKind_ {
  LUMICE_ANALYZE_LAMP_FOLD = 0,           // geometric fold; no brightness is computed
  LUMICE_ANALYZE_LAMP_CORRIDOR_WALL = 1,  // the crystal's faces no longer line up
  LUMICE_ANALYZE_LAMP_INTERNAL_TIR = 2,   // onset of total reflection at `step`
  LUMICE_ANALYZE_LAMP_ENTRY_GRAZING = 3,
  LUMICE_ANALYZE_LAMP_EXIT_GRAZING = 4,
  LUMICE_ANALYZE_LAMP_CORNER = 5  // two ends at once, any spin
} LUMICE_AnalyzeLampLineKind;
typedef struct LUMICE_AnalyzeLampOptions_ {
  int grid_n, max_evaluations;
  double max_step, max_sky_step;  // radians, on the crystal's sphere and in the sky
} LUMICE_AnalyzeLampOptions;
typedef struct LUMICE_AnalyzeLampNode_ {
  double sky[3];    // the direction the light is seen in
  double distance;  // from the eye to the crystal, where the eye to the lamp is 1
  double u[3];      // from the crystal to the lamp, crystal frame
  double pose[9];   // crystal frame to world, row-major
} LUMICE_AnalyzeLampNode;
typedef struct LUMICE_AnalyzeLampLine_ {
  int kind, step, face;  // literal step, entry=0; -1 for folds, walls and corners
  const LUMICE_AnalyzeLampNode* nodes;
  int node_count;
} LUMICE_AnalyzeLampLine;
typedef struct LUMICE_AnalyzeLampOutline_ {
  int status;  // LUMICE_AnalyzeBoundaryStatus. A sampled search: it can miss a small line
  int line_count;
  int collapsed;  // algebraic no-area optics, with a sampled open witness
  int evaluations, unresolved;
  int placement_continua;     // encountered non-isolated distances, omitted from lines
  int globally_complete;      // always 0: finite-grid seeding is not a completeness proof
  double max_distance_ratio;  // 1000: only 0 < distance < this cutoff is returned
  LUMICE_AnalyzeLampOptions options;
} LUMICE_AnalyzeLampOutline;
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeLampDefaults(LUMICE_AnalyzeLampOptions* out);
// `lamp` is the unit vector from the eye to the lamp, not at the zenith or nadir. The manifold
// needs a free azimuth and at most one more free angle, over its whole circle; any other is
// LUMICE_ERR_INVALID_VALUE. Paths need two faces or more. No distance enters: the lines depend on
// the lamp's direction alone. No beam, source radius, range or layer clipping is applied.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeTraceLampOutlineControlled(
    const LUMICE_AnalyzePath* path, const double lamp[3], const LUMICE_AnalyzeManifold* manifold,
    const LUMICE_AnalyzeLampOptions* options, const LUMICE_AnalyzeControl* control, LUMICE_AnalyzeResult** out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetLampOutline(const LUMICE_AnalyzeResult* result,
                                                         LUMICE_AnalyzeLampOutline* out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetLampLine(const LUMICE_AnalyzeResult* result, int line_index,
                                                      LUMICE_AnalyzeLampLine* out);

// Selected TIR piece only, evaluated at stored poses (no retracing or inverse map).
// Source context is retained by value. Supplied path must match shape, literal word AND n;
// no replacement sun/manifold can be supplied. Wall pieces and other result kinds reject.
// Legacy MirrorResult explicitly rejects BoundaryTrace/Profile: retrace each literal mirror.
typedef enum LUMICE_AnalyzeSheetGeometryStatus_ {
  LUMICE_ANALYZE_SHEET_UNAVAILABLE = 0,
  LUMICE_ANALYZE_SHEET_AVAILABLE = 1,
  LUMICE_ANALYZE_SHEET_DEGENERATE = 2
} LUMICE_AnalyzeSheetGeometryStatus;
typedef struct LUMICE_AnalyzeTirProfileNode_ {
  int node_index;  // original piece node index, also on a cancelled prefix
  int context_valid;
  LUMICE_AnalyzeDensityValue rho, log_rho;
  LUMICE_AnalyzeOptics optics;                // A and per-interface factors/T from the existing optical chain
  int geometry_status;                        // independent of density flags, area status and side regularity
  double sky_jacobian, inverse_abs_jacobian;  // inverse is NaN unless full rank, no epsilon cap
} LUMICE_AnalyzeTirProfileNode;
typedef struct LUMICE_AnalyzeTirProfile_ {
  LUMICE_AnalyzeBoundaryArc arc;      // owned copy of the ENTIRE selected piece, even after cancellation
  LUMICE_AnalyzeBoundaryTrace trace;  // source status and coverage, not profile progress
  const LUMICE_AnalyzeTirProfileNode* nodes;
  int node_count, stop_requested;  // completed prefix, one-to-one with original nodes
} LUMICE_AnalyzeTirProfile;
// Uses ProfileDefaults/options for context validation, grazing note and relative rank test.
// Each regular sheet contributes rho*A*T/abs(J) under raw free-coordinate dq (NOT Haar,
// NOT line density, NOT summed BandSum). Zero area, singular J and flagged density are distinct.
// ExpandNode(path, &profile.arc.nodes[i].geometry, ...) recovers an actual ray or an explicit
// refusal. g>0 does not imply Evaluate's area gate admits a ray; never offset/fabricate one.
// Every nested borrow belongs to the profile result, independent of trace/path/density lifetime.
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeTirProfileControlled(const LUMICE_AnalyzePath* path,
                                                               const LUMICE_AnalyzeResult* boundaries, int piece_index,
                                                               const LUMICE_AnalyzeDensity* density,
                                                               const LUMICE_AnalyzeProfileOptions* options,
                                                               const LUMICE_AnalyzeControl* control,
                                                               LUMICE_AnalyzeResult** out);
LUMICE_API LUMICE_ErrorCode LUMICE_AnalyzeGetTirProfile(const LUMICE_AnalyzeResult* result,
                                                        LUMICE_AnalyzeTirProfile* out);

#ifdef __cplusplus
}
#endif
#endif  // LUMICE_ANALYZE_H_
