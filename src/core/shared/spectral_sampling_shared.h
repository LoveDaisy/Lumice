#ifndef LUMICE_SPECTRAL_SAMPLING_SHARED_H_
#define LUMICE_SPECTRAL_SAMPLING_SHARED_H_

#if !defined(__METAL_VERSION__)
#include <cstdint>
#endif
#include "lm_shims.h"

namespace lumice {
namespace spectral {

struct WavelengthDraw {
  uint32_t index;
  float correction;
};

// Correct from the realized integer mass to the original uniform pool.
LM_FN WavelengthDraw SelectWavelength(LM_CONSTANT_REF const uint32_t* cdf, uint32_t size, uint32_t ticket) {
  uint32_t first = 0, last = size;
  while (last - first > 1u) {
    const uint32_t mid = (first + last) / 2;
    if (cdf[mid] <= ticket) {
      first = mid;
    } else {
      last = mid;
    }
  }
  const uint32_t width = cdf[first + 1] - cdf[first];
  return { first, float(cdf[size]) / (float(size) * width) };
}

}  // namespace spectral
}  // namespace lumice
#endif  // LUMICE_SPECTRAL_SAMPLING_SHARED_H_
