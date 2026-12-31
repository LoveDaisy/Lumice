#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <set>
#include <thread>
#include <type_traits>

#include "config/config_compare.hpp"
#include "core/color_util.hpp"
#include "core/ray_allocation.hpp"
#include "core/selected_lamp.hpp"
#include "core/trace_ops.hpp"
#include "server/raypath_histogram_consumer.hpp"
#include "support/lamp_contribution_reference.hpp"

namespace {
namespace ref = lumice::test::lamp_reference;
namespace dv = lumice::divergent;
using Json = nlohmann::json;

static_assert(!std::is_copy_constructible_v<lumice::SelectedLampCollector>);
static_assert(!std::is_copy_assignable_v<lumice::SelectedLampCollector>);
static_assert(!std::is_move_constructible_v<lumice::SelectedLampCollector>);
static_assert(!std::is_move_assignable_v<lumice::SelectedLampCollector>);

lumice::SceneConfig Scene() {
  return Json::parse(R"({"crystal":[{"id":7,"type":"prism","shape":{"height":1},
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
lumice::SelectedLampRequest Request() {
  lumice::SelectedLampRequest request;
  request.capture_id = 19;
  request.discovery_generation = 31;
  request.crystal_id = 7;
  request.representative = { 3, 5 };
  request.physical_symmetry = 7;
  request.seed = 7341;
  request.replications = 1;
  request.roots_per_replication = 1024;
  request.batch_roots = 1024;
  return request;
}
struct Captured {
  std::shared_ptr<const lumice::SelectedLampResult> selected;
  ref::Run emitted;
  std::vector<std::vector<std::array<ref::Vec, 2>>> endpoints;
  std::vector<std::vector<size_t>> root_ordinals;
};
void ObserveCapture(void* context, const lumice::RayBuffer& history) {
  auto& capture = *static_cast<Captured*>(context);
  ref::Observe(&capture.emitted, history);
  auto& points = capture.endpoints.emplace_back();
  auto& ordinals = capture.root_ordinals.emplace_back();
  std::map<size_t, size_t> counts, root_ordinals;
  for (size_t i = 0; i < history.size_; ++i) {
    if (history[i].prev_ray_idx_ == lumice::kInfSize) {
      root_ordinals[i] = counts[history[i].crystal_idx_]++;
    }
  }
  for (size_t i = 0; i < history.size_; ++i) {
    const auto& exit = history[i];
    if (exit.IsOutgoing()) {
      const auto& root = history[exit.root_ray_idx_];
      ordinals.push_back(root_ordinals.at(exit.root_ray_idx_));
      points.push_back(
          { ref::Vec{ root.p_[0], root.p_[1], root.p_[2] }, ref::Vec{ exit.p_[0], exit.p_[1], exit.p_[2] } });
    }
  }
}
// Checked consumer of the real producer seat and the SAME Simulator handoff.
// The history observer supplies an independent white-box optical cross-check.
Captured SameRun(const lumice::SceneConfig& scene, lumice::SelectedLampRequest request,
                 const std::atomic<bool>* cancel = nullptr, bool adaptive = false) {
  lumice::SelectedLampCollector collector(scene, request, cancel);
  auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
  auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
  lumice::Simulator simulator(input, output, request.seed);
  simulator.SetSelectedLampCollector(&collector);
  simulator.SetAnalysisChainId(true, 0);
  collector.BeginReplication(0, request.seed);
  Captured result;
  simulator.SetAllDataObserverForTest(ObserveCapture, &result);
  lumice::SimBatch batch;
  batch.scene_ = std::make_shared<const lumice::SceneConfig>(scene);
  if (adaptive) {
    batch.ray_alloc_online_ = std::make_shared<lumice::RayAllocationOnline>(scene);
  }
  batch.generation_ = request.discovery_generation;
  batch.ray_num_ = request.roots_per_replication;
  batch.physics_ray_num_ = request.batch_roots;
  input->Emplace(std::move(batch));
  input->Emplace(lumice::SimBatch{});
  simulator.Run();
  while (!output->Empty()) {
    result.emitted.batches.push_back(output->Get());
  }
  result.selected = collector.Finish();
  return result;
}

void CheckDistanceBounds(const lumice::SelectedLampResult& result) {
  const auto& bounds = result.DistanceBounds();
  if (result.EventCount() == 0) {
    EXPECT_TRUE(std::isnan(bounds.min_b_m));
    EXPECT_TRUE(std::isnan(bounds.max_b_m));
    EXPECT_TRUE(std::isnan(bounds.y_p01_b_m));
    EXPECT_TRUE(std::isnan(bounds.y_p99_b_m));
    return;
  }
  double minimum = INFINITY, maximum = 0;
  long double total = 0;
  double sum = 0;
  for (size_t i = 0; i < result.EventCount(); ++i) {
    const auto& event = result.EventAt(i);
    minimum = std::min(minimum, double(event.placement.b));
    maximum = std::max(maximum, double(event.placement.b));
    total += std::max(0.0, event.y);
    sum += event.y;
  }
  EXPECT_DOUBLE_EQ(bounds.min_b_m, minimum);
  EXPECT_DOUBLE_EQ(bounds.max_b_m, maximum);
  EXPECT_DOUBLE_EQ(result.SumY(), sum);
  EXPECT_LE(result.RetainedBytes() + result.EventCount() * sizeof(size_t), result.Request().memory_bytes);
  if (!(total > 0)) {
    EXPECT_TRUE(std::isnan(bounds.y_p01_b_m));
    EXPECT_TRUE(std::isnan(bounds.y_p99_b_m));
    return;
  }
  // Independent CDF inequalities, without sorting or using summary Y.
  auto check_quantile = [&](double bound, long double fraction) {
    EXPECT_GE(bound, minimum);
    EXPECT_LE(bound, maximum);
    long double below = 0, through = 0;
    bool sampled = false;
    for (size_t i = 0; i < result.EventCount(); ++i) {
      const auto& e = result.EventAt(i);
      if (e.y > 0) {
        below += e.placement.b < bound ? e.y : 0;
        through += e.placement.b <= bound ? e.y : 0;
        sampled = sampled || e.placement.b == bound;
      }
    }
    EXPECT_TRUE(sampled);
    EXPECT_LT(below / total, fraction);
    EXPECT_GE(through / total, fraction);
  };
  check_quantile(bounds.y_p01_b_m, .01L);
  check_quantile(bounds.y_p99_b_m, .99L);
}

double CheckGeometry(const lumice::SelectedLampResult& result) {
  const auto& lamp = *result.Scene().light_source_.lamp_;
  const double alt = lamp.altitude_ * std::acos(-1.0) / 180;
  const double az = lamp.azimuth_ * std::acos(-1.0) / 180;
  const ref::Vec center{ lamp.distance_ * std::cos(alt) * std::cos(az), lamp.distance_ * std::cos(alt) * std::sin(az),
                         lamp.distance_ * std::sin(alt) };
  double maximum_offset = 0;
  for (size_t i = 0; i < result.EventCount(); ++i) {
    const auto& event = result.EventAt(i);
    const auto& optical = result.OpticalAt(event.optical_index);
    const auto id = lumice::SelectedLampIdentity{ result.RunId(), i };
    const auto& p = event.placement;
    const auto closure = ref::Reconstruct(optical.optical, p);
    EXPECT_LT(closure.direction_error, 5e-5);
    const auto position = result.Position(id);
    const auto source = result.Source(id);
    ref::Vec offset{};
    const auto world_position = ref::Convert(position);
    for (size_t k = 0; k < 3; ++k) {
      EXPECT_NEAR(world_position[k], closure.position[k], std::max(1.0, std::abs(closure.position[k])) * 2e-7);
      EXPECT_NEAR(source[k], closure.source[k], std::max(1.0, std::abs(source[k])) * 3e-5);
      offset[k] = source[k] - center[k];
    }
    const double source_offset = ref::Norm(offset);
    maximum_offset = std::max(maximum_offset, source_offset);
    EXPECT_LE(source_offset, lamp.radius_ + 2e-4);
    if (lamp.range_ > 0) {
      EXPECT_LE(p.b, lamp.range_ + 1e-4);
    }
    if (lamp.z_min_) {
      EXPECT_GE(closure.position[2], *lamp.z_min_ - 1e-4);
    }
    if (lamp.z_max_) {
      EXPECT_LE(closure.position[2], *lamp.z_max_ + 1e-4);
    }
    // Independent isotropic toroid flux, including reuse and extinction.
    const double expected = ref::BandMass(optical.optical, ref::Norm(source)) / lumice::DivergentEventSampler::kReuse *
                            std::exp(-lamp.extinction_ * (p.a + p.b));
    EXPECT_NEAR(p.weight, expected, expected * 8e-5);
    EXPECT_DOUBLE_EQ(event.y, float(float(ref::Y(event.wavelength)) * p.weight));
    const auto replay = result.Replay(id);
    EXPECT_TRUE(replay.valid) << i;
    EXPECT_EQ(replay.count, optical.literal.size_);
    if (replay.count > 0) {
      const auto endpoint = ref::Convert(replay.points[replay.count - 1]);
      const auto actual_endpoint = ref::Convert(optical.exit_point);
      for (size_t k = 0; k < 3; ++k) {
        EXPECT_NEAR(endpoint[k], actual_endpoint[k], 3e-5);
      }
    }
    EXPECT_NEAR(replay.optical_weight, optical.optical.weight, optical.optical.weight * 3e-5);
    const auto actual = ref::Convert(optical.optical.v), recovered = ref::Convert(replay.outgoing);
    for (size_t k = 0; k < 3; ++k) {
      EXPECT_NEAR(actual[k], recovered[k], 3e-5);
    }
    const auto& g = result.GeometryAt(optical.geometry);
    for (size_t j = 0; j < replay.count; ++j) {
      const auto point = ref::Convert(replay.points[j]);
      bool face_found = false;
      for (int slot = 0; slot < g.body.face_cnt; ++slot) {
        const auto* plane = g.body.plane_coef + 4 * slot;
        const double residual = plane[0] * point[0] + plane[1] * point[1] + plane[2] * point[2] + plane[3];
        if (g.body.face_present[slot]) {
          EXPECT_LE(residual, 3e-5);
          if (g.body.face_number[slot] == int(optical.literal[j])) {
            EXPECT_NEAR(residual, 0, 3e-5);
            face_found = true;
          }
        }
      }
      EXPECT_TRUE(face_found);
    }
  }
  return maximum_offset;
}
}  // namespace

TEST(SelectedLamp, SameRunSpectralSharedEntriesExactMembershipAndDenominators) {
  auto scene = Scene();
  auto& second = scene.ms_[0].setting_[1].filter_;
  second = { 0, 0, lumice::FilterConfig::kFilterOut,
             lumice::SimpleFilterParam{ lumice::RaypathFilterParam{ { 3, 5 } } } };
  const auto captured = SameRun(scene, Request());
  const auto& r = *captured.selected;
  ASSERT_TRUE(r.HasEstimate());
  ASSERT_EQ(r.BatchCount(), 3u);
  ASSERT_GT(r.EventCount(), 100u);
  EXPECT_FALSE(r.CompleteRenderDecomposition());
  EXPECT_EQ(r.LegalMembers().size(), 12u);
  EXPECT_EQ(r.EntryCount(), 6u);
  double exposure = 0;
  for (size_t batch = 0; batch < r.BatchCount(); ++batch) {
    const auto& b = r.BatchAt(batch);
    const auto& data = captured.emitted.batches.at(batch);
    EXPECT_EQ(b.roots, data.root_ray_count_);
    EXPECT_DOUBLE_EQ(b.emitted_energy, data.emitted_energy_);
    EXPECT_EQ(b.wavelength, data.curr_wl_);
    EXPECT_EQ(b.replication, 0u);
    EXPECT_EQ(b.seed, Request().seed);
    exposure += data.emitted_energy_;
    EXPECT_EQ(r.EntryAt(b.entry_begin).attempts, 256u);
    EXPECT_EQ(r.EntryAt(b.entry_begin + 1).attempts, 768u);
    EXPECT_FALSE(r.EntryAt(b.entry_begin).directed);
    std::set<size_t> selected_indices;
    for (size_t i = b.event_begin; i < b.event_begin + b.event_count; ++i) {
      const auto& e = r.EventAt(i);
      const auto& o = r.OpticalAt(e.optical_index);
      EXPECT_EQ(o.batch, batch);
      EXPECT_EQ(e.wavelength, data.curr_wl_);
      EXPECT_EQ(e.placement.weight, data.outgoing_w_.at(e.outgoing_index));
      EXPECT_EQ(-e.placement.sky.x, data.outgoing_d_.at(3 * e.outgoing_index));
      EXPECT_EQ(-e.placement.sky.y, data.outgoing_d_.at(3 * e.outgoing_index + 1));
      EXPECT_EQ(-e.placement.sky.z, data.outgoing_d_.at(3 * e.outgoing_index + 2));
      EXPECT_DOUBLE_EQ(e.y, float(float(ref::Y(data.curr_wl_)) * data.outgoing_w_.at(e.outgoing_index)));
      selected_indices.insert(e.outgoing_index);
      if (o.entry == 1) {
        EXPECT_FALSE(o.literal.size_ == 2 && o.literal[0] == 3 && o.literal[1] == 5);
      }
      bool found = false;
      for (size_t raw_index = 0; raw_index < captured.emitted.events.at(batch).size(); ++raw_index) {
        const auto& raw = captured.emitted.events.at(batch)[raw_index];
        if (raw.crystal_idx == o.entry && raw.word == ref::Word(o.literal.begin(), o.literal.end()) &&
            raw.optical.u.x == o.optical.u.x && raw.optical.u.y == o.optical.u.y && raw.optical.u.z == o.optical.u.z &&
            raw.optical.weight == o.optical.weight) {
          EXPECT_EQ(raw.root_weight, o.root_weight);
          EXPECT_EQ(o.root_attempt, captured.root_ordinals.at(batch).at(raw_index));
          EXPECT_EQ(ref::Convert(o.entry_point), captured.endpoints.at(batch).at(raw_index)[0]);
          EXPECT_EQ(ref::Convert(o.exit_point), captured.endpoints.at(batch).at(raw_index)[1]);
          found = true;
          break;
        }
      }
      EXPECT_TRUE(found);
    }
    std::map<uint32_t, ref::Word> words;
    for (size_t earlier = 0; earlier <= batch; ++earlier) {
      for (const auto& word : captured.emitted.batches[earlier].chain_id_table_delta_) {
        words[word.id] = word.segment;
      }
    }
    for (size_t i = 0; i < data.outgoing_w_.size(); ++i) {
      const bool selected = ref::Contains(ref::SideMembers(), words.at(data.outgoing_chain_id_[i]));
      EXPECT_EQ(selected_indices.count(i) != 0, selected);
    }
  }
  EXPECT_DOUBLE_EQ(r.Exposure(), exposure);
  EXPECT_DOUBLE_EQ(r.EstimateY(), r.SumY() / exposure);
  EXPECT_DOUBLE_EQ(r.ReplicationY(0), r.EstimateY());
  // Selected runs have independent entry/direction streams; their seeded replay
  // is exact within that route. Render retains its own historical seed mapping.
  const auto replay = SameRun(scene, Request());
  ASSERT_EQ(replay.emitted.batches.size(), captured.emitted.batches.size());
  for (size_t i = 0; i < replay.emitted.batches.size(); ++i) {
    EXPECT_EQ(replay.emitted.batches[i].outgoing_d_, captured.emitted.batches[i].outgoing_d_);
    EXPECT_EQ(replay.emitted.batches[i].outgoing_w_, captured.emitted.batches[i].outgoing_w_);
  }
  CheckGeometry(r);
}

TEST(SelectedLamp, ActualFinitePlacementsDoNotCollapseAndPointControlDoes) {
  auto scene = Scene();
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  auto& lamp = *scene.light_source_.lamp_;
  lamp.range_ = 15;
  lamp.z_min_ = -3;
  lamp.z_max_ = 25;
  lamp.extinction_ = .01f;
  lamp.beam_ = lumice::LampBeam{ 110, 20, 17 };
  for (const bool finite : { false, true }) {
    lamp.radius_ = finite ? .3f : 0;
    const auto r = lumice::RunSelectedLamp(scene, Request());
    if (!r->HasEstimate() || r->EventCount() <= 100) {
      ADD_FAILURE() << "expected an informative completed source case";
      continue;
    }
    const auto offset = CheckGeometry(*r);
    // Point-collapse negative control: this predicate must distinguish a real
    // finite source from otherwise identical point-source production tracing.
    EXPECT_EQ(offset > .15, finite);
    ref::DistanceBudget distance;
    for (size_t i = 0; i < r->EventCount(); ++i) {
      const auto& e = r->EventAt(i);
      distance.Add(e.placement, e.y);
    }
    double mass = 0;
    for (const auto bin : distance.mass) {
      mass += bin;
    }
    EXPECT_NEAR(mass, r->SumY(), r->SumY() * 2e-14);
    EXPECT_NEAR(distance.brush + distance.complement, r->SumY(), r->SumY() * 2e-14);
  }
}

TEST(SelectedLamp, ConeMatchesDiscoveryFloatDotIncludingTiesAndComplements) {
  auto scene = Scene();
  auto request = Request();
  request.roi = { true, { -.3f, -.8f, -.5f }, .65f };
  const auto captured = SameRun(scene, request);
  const auto& r = *captured.selected;
  ASSERT_TRUE(r.HasEstimate());
  ASSERT_GT(r.EventCount(), 0u);
  lumice::RaypathRoiSpec roi;
  roi.mode_ = lumice::RaypathRoiMode::kCone;
  std::copy(request.roi.outgoing_center.begin(), request.roi.outgoing_center.end(), roi.cone_center_);
  roi.cone_radius_rad_ = request.roi.radius_rad;
  lumice::RaypathHistogramConsumer histogram(roi, lumice::BuildRaypathReduceContext(scene), 65536);
  for (const auto& data : captured.emitted.batches) {
    histogram.Consume(data);
  }
  histogram.PrepareSnapshot();
  const auto output = std::get<lumice::RaypathHistogramResult>(histogram.GetResult());
  double selected = 0;
  for (const auto& row : output.entries_) {
    if (ref::Contains(ref::SideMembers(), row.chain_[0].segment)) {
      selected += row.energy_;
    }
  }
  EXPECT_NEAR(selected, r.SumY(), selected * 2e-14);
  const auto full = lumice::RunSelectedLamp(scene, Request());
  double in = 0, out = 0;
  for (size_t i = 0; i < full->EventCount(); ++i) {
    const auto& e = full->EventAt(i);
    (r.Request().roi.Contains({ -e.placement.sky.x, -e.placement.sky.y, -e.placement.sky.z }) ? in : out) += e.y;
  }
  EXPECT_DOUBLE_EQ(in, r.SumY());
  EXPECT_NEAR(in + out, full->SumY(), full->SumY() * 2e-14);
  lumice::SelectedLampRoi boundary{ true, { 1, 0, 0 }, .5f };
  boundary.Normalize();
  const float tie = std::cos(boundary.radius_rad);
  EXPECT_TRUE(boundary.Contains({ tie, 0, 0 }));
  EXPECT_FALSE(boundary.Contains({ std::nextafter(tie, -1.f), 0, 0 }));
  EXPECT_TRUE(boundary.Contains({ std::nextafter(tie, 1.f), 0, 0 }));
}

TEST(SelectedLamp, EquivalentComplexFilterReusesDirectedProposalWithoutRenormalizing) {
  auto scene = Scene();
  scene.ms_[0].setting_.resize(1);
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  auto request = Request();
  auto& filter = scene.ms_[0].setting_[0].filter_;
  filter = { 0, 7, lumice::FilterConfig::kFilterIn,
             lumice::SimpleFilterParam{ lumice::RaypathFilterParam{ { 3, 5 } } } };
  const auto simple = lumice::RunSelectedLamp(scene, request);
  filter.param_ = lumice::ComplexFilterParam{ { { { 0, lumice::RaypathFilterParam{ { 3, 5 } } } } } };
  const auto complex = lumice::RunSelectedLamp(scene, request);
  ASSERT_TRUE(simple->HasEstimate());
  ASSERT_TRUE(complex->HasEstimate());
  EXPECT_TRUE(simple->EntryAt(0).directed);
  EXPECT_TRUE(complex->EntryAt(0).directed);
  EXPECT_GT(complex->EventCount(), 100u);
  EXPECT_EQ(simple->EventCount(), complex->EventCount());
  EXPECT_DOUBLE_EQ(simple->EstimateY(), complex->EstimateY());
  EXPECT_EQ(complex->Exposure(), 1024);
  EXPECT_LE(complex->EntryAt(0).initialized, complex->EntryAt(0).attempts);
  std::set<size_t> contributing_roots;
  for (size_t i = 0; i < complex->OpticalCount(); ++i) {
    contributing_roots.insert(complex->OpticalAt(i).root_attempt);
  }
  EXPECT_GT(contributing_roots.size(), 0u);
  EXPECT_LT(contributing_roots.size(), complex->EntryAt(0).attempts);
}

TEST(SelectedLamp, PhysicalPyramidAndLockedPoseDoNotAdoptLabelBasalMember) {
  auto scene = Scene();
  scene.ms_[0].setting_.resize(1);
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  scene.ms_[0].setting_[0].crystal_.param_ = Json::parse(R"({"prism_h":1,"upper_h":0.4,"lower_h":0.2,
    "upper_wedge_angle":28,"lower_wedge_angle":35})")
                                                 .get<lumice::PyramidCrystalParam>();
  auto request = Request();
  const auto raw = ref::Trace(scene, request.seed);
  for (const auto& optical : raw.events.front()) {
    if (optical.word.size() == 2 && optical.word[0] >= 13 && optical.word[0] <= 18 && optical.word[1] >= 3 &&
        optical.word[1] <= 8) {
      request.representative = optical.word;
      break;
    }
  }
  ASSERT_GE(request.representative[0], 13u);
  request.physical_symmetry = lumice::FilterConfig::kSymB;
  const auto result = lumice::RunSelectedLamp(scene, request);
  ASSERT_TRUE(result->HasEstimate());
  ASSERT_EQ(result->LegalMembers().size(), 1u);
  EXPECT_EQ(result->LegalMembers()[0][0], request.representative[0]);
  EXPECT_GT(result->EventCount(), 0u);
  EXPECT_FALSE(result->EntryAt(0).directed);
  const auto& c = scene.ms_[0].setting_[0].crystal_;
  lumice::RandomNumberGenerator rng(91);
  const auto crystal = lumice::MakeCrystal(rng, c.param_);
  const auto label = lumice::DeriveSymmetryGating(lumice::SymmetrySemantics::kLabel, crystal.GeomSymmetry(), c.axis_);
  const auto members = lumice::ExpandRaypathByPeriod(request.representative, 2, 0, false, label.p_retained,
                                                     label.b_applicable, 6, label.geom);
  EXPECT_TRUE(ref::Contains(
      members, { static_cast<lumice::IdType>(request.representative[0] + 10), request.representative[1] }));
  scene.ms_[0].setting_[0].crystal_.axis_.latitude_dist = { lumice::DistributionType::kNoRandom, 0, 0 };
  scene.light_source_.lamp_->radius_ = .15f;
  request.representative = { 3, 5 };
  const auto locked = lumice::RunSelectedLamp(scene, request);
  EXPECT_TRUE(locked->HasEstimate());
  EXPECT_FALSE(locked->EntryAt(0).directed);
  EXPECT_GT(locked->EventCount(), 0u);
  for (size_t i = 0; i < locked->EventCount(); ++i) {
    const auto& event = locked->EventAt(i);
    const auto& optical = locked->OpticalAt(event.optical_index);
    const auto closure = ref::Reconstruct(optical.optical, event.placement);
    EXPECT_LT(closure.direction_error, 5e-5);
    const auto source = locked->Source({ locked->RunId(), i });
    for (size_t k = 0; k < 3; ++k) {
      EXPECT_NEAR(source[k], closure.source[k], 2e-4);
    }
    EXPECT_TRUE(locked->Replay({ locked->RunId(), i }).valid);
    EXPECT_LT(event.reuse, unsigned(lumice::DivergentEventSampler::kReuse));
    EXPECT_LT(event.branch, 2u);
  }
}

TEST(SelectedLamp, EmptyUnobservedLongWordsAndGpuHaveExplicitCoverage) {
  auto scene = Scene();
  scene.max_hits_ = 64;
  auto request = Request();
  request.representative.assign(64, 3);
  request.roots_per_replication = 32;
  const auto result = lumice::RunSelectedLamp(scene, request);
  EXPECT_TRUE(result->HasEstimate());
  EXPECT_EQ(result->EventCount(), 0u);
  CheckDistanceBounds(*result);
  EXPECT_EQ(result->EstimateY(), 0);
  EXPECT_GT(result->Exposure(), 0);
  EXPECT_EQ(result->LegalMembers().front().size_, 64u);
  EXPECT_FALSE(result->CompleteRenderDecomposition());
  request.representative.push_back(3);
  EXPECT_THROW(lumice::RunSelectedLamp(scene, request), std::invalid_argument);
  request = Request();
  request.backend = lumice::BackendKind::kMetal;
  const auto gpu = lumice::RunSelectedLamp(scene, request);
  EXPECT_EQ(gpu->Status(), lumice::SelectedLampStatus::kUnsupported);
  EXPECT_FALSE(gpu->HasEstimate());
  EXPECT_TRUE(std::isnan(gpu->EstimateY()));
}

TEST(SelectedLamp, CapacityCancellationAndOldIdentityNeverPublishBiasedOrDanglingResults) {
  auto scene = Scene();
  auto request = Request();
  request.batch_roots = 128;
  request.roots_per_replication = 4096;
  request.memory_bytes = 96 * 1024;
  const auto limited = lumice::RunSelectedLamp(scene, request);
  EXPECT_EQ(limited->Status(), lumice::SelectedLampStatus::kMemoryLimit);
  EXPECT_FALSE(limited->HasEstimate());
  EXPECT_TRUE(std::isnan(limited->EstimateY()));
  EXPECT_LE(limited->UsedBytes(), limited->RetainedBytes());
  EXPECT_LE(limited->RetainedBytes(), request.memory_bytes);
  CheckDistanceBounds(*limited);
  for (size_t i = 0; i < limited->BatchCount(); ++i) {
    EXPECT_EQ(limited->BatchAt(i).roots, 128u);
  }
  request.memory_bytes = 1;
  const auto tiny = lumice::RunSelectedLamp(scene, request);
  EXPECT_EQ(tiny->Status(), lumice::SelectedLampStatus::kMemoryLimit);
  EXPECT_EQ(tiny->BatchCount(), 0u);
  std::atomic<bool> cancelled{ true };
  const auto stopped = lumice::RunSelectedLamp(scene, Request(), &cancelled);
  EXPECT_EQ(stopped->Status(), lumice::SelectedLampStatus::kCancelled);
  EXPECT_EQ(stopped->BatchCount(), 0u);
  CheckDistanceBounds(*stopped);
  cancelled = false;
  const auto old = lumice::RunSelectedLamp(scene, Request(), &cancelled);
  ASSERT_GT(old->EventCount(), 0u);
  const auto retained = old->EventAt(0).placement.b;
  const auto id = lumice::SelectedLampIdentity{ old->RunId(), 0 };
  scene.light_source_.lamp_->distance_ = 40;
  auto next_request = Request();
  next_request.discovery_generation++;
  const auto next = lumice::RunSelectedLamp(scene, next_request);
  EXPECT_NE(old->RunId(), next->RunId());
  EXPECT_EQ(next->Find(id), nullptr);
  EXPECT_FALSE(next->Replay(id).valid);
  EXPECT_EQ(old->Find(id)->placement.b, retained);
  EXPECT_EQ(old->Scene().light_source_.lamp_->distance_, 20);
  EXPECT_TRUE(old->Replay(id).valid);
}

TEST(SelectedLamp, IndependentReplicationsAgreeWhereOrdinaryAndDirectedAreInformative) {
  auto scene = Scene();
  scene.ms_[0].setting_.resize(1);
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  auto request = Request();
  request.replications = 8;
  request.roots_per_replication = 2048;
  request.batch_roots = 256;
  const auto directed = lumice::RunSelectedLamp(scene, request);
  request.sampling = lumice::SelectedLampSampling::kOrdinary;
  const auto ordinary = lumice::RunSelectedLamp(scene, request);
  ASSERT_TRUE(directed->HasEstimate());
  ASSERT_TRUE(ordinary->HasEstimate());
  EXPECT_TRUE(directed->EntryAt(0).directed);
  EXPECT_FALSE(ordinary->EntryAt(0).directed);
  std::vector<double> differences;
  std::set<uint32_t> seeds;
  for (size_t i = 0; i < ordinary->BatchCount(); ++i) {
    seeds.insert(ordinary->BatchAt(i).seed);
  }
  EXPECT_EQ(seeds.size(), request.replications);
  double mean = 0;
  for (size_t i = 0; i < request.replications; ++i) {
    const double difference = ordinary->ReplicationY(i) - directed->ReplicationY(i);
    differences.push_back(difference);
    mean += difference / request.replications;
  }
  double variance = 0;
  for (const auto difference : differences) {
    variance += (difference - mean) * (difference - mean) / (request.replications - 1);
  }
  EXPECT_GT(ordinary->SumY(), 0);
  EXPECT_GT(directed->SumY(), 0);
  EXPECT_LT(std::abs(mean), 6 * std::sqrt(variance / request.replications));
}

TEST(SelectedLamp, AdaptiveCorrectionsRemainPairedWithActualRootsAndExposure) {
  auto scene = Scene();
  scene.ray_allocation_ = lumice::SceneConfig::RayAllocationMode::kAdaptive;
  const auto captured = SameRun(scene, Request(), nullptr, true);
  const auto& r = *captured.selected;
  ASSERT_TRUE(r.HasEstimate());
  ASSERT_GT(r.EventCount(), 0u);
  for (size_t batch = 0; batch < r.BatchCount(); ++batch) {
    const auto& b = r.BatchAt(batch);
    EXPECT_DOUBLE_EQ(b.emitted_energy, captured.emitted.batches.at(batch).emitted_energy_);
    const auto& a = r.EntryAt(b.entry_begin);
    const auto& c = r.EntryAt(b.entry_begin + 1);
    EXPECT_NE(a.correction, 1);
    EXPECT_NE(c.correction, 1);
    EXPECT_EQ(a.attempts + c.attempts, b.roots);
    EXPECT_NEAR(a.attempts * a.correction + c.attempts * c.correction, b.roots, 1e-4);
  }
  CheckGeometry(r);
}

TEST(SelectedLamp, DuplicateReplicationAndUnfinishedWavelengthAreRejected) {
  auto scene = Scene();
  const auto request = Request();
  lumice::SelectedLampCollector collector(scene, request);
  collector.BeginReplication(0, request.seed);
  EXPECT_THROW(collector.BeginReplication(0, request.seed), std::invalid_argument);
  collector.BeginBatch();
  const auto incomplete = collector.Finish();
  EXPECT_EQ(incomplete->Status(), lumice::SelectedLampStatus::kCancelled);
  EXPECT_EQ(incomplete->BatchCount(), 0u);
  EXPECT_FALSE(incomplete->HasEstimate());
  EXPECT_THROW(collector.BeginBatch(), std::logic_error);
}

TEST(SelectedLamp, SealedCollectorRejectsAccessAndRetainedResultSurvives) {
  const auto scene = Scene();
  const auto request = Request();
  lumice::SelectedLampCollector collector(scene, request);
  const auto result = collector.Finish();
  EXPECT_TRUE(collector.StopRequested());
  EXPECT_THROW(collector.Scene(), std::logic_error);
  EXPECT_THROW(collector.BeginReplication(0, request.seed), std::logic_error);
  EXPECT_THROW(collector.BeginBatch(), std::logic_error);
  EXPECT_THROW(collector.AbortBatch(), std::logic_error);
  EXPECT_THROW(collector.Finish(), std::logic_error);
  EXPECT_EQ(result->Scene(), scene);
  EXPECT_EQ(result->Status(), lumice::SelectedLampStatus::kCancelled);
  EXPECT_EQ(result->BatchCount(), 0u);
}

TEST(SelectedLamp, ExplicitAbortCannotBeReusedToPublishACompleteRun) {
  const auto scene = Scene();
  const auto request = Request();
  lumice::SelectedLampCollector collector(scene, request);
  collector.BeginReplication(0, request.seed);
  collector.BeginBatch();
  collector.AbortBatch();
  EXPECT_TRUE(collector.StopRequested());
  auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
  auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
  lumice::Simulator simulator(input, output, request.seed);
  simulator.SetSelectedLampCollector(&collector);
  lumice::SimBatch batch;
  batch.scene_ = std::make_shared<const lumice::SceneConfig>(scene);
  batch.generation_ = request.discovery_generation;
  batch.ray_num_ = request.roots_per_replication;
  batch.physics_ray_num_ = request.batch_roots;
  input->Emplace(std::move(batch));
  input->Emplace(lumice::SimBatch{});
  simulator.Run();
  const auto aborted = collector.Finish();
  EXPECT_EQ(aborted->Status(), lumice::SelectedLampStatus::kCancelled);
  EXPECT_EQ(aborted->BatchCount(), 0u);
  EXPECT_EQ(aborted->EventCount(), 0u);
  EXPECT_FALSE(aborted->HasEstimate());
}

TEST(SelectedLamp, CancellationAtPublicationRollsBackTheWholeWavelengthAndRestartIsFresh) {
  const auto scene = Scene();
  auto request = Request();
  request.roots_per_replication = 8192;
  request.batch_roots = 256;
  std::atomic<bool> cancel{ false };
  lumice::SelectedLampCollector collector(scene, request, &cancel);
  collector.BeginReplication(0, request.seed);
  auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
  auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
  lumice::Simulator simulator(input, output, request.seed);
  simulator.SetSelectedLampCollector(&collector);
  simulator.SetAllDataObserverForTest(
      [](void* context, const lumice::RayBuffer&) { static_cast<std::atomic<bool>*>(context)->store(true); }, &cancel);
  lumice::SimBatch batch;
  batch.scene_ = std::make_shared<const lumice::SceneConfig>(scene);
  batch.generation_ = request.discovery_generation;
  batch.ray_num_ = request.roots_per_replication;
  batch.physics_ray_num_ = request.batch_roots;
  input->Emplace(std::move(batch));
  input->Emplace(lumice::SimBatch{});
  simulator.Run();
  const auto stopped = collector.Finish();
  EXPECT_EQ(stopped->Status(), lumice::SelectedLampStatus::kCancelled);
  EXPECT_EQ(stopped->BatchCount(), 0u);
  EXPECT_EQ(stopped->EventCount(), 0u);
  CheckDistanceBounds(*stopped);
  EXPECT_EQ(stopped->OpticalCount(), 0u);
  EXPECT_EQ(stopped->GeometryCount(), 0u);
  EXPECT_TRUE(std::isnan(stopped->EstimateY()));
  cancel = false;
  const auto restarted = lumice::RunSelectedLamp(scene, Request(), &cancel);
  EXPECT_TRUE(restarted->HasEstimate());
  EXPECT_GT(restarted->EventCount(), 0u);
  EXPECT_NE(restarted->RunId(), stopped->RunId());
}

TEST(SelectedLamp, WeakShortBudgetKeepsFailedRootsAndAllLegalMembers) {
  auto scene = Scene();
  scene.ms_[0].setting_.resize(1);
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  auto request = Request();
  request.representative = { 3, 1, 5, 8, 2 };
  request.roots_per_replication = 256;
  request.batch_roots = 256;
  const auto directed = lumice::RunSelectedLamp(scene, request);
  request.sampling = lumice::SelectedLampSampling::kOrdinary;
  const auto ordinary = lumice::RunSelectedLamp(scene, request);
  ASSERT_TRUE(directed->HasEstimate());
  ASSERT_TRUE(ordinary->HasEstimate());
  EXPECT_GT(directed->EventCount(), 0u);
  EXPECT_EQ(directed->LegalMembers().size(), 24u);
  EXPECT_EQ(ordinary->LegalMembers().size(), 24u);
  EXPECT_EQ(directed->Exposure(), 256);
  EXPECT_EQ(ordinary->Exposure(), 256);
  EXPECT_EQ(ordinary->EntryAt(0).attempts, 256u);
  EXPECT_TRUE(directed->EntryAt(0).directed);
  EXPECT_FALSE(ordinary->EntryAt(0).directed);
  EXPECT_FALSE(ordinary->CompleteRenderDecomposition());
}

TEST(SelectedLamp, ContinuousSpectrumRetainsActualWavelengthAndProductionExposure) {
  auto scene = Scene();
  scene.light_source_.spectrum_ = lumice::IlluminantType::kD65;
  auto request = Request();
  request.batch_roots = 256;
  const auto captured = SameRun(scene, request);
  const auto& r = *captured.selected;
  ASSERT_TRUE(r.HasEstimate());
  ASSERT_EQ(r.BatchCount(), 4u);
  ASSERT_GT(r.EventCount(), 0u);
  std::set<float> wavelengths;
  double exposure = 0;
  for (size_t batch = 0; batch < r.BatchCount(); ++batch) {
    const auto& b = r.BatchAt(batch);
    const auto& data = captured.emitted.batches.at(batch);
    wavelengths.insert(b.wavelength);
    EXPECT_EQ(b.wavelength, data.curr_wl_);
    EXPECT_EQ(b.emitted_energy, data.emitted_energy_);
    exposure += data.emitted_energy_;
    for (size_t i = b.event_begin; i < b.event_begin + b.event_count; ++i) {
      const auto& e = r.EventAt(i);
      EXPECT_EQ(e.wavelength, data.curr_wl_);
      EXPECT_EQ(e.placement.weight, data.outgoing_w_.at(e.outgoing_index));
      EXPECT_DOUBLE_EQ(e.y, lumice::SpectrumToYSingle(data.curr_wl_, data.outgoing_w_.at(e.outgoing_index)));
    }
  }
  EXPECT_EQ(wavelengths.size(), 4u);
  EXPECT_DOUBLE_EQ(exposure, r.Exposure());
}

TEST(SelectedLamp, FrozenGeometryIsTheActualRandomDrawRatherThanTheMeanShape) {
  auto scene = Scene();
  scene.ms_[0].setting_.resize(1);
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  auto& prism = std::get<lumice::PrismCrystalParam>(scene.ms_[0].setting_[0].crystal_.param_);
  prism.h_ = { lumice::DistributionType::kUniform, 1, .6f };
  const auto captured = SameRun(scene, Request());
  const auto& r = *captured.selected;
  ASSERT_TRUE(r.HasEstimate());
  ASSERT_GT(r.OpticalCount(), 0u);
  std::set<size_t> checked;
  std::set<float> heights;
  for (size_t i = 0; i < r.OpticalCount(); ++i) {
    const auto& o = r.OpticalAt(i);
    if (!checked.insert(o.geometry).second) {
      continue;
    }
    bool found = false;
    for (const auto& raw : captured.emitted.events.at(o.batch)) {
      if (raw.optical.u.x != o.optical.u.x || raw.optical.u.y != o.optical.u.y || raw.optical.u.z != o.optical.u.z ||
          raw.optical.weight != o.optical.weight || raw.word != ref::Word(o.literal.begin(), o.literal.end())) {
        continue;
      }
      const auto& actual = captured.emitted.batches.at(o.batch).crystals_.at(raw.crystal_idx).CfGeom();
      const auto& saved = r.GeometryAt(o.geometry).body;
      EXPECT_EQ(saved.face_cnt, actual.face_cnt);
      EXPECT_TRUE(std::equal(std::begin(saved.plane_coef), std::end(saved.plane_coef), std::begin(actual.plane_coef)));
      EXPECT_TRUE(std::equal(std::begin(saved.face_vtx), std::end(saved.face_vtx), std::begin(actual.face_vtx)));
      heights.insert(saved.plane_coef[3]);
      found = true;
      break;
    }
    EXPECT_TRUE(found);
  }
  EXPECT_GT(checked.size(), 8u);
  EXPECT_GT(heights.size(), 8u);
  EXPECT_FALSE(r.EntryAt(0).directed);
  CheckGeometry(r);
}

TEST(SelectedLamp, ProducerRejectsActualStaleSceneGenerationSeedAndWrongRootBudget) {
  for (const int fault : { 0, 1, 2, 3 }) {
    const auto scene = Scene();
    const auto request = Request();
    lumice::SelectedLampCollector collector(scene, request);
    collector.BeginReplication(0, request.seed);
    auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
    auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
    lumice::Simulator simulator(input, output, request.seed + (fault == 2 ? 1 : 0));
    simulator.SetSelectedLampCollector(&collector);
    auto submitted = scene;
    if (fault == 1) {
      submitted.light_source_.lamp_->distance_ = 40;
    }
    lumice::SimBatch batch;
    batch.scene_ = std::make_shared<const lumice::SceneConfig>(submitted);
    batch.generation_ = request.discovery_generation + (fault == 0 ? 1 : 0);
    batch.ray_num_ = fault == 3 ? request.roots_per_replication / 2 : request.roots_per_replication;
    input->Emplace(std::move(batch));
    input->Emplace(lumice::SimBatch{});
    EXPECT_THROW(simulator.Run(), std::invalid_argument);
    const auto result = collector.Finish();
    EXPECT_EQ(result->Status(), lumice::SelectedLampStatus::kCancelled);
    EXPECT_FALSE(result->HasEstimate());
    EXPECT_EQ(result->BatchCount(), 0u);
    EXPECT_EQ(result->EventCount(), 0u);
    EXPECT_EQ(result->GeometryCount(), 0u);
    EXPECT_EQ(result->OpticalCount(), 0u);
  }
}

// A real history callback runs after optics and before collector commit. A
// rejected wavelength must never add to that history, even if it emitted no Y.
TEST(SelectedLamp, RejectsMismatchedChunksBeforeTracingWithCompletePrefixOnly) {
  for (const bool spectral : { false, true }) {
    [&] {
      auto scene = Scene();
      if (!spectral) {
        scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
      }
      auto request = Request();
      request.roots_per_replication = 2048;
      request.batch_roots = 256;
      const auto control = SameRun(scene, request);
      ASSERT_TRUE(control.selected->HasEstimate());
      const size_t wavelengths = spectral ? 3 : 1;
      ASSERT_EQ(control.emitted.events.size(), 8 * wavelengths);
      ASSERT_GT(control.endpoints.at(0).size(), 0u);
      ASSERT_GT(control.selected->EventCount(), 0u);

      for (const size_t prefix_chunks : { 0u, 1u }) {
        // Explicit over/under-sized chunks, and the common default-physics
        // handoff mistake: 2048 rays submitted without physics_ray_num_.
        for (const size_t physics_roots : { 512u, 128u, 0u }) {
          [&] {
            SCOPED_TRACE(::testing::Message()
                         << "spectral=" << spectral << " prefix=" << prefix_chunks << " physics=" << physics_roots);
            lumice::SelectedLampCollector collector(scene, request);
            ASSERT_TRUE(collector.BeginReplication(0, request.seed));
            auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
            auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
            lumice::Simulator simulator(input, output, request.seed);
            simulator.SetSelectedLampCollector(&collector);
            simulator.SetAnalysisChainId(true, 0);
            Captured captured;
            simulator.SetAllDataObserverForTest(ObserveCapture, &captured);
            const auto frozen = std::make_shared<const lumice::SceneConfig>(scene);
            auto enqueue = [&](size_t roots, size_t physics) {
              lumice::SimBatch batch;
              batch.scene_ = frozen;
              batch.generation_ = request.discovery_generation;
              batch.ray_num_ = roots;
              batch.physics_ray_num_ = physics;
              input->Emplace(std::move(batch));
            };
            if (prefix_chunks != 0) {
              enqueue(request.batch_roots, request.batch_roots);
            }
            enqueue(physics_roots == 0 ? request.roots_per_replication : physics_roots, physics_roots);
            input->Emplace(lumice::SimBatch{});
            EXPECT_THROW(simulator.Run(), std::invalid_argument);
            EXPECT_TRUE(collector.StopRequested());
            const auto result = collector.Finish();
            EXPECT_EQ(result->Status(), lumice::SelectedLampStatus::kCancelled);
            EXPECT_FALSE(result->HasEstimate());
            EXPECT_TRUE(std::isnan(result->EstimateY()));
            EXPECT_TRUE(std::isnan(result->ReplicationY(0)));
            EXPECT_EQ(captured.emitted.events.size(), prefix_chunks * wavelengths);
            EXPECT_EQ(result->BatchCount(), prefix_chunks * wavelengths);
            EXPECT_TRUE(collector.StopRequested());
            EXPECT_THROW(collector.BeginBatch(), std::logic_error);
            EXPECT_THROW(collector.Finish(), std::logic_error);

            size_t output_batches = 0;
            while (!output->Empty()) {
              const auto data = output->Get();
              const auto& expected = control.emitted.batches.at(output_batches++);
              EXPECT_EQ(data.root_ray_count_, expected.root_ray_count_);
              EXPECT_EQ(data.curr_wl_, expected.curr_wl_);
              EXPECT_EQ(data.emitted_energy_, expected.emitted_energy_);
              EXPECT_EQ(data.outgoing_d_, expected.outgoing_d_);
              EXPECT_EQ(data.outgoing_w_, expected.outgoing_w_);
            }
            EXPECT_EQ(output_batches, prefix_chunks * wavelengths);
            size_t events = 0, optics = 0, geometries = 0, entries = 0;
            double y = 0, exposure = 0;
            for (size_t i = 0; i < result->BatchCount(); ++i) {
              const auto& b = result->BatchAt(i);
              const auto& expected = control.selected->BatchAt(i);
              EXPECT_EQ(b.roots, request.batch_roots);
              EXPECT_EQ(b.wavelength, expected.wavelength);
              EXPECT_EQ(b.event_count, expected.event_count);
              EXPECT_EQ(b.optical_count, expected.optical_count);
              EXPECT_EQ(b.geometry_count, expected.geometry_count);
              EXPECT_EQ(b.entry_count, expected.entry_count);
              events += b.event_count;
              optics += b.optical_count;
              geometries += b.geometry_count;
              entries += b.entry_count;
              exposure += expected.emitted_energy;
              for (size_t j = b.event_begin; j < b.event_begin + b.event_count; ++j) {
                const auto& event = result->EventAt(j);
                const auto& expected_event = control.selected->EventAt(j);
                EXPECT_EQ(event.y, expected_event.y);
                EXPECT_EQ(event.optical_index, expected_event.optical_index);
                EXPECT_EQ(event.placement.b, expected_event.placement.b);
                y += expected_event.y;
              }
            }
            EXPECT_EQ(result->EventCount(), events);
            EXPECT_EQ(result->OpticalCount(), optics);
            EXPECT_EQ(result->GeometryCount(), geometries);
            EXPECT_EQ(result->EntryCount(), entries);
            EXPECT_DOUBLE_EQ(result->SumY(), y);
            EXPECT_DOUBLE_EQ(result->Exposure(), exposure);
            // Rejection cannot modify a previously published result.
            EXPECT_TRUE(control.selected->HasEstimate());
            EXPECT_EQ(control.selected->BatchCount(), 8 * wavelengths);
          }();
        }
      }
    }();
  }
}

TEST(SelectedLamp, CancellationBeforeMalformedAdmissionRemainsTerminalAfterReset) {
  const auto scene = Scene();
  auto request = Request();
  request.roots_per_replication = 2048;
  request.batch_roots = 256;
  std::atomic<bool> cancel{ false };
  lumice::SelectedLampCollector collector(scene, request, &cancel);
  ASSERT_TRUE(collector.BeginReplication(0, request.seed));
  auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
  auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
  lumice::Simulator simulator(input, output, request.seed);
  simulator.SetSelectedLampCollector(&collector);
  Captured capture;
  simulator.SetAllDataObserverForTest(ObserveCapture, &capture);
  lumice::SimBatch batch;
  batch.scene_ = std::make_shared<const lumice::SceneConfig>(scene);
  batch.generation_ = request.discovery_generation;
  batch.ray_num_ = request.roots_per_replication;
  input->Emplace(std::move(batch));  // Mismatched default physics size.
  input->Emplace(lumice::SimBatch{});
  cancel = true;
  EXPECT_NO_THROW(simulator.Run());
  cancel = false;
  EXPECT_TRUE(collector.StopRequested());
  EXPECT_TRUE(capture.emitted.events.empty());
  EXPECT_TRUE(output->Empty());
  const auto result = collector.Finish();
  EXPECT_EQ(result->Status(), lumice::SelectedLampStatus::kCancelled);
  EXPECT_FALSE(result->HasEstimate());
  EXPECT_EQ(result->BatchCount(), 0u);
  EXPECT_EQ(result->EventCount(), 0u);
  EXPECT_EQ(result->OpticalCount(), 0u);
  EXPECT_EQ(result->GeometryCount(), 0u);
  EXPECT_EQ(result->EntryCount(), 0u);
}

TEST(SelectedLamp, UnselectedLampAndSunKeepArbitraryBatchSizes) {
  for (const bool lamp : { false, true }) {
    for (const size_t roots : { 128u, 256u, 2048u }) {
      [&] {
        auto scene = Scene();
        scene.ray_num_ = roots;
        if (!lamp) {
          scene.light_source_.lamp_.reset();
        }
        const auto run = ref::Trace(scene, Request().seed);
        ASSERT_EQ(run.events.size(), 3u);
        ASSERT_EQ(run.batches.size(), 3u);
        // Persist an ordered digest for baseline/candidate comparison, including
        // actual optical history and ordinary SimData, without struct padding.
        uint64_t digest = 14695981039346656037ull;
        auto add = [&](uint64_t value) { digest = (digest ^ value) * 1099511628211ull; };
        auto add_float = [&](float value) {
          uint32_t bits = 0;
          std::memcpy(&bits, &value, sizeof(bits));
          add(bits);
        };
        for (size_t i = 0; i < run.batches.size(); ++i) {
          const auto& batch = run.batches[i];
          EXPECT_EQ(batch.root_ray_count_, roots);
          EXPECT_GT(run.events[i].size(), 0u);
          add(batch.root_ray_count_);
          add_float(batch.curr_wl_);
          add_float(batch.emitted_energy_);
          for (const auto& event : run.events[i]) {
            add(event.root);
            add(event.crystal_idx);
            add_float(event.root_weight);
            for (const auto face : event.word) {
              add(face);
            }
            add_float(event.optical.weight);
            add_float(event.optical.u.x);
            add_float(event.optical.u.y);
            add_float(event.optical.u.z);
            add_float(event.optical.v.x);
            add_float(event.optical.v.y);
            add_float(event.optical.v.z);
          }
          for (const auto value : batch.outgoing_d_) {
            add_float(value);
          }
          for (const auto value : batch.outgoing_w_) {
            add_float(value);
          }
        }
        RecordProperty(std::string(lamp ? "lamp_" : "sun_") + std::to_string(roots), std::to_string(digest));
      }();
    }
  }
}

TEST(SelectedLamp, AttachedAndStandaloneKeepSpectralRemainderSchedule) {
  const auto scene = Scene();
  for (const auto sampling : { lumice::SelectedLampSampling::kAuto, lumice::SelectedLampSampling::kOrdinary }) {
    [&] {
      auto request = Request();
      request.sampling = sampling;
      request.roots_per_replication = 600;
      request.batch_roots = 256;
      const auto attached = SameRun(scene, request);
      const auto standalone = lumice::RunSelectedLamp(scene, request);
      ASSERT_TRUE(attached.selected->HasEstimate());
      ASSERT_TRUE(standalone->HasEstimate());
      ASSERT_EQ(standalone->BatchCount(), 9u);
      ASSERT_EQ(attached.selected->BatchCount(), standalone->BatchCount());
      EXPECT_EQ(attached.emitted.events.size(), 9u);
      EXPECT_EQ(attached.selected->EventCount(), standalone->EventCount());
      EXPECT_EQ(attached.selected->OpticalCount(), standalone->OpticalCount());
      EXPECT_EQ(attached.selected->GeometryCount(), standalone->GeometryCount());
      EXPECT_DOUBLE_EQ(attached.selected->SumY(), standalone->SumY());
      EXPECT_DOUBLE_EQ(attached.selected->Exposure(), standalone->Exposure());
      const auto& lines = std::get<std::vector<lumice::WlParam>>(scene.light_source_.spectrum_);
      for (size_t i = 0; i < standalone->BatchCount(); ++i) {
        const auto& a = attached.selected->BatchAt(i);
        const auto& b = standalone->BatchAt(i);
        EXPECT_EQ(b.roots, i < 6 ? 256u : 88u);
        EXPECT_EQ(b.wavelength, lines[i % lines.size()].wl_);
        EXPECT_EQ(a.roots, b.roots);
        EXPECT_EQ(a.wavelength, b.wavelength);
        EXPECT_EQ(a.emitted_energy, b.emitted_energy);
        EXPECT_EQ(a.event_count, b.event_count);
        EXPECT_EQ(a.optical_count, b.optical_count);
        EXPECT_EQ(a.geometry_count, b.geometry_count);
        EXPECT_EQ(attached.emitted.batches.at(i).root_ray_count_, b.roots);
      }
      for (size_t i = 0; i < standalone->EventCount(); ++i) {
        const auto& a = attached.selected->EventAt(i);
        const auto& b = standalone->EventAt(i);
        EXPECT_EQ(a.y, b.y);
        EXPECT_EQ(a.optical_index, b.optical_index);
        EXPECT_EQ(a.placement.a, b.placement.a);
        EXPECT_EQ(a.placement.b, b.placement.b);
        EXPECT_EQ(a.placement.weight, b.placement.weight);
      }
    }();
  }
}

TEST(SelectedLamp, RealBackscatterKeepsTheUnboundedDistanceTail) {
  auto scene = Scene();
  scene.ms_[0].setting_.resize(1);
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  scene.light_source_.lamp_->radius_ = .15f;
  auto request = Request();
  request.representative = { 3 };
  request.roots_per_replication = 8192;
  request.batch_roots = 256;
  const auto result = lumice::RunSelectedLamp(scene, request);
  ASSERT_TRUE(result->HasEstimate());
  ASSERT_GT(result->EventCount(), 100u);
  double maximum_b = 0, tail_y = 0, rest_y = 0;
  for (size_t i = 0; i < result->EventCount(); ++i) {
    const auto& event = result->EventAt(i);
    const auto& p = event.placement;
    const auto& optical = result->OpticalAt(event.optical_index);
    maximum_b = std::max(maximum_b, double(p.b));
    (p.b >= 64 ? tail_y : rest_y) += event.y;
    const auto closure = ref::Reconstruct(optical.optical, p);
    const auto source = result->Source({ result->RunId(), i });
    for (size_t k = 0; k < 3; ++k) {
      EXPECT_NEAR(source[k], closure.source[k], 4e-6 * std::max({ 1.f, p.a, p.b }));
    }
    EXPECT_LT(closure.direction_error, 5e-5);
  }
  EXPECT_GT(maximum_b, 64);
  EXPECT_GT(tail_y, 0);
  EXPECT_GT(rest_y, 0);
  EXPECT_NEAR(tail_y + rest_y, result->SumY(), result->SumY() * 3e-13);
  CheckDistanceBounds(*result);
  EXPECT_LT(result->DistanceBounds().y_p99_b_m, maximum_b);
}

TEST(SelectedLamp, DistanceBoundsCoverDistantCapturesAndZeroPhotometry) {
  auto scene = Scene();
  auto request = Request();
  request.roots_per_replication = 512;
  request.batch_roots = 256;
  auto check_distance = [&](float distance) {
    SCOPED_TRACE(distance);
    scene.light_source_.lamp_->distance_ = distance;
    const auto result = lumice::RunSelectedLamp(scene, request);
    ASSERT_TRUE(result->HasEstimate());
    ASSERT_GT(result->EventCount(), 0u);
    CheckDistanceBounds(*result);
  };
  for (float distance : { 20.f, 50.f, 2000.f }) {
    check_distance(distance);
  }
  // Outside the photometric table: accepted optical placements still exist.
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 850, 1 } };
  const auto dark = lumice::RunSelectedLamp(scene, request);
  ASSERT_TRUE(dark->HasEstimate());
  ASSERT_GT(dark->EventCount(), 0u);
  EXPECT_DOUBLE_EQ(dark->SumY(), 0);
  CheckDistanceBounds(*dark);
}

