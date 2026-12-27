#include <gtest/gtest.h>

#include "server/raypath_histogram_consumer.hpp"
#include "support/lamp_contribution_reference.hpp"

namespace {
namespace ref = lumice::test::lamp_reference;
namespace dv = lumice::divergent;
using Word = ref::Word;
using Json = nlohmann::json;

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
lumice::RaypathHistogramResult Histogram(const ref::Run& run, const lumice::SceneConfig& scene,
                                         const lumice::RaypathRoiSpec& roi, size_t capacity = 65536) {
  lumice::RaypathHistogramConsumer consumer(roi, lumice::BuildRaypathReduceContext(scene), capacity);
  for (const auto& data : run.batches) {
    consumer.Consume(data);
  }
  consumer.PrepareSnapshot();
  return std::get<lumice::RaypathHistogramResult>(consumer.GetResult());
}
double Selected(const lumice::RaypathHistogramResult& histogram, const std::vector<Word>& members) {
  double sum = 0;
  for (const auto& row : histogram.entries_) {
    if (row.chain_.size() == 1 && row.chain_[0].crystal_id == 7 && ref::Contains(members, row.chain_[0].segment)) {
      sum += row.energy_;
    }
  }
  return sum;
}
std::vector<Word> Orbit(uint8_t bits) {
  std::vector<Word> words;
  for (int i = 0; i < ((bits & lumice::FilterConfig::kSymP) ? 6 : 1); ++i) {
    words.push_back({ static_cast<lumice::IdType>(3 + i), static_cast<lumice::IdType>(3 + (i + 2) % 6) });
    if (bits & lumice::FilterConfig::kSymD) {
      words.push_back({ static_cast<lumice::IdType>(3 + i), static_cast<lumice::IdType>(3 + (i + 4) % 6) });
    }
  }
  std::sort(words.begin(), words.end());
  return words;
}
// Two interfaces only: independent Snell/Fresnel equations at the known regular
// prism normals. This is not a path finder and deliberately cannot trace a scene.
void CheckTwoInterfaceOptics(const ref::Event& event, double index) {
  const double pi = std::acos(-1.0);
  const double first = (event.word[0] - 3) * pi / 3, last = (event.word[1] - 3) * pi / 3;
  const ref::Vec n0{ std::cos(first), std::sin(first), 0 }, n1{ std::cos(last), std::sin(last), 0 };
  const auto u = ref::Convert(event.optical.u);
  const double air0 = -ref::Dot(u, n0);
  const double ice0 = std::sqrt(1 - (1 - air0 * air0) / (index * index));
  ref::Vec internal{};
  for (size_t k = 0; k < 3; ++k) {
    internal[k] = (u[k] + air0 * n0[k]) / index - ice0 * n0[k];
  }
  const double ice1 = ref::Dot(internal, n1);
  const double air1 = std::sqrt(1 - index * index * (1 - ice1 * ice1));
  const auto transmission = [index](double air, double ice) {
    const double rs = (air - index * ice) / (air + index * ice);
    const double rp = (index * air - ice) / (index * air + ice);
    return 1 - (rs * rs + rp * rp) / 2;
  };
  const double weight = event.root_weight * transmission(air0, ice0) * transmission(air1, ice1);
  EXPECT_NEAR(event.optical.weight, weight, weight * 3e-5);
  const auto v = ref::Convert(event.optical.v);
  for (size_t k = 0; k < 3; ++k) {
    EXPECT_NEAR(v[k], index * (internal[k] - ice1 * n1[k]) + air1 * n1[k], 3e-5);
  }
}
}  // namespace

