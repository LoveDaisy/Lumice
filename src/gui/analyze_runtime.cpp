#include "gui/analyze_runtime.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <tuple>
#include <utility>

namespace lumice::gui {
namespace {
constexpr double kPi = 3.14159265358979323846;
LUMICE_CrystalParam MeshShape(const LUMICE_AnalyzeCrystal& shape) {
  LUMICE_CrystalParam out{};
  out.type = shape.kind;
  out.height.center = out.prism_h.center = static_cast<float>(shape.height);
  out.upper_h.center = static_cast<float>(shape.upper_h);
  out.lower_h.center = static_cast<float>(shape.lower_h);
  out.upper_wedge_angle = static_cast<float>(shape.upper_wedge_deg);
  out.lower_wedge_angle = static_cast<float>(shape.lower_wedge_deg);
  for (int i = 0; i < 6; ++i) {
    out.face_distance[i].center = static_cast<float>(shape.face_distance[i]);
  }
  return out;
}
presenter::CurveSet WithoutFibers(presenter::CurveSet curves) {
  curves.curves.erase(std::remove_if(curves.curves.begin(), curves.curves.end(),
                                     [](const auto& curve) { return curve.layer == presenter::CurveLayer::kFiber; }),
                      curves.curves.end());
  // Fiber queries append owning sources after all base representatives.
  curves.members.erase(std::remove_if(curves.members.begin(), curves.members.end(),
                                      [](const auto& member) { return member.fiber_info.has_value(); }),
                       curves.members.end());
  return curves;
}
bool SameInput(const presenter::InspectorInput& a, const presenter::InspectorInput& b) {
  const auto shape = [](const auto& s) {
    return std::tie(s.kind, s.height, s.upper_h, s.lower_h, s.upper_wedge_deg, s.lower_wedge_deg);
  };
  const auto axis = [](const auto& d) { return std::tie(d.type, d.center, d.spread); };
  const auto ensemble = [&](const auto& x, const auto& y) {
    if (std::tie(x.type, x.upper_wedge_angle, x.lower_wedge_angle) !=
        std::tie(y.type, y.upper_wedge_angle, y.lower_wedge_angle)) {
      return false;
    }
    const LUMICE_Distribution* xs[]{ &x.height, &x.prism_h, &x.upper_h, &x.lower_h, &x.zenith, &x.azimuth, &x.roll };
    const LUMICE_Distribution* ys[]{ &y.height, &y.prism_h, &y.upper_h, &y.lower_h, &y.zenith, &y.azimuth, &y.roll };
    for (int i = 0; i < 7; ++i) {
      if (axis(*xs[i]) != axis(*ys[i])) {
        return false;
      }
    }
    for (int i = 0; i < 6; ++i) {
      if (axis(x.face_distance[i]) != axis(y.face_distance[i])) {
        return false;
      }
    }
    return std::equal(std::begin(x.sync_group), std::end(x.sync_group), y.sync_group);
  };
  return a.symmetry == b.symmetry && ensemble(a.ensemble, b.ensemble) && shape(a.shape) == shape(b.shape) &&
         std::equal(std::begin(a.shape.face_distance), std::end(a.shape.face_distance), b.shape.face_distance) &&
         axis(a.law.azimuth) == axis(b.law.azimuth) && axis(a.law.latitude) == axis(b.law.latitude) &&
         axis(a.law.roll) == axis(b.law.roll) && a.faces == b.faces && a.refractive_index == b.refractive_index &&
         a.sun == b.sun && a.lamp == b.lamp && a.wavelength_indices == b.wavelength_indices;
}
bool SameSkeleton(presenter::SkeletonChoice a, presenter::SkeletonChoice b) {
  return a.family == b.family && a.roll_rad == b.roll_rad;
}
void CopyPreferences(presenter::AnalyzeViewModel& to, const presenter::AnalyzeViewModel& from) {
  for (int i = 0; i < static_cast<int>(presenter::CurveLayer::kCount); ++i) {
    const auto layer = static_cast<presenter::CurveLayer>(i);
    to.SetLayerVisible(layer, from.LayerVisible(layer));
  }
  if (from.HasSkeletonOverride()) {
    const auto choice = from.EffectiveSkeleton();
    to.ChooseSkeleton(choice.family, choice.roll_rad);
  } else {
    to.FollowRecommendation();
  }
}
const std::vector<int>& ActiveFaces(const presenter::InspectorInput& input, const presenter::AnalyzeViewModel& model,
                                    const InspectorSnapshot& snapshot) {
  const auto& members = model.Curves().members;
  return snapshot.active_member >= 0 && snapshot.active_member < static_cast<int>(members.size()) ?
             members[snapshot.active_member].faces :
             input.faces;
}
void SetActiveMember(InspectorSnapshot& snapshot, const presenter::AnalyzeViewModel& model, int member) {
  const auto& members = model.Curves().members;
  if (member < 0 || member >= static_cast<int>(members.size())) {
    return;
  }
  const auto& faces = members[member].faces;
  // Fiber sources have their own source handles but share a literal representative.
  for (int i = 0; i < static_cast<int>(members.size()); ++i) {
    if (!members[i].fiber_info && members[i].faces == faces) {
      snapshot.active_member = i;
      break;
    }
  }
  const auto radial = snapshot.radials.find(faces);
  if (snapshot.radial != (radial == snapshot.radials.end() ? nullptr : radial->second)) {
    snapshot.radial = radial == snapshot.radials.end() ? nullptr : radial->second;
    snapshot.radial_initialized = false;
    snapshot.radial_node.reset();
    snapshot.radial_pose.reset();
    snapshot.radial_sky.reset();
  }
  const auto found = snapshot.spheres.find(faces);
  snapshot.sphere = found == snapshot.spheres.end() ? nullptr : found->second;
}
void RestoreSelection(presenter::AnalyzeViewModel& model, const presenter::Cursor& selection) {
  if (selection.arc) {
    model.SelectArcNode(selection.arc->curve, selection.arc->node);
  } else if (selection.sky) {
    model.SelectSkyPoint(*selection.sky);
  }
}
}  // namespace

struct AnalyzeRuntime::Completion {
  presenter::AnalyzeViewModel model;
  std::shared_ptr<InspectorSnapshot> snapshot;
  std::uint64_t revision = 0;
  Work work = Work::kTrace;
  LUMICE_ErrorCode error = LUMICE_OK;
  std::vector<int> member_faces;
};

int InspectorProfileCurveIndex(const presenter::AnalyzeViewModel& model, InspectorProfile profile,
                               const std::vector<int>& active_faces) {
  const auto& paths = model.Curves();
  const bool fiber = profile == InspectorProfile::kFiber;
  const auto matches = [&](int index) {
    const auto& curve = paths.curves[index];
    return (curve.layer == presenter::CurveLayer::kFiber) == fiber && presenter::InspectorCurveSelectable(curve);
  };
  const auto selected = model.Selection().arc;
  if (selected && selected->curve >= 0 && selected->curve < static_cast<int>(paths.curves.size()) &&
      matches(selected->curve)) {
    return selected->curve;
  }
  for (const int i : presenter::InspectorCurveOrder(paths.curves)) {
    if (matches(i) && paths.members[paths.curves[i].member_index].faces == active_faces) {
      return i;
    }
  }
  return -1;
}

std::vector<LUMICE_AnalyzeSkyPixel> InspectorSkyPixels(std::vector<int>* raster_indices, bool lower_first) {
  std::vector<LUMICE_AnalyzeSkyPixel> pixels;
  if (raster_indices) {
    raster_indices->clear();
  }
  // Query the sun's own hemisphere first: rank-zero first-containing-cell placement
  // must not deposit point power in the other sheet's equatorial overlap.
  for (int hemisphere = 0; hemisphere < 2; ++hemisphere) {
    for (int y = 0; y < DualFisheyeGrid::kSide; ++y) {
      for (int local_x = 0; local_x < DualFisheyeGrid::kSide; ++local_x) {
        const bool lower = (hemisphere != 0) != lower_first;
        const int x = local_x + (lower ? DualFisheyeGrid::kSide : 0);
        const double u = (local_x + 0.5 - DualFisheyeGrid::kSide * 0.5) / DualFisheyeGrid::kRadius;
        const double v = (y + 0.5 - DualFisheyeGrid::kSide * 0.5) / DualFisheyeGrid::kRadius;
        if (u * u + v * v > DualFisheyeGrid::kDiscMax * DualFisheyeGrid::kDiscMax) {
          continue;
        }
        LUMICE_AnalyzeSkyPixel pixel{};
        const auto centre = DualFisheyeGrid::Direction(local_x + 0.5, y + 0.5, lower);
        std::copy(centre.begin(), centre.end(), pixel.centre);
        constexpr int offsets[4][2]{ { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
        for (int k = 0; k < 4; ++k) {
          const auto corner = DualFisheyeGrid::Direction(local_x + offsets[k][0], y + offsets[k][1], lower);
          std::copy(corner.begin(), corner.end(), pixel.corners[k]);
        }
        pixel.solid_angle = 2.0 / (DualFisheyeGrid::kRadius * DualFisheyeGrid::kRadius);
        pixels.push_back(pixel);
        if (raster_indices) {
          raster_indices->push_back(y * DualFisheyeGrid::kWidth + x);
        }
      }
    }
  }
  return pixels;
}

AnalyzeRuntime::~AnalyzeRuntime() {
  Reset();
}
void AnalyzeRuntime::Reset() {
  if (ticket_) {
    ticket_->RequestStop();
  }
  if (worker_.valid()) {
    worker_.wait();
    worker_ = {};  // withdrawn result/exception is never adopted, even during destruction
  }
  ticket_.reset();
  pending_.reset();
  ++revision_;
  ++epoch_;
  opened_ = cancelled_ = ready_ = band_complete_ = terrain_complete_ = false;
  cache_.clear();
  model_ = {};
  input_ = {};
  display_.eye_adjacent = false;
  display_.lamp_outline = true;
  snapshot_ = std::make_shared<InspectorSnapshot>();
  display_.active_event = display_.hovered_event = -1;
  display_.pinned_step = display_.preview_step = -1;
  arc_context_.reset();
  crystal_press = profile_press = sphere_press = {};
  status_ = "No path. Open a literal path to inspect it.";
}
void AnalyzeRuntime::SaveCache() {
  if (!ready_ || pending_ || (worker_.valid() && worker_epoch_ == epoch_ && !IndependentWork())) {
    return;
  }
  const auto skeleton = model_.EffectiveSkeleton();
  cache_.remove_if([&](const auto& entry) {
    return entry.generation == generation_ && SameSkeleton(entry.skeleton, skeleton) && SameInput(entry.input, input_);
  });
  cache_.push_front(
      { input_, generation_, skeleton, model_, snapshot_, band_complete_, terrain_complete_, display_.profile,
        status_.rfind("Query failed:", 0) == 0 ? status_ : "Ready (cached; finite searches; inspect coverage)" });
  if (cache_.size() > 8) {
    cache_.pop_back();
  }
}
void AnalyzeRuntime::Activate() {
  if (ticket_) {
    ticket_->RequestStop();
  }
  ++revision_;
  ++epoch_;
  pending_.reset();
  cancelled_ = ready_ = band_complete_ = terrain_complete_ = false;
  model_.Adopt({});
  snapshot_ = std::make_shared<InspectorSnapshot>();
  display_.active_event = display_.hovered_event = -1;
  display_.pinned_step = display_.preview_step = -1;
  arc_context_.reset();
  crystal_press = profile_press = sphere_press = {};
  display_.sphere_yaw = display_.sphere_pitch = 0;
  display_.sphere_zoom = 1;
  const auto found = std::find_if(cache_.begin(), cache_.end(), [&](const auto& entry) {
    return entry.generation == generation_ && SameSkeleton(entry.skeleton, model_.EffectiveSkeleton()) &&
           SameInput(entry.input, input_);
  });
  if (found != cache_.end()) {
    auto restored = found->model;
    CopyPreferences(restored, model_);
    model_ = std::move(restored);
    snapshot_ = found->snapshot;
    band_complete_ = found->band_complete;
    terrain_complete_ = found->terrain_complete;
    display_.profile = found->profile;
    status_ = found->status;
    ready_ = true;
    cache_.splice(cache_.begin(), cache_, found);
  } else {
    pending_ = Work::kTrace;
    status_ = "Query pending";
  }
  SetBandSumEnabled(band_sum_enabled_);
}
void AnalyzeRuntime::Open(presenter::InspectorInput input, std::uint64_t generation) {
  if (opened_ && !cancelled_ && generation == generation_ && SameInput(input_, input)) {
    return;
  }
  SaveCache();
  if (generation != generation_) {
    cache_.clear();
  }
  const bool source_changed = input_.lamp.has_value() != input.lamp.has_value();
  input_ = std::move(input);
  if (source_changed || generation != generation_) {
    display_.eye_adjacent = false;
  }
  if (!presenter::InspectorEyeAdjacentAvailable(input_)) {
    display_.eye_adjacent = false;
  }
  generation_ = generation;
  model_.SetRecommendation(input_.law);
  opened_ = true;
  Activate();  // retain the old future; Poll drains it before starting the latest intent
}
void AnalyzeRuntime::SetInspectorOpen(bool open) {
  inspector_open_ = inspector_sky_requested_ = open;
  if (!open) {
    display_.preview_step = -1;
  }
  WithdrawGrazing();
  // Closing defers new sphere/density work unless another visible surface needs it.
  SetBandSumEnabled(band_sum_enabled_);
}
void AnalyzeRuntime::SetMainSkyOpen(bool open) {
  main_sky_open_ = open;
  WithdrawGrazing();
  Start();
}
bool AnalyzeRuntime::IndependentWork() const {
  return active_work_ == Work::kBandSum || active_work_ == Work::kTerrain || active_work_ == Work::kSphere ||
         active_work_ == Work::kBoundaries || active_work_ == Work::kGrazing || active_work_ == Work::kLampOutline;
}
bool AnalyzeRuntime::GrazingWanted() const {
  return opened_ && (main_sky_open_ || inspector_open_) && display_.ShowGrazing() &&
         !presenter::InspectorGrazingUnavailable(input_, model_);
}
bool AnalyzeRuntime::LampWanted() const {
  return opened_ && (main_sky_open_ || inspector_open_) && display_.lamp_outline &&
         !presenter::InspectorLampUnavailable(input_, model_);
}
void AnalyzeRuntime::WithdrawGrazing() {
  if (worker_.valid() && active_work_ == Work::kLampOutline && !LampWanted() && ticket_) {
    ticket_->RequestStop();
  }
  if (worker_.valid() && active_work_ == Work::kGrazing && !GrazingWanted() && ticket_) {
    ticket_->RequestStop();
  }
}
bool AnalyzeRuntime::MainViewBusy() const {
  const auto relevant = [](Work work) {
    return work == Work::kTrace || work == Work::kBoundaries || work == Work::kSelection || work == Work::kFiber ||
           work == Work::kBandSum || work == Work::kRandomRadial || work == Work::kGrazing ||
           work == Work::kLampOutline;
  };
  return !cancelled_ &&
         ((pending_ && relevant(*pending_)) || (worker_.valid() && worker_epoch_ == epoch_ && relevant(active_work_)));
}
void AnalyzeRuntime::SetBandSumEnabled(bool enabled) {
  band_sum_enabled_ = enabled;
  if (BandSumEnabled() && opened_ && !cancelled_ && !snapshot_->raster.requested) {
    snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
    snapshot_->raster.requested = true;
  }
  if (!worker_.valid()) {
    Start();
  }
}
std::string AnalyzeRuntime::BandSumStatus() const {
  if (input_.lamp) {
    return "Path Density is Sun-only; Lamp Outline is a geometric reference without brightness.";
  }
  const auto& raster = snapshot_->raster;
  if (!raster.requested) {
    return "BandSum not requested (Path Density off)";
  }
  if (!band_complete_) {
    if (cancelled_) {
      return "BandSum stopped";
    }
    if (!ready_ && !Busy()) {
      return "BandSum unavailable: " + status_;
    }
    return BandSumEnabled() ? "BandSum pending" : "BandSum deferred (Path Density off)";
  }
  if (raster.error != LUMICE_OK) {
    return "BandSum refused: C API error " + std::to_string(raster.error);
  }
  const auto map = raster.map.View();
  if (!map) {
    return "BandSum unavailable";
  }
  if (map->pinned) {
    return "BandSum pinned: exact curves, no 2D raster";
  }
  if (map->truncated) {
    return "BandSum truncated: no completed raster asserted";
  }
  double maximum = 0;
  int unavailable = 0;
  for (int i = 0; i < map->pixel_count; ++i) {
    const double value = map->brightness[i];
    if (std::isfinite(value) && value >= 0) {
      maximum = std::max(maximum, value);
    } else {
      ++unavailable;
    }
  }
  const auto number = [](double value) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.6g", value);
    return std::string(text);
  };
  std::string status = "BandSum: log-relative 0 .. " + number(maximum) + " power/sr; " +
                       std::to_string(map->completed_samples) + " samples; " + std::to_string(unavailable) +
                       " unavailable (hatched)";
  if (map->rank_zero) {
    status += "; point-image power " + number(map->mass) + "; refinement change " + number(map->mass_error) +
              (map->mass_converged ? "; criterion met (not an error bound)" : "; not converged");
  }
  if (map->density_flags) {
    status += "; density flags " + std::to_string(map->density_flags);
  }
  return status;
}
void AnalyzeRuntime::Cancel() {
  if (ticket_) {
    ticket_->RequestStop();
  }
  ++revision_;
  pending_.reset();
  cancelled_ = true;
  status_ = "Stopped. Existing results are retained; retry is explicit.";
}
void AnalyzeRuntime::Request(Work work) {
  if (!opened_) {
    return;
  }
  if (!ready_) {
    work = Work::kTrace;
  }
  if (work == Work::kTrace) {
    ++epoch_;
    ready_ = band_complete_ = terrain_complete_ = false;
  }
  // Cursor work coalesces behind orthogonal work, never cancelling/starving BandSum.
  if (ticket_ && (work == Work::kTrace || !IndependentWork())) {
    ticket_->RequestStop();
  }
  ++revision_;
  if (!pending_ || *pending_ != Work::kTrace || work == Work::kTrace) {
    pending_ = work;
  }
  cancelled_ = false;
  status_ = "Query pending";
  if (!worker_.valid()) {
    Start();
  }
}
bool AnalyzeRuntime::NeedsEnrichment() const {
  const auto selection = model_.Selection().arc;
  if (input_.lamp || !selection || status_.rfind("Query failed:", 0) == 0) {
    return false;
  }
  const auto p = snapshot_->profiles.find(selection->curve);
  if (p == snapshot_->profiles.end() || p->second.error != LUMICE_OK) {
    return false;
  }
  const auto& curve = model_.Curves().curves[selection->curve];
  const bool spectral = SpectralEnabled();
  return (spectral && !p->second.spectral_requested) ||
         (curve.kind == LUMICE_ANALYZE_COLLAPSED_2D && !curve.collapsed_fiber &&
          ((display_.collapsed_density && !p->second.collapsed_density_complete) ||
           (spectral && !p->second.collapsed_spectral_complete))) ||
         (spectral && curve.collapsed_fiber && snapshot_->collapsed &&
          !snapshot_->collapsed->profile.spectral_requested);
}
void AnalyzeRuntime::Start() {
  if (!opened_ || cancelled_ || worker_.valid()) {
    return;
  }
  Work work;
  if (pending_ == Work::kTrace) {
    work = Work::kTrace;
    pending_.reset();
  } else if (ready_ && !input_.lamp && !model_.Curves().boundaries_attempted) {
    // Before Fiber sources can be appended: ordinary curve indices never move.
    work = Work::kBoundaries;
  } else if (ready_ && LampWanted() && !snapshot_->lamp) {
    work = Work::kLampOutline;
  } else if (ready_ && GrazingWanted() && !snapshot_->grazing) {
    work = Work::kGrazing;
  } else if (ready_ && !input_.lamp && model_.EffectiveSkeleton().family == presenter::Skeleton::kRandom &&
             (!snapshot_->radial || (!snapshot_->radial_initialized && display_.profile != InspectorProfile::kFiber))) {
    work = Work::kRandomRadial;
  } else if (ready_ && !input_.lamp && inspector_open_ &&
             (!snapshot_->sphere ||
              (SpectralEnabled() && !snapshot_->sphere->spectral_requested && snapshot_->sphere->error == LUMICE_OK))) {
    work = Work::kSphere;
  } else if (ready_ && BandSumEnabled() && !band_complete_) {
    work = Work::kBandSum;
  } else if (pending_) {
    work = *pending_;
    pending_.reset();
  } else if (ready_ && NeedsEnrichment()) {
    work = Work::kDensityProfile;
  } else if (ready_ && !input_.lamp && display_.terrain && !terrain_complete_) {
    work = Work::kTerrain;
  } else {
    return;
  }
  ticket_ = std::make_shared<presenter::QueryTicket>();
  ticket_->sequence = revision_;
  active_work_ = work;
  worker_epoch_ = epoch_;
  worker_faces_ = ActiveFaces(input_, model_, *snapshot_);
  const auto input = input_;
  const auto model = model_;
  const auto previous = snapshot_;
  const auto ticket = ticket_;
  // Independent grazing withdrawal discards its completion, so retain the settled path status.
  if (work != Work::kGrazing && work != Work::kLampOutline) {
    status_ =
        work == Work::kBandSum ? "Computing path density (BandSum); arcs are available" : "Computing literal-path data";
  }
  const bool focus_fiber = display_.profile == InspectorProfile::kFiber;
  const bool spectral = SpectralEnabled();
  const bool enrich_collapsed = display_.collapsed_density || spectral;
  worker_ =
      std::async(std::launch::async, [input, model, previous, ticket, work, focus_fiber, enrich_collapsed, spectral] {
        return std::make_shared<Completion>(
            Compute(input, model, previous, work, ticket, focus_fiber, enrich_collapsed, spectral));
      });
}
void AnalyzeRuntime::Poll() {
  if (!worker_.valid() || worker_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
    return;
  }
  const bool orthogonal = IndependentWork();
  const bool current = worker_epoch_ == epoch_ && !presenter::QueryTicket::ShouldStop(ticket_.get());
  try {
    const auto result = worker_.get();
    const auto live = model_.Selection().arc;
    const auto returned = result->model.Selection().arc;
    // Stop may retain produced data, but replacement may not. Boundary data is
    // cursor-independent; a TIR prefix additionally needs the unchanged intent.
    const bool stopped_boundary = cancelled_ && worker_epoch_ == epoch_ && result->work == Work::kBoundaries;
    const bool stopped_tir = cancelled_ && worker_epoch_ == epoch_ && result->revision + 1 == revision_ &&
                             (result->work == Work::kSelection || result->work == Work::kDensityProfile) && live &&
                             returned && live->curve == returned->curve && live->node == returned->node &&
                             model_.Curves().curves[live->curve].tir;
    if ((current && (orthogonal || result->revision == revision_)) || stopped_boundary || stopped_tir) {
      if (orthogonal) {
        // The worker's cursor may be obsolete; merge only its independent payload.
        snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
        if (result->work == Work::kBoundaries) {
          const auto cursor = model_.Selection();
          auto curves = model_.Curves();
          curves.boundaries = std::move(result->model.Curves().boundaries);
          curves.boundaries_attempted = true;
          for (const auto& curve : result->model.Curves().curves) {
            if (curve.tir) {
              curves.curves.push_back(curve);
            }
          }
          model_.Adopt(std::move(curves));
          RestoreSelection(model_, cursor);  // Boundary arrival never chooses a piece for the user.
        } else if (result->work == Work::kLampOutline) {
          snapshot_->lamp = std::move(result->snapshot->lamp);
        } else if (result->work == Work::kGrazing) {
          snapshot_->grazing = std::move(result->snapshot->grazing);
        } else if (result->work == Work::kBandSum) {
          snapshot_->raster = std::move(result->snapshot->raster);
          band_complete_ = true;
        } else if (result->work == Work::kSphere) {
          snapshot_->spheres[result->member_faces] = result->snapshot->sphere;
          SetActiveMember(*snapshot_, model_, snapshot_->active_member);
        } else if (result->member_faces == ActiveFaces(input_, model_, *snapshot_)) {
          snapshot_->terrain = std::move(result->snapshot->terrain);
          terrain_complete_ = true;
        }
      } else {
        const auto old_faces = ActiveFaces(input_, model_, *snapshot_);
        CopyPreferences(result->model, model_);
        model_ = std::move(result->model);
        snapshot_ = result->snapshot;
        if (old_faces != ActiveFaces(input_, model_, *snapshot_)) {
          terrain_complete_ = false;
          snapshot_->terrain.clear();
        }
        if (result->work == Work::kTrace) {
          display_.profile = InspectorProfile::kArc;
          if (model_.Selection().arc) {
            display_.profile =
                model_.Curves().curves[model_.Selection().arc->curve].layer == presenter::CurveLayer::kFiber ?
                    InspectorProfile::kFiber :
                    InspectorProfile::kArc;
          } else if (snapshot_->fiber_sky || (model_.Curves().point_query_required &&
                                              model_.EffectiveSkeleton().family != presenter::Skeleton::kRandom)) {
            display_.profile = InspectorProfile::kFiber;
          }
        }
        snapshot_->raster.requested |= BandSumEnabled();
        if (result->work == Work::kTrace) {
          ready_ = result->error == LUMICE_OK;
          snapshot_->raster.requested = BandSumEnabled();
        }
      }
      status_ = stopped_boundary || stopped_tir ?
                    "Stopped. Available boundary / current TIR Profile data retained; retry is explicit." :
                result->error == LUMICE_OK ? "Ready (finite searches; inspect coverage)" :
                                             "Query failed: C API error " + std::to_string(result->error);
      if (!cancelled_) {
        SaveCache();
      }
    }
  } catch (const std::exception& error) {
    if (current) {
      const auto result_cursor = model_.Selection();
      status_ = std::string("Query failed: ") + error.what();
      if (active_work_ == Work::kBoundaries) {
        auto curves = model_.Curves();
        curves.boundaries_attempted = true;
        model_.Adopt(std::move(curves));
        RestoreSelection(model_, result_cursor);
      } else if (active_work_ == Work::kLampOutline) {
        snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
        auto failed = std::make_shared<presenter::LampOverlay>();
        failed->incomplete = true;
        snapshot_->lamp = std::move(failed);
      } else if (active_work_ == Work::kGrazing) {
        snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
        auto failed = std::make_shared<presenter::GrazingOverlay>();
        failed->incomplete = true;
        snapshot_->grazing = std::move(failed);
      } else if (active_work_ == Work::kBandSum) {
        snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
        snapshot_->raster.error = LUMICE_ERR_UNKNOWN;
        band_complete_ = true;
      } else if (active_work_ == Work::kSphere) {
        auto sphere = std::make_shared<presenter::SphereData>();
        sphere->error = LUMICE_ERR_UNKNOWN;
        sphere->notes.push_back(status_);
        snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
        snapshot_->spheres[worker_faces_] = std::move(sphere);
        SetActiveMember(*snapshot_, model_, snapshot_->active_member);
      } else if (active_work_ == Work::kRandomRadial) {
        auto radial = std::make_shared<presenter::RandomRadialData>();
        radial->error = LUMICE_ERR_UNKNOWN;
        snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
        snapshot_->radials[worker_faces_] = radial;
        snapshot_->radial = std::move(radial);
        snapshot_->radial_initialized = true;
      } else if (active_work_ == Work::kTerrain && worker_faces_ == ActiveFaces(input_, model_, *snapshot_)) {
        terrain_complete_ = true;
      }
    }
  }
  Start();
}

AnalyzeRuntime::Completion AnalyzeRuntime::Compute(presenter::InspectorInput input, presenter::AnalyzeViewModel model,
                                                   std::shared_ptr<const InspectorSnapshot> previous, Work work,
                                                   std::shared_ptr<presenter::QueryTicket> ticket, bool focus_fiber,
                                                   bool enrich_collapsed, bool spectral) {
  Completion out;
  out.revision = ticket->sequence;
  out.work = work;
  const auto requested_selection = model.Selection();
  const bool standalone_after_trace = work == Work::kTrace && requested_selection.sky && !requested_selection.arc;
  auto next = std::make_shared<InspectorSnapshot>(*previous);
  LUMICE_AnalyzeManifold manifold{};
  out.error = input.lamp ? presenter::InspectorLampManifold(input, model, manifold) : model.Manifold(manifold);
  const auto stopped = [&] { return presenter::QueryTicket::ShouldStop(ticket.get()) != 0; };
  out.member_faces = ActiveFaces(input, model, *next);
  if (work == Work::kSphere || work == Work::kTerrain) {
    input.faces = out.member_faces;
  }
  if (work == Work::kTrace && out.error == LUMICE_OK) {
    next = std::make_shared<InspectorSnapshot>();
    presenter::CurveSet curves;
    LUMICE_AnalyzeFamilyOptions family_options{};
    LUMICE_AnalyzeCausticOptions caustic_options{};
    LUMICE_AnalyzeTraceDefaults(&family_options, &caustic_options);
    family_options.density_law = caustic_options.density_law = &input.law;
    out.error = presenter::TracePhysicalClass(input.ensemble, input.shape, input.faces, input.symmetry,
                                              input.refractive_index, input.sun.data(), manifold, curves,
                                              &family_options, &caustic_options, ticket->Control());
    if (out.error == LUMICE_OK) {
      if (standalone_after_trace) {
        presenter::QueryInspectorBoundaries(input, manifold, curves, ticket.get());
      }
      model.Adopt(std::move(curves));
      for (const int i : presenter::InspectorCurveOrder(model.Curves().curves)) {
        if (presenter::InspectorCurveSelectable(model.Curves().curves[i])) {
          model.SelectArcNode(i, 0);
          break;
        }
      }
      if (standalone_after_trace) {
        model.SelectSkyPoint(*requested_selection.sky);
      }
    }
    LUMICE_AnalyzeDecomposition decomposition{};
    if (presenter::QueryInspectorDecomposition(input, decomposition) == LUMICE_OK) {
      next->decomposition = decomposition;
    }
    const auto mesh_shape = MeshShape(input.shape);
    LUMICE_GetCrystalMesh(&mesh_shape, 0, &next->mesh);
  }
  if (input.lamp) {
    if (work == Work::kLampOutline) {
      next->lamp = std::make_shared<presenter::LampOverlay>(
          presenter::QueryInspectorLamp(input, manifold, model.Curves(), ticket.get()));
    }
    model.ClearSelection();
    out.model = std::move(model);
    out.snapshot = std::move(next);
    return out;
  }
  if (work == Work::kBoundaries) {
    auto curves = model.Curves();
    presenter::QueryInspectorBoundaries(input, manifold, curves, ticket.get());
    model.Adopt(std::move(curves));
    out.model = std::move(model);
    out.snapshot = std::move(next);
    return out;
  }
  if (work == Work::kGrazing) {
    next->grazing = std::make_shared<presenter::GrazingOverlay>(
        presenter::QueryInspectorGrazing(input, manifold, model.Curves(), ticket.get()));
    out.snapshot = std::move(next);
    return out;
  }
  if (work == Work::kBandSum && !stopped()) {
    next->raster.requested = true;
    auto error = LUMICE_OK;
    presenter::Density density;
    LUMICE_AnalyzeDensity* raw_density = nullptr;
    error = LUMICE_AnalyzeDensityCreate(&input.law, &raw_density);
    density.reset(raw_density);
    if (error == LUMICE_OK) {
      std::vector<int> indices;
      const auto pixels = InspectorSkyPixels(&indices, input.sun[2] < 0);
      const LUMICE_AnalyzeBandOptions options{ 0.85 * kPi / 180.0, 1 };
      error = next->raster.map.QueryClass(input.shape, WithoutFibers(model.Curves()).members, input.refractive_index,
                                          density.get(), input.sun, 65536, pixels, ticket->Control(), &options);
      if (error == LUMICE_OK) {
        next->raster.map.ScatterPixels(indices, InspectorRaster::kWidth * InspectorRaster::kHeight);
      }
    }
    next->raster.error = out.error = error;
  }
  const auto evaluate_section = [&](presenter::NodeSelection origin) {
    const bool refresh = !next->collapsed_origin || next->collapsed_origin->curve != origin.curve ||
                         next->collapsed_origin->node != origin.node ||
                         (spectral && next->collapsed && !next->collapsed->profile.spectral_requested);
    if (refresh) {
      auto section = std::make_shared<presenter::CollapsedSection>();
      out.error = presenter::QueryCollapsedSection(input, model.Curves(), origin.curve, origin.node, manifold, *section,
                                                   ticket.get(), spectral);
      if (out.error == LUMICE_OK) {
        next->collapsed = std::move(section);
        next->collapsed_origin = origin;
      }
    }
    return refresh;
  };
  if ((work == Work::kFiber || standalone_after_trace) && !stopped() && out.error == LUMICE_OK) {
    presenter::CurveSet fiber;
    if (model.Selection().arc && model.Curves().curves[model.Selection().arc->curve].collapsed_fiber &&
        next->collapsed_origin) {
      model.SelectArcNode(next->collapsed_origin->curve, next->collapsed_origin->node);
    }
    const auto selection = model.Selection();
    const bool collapsed_link =
        selection.arc && model.Curves().curves[selection.arc->curve].kind == LUMICE_ANALYZE_COLLAPSED_2D;
    if (collapsed_link) {
      evaluate_section(*selection.arc);
      if (out.error != LUMICE_OK || stopped()) {
        out.model = std::move(model);
        out.snapshot = std::move(next);
        return out;
      }
    }
    presenter::CurveSet point_paths;
    point_paths = WithoutFibers(model.Curves());
    point_paths.curves.clear();
    point_paths.dimension = 3;
    point_paths.point_query_required = true;
    LUMICE_AnalyzeFiberOptions fiber_options{};
    LUMICE_AnalyzeFiberDefaults(&fiber_options);
    fiber_options.density_law = &input.law;
    out.error =
        selection.arc ? model.LinkSelectedFiber(input.shape, input.refractive_index, input.sun.data(), fiber,
                                                &fiber_options, ticket->Control()) :
        selection.sky ? presenter::QuerySkyPoint(point_paths, input.shape, input.refractive_index, input.sun.data(),
                                                 *selection.sky, fiber, &fiber_options, ticket->Control()) :
                        LUMICE_ERR_INVALID_VALUE;
    if (out.error == LUMICE_OK && !stopped()) {
      // PointPayload needs the real density, never an invented flat law.
      next->point = {};
      LUMICE_AnalyzeDensity* raw_density = nullptr;
      out.error = LUMICE_AnalyzeDensityCreate(&input.law, &raw_density);
      presenter::Density density(raw_density);
      if (out.error == LUMICE_OK) {
        out.error = presenter::ProfilePointPayload(fiber, input.shape, input.refractive_index, density.get(),
                                                   input.sun.data(), next->point);
      }
      if (collapsed_link) {
        for (auto& curve : fiber.curves) {
          curve.fiber_membership = presenter::ClassifyFiberMembership(curve, manifold);
        }
      }
      auto combined = WithoutFibers(model.Curves());
      const int offset = static_cast<int>(combined.members.size());
      combined.members.insert(combined.members.end(), fiber.members.begin(), fiber.members.end());
      const auto focus = presenter::RankFiberContributions(next->point);
      const int curve_offset = static_cast<int>(combined.curves.size());
      for (auto curve : fiber.curves) {
        curve.member_index += offset;
        combined.curves.push_back(std::move(curve));
      }
      auto fiber_focus = focus.selection;
      if (collapsed_link) {
        fiber_focus.reset();
        for (const int i : presenter::InspectorCurveOrder(fiber.curves)) {
          if (presenter::InspectorCurveSelectable(fiber.curves[i])) {
            const auto& origin = model.Curves().curves[selection.arc->curve].nodes[selection.arc->node];
            fiber_focus = presenter::NodeSelection{ i, presenter::InspectorNearestPose(fiber.curves[i], origin) };
            break;
          }
        }
        if (!fiber_focus && next->collapsed && !next->collapsed->curve.nodes.empty()) {
          // Finite SO(3) discovery needs open seeds. A closed corridor still has a
          // valid Q^2 section and must remain inspectable, without a fictitious J.
          combined.curves.push_back(next->collapsed->curve);
          fiber_focus =
              presenter::NodeSelection{ static_cast<int>(fiber.curves.size()), std::max(0, next->collapsed->witness) };
        }
      } else if (focus_fiber && selection.arc) {
        // The returned hot component owns a real seed node. Keep the return address
        // separately; every linked view must now consume the same native Fiber cursor.
        for (int i = 0; i < static_cast<int>(fiber.curves.size()); ++i) {
          const auto& curve = fiber.curves[i];
          const auto& member = fiber.members[curve.member_index];
          if (member.fiber_info && member.fiber_info->hot_seed_admitted && curve.fiber_branch &&
              curve.fiber_branch->component_index == member.fiber_info->hot_component &&
              presenter::InspectorCurveSelectable(curve)) {
            const auto& origin = model.Curves().curves[selection.arc->curve].nodes[selection.arc->node];
            fiber_focus = presenter::NodeSelection{ i, presenter::InspectorNearestPose(curve, origin) };
            break;
          }
        }
      }
      model.Adopt(std::move(combined));
      RestoreSelection(model, selection);
      if (focus_fiber || !selection.arc) {
        if (fiber_focus) {
          model.SelectArcNode(curve_offset + fiber_focus->curve, fiber_focus->node);
        } else if (selection.sky) {
          model.SelectSkyPoint(*selection.sky);
        }
      }
      next->member_contributions.assign(offset, std::nullopt);
      for (int i = 0; i < static_cast<int>(fiber.members.size()); ++i) {
        for (int base = 0; base < offset; ++base) {
          if (model.Curves().members[base].faces == fiber.members[i].faces &&
              i < static_cast<int>(focus.contributions.size())) {
            next->member_contributions[base] = focus.contributions[i];
          }
        }
      }
      next->profiles.clear();
      if (collapsed_link && fiber_focus && fiber_focus->curve == static_cast<int>(fiber.curves.size())) {
        next->profiles[curve_offset + fiber_focus->curve] = next->collapsed->profile;
      }
      next->note = next->point.text;
      next->fiber_sky = out.error == LUMICE_OK ? selection.sky : std::nullopt;
    }
  }
  if (work == Work::kSphere && !stopped()) {
    auto sphere = next->sphere ?
                      std::make_shared<presenter::SphereData>(*next->sphere) :
                      std::make_shared<presenter::SphereData>(presenter::QueryInspectorSphere(input, ticket.get()));
    if (spectral && !sphere->spectral_requested) {
      presenter::QuerySphereSpectrum(input, *sphere, ticket.get());
    }
    next->sphere = std::move(sphere);
  }
  if (work == Work::kTerrain && !stopped()) {
    LUMICE_AnalyzePath* raw_path = nullptr;
    out.error = LUMICE_AnalyzePathCreate(&input.shape, input.faces.data(), static_cast<int>(input.faces.size()),
                                         input.refractive_index, &raw_path);
    presenter::Path path(raw_path);
    if (out.error == LUMICE_OK) {
      LUMICE_AnalyzeCriticalOptions options{};
      LUMICE_AnalyzeCriticalDefaults(&options);
      options.should_stop = presenter::QueryTicket::ShouldStop;
      options.stop_context = ticket.get();
      out.error = presenter::QueryTerrain(path.get(), next->terrain, &options);
    }
  }
  if (work == Work::kTerrain || work == Work::kBandSum || work == Work::kSphere) {
    out.snapshot = std::move(next);
    return out;
  }
  next->selected = {};
  next->detail_selection.reset();
  if (model.Selection().arc) {
    SetActiveMember(*next, model, model.Curves().curves[model.Selection().arc->curve].member_index);
  }
  auto active_input = input;
  active_input.faces = ActiveFaces(input, model, *next);
  if (!next->decomposition || active_input.faces != out.member_faces) {
    next->decomposition.reset();
    LUMICE_AnalyzeDecomposition decomposition{};
    if (presenter::QueryInspectorDecomposition(active_input, decomposition) == LUMICE_OK) {
      next->decomposition = decomposition;
    }
  }
  if (work == Work::kRandomRadial && focus_fiber) {
    next->radial =
        std::make_shared<presenter::RandomRadialData>(presenter::QueryRandomRadial(active_input, ticket.get()));
    next->radials[active_input.faces] = next->radial;
    out.error = next->radial->error;
    next->selected = previous->selected;
    next->detail_selection = previous->detail_selection;
    out.model = std::move(model);
    out.snapshot = std::move(next);
    return out;
  }
  if (model.EffectiveSkeleton().family == presenter::Skeleton::kRandom && !focus_fiber &&
      (work == Work::kRandomRadial || work == Work::kSelection)) {
    if (!next->radial) {
      next->radial =
          std::make_shared<presenter::RandomRadialData>(presenter::QueryRandomRadial(active_input, ticket.get()));
      next->radials[active_input.faces] = next->radial;
    }
    const auto& radial = *next->radial;
    out.error = radial.error;
    if (!next->radial_initialized) {
      next->radial_feature = -1;
      next->radial_bin = -1;
      for (int i = 0; i < static_cast<int>(radial.features.size()); ++i) {
        const auto& f = radial.features[i].value;
        if (f.kind == 0 || ((f.kind == 1 || f.kind == 2) && f.corridor_open)) {
          next->radial_feature = i;
          next->radial_delta_rad = f.delta_rad;
          break;
        }
      }
      if (next->radial_feature < 0) {
        double peak = -1;
        for (int i = 0; i < static_cast<int>(radial.bins.size()); ++i) {
          if (radial.bins[i].radiance > peak) {
            peak = radial.bins[i].radiance;
            next->radial_bin = i;
            next->radial_delta_rad = radial.bins[i].delta_center_rad;
          }
        }
      }
      next->radial_initialized = true;
    }
    double nearest = std::numeric_limits<double>::infinity();
    for (int i = 0; i < static_cast<int>(radial.bins.size()); ++i) {
      const double distance = std::abs(radial.bins[i].delta_center_rad - next->radial_delta_rad);
      if (distance < nearest) {
        nearest = distance;
        next->radial_bin = i;
      }
    }
    const auto selected = presenter::QueryRadialNode(active_input, radial, next->radial_delta_rad, next->radial_feature,
                                                     next->radial_pose, ticket.get());
    next->selected = selected.details;
    next->radial_node = selected.node;
    next->radial_sky.reset();
    model.ClearSelection();
    if (selected.node) {
      presenter::RadialPose pose;
      std::copy(std::begin(selected.node->pose), std::end(selected.node->pose), pose.begin());
      next->radial_pose = pose;
      next->radial_sky = std::array<double, 3>{ selected.node->sky[0], selected.node->sky[1], selected.node->sky[2] };
      model.SelectSkyPoint(*next->radial_sky);
    }
    out.model = std::move(model);
    out.snapshot = std::move(next);
    return out;
  }
  const auto curve_manifold = [&](int index) {
    auto result = manifold;
    if (model.Curves().curves[index].layer == presenter::CurveLayer::kFiber &&
        !model.Curves().curves[index].collapsed_fiber) {
      LUMICE_AnalyzeManifoldFamily(0, 0, &result);
    }
    return result;
  };
  const auto load_profile = [&](int index, bool spectrum = true) {
    if (!next->profiles.count(index)) {
      presenter::CurveDetails details;
      presenter::QueryCurveDetails(input, model.Curves(), index, curve_manifold(index), details, ticket.get());
      next->profiles.emplace(index, std::move(details));
    }
    auto& details = next->profiles.at(index);
    if (spectral && spectrum && !details.spectral_requested) {
      presenter::QueryCurveSpectrum(input, model.Curves(), index, curve_manifold(index), details, ticket.get());
    }
  };
  if (model.Selection().arc && !stopped() && out.error == LUMICE_OK) {
    auto selection = *model.Selection().arc;
    const auto& selected_curve = model.Curves().curves[selection.curve];
    // Initial trace, standalone Fiber discovery, or an explicit branch-default intent only.
    const bool default_cursor = work == Work::kTrace ||
                                ((work == Work::kFiber || standalone_after_trace) && !requested_selection.arc) ||
                                (previous->detail_selection && previous->detail_selection->curve == selection.curve &&
                                 previous->detail_selection->node == -1);
    if (default_cursor && selected_curve.coverage.closed) {
      load_profile(selection.curve);
      std::vector<presenter::InspectorPlotSample> samples;
      for (int i = 0; i < static_cast<int>(selected_curve.nodes.size()); ++i) {
        const auto weight = selected_curve.collapsed_fiber && next->collapsed &&
                                    i < static_cast<int>(next->collapsed->throughput.size()) ?
                                std::optional<double>(next->collapsed->throughput[i]) :
                                std::nullopt;
        samples.push_back(
            presenter::InspectorSample(selected_curve, next->profiles.at(selection.curve), i, false, weight));
      }
      selection.node = presenter::MakeInspectorPlotLayout(selected_curve, samples, selection.node).peak;
      model.SelectArcNode(selection.curve, selection.node);
    }
  }
  if (model.Selection().arc && !stopped() && out.error == LUMICE_OK) {
    const auto selected = *model.Selection().arc;
    const auto& curve = model.Curves().curves[selected.curve];
    const bool family_fiber = curve.collapsed_fiber;
    const double coordinate = curve.nodes[selected.node].arclength;
    const auto origin = family_fiber ? *next->collapsed_origin : selected;
    if (curve.kind == LUMICE_ANALYZE_COLLAPSED_2D) {
      const bool base_profile = !family_fiber;
      load_profile(origin.curve, base_profile);
      const auto& profile = next->profiles.at(origin.curve);
      if (base_profile && enrich_collapsed &&
          (!profile.collapsed_density_complete || (spectral && !profile.collapsed_spectral_complete))) {
        out.error = presenter::QueryCollapsedLineDensity(input, model.Curves(), origin.curve, manifold,
                                                         next->profiles.at(origin.curve), ticket.get(), spectral);
      }
      const bool refresh = evaluate_section(origin);
      if (next->collapsed && out.error == LUMICE_OK) {
        if ((family_fiber && refresh) && !next->collapsed->curve.nodes.empty()) {
          auto combined = WithoutFibers(model.Curves());
          const int index = static_cast<int>(combined.curves.size());
          combined.curves.push_back(next->collapsed->curve);
          model.Adopt(std::move(combined));
          const int cursor = family_fiber ? presenter::CollapsedSectionCursor(*next->collapsed, coordinate) :
                                            std::max(0, next->collapsed->witness);
          model.SelectArcNode(index, cursor);
          next->profiles[index] = next->collapsed->profile;
        }
      }
    }
  }
  if ((work == Work::kFiber || standalone_after_trace) && !stopped() && out.error == LUMICE_OK) {
    // The selected Fiber uses native SO(3), not the restricted Arc seed manifold.
    const int index = InspectorProfileCurveIndex(model, InspectorProfile::kFiber, active_input.faces);
    if (index >= 0) {
      load_profile(index);
    }
  }
  if (model.Selection().arc && !stopped() && out.error == LUMICE_OK) {
    auto selection = *model.Selection().arc;
    const auto detail_manifold = curve_manifold(selection.curve);
    load_profile(selection.curve);
    const auto& profile = next->profiles.at(selection.curve).nodes;
    const presenter::ProfileSummary* summary =
        selection.node >= 0 && selection.node < static_cast<int>(profile.size()) && profile[selection.node].profile ?
            &*profile[selection.node].profile :
            nullptr;
    if (!stopped()) {
      next->selected =
          presenter::QueryNodeDetails(input, model.Curves(), selection.curve, selection.node, detail_manifold, summary);
      next->detail_selection = selection;
    } else if (model.Curves().curves[selection.curve].tir) {
      // A stopped current-piece query can still publish its valid completed
      // prefix, but never a previous node's expansion or contact hit targets.
      next->selected = {};
      next->selected.decomposition = next->profiles.at(selection.curve).decomposition;
      if (summary) {
        next->selected.profile = *summary;
      }
      next->detail_selection = selection;
    }
  }
  out.model = std::move(model);
  out.snapshot = std::move(next);
  return out;
}

void AnalyzeRuntime::ResetPointDerivedSnapshot() {
  snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
  snapshot_->point = {};
  snapshot_->collapsed.reset();
  snapshot_->collapsed_origin.reset();
  snapshot_->fiber_sky.reset();
  snapshot_->member_contributions.clear();
  snapshot_->note.clear();
  for (auto it = snapshot_->profiles.begin(); it != snapshot_->profiles.end();) {
    it = it->first >= static_cast<int>(model_.Curves().curves.size()) ? snapshot_->profiles.erase(it) : std::next(it);
  }
}

void AnalyzeRuntime::Apply(const InspectorEdit& edit) {
  using Kind = InspectorEdit::Kind;
  if (input_.lamp && edit.kind != Kind::kLampOutline && edit.kind != Kind::kEyeAdjacent && edit.kind != Kind::kCancel &&
      edit.kind != Kind::kRetry) {
    return;  // Lamp outlines and eye-adjacent references never acquire a Sun cursor or query.
  }
  if (edit.kind == Kind::kMember || edit.kind == Kind::kSkeleton || edit.kind == Kind::kFollow ||
      edit.kind == Kind::kSkyPoint || edit.kind == Kind::kProfile || edit.kind == Kind::kFiber ||
      edit.kind == Kind::kRetry || edit.kind == Kind::kArcNode) {
    display_.active_event = display_.hovered_event = -1;
    display_.preview_step = -1;
    const auto selected = model_.Selection().arc;
    if (edit.kind != Kind::kArcNode || !selected || selected->curve != edit.index) {
      display_.pinned_step = -1;
    }
  }
  if (edit.kind == Kind::kInfo || edit.kind == Kind::kRadialCursor) {
    display_.preview_step = -1;
    if (edit.kind == Kind::kRadialCursor) {
      display_.pinned_step = -1;
    }
  }
  const auto activate_member = [&](int member) {
    const auto old_faces = ActiveFaces(input_, model_, *snapshot_);
    snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
    SetActiveMember(*snapshot_, model_, member);
    if (old_faces != ActiveFaces(input_, model_, *snapshot_)) {
      snapshot_->selected = {};
      snapshot_->detail_selection.reset();
      snapshot_->decomposition.reset();
      snapshot_->terrain.clear();
      terrain_complete_ = false;
    }
  };
  if (edit.kind == Kind::kInfo || edit.kind == Kind::kSplit || edit.kind == Kind::kProfile) {
    crystal_press = profile_press = sphere_press = {};
    crystal_press.suppressed = profile_press.suppressed = sphere_press.suppressed = true;
  }
  switch (edit.kind) {
    case Kind::kOpticalBounds:
      display_.optical_bounds = edit.enabled;
      break;
    case Kind::kRadialCursor:
      if (model_.EffectiveSkeleton().family == presenter::Skeleton::kRandom && snapshot_->radial &&
          std::isfinite(edit.vector[0])) {
        const auto& radial = *snapshot_->radial;
        const int feature = edit.index >= 0 && edit.index < static_cast<int>(radial.features.size()) ? edit.index : -1;
        const double delta =
            feature >= 0 ? radial.features[feature].value.delta_rad : std::clamp(edit.vector[0], 0.0, kPi);
        if (display_.profile != InspectorProfile::kFiber && snapshot_->radial_initialized &&
            snapshot_->radial_feature == feature && snapshot_->radial_delta_rad == delta) {
          break;
        }
        snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
        snapshot_->radial_feature = feature;
        snapshot_->radial_delta_rad = delta;
        snapshot_->radial_initialized = true;
        snapshot_->radial_node.reset();
        snapshot_->radial_sky.reset();
        snapshot_->selected = {};
        display_.profile = InspectorProfile::kArc;
        model_.ClearSelection();
        Request(Work::kSelection);
      }
      break;
    case Kind::kArcNode: {
      const auto before = model_.Selection().arc;
      const int node = edit.node < 0 ? 0 : edit.node;
      if (model_.SelectArcNode(edit.index, node)) {
        activate_member(model_.Curves().curves[edit.index].member_index);
        if (edit.node < 0) {
          // A pending default intent is not a completed selected-node answer.
          snapshot_->detail_selection = presenter::NodeSelection{ edit.index, -1 };
        } else if (snapshot_->detail_selection && snapshot_->detail_selection->node == -1) {
          snapshot_->detail_selection.reset();
        }
        display_.profile = model_.Curves().curves[edit.index].layer == presenter::CurveLayer::kFiber ?
                               InspectorProfile::kFiber :
                               InspectorProfile::kArc;
        if (display_.profile == InspectorProfile::kArc) {
          arc_context_ = model_.Selection().arc;
        }
        if (!before || before->curve != edit.index || before->node != node || edit.node < 0 ||
            !snapshot_->detail_selection) {
          Request(display_.collapsed_density && display_.profile == InspectorProfile::kArc ? Work::kDensityProfile :
                                                                                             Work::kSelection);
        }
      }
      break;
    }
    case Kind::kMember: {
      const auto& members = model_.Curves().members;
      if (edit.index < 0 || edit.index >= static_cast<int>(members.size()) || members[edit.index].fiber_info ||
          edit.index == snapshot_->active_member) {
        break;
      }
      const auto& faces = members[edit.index].faces;
      const auto& curves = model_.Curves().curves;
      int selected = -1;
      double best = -1;
      for (int i = 0; i < static_cast<int>(curves.size()); ++i) {
        const auto& curve = curves[i];
        if (members[curve.member_index].faces != faces ||
            (curve.layer == presenter::CurveLayer::kFiber) != (display_.profile == InspectorProfile::kFiber) ||
            !presenter::InspectorCurveSelectable(curve)) {
          continue;
        }
        double score = 0;
        for (const auto& component : snapshot_->point.components) {
          if (curve.fiber_branch && component.component_index == curve.fiber_branch->component_index &&
              snapshot_->point.traces.members[component.member_index].faces == faces) {
            score = component.integral.value_or(-1);
          }
        }
        if (selected < 0 || score > best) {
          selected = i;
          best = score;
        }
      }
      activate_member(edit.index);
      if (model_.EffectiveSkeleton().family == presenter::Skeleton::kRandom &&
          display_.profile != InspectorProfile::kFiber) {
        model_.ClearSelection();
        Request(Work::kRandomRadial);
      } else if (selected >= 0) {
        auto choice = edit;
        choice.kind = Kind::kArcNode;
        choice.index = selected;
        choice.node = -1;
        Apply(choice);
      } else {
        const auto sky = model_.Selection().sky;
        model_.ClearSelection();
        if (sky) {
          model_.SelectSkyPoint(*sky);
        }
        Request(Work::kSelection);
      }
      break;
    }
    case Kind::kSkyPoint:
      display_.profile = InspectorProfile::kFiber;
      model_.Adopt(WithoutFibers(model_.Curves()));
      model_.SelectSkyPoint(edit.vector);
      ResetPointDerivedSnapshot();
      snapshot_->selected = {};
      snapshot_->detail_selection.reset();
      Request(Work::kFiber);
      break;
    case Kind::kLayer:
      model_.SetLayerVisible(static_cast<presenter::CurveLayer>(edit.index), edit.enabled);
      break;
    case Kind::kSkeleton:
    case Kind::kFollow: {
      const auto before = model_.EffectiveSkeleton();
      SaveCache();
      if (edit.kind == Kind::kFollow) {
        model_.FollowRecommendation();
      } else {
        model_.ChooseSkeleton(static_cast<presenter::Skeleton>(edit.index));
      }
      const auto after = model_.EffectiveSkeleton();
      if (!SameSkeleton(before, after)) {
        Activate();
      }
      break;
    }
    case Kind::kCollapsedDensity:
      display_.collapsed_density = edit.enabled;
      if (!worker_.valid()) {
        Start();
      }
      break;
    case Kind::kFiber:
      if (model_.Selection().arc &&
          model_.Curves().curves[model_.Selection().arc->curve].layer != presenter::CurveLayer::kFiber) {
        const auto selection = model_.Selection();
        model_.Adopt(WithoutFibers(model_.Curves()));
        RestoreSelection(model_, selection);
        ResetPointDerivedSnapshot();
        Request(Work::kFiber);
      }
      break;
    case Kind::kTerrain:
      display_.terrain = edit.enabled;
      // Orthogonal work is scheduled after trace/BandSum, without cancelling a cursor.
      if (!worker_.valid()) {
        Start();
      }
      break;
    case Kind::kInfo:
      display_.info = edit.enabled;
      break;
    case Kind::kSplit:
      for (int i = 0; i < 3; ++i) {
        if (std::isfinite(edit.vector[i])) {
          display_.splits[i] = std::clamp(edit.vector[i], 0.05, 0.95);
        }
      }
      break;
    case Kind::kCrystalFrame:
      display_.crystal_frame = std::clamp(edit.index, 0, 1);
      break;
    case Kind::kCrystalFaceLabels:
      display_.crystal_face_labels = edit.enabled;
      break;
    case Kind::kCrystalEnergy:
      display_.crystal_energy = edit.enabled;
      break;
    case Kind::kFactor:
      if (edit.index >= 0 && edit.index < 5) {
        display_.factors ^= 1u << edit.index;
      }
      break;
    case Kind::kRange:
      display_.full_range = edit.enabled;
      break;
    case Kind::kPinStep:
    case Kind::kPreviewStep: {
      const auto selection = model_.Selection().arc;
      const auto found = selection ? snapshot_->profiles.find(selection->curve) : snapshot_->profiles.end();
      const bool valid =
          selection && found != snapshot_->profiles.end() && edit.index >= 0 && edit.index < 64 &&
          presenter::InspectorStepFactorsSupported(model_.Curves().curves[selection->curve], found->second) &&
          edit.index < static_cast<int>(ActiveFaces(input_, model_, *snapshot_).size());
      if (edit.kind == Kind::kPinStep) {
        display_.pinned_step = valid && display_.pinned_step != edit.index ? edit.index : -1;
      } else {
        display_.preview_step = valid ? edit.index : -1;
      }
      break;
    }
    case Kind::kActiveEvent:
    case Kind::kHoveredEvent: {
      const auto selection = model_.Selection().arc;
      const auto found = selection ? snapshot_->profiles.find(selection->curve) : snapshot_->profiles.end();
      const bool valid = found != snapshot_->profiles.end() && edit.index >= 0 &&
                         edit.index < static_cast<int>(found->second.spectral_events.size());
      (edit.kind == Kind::kActiveEvent ? display_.active_event : display_.hovered_event) = valid ? edit.index : -1;
      break;
    }
    case Kind::kEntryGrazing:
    case Kind::kExitGrazing:
      if (edit.enabled && presenter::InspectorGrazingUnavailable(input_, model_)) {
        break;
      }
      (edit.kind == Kind::kEntryGrazing ? display_.entry_grazing : display_.exit_grazing) = edit.enabled;
      WithdrawGrazing();
      Start();
      break;
    case Kind::kCorridorWalls:
      display_.corridor_walls = edit.enabled;
      break;
    case Kind::kTirMarkers:
      display_.tir_markers = edit.enabled;
      if (!edit.enabled) {
        display_.active_event = display_.hovered_event = -1;
      }
      if (!worker_.valid()) {
        Start();
      }
      break;
    case Kind::kRgb:
      display_.rgb_transmission = edit.enabled;
      if (!edit.enabled && !display_.tir_markers) {
        display_.active_event = display_.hovered_event = -1;
      }
      if (!worker_.valid()) {
        Start();
      }
      break;
    case Kind::kProfile: {
      display_.profile = static_cast<InspectorProfile>(edit.index);
      if (display_.profile == InspectorProfile::kFiber) {
        const auto selected = model_.Selection().arc;
        if (selected && model_.Curves().curves[selected->curve].layer != presenter::CurveLayer::kFiber) {
          arc_context_ = selected;
        }
        const bool collapsed_arc = selected &&
                                   model_.Curves().curves[selected->curve].layer != presenter::CurveLayer::kFiber &&
                                   model_.Curves().curves[selected->curve].kind == LUMICE_ANALYZE_COLLAPSED_2D;
        // A same-sky result alone does not certify collapsed membership or the Q^2 fallback.
        // Keep those invariants in the unified linked-Fiber worker, not this reuse shortcut.
        if (!collapsed_arc && model_.Selection().sky && snapshot_->fiber_sky == model_.Selection().sky) {
          // Reuse only the Fiber of this exact sky point, not an older point's branches.
          const auto& curves = model_.Curves().curves;
          const auto faces = ActiveFaces(input_, model_, *snapshot_);
          for (const int i : presenter::InspectorCurveOrder(curves)) {
            if (curves[i].layer == presenter::CurveLayer::kFiber &&
                model_.Curves().members[curves[i].member_index].faces == faces &&
                presenter::InspectorCurveSelectable(curves[i])) {
              auto choice = edit;
              choice.kind = Kind::kArcNode;
              choice.index = i;
              choice.node = -1;
              Apply(choice);
              break;
            }
          }
        } else {
          auto query = edit;
          query.kind = Kind::kFiber;
          Apply(query);
        }
      } else if (model_.EffectiveSkeleton().family == presenter::Skeleton::kRandom) {
        snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
        snapshot_->radial_node.reset();
        model_.ClearSelection();
        Request(Work::kSelection);
      } else {
        const auto faces = ActiveFaces(input_, model_, *snapshot_);
        const int fallback = InspectorProfileCurveIndex(model_, InspectorProfile::kArc, faces);
        const auto& curves = model_.Curves().curves;
        const bool retained = arc_context_ && arc_context_->curve < static_cast<int>(curves.size());
        if (retained || fallback >= 0) {
          auto choice = edit;
          choice.kind = Kind::kArcNode;
          choice.index = retained ? arc_context_->curve : fallback;
          choice.node = retained ? arc_context_->node : 0;
          Apply(choice);
          // Returning during a pending sky query must also fence its automatic Fiber focus.
          if (pending_ == Work::kFiber || (active_work_ == Work::kFiber && Busy())) {
            Request(Work::kSelection);
          }
        }
      }
      break;
    }
    case Kind::kLampOutline:
      display_.lamp_outline = edit.enabled;
      WithdrawGrazing();
      Start();
      break;
    case Kind::kEyeAdjacent:
      display_.eye_adjacent = edit.enabled && presenter::InspectorEyeAdjacentAvailable(input_);
      break;
    case Kind::kBlur:
      display_.blur = edit.enabled;
      break;
    case Kind::kChromatic:
      display_.chromatic = edit.enabled;
      break;
    case Kind::kOrbit:
    case Kind::kZoom:
    case Kind::kResetCamera: {
      components::ObjectOrbitEdit orbit;
      if (edit.kind == Kind::kOrbit) {
        orbit = { components::ObjectOrbitEdit::Kind::kDrag, edit.vector[0], edit.vector[1] };
      } else if (edit.kind == Kind::kZoom) {
        orbit.kind = components::ObjectOrbitEdit::Kind::kZoom;
        orbit.zoom_factor = edit.vector[0];
      } else {
        orbit.kind = components::ObjectOrbitEdit::Kind::kReset;
      }
      const auto view =
          components::ApplyObjectOrbit({ display_.camera_yaw, display_.camera_pitch, display_.camera_zoom }, orbit);
      display_.camera_yaw = view.yaw;
      display_.camera_pitch = view.pitch;
      display_.camera_zoom = view.zoom;
      break;
    }
    case Kind::kSphereContours:
      display_.sphere_contours = edit.enabled;
      break;
    case Kind::kSphereTir:
      display_.sphere_tir = edit.enabled;
      break;
    case Kind::kSkyMap:
      display_.sky_map = edit.enabled;
      sphere_press.suppressed |= !sphere_press.action.empty();
      sphere_press.action.clear();
      SetBandSumEnabled(band_sum_enabled_);
      break;
    case Kind::kSphereTrajectory:
      display_.sphere_trajectory = edit.enabled;
      break;
    case Kind::kSphereOrbit:
    case Kind::kSphereZoom:
    case Kind::kSphereReset: {
      components::ObjectOrbitEdit orbit;
      if (edit.kind == Kind::kSphereOrbit) {
        orbit = { components::ObjectOrbitEdit::Kind::kDrag, edit.vector[0], edit.vector[1] };
      } else if (edit.kind == Kind::kSphereZoom) {
        orbit.kind = components::ObjectOrbitEdit::Kind::kZoom;
        orbit.zoom_factor = edit.vector[0];
      }
      // Reset to the path-derived frame, not ObjectOrbit's crystal camera default.
      const auto view =
          edit.kind == Kind::kSphereReset ?
              components::ObjectOrbitView{ 0, 0, 1 } :
              components::ApplyObjectOrbit({ display_.sphere_yaw, display_.sphere_pitch, display_.sphere_zoom }, orbit);
      display_.sphere_yaw = view.yaw;
      display_.sphere_pitch = view.pitch;
      display_.sphere_zoom = view.zoom;
      break;
    }
    case Kind::kCancel:
      Cancel();
      break;
    case Kind::kRetry:
      Request(Work::kTrace);
      break;
    case Kind::kNone:
      break;
  }
}

}  // namespace lumice::gui