TEST(SelectedLamp, ReplicationCannotSpliceFreshOrRestartedSimulatorRuns) {
  for (const bool fresh_simulator : { false, true }) {
    auto scene = Scene();
    scene.ms_[0].setting_.resize(1);
    scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
    auto request = Request();
    request.roots_per_replication = 2048;
    lumice::SelectedLampCollector collector(scene, request);
    collector.BeginReplication(0, request.seed);
    auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
    auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
    auto simulator = std::make_unique<lumice::Simulator>(input, output, request.seed);
    auto enqueue_half = [&]() {
      lumice::SimBatch batch;
      batch.scene_ = std::make_shared<const lumice::SceneConfig>(scene);
      batch.generation_ = request.discovery_generation;
      batch.ray_num_ = request.batch_roots;
      batch.physics_ray_num_ = request.batch_roots;
      input->Emplace(std::move(batch));
      input->Emplace(lumice::SimBatch{});
    };
    simulator->SetSelectedLampCollector(&collector);
    enqueue_half();
    simulator->Run();
    EXPECT_TRUE(collector.StopRequested());
    if (fresh_simulator) {
      simulator = std::make_unique<lumice::Simulator>(input, output, request.seed);
      simulator->SetSelectedLampCollector(&collector);
    }
    enqueue_half();
    simulator->Run();
    const auto result = collector.Finish();
    EXPECT_EQ(result->Status(), lumice::SelectedLampStatus::kCancelled);
    EXPECT_FALSE(result->HasEstimate());
    EXPECT_EQ(result->BatchCount(), 1u);
    EXPECT_EQ(result->Exposure(), 1024);
  }
}

