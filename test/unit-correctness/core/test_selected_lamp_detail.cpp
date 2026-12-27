#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "core/selected_lamp_detail.hpp"
#include "support/lamp_contribution_reference.hpp"

namespace {
namespace ref = lumice::test::lamp_reference;
namespace dv = lumice::divergent;
using Status = lumice::SelectedLampDetailStatus;
using Key = std::array<float, 13>;

lumice::SceneConfig DetailScene() {
  return nlohmann::json::parse(R"({"crystal":[{"id":7,"type":"prism","shape":{"height":1},
    "axis":{"zenith":{"type":"uniform","mean":90,"std":180}}}],"filter":[],"render":[],
    "scene":{"ray_num":1024,"max_hits":8,"light_source":{"type":"lamp","altitude":15,
    "azimuth":27,"distance":20,"radius":0,"range":0,"extinction":0,
    "spectrum":[{"wavelength":450.2,"weight":0.7},{"wavelength":550.2,"weight":1.3},
                {"wavelength":650.2,"weight":0.4}]},
    "scattering":[{"prob":0,"entries":[{"crystal":7,"proportion":1},
                                           {"crystal":7,"proportion":3}]}]}})")
      .get<lumice::ConfigManager>()
      .scene_;
}
lumice::SelectedLampRequest DetailRequest() {
  lumice::SelectedLampRequest request;
  request.capture_id = 19;
  request.discovery_generation = 31;
  request.crystal_id = 7;
  request.representative = { 3, 5 };
  request.physical_symmetry = 7;
  request.seed = 7341;
  request.replications = 1;
  request.roots_per_replication = 1024;
  request.batch_roots = 256;
  return request;
}
Key OpticalKey(const lumice::SelectedLampOptical& o) {
  return { o.optical.u.x,  o.optical.u.y,   o.optical.u.z,   o.optical.v.x,   o.optical.v.y,
           o.optical.v.z,  o.entry_point.x, o.entry_point.y, o.entry_point.z, o.exit_point.x,
           o.exit_point.y, o.exit_point.z,  o.root_weight };
}
struct ObservedPath {
  std::vector<lumice::RaySeg> segments;
  lumice::ExitFaceSeq literal;
};
struct Observed {
  std::vector<std::map<Key, ObservedPath>> paths;
  std::vector<lumice::SimData> batches;
  size_t ambiguous_prefixes = 0;
};
void ObservePaths(void* context, const lumice::RayBuffer& history) {
  auto& observed = *static_cast<Observed*>(context);
  auto& paths = observed.paths.emplace_back();
  // The legacy hot path does not maintain prev_ray_idx_ for children. Use the
  // observed root identity and ordered recorder prefixes, never that unused
  // parent slot, to join the actual normal segments of these convex paths.
  std::map<std::pair<size_t, ref::Word>, lumice::RaySeg> interfaces;
  for (size_t i = 0; i < history.size_; ++i) {
    if (history[i].IsNormal()) {
      const auto& word = history.RecorderAt(i);
      const auto key = std::make_pair(history[i].root_ray_idx_, ref::Word(word.begin(), word.end()));
      if (!interfaces.emplace(key, history[i]).second) {
        ++observed.ambiguous_prefixes;
      }
    }
  }
  for (size_t i = 0; i < history.size_; ++i) {
    const auto& exit = history[i];
    if (!exit.IsOutgoing()) {
      continue;
    }
    const auto& root = history[exit.root_ray_idx_];
    const Key key{ root.d_[0], root.d_[1], root.d_[2], exit.d_[0], exit.d_[1], exit.d_[2], root.p_[0],
                   root.p_[1], root.p_[2], exit.p_[0], exit.p_[1], exit.p_[2], root.w_ };
    ObservedPath path;
    path.literal = history.RecorderAt(i);
    for (size_t hit = 0; hit < path.literal.size_; ++hit) {
      const ref::Word prefix(path.literal.begin(), path.literal.begin() + hit + 1);
      path.segments.push_back(interfaces.at({ exit.root_ray_idx_, prefix }));
    }
    path.segments.push_back(exit);
    paths.emplace(key, std::move(path));
  }
}
std::shared_ptr<const lumice::SelectedLampResult> CapturePaths(const lumice::SceneConfig& scene,
                                                               lumice::SelectedLampRequest request,
                                                               Observed& observed) {
  lumice::SelectedLampCollector collector(scene, request);
  auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
  auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
  lumice::Simulator simulator(input, output, request.seed);
  simulator.SetSelectedLampCollector(&collector);
  simulator.SetAnalysisChainId(true, 0);
  simulator.SetAllDataObserverForTest(ObservePaths, &observed);
  collector.BeginReplication(0, request.seed);
  lumice::SimBatch batch;
  batch.scene_ = std::make_shared<const lumice::SceneConfig>(scene);
  batch.generation_ = request.discovery_generation;
  batch.ray_num_ = request.roots_per_replication;
  batch.physics_ray_num_ = request.batch_roots;
  input->Emplace(std::move(batch));
  input->Emplace(lumice::SimBatch{});
  simulator.Run();
  while (!output->Empty()) {
    observed.batches.push_back(output->Get());
  }
  return collector.Finish();
}
ref::Vec Difference(ref::Vec a, ref::Vec b) {
  return { a[0] - b[0], a[1] - b[1], a[2] - b[2] };
}
void CheckOptics(const lumice::SelectedLampDetail& d) {
  for (size_t hit = 0; hit < d.count; ++hit) {
    const auto& c = d.crossings[hit];
    const auto normal = ref::Convert(c.normal), incoming = ref::Convert(c.incoming),
               outgoing = ref::Convert(c.outgoing);
    const double cosine = ref::Dot(incoming, normal);
    EXPECT_NEAR(ref::Norm(outgoing), 1, 4e-6);
    double fraction = 1;
    if (c.reflected) {
      for (size_t k = 0; k < 3; ++k) {
        EXPECT_NEAR(outgoing[k], incoming[k] - 2 * cosine * normal[k], 3e-6);
      }
    } else {
      const double ni = cosine < 0 ? 1 : d.optical.refractive_index;
      const double nt = cosine < 0 ? d.optical.refractive_index : 1;
      const double co = ref::Dot(outgoing, normal);
      for (size_t k = 0; k < 3; ++k) {
        EXPECT_NEAR(ni * (incoming[k] - cosine * normal[k]), nt * (outgoing[k] - co * normal[k]), 4e-6);
      }
    }
    // Independent unpolarized Fresnel, with a floating arithmetic interval at
    // the critical angle. No production optics helper supplies this oracle.
    const double ratio = cosine < 0 ? 1.0 / d.optical.refractive_index : d.optical.refractive_index;
    const double sin2 = ratio * ratio * (1 - cosine * cosine);
    if (sin2 < 1 - 2e-5) {
      const double ci = std::abs(cosine), ct = std::sqrt(1 - sin2);
      const double rs = (ratio * ci - ct) / (ratio * ci + ct);
      const double rp = (ci - ratio * ct) / (ci + ratio * ct);
      const double reflection = (rs * rs + rp * rp) / 2;
      fraction = c.reflected ? reflection : 1 - reflection;
      EXPECT_NEAR(c.outgoing_weight / c.incoming_weight, fraction, 3e-5);
    } else if (sin2 > 1 + 2e-5) {
      EXPECT_TRUE(c.reflected);
      EXPECT_FLOAT_EQ(c.outgoing_weight, c.incoming_weight);
    } else {
      const double ci = std::abs(cosine), ct = std::sqrt(std::max(0.0, 1 - sin2 + 2e-5));
      const double rs = (ratio * ci - ct) / (ratio * ci + ct);
      const double rp = (ci - ratio * ct) / (ci + ratio * ct);
      const double lower_reflection = (rs * rs + rp * rp) / 2;
      const double actual = c.outgoing_weight / c.incoming_weight;
      EXPECT_GE(actual, c.reflected ? lower_reflection - 3e-5 : 0);
      EXPECT_LE(actual, c.reflected ? 1 : 1 - lower_reflection + 3e-5);
    }
    const auto point = ref::Convert(c.point);
    bool found = false;
    for (int face = 0; face < d.geometry.body.face_cnt; ++face) {
      if (!d.geometry.body.face_present[face]) {
        continue;
      }
      const auto* p = d.geometry.body.plane_coef + 4 * face;
      const double residual = p[0] * point[0] + p[1] * point[1] + p[2] * point[2] + p[3];
      const double scale =
          std::abs(p[0] * point[0]) + std::abs(p[1] * point[1]) + std::abs(p[2] * point[2]) + std::abs(p[3]);
      EXPECT_LE(residual, scale * 2e-5);
      if (d.geometry.body.face_number[face] == c.label) {
        EXPECT_NEAR(residual, 0, scale * 2e-5);
        found = true;
      }
    }
    EXPECT_TRUE(found);
    if (hit + 1 < d.count) {
      const auto step = Difference(ref::Convert(d.crossings[hit + 1].point), point);
      const double length = ref::Dot(step, outgoing);
      EXPECT_GE(length, -2e-6);
      for (size_t k = 0; k < 3; ++k) {
        EXPECT_NEAR(step[k], length * outgoing[k], 3e-5 * std::max(1.0, ref::Norm(step)));
      }
    }
  }
}
void CheckWorld(const lumice::SelectedLampDetail& d, const lumice::LampParam& lamp) {
  const auto& p = d.event.placement;
  const auto sky = ref::Convert(p.sky), incident = ref::Convert(p.incident);
  const auto world_u = ref::Apply(p.pose, ref::Convert(d.optical.optical.u));
  const auto world_v = ref::Apply(p.pose, ref::Convert(d.optical.optical.v));
  const double scale = std::max({ double(lamp.distance_), double(p.a), double(p.b) });
  for (size_t k = 0; k < 3; ++k) {
    EXPECT_DOUBLE_EQ(d.observer[k], 0);
    EXPECT_DOUBLE_EQ(d.position[k], d.observer[k] + p.b * sky[k]);
    EXPECT_NEAR(d.source[k], d.position[k] - p.a * incident[k], 8e-6 * scale);
    EXPECT_NEAR(world_u[k], incident[k], 2e-5);
    EXPECT_NEAR(world_v[k], -sky[k], 2e-5);
    EXPECT_NEAR(d.position[k] / p.b, sky[k], 2e-7);  // Original observer projection.
  }
  const double radians = std::acos(-1.0) / 180;
  const ref::Vec center{ lamp.distance_ * std::cos(lamp.altitude_ * radians) * std::cos(lamp.azimuth_ * radians),
                         lamp.distance_ * std::cos(lamp.altitude_ * radians) * std::sin(lamp.azimuth_ * radians),
                         lamp.distance_ * std::sin(lamp.altitude_ * radians) };
  EXPECT_LE(ref::Norm(Difference(d.source, center)), lamp.radius_ + 2e-6 * lamp.distance_);
  if (lamp.beam_) {
    const auto& beam = *lamp.beam_;
    const double tilt = beam.tilt_ * radians, az = (lamp.azimuth_ + 180 - beam.azimuth_) * radians;
    const ref::Vec axis{ std::sin(tilt) * std::cos(az), std::sin(tilt) * std::sin(az), -std::cos(tilt) };
    EXPECT_GE(ref::Dot(axis, incident), std::cos(beam.half_angle_ * radians) - 2e-6);
  }
}
void CheckAll(const std::shared_ptr<const lumice::SelectedLampResult>& r, const Observed& observed) {
  ASSERT_TRUE(r->HasEstimate());
  ASSERT_GT(r->EventCount(), 0u);
  ASSERT_EQ(observed.ambiguous_prefixes, 0u);
  std::set<size_t> checked;
  for (size_t i = 0; i < r->EventCount(); ++i) {
    const auto d = lumice::InspectSelectedLamp(r, { r->RunId(), i }, { 19, 31 });
    if (d.status != Status::kReady) {
      ADD_FAILURE() << "detail refused actual event " << i << " status " << int(d.status);
      continue;
    }
    EXPECT_EQ(d.count, d.optical.literal.size_);
    EXPECT_GT(d.event.placement.weight, 0);
    EXPECT_GT(d.event.y, 0);
    EXPECT_NE(std::find(r->LegalMembers().begin(), r->LegalMembers().end(), d.optical.literal),
              r->LegalMembers().end());
    const auto& emission = observed.batches.at(d.optical.batch);
    EXPECT_FLOAT_EQ(d.event.wavelength, emission.curr_wl_);
    EXPECT_FLOAT_EQ(d.event.placement.weight, emission.outgoing_w_.at(d.event.outgoing_index));
    const auto outgoing = ref::Convert(d.outgoing);
    for (size_t k = 0; k < 3; ++k) {
      EXPECT_DOUBLE_EQ(outgoing[k], emission.outgoing_d_.at(3 * d.event.outgoing_index + k));
    }
    CheckWorld(d, *r->Scene().light_source_.lamp_);
    if (!checked.insert(d.event.optical_index).second) {
      continue;
    }
    CheckOptics(d);
    const auto path = observed.paths.at(d.optical.batch).find(OpticalKey(d.optical));
    if (path == observed.paths.at(d.optical.batch).end()) {
      ADD_FAILURE() << "missing actual optical history for event " << i;
      continue;
    }
    EXPECT_EQ(path->second.literal, d.optical.literal);
    if (path->second.segments.size() != d.count + 1) {
      ADD_FAILURE() << "incomplete actual optical history for event " << i;
      continue;
    }
    const auto& original = emission.crystals_.at(path->second.segments[0].crystal_idx_).CfGeom();
    EXPECT_TRUE(
        std::equal(std::begin(original.face_vtx), std::end(original.face_vtx), std::begin(d.geometry.body.face_vtx)));
    for (size_t hit = 0; hit < d.count; ++hit) {
      const auto& crossing = d.crossings[hit];
      const auto& before = path->second.segments[hit];
      const auto& after = path->second.segments[hit + 1];
      EXPECT_EQ(crossing.polygon, before.to_face_);
      EXPECT_FLOAT_EQ(crossing.incoming_weight, before.w_);
      EXPECT_FLOAT_EQ(crossing.outgoing_weight, after.w_);
      for (size_t k = 0; k < 3; ++k) {
        EXPECT_FLOAT_EQ(ref::Convert(crossing.point)[k], before.p_[k]);
        EXPECT_FLOAT_EQ(ref::Convert(crossing.incoming)[k], before.d_[k]);
        EXPECT_FLOAT_EQ(ref::Convert(crossing.outgoing)[k], after.d_[k]);
      }
    }
  }
}
}  // namespace

