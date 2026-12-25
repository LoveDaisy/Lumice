#ifndef LUMICE_TEST_API_H_
#define LUMICE_TEST_API_H_

// The TEST-ONLY export surface of liblumice_testapi: the engine's C API plus a handful of LUMICE_TEST_*
// hooks the pytest (ctypes) harness needs and the product ABI must never carry. Everything a test
// can do through the product C API it still does through the product C API — the hooks here
// exist only for what has no product-facing reason to be exported at all.
//
// liblumice_testapi is a SUPERSET STAND-IN for liblumice, not a companion library: it is built
// from the same lumice_obj objects (so every LUMICE_* call behaves identically) and additionally
// exports the symbols declared below. A test process loads this ONE library and never liblumice
// beside it — two copies would be two engines with two sets of statics. Only the shared flavor
// builds it (root CMakeLists.txt, target `lumice_testapi`); the file names are
// liblumice_testapi.dylib / liblumice_testapi.so / lumice_testapi.dll.
//
// The header lives under test/ on purpose, and scripts/check_policies.py's no-test-symbol-in-src
// rule keeps the LUMICE_TEST_ prefix out of src/, so a hook cannot migrate into the product
// surface by accident.

#include "lumice_base.h"
#include "lumice_render.h"

#ifdef __cplusplus
extern "C" {
#endif

// Same export mechanism as the product headers: the library's export list is generated from them and
// this header together (root CMakeLists.txt, lumice_apply_export_list), and the marker below only
// makes a declaration eligible for it — default visibility on GCC/Clang, where the target compiles
// with -fvisibility=hidden. No dllimport branch: nothing links against this library, it is only
// ever loaded by ctypes, so on Windows the marker is empty and the .def file does the exporting.
#if defined(_WIN32)
#define LUMICE_TEST_API
#else
#define LUMICE_TEST_API __attribute__((visibility("default")))
#endif

// The render-domain mask of one view: row-major width*height, indexed py * width + px, 1 where the
// lens images a piece of sky the view is allowed to draw — imaged, inside `visible`, and inside
// the front hemisphere when `front` is set. Byte-identical to lumice::annotation::Overlay::drawable
// for the same view — the mask the CLI renderer composites against — since both come from one
// lumice::annotation::ComputeOverlay sweep and the same mask_detail::PixelToWorld + VisibleByRange
// + FrontVisible predicate the renderer bakes with. The product API exports no mask at all (see the
// v4.28 note at LUMICE_API_VERSION); this hook is the only door onto it from outside the process. `imaged` is NULL only
// for a degenerate view (width or height <= 0).
typedef struct LUMICE_TEST_RenderDomainMask_ {
  int width;
  int height;
  const unsigned char* imaged;
  // Opaque handle to the storage `imaged` points into. Do not read, write, copy or free it; pass
  // this struct to LUMICE_TEST_ReleaseRenderDomainMask exactly once instead — the same
  // acquire/release discipline LUMICE_Scene / LUMICE_ResultFrame / LUMICE_AnnotationAnchors use.
  // Copying the struct copies the handle, so only ONE copy may be released.
  void* storage;
} LUMICE_TEST_RenderDomainMask;

// Compute ONLY the render-domain mask of one view — no curve masks, no label anchors, no markers.
// Exists so a test fixture that needs the mask can have it without the product ABI exporting one
// for a test's sake. Pure, deterministic and thread-safe like LUMICE_ComputeAnnotationAnchors. `*out` is fully
// overwritten on success and left untouched on failure. A degenerate view (width or height <= 0) is not an error: it
// yields width = height = 0 and imaged = NULL, and still must be Released.
//
// Returns LUMICE_ERR_NULL_ARG if `view` or `out` is NULL; LUMICE_ERR_INVALID_VALUE for an unknown
// lens_type / visible; LUMICE_ERR_UNKNOWN on allocation failure.
LUMICE_TEST_API LUMICE_ErrorCode LUMICE_TEST_ComputeRenderDomainMask(const LUMICE_AnnotationView* view,
                                                                     LUMICE_TEST_RenderDomainMask* out);

// Release the storage a successful LUMICE_TEST_ComputeRenderDomainMask allocated, and NULL out the
// pointer so a double release is a no-op rather than a double free. NULL-safe, and safe on a
// zero-initialized or already-released struct.
LUMICE_TEST_API void LUMICE_TEST_ReleaseRenderDomainMask(LUMICE_TEST_RenderDomainMask* mask);

// Offline natural-color display: interleaved float32 XYZ -> interleaved RGB bytes. This forwards
// to the product conversion (gamut mapping, sRGB transfer, truncation); gain is applied in float32
// before conversion. Matches PostSnapshot for natural-color screen output with no background,
// annotations or visibility clipping. Inputs must be finite; buffers must hold 3*pixel_count values
// and must not overlap. Count outside [0,INT_MAX/3] or nonfinite/negative gain returns INVALID_VALUE; NULL
// buffers return NULL_ARG, including for count=0. No output is written on validation failure.
LUMICE_TEST_API LUMICE_ErrorCode LUMICE_TEST_DisplayXyzToSrgb(const float* xyz, unsigned char* rgb, int pixel_count,
                                                              float gain);

// Query the product full-sky Y-plane dimensions, so offline tools do not duplicate its constants.
LUMICE_TEST_API LUMICE_ErrorCode LUMICE_TEST_GetAnchorLayout(int* width, int* height);

// Evaluate the product AnchorL99Sky on a row-major float64 accumulated Y plane, with no exposure
// or emission normalization. The dimensions must match GetAnchorLayout exactly. Finite,
// nonnegative input is required. NULL arguments return NULL_ARG, wrong dimensions INVALID_VALUE,
// allocation failure UNKNOWN. *out is unchanged on failure.
LUMICE_TEST_API LUMICE_ErrorCode LUMICE_TEST_AnchorL99Sky(const double* plane, int width, int height, float* out);

// Host-float observations of the shared prism proposal for the regular unit-circumdiameter 3->5
// literal (entry normal +x, no basal reflections). This fixture supplies the unfolded endpoint
// coefficients; it does NOT exercise the product plan builder. index>1 and height>0 must be finite;
// count>=0. z,t,y hold count finite values with z*z+t*t<index*index; callers check physical support in double
// independently. out holds count rows of [t_lo,t_hi,y_lo,y_hi,h_lo,h_hi,draw_h,inverse_height_pdf].
// h is positive along axial travel. The draw uses DrawLampHeight with stream (seed,7301,0).
// NULL arguments return NULL_ARG; invalid scalar parameters return INVALID_VALUE. Buffers must
// not overlap. Proposal intervals may be empty; no physical hit is implied by their presence.
LUMICE_TEST_API LUMICE_ErrorCode LUMICE_TEST_Prism35Ranges(float index, float height, unsigned int seed, int count,
                                                           const float* z, const float* t, const float* y, float* out);

#ifdef __cplusplus
}
#endif

#endif  // LUMICE_TEST_API_H_
