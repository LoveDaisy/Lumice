#include "core/backend/divergent_params.hpp"

#include "config/light_config.hpp"
#include "core/axis_density_cache.hpp"
#include "core/math.hpp"

namespace lumice {

divergent::DeviceParams MakeDeviceDivergentParams(const LampParam& lamp, const AxisDistribution& axis,
                                                  lm_pcg::GenRootKernelParams proposal) {
  auto convert = [](const Distribution& d) -> divergent::DensityAxis {
    const double center = static_cast<double>(d.center) * math::kDegreeToRadD;
    const double spread = static_cast<double>(d.spread) * math::kDegreeToRadD;
    const float center_hi = static_cast<float>(center);
    const float spread_hi = static_cast<float>(spread);
    return { static_cast<uint32_t>(d.type), center_hi, spread_hi, static_cast<float>(center - center_hi),
             static_cast<float>(spread - spread_hi) };
  };
  const auto density = PreparedAxisDensity(axis);
  return { 0u,
           MakeDivergentLamp(lamp),
           MakeDivergentBeam(lamp),
           MakeDivergentMedium(lamp),
           DivergentOrientationSupport(axis),
           { convert(axis.azimuth_dist), convert(axis.latitude_dist), convert(axis.roll_dist),
             static_cast<float>(density.LatitudeNormalizer()) },
           proposal };
}

}  // namespace lumice