TEST(SelectedLampDetail, ActualHistoryPointFiniteRepeatedEntriesAndReusedPlacements) {
  for (const bool finite : { false, true }) {
    auto scene = DetailScene();
    auto& lamp = *scene.light_source_.lamp_;
    lamp.radius_ = finite ? .3f : 0;
    lamp.beam_ = lumice::LampBeam{ 110, 20, 17 };
    lamp.extinction_ = .01f;
    scene.ms_[0].setting_[1].filter_ = { 9, 0, lumice::FilterConfig::kFilterOut,
                                         lumice::SimpleFilterParam{ lumice::RaypathFilterParam{ { 3, 5 } } } };
    Observed observed;
    const auto r = CapturePaths(scene, DetailRequest(), observed);
    CheckAll(r, observed);
    std::set<size_t> entries;
    std::set<lumice::ExitFaceSeq, bool (*)(const lumice::ExitFaceSeq&, const lumice::ExitFaceSeq&)> members(
        [](const auto& a, const auto& b) {
          return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end());
        });
    size_t reused = 0;
    bool near_seen = false, distant = false;
    for (size_t i = 0; i < r->EventCount(); ++i) {
      const auto& e = r->EventAt(i);
      const auto& o = r->OpticalAt(e.optical_index);
      entries.insert(o.entry);
      members.insert(o.literal);
      near_seen |= e.placement.b < 6;
      distant |= e.placement.b > 14;
      if (i && e.optical_index == r->EventAt(i - 1).optical_index) {
        ++reused;
      }
      if (o.entry == 1) {
        EXPECT_FALSE(o.literal.size_ == 2 && o.literal[0] == 3 && o.literal[1] == 5);
      }
    }
    EXPECT_EQ(entries.size(), 2u);
    EXPECT_EQ(members.size(), 12u);
    EXPECT_GT(reused, 0u);
    EXPECT_TRUE(near_seen);
    EXPECT_TRUE(distant);
  }
}

