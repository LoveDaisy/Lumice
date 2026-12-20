#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

#include "analytic/entry_measure.hpp"
#include "core/backend/wl_pool.hpp"
#include "core/filter_spec.hpp"
#include "core/lamp_path_plan.hpp"
#include "core/optics.hpp"
#include "core/shared/filter_shared.h"

namespace lumice {
namespace {
namespace dv = divergent;
constexpr uint8_t kPbd = sym::kSymP | sym::kSymB | sym::kSymD;

struct Scene {
  Crystal crystal = Crystal::CreatePrism(1);
  PrismCrystalParam prism{};
  AxisDistribution axis{};
  FilterConfig filter{};
  std::vector<WlEntry> pool{ WlEntry{ 1.31f, 1, 1, 1, 1 } };
  dv::LampPlan plan{};

  explicit Scene(std::vector<IdType> path) {
    for (auto& d : prism.d_) {
      d.center = 1;
    }
    axis.azimuth_dist = { DistributionType::kUniform, 0, 360 };
    axis.roll_dist = axis.azimuth_dist;
    axis.latitude_dist = { DistributionType::kGaussian, 0, 1 };
    filter.symmetry_ = kPbd;
    filter.param_ = SimpleFilterParam{ RaypathFilterParam{ path } };
  }

  DeviceFilterDesc Descriptor() const { return detail::BuildDeviceFilterDesc(filter, crystal, axis); }
  const char* Build() { return MakeLampPlan(prism, crystal, Descriptor(), pool, 1, false, plan); }
};

// Enumerate actual polygon strings, not group actions. In particular D may be
// inactive, rotate the mirror axis, or stabilize a word already reached by P.
void CheckOrbit(Scene& s) {
  ASSERT_EQ(s.Build(), nullptr);
  const auto desc = s.Descriptor();
  const auto spec = FilterSpec::Create(s.filter, s.crystal, s.axis);
  const auto fn = detail::BuildDeviceGetFnBytes(s.crystal);
  std::set<uint32_t> expected, actual;
  for (uint32_t i = 0; i < s.plan.count; ++i) {
    actual.insert(s.plan.paths[i].polygons);
  }
  ASSERT_EQ(actual.size(), s.plan.count);
  const auto len = std::get<RaypathFilterParam>(std::get<SimpleFilterParam>(s.filter.param_)).raypath_.size();
  ASSERT_LE(len, dv::kLampMaxHits);
  for (uint32_t word = 0; word < (1u << (3 * len)); ++word) {
    uint32_t packed = 0;
    uint8_t poly[dv::kLampMaxHits]{};
    RaypathRecorder rec;
    rec.Clear();
    for (size_t i = 0; i < len; ++i) {
      poly[i] = (word >> (3 * i)) & 7u;
      packed |= (poly[i] + 1u) << (4 * i);
      rec << s.crystal.GetFn(poly[i]);
    }
    const bool accepted = spec->Check(RaySeg{}, rec);
    if (accepted != lm_filter::DeviceFilterCheck(desc, nullptr, nullptr, poly, static_cast<uint32_t>(len), fn.data(), 0,
                                                 nullptr, 0)) {
      ADD_FAILURE() << "CPU/device filter disagreement at " << packed;
      continue;
    }
    if (accepted) {
      expected.insert(packed);
    }
  }
  EXPECT_EQ(actual, expected);
}

TEST(LampPathPlan, LiteralOwnershipMatchesBothGates) {
  Scene column({ 3, 1, 5, 8, 2 });
  for (uint8_t mask = 0; mask <= kPbd; ++mask) {
    column.filter.symmetry_ = mask;
    CheckOrbit(column);
  }
  EXPECT_EQ(column.plan.count, 24u);
  column.axis.roll_dist = { DistributionType::kGaussian, 17, 1 };
  CheckOrbit(column);
  EXPECT_EQ(column.plan.count, 12u);
  column.axis.roll_dist.center = 30;
  CheckOrbit(column);
  Scene fixed({ 3, 1, 6 });
  CheckOrbit(fixed);
  EXPECT_EQ(fixed.plan.count, 12u);
}

// Follow the refracted child at entry, then the reflected child until
// transmission at the last face. The CPU finds the next face among ALL planes.
bool Follows(const Crystal& crystal, uint32_t word, float n, float* dir, float* point) {
  float outgoing[6], weights[2], pos[3], unit = 1;
  auto face = static_cast<IdType>((word & 15u) - 1);
  bool entering = true;
  while (word) {
    if (face + 1u != (word & 15u)) {
      return false;
    }
    word >>= 4;
    HitSurface(crystal, n, 1, float_bf_t(dir), float_bf_t(&unit), id_bf_t(&face), { outgoing, 3 * sizeof(float) },
               float_bf_t(weights));
    if (!word) {
      return weights[1] > 0;
    }
    std::copy_n(outgoing + (entering ? 3 : 0), 3, dir);
    entering = false;
    IdType next;
    Propagate(crystal, 1, 1, float_bf_t(dir), float_bf_t(point), float_bf_t(&unit), id_bf_t(&face), float_bf_t(pos),
              id_bf_t(&next));
    if (next == kInvalidId) {
      return false;
    }
    face = next;
    std::copy_n(pos, 3, point);
  }
  return false;
}

bool Contains(dv::LampRange range, float x) {
  return x >= range.lo && x <= range.hi;
}

void CheckSupport(const Scene& s, const dv::LampPath& path, float n) {
  analytic::CrystalShape shape;
  shape.height = 1;
  std::fill_n(shape.face_distance, 6, 1.0);
  analytic::FaceNormalTable normals;
  analytic::FacePolygonTable polygons;
  ASSERT_EQ(analytic::BuildFaceNormals(shape, &normals, &polygons), analytic::Status::kOk);
  std::vector<int> faces;
  for (auto word = path.polygons; word; word >>= 4) {
    faces.push_back(s.crystal.GetFn((word & 15u) - 1));
  }
  int slots[dv::kLampMaxHits];
  const int len = static_cast<int>(faces.size());
  ASSERT_EQ(analytic::ResolveFaceSequence(normals, faces.data(), len, slots), analytic::Status::kOk);
  analytic::Corridor corridor(normals, polygons, slots, len);
  const int entry = faces.front() - 3;
  const double nx = kHexFaceCos[entry], ny = kHexFaceSin[entry];
  ASSERT_FLOAT_EQ(path.nx, static_cast<float>(nx));
  ASSERT_FLOAT_EQ(path.ny, static_cast<float>(ny));
  int directions = 0, points = 0;
  // Coarse air disk plus both signs of the rare side-to-basal band. Neither
  // grid is derived from the proposal, so shrinking it cannot hide the loss.
  for (int grid = 0; grid < (len == 5 ? 2 : 1); ++grid) {
    for (int i = -10; i < 10; ++i) {
      const float z = grid == 0 ? (i + 0.5f) / 10 : std::copysign(.834f + .004f * std::abs(i + .5f), i + .5f);
      for (int j = -10; j < 10; ++j) {
        const float t = grid == 0 ? (j + .5f) / 10 : std::copysign(.487f + .005f * std::abs(j + .5f), j + .5f);
        const double x2 = 1. - double(z) * z - double(t) * t;
        if (x2 <= 0) {
          continue;
        }
        const double x = -std::sqrt(x2);
        const double u[] = { x * nx - t * ny, x * ny + t * nx, z };
        const bool covered =
            Contains(dv::LampZRange(path, n), path.z_sign < 0 ? -z : z) && Contains(dv::LampTRange(path, n, z), t);
        if (corridor.OverlapMargin(u, n) > 0) {
          ++directions;
          if (!covered) {
            ADD_FAILURE() << "lost direction z=" << z << " t=" << t;
          }
        }
        const auto yr = dv::LampYRange(path, n, z, t);
        // Probe outside each proposed edge as well as across the full face.
        for (float y :
             { -.245f, -.225f, -.145f, -.041f, .041f, .145f, .225f, .245f, yr.lo - .00005f, yr.hi + .00005f }) {
          if (std::abs(y) >= dv::kLampHalfWidth) {
            continue;
          }
          for (float h : { -.42f, -.16f, .08f, .29f, .47f }) {
            float dir[] = { float(u[0]), float(u[1]), z };
            float p[] = { float(dv::kLampApothem * nx - y * ny), float(dv::kLampApothem * ny + y * nx), h };
            if (Follows(s.crystal, path.polygons, n, dir, p)) {
              ++points;
              if (!covered || !Contains(yr, y)) {
                ADD_FAILURE() << "lost point " << z << ' ' << t << ' ' << y << ' ' << h;
              }
            }
          }
        }
      }
    }
  }
  EXPECT_GT(directions, 0);
  EXPECT_GT(points, 0);
}

TEST(LampPathPlan, ProposalContainsIndependentCorridorAndCpuHits) {
  for (const auto& path : std::vector<std::vector<IdType>>{
           { 3, 1, 5, 8, 2 }, { 3, 5 }, { 3, 1, 6 }, { 3, 5, 7, 1, 3, 5 }, { 3, 5, 7, 3, 5, 7, 3 } }) {
    Scene s(path);
    if (const auto* error = s.Build()) {
      ADD_FAILURE() << error;
      continue;
    }
    CheckOrbit(s);
    for (uint32_t i = 0; i < s.plan.count; ++i) {
      SCOPED_TRACE(s.plan.paths[i].polygons);
      for (float wl : { 410.f, 710.f }) {
        CheckSupport(s, s.plan.paths[i], s.crystal.GetRefractiveIndex(wl));
      }
    }
  }
}

// End-to-end check of the shared draw, including the reciprocal proposal
// density. Undo A_proj/(S/2) to recover the old uniform-sphere hit probability.
// Reproduce the 32^3 midpoint count with test/support/lamp_31582_oracle.py.
// This is a geometry count before Fresnel attenuation.
TEST(LampPathPlan, DrawRecoversOrdinaryGeometricMeasure) {
  Scene s({ 3, 1, 5, 8, 2 });
  ASSERT_EQ(s.Build(), nullptr);
  constexpr uint32_t kDraws = 131072;
  double sum = 0;
  for (uint32_t i = 0; i < kDraws; ++i) {
    lm_pcg::PcgStream rng{ 1387, i, 0 };
    const float n = s.crystal.GetRefractiveIndex(380.f + (i % 64 + .5f) * 6.25f);
    float d[3]{}, p[3]{};
    uint32_t word = 0;
    const float weight = dv::SampleLampPath(s.plan, n, rng, d, p, word);
    if (!word) {
      if (weight != 0) {
        ADD_FAILURE() << "miss has weight";
      }
      continue;
    }
    const auto polygon = dv::LampEntryPolygon(word);
    if (polygon >= 8 || weight <= 0) {
      ADD_FAILURE() << "invalid directed root";
      continue;
    }
    const float* normal = s.crystal.GetPolygonFaceNormal() + 3 * polygon;
    const float radial = normal[0] * p[0] + normal[1] * p[1];
    if (std::abs(radial - dv::kLampApothem) > 1e-6f || std::abs(p[2]) > .5f) {
      ADD_FAILURE() << "off entry face";
      continue;
    }
    double projected = 1.5 * dv::kLampApothem * std::abs(d[2]);
    for (int j = 0; j < 6; ++j) {
      projected += .5 * std::max(0., -kHexFaceCos[j] * d[0] - kHexFaceSin[j] * d[1]);
    }
    if (Follows(s.crystal, word, n, d, p)) {
      sum += weight * 1.5 * (1 + dv::kLampApothem) / projected;
    }
  }
  // Roughly 16k hits; allow 6% for MC noise and the discretized wavelength pool.
  EXPECT_NEAR(sum * 2e8 / kDraws, 402.55, 24.);
  EXPECT_EQ(dv::LampEntryPolygon(0), 0xffffffffu);
}

TEST(LampPathPlan, UnsupportedDispatchClearsPreviousLiteralSet) {
  Scene s({ 3, 5 });
  ASSERT_EQ(s.Build(), nullptr);
  auto reject = [&](const CrystalParam& param, DeviceFilterDesc filter, size_t populations = 1, bool injected = false) {
    s.plan.count = 1;
    EXPECT_NE(MakeLampPlan(param, s.crystal, filter, s.pool, populations, injected, s.plan), nullptr);
    EXPECT_EQ(s.plan.count, 0u);
  };
  const auto f = s.Descriptor();
  reject(s.prism, f, 2);
  reject(s.prism, f, 1, true);
  reject(PyramidCrystalParam{}, f);
  auto prism = s.prism;
  prism.h_.type = DistributionType::kUniform;
  reject(prism, f);
  prism = s.prism;
  prism.sync_group_[0] = prism.sync_group_[kShapeScalarFace0] = 1;
  reject(prism, f);
  prism = s.prism;
  prism.d_[1].center = .9f;
  reject(prism, f);
  prism = s.prism;
  for (float h : { .04f, 5.1f }) {
    prism.h_.center = h;
    reject(prism, f);
  }
  auto desc = f;
  desc.action = 1;
  reject(s.prism, desc);
  desc = f;
  desc.type = kDeviceFilterTypeComplex;
  reject(s.prism, desc);
  desc = f;
  desc.canonical_bytes[0] = 1;
  reject(s.prism, desc);
  desc = f;
  desc.canonical_bytes[1] = 9;
  reject(s.prism, desc);
  desc = f;
  desc.fn_period = -1;
  reject(s.prism, desc);
  desc = f;
  for (int len : { 1, 8 }) {
    desc.canonical_len = static_cast<uint8_t>(len);
    reject(s.prism, desc);
  }
  s.pool.push_back(s.pool.front());
  for (float n : { 1.2f, 1.4f }) {
    s.pool.back().n_idx = n;
    reject(s.prism, f);
  }
  s.pool.clear();
  reject(s.prism, f);
}
}  // namespace
}  // namespace lumice
