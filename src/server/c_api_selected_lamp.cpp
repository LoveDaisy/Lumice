#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

#include "config/config_manager.hpp"
#include "core/lamp_query.hpp"
#include "core/selected_lamp_detail.hpp"
#include "include/lumice_query.h"
#include "server/c_api_crystal_mesh_internal.hpp"
#include "server/c_api_scene_internal.hpp"

static_assert(LUMICE_QUERY_MAX_HITS == lumice::kMaxHits);
static_assert(LUMICE_LAMP_SKY_MAX_CELLS == lumice::LampSkyGrid::kMaxCells);
static_assert(LUMICE_LAMP_POINT_MAX_POINTS == lumice::LampQueryPointStream::kMaxPoints);
static_assert(LUMICE_LAMP_POINT_MAX_SCAN == lumice::LampQueryPointStream::kMaxScan);

struct LUMICE_QueryControl_ {
  mutable std::atomic<bool> stopped{ false };
  mutable std::mutex mutex;
  mutable std::vector<const lumice::LampQueryJob*> jobs;
};
struct LUMICE_SelectedLamp_ {
  std::shared_ptr<const lumice::SelectedLampResult> value;
};
struct LUMICE_LampQuery_ {
  std::shared_ptr<const lumice::LampQueryResult> value;
  std::vector<LUMICE_LampDistanceBin> distance;
  std::vector<LUMICE_LampMass> sky;
};
struct LUMICE_LampPointStream_ {
  lumice::LampQueryPointStream value;
  explicit LUMICE_LampPointStream_(const std::shared_ptr<const lumice::LampQueryResult>& query) : value(query) {}
};