TEST(SelectedLampDetail, WeakAndAsymmetricSampledGeometryMatchEveryActualInterface) {
  for (const bool asymmetric : { false, true }) {
    auto scene = DetailScene();
    scene.ms_[0].setting_.resize(1);
    scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
    scene.light_source_.lamp_->radius_ = .15f;
    auto request = DetailRequest();
    request.representative = { 3, 1, 5, 8, 2 };
    if (asymmetric) {
      scene.ms_[0].setting_[0].crystal_.param_ = nlohmann::json::parse(R"({"prism_h":1,"upper_h":0.4,"lower_h":0.2,
        "upper_wedge_angle":28,"lower_wedge_angle":35})")
                                                     .get<lumice::PyramidCrystalParam>();
      request.representative = { 3, 5 };
    }
    Observed observed;
    const auto r = CapturePaths(scene, request, observed);
    CheckAll(r, observed);
    EXPECT_EQ(r->EntryAt(0).directed, !asymmetric);
  }
}

TEST(SelectedLampDetail, IdentityScopeEvictionCancellationAndIncompleteBackingFailClosed) {
  auto scene = DetailScene();
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  auto r = lumice::RunSelectedLamp(scene, DetailRequest());
  ASSERT_GT(r->EventCount(), 0u);
  const lumice::SelectedLampIdentity id{ r->RunId(), 0 };
  const lumice::SelectedLampScope scope{ 19, 31 };
  const auto first = lumice::InspectSelectedLamp(r, id, scope);
  ASSERT_EQ(first.status, Status::kReady);
  const auto again = lumice::InspectSelectedLamp(r, id, scope);
  EXPECT_EQ(first.identity.run, again.identity.run);
  EXPECT_EQ(first.identity.event, again.identity.event);
  EXPECT_EQ(first.position, again.position);
  EXPECT_EQ(first.source, again.source);
  EXPECT_EQ(first.optical.literal, again.optical.literal);
  EXPECT_EQ(lumice::InspectSelectedLamp(r, { id.run, r->EventCount() }, scope).status, Status::kStaleIdentity);
  EXPECT_EQ(lumice::InspectSelectedLamp(r, id, { 20, 31 }).status, Status::kScopeMismatch);
  EXPECT_EQ(lumice::InspectSelectedLamp(r, id, { 19, 32 }).status, Status::kScopeMismatch);
  const auto replacement = lumice::RunSelectedLamp(scene, DetailRequest());
  EXPECT_EQ(lumice::InspectSelectedLamp(replacement, id, scope).status, Status::kStaleIdentity);
  EXPECT_EQ(lumice::InspectSelectedLamp(r, id, scope).status, Status::kReady);
  std::atomic<bool> cancelled{ true };
  const auto stopped = lumice::InspectSelectedLamp(r, id, scope, &cancelled);
  EXPECT_EQ(stopped.status, Status::kCancelled);
  EXPECT_EQ(stopped.count, 0u);
  auto limited_request = DetailRequest();
  limited_request.memory_bytes = 65536;
  const auto limited = lumice::RunSelectedLamp(scene, limited_request);
  EXPECT_EQ(limited->Status(), lumice::SelectedLampStatus::kMemoryLimit);
  const auto cancelled_run = lumice::RunSelectedLamp(scene, DetailRequest(), &cancelled);
  EXPECT_EQ(cancelled_run->Status(), lumice::SelectedLampStatus::kCancelled);
  for (const auto& unavailable : { limited, cancelled_run }) {
    const auto detail = lumice::InspectSelectedLamp(unavailable, { unavailable->RunId(), 0 }, scope);
    EXPECT_NE(detail.status, Status::kReady);
    EXPECT_EQ(detail.count, 0u);
  }
  std::weak_ptr<const lumice::SelectedLampResult> evicted = r;
  r.reset();
  EXPECT_EQ(lumice::InspectSelectedLamp(evicted, id, scope).status, Status::kUnavailable);
  EXPECT_GT(first.count, 0u);  // Returned value owns its geometry after eviction.
}

