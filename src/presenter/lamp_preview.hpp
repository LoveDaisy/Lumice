#pragma once

#include <limits>
#include <memory>
#include <vector>

#include "include/lumice_query.h"
#include "presenter/sky_raster_layer.hpp"

namespace lumice::presenter {

// Spatial ownership/identity is separate from the nominal analytic Inspector input.
struct FrozenLampScene {
  std::shared_ptr<const LUMICE_Scene> scene;
  LUMICE_RayCount capture_id = 0, discovery_generation = 0;
  int crystal_id = 0;
  unsigned physical_symmetry = 0;
  LUMICE_LampRoi roi{};
  bool operator==(const FrozenLampScene& other) const;
};

// Owning values: workers never borrow controls from a live distance-profile widget.
struct LampQuerySlice {
  double lower_m = 0, upper_m = std::numeric_limits<double>::infinity();
  bool complement = false;
  std::vector<double> distance_edges_m{ 1, 4, 10, 15, 18 };
  bool operator==(const LampQuerySlice& other) const;
};

struct SelectedLampCapture {
  static constexpr std::size_t kMemoryBytes = 32 * 1024 * 1024;
  std::shared_ptr<LUMICE_SelectedLamp> owner;
  LUMICE_SelectedLampSummary summary{};
  LUMICE_ErrorCode error = LUMICE_OK;
};
struct LampPreview {
  static constexpr std::size_t kMemoryBytes = 16 * 1024 * 1024;
  std::shared_ptr<LUMICE_LampQuery> owner;
  LUMICE_LampQuerySummary summary{};
  const LUMICE_LampDistanceBin* bins = nullptr;
  std::size_t bin_count = 0;
  LUMICE_LampSkyAtlas atlas{};
  LUMICE_ErrorCode error = LUMICE_OK;
  SkyRasterLayer Layer() const;
};
SelectedLampCapture CaptureSelectedLamp(const FrozenLampScene& frozen, const std::vector<int>& faces,
                                        const LUMICE_QueryControl* control);
LampPreview ReduceSelectedLamp(const SelectedLampCapture& capture, const LUMICE_LampRoi& roi,
                               const LampQuerySlice& slice, const LUMICE_QueryControl* control);

}  // namespace lumice::presenter
