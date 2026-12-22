#include "core/lamp_path_plan.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "core/backend/wl_pool.hpp"
#include "core/crystal.hpp"
#include "core/crystal_param.hpp"
#include "core/device_filter_desc.hpp"
#include "core/geo3d_closedform.hpp"
#include "core/trace_ops.hpp"
#include "util/illuminant.hpp"

namespace lumice {
namespace {
// Regular prisms only. Unfold the vertical sides in the horizontal section;
// in the entry frame the ray is (a,y) + l*(-1,r). An unfolded endpoint
// projects back to y = (x-a)*r + b. The two projections bracket the entry
// coordinate, with their order fixed by the outward crossing and the parity
// of the unfolding. Basal hits leave this section unchanged.
bool UnfoldLampPath(const std::vector<IdType>& path, const Crystal& crystal, divergent::LampPath& out) {
  constexpr double kApothem = divergent::kLampVertexRadius * kHexVtxCos[0];
  static_assert(static_cast<float>(kApothem) == divergent::kLampApothem);
  static_assert(divergent::kLampHalfWidth == divergent::kLampVertexRadius * kHexVtxSin[1]);
  struct Line {
    double m, b;
  };
  Line lower[divergent::kLampMaxHits] = { { 0, -divergent::kLampHalfWidth } },
       upper[divergent::kLampMaxHits] = { { 0, divergent::kLampHalfWidth } };
  // Height and all in-plane bounds use the engine's unit circumdiameter.
  const int entry = path.front() - 3;
  out.nx = static_cast<float>(kHexFaceCos[entry]);
  out.ny = static_cast<float>(kHexFaceSin[entry]);
  out.basal_exit = path.back() <= 2 ? 1 : 0;
  for (size_t i = 0; i < path.size(); ++i) {
    IdType poly = 0;
    while (poly < 8 && crystal.GetFn(poly) != path[i]) {
      ++poly;
    }
    if (poly == 8) {
      return false;
    }
    out.polygons |= uint32_t(poly + 1) << (4 * i);
    if (i == 0) {
      continue;
    }
    if (path[i] <= 2) {
      if (out.z_sign == 0) {
        out.z_sign = path[i] == 1 ? 1 : -1;
      }
      continue;
    }
    const int face = path[i] - 3;
    auto project = [&](int v) {
      double x = divergent::kLampVertexRadius * kHexVtxCos[v], y = divergent::kLampVertexRadius * kHexVtxSin[v];
      for (size_t j = i - 1; j > 0; --j) {
        if (path[j] <= 2) {
          continue;
        }
        const int f = path[j] - 3;
        const double step = 2 * (kApothem - x * kHexFaceCos[f] - y * kHexFaceSin[f]);
        x += step * kHexFaceCos[f];
        y += step * kHexFaceSin[f];
      }
      return Line{ x * kHexFaceCos[entry] + y * kHexFaceSin[entry] - kApothem,
                   y * kHexFaceCos[entry] - x * kHexFaceSin[entry] };
    };
    auto lo = project((face + 1) % 6), hi = project(face);
    if (out.sides % 2) {
      std::swap(lo, hi);
    }
    // Of the i-1 interior hits so far, exactly out.sides were lateral.
    out.basal_before[out.sides] = static_cast<uint32_t>(i - 1) - out.sides;
    auto& b = out.bounds[out.sides++];
    lower[out.sides] = lo;
    upper[out.sides] = hi;
    b[0] = static_cast<float>(lo.m);
    b[1] = static_cast<float>(lo.b);
    b[2] = static_cast<float>(hi.m);
    b[3] = static_cast<float>(hi.b);
  }
  // Every lower bound must lie below every upper bound. Nearly parallel
  // pairs need not tighten the proposal; the actual trace remains decisive.
  double r_min = -INFINITY, r_max = INFINITY;
  for (unsigned i = 0; i <= out.sides; ++i) {
    for (unsigned j = 0; j <= out.sides; ++j) {
      const double m = lower[i].m - upper[j].m;
      const double b = upper[j].b - lower[i].b;
      if (m > 1e-10) {
        r_max = std::min(r_max, b / m);
      }
      if (m < -1e-10) {
        r_min = std::max(r_min, b / m);
      }
    }
  }
  auto sine = [](double r) { return static_cast<float>(std::sin(std::atan(r))); };
  // Expand rather than trim the dimensionless sine interval. This and
  // the device's length padding only add rejected work, never replace a hit test.
  out.sin_lo = sine(r_min) - divergent::kLampGuard;
  out.sin_hi = sine(r_max) + divergent::kLampGuard;
  return r_min < r_max;
}

}  // namespace

std::vector<uint32_t> LampWavelengthCdf(const std::vector<WlEntry>& pool, uint32_t ticket_count) {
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

WlParam SampleLampIlluminant(const std::vector<uint32_t>& cdf, IlluminantType type, float unit) {
  assert(unit >= 0 && unit < 1 && cdf.size() > 1);
  const auto size = static_cast<uint32_t>(cdf.size() - 1);
  const double position = double(unit) * cdf.back();
  const auto draw = divergent::SelectLampWavelength(cdf.data(), size, static_cast<uint32_t>(position));
  // Keep the residual within the selected interval. Its inverse slope
  // relative to the original uniform band is exactly draw.correction.
  const auto i = draw.index;
  const double fraction = (position - cdf[i]) / (cdf[i + 1] - cdf[i]);
  const float wl = static_cast<float>(380 + 400 * (i + fraction) / size);
  return { wl, GetIlluminantSpd(type, wl) * draw.correction };
}

const char* CheckLampPrism(const CrystalParam& param, const Crystal& crystal, const std::vector<WlEntry>& pool,
                           float& height) {
  const auto* prism = std::get_if<PrismCrystalParam>(&param);
  if (!prism || !IsDeterministic(param) || crystal.PolygonFaceCount() != 8) {
    return "requires deterministic prism with eight faces";
  }
  // A sync group can substitute a different leader's scalar at realization.
  for (int group : prism->sync_group_) {
    if (group != 0) {
      return "synchronized shape";
    }
  }
  for (const auto& d : prism->d_) {
    if (d.Value() != 1.0f) {
      return "non-unit face distance";
    }
  }
  // Keep the Snell radicals away from n=1.
  constexpr float kIndexMin = 1.2f, kIndexMax = 1.4f;
  if (pool.empty() || !std::all_of(pool.begin(), pool.end(), [kIndexMin, kIndexMax](const WlEntry& wl) {
        return wl.n_idx > kIndexMin && wl.n_idx < kIndexMax;
      })) {
    return "index outside (1.2,1.4)";
  }
  height = std::abs(prism->h_.Value());
  if (!std::isfinite(height) || height == 0) {
    return "requires finite nonzero prism height";
  }
  return nullptr;
}

const char* MakeLampPlan(const CrystalParam& param, const Crystal& crystal, const DeviceFilterDesc& filter,
                         const std::vector<WlEntry>& pool, size_t populations, bool injected,
                         divergent::LampPlan& plan) {
  plan.count = 0;
  if (injected || populations != 1) {
    return "requires one generated population";
  }
  if (filter.type != kDeviceFilterTypeRaypath || filter.action != FilterConfig::kFilterIn || filter.canonical_len < 2 ||
      filter.canonical_len > divergent::kLampMaxHits || filter.canonical_bytes[0] < 3) {
    return "requires positive side-entry raypath of 2-7 hits";
  }
  float height;
  if (const auto* reason = CheckLampPrism(param, crystal, pool, height)) {
    return reason;
  }
  // Keep the float unfolded-corridor proposal within its validated aspect ratios.
  // The parallel-face integral uses no corridor bounds.
  if (height < 0.05f || height > 5.0f) {
    return "height outside [0.05,5]";
  }
  const std::vector<IdType> rp(filter.canonical_bytes, filter.canonical_bytes + filter.canonical_len);
  if (*std::min_element(rp.begin(), rp.end()) < 1 || *std::max_element(rp.begin(), rp.end()) > 8 ||
      filter.fn_period != kHexagonalFnPeriod) {
    return "invalid prism labels";
  }
  // Invert the exact descriptor consumed by the emit gate, not a second
  // inference about symmetry from the sampled geometry or orientation.
  const GeometricSymmetry geom{ filter.shape_p_step, filter.shape_d_mirror_mask, filter.shape_b_applicable != 0 };
  auto paths = ExpandRaypathByPeriod(rp, filter.symmetry, filter.sigma_a, filter.d_applicable != 0,
                                     filter.p_applicable ? PRotationSet::Full() : PRotationSet::Identity(),
                                     filter.b_applicable != 0, filter.fn_period, geom);
  std::sort(paths.begin(), paths.end());
  paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
  if (paths.empty() || paths.size() > divergent::kLampMaxPaths) {
    return "invalid orbit size";
  }
  for (size_t i = 0; i < paths.size(); ++i) {
    plan.paths[i] = {};
    if (!UnfoldLampPath(paths[i], crystal, plan.paths[i])) {
      return "unresolved side corridor";
    }
  }
  plan.height = height;
  plan.count = static_cast<uint32_t>(paths.size());
  return nullptr;
}

}  // namespace lumice
