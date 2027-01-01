#ifndef LUMICE_QUERY_H_
#define LUMICE_QUERY_H_

#include "lumice_base.h"
#include "lumice_editor.h"
#include "lumice_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

// Frozen-scene CPU Monte Carlo observations. All Run calls are synchronous and
// create no worker. Request arrays are borrowed only during the call. No server,
// renderer, camera or analytic workspace participates. Observer O = (0,0,0).
// Owning output slots must be non-NULL and initially NULL; failure leaves them
// unchanged. Destroy accepts NULL, clears the slot and releases ownership.
// Readers copy POD summaries or borrow immutable arrays until that handle's
// Destroy. Immutable results allow concurrent readers; streams have one reader.
// Do not mutate a scene/request or destroy an owner during a call using it.
// Cancel is thread-safe, including while a synchronous Run/Read/Inspect is active.
typedef struct LUMICE_QueryControl_ LUMICE_QueryControl;
typedef struct LUMICE_SelectedLamp_ LUMICE_SelectedLamp;
typedef struct LUMICE_LampQuery_ LUMICE_LampQuery;
typedef struct LUMICE_LampPointStream_ LUMICE_LampPointStream;

#define LUMICE_QUERY_MAX_HITS LUMICE_MAX_CONFIG_RAYPATH_LEN
#define LUMICE_LAMP_SKY_MAX_CELLS 32768
#define LUMICE_LAMP_POINT_MAX_POINTS 4096
#define LUMICE_LAMP_POINT_MAX_SCAN 65536

// One-way cooperative cancellation. NULL control means no external cancellation.
// One control may cancel multiple simultaneous calls. Keep it alive until all
// calls using it return; cancellation does not revoke already completed results.
LUMICE_API LUMICE_ErrorCode LUMICE_QueryControlCreate(LUMICE_QueryControl** out);
LUMICE_API void LUMICE_QueryControlCancel(const LUMICE_QueryControl* control);
LUMICE_API void LUMICE_QueryControlDestroy(LUMICE_QueryControl** slot);

// cone = 0: whole sky; cone = 1: outgoing propagation (MINUS sky), radius in
// radians (0,pi]. Center is normalized by the engine with the discovery predicate.
typedef struct LUMICE_LampRoi_ {
  int cone;
  float outgoing_center[3];
  float radius_rad;
} LUMICE_LampRoi;

typedef enum LUMICE_SelectedLampStatus_ {
  LUMICE_SELECTED_LAMP_COMPLETE = 0,
  LUMICE_SELECTED_LAMP_CANCELLED,
  LUMICE_SELECTED_LAMP_MEMORY_LIMIT,
  LUMICE_SELECTED_LAMP_UNSUPPORTED
} LUMICE_SelectedLampStatus;
typedef enum LUMICE_SelectedLampSampling_ {
  LUMICE_SELECTED_LAMP_AUTO = 0,
  LUMICE_SELECTED_LAMP_ORDINARY
} LUMICE_SelectedLampSampling;

typedef struct LUMICE_SelectedLampRequest_ {
  LUMICE_RayCount capture_id, discovery_generation;
  int crystal_id;
  int representative[LUMICE_QUERY_MAX_HITS];
  size_t representative_count;
  unsigned int physical_symmetry;  // Physical P/B/D bits, 0..7.
  LUMICE_LampRoi roi;
  unsigned int seed;
  size_t replications, roots_per_replication, batch_roots, memory_bytes;
  LUMICE_SelectedLampSampling sampling;
} LUMICE_SelectedLampRequest;

typedef struct LUMICE_SelectedLampSummary_ {
  LUMICE_SelectedLampStatus status;
  int has_estimate;
  LUMICE_RayCount run, capture_id, discovery_generation;
  size_t events, optical_records, geometries, batches, entries;
  size_t retained_bytes, used_bytes;
  double y, exposure, estimate_y;     // Estimate is NaN unless complete with exposure.
  int complete_render_decomposition;  // Always 0: no direct/residual transmission.
  // Observer-distance support of committed captured events, including zero Y.
  // Both NaN if empty. Incomplete runs describe only their retained prefix.
  double min_b_m, max_b_m;
  // Positive-raw-Y inverse empirical CDF at 1%/99%: smallest b reaching the
  // fraction, without interpolation. Both NaN without positive Y. Metres;
  // descriptive sample bounds, not population support or confidence intervals.
  double y_p01_b_m, y_p99_b_m;
} LUMICE_SelectedLampSummary;

// Defaults: 8 x 2048 roots, batches 256, 32 MiB, seed 73, Auto, whole sky.
// Supply crystal_id and a nonempty literal representative before Run.
// Bounds: 1..64 replications, 1..2^20 roots, 1..1024 batch roots, <=256 MiB.
// Unsupported scenes, cancellation and memory exhaustion return OK plus a named
// result status, never a successful empty estimate. Invalid requests return errors.
LUMICE_API LUMICE_ErrorCode LUMICE_SelectedLampDefaults(LUMICE_SelectedLampRequest* out);
LUMICE_API LUMICE_ErrorCode LUMICE_SelectedLampRun(const LUMICE_Scene* scene, const LUMICE_SelectedLampRequest* request,
                                                   const LUMICE_QueryControl* control, LUMICE_SelectedLamp** out);
