#include "core/lamp_query.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace lumice {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr size_t kMaxCells = 16384;
constexpr size_t kMaxEdges = 1024;
constexpr size_t kMaxIdentities = 1 << 20;
constexpr size_t kMaxBytes = 64 * 1024 * 1024;

bool SameCone(const SelectedLampRoi& a, const SelectedLampRoi& b) {
  return a.cone == b.cone && (!a.cone || (a.outgoing_center == b.outgoing_center && a.radius_rad == b.radius_rad));
}
// Exact nested float thresholds are a coverage proof without assuming unit
// length for a sampled direction. Displaced caps are conservatively unavailable.
bool Covered(const SelectedLampRoi& sampled, const SelectedLampRoi& query) {
  return !sampled.cone || SameCone(sampled, query) ||
         (query.cone && sampled.outgoing_center == query.outgoing_center && query.radius_rad <= sampled.radius_rad);
}
SelectedLampRoi QueryRoi(const SelectedLampRoi& submitted, const SelectedLampRoi& sampled) {
  auto roi = submitted;
  if (!SameCone(roi, sampled)) {
    const bool stored_center = roi.cone && sampled.cone && roi.outgoing_center == sampled.outgoing_center;
    roi.Normalize();
    // Normalization is not idempotent for every float vector. Preserve the
    // producer's exact stored centre when only the requested radius changes.
    if (stored_center) {
      roi.outgoing_center = sampled.outgoing_center;
    }
  }
  return roi;
}
void Validate(const LampQueryRequest& q, const SelectedLampResult& source) {
  if (!std::isfinite(q.lower_m) || q.lower_m < 0 || !(q.upper_m > q.lower_m) || q.planes.size() > 32 ||
      q.distance_edges_m.empty() || q.distance_edges_m.size() > kMaxEdges || q.sky.columns == 0 || q.sky.rows == 0 ||
      q.sky.columns > kMaxCells || q.sky.rows > kMaxCells / q.sky.columns || q.identity_limit > kMaxIdentities ||
      q.memory_bytes > kMaxBytes) {
    throw std::invalid_argument("invalid Lamp query bounds");
  }
  double previous = -1;
  for (double edge : q.distance_edges_m) {
    if (!std::isfinite(edge) || edge < 0 || !(edge > previous)) {
      throw std::invalid_argument("invalid Lamp distance edges");
    }
    previous = edge;
  }
  for (const auto& p : q.planes) {
    double norm = 0;
    for (double component : p.normal) {
      if (!std::isfinite(component)) {
        throw std::invalid_argument("invalid Lamp spatial plane");
      }
      norm += component * component;
    }
    if (!(norm > 0) || !std::isfinite(norm) || !std::isfinite(p.offset)) {
      throw std::invalid_argument("invalid Lamp spatial plane");
    }
  }
  const auto& m = q.sky.rotation;
  for (double v : m) {
    if (!std::isfinite(v)) {
      throw std::invalid_argument("invalid Lamp sky rotation");
    }
  }
  for (size_t i = 0; i < 3; ++i) {
    for (size_t j = 0; j < 3; ++j) {
      double dot = 0;
      for (size_t k = 0; k < 3; ++k) {
        dot += m[3 * i + k] * m[3 * j + k];
      }
      if (std::abs(dot - (i == j ? 1 : 0)) > 1e-10) {
        throw std::invalid_argument("Lamp sky rotation must be orthonormal");
      }
    }
  }
  const double determinant =
      m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
  if (determinant < 0) {
    throw std::invalid_argument("Lamp sky rotation must preserve handedness");
  }
  const auto& d = q.discovery;
  if (d.available &&
      (d.capture != source.Request().capture_id || d.generation != source.Request().discovery_generation ||
       !std::isfinite(d.takeover_bound_y) || d.takeover_bound_y < 0 || !std::isfinite(d.other_y) || d.other_y < 0)) {
    throw std::invalid_argument("stale or invalid Lamp discovery diagnostics");
  }
}
enum class Membership { kOutside, kSelected, kComplement };
Membership Classify(const LampQueryRequest& q, const SelectedLampRoi& roi, const SelectedLampEvent& event,
                    divergent::Vec3 position) {
  const auto& p = event.placement;
  if (!roi.Contains({ -p.sky.x, -p.sky.y, -p.sky.z })) {
    return Membership::kOutside;
  }
  bool selected = p.b >= q.lower_m && p.b < q.upper_m;
  // The producer owns the world position used by inspection and selections.
  const auto& x = position;
  for (const auto& plane : q.planes) {
    selected = selected && plane.normal[0] * x.x + plane.normal[1] * x.y + plane.normal[2] * x.z <= plane.offset;
  }
  return selected != q.complement ? Membership::kSelected : Membership::kComplement;
}
}  // namespace