TEST(SelectedLamp, FinishedReplicationCannotReplayWithoutTheNextIndependentSeed) {
  auto scene = Scene();
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  auto request = Request();
  request.replications = 2;
  lumice::SelectedLampCollector collector(scene, request);
  collector.BeginReplication(0, request.seed);
  auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
  auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
  lumice::Simulator simulator(input, output, request.seed);
  simulator.SetSelectedLampCollector(&collector);
  lumice::SimBatch batch;
  batch.scene_ = std::make_shared<const lumice::SceneConfig>(scene);
  batch.generation_ = request.discovery_generation;
  batch.ray_num_ = request.roots_per_replication;
  batch.physics_ray_num_ = request.batch_roots;
  input->Emplace(std::move(batch));
  input->Emplace(lumice::SimBatch{});
  simulator.Run();
  EXPECT_THROW(simulator.Run(), std::invalid_argument);
  EXPECT_THROW(collector.BeginReplication(0, request.seed), std::invalid_argument);
  collector.BeginReplication(1, request.seed + 1);
  EXPECT_THROW(simulator.Run(), std::invalid_argument);
  const auto result = collector.Finish();
  EXPECT_FALSE(result->HasEstimate());
  EXPECT_EQ(result->BatchCount(), 1u);
}

TEST(SelectedLamp, ExceptionAfterACompleteWavelengthTerminatesTheReplication) {
  auto scene = Scene();
  auto request = Request();
  request.roots_per_replication = 2048;
  lumice::SelectedLampCollector collector(scene, request);
  collector.BeginReplication(0, request.seed);
  auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
  auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
  lumice::Simulator simulator(input, output, request.seed);
  simulator.SetSelectedLampCollector(&collector);
  size_t wavelengths = 0;
  simulator.SetAllDataObserverForTest(
      [](void* context, const lumice::RayBuffer&) {
        if (++*static_cast<size_t*>(context) == 2) {
          throw std::runtime_error("interrupted second wavelength");
        }
      },
      &wavelengths);
  lumice::SimBatch batch;
  batch.scene_ = std::make_shared<const lumice::SceneConfig>(scene);
  batch.generation_ = request.discovery_generation;
  batch.ray_num_ = request.roots_per_replication;
  batch.physics_ray_num_ = request.batch_roots;
  input->Emplace(std::move(batch));
  input->Emplace(lumice::SimBatch{});
  EXPECT_THROW(simulator.Run(), std::runtime_error);
  EXPECT_TRUE(collector.StopRequested());
  const auto result = collector.Finish();
  EXPECT_EQ(result->BatchCount(), 1u);
  EXPECT_FALSE(result->HasEstimate());
  EXPECT_EQ(result->EventCount(), result->BatchAt(0).event_count);
}