namespace {
template <class F>
LUMICE_ErrorCode Guard(F&& call) noexcept {
  try {
    call();
    return LUMICE_OK;
  } catch (const nlohmann::json::exception&) {
    return LUMICE_ERR_INVALID_CONFIG;
  } catch (const std::invalid_argument&) {
    return LUMICE_ERR_INVALID_VALUE;
  } catch (...) {
    return LUMICE_ERR_UNKNOWN;
  }
}
template <class T>
void Destroy(T** slot) {
  if (slot) {
    std::unique_ptr<T> owned(std::exchange(*slot, nullptr));
  }
}
template <class T>
void Clear(T* out) {
  if (out) {
    *out = {};
  }
}
template <class T>
const T* Data(const std::vector<T>& v) {
  return v.empty() ? nullptr : v.data();
}
const std::atomic<bool>* Stop(const LUMICE_QueryControl* control) {
  return control ? &control->stopped : nullptr;
}
void Require(bool condition) {
  if (!condition) {
    throw std::invalid_argument("invalid Lamp query argument");
  }
}
void Boolean(int value) {
  Require(value == 0 || value == 1);
}
lumice::SelectedLampRoi Roi(const LUMICE_LampRoi& in) {
  Boolean(in.cone);
  return { in.cone != 0, { in.outgoing_center[0], in.outgoing_center[1], in.outgoing_center[2] }, in.radius_rad };
}
LUMICE_LampRoi Roi(const lumice::SelectedLampRoi& in) {
  return { in.cone, { in.outgoing_center[0], in.outgoing_center[1], in.outgoing_center[2] }, in.radius_rad };
}
LUMICE_LampRatio Ratio(const lumice::LampRatio& in) {
  LUMICE_LampPrecision precision = LUMICE_LAMP_PRECISION_UNAVAILABLE;
  switch (in.precision) {
    case lumice::LampPrecision::kUnavailable:
      break;
    case lumice::LampPrecision::kNoUsefulSamples:
      precision = LUMICE_LAMP_PRECISION_NO_USEFUL_SAMPLES;
      break;
    case lumice::LampPrecision::kFewReplications:
      precision = LUMICE_LAMP_PRECISION_FEW_REPLICATIONS;
      break;
    case lumice::LampPrecision::kEstimated:
      precision = LUMICE_LAMP_PRECISION_ESTIMATED;
      break;
  }
  return { in.value, in.standard_error, in.replications, in.useful_replications, in.complement_useful_replications,
           precision };
}
LUMICE_LampMass Mass(const lumice::LampMass& in) {
  return { in.y, in.events, Ratio(in.contribution), Ratio(in.fraction) };
}
LUMICE_SelectedLampStatus Status(lumice::SelectedLampStatus in) {
  switch (in) {
    case lumice::SelectedLampStatus::kComplete:
      return LUMICE_SELECTED_LAMP_COMPLETE;
    case lumice::SelectedLampStatus::kCancelled:
      return LUMICE_SELECTED_LAMP_CANCELLED;
    case lumice::SelectedLampStatus::kMemoryLimit:
      return LUMICE_SELECTED_LAMP_MEMORY_LIMIT;
    case lumice::SelectedLampStatus::kUnsupported:
      return LUMICE_SELECTED_LAMP_UNSUPPORTED;
  }
  throw std::invalid_argument("unknown Lamp capture status");
}
LUMICE_LampQueryStatus Status(lumice::LampQueryStatus in) {
  switch (in) {
    case lumice::LampQueryStatus::kComplete:
      return LUMICE_LAMP_QUERY_COMPLETE;
    case lumice::LampQueryStatus::kCancelled:
      return LUMICE_LAMP_QUERY_CANCELLED;
    case lumice::LampQueryStatus::kMemoryLimit:
      return LUMICE_LAMP_QUERY_MEMORY_LIMIT;
    case lumice::LampQueryStatus::kCoverageUnavailable:
      return LUMICE_LAMP_QUERY_COVERAGE_UNAVAILABLE;
    case lumice::LampQueryStatus::kSourceIncomplete:
      return LUMICE_LAMP_QUERY_SOURCE_INCOMPLETE;
  }
  throw std::invalid_argument("unknown Lamp reduction status");
}
LUMICE_LampPointStatus Status(lumice::LampPointStatus in) {
  switch (in) {
    case lumice::LampPointStatus::kMore:
      return LUMICE_LAMP_POINT_MORE;
    case lumice::LampPointStatus::kComplete:
      return LUMICE_LAMP_POINT_COMPLETE;
    case lumice::LampPointStatus::kCancelled:
      return LUMICE_LAMP_POINT_CANCELLED;
    case lumice::LampPointStatus::kUnavailable:
      return LUMICE_LAMP_POINT_UNAVAILABLE;
    case lumice::LampPointStatus::kStaleView:
      return LUMICE_LAMP_POINT_STALE_VIEW;
  }
  throw std::invalid_argument("unknown Lamp point status");
}
LUMICE_SelectedLampReplayStatus Status(lumice::SelectedLampDetailStatus in) {
  switch (in) {
    case lumice::SelectedLampDetailStatus::kReady:
      return LUMICE_LAMP_REPLAY_READY;
    case lumice::SelectedLampDetailStatus::kStaleIdentity:
      return LUMICE_LAMP_REPLAY_STALE_IDENTITY;
    case lumice::SelectedLampDetailStatus::kScopeMismatch:
      return LUMICE_LAMP_REPLAY_SCOPE_MISMATCH;
    case lumice::SelectedLampDetailStatus::kUnavailable:
      return LUMICE_LAMP_REPLAY_UNAVAILABLE;
    case lumice::SelectedLampDetailStatus::kCancelled:
      return LUMICE_LAMP_REPLAY_CANCELLED;
    case lumice::SelectedLampDetailStatus::kInconsistent:
      return LUMICE_LAMP_REPLAY_INCONSISTENT;
  }
  throw std::invalid_argument("unknown Lamp replay status");
}
void Copy(lumice::divergent::Vec3 in, double (&out)[3]) {
  out[0] = in.x;
  out[1] = in.y;
  out[2] = in.z;
}

// Registration and Cancel share a lock: cancellation before registration is
// latched, and cancellation during Run reaches the job's existing poll sites.
// The scope unregisters before its shared job owner is released, even on failure.
class JobRegistration {
 public:
  JobRegistration(const LUMICE_QueryControl* control, const lumice::LampQueryJob& job) : control_(control), job_(&job) {
    if (control_) {
      std::lock_guard<std::mutex> lock(control_->mutex);
      control_->jobs.push_back(job_);
      if (control_->stopped.load(std::memory_order_relaxed)) {
        job_->Cancel();
      }
    }
  }
  ~JobRegistration() {
    if (control_) {
      std::lock_guard<std::mutex> lock(control_->mutex);
      auto& jobs = control_->jobs;
      jobs.erase(std::find(jobs.begin(), jobs.end(), job_));
    }
  }
  JobRegistration(const JobRegistration&) = delete;
  JobRegistration& operator=(const JobRegistration&) = delete;

 private:
  const LUMICE_QueryControl* control_;
  const lumice::LampQueryJob* job_;
};
}  // namespace