// These tests exercise the CPU discovery route, not the separate Render straight
// transmission integral. A missing literal is an observation, never physical zero.
TEST(LampSelectedContributions, RealLiteralBandIntegralReconcilesPhysicalGroupsAndSharedEntries) {
  auto scene = Scene();
  auto& second = scene.ms_[0].setting_[1].filter_;
  second.action_ = lumice::FilterConfig::kFilterOut;
  second.param_ = lumice::SimpleFilterParam{ lumice::RaypathFilterParam{ { 3, 5 } } };
  second.symmetry_ = lumice::FilterConfig::kSymNone;
  const auto frozen = scene;
  const auto run = ref::Trace(frozen, 7341);
  ASSERT_EQ(run.batches.size(), 3u);
  ASSERT_EQ(run.events.size(), run.batches.size());
  ASSERT_EQ(run.roots_by_crystal.size(), run.batches.size());
  for (const auto& roots : run.roots_by_crystal) {
    // Each deterministic entry owns one crystal instance, even though both
    // instances have public id C7. History is chunked; ordinals are not identity.
    EXPECT_EQ(roots, (std::map<size_t, size_t>{ { 0, 256 }, { 1, 768 } }));
  }
  const auto histogram = Histogram(run, frozen, {});
  EXPECT_EQ(histogram.truncated_chain_count_, 0u);
  EXPECT_EQ(histogram.other_energy_, 0);
  const auto members = ref::SideMembers();
  std::map<Word, double> expected;
  size_t real_exits = 0;
  for (size_t batch = 0; batch < run.events.size(); ++batch) {
    const auto& data = run.batches[batch];
    EXPECT_EQ(data.root_ray_count_, frozen.ray_num_);
    std::map<size_t, size_t> entry_exits, selected_exits;
    for (const auto& event : run.events[batch]) {
      const size_t entry = event.crystal_idx;
      ++entry_exits[entry];
      if (event.word == Word{ 3, 5 }) {
        ++selected_exits[entry];
      }
      if (entry == 1) {
        EXPECT_NE(event.word, (Word{ 3, 5 }));
      }
      if (ref::Contains(members, event.word)) {
        // A regular unit-diameter, unit-height prism has six side areas 1/2
        // and two base areas 3*sqrt(3)/8. Integrate its lit projected area
        // directly rather than borrowing the engine's entry-weight routine.
        const auto u = ref::Convert(event.optical.u);
        const double base_area = 3 * std::sqrt(3.0) / 8;
        double aperture = base_area * std::abs(u[2]);
        for (int side = 0; side < 6; ++side) {
          const double angle = side * std::acos(-1.0) / 3;
          aperture += .5 * std::max(0.0, -u[0] * std::cos(angle) - u[1] * std::sin(angle));
        }
        const double entry_weight = std::array<double, 3>{ .7, 1.3, .4 }[batch] * aperture / (base_area + 1.5);
        EXPECT_NEAR(event.root_weight, entry_weight, entry_weight * 2e-6);
        CheckTwoInterfaceOptics(event, data.crystals_.front().GetRefractiveIndex(data.curr_wl_));
        expected[event.word] += ref::Y(data.curr_wl_) * ref::BandMass(event.optical, 20);
        ++real_exits;
      }
    }
    EXPECT_GT(entry_exits[0], 40u);
    EXPECT_GT(entry_exits[1], 40u);
    EXPECT_GT(selected_exits[0], 0u) << "wavelength " << data.curr_wl_;
    EXPECT_EQ(selected_exits[1], 0u) << "wavelength " << data.curr_wl_;
  }
  EXPECT_GT(real_exits, 40u);
  EXPECT_GT(expected[Word({ 3, 5 })], 0);
  for (const auto& [word, energy] : expected) {
    EXPECT_NEAR(Selected(histogram, { word }), energy, energy * 8e-5) << word.front() << "->" << word.back();
  }
  // Every participating entry sharing C7 must remain present. Removing either
  // entry or its proportion/filter changes the independent real-exit integral.
  for (uint8_t bits : { 0, 1, 2, 4, 3, 7 }) {
    const auto physical = Orbit(bits);
    const auto& params = histogram.reduce_ctx_.crystal_params_.at(7);
    const auto& crystal = run.batches.front().crystals_.front();
    auto expanded = crystal.ExpandRaypath({ 3, 5 }, bits, params.sigma_a, params.d_applicable, params.p_retained,
                                          params.b_applicable);
    std::sort(expanded.begin(), expanded.end());
    EXPECT_EQ(expanded, physical);
    const auto grouped = lumice::ReduceRaypathHistogram(histogram, bits);
    const auto canonical = crystal.ReduceRaypath({ 3, 5 }, bits, params.sigma_a, params.d_applicable, params.p_retained,
                                                 params.b_applicable);
    double energy = 0;
    for (const auto& word : physical) {
      energy += expected[word];
    }
    EXPECT_NEAR(Selected(grouped, { canonical }), energy, energy * 8e-5);
  }
  // A real finite cone uses world outgoing = -sky, not the optical body exit.
  lumice::RaypathRoiSpec roi;
  roi.mode_ = lumice::RaypathRoiMode::kCone;
  roi.cone_center_[0] = -1;
  roi.cone_center_[2] = 0;
  roi.cone_radius_rad_ = .65f;
  roi.cone_ring_count_ = 7;
  const auto cone = Histogram(run, frozen, roi);
  double reference = 0;
  for (const auto& row : ref::SelectedEmissions(run, members)) {
    if (-row.direction[0] >= std::cos(double(roi.cone_radius_rad_))) {
      reference += ref::Y(row.wavelength) * row.weight;
    }
  }
  EXPECT_GT(reference, 0);
  EXPECT_NEAR(Selected(cone, members), reference, reference * 2e-7);
}