TEST(SimulatorSeededReplay, OrdinaryLampReplaysAfterGaussianHistoryOnTheSameThread) {
  auto& tls = lumice::RandomNumberGenerator::GetInstance();
  struct RestoreTls {
    lumice::RandomNumberGenerator saved = lumice::RandomNumberGenerator::GetInstance();
    ~RestoreTls() { lumice::RandomNumberGenerator::GetInstance() = saved; }
  } restore;
  auto scene = Scene();
  scene.ms_[0].setting_.resize(1);
  auto& axis = scene.ms_[0].setting_[0].crystal_.axis_;
  axis.latitude_dist = { lumice::DistributionType::kNoRandom, 0, 0 };
  axis.roll_dist = { lumice::DistributionType::kGaussian, 0, 20 };
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  // Drive ordinary Render and chain-recording analysis, without a selected collector.
  // Calling Run synchronously keeps the deliberately dirty TLS on the actual worker.
  for (bool analysis : { false, true }) {
    auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
    auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
    lumice::Simulator simulator(input, output, 73);
    simulator.SetPreferredBackend(lumice::BackendKind::kCpu);
    simulator.SetAnalysisChainId(analysis, 0);
    const auto run = [&] {
      lumice::SimBatch batch;
      batch.scene_ = std::make_shared<const lumice::SceneConfig>(scene);
      batch.generation_ = 31;
      batch.ray_num_ = 65;
      input->Emplace(std::move(batch));
      input->Emplace(lumice::SimBatch{});
      simulator.Run();
      return output->Get();
    };
    tls = lumice::RandomNumberGenerator(73);
    const auto cold = run();
    if (cold.outgoing_w_.empty()) {
      ADD_FAILURE() << "ordinary Lamp cold run produced no contributions; analysis=" << analysis;
      continue;
    }
    // Persist a same-build cold-run fingerprint for before/after verification.
    uint64_t fingerprint = 14695981039346656037ull;
    for (const auto* values : { &cold.outgoing_d_, &cold.outgoing_w_ }) {
      for (float value : *values) {
        uint32_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        fingerprint = (fingerprint ^ bits) * 1099511628211ull;
      }
    }
    RecordProperty(analysis ? "cold_analysis" : "cold_render", std::to_string(fingerprint));
    for (int history : { 1, 2 }) {
      SCOPED_TRACE(::testing::Message() << "analysis=" << analysis << " history=" << history);
      tls = lumice::RandomNumberGenerator(917);
      for (int i = 0; i < history; ++i) {
        (void)tls.GetGaussian();
      }
      const auto replay = run();
      EXPECT_EQ(replay.root_ray_count_, cold.root_ray_count_);
      EXPECT_EQ(replay.ray_seg_count_, cold.ray_seg_count_);
      EXPECT_EQ(replay.emitted_energy_, cold.emitted_energy_);
      EXPECT_EQ(replay.curr_wl_, cold.curr_wl_);
      EXPECT_EQ(replay.outgoing_d_, cold.outgoing_d_);
      EXPECT_EQ(replay.outgoing_w_, cold.outgoing_w_);
      EXPECT_EQ(replay.outgoing_component_, cold.outgoing_component_);
      EXPECT_EQ(replay.stochastic_orientation_sample_count_, cold.stochastic_orientation_sample_count_);
      EXPECT_TRUE(output->Empty());
    }
    simulator.SetContinuationIndex(1);
    const auto continued = run();
    EXPECT_NE(continued.outgoing_d_, cold.outgoing_d_);
    simulator.SetContinuationIndex(1);
    const auto continued_replay = run();
    EXPECT_EQ(continued_replay.outgoing_d_, continued.outgoing_d_);
    EXPECT_EQ(continued_replay.outgoing_w_, continued.outgoing_w_);
    simulator.SetContinuationIndex(2);
    EXPECT_NE(run().outgoing_d_, continued.outgoing_d_);
    // The continuation index is one-shot; the next ordinary Run replays the base seed.
    const auto plain = run();
    EXPECT_EQ(plain.outgoing_d_, cold.outgoing_d_);
    EXPECT_EQ(plain.outgoing_w_, cold.outgoing_w_);
  }
}