size_t detail::LampSkyCell(const LampSkyGrid& grid, divergent::Vec3 sky) {
  const auto& m = grid.rotation;
  const double x = m[0] * sky.x + m[1] * sky.y + m[2] * sky.z;
  const double y = m[3] * sky.x + m[4] * sky.y + m[5] * sky.z;
  const double z = m[6] * sky.x + m[7] * sky.y + m[8] * sky.z;
  // Normalize only for display binning, never for ROI membership.
  const double length = std::sqrt(x * x + y * y + z * z);
  const double longitude = (std::atan2(y, x) + kPi) / (2 * kPi);
  // Both signed zeros denote the same ray at the [-pi,pi) seam. Test the
  // projected coordinates: atan2 can also round a nonzero neighbor to +/-pi.
  const size_t col = x < 0 && y == 0 ? 0 : std::min(grid.columns - 1, static_cast<size_t>(longitude * grid.columns));
  const size_t row =
      std::min(grid.rows - 1, static_cast<size_t>(std::clamp((z / length + 1) / 2, 0.0, 1.0) * grid.rows));
  return row * grid.columns + col;
}

LampRatio EstimateLampRatio(const std::vector<LampRatioBlock>& blocks) {
  LampRatio result;
  result.replications = blocks.size();
  double numerator = 0, denominator = 0;
  for (const auto& b : blocks) {
    if (!std::isfinite(b.numerator) || b.numerator < 0 || !std::isfinite(b.denominator) || b.denominator < 0) {
      throw std::invalid_argument("invalid Lamp ratio replication");
    }
    numerator += b.numerator;
    denominator += b.denominator;
    result.useful_replications += b.numerator > 0;
  }
  if (!(denominator > 0)) {
    return result;
  }
  result.value = numerator / denominator;
  if (result.useful_replications == 0) {
    result.precision = LampPrecision::kNoUsefulSamples;
  } else if (blocks.size() < 4 || result.useful_replications < 4) {
    result.precision = LampPrecision::kFewReplications;
  } else {
    double squares = 0;
    for (const auto& b : blocks) {
      const double residual = b.numerator - result.value * b.denominator;
      squares += residual * residual;
    }
    const double n = static_cast<double>(blocks.size());
    result.standard_error = std::sqrt(n / (n - 1) * squares) / denominator;
    result.precision = LampPrecision::kEstimated;
  }
  return result;
}

