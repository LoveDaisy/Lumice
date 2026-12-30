#include "presenter/lamp_preview.hpp"

#include <algorithm>
#include <tuple>

namespace lumice::presenter {
bool FrozenLampScene::operator==(const FrozenLampScene& other) const {
  return scene == other.scene && capture_id == other.capture_id && discovery_generation == other.discovery_generation &&
         crystal_id == other.crystal_id && physical_symmetry == other.physical_symmetry && roi.cone == other.roi.cone &&
         roi.radius_rad == other.roi.radius_rad &&
         std::equal(std::begin(roi.outgoing_center), std::end(roi.outgoing_center), other.roi.outgoing_center);
}
bool LampQuerySlice::operator==(const LampQuerySlice& other) const {
  return std::tie(lower_m, upper_m, complement, distance_edges_m) ==
         std::tie(other.lower_m, other.upper_m, other.complement, other.distance_edges_m);
}
SkyRasterLayer LampPreview::Layer() const {
  SkyRasterLayer layer;
  layer.layout = SkyRasterLayout::kEqualSolidAngleAtlas;
  layer.pixels = atlas.sky_per_sr;
  layer.pixel_count = atlas.count;
  layer.width = static_cast<int>(atlas.columns);
  layer.height = static_cast<int>(atlas.rows);
  layer.identity = owner.get();
  layer.revision = summary.run;
  layer.valid = owner && error == LUMICE_OK && summary.status == LUMICE_LAMP_QUERY_COMPLETE && summary.has_estimate;
  return layer;
}
SelectedLampCapture CaptureSelectedLamp(const FrozenLampScene& frozen, const std::vector<int>& faces,
                                        const LUMICE_QueryControl* control) {
  SelectedLampCapture result;
  LUMICE_SelectedLampRequest request{};
  result.error = LUMICE_SelectedLampDefaults(&request);
  if (result.error != LUMICE_OK) {
    return result;
  }
  if (faces.empty() || faces.size() > LUMICE_QUERY_MAX_HITS) {
    result.error = LUMICE_ERR_INVALID_VALUE;
    return result;
  }
  request.capture_id = frozen.capture_id;
  request.discovery_generation = frozen.discovery_generation;
  request.crystal_id = frozen.crystal_id;
  request.physical_symmetry = frozen.physical_symmetry;
  request.roi = frozen.roi;
  request.memory_bytes = SelectedLampCapture::kMemoryBytes;
  request.representative_count = faces.size();
  std::copy(faces.begin(), faces.end(), request.representative);
  LUMICE_SelectedLamp* raw = nullptr;
  result.error = LUMICE_SelectedLampRun(frozen.scene.get(), &request, control, &raw);
  result.owner = { raw, [](LUMICE_SelectedLamp* p) { LUMICE_SelectedLampDestroy(&p); } };
  if (result.error == LUMICE_OK) {
    result.error = LUMICE_SelectedLampGetSummary(raw, &result.summary);
  }
  return result;
}
LampPreview ReduceSelectedLamp(const SelectedLampCapture& capture, const LUMICE_LampRoi& roi,
                               const LampQuerySlice& slice, const LUMICE_QueryControl* control) {
  LampPreview result;
  LUMICE_LampQueryRequest request{};
  result.error = LUMICE_LampQueryDefaults(&request);
  if (result.error != LUMICE_OK) {
    return result;
  }
  request.roi = roi;
  request.lower_m = slice.lower_m;
  request.upper_m = slice.upper_m;
  request.complement = slice.complement;
  request.distance_edges_m = slice.distance_edges_m.data();
  request.distance_edge_count = slice.distance_edges_m.size();
  // Reserve adapter space for the public POD views in addition to the engine payload.
  constexpr std::size_t kViewReserve = 1024 * 1024;
  static_assert(1025 * sizeof(LUMICE_LampDistanceBin) + 64 * 32 * sizeof(LUMICE_LampMass) + sizeof(LampPreview) <
                kViewReserve);
  request.sky_columns = 64;
  request.sky_rows = 32;
  request.memory_bytes = LampPreview::kMemoryBytes - kViewReserve;
  LUMICE_LampQuery* raw = nullptr;
  result.error = LUMICE_LampQueryRun(capture.owner.get(), &request, control, &raw);
  result.owner = { raw, [](LUMICE_LampQuery* p) { LUMICE_LampQueryDestroy(&p); } };
  if (result.error == LUMICE_OK) {
    result.error = LUMICE_LampQueryGetSummary(raw, &result.summary);
  }
  if (result.error == LUMICE_OK) {
    result.error = LUMICE_LampQueryGetDistanceBins(raw, &result.bins, &result.bin_count);
  }
  if (result.error == LUMICE_OK) {
    result.error = LUMICE_LampQueryGetSkyAtlas(raw, &result.atlas);
  }
  return result;
}
}  // namespace lumice::presenter
