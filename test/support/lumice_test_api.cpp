// Implementation of the test-only export surface (lumice_test_api.h). Compiled twice, into two
// binaries that never link each other: the `lumice_testapi` shared library (root CMakeLists.txt,
// what pytest dlopens) and `unit_correctness_test` (test/CMakeLists.txt, where the parity test
// against the product API lives). If a THIRD consumer of these symbols ever appears, that is the
// point to split this file into an OBJECT library rather than list it a third time.
#include "lumice_test_api.h"

#include <cmath>
#include <limits>
#include <memory>

#include "core/anchor_buffer.hpp"
#include "core/annotation_overlay.hpp"
#include "core/shared/lamp_path_shared.h"
#include "server/c_api_render_internal.hpp"  // ToAnnotationViewSnapshot (a56: single translation owner)
#include "thread_budget.hpp"

namespace {

// Everything `imaged` points into, owned through the struct's opaque `storage` handle so a single
// Release frees it and the released state (NULL pointer) is expressible.
struct RenderDomainMaskStorage {
  lumice::annotation::Overlay overlay;
};

}  // namespace


LUMICE_ErrorCode LUMICE_TEST_ComputeRenderDomainMask(const LUMICE_AnnotationView* view,
                                                     LUMICE_TEST_RenderDomainMask* out) {
  if (!view || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (!lumice::capi::AnnotationViewEnumsValid(*view)) {
    return LUMICE_ERR_INVALID_VALUE;
  }

  // Same view translation LUMICE_ComputeAnnotationAnchors performs (ToAnnotationViewSnapshot,
  // server/c_api_render_internal.hpp), feeding the core sweep the CLI renderer
  // composites against. No line list, no markers, and no label walk: every other Request field
  // keeps its default (empty lists, zenith_nadir = false), and `labels` is switched off explicitly
  // because its default is on. The drawable sweep is independent of all of them — the parity test
  // in test/unit-correctness/server/ is what holds that claim against a core call made WITH them.
  lumice::annotation::Request req;
  req.view = ToAnnotationViewSnapshot(*view);
  req.labels = false;

  std::unique_ptr<RenderDomainMaskStorage> storage;
  try {
    storage = std::make_unique<RenderDomainMaskStorage>();
    storage->overlay = lumice::annotation::ComputeOverlay(req, lumice::test::kTestThreadBudget);
  } catch (...) {
    return LUMICE_ERR_UNKNOWN;
  }

  const lumice::annotation::Overlay& o = storage->overlay;
  out->width = o.width;
  out->height = o.height;
  out->imaged = o.drawable.empty() ? nullptr : o.drawable.data();
  out->storage = storage.release();
  return LUMICE_OK;
}


void LUMICE_TEST_ReleaseRenderDomainMask(LUMICE_TEST_RenderDomainMask* mask) {
  if (!mask || !mask->storage) {
    return;  // NULL-safe, and idempotent on an already-released or zero-initialized struct
  }
  const std::unique_ptr<RenderDomainMaskStorage> owned(static_cast<RenderDomainMaskStorage*>(mask->storage));
  mask->storage = nullptr;
  // Leave no dangling view of freed memory behind, so a caller that keeps reading the struct after
  // Release sees "nothing here" rather than a use-after-free.
  mask->imaged = nullptr;
  mask->width = 0;
  mask->height = 0;
}


LUMICE_ErrorCode LUMICE_TEST_DisplayXyzToSrgb(const float* xyz, unsigned char* rgb, int pixel_count, float gain) {
  if (!xyz || !rgb) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (pixel_count < 0 || pixel_count > std::numeric_limits<int>::max() / 3 || !std::isfinite(gain) || gain < 0) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return LUMICE_XyzToSrgbUint8(xyz, rgb, pixel_count, gain);
}


LUMICE_ErrorCode LUMICE_TEST_GetAnchorLayout(int* width, int* height) {
  if (!width || !height) {
    return LUMICE_ERR_NULL_ARG;
  }
  *width = lumice::kAnchorWidth;
  *height = lumice::kAnchorHeight;
  return LUMICE_OK;
}


LUMICE_ErrorCode LUMICE_TEST_AnchorL99Sky(const double* plane, int width, int height, float* out) {
  if (!plane || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (width != lumice::kAnchorWidth || height != lumice::kAnchorHeight) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  try {
    *out = lumice::AnchorL99Sky(plane);
    return LUMICE_OK;
  } catch (...) {
    return LUMICE_ERR_UNKNOWN;
  }
}


LUMICE_ErrorCode LUMICE_TEST_Prism35Ranges(float index, float height, unsigned int seed, int count, const float* z,
                                           const float* t, const float* y, float* out) {
  if (!z || !t || !y || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (count < 0 || !std::isfinite(index) || index <= 1 || !std::isfinite(height) || height <= 0) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  // Face 5 endpoints relative to face 3's entry plane: (-2a,1/4), (-a,1/2).
  lumice::prism::Path path{};
  path.nx = 1;
  path.sides = 1;
  path.sin_lo = -lumice::prism::kGuard;
  path.sin_hi = 0.8660254037844386f + lumice::prism::kGuard;
  path.bounds[0][0] = -2 * lumice::prism::kApothem;
  path.bounds[0][1] = 0.25f;
  path.bounds[0][2] = -lumice::prism::kApothem;
  path.bounds[0][3] = 0.5f;
  lm_pcg::PcgStream stream{ seed, 7301, 0 };
  for (int i = 0; i < count; ++i) {
    const auto tr = lumice::prism::TRange(path, index, z[i]);
    const auto yr = lumice::prism::YRange(path, index, z[i], t[i]);
    const auto hr = lumice::prism::HeightRange(path, height, index, z[i], t[i], y[i]);
    float h;
    const float inverse = lumice::divergent::DrawLampHeight(hr, height, stream, h);
    float* row = out + static_cast<size_t>(i) * 8;
    row[0] = tr.lo;
    row[1] = tr.hi;
    row[2] = yr.lo;
    row[3] = yr.hi;
    row[4] = hr.lo;
    row[5] = hr.hi;
    row[6] = h;
    row[7] = inverse;
  }
  return LUMICE_OK;
}