LampQueryJob::LampQueryJob(std::shared_ptr<const SelectedLampResult> source, LampQueryRequest request,
                           uint64_t revision)
    : source_(std::move(source)), request_(std::move(request)), revision_(revision) {
  if (!source_) {
    throw std::invalid_argument("Lamp query requires a retained source");
  }
  Validate(request_, *source_);
  roi_ = QueryRoi(request_.roi, source_->Request().roi);
}
std::shared_ptr<const LampQueryResult> LampQueryJob::Run() const {
  auto result = std::make_shared<LampQueryResult>();
  auto& r = *result;
  r.source = source_;
  r.request = request_;
  r.revision = revision_;
  r.token_ = token_;
  r.roi_ = roi_;
  if (cancelled_.load(std::memory_order_relaxed)) {
    r.status = LampQueryStatus::kCancelled;
    return result;
  }
  const auto& source = *source_;
  r.exposure = source.Exposure();
  for (size_t i = 0; i < source.BatchCount(); ++i) {
    r.attempted_roots += source.BatchAt(i).roots;
  }
  for (size_t i = 0; i < source.EntryCount(); ++i) {
    r.initialized_roots += source.EntryAt(i).initialized;
  }
  if (!source.HasEstimate()) {
    r.status = LampQueryStatus::kSourceIncomplete;
    return result;
  }
  if (!Covered(source.Request().roi, roi_)) {
    r.status = LampQueryStatus::kCoverageUnavailable;
    return result;
  }
  const size_t reps = source.Request().replications;
  const size_t nsky = request_.sky.columns * request_.sky.rows;
  const size_t ndistance = request_.distance_edges_m.size() + 1;
  const size_t count = 3 + nsky + ndistance;
  const size_t ids = std::min(request_.identity_limit, source.EventCount());
  // Charge retained capacities plus peak reduction scratch and ratio workspace.
  r.payload_bytes = sizeof(LampQueryResult) + request_.distance_edges_m.capacity() * sizeof(double) +
                    request_.planes.capacity() * sizeof(LampSelectionPlane) +
                    count * reps * (sizeof(double) + sizeof(size_t)) + count * sizeof(size_t) +
                    nsky * (sizeof(LampMass) + sizeof(double)) + ndistance * sizeof(LampDistanceMass) +
                    ids * sizeof(SelectedLampIdentity) + reps * (sizeof(LampRatioBlock) + sizeof(double));
  if (r.payload_bytes > request_.memory_bytes) {
    r.status = LampQueryStatus::kMemoryLimit;
    return result;
  }
  std::vector<double> sums(count * reps, 0);
  std::vector<size_t> counts(count, 0);
  std::vector<size_t> positive_counts(count * reps, 0);
  std::vector<LampRatioBlock> blocks(reps);
  std::vector<double> exposure(reps, 0);
  for (size_t i = 0; i < source.BatchCount(); ++i) {
    const auto& b = source.BatchAt(i);
    exposure[b.replication] += b.emitted_energy;
  }
  r.identities.reserve(ids);
  auto add = [&](size_t cell, size_t rep, double y) {
    sums[cell * reps + rep] += y;
    ++counts[cell];
    positive_counts[cell * reps + rep] += y > 0;
  };
  for (size_t i = 0; i < source.BatchCount(); ++i) {
    const auto& batch = source.BatchAt(i);
    for (size_t j = batch.event_begin; j < batch.event_begin + batch.event_count; ++j) {
      if ((j & 255) == 0 && cancelled_.load(std::memory_order_relaxed)) {
        r.status = LampQueryStatus::kCancelled;
        r.identities.clear();
        return result;
      }
      const auto& e = source.EventAt(j);
      const auto membership = Classify(request_, roi_, e, source.Position({ source.RunId(), j }));
      if (membership == Membership::kOutside) {
        continue;
      }
      add(0, batch.replication, e.y);
      if (membership == Membership::kComplement) {
        add(2, batch.replication, e.y);
        continue;
      }
      add(1, batch.replication, e.y);
      const size_t bin =
          std::upper_bound(request_.distance_edges_m.begin(), request_.distance_edges_m.end(), e.placement.b) -
          request_.distance_edges_m.begin();
      add(3 + bin, batch.replication, e.y);
      add(3 + ndistance + detail::LampSkyCell(request_.sky, e.placement.sky), batch.replication, e.y);
      if (r.identities.size() < ids) {
        r.identities.push_back({ source.RunId(), j });
      } else {
        r.identities_capped = true;
      }
    }
  }
  auto mass = [&](size_t cell, size_t denominator_cell) {
    LampMass out;
    out.events = counts[cell];
    for (size_t rep = 0; rep < reps; ++rep) {
      blocks[rep] = { sums[cell * reps + rep], exposure[rep] };
      out.y += blocks[rep].numerator;
    }
    out.contribution = EstimateLampRatio(blocks);
    for (size_t rep = 0; rep < reps; ++rep) {
      blocks[rep].denominator = sums[denominator_cell * reps + rep];
    }
    out.fraction = EstimateLampRatio(blocks);
    if (cell != denominator_cell) {
      // Integer support counts avoid erasing a weak complement when its Y is
      // too small to survive subtraction from a rounded denominator mass.
      for (size_t rep = 0; rep < reps; ++rep) {
        out.fraction.complement_useful_replications +=
            positive_counts[denominator_cell * reps + rep] > positive_counts[cell * reps + rep];
      }
      if (out.fraction.precision != LampPrecision::kUnavailable) {
        if (out.fraction.useful_replications == 0 || out.fraction.complement_useful_replications == 0) {
          out.fraction.precision = LampPrecision::kNoUsefulSamples;
        } else if (out.fraction.useful_replications < 4 || out.fraction.complement_useful_replications < 4) {
          out.fraction.precision = LampPrecision::kFewReplications;
        }
        if (out.fraction.precision != LampPrecision::kEstimated) {
          out.fraction.standard_error = std::numeric_limits<double>::quiet_NaN();
        }
      }
    }
    return out;
  };
  r.roi = mass(0, 0);
  r.selected = mass(1, 0);
  r.complement = mass(2, 0);
  r.distance.resize(ndistance);
  for (size_t bin = 0; bin < ndistance; ++bin) {
    auto& d = r.distance[bin];
    d.lower_m = bin == 0 ? 0 : request_.distance_edges_m[bin - 1];
    d.upper_m = bin == ndistance - 1 ? std::numeric_limits<double>::infinity() : request_.distance_edges_m[bin];
    d.mass = mass(3 + bin, 1);
    if (bin > 0 && bin < ndistance - 1) {
      const double width = d.upper_m - d.lower_m;
      d.y_per_m = d.mass.y / width;
      d.contribution_per_m = d.mass.contribution.value / width;
      d.standard_error_per_m = d.mass.contribution.standard_error / width;
    }
  }
  r.sky.resize(nsky);
  r.cell_steradians = 4 * kPi / nsky;
  if (!source.Request().roi.cone) {
    r.sky_per_sr.resize(nsky);
  }
  for (size_t cell = 0; cell < nsky; ++cell) {
    r.sky[cell] = mass(3 + ndistance + cell, 1);
    if (!r.sky_per_sr.empty()) {
      r.sky_per_sr[cell] = r.sky[cell].contribution.value / r.cell_steradians;
    }
  }
  r.status = cancelled_.load(std::memory_order_relaxed) ? LampQueryStatus::kCancelled : LampQueryStatus::kComplete;
  // No partial statistics escape as successful estimates on cancellation.
  if (r.status == LampQueryStatus::kCancelled) {
    r.roi = r.selected = r.complement = {};
    r.sky.clear();
    r.sky_per_sr.clear();
    r.distance.clear();
    r.identities.clear();
  }
  return result;
}