TEST(LampSelectedContributions, PointLampSelectedEmissionFollowsOffAxisSourceRotation) {
  const auto scene = Scene();
  auto rotated_scene = scene;
  rotated_scene.light_source_.lamp_->azimuth_ += 56;
  const auto original = ref::Trace(scene, 7341), rotated = ref::Trace(rotated_scene, 7341);
  const auto members = ref::SideMembers();
  const auto before = ref::SelectedEmissions(original, members), after = ref::SelectedEmissions(rotated, members);
  ASSERT_GT(before.size(), 100u);
  ASSERT_EQ(after.size(), before.size());
  // Same roots and body-frame optics; isotropic point-source geometry has a
  // rigid azimuth covariance. This reaches the emitted stream, after place().
  // A y-only emission reflection reverses the rotation and fails this oracle.
  const double angle = 56 * std::acos(-1.0) / 180;
  lumice::RaypathRoiSpec roi;
  roi.mode_ = lumice::RaypathRoiMode::kCone;
  roi.cone_center_[0] = -.3f;
  roi.cone_center_[1] = -.8f;
  roi.cone_center_[2] = -std::sqrt(1 - .3f * .3f - .8f * .8f);
  roi.cone_radius_rad_ = .35f;
  roi.cone_ring_count_ = 7;
  const ref::Vec center{ roi.cone_center_[0], roi.cone_center_[1], roi.cone_center_[2] };
  double expected_y = 0;
  size_t hits = 0;
  for (size_t i = 0; i < before.size(); ++i) {
    EXPECT_EQ(after[i].word, before[i].word);
    EXPECT_EQ(after[i].wavelength, before[i].wavelength);
    EXPECT_NEAR(after[i].weight, before[i].weight, before[i].weight * 2e-5);
    const auto expected = ref::RotateZ(before[i].direction, angle);
    for (size_t k = 0; k < 3; ++k) {
      EXPECT_NEAR(after[i].direction[k], expected[k], 3e-6) << "emission " << i << ", component " << k;
    }
    if (ref::Dot(center, expected) >= std::cos(double(roi.cone_radius_rad_))) {
      expected_y += ref::Y(before[i].wavelength) * before[i].weight;
      ++hits;
    }
  }
  EXPECT_GT(hits, 0u);
  EXPECT_LT(hits, before.size());
  const auto histogram = Histogram(rotated, rotated_scene, roi);
  EXPECT_NEAR(Selected(histogram, members), expected_y, expected_y * 3e-5);
}

