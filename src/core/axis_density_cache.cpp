#include "core/axis_density_cache.hpp"

#include <array>
#include <optional>

#include "config/config_compare.hpp"
#include "core/def.hpp"

namespace lumice {
// Batches revisit the same crystal laws on a worker. Keep a full rotation (a smaller FIFO
// can miss on every visit), keyed by value across scene changes. Return a copy so eviction
// cannot change a live sampler. Only the density is invariant, not the proposal or RNG.
AxisPoseDensity PreparedAxisDensity(const AxisDistribution& axis) {
  struct Entry {
    AxisDistribution axis;
    AxisPoseDensity density;
  };
  static thread_local std::array<std::optional<Entry>, kMaxCrystalNum> entries;
  static thread_local size_t next = 0;
  for (const auto& entry : entries) {
    if (entry && entry->axis == axis) {
      return entry->density;
    }
  }
  const AxisPoseDensity density(axis);
  entries[next] = Entry{ axis, density };
  next = (next + 1) % entries.size();
  return density;
}

}  // namespace lumice