LampQueryPointStream::LampQueryPointStream(const std::weak_ptr<const LampQueryResult>& query) : query_(query.lock()) {}

LampPointPage LampQueryPointStream::Read(const std::shared_ptr<const LampQueryResult>& view, LampQueryPoint* points,
                                         size_t capacity, size_t scan_limit, const std::atomic<bool>* cancel) {
  if (!points || capacity == 0 || capacity > kMaxPoints || scan_limit == 0 || scan_limit > kMaxScan) {
    throw std::invalid_argument("invalid Lamp point page bounds");
  }
  if (!query_ || !query_->token_ || !query_->HasEstimate() || !query_->source) {
    return { LampPointStatus::kUnavailable };
  }
  if (view != query_) {
    return { LampPointStatus::kStaleView };
  }
  auto stopped = [&] {
    if (cancel && cancel->load(std::memory_order_relaxed)) {
      Cancel();
    }
    return cancelled_.load(std::memory_order_relaxed);
  };
  if (stopped()) {
    return { LampPointStatus::kCancelled };
  }
  const auto& source = *query_->source;
  LampPointPage page;
  while (next_ < source.EventCount() && page.scanned < scan_limit && page.count < capacity) {
    if ((page.scanned & 255) == 0 && stopped()) {
      return { LampPointStatus::kCancelled, 0, page.scanned };
    }
    const SelectedLampIdentity id{ source.RunId(), next_++ };
    ++page.scanned;
    const auto& e = source.EventAt(id.event);
    const auto position = source.Position(id);
    if (Classify(query_->request, query_->roi_, e, position) == Membership::kSelected) {
      points[page.count++] = { id, position, e.placement.sky, e.placement.b, e.y };
    }
  }
  // No partial page is valid on cancellation, even if the final record matched.
  if (stopped()) {
    return { LampPointStatus::kCancelled, 0, page.scanned };
  }
  page.status = next_ == source.EventCount() ? LampPointStatus::kComplete : LampPointStatus::kMore;
  return page;
}

std::shared_ptr<const LampQueryJob> LampQuerySession::Replace(std::shared_ptr<const SelectedLampResult> source,
                                                              LampQueryRequest request) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto job = std::make_shared<LampQueryJob>(std::move(source), std::move(request), revision_ + 1);
  if (current_) {
    current_->Cancel();
  }
  ++revision_;
  current_ = job;
  return job;
}
void LampQuerySession::Cancel() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (current_) {
    current_->Cancel();
  }
}
bool LampQuerySession::Publish(const std::shared_ptr<const LampQueryJob>& job,
                               std::shared_ptr<const LampQueryResult> result) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!job || job != current_ || job->cancelled_.load(std::memory_order_relaxed) || !result ||
      result->token_ != job->token_ || result->revision != revision_ || result->source != job->source_ ||
      !result->HasEstimate()) {
    return false;
  }
  retained_ = std::move(result);
  return true;
}
std::shared_ptr<const LampQueryResult> LampQuerySession::Retained() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return retained_;
}
}  // namespace lumice