TEST(LampSelectedContributions, RealPlacementsCloseGeometryAndConserveDistanceDensityIncludingTails) {
  auto scene = Scene();
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  const auto run = ref::Trace(scene, 7721);
  ASSERT_EQ(run.events.size(), 1u);
  ASSERT_FALSE(run.events.front().empty());
  const auto members = ref::SideMembers();
  // The real traced events enter the production Space-2 sampler. No duplicate
  // tracer, synthetic optical pair or production closure/weight helper is used.
  for (bool finite : { false, true }) {
    auto lamp = *scene.light_source_.lamp_;
    lamp.radius_ = finite ? .3f : 0;
    lamp.range_ = finite ? 15 : 0;
    lamp.z_min_ = finite ? std::optional<float>(-3) : std::nullopt;
    lamp.z_max_ = finite ? std::optional<float>(25) : std::nullopt;
    lamp.extinction_ = finite ? .01f : 0;
    if (finite) {
      lamp.beam_ = lumice::LampBeam{ 110, 20, 17 };
    }
    lumice::DivergentEventSampler sampler(lamp, scene.ms_[0].setting_[0].crystal_.axis_);
    if (sampler.Kind() != dv::Sampler::kToroid) {
      ADD_FAILURE() << "expected isotropic toroid sampler";
      continue;
    }
    lumice::RandomNumberGenerator rng(8347);
    ref::DistanceBudget budget;
    double independent_y = 0;
    size_t accepted = 0;
    double maximum_source_offset = 0;
    const double pi = std::acos(-1.0), altitude = lamp.altitude_ * pi / 180, azimuth = lamp.azimuth_ * pi / 180;
    const ref::Vec center{ lamp.distance_ * std::cos(altitude) * std::cos(azimuth),
                           lamp.distance_ * std::cos(altitude) * std::sin(azimuth),
                           lamp.distance_ * std::sin(altitude) };
    for (const auto& event : run.events.front()) {
      if (!ref::Contains(members, event.word)) {
        continue;
      }
      const auto placements = sampler.Sample(event.optical, rng);
      for (int i = 0; i < placements.count; ++i) {
        const auto& p = placements.placements[i];
        const auto closure = ref::Reconstruct(event.optical, p);
        EXPECT_LT(closure.direction_error, 5e-5);
        EXPECT_NEAR(ref::Norm(ref::Convert(p.sky)), 1, 2e-6);
        EXPECT_NEAR(ref::Norm(ref::Convert(p.incident)), 1, 2e-6);
        ref::Vec offset{};
        for (size_t k = 0; k < 3; ++k) {
          offset[k] = closure.source[k] - center[k];
        }
        maximum_source_offset = std::max(maximum_source_offset, ref::Norm(offset));
        EXPECT_LE(ref::Norm(offset), lamp.radius_ + 1e-4);
        EXPECT_GT(p.a, 0);
        EXPECT_GT(p.b, 0);
        if (finite) {
          EXPECT_LE(ref::Norm(closure.position), lamp.range_ + 1e-4);
          EXPECT_GE(closure.position[2], *lamp.z_min_ - 1e-5);
          EXPECT_LE(closure.position[2], *lamp.z_max_ + 1e-5);
          const double tilt = 20 * pi / 180, beam_az = 17 * pi / 180;
          const double local_x = -std::sin(tilt) * std::cos(beam_az), local_y = std::sin(tilt) * std::sin(beam_az);
          const ref::Vec beam{ local_x * std::cos(azimuth) - local_y * std::sin(azimuth),
                               local_x * std::sin(azimuth) + local_y * std::cos(azimuth), -std::cos(tilt) };
          EXPECT_GE(ref::Dot(beam, ref::Convert(p.incident)), std::cos(110 * pi / 180) - 1e-5);
        }
        const double expected = ref::BandMass(event.optical, ref::Norm(closure.source)) /
                                lumice::DivergentEventSampler::kReuse * std::exp(-lamp.extinction_ * (p.a + p.b));
        EXPECT_NEAR(p.weight, expected, expected * 5e-5);
        independent_y += .9949501 * expected;
        budget.Add(p, .9949501 * p.weight);
        ++accepted;
      }
    }
    EXPECT_GT(accepted, 100u);
    EXPECT_EQ(maximum_source_offset > .15, finite);
    EXPECT_NEAR(budget.total, independent_y, independent_y * 5e-5);
    double integrated = budget.mass.front() + budget.mass.back();
    for (size_t i = 1; i < budget.edges.size(); ++i) {
      const double width = budget.edges[i] - budget.edges[i - 1];
      const double per_metre = budget.mass[i] / width;
      integrated += per_metre * width;
    }
    EXPECT_NEAR(integrated, independent_y, independent_y * 5e-5);
    EXPECT_NEAR(budget.brush + budget.complement, independent_y, independent_y * 5e-5);
    EXPECT_NEAR(budget.range, budget.mass[0] + budget.mass[1] + budget.mass[2] + budget.mass[3], budget.total * 1e-7);
    if (!finite) {
      EXPECT_GT(budget.mass.front(), 0);
      EXPECT_GT(budget.mass.back(), 0);
      EXPECT_GT(budget.complement, 0);
    }
  }
}

