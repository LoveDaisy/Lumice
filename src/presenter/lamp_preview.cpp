#include "presenter/lamp_preview.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

#include "presenter/lamp_spatial_density.hpp"

namespace lumice::presenter {
bool FrozenLampScene::operator==(const FrozenLampScene& other) const {
  return scene == other.scene && capture_id == other.capture_id && discovery_generation == other.discovery_generation &&
         crystal_id == other.crystal_id && physical_symmetry == other.physical_symmetry && roi.cone == other.roi.cone &&
         roi.radius_rad == other.roi.radius_rad &&
         std::equal(std::begin(roi.outgoing_center), std::end(roi.outgoing_center), other.roi.outgoing_center);
}
bool LampQuerySlice::operator==(const LampQuerySlice& other) const {
  return SameLampPlanes(planes, other.planes) &&
         std::tie(lower_m, upper_m, complement, distance_edges_m, distance_scale) ==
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
namespace {
// Invert belongs to the distance interval. The C API complements its entire
// intersection, so reduce the disjoint distance tails within the box.
// Covariance is not exposed by the API; derived uncertainties stay unavailable.
LUMICE_LampMass CombineMass(const LUMICE_LampMass& a, const LUMICE_LampMass& b, double exposure, double denominator,
                            bool add = false) {
  LUMICE_LampMass out{};
  out.y = add ? a.y + b.y : std::max(0.0, a.y - b.y);
  out.events = add ? a.events + b.events : a.events >= b.events ? a.events - b.events : 0;
  const double unavailable = std::numeric_limits<double>::quiet_NaN();
  out.contribution = { exposure > 0 ? out.y / exposure : unavailable,
                       unavailable,
                       a.contribution.replications,
                       0,
                       0,
                       LUMICE_LAMP_PRECISION_UNAVAILABLE };
  out.fraction = { denominator > 0 ? out.y / denominator : unavailable,
                   unavailable,
                   a.fraction.replications,
                   0,
                   0,
                   LUMICE_LAMP_PRECISION_UNAVAILABLE };
  return out;
}
LampPreview ReduceSpatialDistanceComplement(const SelectedLampCapture& capture, LampQuerySlice slice,
                                            const LUMICE_QueryControl* control) {
  slice.complement = false;
  const double lower = slice.lower_m, upper = slice.upper_m;
  if (lower == 0 && std::isfinite(upper)) {
    slice.lower_m = upper;
    slice.upper_m = std::numeric_limits<double>::infinity();
    return ReduceSelectedLamp(capture, slice, control);
  }
  if (lower > 0 && std::isinf(upper)) {
    slice.lower_m = 0;
    slice.upper_m = lower;
    return ReduceSelectedLamp(capture, slice, control);
  }
  // Sum disjoint positive tails to preserve faint contributions. Only the full
  // [0,infinity) inversion uses identical-query subtraction to produce exact zero.
  const bool add = lower > 0 && std::isfinite(upper);
  if (add) {
    slice.lower_m = 0;
    slice.upper_m = lower;
  }
  auto first = ReduceSelectedLamp(capture, slice, control);
  if (first.error != LUMICE_OK || first.summary.status != LUMICE_LAMP_QUERY_COMPLETE || !first.summary.has_estimate) {
    return first;
  }
  slice.lower_m = add ? upper : 0;
  slice.upper_m = std::numeric_limits<double>::infinity();
  auto second = ReduceSelectedLamp(capture, slice, control);
  if (second.error != LUMICE_OK || second.summary.status != LUMICE_LAMP_QUERY_COMPLETE ||
      !second.summary.has_estimate) {
    return second;
  }
  LampPreview out;
  out.owner = second.owner;
  out.summary = second.summary;
  out.spatial_distance_complement = true;
  out.summary.selected =
      CombineMass(second.summary.selected, first.summary.selected, second.summary.exposure, second.summary.roi.y, add);
  out.summary.complement =
      CombineMass(second.summary.roi, out.summary.selected, second.summary.exposure, second.summary.roi.y);
  out.summary.retained_identities = 0;
  out.summary.identities_capped = 1;
  auto storage = std::make_shared<LampPreviewStorage>();
  for (std::size_t i = 0; i < second.bin_count; ++i) {
    auto bin = second.bins[i];
    bin.mass = CombineMass(bin.mass, first.bins[i].mass, second.summary.exposure, out.summary.selected.y, add);
    const double width = bin.upper_m - bin.lower_m;
    bin.y_per_m = std::isfinite(bin.y_per_m) ? bin.mass.y / width : bin.y_per_m;
    bin.contribution_per_m =
        std::isfinite(bin.contribution_per_m) ? bin.mass.contribution.value / width : bin.contribution_per_m;
    bin.standard_error_per_m = std::numeric_limits<double>::quiet_NaN();
    storage->bins.push_back(bin);
  }
  out.atlas = second.atlas;
  out.atlas.sky = nullptr;
  for (std::size_t i = 0; i < second.atlas.count; ++i) {
    storage->sky_per_sr.push_back(add ? second.atlas.sky_per_sr[i] + first.atlas.sky_per_sr[i] :
                                        std::max(0.0, second.atlas.sky_per_sr[i] - first.atlas.sky_per_sr[i]));
  }
  out.atlas.sky_per_sr = storage->sky_per_sr.data();
  out.bins = storage->bins.data();
  out.bin_count = storage->bins.size();
  out.storage = std::move(storage);
  return out;
}
}  // namespace
LampPreview ReduceSelectedLamp(const SelectedLampCapture& capture, const LampQuerySlice& slice,
                               const LUMICE_QueryControl* control) {
  if (slice.complement && !slice.planes.empty()) {
    return ReduceSpatialDistanceComplement(capture, slice, control);
  }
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
  request.planes = slice.planes.data();
  request.plane_count = slice.planes.size();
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