TEST(SelectedLampDetail, CorruptPoseProvenanceEndpointAndHitOverflowNeverPublishAPolyline) {
  auto scene = DetailScene();
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  const auto result = lumice::RunSelectedLamp(scene, DetailRequest());
  ASSERT_GT(result->EventCount(), 10u);
  // Deliberate backing-store faults. The allocation was constructed mutable by
  // the collector; production exposes only const ownership, with no swap input.
  auto& event = const_cast<lumice::SelectedLampEvent&>(result->EventAt(0));
  const auto original_event = event;
  auto& optical = const_cast<lumice::SelectedLampOptical&>(result->OpticalAt(event.optical_index));
  const auto original_optical = optical;
  const auto check_refusal = [&] {
    const auto d = lumice::InspectSelectedLamp(result, { result->RunId(), 0 }, { 19, 31 });
    EXPECT_EQ(d.status, Status::kInconsistent);
    EXPECT_EQ(d.count, 0u);
  };
  event.placement.pose = result->EventAt(10).placement.pose;
  check_refusal();
  event = original_event;
  event.optical_index = result->OpticalCount();
  check_refusal();
  event = original_event;
  optical.geometry = result->GeometryCount();
  check_refusal();
  optical = original_optical;
  optical.exit_point.x += .1f;
  check_refusal();
  optical = original_optical;
  optical.literal.size_ = 255;
  check_refusal();
  optical = original_optical;
  EXPECT_EQ(lumice::InspectSelectedLamp(result, { result->RunId(), 0 }, { 19, 31 }).status, Status::kReady);
}

TEST(SelectedLampDetail, LongDistanceBackscatterKeepsOriginalWorldUnitsAndOneRealReflection) {
  auto scene = DetailScene();
  scene.ms_[0].setting_.resize(1);
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  scene.light_source_.lamp_->radius_ = .15f;
  auto request = DetailRequest();
  request.representative = { 3 };
  request.roots_per_replication = 8192;
  Observed observed;
  const auto r = CapturePaths(scene, request, observed);
  CheckAll(r, observed);
  double maximum_b = 0;
  for (size_t i = 0; i < r->EventCount(); ++i) {
    maximum_b = std::max(maximum_b, double(r->EventAt(i).placement.b));
  }
  EXPECT_GT(maximum_b, 64);
}