LUMICE_API LUMICE_ErrorCode LUMICE_SelectedLampGetSummary(const LUMICE_SelectedLamp* result,
                                                          LUMICE_SelectedLampSummary* out);
LUMICE_API void LUMICE_SelectedLampDestroy(LUMICE_SelectedLamp** slot);

typedef enum LUMICE_LampPrecision_ {
  LUMICE_LAMP_PRECISION_UNAVAILABLE = 0,
  LUMICE_LAMP_PRECISION_NO_USEFUL_SAMPLES,
  LUMICE_LAMP_PRECISION_FEW_REPLICATIONS,
  LUMICE_LAMP_PRECISION_ESTIMATED
} LUMICE_LampPrecision;
typedef struct LUMICE_LampRatio_ {
  double value, standard_error;
  size_t replications, useful_replications, complement_useful_replications;
  LUMICE_LampPrecision precision;
} LUMICE_LampRatio;
typedef struct LUMICE_LampMass_ {
  double y;
  size_t events;
  LUMICE_LampRatio contribution;  // Y / emitted exposure.
  LUMICE_LampRatio fraction;      // Y / selected Y; summary masses use ROI Y.
} LUMICE_LampMass;
typedef struct LUMICE_LampSelectionPlane_ {
  double normal[3], offset;  // normal dot world X <= offset, in metres.
} LUMICE_LampSelectionPlane;
typedef struct LUMICE_LampDiscoveryDiagnostics_ {
  int available;
  LUMICE_RayCount capture, generation;
  size_t chain_overflow;
  double takeover_bound_y, other_y;  // Discovery raw Y, never mixed with estimates.
} LUMICE_LampDiscoveryDiagnostics;
typedef struct LUMICE_LampQueryRequest_ {
  LUMICE_LampRoi roi;
  double lower_m, upper_m;  // Half-open [lower,upper); upper may be +infinity.
  const LUMICE_LampSelectionPlane* planes;
  size_t plane_count;  // <=32, intersection with distance range.
  int complement;      // Complement of distance AND planes within ROI.
  const double* distance_edges_m;
  size_t distance_edge_count;           // 1..1024 strictly increasing finite nonnegative edges.
  size_t sky_columns, sky_rows;         // Nonzero, product <=LUMICE_LAMP_SKY_MAX_CELLS (256x128).
  double sky_rotation[9];               // Row-major proper orthonormal world-to-display.
  size_t identity_limit, memory_bytes;  // <=2^20 identities, <=64 MiB reduction budget.
  LUMICE_LampDiscoveryDiagnostics discovery;
} LUMICE_LampQueryRequest;
typedef enum LUMICE_LampQueryStatus_ {
  LUMICE_LAMP_QUERY_COMPLETE = 0,
  LUMICE_LAMP_QUERY_CANCELLED,
  LUMICE_LAMP_QUERY_MEMORY_LIMIT,
  LUMICE_LAMP_QUERY_COVERAGE_UNAVAILABLE,
  LUMICE_LAMP_QUERY_SOURCE_INCOMPLETE
} LUMICE_LampQueryStatus;
typedef struct LUMICE_LampQuerySummary_ {
  LUMICE_LampQueryStatus status;
  int has_estimate;
  LUMICE_RayCount run, capture_id, discovery_generation;
  LUMICE_LampMass roi, selected, complement;
  double exposure;
  size_t attempted_roots, initialized_roots, payload_bytes;
  size_t retained_identities;
  int identities_capped;
  LUMICE_LampDiscoveryDiagnostics discovery;
} LUMICE_LampQuerySummary;
typedef struct LUMICE_LampDistanceBin_ {
  double lower_m, upper_m;
  LUMICE_LampMass mass;
  // NaN for both tails. Finite interior densities use actual bin width.
  double y_per_m, contribution_per_m, standard_error_per_m;
} LUMICE_LampDistanceBin;
typedef struct LUMICE_LampSkyAtlas_ {
  const LUMICE_LampMass* sky;
  const double* sky_per_sr;  // Normalized Y / sr; NULL without whole-sky coverage.
  size_t count, columns, rows;
  double cell_steradians;
} LUMICE_LampSkyAtlas;

// Defaults include static immutable distance edges {1,4,10,15,18}, identity
// rotation, 64x32 sky cells, 16 MiB, whole sky and [0,+infinity).
// A query retains its source independently of the source handle. Reductions
// never retrace optics. A larger ROI than the capture reports unavailable coverage.
// memory_bytes / payload_bytes cover peak internal reduction payload, including
// replication scratch and retained identities, excluding the pinned capture.
// POD view copies add sky_cells*sizeof(LUMICE_LampMass) +
// (distance_edge_count+1)*sizeof(LUMICE_LampDistanceBin) outside that budget.
LUMICE_API LUMICE_ErrorCode LUMICE_LampQueryDefaults(LUMICE_LampQueryRequest* out);
LUMICE_API LUMICE_ErrorCode LUMICE_LampQueryRun(const LUMICE_SelectedLamp* source,
                                                const LUMICE_LampQueryRequest* request,
                                                const LUMICE_QueryControl* control, LUMICE_LampQuery** out);
