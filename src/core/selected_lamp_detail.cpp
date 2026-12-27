#include "core/selected_lamp_detail.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "core/optics.hpp"

namespace lumice {
namespace {
using Vec = divergent::Vec3;
constexpr double kRoundoff = 128 * std::numeric_limits<float>::epsilon();

bool Cancelled(const std::atomic<bool>* cancel) {
  return cancel && cancel->load(std::memory_order_relaxed);
}
SelectedLampDetail Failure(SelectedLampDetailStatus status) {
  SelectedLampDetail detail;
  detail.status = status;
  return detail;
}
bool Contains(size_t begin, size_t count, size_t index, size_t total) {
  return begin <= total && count <= total - begin && index >= begin && index - begin < count;
}
bool Near(double a, double b, double scale) {
  return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= kRoundoff * scale;
}
bool Near(Vec a, Vec b, double scale) {
  return Near(a.x, b.x, scale) && Near(a.y, b.y, scale) && Near(a.z, b.z, scale);
}
double Magnitude(Vec v) {
  return std::max({ std::abs(double(v.x)), std::abs(double(v.y)), std::abs(double(v.z)) });
}
bool ValidPose(const divergent::Mat3& pose) {
  // Two mapped directions alone cannot exclude a reflection or a shear.
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      double dot = 0;
      for (int k = 0; k < 3; ++k) {
        dot += double(pose.m[3 * i + k]) * pose.m[3 * j + k];
      }
      if (!Near(dot, i == j ? 1 : 0, 1)) {
        return false;
      }
    }
  }
  const Vec x{ pose.m[0], pose.m[3], pose.m[6] };
  const Vec y{ pose.m[1], pose.m[4], pose.m[7] };
  const Vec z{ pose.m[2], pose.m[5], pose.m[8] };
  return Near(divergent::Cross(x, y), z, 1);
}
bool OnFace(Vec point, size_t polygon, const SelectedLampGeometry& geometry) {
  for (size_t i = 0; i < geometry.count; ++i) {
    const auto* n = geometry.normals.data() + 3 * i;
    const double terms[]{ double(n[0]) * point.x, double(n[1]) * point.y, double(n[2]) * point.z };
    const double residual = terms[0] + terms[1] + terms[2] + geometry.distances[i];
    const double scale =
        std::abs(terms[0]) + std::abs(terms[1]) + std::abs(terms[2]) + std::abs(double(geometry.distances[i]));
    if (!std::isfinite(residual) || residual > kRoundoff * scale ||
        (i == polygon && std::abs(residual) > kRoundoff * scale)) {
      return false;
    }
  }
  return true;
}
}  // namespace