LUMICE_ErrorCode LUMICE_QueryControlCreate(LUMICE_QueryControl** out) {
  if (!out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] { *out = std::make_unique<LUMICE_QueryControl_>().release(); });
}
void LUMICE_QueryControlCancel(const LUMICE_QueryControl* control) {
  if (control) {
    Guard([&] {
      std::lock_guard<std::mutex> lock(control->mutex);
      control->stopped.store(true, std::memory_order_relaxed);
      for (const auto* job : control->jobs) {
        job->Cancel();
      }
    });
  }
}
void LUMICE_QueryControlDestroy(LUMICE_QueryControl** slot) {
  Destroy(slot);
}
LUMICE_ErrorCode LUMICE_SelectedLampDefaults(LUMICE_SelectedLampRequest* out) {
  if (!out) {
    return LUMICE_ERR_NULL_ARG;
  }
  *out = {};
  const lumice::SelectedLampRequest defaults;
  out->crystal_id = -1;
  out->roi = Roi(defaults.roi);
  out->seed = defaults.seed;
  out->replications = defaults.replications;
  out->roots_per_replication = defaults.roots_per_replication;
  out->batch_roots = defaults.batch_roots;
  out->memory_bytes = defaults.memory_bytes;
  out->sampling = LUMICE_SELECTED_LAMP_AUTO;
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_SelectedLampRun(const LUMICE_Scene* scene, const LUMICE_SelectedLampRequest* request,
                                        const LUMICE_QueryControl* control, LUMICE_SelectedLamp** out) {
  if (!scene || !request || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] {
    const auto& in = *request;
    Require(in.crystal_id >= 0 && in.crystal_id < lumice::kInvalidId && in.representative_count > 0 &&
            in.representative_count <= LUMICE_QUERY_MAX_HITS && in.physical_symmetry <= 7 &&
            (in.sampling == LUMICE_SELECTED_LAMP_AUTO || in.sampling == LUMICE_SELECTED_LAMP_ORDINARY));
    lumice::SelectedLampRequest q;
    q.capture_id = in.capture_id;
    q.discovery_generation = in.discovery_generation;
    q.crystal_id = static_cast<lumice::IdType>(in.crystal_id);
    for (size_t i = 0; i < in.representative_count; ++i) {
      Require(in.representative[i] > 0 && in.representative[i] < lumice::kInvalidId);
      q.representative.push_back(static_cast<lumice::IdType>(in.representative[i]));
    }
    q.physical_symmetry = static_cast<uint8_t>(in.physical_symmetry);
    q.roi = Roi(in.roi);
    q.seed = in.seed;
    q.replications = in.replications;
    q.roots_per_replication = in.roots_per_replication;
    q.batch_roots = in.batch_roots;
    q.memory_bytes = in.memory_bytes;
    q.sampling = in.sampling == LUMICE_SELECTED_LAMP_AUTO ? lumice::SelectedLampSampling::kAuto :
                                                            lumice::SelectedLampSampling::kOrdinary;
    const auto config = scene->root.get<lumice::ConfigManager>();
    auto result = std::make_unique<LUMICE_SelectedLamp_>();
    result->value = lumice::RunSelectedLamp(config.scene_, std::move(q), Stop(control));
    *out = result.release();
  });
}
LUMICE_ErrorCode LUMICE_SelectedLampGetSummary(const LUMICE_SelectedLamp* result, LUMICE_SelectedLampSummary* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  return Guard([&] {
    const auto& r = *result->value;
    *out = { Status(r.Status()),
             r.HasEstimate(),
             r.RunId(),
             r.Request().capture_id,
             r.Request().discovery_generation,
             r.EventCount(),
             r.OpticalCount(),
             r.GeometryCount(),
             r.BatchCount(),
             r.EntryCount(),
             r.RetainedBytes(),
             r.UsedBytes(),
             r.SumY(),
             r.Exposure(),
             r.EstimateY(),
             r.CompleteRenderDecomposition(),
             r.DistanceBounds().min_b_m,
             r.DistanceBounds().max_b_m,
             r.DistanceBounds().y_p01_b_m,
             r.DistanceBounds().y_p99_b_m };
  });
}
void LUMICE_SelectedLampDestroy(LUMICE_SelectedLamp** slot) {
  Destroy(slot);
}
LUMICE_ErrorCode LUMICE_LampQueryDefaults(LUMICE_LampQueryRequest* out) {
  if (!out) {
    return LUMICE_ERR_NULL_ARG;
  }
  // Static storage is needed because defaults expose a borrowed C array.
  static constexpr double kEdges[]{ 1, 4, 10, 15, 18 };
  return Guard([&] {
    const lumice::LampQueryRequest defaults;
    *out = {};
    out->roi = Roi(defaults.roi);
    out->lower_m = defaults.lower_m;
    out->upper_m = defaults.upper_m;
    out->distance_edges_m = kEdges;
    out->distance_edge_count = sizeof(kEdges) / sizeof(kEdges[0]);
    out->sky_columns = defaults.sky.columns;
    out->sky_rows = defaults.sky.rows;
    std::copy(defaults.sky.rotation.begin(), defaults.sky.rotation.end(), out->sky_rotation);
    out->identity_limit = defaults.identity_limit;
    out->memory_bytes = defaults.memory_bytes;
  });
}
LUMICE_ErrorCode LUMICE_LampQueryRun(const LUMICE_SelectedLamp* source, const LUMICE_LampQueryRequest* request,
                                     const LUMICE_QueryControl* control, LUMICE_LampQuery** out) {
  if (!source || !request || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  const auto& in = *request;
  if ((in.plane_count && !in.planes) || (in.distance_edge_count && !in.distance_edges_m)) {
    return LUMICE_ERR_NULL_ARG;
  }
  return Guard([&] {
    Require(in.plane_count <= 32 && in.distance_edge_count > 0 && in.distance_edge_count <= 1024);
    Boolean(in.complement);
    Boolean(in.discovery.available);
    lumice::LampQueryRequest q;
    q.roi = Roi(in.roi);
    q.lower_m = in.lower_m;
    q.upper_m = in.upper_m;
    q.complement = in.complement != 0;
    for (size_t i = 0; i < in.plane_count; ++i) {
      const auto& p = in.planes[i];
      q.planes.push_back({ { p.normal[0], p.normal[1], p.normal[2] }, p.offset });
    }
    q.distance_edges_m.assign(in.distance_edges_m, in.distance_edges_m + in.distance_edge_count);
    q.sky.columns = in.sky_columns;
    q.sky.rows = in.sky_rows;
    std::copy_n(in.sky_rotation, 9, q.sky.rotation.begin());
    q.identity_limit = in.identity_limit;
    q.memory_bytes = in.memory_bytes;
    q.discovery = { in.discovery.available != 0, in.discovery.capture,          in.discovery.generation,
                    in.discovery.chain_overflow, in.discovery.takeover_bound_y, in.discovery.other_y };
    auto job = std::make_shared<lumice::LampQueryJob>(source->value, std::move(q), 0);
    JobRegistration registration(control, *job);
    auto result = std::make_unique<LUMICE_LampQuery_>();
    result->value = job->Run();
    result->distance.reserve(result->value->distance.size());
    for (const auto& d : result->value->distance) {
      result->distance.push_back(
          { d.lower_m, d.upper_m, Mass(d.mass), d.y_per_m, d.contribution_per_m, d.standard_error_per_m });
    }
    result->sky.reserve(result->value->sky.size());
    for (const auto& mass : result->value->sky) {
      result->sky.push_back(Mass(mass));
    }
    *out = result.release();
  });
}
LUMICE_ErrorCode LUMICE_LampQueryGetSummary(const LUMICE_LampQuery* result, LUMICE_LampQuerySummary* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  return Guard([&] {
    const auto& r = *result->value;
    const auto& s = *r.source;
    const auto& d = r.request.discovery;
    *out = { Status(r.status),
             r.HasEstimate(),
             s.RunId(),
             s.Request().capture_id,
             s.Request().discovery_generation,
             Mass(r.roi),
             Mass(r.selected),
             Mass(r.complement),
             r.exposure,
             r.attempted_roots,
             r.initialized_roots,
             r.payload_bytes,
             r.identities.size(),
             r.identities_capped,
             { d.available, d.capture, d.generation, d.chain_overflow, d.takeover_bound_y, d.other_y } };
  });
}
LUMICE_ErrorCode LUMICE_LampQueryGetDistanceBins(const LUMICE_LampQuery* result, const LUMICE_LampDistanceBin** bins,
                                                 size_t* count) {
  Clear(bins);
  Clear(count);
  if (!result || !bins || !count) {
    return LUMICE_ERR_NULL_ARG;
  }
  *bins = Data(result->distance);
  *count = result->distance.size();
  return LUMICE_OK;
}
LUMICE_ErrorCode LUMICE_LampQueryGetSkyAtlas(const LUMICE_LampQuery* result, LUMICE_LampSkyAtlas* out) {
  Clear(out);
  if (!result || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  const auto& r = *result->value;
  *out = { Data(result->sky),     Data(r.sky_per_sr), result->sky.size(),
           r.request.sky.columns, r.request.sky.rows, r.cell_steradians };
  return LUMICE_OK;
}
void LUMICE_LampQueryDestroy(LUMICE_LampQuery** slot) {
  Destroy(slot);
}
LUMICE_ErrorCode LUMICE_LampPointStreamOpen(const LUMICE_LampQuery* query, LUMICE_LampPointStream** out) {
  if (!query || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  if (*out) {
    return LUMICE_ERR_INVALID_VALUE;
  }
  return Guard([&] { *out = std::make_unique<LUMICE_LampPointStream_>(query->value).release(); });
}
LUMICE_ErrorCode LUMICE_LampPointStreamRead(LUMICE_LampPointStream* stream, const LUMICE_LampQuery* view,
                                            LUMICE_LampQueryPoint* points, size_t capacity, size_t scan_limit,
                                            const LUMICE_QueryControl* control, LUMICE_LampPointPage* out) {
  Clear(out);
  if (!stream || !view || !points || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  return Guard([&] {
    Require(capacity > 0 && capacity <= LUMICE_LAMP_POINT_MAX_POINTS && scan_limit > 0 &&
            scan_limit <= LUMICE_LAMP_POINT_MAX_SCAN);
    std::vector<lumice::LampQueryPoint> page(capacity);
    const auto read = stream->value.Read(view->value, page.data(), capacity, scan_limit, Stop(control));
    for (size_t i = 0; i < read.count; ++i) {
      const auto& p = page[i];
      points[i] = {};
      points[i].run = p.identity.run;
      points[i].event = p.identity.event;
      Copy(p.position, points[i].position);
      Copy(p.sky, points[i].sky);
      points[i].b = p.b;
      points[i].y = p.y;
    }
    *out = { Status(read.status), read.count, read.scanned };
  });
}
void LUMICE_LampPointStreamCancel(const LUMICE_LampPointStream* stream) {
  if (stream) {
    stream->value.Cancel();
  }
}
void LUMICE_LampPointStreamDestroy(LUMICE_LampPointStream** slot) {
  Destroy(slot);
}
LUMICE_ErrorCode LUMICE_SelectedLampInspectEvent(const LUMICE_SelectedLamp* source, LUMICE_RayCount run, size_t event,
                                                 double drawing_scale, const LUMICE_QueryControl* control,
                                                 LUMICE_SelectedLampReplay* out) {
  Clear(out);
  if (!source || !out) {
    return LUMICE_ERR_NULL_ARG;
  }
  return Guard([&] {
    Require(std::isfinite(drawing_scale) && drawing_scale > 0);
    const auto& r = *source->value;
    const auto detail = lumice::RecoverSelectedLampDetail(
        r, { run, event }, { r.Request().capture_id, r.Request().discovery_generation }, Stop(control));
    out->status = Status(detail.status);
    if (detail.status != lumice::SelectedLampDetailStatus::kReady) {
      return;
    }
    LUMICE_SelectedLampReplay replay{};
    replay.status = LUMICE_LAMP_REPLAY_READY;
    replay.valid = 1;
    replay.count = detail.count;
    const auto mesh_error = lumice::ExportCrystalMesh(detail.geometry.body, &replay.mesh);
    Require(mesh_error == LUMICE_OK);
    std::copy(std::begin(detail.event.placement.pose.m), std::end(detail.event.placement.pose.m), replay.pose);
    for (size_t i = 0; i < detail.count; ++i) {
      Copy(detail.crossings[i].point, replay.body_points[i]);
      Copy(detail.crossings[i].incoming, replay.body_incoming[i]);
      Copy(detail.crossings[i].outgoing, replay.body_outgoing[i]);
      const auto p = detail.crossings[i].point;
      const double body[]{ p.x, p.y, p.z };
      for (size_t row = 0; row < 3; ++row) {
        double offset = 0;
        for (size_t col = 0; col < 3; ++col) {
          offset += double(detail.event.placement.pose.m[3 * row + col]) * body[col];
        }
        replay.points[i][row] = detail.position[row] + drawing_scale * offset;
        Require(std::isfinite(replay.points[i][row]));
      }
      replay.literal[i] = detail.optical.literal[i];
    }
    Copy(detail.outgoing, replay.outgoing);
    std::copy(detail.position.begin(), detail.position.end(), replay.crystal_position);
    std::copy(detail.source.begin(), detail.source.end(), replay.source);
    replay.optical_weight = detail.crossings[detail.count - 1].outgoing_weight;
    replay.wavelength = detail.event.wavelength;
    *out = replay;
  });
}
