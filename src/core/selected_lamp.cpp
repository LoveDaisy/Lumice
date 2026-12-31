#include "core/selected_lamp.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <utility>

#include "config/config_compare.hpp"
#include "core/backend/wl_pool.hpp"
#include "core/color_util.hpp"
#include "core/device_filter_desc.hpp"
#include "core/lamp_path_plan.hpp"
#include "core/selected_lamp_detail.hpp"
#include "core/simulator.hpp"
#include "util/queue.hpp"

namespace lumice {
namespace {
std::atomic<uint64_t> next_run{ 1 };

size_t FilterBytes(const SimpleFilterParam& p) {
  const auto* word = std::get_if<RaypathFilterParam>(&p);
  return word ? word->raypath_.capacity() * sizeof(IdType) : 0;
}
size_t SceneBytes(const SceneConfig& scene) {
  size_t bytes = scene.ms_.capacity() * sizeof(MsInfo);
  if (const auto* spectrum = std::get_if<std::vector<WlParam>>(&scene.light_source_.spectrum_)) {
    bytes += spectrum->capacity() * sizeof(WlParam);
  }
  for (const auto& layer : scene.ms_) {
    bytes += layer.setting_.capacity() * sizeof(ScatteringSetting);
    for (const auto& entry : layer.setting_) {
      if (const auto* simple = std::get_if<SimpleFilterParam>(&entry.filter_.param_)) {
        bytes += FilterBytes(*simple);
      } else {
        const auto& clauses = std::get<ComplexFilterParam>(entry.filter_.param_).filters_;
        bytes += clauses.capacity() * sizeof(std::vector<std::pair<IdType, SimpleFilterParam>>);
        for (const auto& clause : clauses) {
          bytes += clause.capacity() * sizeof(std::pair<IdType, SimpleFilterParam>);
          for (const auto& term : clause) {
            bytes += FilterBytes(term.second);
          }
        }
      }
    }
  }
  return bytes;
}

template <class T>
const T& At(const std::unique_ptr<T[]>& data, size_t size, size_t i) {
  if (i >= size) {
    throw std::out_of_range("selected Lamp record index");
  }
  return data[i];
}
}  // namespace

void SelectedLampRoi::Normalize() {
  if (!cone) {
    return;
  }
  auto& c = outgoing_center;
  const float length = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
  if (!(length > 0) || !std::isfinite(length) || !(radius_rad > 0) || radius_rad > math::kPi) {
    throw std::invalid_argument("invalid selected Lamp cone");
  }
  for (auto& v : c) {
    v /= length;
  }
}
bool SelectedLampRoi::Contains(divergent::Vec3 outgoing) const {
  const auto& c = outgoing_center;
  // Keep the float dot, sign, strict rejection and boundary ties identical to
  // RaypathHistogramConsumer::ConeMembership. Do not replace with chord length.
  return !cone || !(c[0] * outgoing.x + c[1] * outgoing.y + c[2] * outgoing.z < std::cos(radius_rad));
}

const SelectedLampEvent& SelectedLampResult::EventAt(size_t i) const {
  return At(events_, event_count_, i);
}
const SelectedLampOptical& SelectedLampResult::OpticalAt(size_t i) const {
  return At(optical_, optical_count_, i);
}
const SelectedLampGeometry& SelectedLampResult::GeometryAt(size_t i) const {
  return At(geometry_, geometry_count_, i);
}
const SelectedLampBatch& SelectedLampResult::BatchAt(size_t i) const {
  return At(batches_, batch_count_, i);
}
const SelectedLampEntry& SelectedLampResult::EntryAt(size_t i) const {
  return At(entries_, entry_count_, i);
}
const SelectedLampEvent* SelectedLampResult::Find(SelectedLampIdentity id) const {
  return id.run == run_id_ && id.event < event_count_ ? &events_[id.event] : nullptr;
}
divergent::Vec3 SelectedLampResult::Position(SelectedLampIdentity id) const {
  const auto* event = Find(id);
  if (!event) {
    throw std::out_of_range("stale selected Lamp event identity");
  }
  return divergent::Scale(event->placement.sky, event->placement.b);
}
std::array<double, 3> SelectedLampResult::Source(SelectedLampIdentity id) const {
  const auto* event = Find(id);
  if (!event) {
    throw std::out_of_range("stale selected Lamp event identity");
  }
  const auto& p = event->source;
  return { double(p.center.x) + p.offset.x, double(p.center.y) + p.offset.y, double(p.center.z) + p.offset.z };
}
SelectedLampReplay SelectedLampResult::Replay(SelectedLampIdentity id) const {
  SelectedLampReplay result;
  const auto detail = RecoverSelectedLampDetail(*this, id, { request_.capture_id, request_.discovery_generation });
  if (detail.status != SelectedLampDetailStatus::kReady) {
    return result;
  }
  result.count = detail.count;
  for (size_t i = 0; i < detail.count; ++i) {
    result.points[i] = detail.crossings[i].point;
  }
  result.outgoing = detail.crossings[detail.count - 1].outgoing;
  result.optical_weight = detail.crossings[detail.count - 1].outgoing_weight;
  result.valid = true;
  return result;
}
double SelectedLampResult::SumY() const {
  return sum_y_;
}
void SelectedLampResult::SummarizeDistances() {
  if (event_count_ == 0) {
    return;
  }
  auto& bounds = distance_bounds_;
  bounds.min_b_m = bounds.max_b_m = events_[0].placement.b;
  for (size_t i = 0; i < event_count_; ++i) {
    const auto& e = events_[i];
    bounds.min_b_m = std::min(bounds.min_b_m, double(e.placement.b));
    bounds.max_b_m = std::max(bounds.max_b_m, double(e.placement.b));
    sum_y_ += e.y;
  }
  if (!(sum_y_ > 0)) {
    return;
  }
  // Sort indices, preserving process-local event identities and batch ranges.
  // The collector reserved this peak scratch alongside every retained event.
  auto order = std::make_unique<size_t[]>(event_count_);
  std::iota(order.get(), order.get() + event_count_, size_t{ 0 });
  std::sort(order.get(), order.get() + event_count_,
            [&](size_t a, size_t b) { return events_[a].placement.b < events_[b].placement.b; });
  long double positive_y = 0;
  for (size_t i = 0; i < event_count_; ++i) {
    positive_y += std::max(0.0, events_[order[i]].y);
  }
  long double cumulative = 0;
  for (size_t i = 0; i < event_count_; ++i) {
    const auto& e = events_[order[i]];
    if (!(e.y > 0)) {
      continue;
    }
    cumulative += e.y;
    if (std::isnan(bounds.y_p01_b_m) && cumulative >= .01L * positive_y) {
      bounds.y_p01_b_m = e.placement.b;
    }
    if (cumulative >= .99L * positive_y) {
      bounds.y_p99_b_m = e.placement.b;
      break;
    }
  }
}
double SelectedLampResult::Exposure() const {
  double sum = 0;
  for (size_t i = 0; i < batch_count_; ++i) {
    sum += batches_[i].emitted_energy;
  }
  return sum;
}
double SelectedLampResult::EstimateY() const {
  return HasEstimate() && Exposure() > 0 ? SumY() / Exposure() : std::numeric_limits<double>::quiet_NaN();
}
double SelectedLampResult::ReplicationY(size_t replication) const {
  double y = 0, exposure = 0;
  for (size_t i = 0; i < batch_count_; ++i) {
    const auto& b = batches_[i];
    if (b.replication == replication) {
      exposure += b.emitted_energy;
      for (size_t j = b.event_begin; j < b.event_begin + b.event_count; ++j) {
        y += events_[j].y;
      }
    }
  }
  return HasEstimate() && exposure > 0 ? y / exposure : std::numeric_limits<double>::quiet_NaN();
}
size_t SelectedLampResult::UsedBytes() const {
  return fixed_bytes_ + event_count_ * sizeof(SelectedLampEvent) + optical_count_ * sizeof(SelectedLampOptical) +
         geometry_count_ * sizeof(SelectedLampGeometry) + batch_count_ * sizeof(SelectedLampBatch) +
         entry_count_ * sizeof(SelectedLampEntry);
}

SelectedLampCollector::SelectedLampCollector(const SceneConfig& scene, SelectedLampRequest request,
                                             const std::atomic<bool>* cancel)
    : result_(std::make_unique<SelectedLampResult>()), cancel_(cancel) {
  auto& r = *result_;
  r.run_id_ = next_run.fetch_add(1);
  request.roi.Normalize();
  if (request.memory_bytes > 256 * 1024 * 1024) {
    throw std::invalid_argument("selected Lamp managed-payload limit exceeds 256 MiB");
  }
  if (request.seed == 0 || request.replications == 0 || request.replications > 64 ||
      request.seed > std::numeric_limits<uint32_t>::max() - (request.replications - 1) ||
      request.roots_per_replication == 0 || request.roots_per_replication > (1u << 20) || request.batch_roots == 0 ||
      request.batch_roots > 1024 || request.representative.empty() || request.representative.size() > kMaxHits ||
      request.physical_symmetry > 7 || scene.max_hits_ == 0 || scene.max_hits_ > kMaxHits) {
    throw std::invalid_argument("invalid selected Lamp request or hit limit");
  }
  r.request_ = std::move(request);
  r.fixed_bytes_ = sizeof(r) + r.request_.representative.capacity() * sizeof(IdType);
  r.retained_bytes_ = r.fixed_bytes_;
  if (r.request_.backend != BackendKind::kCpu || !scene.light_source_.lamp_ || scene.ms_.empty()) {
    r.status_ = SelectedLampStatus::kUnsupported;
    return;
  }
  if (r.fixed_bytes_ + SceneBytes(scene) > r.request_.memory_bytes) {
    r.status_ = SelectedLampStatus::kMemoryLimit;
    return;
  }
  r.scene_ = scene;  // Deep value snapshot, independent of the submitting owner.
  r.fixed_bytes_ += SceneBytes(r.scene_);
  for (const auto& entry : scene.ms_.front().setting_) {
    if (entry.crystal_.id_ != r.request_.crystal_id) {
      continue;
    }
    const auto& c = entry.crystal_;
    const bool pyramid = std::holds_alternative<PyramidCrystalParam>(c.param_);
    for (const auto face : r.request_.representative) {
      if (!IsLegalFace(pyramid ? CrystalKind::kPyramid : CrystalKind::kPrism, static_cast<int>(face))) {
        throw std::invalid_argument("invalid selected Lamp face label");
      }
    }
    const auto shape = std::visit([](const auto& p) { return DeriveGeometricSymmetry(p); }, c.param_);
    const auto gating = DeriveSymmetryGating(SymmetrySemantics::kPhysical, shape, c.axis_);
    const bool d = detail::IsDApplicable(c.axis_);
    const auto members = ExpandRaypathByPeriod(r.request_.representative, r.request_.physical_symmetry,
                                               d ? detail::ComputeSigmaA(c.axis_.roll_dist.center) : 0, d,
                                               gating.p_retained, gating.b_applicable, kHexagonalFnPeriod, gating.geom);
    for (const auto& word : members) {
      ExitFaceSeq record;
      for (const auto face : word) {
        record << face;
      }
      if (std::find(r.members_.begin(), r.members_.end(), record) == r.members_.end()) {
        r.members_.push_back(record);
      }
    }
  }
  if (r.members_.empty()) {
    throw std::invalid_argument("selected Lamp crystal is absent from the active first layer");
  }
  r.fixed_bytes_ += r.members_.capacity() * sizeof(ExitFaceSeq);
  const auto* lines = std::get_if<std::vector<WlParam>>(&scene.light_source_.spectrum_);
  const size_t wavelengths = lines ? lines->size() : 1;
  const size_t chunks = (r.request_.roots_per_replication + r.request_.batch_roots - 1) / r.request_.batch_roots;
  const size_t entry_count = scene.ms_.front().setting_.size();
  const size_t budget = r.request_.memory_bytes;
  if (wavelengths == 0 || entry_count > budget / sizeof(SelectedLampEntry) ||
      wavelengths > budget / sizeof(SelectedLampBatch) / r.request_.replications / chunks) {
    r.retained_bytes_ = r.fixed_bytes_;
    r.status_ = SelectedLampStatus::kMemoryLimit;
    return;
  }
  r.batch_capacity_ = r.request_.replications * chunks * wavelengths;
  const size_t per_batch = sizeof(SelectedLampBatch) + entry_count * sizeof(SelectedLampEntry);
  if (r.batch_capacity_ > budget / per_batch) {
    r.retained_bytes_ = r.fixed_bytes_;
    r.status_ = SelectedLampStatus::kMemoryLimit;
    return;
  }
  r.entry_capacity_ = r.batch_capacity_ * entry_count;
  const size_t metadata = r.batch_capacity_ * sizeof(SelectedLampBatch) + r.entry_capacity_ * sizeof(SelectedLampEntry);
  if (r.fixed_bytes_ + metadata >= r.request_.memory_bytes || wavelengths == 0) {
    r.retained_bytes_ = r.fixed_bytes_;
    r.status_ = SelectedLampStatus::kMemoryLimit;
    return;
  }
  const size_t available = r.request_.memory_bytes - r.fixed_bytes_ - metadata;
  r.event_capacity_ = (available / 2) / (sizeof(SelectedLampEvent) + sizeof(size_t));
  r.optical_capacity_ = (available / 4) / sizeof(SelectedLampOptical);
  r.geometry_capacity_ = (available - available / 2 - available / 4) / sizeof(SelectedLampGeometry);
  r.events_ = std::make_unique<SelectedLampEvent[]>(r.event_capacity_);
  r.optical_ = std::make_unique<SelectedLampOptical[]>(r.optical_capacity_);
  r.geometry_ = std::make_unique<SelectedLampGeometry[]>(r.geometry_capacity_);
  r.batches_ = std::make_unique<SelectedLampBatch[]>(r.batch_capacity_);
  r.entries_ = std::make_unique<SelectedLampEntry[]>(r.entry_capacity_);
  r.retained_bytes_ = r.fixed_bytes_ + metadata + r.event_capacity_ * sizeof(SelectedLampEvent) +
                      r.optical_capacity_ * sizeof(SelectedLampOptical) +
                      r.geometry_capacity_ * sizeof(SelectedLampGeometry);
}
void SelectedLampCollector::RequireWritable() const {
  if (sealed_) {
    throw std::logic_error("selected Lamp publication is sealed");
  }
}
const SceneConfig& SelectedLampCollector::Scene() const {
  RequireWritable();
  return result_->scene_;
}
void SelectedLampCollector::RequireActiveBatch() const {
  RequireWritable();
  if (!active_) {
    throw std::logic_error("selected Lamp batch is absent");
  }
}
void SelectedLampCollector::CheckScope(const SceneConfig& scene, uint64_t generation, uint32_t session_seed,
                                       size_t roots) const {
  RequireWritable();
  if (!run_active_ || !(scene == result_->scene_) || generation != result_->request_.discovery_generation ||
      session_seed != pending_.seed) {
    throw std::invalid_argument("selected Lamp batch does not match the frozen scene and generation");
  }
  // Validate the actual wavelength chunk before the Simulator allocates its
  // ray-sized workspace or traces. Commit only publishes this admitted batch.
  const auto& r = *result_;
  const auto* lines = std::get_if<std::vector<WlParam>>(&r.scene_.light_source_.spectrum_);
  const size_t wavelengths = lines ? lines->size() : 1;
  const size_t within_replication =
      r.batch_count_ - pending_.replication * (r.batch_capacity_ / r.request_.replications);
  const size_t chunk = within_replication / wavelengths;
  const size_t expected_roots =
      std::min(r.request_.batch_roots, r.request_.roots_per_replication - chunk * r.request_.batch_roots);
  if (within_replication >= r.batch_capacity_ / r.request_.replications || roots != expected_roots) {
    throw std::invalid_argument("selected Lamp batch root budget does not match the frozen request");
  }
}
bool SelectedLampCollector::BeginReplication(size_t replication, uint32_t seed) {
  RequireWritable();
  auto& r = *result_;
  const size_t per_replication = r.batch_capacity_ / r.request_.replications;
  if (active_ || run_active_ || replication_ready_ || replication != next_replication_ ||
      replication >= r.request_.replications || seed != r.request_.seed + replication ||
      r.batch_count_ != replication * per_replication) {
    throw std::invalid_argument("invalid selected Lamp replication boundary");
  }
  if (StopRequested()) {
    if (r.status_ == SelectedLampStatus::kComplete) {
      r.status_ = SelectedLampStatus::kCancelled;
    }
    return false;
  }
  pending_.replication = replication;
  pending_.seed = seed;
  replication_ready_ = true;
  return true;
}
void SelectedLampCollector::BeginRun(uint32_t seed) {
  RequireWritable();
  if (!replication_ready_ || run_active_ || seed != pending_.seed) {
    throw std::invalid_argument("selected Lamp replication requires one uninterrupted Simulator Run");
  }
  replication_ready_ = false;
  run_active_ = true;
}
void SelectedLampCollector::EndRun(bool completed) {
  RequireWritable();
  AbortBatch();
  auto& r = *result_;
  const size_t expected = (pending_.replication + 1) * (r.batch_capacity_ / r.request_.replications);
  if (r.status_ == SelectedLampStatus::kComplete && (!completed || r.batch_count_ != expected)) {
    r.status_ = SelectedLampStatus::kCancelled;
  }
  run_active_ = false;
  ++next_replication_;
}
void SelectedLampCollector::BeginBatch() {
  RequireWritable();
  if (active_) {
    throw std::logic_error("selected Lamp batch already active");
  }
  const auto& r = *result_;
  pending_.event_begin = r.event_count_;
  pending_.optical_begin = r.optical_count_;
  pending_.geometry_begin = r.geometry_count_;
  pending_.entry_begin = r.entry_count_;
  active_ = true;
}
void SelectedLampCollector::Entry(size_t entry, size_t attempts, size_t initialized, float correction, bool directed) {
  RequireActiveBatch();
  auto& r = *result_;
  if (r.entry_count_ > pending_.entry_begin && r.entries_[r.entry_count_ - 1].entry == entry) {
    auto& current = r.entries_[r.entry_count_ - 1];
    current.attempts += attempts;
    current.initialized += initialized;
    current.directed = current.directed || directed;
    return;
  }
  if (r.entry_count_ == r.entry_capacity_) {
    r.status_ = SelectedLampStatus::kMemoryLimit;
    return;
  }
  r.entries_[r.entry_count_++] = { entry, attempts, initialized, correction, directed };
}
bool SelectedLampCollector::Matches(IdType crystal, const RaypathRecorder& word) const {
  RequireActiveBatch();
  const auto& r = *result_;
  return crystal == r.request_.crystal_id && std::find(r.members_.begin(), r.members_.end(), word) != r.members_.end();
}
bool SelectedLampCollector::MakePlan(const CrystalConfig& config, const Crystal& crystal, float index, float weight,
                                     size_t populations, prism::PathSet& plan) const {
  RequireActiveBatch();
  const auto& r = *result_;
  plan.count = 0;
  if (r.request_.sampling == SelectedLampSampling::kOrdinary || config.id_ != r.request_.crystal_id) {
    return false;
  }
  // Reuse the proven proposal independently for each literal physical member.
  // Frozen filters still run at their normal production gate. In particular a
  // complex filter is never simplified by an unchecked LABEL orbit inference.
  for (const auto& member : r.members_) {
    const FilterConfig selector{ 0, 0, FilterConfig::kFilterIn,
                                 SimpleFilterParam{ RaypathFilterParam{ { member.begin(), member.end() } } } };
    const auto desc = detail::BuildDeviceFilterDesc(selector, crystal, config.axis_);
    prism::PathSet literal{};
    if (MakeLampPlan(config.param_, crystal, desc, { { index, weight, 0, 0, 0 } }, populations, false, literal) ||
        plan.count + literal.count > prism::kMaxPaths) {
      plan.count = 0;
      return false;
    }
    plan.height = literal.height;
    for (uint32_t i = 0; i < literal.count; ++i) {
      plan.paths[plan.count++] = literal.paths[i];
    }
  }
  return plan.count > 0;
}
void SelectedLampCollector::Add(const Crystal& crystal, size_t& geometry, const SelectedLampOptical& optical,
                                const divergent::Placement& placement, divergent::LampPoint source, uint32_t reuse,
                                uint32_t branch, size_t placement_index, size_t outgoing_index, float wavelength,
                                size_t& optical_index) {
  RequireActiveBatch();
  auto& r = *result_;
  if (!r.request_.roi.Contains({ -placement.sky.x, -placement.sky.y, -placement.sky.z }) || StopRequested()) {
    return;
  }
  if (r.event_count_ == r.event_capacity_ || (optical_index == kInfSize && r.optical_count_ == r.optical_capacity_) ||
      (geometry == kInfSize && r.geometry_count_ == r.geometry_capacity_)) {
    r.status_ = SelectedLampStatus::kMemoryLimit;
    return;
  }
  if (geometry == kInfSize) {
    geometry = r.geometry_count_++;
    auto& g = r.geometry_[geometry];
    g.body = crystal.CfGeom();
    g.count = crystal.PolygonFaceCount();
    std::copy_n(crystal.GetPolygonFaceNormal(), g.count * 3, g.normals.begin());
    std::copy_n(crystal.GetPolygonFaceDist(), g.count, g.distances.begin());
    for (size_t i = 0; i < g.count; ++i) {
      g.labels[i] = crystal.GetFn(i);
    }
  }
  if (optical_index == kInfSize) {
    optical_index = r.optical_count_++;
    r.optical_[optical_index] = optical;
    r.optical_[optical_index].geometry = geometry;
    r.optical_[optical_index].batch = r.batch_count_;
  }
  r.events_[r.event_count_++] = { placement,
                                  source,
                                  reuse,
                                  branch,
                                  optical_index,
                                  outgoing_index,
                                  static_cast<uint32_t>(placement_index),
                                  wavelength,
                                  SpectrumToYSingle(wavelength, placement.weight) };
}
void SelectedLampCollector::CommitBatch(size_t roots, float wavelength, float emitted_energy) {
  RequireActiveBatch();
  auto& r = *result_;
  if (StopRequested() || r.batch_count_ == r.batch_capacity_) {
    if (!StopRequested()) {
      r.status_ = SelectedLampStatus::kMemoryLimit;
    }
    AbortBatch();
    return;
  }
  pending_.roots = roots;
  pending_.wavelength = wavelength;
  pending_.emitted_energy = emitted_energy;
  pending_.event_count = r.event_count_ - pending_.event_begin;
  pending_.optical_count = r.optical_count_ - pending_.optical_begin;
  pending_.geometry_count = r.geometry_count_ - pending_.geometry_begin;
  pending_.entry_count = r.entry_count_ - pending_.entry_begin;
  r.batches_[r.batch_count_++] = pending_;
  active_ = false;
}
void SelectedLampCollector::AbortBatch() {
  RequireWritable();
  if (!active_) {
    return;
  }
  auto& r = *result_;
  if (r.status_ == SelectedLampStatus::kComplete) {
    r.status_ = SelectedLampStatus::kCancelled;
  }
  r.event_count_ = pending_.event_begin;
  r.optical_count_ = pending_.optical_begin;
  r.geometry_count_ = pending_.geometry_begin;
  r.entry_count_ = pending_.entry_begin;
  active_ = false;
}
bool SelectedLampCollector::StopRequested() const {
  if (sealed_) {
    return true;
  }
  // Every observation is terminal, including a pulse seen while Add suppresses
  // a placement. Clearing the owner's flag cannot make that batch complete.
  if (result_->status_ == SelectedLampStatus::kComplete && cancel_ && cancel_->load(std::memory_order_relaxed)) {
    result_->status_ = SelectedLampStatus::kCancelled;
  }
  return result_->status_ != SelectedLampStatus::kComplete;
}
std::shared_ptr<const SelectedLampResult> SelectedLampCollector::Finish() {
  RequireWritable();
  if (run_active_) {
    throw std::logic_error("selected Lamp publication requires a finished Simulator Run");
  }
  if (active_) {
    AbortBatch();
  }
  if (cancel_ && cancel_->load(std::memory_order_relaxed)) {
    result_->status_ = SelectedLampStatus::kCancelled;
  }
  if (result_->status_ == SelectedLampStatus::kComplete && result_->batch_count_ != result_->batch_capacity_) {
    result_->status_ = SelectedLampStatus::kCancelled;
  }
  result_->SummarizeDistances();
  if (cancel_ && cancel_->load(std::memory_order_relaxed)) {
    result_->status_ = SelectedLampStatus::kCancelled;
  }
  sealed_ = true;
  return std::shared_ptr<const SelectedLampResult>(std::move(result_));
}

std::shared_ptr<const SelectedLampResult> RunSelectedLamp(const SceneConfig& scene, SelectedLampRequest request,
                                                          const std::atomic<bool>* cancel) {
  SelectedLampCollector collector(scene, request, cancel);
  auto frozen = std::make_shared<const SceneConfig>(collector.Scene());
  for (size_t replication = 0; replication < request.replications && !collector.StopRequested(); ++replication) {
    auto input = std::make_shared<Queue<SimBatch>>();
    auto output = std::make_shared<Queue<SimData>>();
    const uint32_t seed = request.seed + static_cast<uint32_t>(replication);
    if (seed == 0) {
      throw std::invalid_argument("selected Lamp replication seed overflow");
    }
    Simulator simulator(input, output, seed);
    simulator.SetAnalysisForceCpu(true);
    simulator.SetSelectedLampCollector(&collector, true);
    if (!collector.BeginReplication(replication, seed)) {
      break;
    }
    SimBatch batch;
    batch.scene_ = frozen;
    batch.generation_ = request.discovery_generation;
    batch.ray_num_ = request.roots_per_replication;
    batch.physics_ray_num_ = request.batch_roots;
    input->Emplace(std::move(batch));
    input->Emplace(SimBatch{});
    simulator.Run();
    collector.AbortBatch();
  }
  return collector.Finish();
}
}  // namespace lumice