TEST(LampSelectedContributions, ObservedAsymmetricPyramidMemberIsNotItsLabelBasalPartner) {
  auto scene = Scene();
  scene.ms_[0].setting_.resize(1);
  scene.ray_num_ = 1024;
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  scene.ms_[0].setting_[0].crystal_.param_ = Json::parse(R"({"prism_h":1,"upper_h":0.4,"lower_h":0.2,
    "upper_wedge_angle":28,"lower_wedge_angle":35})")
                                                 .get<lumice::PyramidCrystalParam>();
  const auto run = ref::Trace(scene, 9337);
  ASSERT_EQ(run.events.size(), 1u);
  Word observed;
  for (const auto& event : run.events.front()) {
    if (event.word.size() == 2 && event.word[0] >= 13 && event.word[0] <= 18 && event.word[1] >= 3 &&
        event.word[1] <= 8) {
      observed = event.word;
      break;
    }
  }
  ASSERT_EQ(observed.size(), 2u);
  const auto histogram = Histogram(run, scene, {});
  const auto& params = histogram.reduce_ctx_.crystal_params_.at(7);
  const auto& crystal = run.batches.front().crystals_.front();
  const auto physical = crystal.ExpandRaypath(observed, lumice::FilterConfig::kSymB, params.sigma_a,
                                              params.d_applicable, params.p_retained, params.b_applicable);
  EXPECT_EQ(physical, (std::vector<Word>{ observed }));
  const auto label_gate = lumice::DeriveSymmetryGating(lumice::SymmetrySemantics::kLabel, crystal.GeomSymmetry(),
                                                       scene.ms_[0].setting_[0].crystal_.axis_);
  const auto labels =
      lumice::ExpandRaypathByPeriod(observed, lumice::FilterConfig::kSymB, params.sigma_a, params.d_applicable,
                                    label_gate.p_retained, label_gate.b_applicable, 6, label_gate.geom);
  const Word basal_partner{ static_cast<lumice::IdType>(observed[0] + 10), observed[1] };
  EXPECT_TRUE(ref::Contains(labels, basal_partner));
  EXPECT_FALSE(ref::Contains(physical, basal_partner));
  double expected = 0;
  for (const auto& event : run.events.front()) {
    if (event.word == observed) {
      expected += .9949501 * ref::BandMass(event.optical, 20);
    }
  }
  EXPECT_GT(expected, 0);
  const auto grouped = lumice::ReduceRaypathHistogram(histogram, lumice::FilterConfig::kSymB);
  EXPECT_NEAR(Selected(grouped, { observed }), expected, expected * 8e-5);
}

TEST(LampSelectedContributions, RealBasalPartnersMergeUnderPhysicalB) {
  auto scene = Scene();
  scene.ray_num_ = 16384;
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1 } };
  const auto run = ref::Trace(scene, 5381);
  ASSERT_EQ(run.events.size(), 1u);
  ASSERT_EQ(run.batches.size(), 1u);
  // Unlike a side-to-side path, B changes these ordered literal faces. Both
  // partners must actually contribute before checking their physical merge.
  const std::vector<Word> members{ { 1, 3 }, { 2, 3 } };
  std::map<Word, double> expected;
  for (const auto& event : run.events.front()) {
    if (ref::Contains(members, event.word)) {
      expected[event.word] += .9949501 * ref::BandMass(event.optical, 20);
    }
  }
  const auto histogram = Histogram(run, scene, {});
  for (const auto& word : members) {
    EXPECT_GT(expected[word], 0);
    EXPECT_NEAR(Selected(histogram, { word }), expected[word], expected[word] * 8e-5);
  }
  const auto& params = histogram.reduce_ctx_.crystal_params_.at(7);
  const auto& crystal = run.batches.front().crystals_.front();
  auto expanded = crystal.ExpandRaypath({ 1, 3 }, lumice::FilterConfig::kSymB, params.sigma_a, params.d_applicable,
                                        params.p_retained, params.b_applicable);
  std::sort(expanded.begin(), expanded.end());
  EXPECT_EQ(expanded, members);
  const auto grouped = lumice::ReduceRaypathHistogram(histogram, lumice::FilterConfig::kSymB);
  const double energy = expected[members[0]] + expected[members[1]];
  EXPECT_NEAR(Selected(grouped, { members[0] }), energy, energy * 8e-5);
}
