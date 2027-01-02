#include "gui/analyze_runtime.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <tuple>
#include <utility>

namespace lumice::gui {
namespace {
constexpr double kPi = 3.14159265358979323846;
LUMICE_CrystalShape MeshShape(const LUMICE_AnalyzeCrystal& shape) {
  LUMICE_CrystalShape out{};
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
  LUMICE_ErrorCode error = LUMICE_OK;
  std::vector<int> member_faces;
};

struct AnalyzeRuntime::QueryContext {
  presenter::InspectorInput input, active_input;
  presenter::AnalyzeViewModel model;
  std::shared_ptr<const InspectorSnapshot> previous;
  std::shared_ptr<presenter::QueryTicket> ticket;
  bool focus_fiber, enrich_collapsed, spectral;
  Completion out;
  presenter::Cursor requested_selection;
  std::shared_ptr<InspectorSnapshot> next;
  LUMICE_AnalyzeManifold manifold{};

  QueryContext(presenter::InspectorInput in, presenter::AnalyzeViewModel view,
               std::shared_ptr<const InspectorSnapshot> prior, std::shared_ptr<presenter::QueryTicket> stop, bool fiber,
               bool collapsed, bool spectrum)
      : input(std::move(in)), model(std::move(view)), previous(std::move(prior)), ticket(std::move(stop)),
        focus_fiber(fiber), enrich_collapsed(collapsed), spectral(spectrum), requested_selection(model.Selection()),
        next(std::make_shared<InspectorSnapshot>(*previous)) {
    out.revision = ticket->sequence;
    out.error = input.lamp ? presenter::InspectorLampManifold(input, model, manifold) : model.Manifold(manifold);
    out.member_faces = ActiveFaces(input, model, *next);
  }
  bool Stopped() const { return presenter::QueryTicket::ShouldStop(ticket.get()) != 0; }
  Completion Finish() {
    out.model = std::move(model);
    out.snapshot = std::move(next);
    return std::move(out);
  }
  Completion Trace() {
    const bool standalone_after_trace = requested_selection.sky && !requested_selection.arc;
    if (out.error == LUMICE_OK) {
      next = std::make_shared<InspectorSnapshot>();
      presenter::CurveSet curves;
      LUMICE_AnalyzeFamilyOptions family_options{};
      LUMICE_AnalyzeCausticOptions caustic_options{};
      LUMICE_AnalyzeTraceDefaults(&family_options, &caustic_options);
      family_options.density_law = caustic_options.density_law = &input.law;
      out.error = input.lamp ? presenter::PrepareInspectorLampPaths(input, manifold, curves) :
                               presenter::TracePhysicalClass(input.ensemble, input.shape, input.faces, input.symmetry,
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
      model.ClearSelection();
      return Finish();
    }
    return standalone_after_trace ? Fiber() : Select(true);
  }
  Completion Boundaries() {
    auto curves = model.Curves();
    presenter::QueryInspectorBoundaries(input, manifold, curves, ticket.get());
    model.Adopt(std::move(curves));
    return Finish();
  }
  Completion Grazing() {
    next->grazing = std::make_shared<presenter::GrazingOverlay>(
        presenter::QueryInspectorGrazing(input, manifold, model.Curves(), ticket.get()));
    return Finish();
  }
  Completion LampOutline() {
    next->lamp = std::make_shared<presenter::LampOverlay>(
        presenter::QueryInspectorLamp(input, manifold, model.Curves(), ticket.get()));
    model.ClearSelection();
    return Finish();
  }
  Completion BandSum() {
    if (!Stopped()) {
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
    return Finish();
  }
  bool EvaluateSection(presenter::NodeSelection origin) {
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
  }
  Completion Fiber() {
    if (!Stopped() && out.error == LUMICE_OK) {
      presenter::CurveSet fiber;
      if (model.Selection().arc && model.Curves().curves[model.Selection().arc->curve].collapsed_fiber &&
          next->collapsed_origin) {
        model.SelectArcNode(next->collapsed_origin->curve, next->collapsed_origin->node);
      }
      const auto selection = model.Selection();
      const bool collapsed_link =
          selection.arc && model.Curves().curves[selection.arc->curve].kind == LUMICE_ANALYZE_COLLAPSED_2D;
      if (collapsed_link) {
        EvaluateSection(*selection.arc);
        if (out.error != LUMICE_OK || Stopped()) {
          return Finish();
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
      if (out.error == LUMICE_OK && !Stopped()) {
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
            fiber_focus = presenter::NodeSelection{ static_cast<int>(fiber.curves.size()),
                                                    std::max(0, next->collapsed->witness) };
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
    return Select(!requested_selection.arc, true);
  }
  Completion Sphere() {
    input.faces = out.member_faces;
    if (!Stopped()) {
      auto sphere = next->sphere ?
                        std::make_shared<presenter::SphereData>(*next->sphere) :
                        std::make_shared<presenter::SphereData>(presenter::QueryInspectorSphere(input, ticket.get()));
      if (spectral && !sphere->spectral_requested) {
        presenter::QuerySphereSpectrum(input, *sphere, ticket.get());
      }
      next->sphere = std::move(sphere);
    }
    return Finish();
  }
  Completion Terrain() {
    input.faces = out.member_faces;
    if (!Stopped()) {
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
    return Finish();
  }
  void PrepareSelection() {
    next->selected = {};
    next->detail_selection.reset();
    if (model.Selection().arc) {
      SetActiveMember(*next, model, model.Curves().curves[model.Selection().arc->curve].member_index);
    }
    active_input = input;
    active_input.faces = ActiveFaces(input, model, *next);
    if (!next->decomposition || active_input.faces != out.member_faces) {
      next->decomposition.reset();
      LUMICE_AnalyzeDecomposition decomposition{};
      if (presenter::QueryInspectorDecomposition(active_input, decomposition) == LUMICE_OK) {
        next->decomposition = decomposition;
      }
    }
  }
  Completion RandomRadial() {
    PrepareSelection();
    return Radial();
  }
  Completion Radial() {
    if (focus_fiber) {
      next->radial =
          std::make_shared<presenter::RandomRadialData>(presenter::QueryRandomRadial(active_input, ticket.get()));
      next->radials[active_input.faces] = next->radial;
      out.error = next->radial->error;
      next->selected = previous->selected;
      next->detail_selection = previous->detail_selection;
      return Finish();
    }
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
    return Finish();
  }

  Completion DensityProfile() { return Select(false); }
  Completion Selection() {
    PrepareSelection();
    if (model.EffectiveSkeleton().family == presenter::Skeleton::kRandom && !focus_fiber) {
      return Radial();
    }
    return Profiles(false, false);
  }
  Completion Select(bool choose_default, bool load_fiber = false) {
    PrepareSelection();
    return Profiles(choose_default, load_fiber);
  }
  Completion Profiles(bool choose_default, bool load_fiber) {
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
    if (model.Selection().arc && !Stopped() && out.error == LUMICE_OK) {
      auto selection = *model.Selection().arc;
      const auto& selected_curve = model.Curves().curves[selection.curve];
      // Initial trace, standalone Fiber discovery, or an explicit branch-default intent only.
      const bool default_cursor =
          choose_default || (previous->detail_selection && previous->detail_selection->curve == selection.curve &&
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
    if (model.Selection().arc && !Stopped() && out.error == LUMICE_OK) {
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
        const bool refresh = EvaluateSection(origin);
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
    if (load_fiber && !Stopped() && out.error == LUMICE_OK) {
      // The selected Fiber uses native SO(3), not the restricted Arc seed manifold.
      const int index = InspectorProfileCurveIndex(model, InspectorProfile::kFiber, active_input.faces);
      if (index >= 0) {
        load_profile(index);
      }
    }
    if (model.Selection().arc && !Stopped() && out.error == LUMICE_OK) {
      auto selection = *model.Selection().arc;
      const auto detail_manifold = curve_manifold(selection.curve);
      load_profile(selection.curve);
      const auto& profile = next->profiles.at(selection.curve).nodes;
      const presenter::ProfileSummary* summary =
          selection.node >= 0 && selection.node < static_cast<int>(profile.size()) && profile[selection.node].profile ?
              &*profile[selection.node].profile :
              nullptr;
      if (!Stopped()) {
        next->selected = presenter::QueryNodeDetails(input, model.Curves(), selection.curve, selection.node,
                                                     detail_manifold, summary);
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
    return Finish();
  }
};

struct AnalyzeRuntime::Query {
  Work work;
  bool independent, main_view, before_pending;
  std::function<bool()> needed;
  bool withdraw = false;
  const char* status = "Computing literal-path data";
  Completion (QueryContext::*compute)();
  std::function<void(Completion&)> adopt;
  std::function<void()> fail;
  presenter::DerivedQueryNode<std::uint64_t, Completion> node;
  std::vector<int> faces;
};

bool AnalyzeRuntime::PathKey::operator==(const PathKey& other) const {
  return generation == other.generation && SameSkeleton(skeleton, other.skeleton) && SameInput(input, other.input);
}
bool AnalyzeRuntime::WorkerBusy() const {
  return active_ && active_->node.Busy();
}
const AnalyzeRuntime::Query& AnalyzeRuntime::QueryFor(Work work) const {
  return **std::find_if(queries_.begin(), queries_.end(), [work](const auto& query) { return query->work == work; });
}
AnalyzeRuntime::Query& AnalyzeRuntime::QueryFor(Work work) {
  return const_cast<Query&>(std::as_const(*this).QueryFor(work));
}

AnalyzeRuntime::AnalyzeRuntime() {
  selected_lamp_.DependsOn(path_);
  lamp_reference_.DependsOn(selected_lamp_);
  lamp_query_.DependsOn(lamp_reference_);
  lamp_density_.DependsOn(selected_lamp_);
  lamp_sample_.DependsOn(selected_lamp_);
  lamp_spatial_profile_.DependsOn(lamp_reference_);
  std::size_t index = 0;
  const auto add = [&](Work work, Completion (QueryContext::*compute)(), bool independent, bool main_view,
                       bool before_pending, std::function<bool()> needed = {},
                       std::function<void(Completion&)> adopt = {}, std::function<void()> fail = {}) -> Query& {
    auto query = std::make_unique<Query>();
    query->work = work;
    query->compute = compute;
    query->independent = independent;
    query->main_view = main_view;
    query->before_pending = before_pending;
    query->needed = std::move(needed);
    query->adopt = std::move(adopt);
    query->fail = std::move(fail);
    query->node.DependsOn(path_);
    queries_[index] = std::move(query);
    return *queries_[index++];
  };
  // Registry order is the existing scheduling priority. Compute, adoption, failure
  // and visibility rules are declared together; the host owns only the lifecycle.
  add(Work::kTrace, &QueryContext::Trace, false, true, false);
  add(
      Work::kBoundaries, &QueryContext::Boundaries, true, true, true,
      [this] { return Capabilities().has_analytic_profile && !model_.Curves().boundaries_attempted; },
      [this](Completion& result) {
        const auto cursor = model_.Selection();
        auto curves = model_.Curves();
        curves.boundaries = std::move(result.model.Curves().boundaries);
        curves.boundaries_attempted = true;
        for (const auto& curve : result.model.Curves().curves) {
          if (curve.tir) {
            curves.curves.push_back(curve);
          }
        }
        model_.Adopt(std::move(curves));
        RestoreSelection(model_, cursor);
      },
      [this] {
        const auto cursor = model_.Selection();
        auto curves = model_.Curves();
        curves.boundaries_attempted = true;
        model_.Adopt(std::move(curves));
        RestoreSelection(model_, cursor);
      });
  auto& lamp = add(
      Work::kLampOutline, &QueryContext::LampOutline, true, true, true,
      [this] { return LampWanted() && !snapshot_->lamp; },
      [this](Completion& result) { snapshot_->lamp = std::move(result.snapshot->lamp); },
      [this] {
        snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
        auto failed = std::make_shared<presenter::LampOverlay>();
        failed->incomplete = true;
        snapshot_->lamp = std::move(failed);
      });
  lamp.withdraw = true;
  lamp.status = nullptr;
  auto& grazing = add(
      Work::kGrazing, &QueryContext::Grazing, true, true, true,
      [this] { return GrazingWanted() && !snapshot_->grazing; },
      [this](Completion& result) { snapshot_->grazing = std::move(result.snapshot->grazing); },
      [this] {
        snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
        auto failed = std::make_shared<presenter::GrazingOverlay>();
        failed->incomplete = true;
        snapshot_->grazing = std::move(failed);
      });
  grazing.withdraw = true;
  grazing.status = nullptr;
  add(
      Work::kRandomRadial, &QueryContext::RandomRadial, false, true, true,
      [this] {
        return Capabilities().has_analytic_profile &&
               model_.EffectiveSkeleton().family == presenter::Skeleton::kRandom &&
               (!snapshot_->radial || (!snapshot_->radial_initialized && display_.profile != InspectorProfile::kFiber));
      },
      {},
      [this] {
        auto radial = std::make_shared<presenter::RandomRadialData>();
        radial->error = LUMICE_ERR_UNKNOWN;
        snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
        snapshot_->radials[active_->faces] = radial;
        snapshot_->radial = std::move(radial);
        snapshot_->radial_initialized = true;
      });
  add(
      Work::kSphere, &QueryContext::Sphere, true, false, true,
      [this] {
        return Capabilities().has_u_sphere && inspector_open_ &&
               (!snapshot_->sphere ||
                (SpectralEnabled() && !snapshot_->sphere->spectral_requested && snapshot_->sphere->error == LUMICE_OK));
      },
      [this](Completion& result) {
        snapshot_->spheres[result.member_faces] = result.snapshot->sphere;
        SetActiveMember(*snapshot_, model_, snapshot_->active_member);
      },
      [this] {
        auto sphere = std::make_shared<presenter::SphereData>();
        sphere->error = LUMICE_ERR_UNKNOWN;
        sphere->notes.push_back(status_);
        snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
        snapshot_->spheres[active_->faces] = std::move(sphere);
        SetActiveMember(*snapshot_, model_, snapshot_->active_member);
      });
  auto& band = add(
      Work::kBandSum, &QueryContext::BandSum, true, true, true, [this] { return BandSumEnabled() && !band_complete_; },
      [this](Completion& result) {
        snapshot_->raster = std::move(result.snapshot->raster);
        band_complete_ = true;
      },
      [this] {
        snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
        snapshot_->raster.error = LUMICE_ERR_UNKNOWN;
        band_complete_ = true;
      });
  band.status = "Computing path density (BandSum); arcs are available";
  add(Work::kSelection, &QueryContext::Selection, false, true, false);
  add(Work::kFiber, &QueryContext::Fiber, false, true, false);
  add(Work::kDensityProfile, &QueryContext::DensityProfile, false, false, false, [this] { return NeedsEnrichment(); });
  add(
      Work::kTerrain, &QueryContext::Terrain, true, false, false,
      [this] { return Capabilities().has_analytic_profile && display_.terrain && !terrain_complete_; },
      [this](Completion& result) {
        if (result.member_faces == ActiveFaces(input_, model_, *snapshot_)) {
          snapshot_->terrain = std::move(result.snapshot->terrain);
          terrain_complete_ = true;
        }
      },
      [this] {
        if (active_->faces == ActiveFaces(input_, model_, *snapshot_)) {
          terrain_complete_ = true;
        }
      });
}
void AnalyzeRuntime::RefreshPath() {
  path_.Invalidate();
  path_.SetKey({ input_, generation_, model_.EffectiveSkeleton() });
}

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
void AnalyzeRuntime::Reset(bool preserve_display) {
  path_.Reset();  // Dependency teardown cancels and joins every execution node.
  active_ = nullptr;
  pending_.reset();
  ++revision_;
  opened_ = cancelled_ = ready_ = band_complete_ = terrain_complete_ = false;
  model_ = {};
  if (input_.lamp) {
    std::swap(display_.splits, other_source_splits_);
  }
  input_ = {};
  frozen_lamp_ = {};
  lamp_slice_ = {};
  lamp_sample_index_.reset();
  density_camera = {};
  density_press = {};
  lamp_slice_.distance_scale = display_.distance_scale;
  display_.lamp_preview = lamp_cancelled_ = false;
  if (!preserve_display) {
    display_.eye_adjacent = false;
    display_.lamp_outline = true;
  }
  snapshot_ = std::make_shared<InspectorSnapshot>();
  display_.active_event = display_.hovered_event = -1;
  display_.pinned_step = display_.preview_step = -1;
  arc_context_.reset();
  crystal_press = profile_press = sphere_press = {};
  distance_brush = {};
  status_ = "No path. Open a literal path to inspect it.";
}
void AnalyzeRuntime::SaveCache() {
  if (!ready_ || pending_ || (WorkerBusy() && active_->node.WorkerCurrent() && !active_->independent)) {
    return;
  }
  path_.Publish(std::make_shared<CacheEntry>(CacheEntry{
      model_, snapshot_, band_complete_, terrain_complete_, display_.profile,
      status_.rfind("Query failed:", 0) == 0 ? status_ : "Ready (cached; finite searches; inspect coverage)" }));
}
void AnalyzeRuntime::Activate() {
  RefreshPath();
  ++revision_;
  pending_.reset();
  cancelled_ = lamp_cancelled_ = ready_ = band_complete_ = terrain_complete_ = false;
  model_.Adopt({});
  snapshot_ = std::make_shared<InspectorSnapshot>();
  display_.active_event = display_.hovered_event = -1;
  display_.pinned_step = display_.preview_step = -1;
  arc_context_.reset();
  crystal_press = profile_press = sphere_press = {};
  distance_brush = {};
  display_.sphere_yaw = display_.sphere_pitch = 0;
  display_.sphere_zoom = 1;
  if (const auto& found = path_.Value()) {
    auto restored = found->model;
    CopyPreferences(restored, model_);
    model_ = std::move(restored);
    snapshot_ = found->snapshot;
    band_complete_ = found->band_complete;
    terrain_complete_ = found->terrain_complete;
    display_.profile = found->profile;
    status_ = found->status;
    ready_ = true;
  } else {
    pending_ = Work::kTrace;
    status_ = "Query pending";
  }
  SetBandSumEnabled(band_sum_enabled_);
}
void AnalyzeRuntime::Open(presenter::InspectorInput input, std::uint64_t generation,
                          presenter::FrozenLampScene frozen_lamp) {
  if (!input.lamp) {
    frozen_lamp = {};
  }
  if (opened_ && !cancelled_ && generation == generation_ && SameInput(input_, input) && frozen_lamp_ == frozen_lamp) {
    return;
  }
  PickLampSample(std::nullopt);
  SaveCache();
  if (generation != generation_) {
    path_.ClearCache();
  }
  const bool source_changed = input_.lamp.has_value() != input.lamp.has_value();
  if (!opened_ || generation != generation_ || !SameInput(input_, input) || !(frozen_lamp_ == frozen_lamp)) {
    lamp_slice_.planes.clear();
    density_camera = {};
    density_press = {};
  }
  input_ = std::move(input);
  frozen_lamp_ = std::move(frozen_lamp);
  if (source_changed) {
    std::swap(display_.splits, other_source_splits_);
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
    distance_brush = {};
    density_press = {};
    display_.preview_step = -1;
  }
  WithdrawGrazing();
  if (!open && (!main_sky_open_ || !display_.lamp_preview)) {
    selected_lamp_.Invalidate();
  }
  StartLampPreview();
  // Closing defers new sphere/density work unless another visible surface needs it.
  SetBandSumEnabled(band_sum_enabled_);
}
void AnalyzeRuntime::SetMainSkyOpen(bool open) {
  main_sky_open_ = open;
  if (!open && !inspector_open_) {
    selected_lamp_.Invalidate();
  }
  WithdrawGrazing();
  Start();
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
  if (WorkerBusy() && active_->withdraw && !active_->needed()) {
    active_->node.Cancel();
  }
}
bool AnalyzeRuntime::MainViewBusy() const {
  return !cancelled_ && (selected_lamp_.Busy() || LampQueryBusy() || (pending_ && QueryFor(*pending_).main_view) ||
                         (WorkerBusy() && active_->node.WorkerCurrent() && active_->main_view));
}
bool AnalyzeRuntime::LampPreviewWanted() const {
  return opened_ && !cancelled_ && !lamp_cancelled_ && (inspector_open_ || (main_sky_open_ && display_.lamp_preview)) &&
         LampPreviewEligible();
}
void AnalyzeRuntime::SetLampPreviewEnabled(bool enabled) {
  display_.lamp_preview = enabled;
  if (enabled) {
    RetryLampSample();
    return;
  }
  if (!inspector_open_) {
    selected_lamp_.Invalidate();
  }
  StartLampPreview();
}
void AnalyzeRuntime::RetryLampSample() {
  lamp_cancelled_ = false;
  StartLampPreview();
}
void AnalyzeRuntime::CancelLampPreview() {
  lamp_cancelled_ = true;
  selected_lamp_.Invalidate();
}
void AnalyzeRuntime::SetLampQuerySlice(presenter::LampQuerySlice slice) {
  if (!(lamp_slice_ == slice)) {
    if (lamp_slice_.lower_m != slice.lower_m || lamp_slice_.upper_m != slice.upper_m ||
        lamp_slice_.complement != slice.complement || !presenter::SameLampPlanes(lamp_slice_.planes, slice.planes)) {
      PickLampSample(std::nullopt);
    }
    lamp_slice_ = std::move(slice);
    lamp_query_.Invalidate();
    StartLampPreview();
  }
}
void AnalyzeRuntime::StartLampPreview() {
  if (!LampPreviewWanted()) {
    return;
  }
  if (!selected_lamp_.Value() && LampQueryBusy()) {
    return;  // Drain the old reduction/source before allocating a replacement capture.
  }
  selected_lamp_.Start({ frozen_lamp_, input_.faces }, [](const auto& key, const auto& ticket) {
    return presenter::CaptureSelectedLamp(key.frozen, key.faces, ticket->SpatialControl());
  });
  const auto source = selected_lamp_.Value();
  if (source && source->error == LUMICE_OK && source->owner) {
    // Reference identity excludes range, complement and axis. A drag cannot cancel it.
    LampReferenceKey key{ source, lamp_slice_.distance_edges_m };
    lamp_reference_.SetKey(key);
    if (!lamp_reference_.Value()) {
      if (!lamp_query_.Busy()) {
        lamp_reference_.Start(std::move(key), [](const auto& k, const auto& ticket) {
          return presenter::MakeLampPathReference(*k.source, k.edges, ticket->SpatialControl());
        });
      }
      return;
    }
    if (inspector_open_ && !lamp_density_.Value()) {
      if (!lamp_query_.Busy() && !lamp_spatial_profile_.Busy()) {
        lamp_density_.Start(source, [](const auto& capture, const auto& ticket) {
          return presenter::ReadLampSpatialDensity(*capture, ticket->SpatialControl());
        });
      }
      return;
    }
    if (!lamp_slice_.planes.empty()) {
      LampSpatialProfileKey spatial{ key, lamp_slice_.planes };
      lamp_spatial_profile_.SetKey(spatial);
      if (!lamp_spatial_profile_.Value()) {
        if (!lamp_query_.Busy()) {
          lamp_spatial_profile_.Start(std::move(spatial), [](const auto& k, const auto& ticket) {
            return presenter::MakeLampPathReference(*k.reference.source, k.reference.edges, ticket->SpatialControl(),
                                                    k.planes);
          });
        }
        return;
      }
    }
    // Reference and selected reductions share one peak allocation budget.
    // An incomplete capture still gets an honest source-incomplete reduction status.
    lamp_query_.Start({ source, lamp_slice_ }, [](const auto& key, const auto& ticket) {
      return presenter::ReduceSelectedLamp(*key.source, key.slice, ticket->SpatialControl());
    });
  }
}
void AnalyzeRuntime::PickLampSample(std::optional<std::size_t> index) {
  lamp_sample_.Invalidate();
  lamp_sample_index_.reset();
  const auto data = SpatialDensity();
  const auto source = selected_lamp_.Value();
  if (!index || !data || data->error != LUMICE_OK || data->status != LUMICE_LAMP_POINT_COMPLETE || !source ||
      !source->owner || *index >= data->points.size()) {
    return;
  }
  const auto& p = data->points[*index];
  if (!(p.y > 0) || !presenter::LampPointSelected(p, lamp_slice_)) {
    return;
  }
  lamp_sample_index_ = index;
}
void AnalyzeRuntime::PollLampPreview() {
  lamp_sample_.Poll();
  if (lamp_sample_index_) {
    const auto data = SpatialDensity();
    const auto source = selected_lamp_.Value();
    if (!data || !source || *lamp_sample_index_ >= data->points.size()) {
      PickLampSample(std::nullopt);
    } else {
      const auto& p = data->points[*lamp_sample_index_];
      lamp_sample_.Start({ source, p.run, p.event }, [](const auto& key, const auto& ticket) {
        LUMICE_SelectedLampReplay out{};
        out.status = LUMICE_LAMP_REPLAY_UNAVAILABLE;
        if (LUMICE_SelectedLampInspectEvent(key.source->owner.get(), key.run, key.event, 1, ticket->SpatialControl(),
                                            &out) != LUMICE_OK) {
          out = {};
          out.status = LUMICE_LAMP_REPLAY_UNAVAILABLE;
        }
        return out;
      });
    }
  }

  if (const auto capture = selected_lamp_.Poll();
      capture && capture->key_current && !capture->stopped && capture->error) {
    auto failed = std::make_shared<presenter::SelectedLampCapture>();
    failed->error = LUMICE_ERR_UNKNOWN;
    selected_lamp_.Publish(std::move(failed));
  }
  if (const auto reference = lamp_reference_.Poll();
      reference && reference->key_current && !reference->stopped && reference->error) {
    auto failed = std::make_shared<presenter::LampPathReference>();
    failed->error = LUMICE_ERR_UNKNOWN;
    lamp_reference_.Publish(std::move(failed));
  }
  if (const auto reduction = lamp_query_.Poll(); reduction && reduction->key_current && !reduction->stopped) {
    ++lamp_raster_revision_;  // A new slice can reuse both C handle and pixel allocation addresses.
    if (reduction->error) {
      auto failed = std::make_shared<presenter::LampPreview>();
      failed->error = LUMICE_ERR_UNKNOWN;
      lamp_query_.Publish(std::move(failed));
    }
  }
  if (const auto result = lamp_density_.Poll(); result && result->key_current && !result->stopped && result->error) {
    auto failed = std::make_shared<presenter::LampSpatialDensity>();
    failed->error = LUMICE_ERR_UNKNOWN;
    lamp_density_.Publish(std::move(failed));
  }
  if (const auto result = lamp_spatial_profile_.Poll();
      result && result->key_current && !result->stopped && result->error) {
    auto failed = std::make_shared<presenter::LampPathReference>();
    failed->error = LUMICE_ERR_UNKNOWN;
    lamp_spatial_profile_.Publish(std::move(failed));
  }
  // Release stale completion owners before a replacement capture can allocate.
  StartLampPreview();
}
presenter::SkyRasterLayer AnalyzeRuntime::PathRaster() const {
  if (input_.lamp) {
    auto layer = display_.lamp_preview && LampPreviewWanted() && lamp_query_.Value() ? lamp_query_.Value()->Layer() :
                                                                                       presenter::SkyRasterLayer{};
    if (!display_.lamp_preview_auto) {
      const auto reference = lamp_reference_.Value();
      layer.normalization_max = reference && std::isfinite(reference->sky_max_per_sr) ? reference->sky_max_per_sr : 0;
    }
    layer.revision = lamp_raster_revision_;
    return layer;
  }
  return snapshot_->raster.Layer();
}
std::string AnalyzeRuntime::LampGeometryStatus() const {
  const std::string query = cancelled_ ?
                                (PathQueryBusy() ? "Path query stopping (draining). " : "Path query stopped. ") :
                            pending_                               ? "Path query queued. " :
                            WorkerBusy()                           ? "Path query running. " :
                            status_.rfind("Query failed:", 0) == 0 ? "Path " + status_ + ". " :
                                                                     "Path query settled. ";
  const auto outline_status = [&]() -> std::string {
    const auto reason = presenter::InspectorLampUnavailable(input_, model_);
    if (reason) {
      return std::string("Outline unavailable: ") + reason;
    }
    const auto& outline = snapshot_->lamp;
    if (!outline) {
      return cancelled_               ? "Outline unsearched / stopped." :
             !display_.lamp_outline   ? "Outline hidden / not requested." :
             pending_ || WorkerBusy() ? "Outline pending." :
                                        "Outline not available.";
    }
    const bool error = std::any_of(outline->reports.begin(), outline->reports.end(),
                                   [](const auto& report) { return report.error != LUMICE_OK; });
    if (outline->incomplete || error) {
      return "Outline incomplete / refused; available geometry retained.";
    }
    if (outline->PartialCoverage() && !outline->lines.empty()) {
      return "Outline (partial); sampled geometry available.";
    }
    return outline->lines.empty() ? "Outline: none sampled; absence not proved." :
                                    "Outline search finished; sampled geometry, not complete coverage.";
  };
  return query + outline_status() + " MC sample is independent.";
}
std::string AnalyzeRuntime::LampPreviewStatus() const {
  const auto sample_status = [&]() -> std::string {
    if (!LampPreviewEligible()) {
      return "MC sample unavailable: select a frozen single-crystal Lamp row.";
    }
    if (cancelled_ || lamp_cancelled_) {
      return SelectedLampBusy() || LampQueryBusy() ? "MC sample stopping (draining); retry explicitly." :
                                                     "MC sample cancelled; retry explicitly.";
    }
    if (!display_.lamp_preview && !inspector_open_) {
      return "MC sample off (on demand; 32 MiB capture / 16 MiB reduction).";
    }
    if (!main_sky_open_ && !inspector_open_) {
      return "MC sample deferred: Analyze sky and Inspector closed.";
    }
    const auto& source = selected_lamp_.Value();
    if (SelectedLampBusy() || !source) {
      return "MC sample: sampling on CPU (32 MiB capture limit).";
    }
    if (source->error != LUMICE_OK) {
      return "MC sample capture failed: C API error " + std::to_string(source->error);
    }
    switch (source->summary.status) {
      case LUMICE_SELECTED_LAMP_CANCELLED:
        return "MC sample capture cancelled.";
      case LUMICE_SELECTED_LAMP_MEMORY_LIMIT:
        return "MC sample capture memory limit (32 MiB); no estimate.";
      case LUMICE_SELECTED_LAMP_UNSUPPORTED:
        return "MC sample unsupported frozen scene; no estimate.";
      case LUMICE_SELECTED_LAMP_COMPLETE:
        break;
    }
    const auto& query = lamp_query_.Value();
    if (LampQueryBusy() || !query) {
      return "MC sample: reducing sky and distance bins (16 MiB per query).";
    }
    if (query->error != LUMICE_OK) {
      return "MC sample reduction failed: C API error " + std::to_string(query->error);
    }
    switch (query->summary.status) {
      case LUMICE_LAMP_QUERY_CANCELLED:
        return "MC sample reduction cancelled.";
      case LUMICE_LAMP_QUERY_MEMORY_LIMIT:
        return "MC sample reduction memory limit (16 MiB); no estimate.";
      case LUMICE_LAMP_QUERY_COVERAGE_UNAVAILABLE:
        return "MC sample coverage unavailable for frozen ROI.";
      case LUMICE_LAMP_QUERY_SOURCE_INCOMPLETE:
        return "MC sample capture incomplete; no estimate.";
      case LUMICE_LAMP_QUERY_COMPLETE:
        break;
    }
    if (!query->summary.has_estimate) {
      return "MC sample estimate unavailable: no useful emitted exposure.";
    }
    if (!query->atlas.sky_per_sr) {
      return "MC sample: distance reduction complete; sky unavailable without whole-sky coverage (frozen ROI).";
    }
    const auto reference = lamp_reference_.Value();
    if (reference && reference->error != LUMICE_OK) {
      return "MC slice reduction complete; Distance Profile unavailable: C API error " +
             std::to_string(reference->error);
    }
    if (!DistanceProfile()) {
      return "MC slice reduction complete; Distance Profile unavailable (no usable reference bins).";
    }
    return "MC sample complete: " + std::to_string(source->summary.events) + " events; " +
           std::to_string(query->summary.attempted_roots) + " roots; Y/sr, log-relative; " +
           (source->summary.events ? "finite CPU sample, not converged coverage." :
                                     "no useful samples; coverage not established.");
  };
  return std::string("MC Path Preview ") + (display_.lamp_preview ? "visible" : "hidden") + " | " + sample_status();
}
void AnalyzeRuntime::SetBandSumEnabled(bool enabled) {
  band_sum_enabled_ = enabled;
  if (BandSumEnabled() && opened_ && !cancelled_ && !snapshot_->raster.requested) {
    snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
    snapshot_->raster.requested = true;
  }
  if (!WorkerBusy()) {
    Start();
  }
}
std::string AnalyzeRuntime::BandSumStatus() const {
  if (!Capabilities().has_sky_raster) {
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
  selected_lamp_.Invalidate();
  if (WorkerBusy()) {
    active_->node.Cancel();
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
    RefreshPath();
    ready_ = band_complete_ = terrain_complete_ = false;
  }
  // Cursor work coalesces behind orthogonal work, never cancelling/starving BandSum.
  if (WorkerBusy() && (work == Work::kTrace || !active_->independent)) {
    active_->node.Cancel();
  }
  ++revision_;
  if (!pending_ || *pending_ != Work::kTrace || work == Work::kTrace) {
    pending_ = work;
  }
  cancelled_ = false;
  status_ = "Query pending";
  if (!WorkerBusy()) {
    Start();
  }
}
bool AnalyzeRuntime::NeedsEnrichment() const {
  const auto selection = model_.Selection().arc;
  if (!Capabilities().has_analytic_profile || !selection || status_.rfind("Query failed:", 0) == 0) {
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
  StartLampPreview();
  if (!opened_ || cancelled_ || WorkerBusy()) {
    return;
  }
  Query* next = nullptr;
  const auto automatic = [&](bool before_pending) -> Query* {
    if (ready_) {
      for (const auto& query : queries_) {
        if (query->before_pending == before_pending && query->needed && query->needed()) {
          return query.get();
        }
      }
    }
    return nullptr;
  };
  if (pending_ == Work::kTrace) {
    next = &QueryFor(*pending_);
    pending_.reset();
  } else if ((next = automatic(true))) {
    // Independent path work precedes coalesced cursor intent.
  } else if (pending_) {
    next = &QueryFor(*pending_);
    pending_.reset();
  } else {
    next = automatic(false);
  }
  if (!next) {
    return;
  }
  active_ = next;
  active_->faces = ActiveFaces(input_, model_, *snapshot_);
  const auto input = input_;
  const auto model = model_;
  const auto previous = snapshot_;
  if (active_->status) {
    status_ = active_->status;
  }
  const bool focus_fiber = display_.profile == InspectorProfile::kFiber;
  const bool spectral = SpectralEnabled();
  const bool enrich_collapsed = display_.collapsed_density || spectral;
  const auto compute = active_->compute;
  active_->node.Start(
      revision_,
      [input, model, previous, compute, focus_fiber, enrich_collapsed, spectral](const auto&, const auto& ticket) {
        QueryContext context(input, model, previous, ticket, focus_fiber, enrich_collapsed, spectral);
        return (context.*compute)();
      },
      revision_);
}

void AnalyzeRuntime::Poll() {
  PollLampPreview();
  if (!WorkerBusy()) {
    return;
  }
  const auto completed = active_->node.Poll();
  if (!completed) {
    return;
  }
  const bool orthogonal = active_->independent;
  const bool current = completed->key_current && !completed->stopped;
  try {
    if (completed->error) {
      std::rethrow_exception(completed->error);
    }
    const auto& result = completed->result;
    const auto live = model_.Selection().arc;
    const auto returned = result->model.Selection().arc;
    // Stop may retain produced data, but replacement may not. Boundary data is
    // cursor-independent; a TIR prefix additionally needs the unchanged intent.
    const bool stopped_boundary = cancelled_ && completed->key_current && active_->work == Work::kBoundaries;
    const bool stopped_tir = cancelled_ && completed->key_current && result->revision + 1 == revision_ &&
                             (active_->work == Work::kSelection || active_->work == Work::kDensityProfile) && live &&
                             returned && live->curve == returned->curve && live->node == returned->node &&
                             model_.Curves().curves[live->curve].tir;
    if ((current && (orthogonal || result->revision == revision_)) || stopped_boundary || stopped_tir) {
      if (orthogonal) {
        // The worker's cursor may be obsolete; merge only its independent payload.
        snapshot_ = std::make_shared<InspectorSnapshot>(*snapshot_);
        active_->adopt(*result);
      } else {
        const auto old_faces = ActiveFaces(input_, model_, *snapshot_);
        CopyPreferences(result->model, model_);
        model_ = std::move(result->model);
        snapshot_ = result->snapshot;
        if (old_faces != ActiveFaces(input_, model_, *snapshot_)) {
          terrain_complete_ = false;
          snapshot_->terrain.clear();
        }
        if (active_->work == Work::kTrace) {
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
        if (active_->work == Work::kTrace) {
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
      status_ = std::string("Query failed: ") + error.what();
      if (active_->fail) {
        active_->fail();
      }
    }
  }
  Start();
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
  if (!Capabilities().Allows(edit.kind)) {
    return;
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
    distance_brush = {};
    crystal_press.suppressed = profile_press.suppressed = sphere_press.suppressed = true;
  }
  switch (edit.kind) {
    case Kind::kSpatialBox: {
      auto slice = lamp_slice_;
      slice.planes = edit.planes;
      SetLampQuerySlice(std::move(slice));
      break;
    }
    case Kind::kSpatialClear: {
      auto slice = lamp_slice_;
      slice.planes.clear();
      SetLampQuerySlice(std::move(slice));
      break;
    }
    case Kind::kDistanceBrush:
      SetLampQuerySlice(presenter::BrushLampDistance(lamp_slice_, edit.vector[0], edit.vector[1]));
      break;
    case Kind::kDistanceReset:
      SetLampQuerySlice(presenter::ResetLampDistanceBrush(lamp_slice_));
      break;
    case Kind::kDistanceComplement:
      SetLampQuerySlice(presenter::ComplementLampDistance(lamp_slice_, edit.enabled));
      break;
    case Kind::kDistanceScale:
      display_.distance_scale =
          edit.enabled ? presenter::LampDistanceScale::kLog : presenter::LampDistanceScale::kLinear;
      {
        auto slice = lamp_slice_;
        slice.distance_scale = display_.distance_scale;
        SetLampQuerySlice(std::move(slice));
      }
      break;
    case Kind::kLampPreviewAuto:
      display_.lamp_preview_auto = edit.enabled;
      break;
    case Kind::kLampPreview:
      SetLampPreviewEnabled(edit.enabled);
      break;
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
      if (!WorkerBusy()) {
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
      if (!WorkerBusy()) {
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
      if (!WorkerBusy()) {
        Start();
      }
      break;
    case Kind::kRgb:
      display_.rgb_transmission = edit.enabled;
      if (!edit.enabled && !display_.tir_markers) {
        display_.active_event = display_.hovered_event = -1;
      }
      if (!WorkerBusy()) {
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
          if (pending_ == Work::kFiber || (WorkerBusy() && active_->work == Work::kFiber)) {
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
      PickLampSample(std::nullopt);
      Request(Work::kTrace);
      break;
    case Kind::kLampPick:
    case Kind::kLampNext: {
      const auto data = SpatialDensity();
      PickLampSample(data ?
                         presenter::PickLampDensity(*data, lamp_slice_, density_camera, { 1, 1 }, density_eye, {}, 10,
                                                    edit.kind == Kind::kLampNext ? lamp_sample_index_ : std::nullopt) :
                         std::nullopt);
      break;
    }
    case Kind::kLampPickEvent:
      PickLampSample(static_cast<std::size_t>(edit.index));
      break;
    case Kind::kLampClear:
      PickLampSample(std::nullopt);
      break;
    case Kind::kNone:
      break;
  }
}

}  // namespace lumice::gui
