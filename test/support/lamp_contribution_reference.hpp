#ifndef LUMICE_TEST_SUPPORT_LAMP_CONTRIBUTION_REFERENCE_HPP_
#define LUMICE_TEST_SUPPORT_LAMP_CONTRIBUTION_REFERENCE_HPP_

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <thread>
#include <vector>

#include "config/config_manager.hpp"
#include "core/divergent_sampler.hpp"
#include "core/simulator.hpp"
#include "util/queue.hpp"

namespace lumice::test::lamp_reference {
using Word = std::vector<IdType>;
using Vec = std::array<double, 3>;
inline double Dot(Vec a, Vec b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
inline double Norm(Vec a) {
  return std::sqrt(Dot(a, a));
}
inline Vec Convert(divergent::Vec3 v) {
  return { v.x, v.y, v.z };
}
inline Vec Apply(const divergent::Mat3& r, Vec v) {
  return { r.m[0] * v[0] + r.m[1] * v[1] + r.m[2] * v[2], r.m[3] * v[0] + r.m[4] * v[1] + r.m[5] * v[2],
           r.m[6] * v[0] + r.m[7] * v[1] + r.m[8] * v[2] };
}
struct Event {
  divergent::Event optical;
  Word word;
  size_t root;
  size_t crystal_idx;
  float root_weight;
};
struct Run {
  std::vector<std::vector<Event>> events;
  std::vector<std::map<size_t, size_t>> roots_by_crystal;
  std::vector<SimData> batches;
};
inline void Observe(void* context, const RayBuffer& history) {
  auto& result = *static_cast<Run*>(context);
  auto& events = result.events.emplace_back();
  auto& roots = result.roots_by_crystal.emplace_back();
  for (size_t i = 0; i < history.size_; ++i) {
    const auto& exit = history[i];
    if (exit.prev_ray_idx_ == kInfSize) {
      ++roots[exit.crystal_idx_];
    }
    if (!exit.IsOutgoing()) {
      continue;
    }
    const auto& incident = history[exit.root_ray_idx_];
    const auto& path = history.RecorderAt(i);
    events.push_back(
        { { { incident.d_[0], incident.d_[1], incident.d_[2] }, { exit.d_[0], exit.d_[1], exit.d_[2] }, exit.w_ },
          Word(path.data_, path.data_ + path.size_),
          exit.root_ray_idx_,
          incident.crystal_idx_,
          incident.w_ });
  }
}
// Production Simulator, forced onto the discovery CPU route. The observer only
// retains optical events; it does not trace, reweight, filter or place rays.
inline Run Trace(const SceneConfig& scene, uint32_t seed, size_t capacity = 65536) {
  auto input = std::make_shared<Queue<SimBatch>>();
  auto output = std::make_shared<Queue<SimData>>();
  Simulator simulator(input, output, seed);
  simulator.SetAnalysisForceCpu(true);
  simulator.SetAnalysisChainId(true, FilterConfig::kSymNone, capacity);
  Run result;
  simulator.SetAllDataObserverForTest(Observe, &result);
  SimBatch batch;
  batch.scene_ = std::make_shared<const SceneConfig>(scene);
  batch.ray_num_ = scene.ray_num_;
  input->Emplace(std::move(batch));
  input->Emplace(SimBatch{});
  std::thread worker([&] { simulator.Run(); });
  worker.join();
  while (!output->Empty()) {
    result.batches.push_back(output->Get());
  }
  return result;
}
// Isotropic, point lamp, unclipped whole-sky integral of a real optical exit.
// Integrating w/[2*pi*D*sin(alpha)*sin(delta)] against sin(alpha)dalpha dphi
// gives w*delta/[D*sin(delta)]. No production geometry/weight helper is used.
inline double BandMass(const divergent::Event& event, double distance) {
  const auto u = Convert(event.u), v = Convert(event.v);
  const Vec cross{ u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
  const double sine = Norm(cross);
  return sine > 0 ? event.weight * std::atan2(sine, Dot(u, v)) / (distance * sine) : 0;
}
// CIE 1931 2-degree tabulated Y, independently pinned at the three fixture
// wavelengths. Values are linear photometry, without display normalization.
inline double Y(float wavelength) {
  const int nm = static_cast<int>(std::floor(wavelength + .5));
  return nm == 450 ? .038 : nm == 550 ? .9949501 : nm == 650 ? .107 : 0;
}
inline bool Contains(const std::vector<Word>& members, const Word& word) {
  return std::find(members.begin(), members.end(), word) != members.end();
}
struct Emission {
  Vec direction;
  float weight;
  float wavelength;
  Word word;
};
// Preserve delivery order and literal identity, including chain-table deltas
// carried across wavelengths. No geometry or direction is inferred here.
inline std::vector<Emission> SelectedEmissions(const Run& run, const std::vector<Word>& members) {
  std::map<uint32_t, Word> words;
  std::vector<Emission> result;
  for (const auto& data : run.batches) {
    for (const auto& entry : data.chain_id_table_delta_) {
      words[entry.id] = entry.segment;
    }
    for (size_t i = 0; i < data.outgoing_w_.size(); ++i) {
      const auto& word = words.at(data.outgoing_chain_id_[i]);
      if (Contains(members, word)) {
        result.push_back({ { data.outgoing_d_[3 * i], data.outgoing_d_[3 * i + 1], data.outgoing_d_[3 * i + 2] },
                           data.outgoing_w_[i],
                           data.curr_wl_,
                           word });
      }
    }
  }
  return result;
}
// Independent rigid rotation of world propagation vectors. With an isotropic
// point lamp and no clipping, rotating the source must rotate its selected sky.
inline Vec RotateZ(Vec v, double angle) {
  return { std::cos(angle) * v[0] - std::sin(angle) * v[1], std::sin(angle) * v[0] + std::cos(angle) * v[1], v[2] };
}
// A literal P/D orbit for a regular side-face 22-degree path. B leaves these
// face labels unchanged. This enumeration does not call the symmetry engine.
inline std::vector<Word> SideMembers() {
  std::vector<Word> result;
  for (int i = 0; i < 6; ++i) {
    for (int step : { 2, 4 }) {
      result.push_back({ static_cast<IdType>(3 + i), static_cast<IdType>(3 + (i + step) % 6) });
    }
  }
  return result;
}
struct Closure {
  Vec position;
  Vec source;
  double direction_error;
};
inline Closure Reconstruct(const divergent::Event& event, const divergent::Placement& p) {
  const auto sky = Convert(p.sky), incident = Convert(p.incident);
  const auto u = Apply(p.pose, Convert(event.u)), v = Apply(p.pose, Convert(event.v));
  Closure out{};
  for (size_t k = 0; k < 3; ++k) {
    out.position[k] = p.b * sky[k];  // X = O + b*sky; solver O is zero.
    out.source[k] = out.position[k] - p.a * incident[k];
    out.direction_error = std::max({ out.direction_error, std::abs(u[k] - incident[k]), std::abs(v[k] + sky[k]) });
  }
  return out;
}
// A distance density needs both tails and bin widths. This is a test oracle,
// not a candidate shipped representation. No finite range is silently imposed.
struct DistanceBudget {
  std::vector<double> edges{ 1, 4, 10, 15, 18 };
  std::vector<double> mass = std::vector<double>(edges.size() + 1);
  double brush = 0, complement = 0, range = 0, total = 0;
  void Add(const divergent::Placement& p, double y) {
    const size_t bin = std::upper_bound(edges.begin(), edges.end(), p.b) - edges.begin();
    mass[bin] += y;
    total += y;
    (p.b >= 4 && p.b < 15 ? brush : complement) += y;
    if (Norm({ p.b * double(p.sky.x), p.b * double(p.sky.y), p.b * double(p.sky.z) }) <= 15) {
      range += y;
    }
  }
};
}  // namespace lumice::test::lamp_reference
#endif