TEST(SelectedLamp, GaussianCaptureIgnoresCachedTlsSamplesAndRestoresCallerState) {
  auto& tls = lumice::RandomNumberGenerator::GetInstance();
  struct RestoreTls {
    lumice::RandomNumberGenerator saved = lumice::RandomNumberGenerator::GetInstance();
    ~RestoreTls() { lumice::RandomNumberGenerator::GetInstance() = saved; }
  } restore;
  auto scene = Scene();
  scene.ms_[0].setting_.resize(1);
  auto& axis = scene.ms_[0].setting_[0].crystal_.axis_;
  axis.latitude_dist = { lumice::DistributionType::kNoRandom, 0, 0 };
  axis.roll_dist = { lumice::DistributionType::kGaussian, 0, 20 };
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  auto request = Request();
  request.replications = 2;
  const auto clean = lumice::RunSelectedLamp(scene, request);
  ASSERT_TRUE(clean->HasEstimate());
  ASSERT_GT(clean->EventCount(), 0u);
  tls = lumice::RandomNumberGenerator(917);
  (void)tls.GetGaussian();  // Leave a cached variate in the standard adapter when it caches pairs.
  (void)tls.GetEntryBits();
  auto expected_tls = tls;
  const auto dirty = lumice::RunSelectedLamp(scene, request);
  EXPECT_EQ(tls.GetGaussian(), expected_tls.GetGaussian());
  EXPECT_EQ(tls.GetUniform(), expected_tls.GetUniform());
  EXPECT_EQ(tls.GetRawBits(), expected_tls.GetRawBits());
  EXPECT_EQ(tls.GetEntryBits(), expected_tls.GetEntryBits());
  EXPECT_TRUE(dirty->HasEstimate());
  ASSERT_EQ(dirty->EventCount(), clean->EventCount());
  EXPECT_DOUBLE_EQ(dirty->SumY(), clean->SumY());
  EXPECT_DOUBLE_EQ(dirty->Exposure(), clean->Exposure());
  EXPECT_NE(dirty->RunId(), clean->RunId());
  for (size_t i = 0; i < clean->EventCount(); ++i) {
    const auto& a = clean->EventAt(i);
    const auto& b = dirty->EventAt(i);
    EXPECT_EQ(a.placement.b, b.placement.b);
    EXPECT_EQ(a.placement.a, b.placement.a);
    EXPECT_EQ(a.placement.weight, b.placement.weight);
    EXPECT_EQ(a.placement.sky.x, b.placement.sky.x);
    EXPECT_EQ(a.placement.sky.y, b.placement.sky.y);
    EXPECT_EQ(a.placement.sky.z, b.placement.sky.z);
    EXPECT_EQ(clean->Source({ clean->RunId(), i }), dirty->Source({ dirty->RunId(), i }));
  }
}

