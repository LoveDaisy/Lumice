#ifndef LUMICE_SPECTRAL_SAMPLING_HPP_
#define LUMICE_SPECTRAL_SAMPLING_HPP_

#include <cassert>
#include <cmath>
#include <cstdint>
#include <vector>

#include "core/shared/spectral_sampling_shared.h"

namespace lumice {
namespace spectral {

// Entries provide spd_weight and cmf_x/y/z. Optics and source geometry are
// deliberately absent from this contract. Callers own pool construction,
// eligibility, caching, RNG resolution and draws (at least 16 tickets/entry).
template <typename Entries>
std::vector<uint32_t> WavelengthCdf(const Entries& pool, uint32_t ticket_count) {
  // Importance is the length of the spectral XYZ vector. Reserve 1/16
  // uniform mass so even a zero CMF has support after rounding.
  assert(!pool.empty() && pool.size() <= ticket_count / 16);
  std::vector<double> sum(pool.size() + 1);
  for (size_t i = 0; i < pool.size(); ++i) {
    const auto& e = pool[i];
    sum[i + 1] = sum[i] + std::abs(double(e.spd_weight)) * std::hypot(double(e.cmf_x), e.cmf_y, e.cmf_z);
  }
  std::vector<uint32_t> cdf(pool.size() + 1);
  for (size_t i = 1; i < pool.size(); ++i) {
    const double u = double(i) / pool.size();
    const double q = sum.back() > 0 ? (u + 15 * (sum[i] / sum.back())) / 16 : u;
    cdf[i] = static_cast<uint32_t>(std::round(q * ticket_count));
  }
  cdf.back() = ticket_count;
  return cdf;
}

struct ContinuousWavelength {
  float wavelength;
  float correction;
};

// Invert at a coordinate in [0,1). Midpoints guide the proposal; retain the
// continuous residual. The caller evaluates its spectrum at this wavelength
// and multiplies by correction, independently of pool optics or execution.
inline ContinuousWavelength SampleContinuousWavelength(const std::vector<uint32_t>& cdf, float unit) {
  assert(unit >= 0 && unit < 1 && cdf.size() > 1);
  const auto size = static_cast<uint32_t>(cdf.size() - 1);
  const double position = double(unit) * cdf.back();
  const auto draw = SelectWavelength(cdf.data(), size, static_cast<uint32_t>(position));
  // Keep the residual within the selected interval. Its inverse slope
  // relative to the original uniform band is exactly draw.correction.
  const auto i = draw.index;
  const double fraction = (position - cdf[i]) / (cdf[i + 1] - cdf[i]);
  const float wl = static_cast<float>(380 + 400 * (i + fraction) / size);
  return { wl, draw.correction };
}

}  // namespace spectral
}  // namespace lumice
#endif  // LUMICE_SPECTRAL_SAMPLING_HPP_
