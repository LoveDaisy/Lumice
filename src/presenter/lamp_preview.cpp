#include "presenter/lamp_preview.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace lumice::presenter {
bool FrozenLampScene::operator==(const FrozenLampScene& other) const {
  return scene == other.scene && capture_id == other.capture_id && discovery_generation == other.discovery_generation &&
         crystal_id == other.crystal_id && physical_symmetry == other.physical_symmetry && roi.cone == other.roi.cone &&
         roi.radius_rad == other.roi.radius_rad &&
         std::equal(std::begin(roi.outgoing_center), std::end(roi.outgoing_center), other.roi.outgoing_center);
}
bool LampQuerySlice::operator==(const LampQuerySlice& other) const {
  return std::tie(lower_m, upper_m, complement, distance_edges_m, distance_scale) ==
         std::tie(other.lower_m, other.upper_m, other.complement, other.distance_edges_m, other.distance_scale);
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
std::vector<double> AdaptiveLampDistanceEdges(const LUMICE_SelectedLampSummary& summary, LampDistanceScale scale) {
  const bool log = scale == LampDistanceScale::kLog;
  double lower = summary.min_b_m, upper = summary.max_b_m;
  if (!std::isfinite(lower) || !std::isfinite(upper) || upper <= 0 || lower < 0 || lower > upper) {
    lower = log ? 0.001 : 0;
    upper = 1;
  } else {
    // Pad the captured extent so endpoint events remain in finite interior bins.
    lower = log ? (lower > 0 ? lower * 0.95 : upper * 1e-6) : lower * 0.95;
    upper *= 1.05;
  }
  constexpr std::size_t kInteriorBins = 64;
  std::vector<double> edges;
  edges.reserve(kInteriorBins + 1);
  for (std::size_t i = 0; i <= kInteriorBins; ++i) {
    const double t = static_cast<double>(i) / kInteriorBins;
    edges.push_back(log ? std::exp(std::log(lower) * (1 - t) + std::log(upper) * t) : lower * (1 - t) + upper * t);
  }
  return edges;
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
  // Inspector sampling covers the complete path, independently of discovery ROI.
  request.roi = {};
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
LampPreview ReduceSelectedLamp(const SelectedLampCapture& capture, const LampQuerySlice& slice,
                               const LUMICE_QueryControl* control) {
  LampPreview result;
  LUMICE_LampQueryRequest request{};
  result.error = LUMICE_LampQueryDefaults(&request);
  if (result.error != LUMICE_OK) {
    return result;
  }
  request.roi = {};
  request.lower_m = slice.lower_m;
  request.upper_m = slice.upper_m;
  request.complement = slice.complement;
  const auto adaptive_edges = slice.distance_edges_m.empty() ?
                                  AdaptiveLampDistanceEdges(capture.summary, slice.distance_scale) :
                                  std::vector<double>{};
  const auto& edges = slice.distance_edges_m.empty() ? adaptive_edges : slice.distance_edges_m;
  request.distance_edges_m = edges.data();
  request.distance_edge_count = edges.size();
  // Reserve adapter space for the public POD views in addition to the engine payload.
  constexpr std::size_t kViewBytes =
      1025 * sizeof(LUMICE_LampDistanceBin) + 256 * 128 * sizeof(LUMICE_LampMass) + sizeof(LampPreview);
  constexpr std::size_t kMiB = 1024 * 1024;
  constexpr std::size_t kViewReserve = (kViewBytes / kMiB + 1) * kMiB;
  static_assert(kViewReserve + LampPreview::kReferenceBytes < LampPreview::kMemoryBytes);
  request.sky_columns = 256;
  request.sky_rows = 128;
  request.memory_bytes = LampPreview::kMemoryBytes - kViewReserve - LampPreview::kReferenceBytes;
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