TEST(SelectedLamp, StandaloneOutputDisposalKeepsRealObserverAndSelectedEvents) {
  auto scene = Scene();
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>(64, { 550.2f, 1 });
  auto request = Request();
  request.roots_per_replication = 64;
  request.batch_roots = 32;
  const auto attached = SameRun(scene, request);
  lumice::SelectedLampCollector collector(scene, request);
  collector.BeginReplication(0, request.seed);
  auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
  auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
  lumice::Simulator simulator(input, output, request.seed);
  simulator.SetSelectedLampCollector(&collector, true);
  size_t observed = 0;
  simulator.SetAllDataObserverForTest([](void* context, const lumice::RayBuffer&) { ++*static_cast<size_t*>(context); },
                                      &observed);
  lumice::SimBatch batch;
  batch.scene_ = std::make_shared<const lumice::SceneConfig>(scene);
  batch.generation_ = request.discovery_generation;
  batch.ray_num_ = request.roots_per_replication;
  batch.physics_ray_num_ = request.batch_roots;
  input->Emplace(std::move(batch));
  input->Emplace(lumice::SimBatch{});
  simulator.Run();
  const auto discarded = collector.Finish();
  const auto standalone = lumice::RunSelectedLamp(scene, request);
  EXPECT_TRUE(discarded->HasEstimate());
  EXPECT_EQ(observed, 128u);
  EXPECT_TRUE(output->Empty());
  EXPECT_EQ(attached.emitted.batches.size(), 128u);
  EXPECT_EQ(discarded->BatchCount(), attached.selected->BatchCount());
  EXPECT_EQ(discarded->EventCount(), attached.selected->EventCount());
  EXPECT_DOUBLE_EQ(discarded->SumY(), attached.selected->SumY());
  EXPECT_DOUBLE_EQ(discarded->SumY(), standalone->SumY());
  EXPECT_DOUBLE_EQ(discarded->Exposure(), standalone->Exposure());
}