SelectedLampDetail RecoverSelectedLampDetail(const SelectedLampResult& result, SelectedLampIdentity id,
                                             SelectedLampScope expected, const std::atomic<bool>* cancel) {
  if (Cancelled(cancel)) {
    return Failure(SelectedLampDetailStatus::kCancelled);
  }
  const auto& request = result.Request();
  if (expected.capture != request.capture_id || expected.generation != request.discovery_generation) {
    return Failure(SelectedLampDetailStatus::kScopeMismatch);
  }
  const auto* found = result.Find(id);
  if (!found) {
    return Failure(SelectedLampDetailStatus::kStaleIdentity);
  }
  // Retained prefixes of aborted/overflowed runs are diagnostic records, not
  // selected contributions that a consumer may inspect as a completed result.
  if (result.Status() != SelectedLampStatus::kComplete) {
    return Failure(SelectedLampDetailStatus::kUnavailable);
  }
  const auto& event = *found;
  if (event.optical_index >= result.OpticalCount()) {
    return Failure(SelectedLampDetailStatus::kInconsistent);
  }
  const auto& optical = result.OpticalAt(event.optical_index);
  const auto& scene = result.Scene();
  if (optical.geometry >= result.GeometryCount() || optical.batch >= result.BatchCount() || scene.ms_.empty() ||
      optical.entry >= scene.ms_[0].setting_.size() ||
      scene.ms_[0].setting_[optical.entry].crystal_.id_ != request.crystal_id) {
    return Failure(SelectedLampDetailStatus::kInconsistent);
  }
  const auto& batch = result.BatchAt(optical.batch);
  const auto& geometry = result.GeometryAt(optical.geometry);
  if (!Contains(batch.event_begin, batch.event_count, id.event, result.EventCount()) ||
      !Contains(batch.optical_begin, batch.optical_count, event.optical_index, result.OpticalCount()) ||
      !Contains(batch.geometry_begin, batch.geometry_count, optical.geometry, result.GeometryCount()) ||
      batch.entry_begin > result.EntryCount() || batch.entry_count > result.EntryCount() - batch.entry_begin ||
      event.wavelength != batch.wavelength || !(batch.emitted_energy > 0) || !std::isfinite(batch.emitted_energy) ||
      geometry.count == 0 || geometry.count > kCrystalGeomMaxFaces || optical.entry_polygon >= geometry.count ||
      optical.literal.size_ == 0 || optical.literal.size_ > kMaxHits || !(optical.refractive_index > 1) ||
      !std::isfinite(optical.refractive_index)) {
    return Failure(SelectedLampDetailStatus::kInconsistent);
  }
  // Entry records are produced in increasing original scene-slot order.
  size_t lo = batch.entry_begin, hi = lo + batch.entry_count;
  while (lo < hi) {
    const size_t mid = lo + (hi - lo) / 2;
    if (result.EntryAt(mid).entry < optical.entry) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  if (lo == batch.entry_begin + batch.entry_count || result.EntryAt(lo).entry != optical.entry ||
      optical.root_attempt >= result.EntryAt(lo).attempts) {
    return Failure(SelectedLampDetailStatus::kInconsistent);
  }
  const auto& p = event.placement;
  if (!(p.a > 0) || !(p.b > 0) || !std::isfinite(p.a) || !std::isfinite(p.b) || !(p.weight > 0) ||
      !std::isfinite(p.weight) || !(event.y >= 0) || !std::isfinite(event.y) ||
      !Near(divergent::Dot(p.sky, p.sky), 1, 1) || !Near(divergent::Dot(p.incident, p.incident), 1, 1) ||
      !ValidPose(p.pose) || !Near(divergent::Apply(p.pose, optical.optical.u), p.incident, 1) ||
      !Near(divergent::Apply(p.pose, optical.optical.v), divergent::Scale(p.sky, -1), 1)) {
    return Failure(SelectedLampDetailStatus::kInconsistent);
  }

  SelectedLampDetail detail;
  detail.identity = id;
  detail.scope = expected;
  detail.crystal_id = request.crystal_id;
  detail.event = event;
  detail.optical = optical;
  detail.geometry = geometry;
  detail.batch = batch;
  detail.entry = result.EntryAt(lo);
  detail.source = result.Source(id);
  detail.incident = p.incident;
  detail.outgoing = divergent::Scale(p.sky, -1);
  const double sky[]{ p.sky.x, p.sky.y, p.sky.z }, incident[]{ p.incident.x, p.incident.y, p.incident.z };
  for (size_t k = 0; k < 3; ++k) {
    detail.position[k] = double(p.b) * sky[k];  // O is exactly zero in the frozen engine frame.
    const double from_source = detail.position[k] - double(p.a) * incident[k];
    const double scale =
        std::abs(detail.position[k]) + std::abs(double(p.a) * incident[k]) + std::abs(detail.source[k]);
    if (!Near(from_source, detail.source[k], scale)) {
      return Failure(SelectedLampDetailStatus::kInconsistent);
    }
  }

  const CrystalPlanes planes(geometry.normals.data(), geometry.distances.data(), geometry.count);
  auto point = optical.entry_point;
  auto dir = optical.optical.u;
  float weight = optical.root_weight;
  auto polygon = static_cast<IdType>(optical.entry_polygon);
  for (size_t hit = 0; hit < optical.literal.size_; ++hit) {
    if (Cancelled(cancel)) {
      return Failure(SelectedLampDetailStatus::kCancelled);
    }
    if (polygon >= geometry.count || geometry.labels[polygon] != optical.literal[hit] ||
        !OnFace(point, polygon, geometry) || !(weight > 0) || !std::isfinite(weight)) {
      return Failure(SelectedLampDetailStatus::kInconsistent);
    }
    auto& crossing = detail.crossings[detail.count++];
    crossing.point = point;
    crossing.polygon = polygon;
    crossing.label = geometry.labels[polygon];
    crossing.normal = { geometry.normals[3 * polygon], geometry.normals[3 * polygon + 1],
                        geometry.normals[3 * polygon + 2] };
    crossing.incoming = dir;
    crossing.incoming_weight = weight;
    float reflected[3]{}, transmitted[3]{}, wr = 0, wt = 0;
    const float direction[3]{ dir.x, dir.y, dir.z };
    planes.Split(direction, weight, polygon, optical.refractive_index, reflected, wr, transmitted, wt);
    crossing.reflected = optical.literal.size_ == 1 || (hit > 0 && hit + 1 < optical.literal.size_);
    const auto* next = crossing.reflected ? reflected : transmitted;
    weight = crossing.reflected ? wr : wt;
    dir = { next[0], next[1], next[2] };
    crossing.outgoing = dir;
    crossing.outgoing_weight = weight;
    const float start[3]{ point.x, point.y, point.z };
    float end[3]{};
    polygon = planes.PropagateOne(next, start, polygon, end);
    point = { end[0], end[1], end[2] };
  }
  if (polygon != kInvalidId || !(weight > 0) ||
      !Near(point, optical.exit_point, Magnitude(point) + Magnitude(optical.exit_point)) ||
      !Near(dir, optical.optical.v, 1) || !Near(weight, optical.optical.weight, optical.optical.weight)) {
    return Failure(SelectedLampDetailStatus::kInconsistent);
  }
  if (Cancelled(cancel)) {
    return Failure(SelectedLampDetailStatus::kCancelled);
  }
  detail.status = SelectedLampDetailStatus::kReady;
  return detail;
}

SelectedLampDetail InspectSelectedLamp(const std::weak_ptr<const SelectedLampResult>& result, SelectedLampIdentity id,
                                       SelectedLampScope expected, const std::atomic<bool>* cancel) {
  const auto retained = result.lock();
  return retained ? RecoverSelectedLampDetail(*retained, id, expected, cancel) :
                    Failure(SelectedLampDetailStatus::kUnavailable);
}
}  // namespace lumice