LUMICE_API LUMICE_ErrorCode LUMICE_LampQueryGetSummary(const LUMICE_LampQuery* result, LUMICE_LampQuerySummary* out);
LUMICE_API LUMICE_ErrorCode LUMICE_LampQueryGetDistanceBins(const LUMICE_LampQuery* result,
                                                            const LUMICE_LampDistanceBin** bins, size_t* count);
// Row-major longitude [-pi,pi), display z [-1,1], equal solid angle; masses are
// unmodified linear quantities, with no tone mapping, smoothing or camera dependence.
LUMICE_API LUMICE_ErrorCode LUMICE_LampQueryGetSkyAtlas(const LUMICE_LampQuery* result, LUMICE_LampSkyAtlas* out);
LUMICE_API void LUMICE_LampQueryDestroy(LUMICE_LampQuery** slot);

typedef struct LUMICE_LampQueryPoint_ {
  LUMICE_RayCount run;
  size_t event;
  double position[3], sky[3], b, y;  // X=b*sky in world metres; original linear Y.
} LUMICE_LampQueryPoint;
typedef enum LUMICE_LampPointStatus_ {
  LUMICE_LAMP_POINT_MORE = 0,
  LUMICE_LAMP_POINT_COMPLETE,
  LUMICE_LAMP_POINT_CANCELLED,
  LUMICE_LAMP_POINT_UNAVAILABLE,
  LUMICE_LAMP_POINT_STALE_VIEW
} LUMICE_LampPointStatus;
typedef struct LUMICE_LampPointPage_ {
  LUMICE_LampPointStatus status;
  size_t count, scanned;
} LUMICE_LampPointPage;

// Single-reader stream pins the complete query/source; identity_limit does not
// limit the stream. Each Read names the exact original query (another result,
// even from an identical request, returns STALE_VIEW without advancing).
// Caller owns points; only [0,page.count) is valid, and cancellation yields zero
// valid points. A MORE page may contain zero points when scan_limit is reached.
LUMICE_API LUMICE_ErrorCode LUMICE_LampPointStreamOpen(const LUMICE_LampQuery* query, LUMICE_LampPointStream** out);
LUMICE_API LUMICE_ErrorCode LUMICE_LampPointStreamRead(LUMICE_LampPointStream* stream, const LUMICE_LampQuery* view,
                                                       LUMICE_LampQueryPoint* points, size_t capacity,
                                                       size_t scan_limit, const LUMICE_QueryControl* control,
                                                       LUMICE_LampPointPage* out);
LUMICE_API void LUMICE_LampPointStreamCancel(const LUMICE_LampPointStream* stream);
LUMICE_API void LUMICE_LampPointStreamDestroy(LUMICE_LampPointStream** slot);

typedef enum LUMICE_SelectedLampReplayStatus_ {
  LUMICE_LAMP_REPLAY_READY = 0,
  LUMICE_LAMP_REPLAY_STALE_IDENTITY,
  LUMICE_LAMP_REPLAY_SCOPE_MISMATCH,
  LUMICE_LAMP_REPLAY_UNAVAILABLE,
  LUMICE_LAMP_REPLAY_CANCELLED,
  LUMICE_LAMP_REPLAY_INCONSISTENT
} LUMICE_SelectedLampReplayStatus;
typedef struct LUMICE_SelectedLampReplay_ {
  LUMICE_SelectedLampReplayStatus status;
  int valid;
  size_t count;
  double points[LUMICE_QUERY_MAX_HITS][3];
  double outgoing[3], crystal_position[3], source[3];
  double optical_weight, wavelength;
  int literal[LUMICE_QUERY_MAX_HITS];
  // Saved event geometry: normalized body units, row-major body-to-world pose.
  // Valid only for READY; no RNG draws or shape resampling.
  LUMICE_CrystalMesh mesh;
  double pose[9], body_points[LUMICE_QUERY_MAX_HITS][3];
  double body_incoming[LUMICE_QUERY_MAX_HITS][3], body_outgoing[LUMICE_QUERY_MAX_HITS][3];
} LUMICE_SelectedLampReplay;

// Recovers the saved event, never resamples. run/event is process-local identity.
// Crystal body coordinates have no metric size. The caller supplies a positive
// finite drawing_scale (world units per normalized body unit): points are
// X + drawing_scale * pose * body_crossing. This illustrative polyline is NOT a
// finite-size source-to-observer optical path. outgoing is world propagation;
// source is the actual sampled lamp point. Failure status publishes no geometry.
LUMICE_API LUMICE_ErrorCode LUMICE_SelectedLampInspectEvent(const LUMICE_SelectedLamp* source, LUMICE_RayCount run,
                                                            size_t event, double drawing_scale,
                                                            const LUMICE_QueryControl* control,
                                                            LUMICE_SelectedLampReplay* out);

#ifdef __cplusplus
}
#endif
#endif  // LUMICE_QUERY_H_