TEST(SelectedLamp, FirstRootBasalReflectionsHaveSymmetricSupportAcrossSeeds) {
  auto scene = Scene();
  scene.ms_[0].setting_.resize(1);
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  auto request = Request();
  request.sampling = lumice::SelectedLampSampling::kOrdinary;
  request.physical_symmetry = 0;
  request.replications = 64;
  request.roots_per_replication = 1;
  request.batch_roots = 1;
  request.memory_bytes = 4 * 1024 * 1024;
  std::array<size_t, 2> exits{};
  std::array<double, 2> y{};
  // Every root is the first draw in fresh worker and TLS streams. A regular
  // prism's two basal reflections have equal probability under isotropic light.
  for (size_t face = 0; face < exits.size(); ++face) {
    request.representative = { static_cast<lumice::IdType>(face + 1) };
    for (uint32_t seed = 1; seed <= 2048; seed += 64) {
      request.seed = seed;
      const auto result = lumice::RunSelectedLamp(scene, request);
      if (!result->HasEstimate()) {
        ADD_FAILURE() << "face " << face + 1 << ", seed " << seed;
        continue;
      }
      EXPECT_EQ(result->BatchCount(), 64u);
      EXPECT_EQ(result->Exposure(), 64);
      exits[face] += result->OpticalCount();
      y[face] += result->SumY();
      for (size_t i = 0; i < result->OpticalCount(); ++i) {
        EXPECT_EQ(result->OpticalAt(i).root_attempt, 0u);
        EXPECT_EQ(result->OpticalAt(i).literal.size_, 1u);
        EXPECT_EQ(result->OpticalAt(i).literal[0], face + 1);
      }
    }
  }
  EXPECT_GT(exits[0], 100u);
  EXPECT_GT(exits[1], 100u);
  EXPECT_GT(y[0], 0);
  EXPECT_GT(y[1], 0);
  EXPECT_LT(std::abs(double(exits[0]) - double(exits[1])), 6 * std::sqrt(double(exits[0] + exits[1])));
  RecordProperty("upper_exits", exits[0]);
  RecordProperty("lower_exits", exits[1]);
}

TEST(SelectedLamp, CancellationBetweenLoopCheckAndReplicationAdmissionIsTerminal) {
  for (const bool complete_first : { false, true }) {
    auto scene = Scene();
    scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
    auto request = Request();
    request.replications = 2;
    std::atomic<bool> cancel{ false };
    lumice::SelectedLampCollector collector(scene, request, &cancel);
    auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
    auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
    lumice::Simulator simulator(input, output, request.seed);
    simulator.SetSelectedLampCollector(&collector);
    if (complete_first) {
      collector.BeginReplication(0, request.seed);
      lumice::SimBatch batch;
      batch.scene_ = std::make_shared<const lumice::SceneConfig>(scene);
      batch.generation_ = request.discovery_generation;
      batch.ray_num_ = request.roots_per_replication;
      batch.physics_ray_num_ = request.batch_roots;
      input->Emplace(std::move(batch));
      input->Emplace(lumice::SimBatch{});
      simulator.Run();
    }
    const size_t next = complete_first ? 1 : 0;
    EXPECT_THROW(collector.BeginReplication(next + 1, request.seed + next + 1), std::invalid_argument);
    // Deterministically inject the race at the same boundary as the runner:
    // cancellation arrives after its loop predicate, before valid admission.
    if (!collector.StopRequested()) {
      cancel = true;
      EXPECT_NO_THROW(EXPECT_FALSE(collector.BeginReplication(next, request.seed + next)));
    } else {
      ADD_FAILURE() << "collector stopped before cancellation";
    }
    cancel = false;  // A latched cancellation cannot be revived by its owner.
    EXPECT_TRUE(collector.StopRequested());
    simulator.Run();
    const auto stopped = collector.Finish();
    EXPECT_EQ(stopped->Status(), lumice::SelectedLampStatus::kCancelled);
    EXPECT_FALSE(stopped->HasEstimate());
    EXPECT_TRUE(std::isnan(stopped->EstimateY()));
    EXPECT_EQ(stopped->BatchCount(), complete_first ? 1u : 0u);
    EXPECT_EQ(stopped->Exposure(), complete_first ? 1024 : 0);
    if (complete_first) {
      EXPECT_GT(stopped->EventCount(), 0u);
      EXPECT_EQ(stopped->EventCount(), stopped->BatchAt(0).event_count);
      EXPECT_EQ(stopped->OpticalCount(), stopped->BatchAt(0).optical_count);
      EXPECT_EQ(stopped->GeometryCount(), stopped->BatchAt(0).geometry_count);
    }
  }
}

TEST(SelectedLamp, ObservedCancellationPulseCannotBeClearedBeforePublication) {
  const auto scene = Scene();
  const auto request = Request();
  std::atomic<bool> cancel{ false };
  lumice::SelectedLampCollector collector(scene, request, &cancel);
  collector.BeginReplication(0, request.seed);
  collector.BeginBatch();
  cancel = true;
  EXPECT_TRUE(collector.StopRequested());
  cancel = false;
  EXPECT_TRUE(collector.StopRequested());
  const auto result = collector.Finish();
  EXPECT_EQ(result->Status(), lumice::SelectedLampStatus::kCancelled);
  EXPECT_FALSE(result->HasEstimate());
  EXPECT_EQ(result->BatchCount(), 0u);
}

TEST(SelectedLamp, CompleteResultsAfterCancellationPulsesExactlyMatchControl) {
  auto scene = Scene();
  scene.ms_[0].setting_.resize(1);
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  auto request = Request();
  request.sampling = lumice::SelectedLampSampling::kOrdinary;
  request.memory_bytes = 4 * 1024 * 1024;
  const auto control = lumice::RunSelectedLamp(scene, request);
  ASSERT_TRUE(control->HasEstimate());
  ASSERT_GT(control->EventCount(), 0u);
  size_t complete = 0, cancelled = 0;
  for (int i = 0; i < 96; ++i) {
    std::atomic<bool> cancel{ false }, start{ false };
    std::thread pulse([&]() {
      while (!start.load()) {
        std::this_thread::yield();
      }
      std::this_thread::sleep_for(std::chrono::microseconds(100 + 18 * i));
      cancel = true;
      std::this_thread::sleep_for(std::chrono::microseconds(50));
      cancel = false;
    });
    start = true;
    const auto result = lumice::RunSelectedLamp(scene, request, &cancel);
    pulse.join();
    if (!result->HasEstimate()) {
      ++cancelled;
      EXPECT_EQ(result->Status(), lumice::SelectedLampStatus::kCancelled);
      EXPECT_TRUE(std::isnan(result->EstimateY()));
      continue;
    }
    ++complete;
    EXPECT_EQ(result->EventCount(), control->EventCount()) << i;
    EXPECT_EQ(result->OpticalCount(), control->OpticalCount()) << i;
    EXPECT_DOUBLE_EQ(result->SumY(), control->SumY()) << i;
    EXPECT_DOUBLE_EQ(result->Exposure(), control->Exposure()) << i;
    for (size_t j = 0; j < std::min(result->EventCount(), control->EventCount()); ++j) {
      const auto& a = result->EventAt(j);
      const auto& b = control->EventAt(j);
      EXPECT_EQ(a.placement.a, b.placement.a);
      EXPECT_EQ(a.placement.b, b.placement.b);
      EXPECT_EQ(a.placement.weight, b.placement.weight);
      EXPECT_EQ(a.placement.sky.x, b.placement.sky.x);
      EXPECT_EQ(a.placement.sky.y, b.placement.sky.y);
      EXPECT_EQ(a.placement.sky.z, b.placement.sky.z);
      EXPECT_EQ(a.y, b.y);
    }
  }
  // Scheduling decides whether a 50us pulse overlaps a poll; the deterministic
  // observation/reset test above guarantees that the latch itself is exercised.
  EXPECT_EQ(complete + cancelled, 96u);
  RecordProperty("complete_pulses", complete);
  RecordProperty("cancelled_pulses", cancelled);
}

TEST(SelectedLamp, RejectedSharedDealsLeaveDeferredAllocationUntouched) {
  for (const bool cancelled : { false, true }) {
    [&] {
      auto scene = Scene();
      scene.ms_[0].setting_[1].crystal_proportion_ = 10;
      auto request = Request();
      request.roots_per_replication = 600;
      request.batch_roots = 256;
      std::atomic<bool> cancel{ false };
      lumice::SelectedLampCollector collector(scene, request, &cancel);
      ASSERT_TRUE(collector.BeginReplication(0, request.seed));
      auto allocation = std::make_shared<lumice::LampRayAllocation>();
      lumice::LampRayAllocation control;
      auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
      auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
      lumice::Simulator simulator(input, output, request.seed);
      simulator.SetSelectedLampCollector(&collector);
      // A cancellation observed after tracing must precede admission
      // of the next malformed chunk, including any allocation it would reserve.
      simulator.SetAllDataObserverForTest(
          [](void* context, const lumice::RayBuffer&) {
            auto* flag = static_cast<std::atomic<bool>*>(context);
            if (flag) {
              *flag = true;
            }
          },
          cancelled ? &cancel : nullptr);
      auto enqueue = [&](size_t roots) {
        lumice::SimBatch batch;
        batch.scene_ = std::make_shared<const lumice::SceneConfig>(scene);
        batch.generation_ = request.discovery_generation;
        batch.ray_num_ = roots;
        batch.physics_ray_num_ = roots;
        batch.lamp_ray_allocation_ = allocation;
        input->Emplace(std::move(batch));
      };
      // Three wavelengths complete before the next handoff when not cancelled.
      enqueue(256);
      enqueue(128);
      input->Emplace(lumice::SimBatch{});
      if (cancelled) {
        EXPECT_NO_THROW(simulator.Run());
      } else {
        EXPECT_THROW(simulator.Run(), std::invalid_argument);
      }
      const size_t completed_lines = cancelled ? 1 : 3;
      for (size_t line = 0; line < completed_lines; ++line) {
        control.Deal(scene.ray_allocation_, scene.ms_[0], nullptr, 256, line);
      }
      // Consume deferred one-root deals: this observes the shared authority's
      // fractional state, even when a rejected chunk emits no SimData or tally.
      for (size_t line = 0; line < 3; ++line) {
        for (size_t next = 0; next < 22; ++next) {
          const auto actual = allocation->Deal(scene.ray_allocation_, scene.ms_[0], nullptr, 1, line);
          const auto expected = control.Deal(scene.ray_allocation_, scene.ms_[0], nullptr, 1, line);
          EXPECT_EQ(actual.counts[0], expected.counts[0]);
          EXPECT_EQ(actual.counts[1], expected.counts[1]);
        }
      }
      const auto result = collector.Finish();
      EXPECT_FALSE(result->HasEstimate());
      EXPECT_EQ(result->BatchCount(), cancelled ? 0u : 3u);
    }();
  }
}

TEST(SelectedLamp, RenderedMixtureKeepsDirectEnergyInTheObservedPathExactlyOnce) {
  const auto scene = Scene();
  auto request = Request();
  request.representative = { 1, 2 };
  request.sampling = lumice::SelectedLampSampling::kOrdinary;
  request.roots_per_replication = 600;
  request.batch_roots = 256;
  const auto control = SameRun(scene, request);
  lumice::SelectedLampCollector collector(scene, request);
  ASSERT_TRUE(collector.BeginReplication(0, request.seed));
  auto input = std::make_shared<lumice::Queue<lumice::SimBatch>>();
  auto output = std::make_shared<lumice::Queue<lumice::SimData>>();
  lumice::Simulator simulator(input, output, request.seed);
  simulator.SetSelectedLampCollector(&collector);
  Captured captured;
  simulator.SetAllDataObserverForTest(ObserveCapture, &captured);
  lumice::SimBatch batch;
  batch.scene_ = std::make_shared<const lumice::SceneConfig>(scene);
  batch.renders_ = std::make_shared<const std::vector<lumice::RenderConfig>>(1);
  batch.generation_ = request.discovery_generation;
  batch.ray_num_ = request.roots_per_replication;
  batch.physics_ray_num_ = request.batch_roots;
  input->Emplace(std::move(batch));
  input->Emplace(lumice::SimBatch{});
  simulator.Run();
  const auto result = collector.Finish();
  ASSERT_TRUE(result->HasEstimate());
  ASSERT_EQ(result->BatchCount(), 9u);
  EXPECT_FALSE(simulator.BackendActive());
  double exposure = 0;
  size_t index = 0;
  while (!output->Empty()) {
    const auto data = output->Get();
    const auto& b = result->BatchAt(index);
    const auto& observed = captured.emitted.events.at(index++);
    EXPECT_EQ(data.root_ray_count_, b.roots);
    EXPECT_EQ(b.roots, index <= 6 ? 256u : 88u);
    EXPECT_FALSE(observed.empty());
    const auto& expected = control.emitted.batches.at(index - 1);
    EXPECT_EQ(data.outgoing_d_, expected.outgoing_d_);
    EXPECT_EQ(data.outgoing_w_, expected.outgoing_w_);
    EXPECT_DOUBLE_EQ(data.emitted_energy_, b.emitted_energy);
    const auto& lines = std::get<std::vector<lumice::WlParam>>(scene.light_source_.spectrum_);
    EXPECT_DOUBLE_EQ(data.emitted_energy_, float(b.roots) * lines[(index - 1) % lines.size()].weight_);
    const auto& first = result->EntryAt(b.entry_begin);
    const auto& second = result->EntryAt(b.entry_begin + 1);
    EXPECT_EQ(first.attempts + second.attempts, b.roots);
    EXPECT_DOUBLE_EQ(first.attempts * first.correction + second.attempts * second.correction, b.roots);
    exposure += data.emitted_energy_;
  }
  EXPECT_EQ(index, 9u);
  EXPECT_DOUBLE_EQ(result->Exposure(), exposure);
  EXPECT_DOUBLE_EQ(result->EstimateY(), result->SumY() / exposure);
  EXPECT_GT(result->SumY(), 0);
  EXPECT_DOUBLE_EQ(result->SumY(), control.selected->SumY());
  CheckGeometry(*result);
}
