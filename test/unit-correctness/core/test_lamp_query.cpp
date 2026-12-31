#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <set>
#include <thread>

#include "config/config_manager.hpp"
#include "core/lamp_query.hpp"

namespace {
using lumice::LampQueryRequest;
using lumice::LampQuerySession;
using lumice::SelectedLampResult;
constexpr double kPi = 3.14159265358979323846;

lumice::SceneConfig Scene(double distance = 20, double height = .3) {
  auto j = nlohmann::json::parse(R"({"crystal":[{"id":7,"type":"prism","shape":{"height":0.3},
    "axis":{"zenith":{"type":"uniform","mean":90,"std":180}}}],"filter":[],"render":[],
    "scene":{"ray_num":2048,"max_hits":8,"light_source":{"type":"lamp","altitude":15,
      "azimuth":27,"distance":20,"radius":0.15,"range":0,"extinction":0,
      "spectrum":[{"wavelength":550.2,"weight":1.3}]},
      "scattering":[{"prob":0,"entries":[{"crystal":7,"proportion":1}]}]}})");
  j["crystal"][0]["shape"]["height"] = height;
  j["scene"]["light_source"]["distance"] = distance;
  return j.get<lumice::ConfigManager>().scene_;
}
lumice::SelectedLampRequest Request() {
  lumice::SelectedLampRequest r;
  r.capture_id = 71;
  r.discovery_generation = 19;
  r.crystal_id = 7;
  r.representative = { 3, 5 };
  r.physical_symmetry = 7;
  r.replications = 8;
  r.roots_per_replication = 2048;
  r.batch_roots = 256;
  r.memory_bytes = 64 * 1024 * 1024;
  return r;
}
std::shared_ptr<const SelectedLampResult> Side() {
  static auto source = lumice::RunSelectedLamp(Scene(), Request());
  return source;
}
std::shared_ptr<const lumice::LampQueryResult> Query(std::shared_ptr<const SelectedLampResult> source,
                                                     LampQueryRequest q = {}) {
  LampQuerySession session;
  return session.Replace(std::move(source), std::move(q))->Run();
}
lumice::SelectedLampRoi Cone(double altitude, double azimuth, double radius) {
  const double a = altitude * kPi / 180, b = azimuth * kPi / 180;
  lumice::SelectedLampRoi roi;
  roi.cone = true;
  roi.outgoing_center = { float(-std::cos(a) * std::cos(b)), float(-std::cos(a) * std::sin(b)), float(-std::sin(a)) };
  roi.radius_rad = float(radius * kPi / 180);
  return roi;
}
// Independent raw-event oracle: no query cells or reduction helpers used.
void Reconcile(const SelectedLampResult& source, const lumice::LampQueryResult& r,
               const LampQueryRequest& submitted = {}) {
  // Normalize the submitted input independently, never the returned request.
  auto q = submitted;
  EXPECT_EQ(r.request.roi.outgoing_center, submitted.roi.outgoing_center);
  EXPECT_EQ(r.request.roi.radius_rad, submitted.roi.radius_rad);
  const auto& sampled = source.Request().roi;
  if (q.roi.cone && !(sampled.cone && q.roi.outgoing_center == sampled.outgoing_center)) {
    auto& c = q.roi.outgoing_center;
    const float length = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
    for (auto& component : c) {
      component /= length;
    }
  }
  std::vector<size_t> ids;
  std::vector<long double> distance(q.distance_edges_m.size() + 1, 0);
  long double selected = 0, complement = 0, roi = 0;
  for (size_t i = 0; i < source.EventCount(); ++i) {
    const auto& e = source.EventAt(i);
    const auto& p = e.placement;
    const auto& c = q.roi.outgoing_center;
    const float dot = c[0] * -p.sky.x + c[1] * -p.sky.y + c[2] * -p.sky.z;
    if (q.roi.cone && dot < std::cos(q.roi.radius_rad)) {
      continue;
    }
    roi += e.y;
    bool inside = p.b >= q.lower_m && p.b < q.upper_m;
    const std::array<float, 3> x{ p.b * p.sky.x, p.b * p.sky.y, p.b * p.sky.z };
    for (const auto& plane : q.planes) {
      inside = inside && std::inner_product(plane.normal.begin(), plane.normal.end(), x.begin(), 0.0) <= plane.offset;
    }
    if (inside == q.complement) {
      complement += e.y;
      continue;
    }
    selected += e.y;
    ids.push_back(i);
    size_t bin = 0;
    for (double edge : q.distance_edges_m) {
      bin += p.b >= edge;
    }
    distance[bin] += e.y;
  }
  EXPECT_NEAR(r.roi.y, double(roi), double(roi) * 2e-12);
  EXPECT_NEAR(r.selected.y, double(selected), double(selected) * 2e-12);
  EXPECT_NEAR(r.complement.y, double(complement), double(complement) * 2e-12);
  EXPECT_NEAR(r.selected.y + r.complement.y, r.roi.y, r.roi.y * 2e-12);
  EXPECT_EQ(r.selected.events, ids.size());
  EXPECT_EQ(r.identities.size(), ids.size());
  for (size_t j = 0; j < r.identities.size(); ++j) {
    EXPECT_EQ(r.identities[j].run, source.RunId());
    EXPECT_EQ(r.identities[j].event, ids[j]);
    EXPECT_NE(source.Find(r.identities[j]), nullptr);
  }
  double exposure = 0;
  for (size_t i = 0; i < source.BatchCount(); ++i) {
    exposure += source.BatchAt(i).emitted_energy;
  }
  EXPECT_DOUBLE_EQ(r.exposure, exposure);
  EXPECT_NEAR(r.selected.contribution.value, double(selected) / exposure, double(selected) / exposure * 2e-12);
  long double integral = 0;
  for (size_t bin = 0; bin < distance.size(); ++bin) {
    const auto& d = r.distance[bin];
    EXPECT_NEAR(d.mass.y, double(distance[bin]), double(distance[bin]) * 2e-12);
    if (bin == 0 || bin == distance.size() - 1) {
      EXPECT_TRUE(std::isnan(d.y_per_m));
      integral += d.mass.y;
    } else {
      integral += d.y_per_m * (d.upper_m - d.lower_m);
    }
  }
  EXPECT_NEAR(double(integral), r.selected.y, r.selected.y * 2e-12);
  double sky = 0, per_sr = 0;
  for (size_t i = 0; i < r.sky.size(); ++i) {
    sky += r.sky[i].y;
    if (!r.sky_per_sr.empty()) {
      per_sr += r.sky_per_sr[i] * r.cell_steradians;
    }
  }
  EXPECT_NEAR(sky, r.selected.y, r.selected.y * 2e-12);
  if (!r.sky_per_sr.empty()) {
    EXPECT_NEAR(per_sr, r.selected.contribution.value, r.selected.contribution.value * 2e-12);
  }
}
}  // namespace

TEST(LampQuery, RealSamplesLinkSkyUnequalMetreBinsTailsAndBrushComplement) {
  const auto source = Side();
  ASSERT_TRUE(source->HasEstimate());
  const auto all = Query(source);
  ASSERT_TRUE(all->HasEstimate());
  ASSERT_GT(all->selected.events, 1000u);
  Reconcile(*source, *all);
  EXPECT_GT(all->distance.front().mass.y, 0);
  EXPECT_GT(all->distance.back().mass.y, 0);
  EXPECT_GT(all->attempted_roots, source->OpticalCount());
  EXPECT_GT(all->initialized_roots, 0u);
  EXPECT_EQ(all->attempted_roots, Request().replications * Request().roots_per_replication);
  LampQueryRequest q;
  q.roi = Cone(15, 40, 8);
  q.lower_m = 4;
  q.upper_m = 15;
  const auto brush = Query(source, q);
  ASSERT_TRUE(brush->HasEstimate());
  Reconcile(*source, *brush, q);
  q.complement = true;
  const auto complement = Query(source, q);
  Reconcile(*source, *complement, q);
  EXPECT_NEAR(brush->selected.y + complement->selected.y, brush->roi.y, brush->roi.y * 2e-12);
  EXPECT_NEAR(brush->selected.fraction.value + complement->selected.fraction.value, 1, 2e-12);
  EXPECT_GT(brush->selected.y, 0);
  EXPECT_GT(complement->selected.y, 0);
}

TEST(LampQuery, NearFarOneAngleAndSpatialSelectionsSurviveDisplayRotation) {
  auto source = Side();
  LampQueryRequest q;
  q.roi = Cone(15, 40, 8);
  q.upper_m = 6;
  auto near_result = Query(source, q);
  q.lower_m = 14;
  q.upper_m = INFINITY;
  auto far_result = Query(source, q);
  EXPECT_GT(near_result->selected.y, 0);
  EXPECT_GT(far_result->selected.y, 0);
  std::set<size_t> near_ids;
  for (const auto& id : near_result->identities) {
    near_ids.insert(id.event);
  }
  for (const auto& id : far_result->identities) {
    EXPECT_EQ(near_ids.count(id.event), 0u);
  }
  q.lower_m = 0;
  q.planes = { { { 0, 0, 1 }, 3 }, { { -1, 0, 0 }, -2 } };
  auto front = Query(source, q);
  Reconcile(*source, *front, q);
  q.sky.rotation = { 0, -1, 0, 1, 0, 0, 0, 0, 1 };
  auto rotated = Query(source, q);
  Reconcile(*source, *rotated, q);
  EXPECT_DOUBLE_EQ(front->selected.y, rotated->selected.y);
  EXPECT_GT(rotated->selected.y, 0);
  ASSERT_EQ(front->identities.size(), rotated->identities.size());
  for (size_t i = 0; i < front->identities.size(); ++i) {
    EXPECT_EQ(front->identities[i].event, rotated->identities[i].event);
  }
  // Quarter-turn shifts longitudes by one fourth of this even atlas.
  for (size_t row = 0; row < q.sky.rows; ++row) {
    for (size_t col = 0; col < q.sky.columns; ++col) {
      EXPECT_NEAR(front->sky[row * q.sky.columns + col].y,
                  rotated->sky[row * q.sky.columns + (col + q.sky.columns / 4) % q.sky.columns].y, 1e-12);
    }
  }
}

// Independent geometric oracle: order rays by half-plane and cross product,
// then count the longitude boundary rays passed. No inverse trig or query helper.
size_t GeometricSkyCell(const lumice::LampSkyGrid& grid, lumice::divergent::Vec3 sky) {
  const auto& m = grid.rotation;
  const double x = m[0] * sky.x + m[1] * sky.y + m[2] * sky.z;
  const double y = m[3] * sky.x + m[4] * sky.y + m[5] * sky.z;
  const double z = m[6] * sky.x + m[7] * sky.y + m[8] * sky.z;
  auto half = [](double a, double b) { return b < 0 || (b == 0 && a < 0) ? 0 : 1; };
  size_t column = 0;
  for (size_t edge = 1; edge < grid.columns; ++edge) {
    const double angle = -kPi + 2 * kPi * double(edge) / grid.columns;
    // Axis and diagonal boundaries have exact rays, independent of trig rounding.
    double ex = std::cos(angle), ey = std::sin(angle);
    if ((8 * edge) % grid.columns == 0) {
      const std::array<std::array<double, 2>, 8> octants{
        { { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 } }
      };
      ex = octants[8 * edge / grid.columns][0];
      ey = octants[8 * edge / grid.columns][1];
    }
    if (half(ex, ey) < half(x, y) ||
        (half(ex, ey) == half(x, y) && static_cast<long double>(ex) * y - static_cast<long double>(ey) * x >= 0)) {
      ++column;
    }
  }
  const double length = std::hypot(x, y, z);
  size_t row = 0;
  for (size_t edge = 1; edge < grid.rows; ++edge) {
    row += z >= (-1 + 2 * double(edge) / grid.rows) * length;
  }
  return row * grid.columns + column;
}

TEST(LampQuery, AtlasExactSeamSignedZerosAndAdjacentDirectionsUseGeometricSides) {
  // The smallest nonzero float rounds atan2 to +/-pi on common libms.
  // Its geometric side must survive, as must ordinary nearby directions.
  const float tiny = std::nextafter(0.0f, 1.0f);
  const std::vector<lumice::divergent::Vec3> directions{ { -1, +0.0f, 0 }, { -1, -0.0f, 0 },  { -1, tiny, 0 },
                                                         { -1, -tiny, 0 }, { -1, 1e-14f, 0 }, { -1, -1e-14f, 0 },
                                                         { 1, 0, 0 },      { 0, -1, 0 },      { 0, 1, 0 },
                                                         { -1, -1, 0 },    { 1, -1, 0 },      { 1, 1, 0 },
                                                         { -1, 1, 0 } };
  for (size_t columns : { 1u, 2u, 7u, 64u, 127u }) {
    for (size_t turn = 0; turn < 4; ++turn) {
      lumice::LampSkyGrid grid;
      grid.columns = columns;
      grid.rows = 4;
      const std::array<std::array<double, 9>, 4> rotations{ { { 1, 0, 0, 0, 1, -0.0, 0, 0, 1 },
                                                              { 0, -1, 0, 1, 0, 0, 0, 0, 1 },
                                                              { -1, 0, 0, 0, -1, 0, 0, 0, 1 },
                                                              { 0, 1, 0, -1, 0, 0, 0, 0, 1 } } };
      grid.rotation = rotations[turn];
      for (const auto& display : directions) {
        // Invert each quarter-turn by signed coordinate permutations.
        const std::array<lumice::divergent::Vec3, 4> world{ { display,
                                                              { display.y, -display.x, display.z },
                                                              { -display.x, -display.y, display.z },
                                                              { -display.y, display.x, display.z } } };
        const auto& d = world[turn];
        SCOPED_TRACE(::testing::Message() << columns << " columns, turn " << turn << ", direction " << d.x << ',' << d.y
                                          << ", sign " << std::signbit(d.y));
        if (turn == 0 && display.x < 0 && display.y == 0) {
          const auto& m = grid.rotation;
          const double y = m[3] * d.x + m[4] * d.y + m[5] * d.z;
          EXPECT_EQ(std::signbit(y), std::signbit(display.y));
        }
        EXPECT_EQ(lumice::detail::LampSkyCell(grid, d), GeometricSkyCell(grid, d));
      }
    }
  }
}

TEST(LampQuery, ActualRotatedCancellationSeamPreservesMassDistanceRoiAndIdentities) {
  const auto source = Side();
  ASSERT_TRUE(source->HasEstimate());
  // Locate a real direction for which a proper display rotation cancels y to
  // exactly +0 in double arithmetic. No event or retained producer is modified.
  size_t target = source->EventCount();
  LampQueryRequest q;
  for (size_t i = 0; i < source->EventCount(); ++i) {
    const auto& d = source->EventAt(i).placement.sky;
    const double h = std::hypot(double(d.x), double(d.y));
    if (h == 0 || d.x == 0 || d.y == 0) {
      continue;
    }
    // A 29-bit coefficient times a float is exactly representable in double.
    // Make either product exact so this also covers fused multiply-add orders.
    for (bool exact_first : { true, false }) {
      double a = std::ldexp(std::round(std::ldexp(d.x / h, 29)), -29);
      double b = std::ldexp(std::round(std::ldexp(d.y / h, 29)), -29);
      if (exact_first) {
        a = (b * d.x) / d.y;
      } else {
        b = (a * d.y) / d.x;
      }
      const double x = -a * d.x - b * d.y;
      const double y = b * d.x - a * d.y + 0.0 * d.z;
      if (x < 0 && y == 0 && !std::signbit(y) && b * d.x != 0 && std::abs(a * a + b * b - 1) < 1e-10) {
        target = i;
        q.sky.rotation = { -a, -b, 0, b, -a, 0, 0, 0, 1 };
        break;
      }
    }
    if (target != source->EventCount()) {
      break;
    }
  }
  ASSERT_LT(target, source->EventCount());
  const auto& event = source->EventAt(target);
  q.lower_m = event.placement.b;
  q.upper_m = std::nextafter(q.lower_m, INFINITY);
  q.distance_edges_m = { q.lower_m, q.upper_m };
  q.roi = { true, { -event.placement.sky.x, -event.placement.sky.y, -event.placement.sky.z }, .5f };
  q.planes = { { { 0, 0, 1 }, source->Position({ source->RunId(), target }).z } };
  const auto unrotated_request = [&] {
    auto r = q;
    r.sky.rotation = {};
    r.sky.rotation[0] = r.sky.rotation[4] = r.sky.rotation[8] = 1;
    return r;
  }();
  const auto unrotated = Query(source, unrotated_request);
  ASSERT_TRUE(unrotated->HasEstimate());
  Reconcile(*source, *unrotated, unrotated_request);
  ASSERT_GT(unrotated->selected.y, 0);
  ASSERT_TRUE(std::any_of(unrotated->identities.begin(), unrotated->identities.end(),
                          [&](const auto& id) { return id.event == target; }));
  const auto seam_rotation = q.sky.rotation;
  auto check_rotation = [&](double yaw) {
    SCOPED_TRACE(yaw);
    for (size_t k = 0; k < 3; ++k) {
      q.sky.rotation[k] = std::cos(yaw) * seam_rotation[k] - std::sin(yaw) * seam_rotation[k + 3];
      q.sky.rotation[k + 3] = std::sin(yaw) * seam_rotation[k] + std::cos(yaw) * seam_rotation[k + 3];
    }
    const auto& m = q.sky.rotation;
    const auto& d = event.placement.sky;
    const double projected_y = m[3] * d.x + m[4] * d.y + m[5] * d.z;
    if (yaw == 0) {
      ASSERT_EQ(projected_y, 0);
      EXPECT_FALSE(std::signbit(projected_y));
    } else {
      ASSERT_LT(projected_y * yaw, 0);
    }
    auto check_width = [&](size_t columns) {
      SCOPED_TRACE(columns);
      q.sky.columns = columns;
      EXPECT_EQ(GeometricSkyCell(q.sky, d) % columns, yaw < 0 ? columns - 1 : 0u);
      const auto rotated = Query(source, q);
      ASSERT_TRUE(rotated->HasEstimate());
      Reconcile(*source, *rotated, q);
      EXPECT_DOUBLE_EQ(rotated->selected.y, unrotated->selected.y);
      EXPECT_DOUBLE_EQ(rotated->roi.y, unrotated->roi.y);
      ASSERT_EQ(rotated->identities.size(), unrotated->identities.size());
      std::vector<double> mass(rotated->sky.size());
      std::vector<size_t> counts(rotated->sky.size());
      for (size_t j = 0; j < rotated->identities.size(); ++j) {
        const auto& id = rotated->identities[j];
        EXPECT_EQ(id.run, unrotated->identities[j].run);
        EXPECT_EQ(id.event, unrotated->identities[j].event);
        const auto& e = *source->Find(id);
        const auto cell = GeometricSkyCell(q.sky, e.placement.sky);
        mass[cell] += e.y;
        ++counts[cell];
      }
      for (size_t i = 0; i < mass.size(); ++i) {
        EXPECT_NEAR(rotated->sky[i].y, mass[i], std::abs(mass[i]) * 2e-12);
        EXPECT_EQ(rotated->sky[i].events, counts[i]);
      }
      for (size_t i = 0; i < rotated->distance.size(); ++i) {
        EXPECT_DOUBLE_EQ(rotated->distance[i].mass.y, unrotated->distance[i].mass.y);
        EXPECT_EQ(rotated->distance[i].mass.events, unrotated->distance[i].mass.events);
      }
    };
    for (size_t columns : { 1u, 7u, 64u, 127u }) {
      check_width(columns);
    }
  };
  for (double yaw : { 0.0, -1e-14, 1e-14 }) {
    check_rotation(yaw);
  }
}

TEST(LampQuery, ExactMetreBoundariesNarrowWeakEmptyAndLongDistance) {
  auto source = Side();
  ASSERT_GT(source->EventCount(), 100u);
  const double boundary = source->EventAt(100).placement.b;
  LampQueryRequest q;
  q.distance_edges_m = { boundary, std::nextafter(boundary, INFINITY), 1000 };
  q.lower_m = boundary;
  q.upper_m = std::nextafter(boundary, INFINITY);
  q.planes = { { { 0, 0, 1 }, source->Position({ source->RunId(), 100 }).z } };
  const auto exact = Query(source, q);
  Reconcile(*source, *exact, q);
  EXPECT_GT(exact->distance[1].mass.y, 0);
  EXPECT_DOUBLE_EQ(exact->distance[0].mass.y, 0);
  q = {};
  q.roi = Cone(15, 50, 2);
  auto narrow = Query(source, q);
  Reconcile(*source, *narrow, q);
  EXPECT_GT(narrow->selected.y, 0);
  auto request = Request();
  request.representative = { 3, 1, 5, 8, 2 };
  auto weak = lumice::RunSelectedLamp(Scene(20, 1), request);
  q.roi = Cone(15, 50, 5);
  auto weak_query = Query(weak, q);
  ASSERT_TRUE(weak_query->HasEstimate());
  Reconcile(*weak, *weak_query, q);
  EXPECT_GT(weak_query->selected.y, 0);
  q.lower_m = 100000;
  auto empty = Query(source, q);
  Reconcile(*source, *empty, q);
  EXPECT_EQ(empty->selected.events, 0u);
  EXPECT_EQ(empty->selected.contribution.precision, lumice::LampPrecision::kNoUsefulSamples);
  EXPECT_TRUE(std::isnan(empty->selected.contribution.standard_error));
  auto distant = lumice::RunSelectedLamp(Scene(200), Request());
  q = {};
  q.distance_edges_m = { 1, 20.14, 64, 128 };
  auto long_query = Query(distant, q);
  ASSERT_TRUE(long_query->HasEstimate());
  Reconcile(*distant, *long_query, q);
  EXPECT_GT(long_query->distance.back().mass.y, 0);
  double clipped = 0;
  for (size_t i = 1; i + 1 < long_query->distance.size(); ++i) {
    clipped += long_query->distance[i].mass.y;
  }
  EXPECT_LT(clipped, long_query->selected.y);
}

TEST(LampQuery, CoverageCapsIncompleteAndDiscoveryDiagnosticsAreDistinct) {
  auto request = Request();
  request.roi = { true, { .1f, .3f, .7f }, 1.0f };
  auto source = lumice::RunSelectedLamp(Scene(), request);
  ASSERT_TRUE(source->HasEstimate());
  auto whole = Query(source);
  EXPECT_EQ(whole->status, lumice::LampQueryStatus::kCoverageUnavailable);
  EXPECT_TRUE(std::isnan(whole->selected.contribution.value));
  LampQueryRequest q;
  q.roi = source->Request().roi;
  auto same = Query(source, q);
  EXPECT_TRUE(same->HasEstimate());
  EXPECT_TRUE(same->sky_per_sr.empty());
  q.roi = source->Request().roi;
  q.roi.radius_rad *= .2f;
  auto subset = Query(source, q);
  ASSERT_TRUE(subset->HasEstimate());
  Reconcile(*source, *subset, q);
  q = {};
  q.identity_limit = 3;
  auto capped = Query(Side(), q);
  EXPECT_TRUE(capped->HasEstimate());
  EXPECT_TRUE(capped->identities_capped);
  EXPECT_EQ(capped->identities.size(), 3u);
  EXPECT_DOUBLE_EQ(capped->selected.y, Query(Side())->selected.y);
  q.memory_bytes = 1;
  EXPECT_EQ(Query(Side(), q)->status, lumice::LampQueryStatus::kMemoryLimit);
  request.memory_bytes = 1;
  auto failed = lumice::RunSelectedLamp(Scene(), request);
  auto partial = Query(failed);
  EXPECT_EQ(partial->status, lumice::LampQueryStatus::kSourceIncomplete);
  EXPECT_EQ(partial->source->Status(), lumice::SelectedLampStatus::kMemoryLimit);
  q = {};
  q.discovery = { true, 71, 19, 5, .25, .75 };
  auto diagnosed = Query(Side(), q);
  EXPECT_TRUE(diagnosed->HasEstimate());
  EXPECT_EQ(diagnosed->request.discovery.chain_overflow, 5u);
  EXPECT_DOUBLE_EQ(diagnosed->request.discovery.takeover_bound_y, .25);
  EXPECT_DOUBLE_EQ(diagnosed->request.discovery.other_y, .75);
  EXPECT_DOUBLE_EQ(diagnosed->selected.y, capped->selected.y);
  q.discovery.generation++;
  EXPECT_THROW(Query(Side(), q), std::invalid_argument);
}

TEST(LampQuery, ReplacementCancellationRetainedSourceAndStaleIds) {
  LampQuerySession session;
  auto first = session.Replace(Side(), {});
  auto retained = first->Run();
  ASSERT_TRUE(session.Publish(first, retained));
  const auto id = retained->identities.at(0);
  const double y = retained->source->Find(id)->y;
  auto replacement_source = lumice::RunSelectedLamp(Scene(), Request());
  auto second = session.Replace(replacement_source, {});
  EXPECT_EQ(replacement_source->Find(id), nullptr);
  EXPECT_FALSE(session.Publish(first, retained));
  EXPECT_EQ(first->Run()->status, lumice::LampQueryStatus::kCancelled);
  session.Cancel();
  EXPECT_EQ(second->Run()->status, lumice::LampQueryStatus::kCancelled);
  EXPECT_EQ(session.Retained(), retained);
  EXPECT_DOUBLE_EQ(retained->source->Find(id)->y, y);
  auto third = session.Replace(replacement_source, {});
  std::shared_ptr<const lumice::LampQueryResult> late;
  std::thread worker([&] { late = third->Run(); });
  auto fourth = session.Replace(Side(), {});
  worker.join();
  EXPECT_FALSE(session.Publish(third, late));
  auto current = fourth->Run();
  EXPECT_TRUE(session.Publish(fourth, current));
  EXPECT_EQ(session.Retained(), current);
  LampQuerySession other, peer;
  auto unrelated_job = other.Replace(Side(), {});
  auto unrelated = unrelated_job->Run();
  LampQueryRequest different;
  different.upper_m = 10;
  auto peer_job = peer.Replace(Side(), different);
  EXPECT_EQ(unrelated->revision, peer_job->Run()->revision);
  EXPECT_FALSE(peer.Publish(peer_job, unrelated));
  EXPECT_DOUBLE_EQ(retained->source->Find(id)->y, y);
}

TEST(LampQuery, RatioCovarianceSparseStatesAndIndependentSeedAgreement) {
  const std::vector<lumice::LampRatioBlock> blocks{ { 1, 2 }, { 4, 5 }, { 2, 3 }, { 6, 9 }, { 0, 4 } };
  const auto estimate = lumice::EstimateLampRatio(blocks);
  const double ratio = 13.0 / 23;
  double variance_n = 0, variance_d = 0, covariance = 0;
  for (const auto& b : blocks) {
    variance_n += std::pow(b.numerator - 13.0 / 5, 2) / 4;
    variance_d += std::pow(b.denominator - 23.0 / 5, 2) / 4;
    covariance += (b.numerator - 13.0 / 5) * (b.denominator - 23.0 / 5) / 4;
  }
  const double expected = std::sqrt(5 * (variance_n + ratio * ratio * variance_d - 2 * ratio * covariance)) / 23;
  EXPECT_DOUBLE_EQ(estimate.value, ratio);
  EXPECT_NEAR(estimate.standard_error, expected, 1e-15);
  EXPECT_GT(std::abs(std::sqrt(5 * (variance_n + ratio * ratio * variance_d)) / 23 - expected), .01);
  EXPECT_EQ(lumice::EstimateLampRatio({ { 0, 1 }, { 0, 1 }, { 0, 1 }, { 0, 1 } }).precision,
            lumice::LampPrecision::kNoUsefulSamples);
  const auto sparse = lumice::EstimateLampRatio({ { 1, 1 }, { 0, 1 }, { 0, 1 }, { 0, 1 } });
  EXPECT_EQ(sparse.precision, lumice::LampPrecision::kFewReplications);
  EXPECT_TRUE(std::isnan(sparse.standard_error));
  EXPECT_THROW(lumice::EstimateLampRatio({ { 1, -1 } }), std::invalid_argument);
  std::vector<double> values;
  double predicted_variance = 0;
  for (uint32_t seed = 100; seed < 112; ++seed) {
    auto request = Request();
    request.seed = seed * 17;
    request.roots_per_replication = 1024;
    auto source = lumice::RunSelectedLamp(Scene(), request);
    LampQueryRequest q;
    q.lower_m = 4;
    q.upper_m = 15;
    auto result = Query(source, q);
    EXPECT_TRUE(result->HasEstimate());
    const auto& fraction = result->selected.fraction;
    EXPECT_EQ(fraction.precision, lumice::LampPrecision::kEstimated);
    values.push_back(fraction.value);
    predicted_variance += fraction.standard_error * fraction.standard_error / 12;
    // Independently aggregate numerator/denominator by replication, including failures.
    std::vector<lumice::LampRatioBlock> independently(8);
    for (size_t i = 0; i < source->BatchCount(); ++i) {
      const auto& b = source->BatchAt(i);
      for (size_t j = b.event_begin; j < b.event_begin + b.event_count; ++j) {
        const auto& event = source->EventAt(j);
        independently[b.replication].denominator += event.y;
        if (event.placement.b >= 4 && event.placement.b < 15) {
          independently[b.replication].numerator += event.y;
        }
      }
    }
    EXPECT_NEAR(fraction.standard_error, lumice::EstimateLampRatio(independently).standard_error, 1e-14);
  }
  const double mean = std::accumulate(values.begin(), values.end(), 0.0) / values.size();
  double observed_variance = 0;
  for (double value : values) {
    observed_variance += (value - mean) * (value - mean) / (values.size() - 1);
  }
  // Finite replication experiment: reject order-of-magnitude miscalibration,
  // without pretending the empirical SD is an exact variance oracle.
  EXPECT_GT(predicted_variance / observed_variance, .2);
  EXPECT_LT(predicted_variance / observed_variance, 5);
}

TEST(LampQuery, InvalidQueryBinsPlanesAndRotationsRejectBeforeReplacement) {
  LampQuerySession session;
  auto original = session.Replace(Side(), {});
  LampQueryRequest q;
  q.distance_edges_m = { 1, 1 };
  EXPECT_THROW(session.Replace(Side(), q), std::invalid_argument);
  q.distance_edges_m = { 4, 1 };
  EXPECT_THROW(session.Replace(Side(), q), std::invalid_argument);
  q.distance_edges_m = { NAN };
  EXPECT_THROW(session.Replace(Side(), q), std::invalid_argument);
  q = {};
  q.upper_m = 0;
  EXPECT_THROW(session.Replace(Side(), q), std::invalid_argument);
  q = {};
  q.sky.columns = 0;
  EXPECT_THROW(session.Replace(Side(), q), std::invalid_argument);
  q = {};
  q.sky.rows = 1000000;
  EXPECT_THROW(session.Replace(Side(), q), std::invalid_argument);
  q = {};
  q.sky.rotation[0] = 2;
  EXPECT_THROW(session.Replace(Side(), q), std::invalid_argument);
  q = {};
  q.planes = { {} };
  EXPECT_THROW(session.Replace(Side(), q), std::invalid_argument);
  EXPECT_TRUE(original->Run()->HasEstimate());
}

TEST(LampQuery, SunSizedAtlasAndAdaptive64BinProfileFitDefaultBudget) {
  const auto source = Side();
  const auto& bounds = source->DistanceBounds();
  LampQueryRequest q;
  q.sky.columns = 256;
  q.sky.rows = 128;
  q.distance_edges_m.resize(65);
  for (size_t i = 0; i < q.distance_edges_m.size(); ++i) {
    q.distance_edges_m[i] = bounds.y_p01_b_m + (bounds.y_p99_b_m - bounds.y_p01_b_m) * i / 64;
  }
  const auto result = Query(source, q);
  ASSERT_TRUE(result->HasEstimate());
  EXPECT_EQ(result->sky.size(), 32768u);
  EXPECT_EQ(result->sky_per_sr.size(), 32768u);
  EXPECT_EQ(result->distance.size(), 66u);
  EXPECT_LE(result->payload_bytes, q.memory_bytes);
  // Price all 262144 identities even if this capture retained fewer events.
  const auto full_payload =
      result->payload_bytes + (q.identity_limit - result->identities.capacity()) * sizeof(lumice::SelectedLampIdentity);
  EXPECT_LT(full_payload, q.memory_bytes);
  RecordProperty("full_identity_payload_bytes", static_cast<int>(full_payload));
  RecordProperty("lamp_mass_bytes", static_cast<int>(sizeof(lumice::LampMass)));
  Reconcile(*source, *result, q);
  double sky_y = 0;
  for (const auto& cell : result->sky) {
    sky_y += cell.y;
  }
  EXPECT_NEAR(sky_y, result->selected.y, result->selected.y * 2e-12);
  q.memory_bytes = result->payload_bytes;
  EXPECT_TRUE(Query(source, q)->HasEstimate());
  --q.memory_bytes;
  const auto limited = Query(source, q);
  EXPECT_EQ(limited->status, lumice::LampQueryStatus::kMemoryLimit);
  EXPECT_TRUE(limited->sky.empty());
  EXPECT_TRUE(limited->distance.empty());
  EXPECT_TRUE(limited->identities.empty());
  q = {};
  q.sky.columns = 256;
  q.sky.rows = 129;
  EXPECT_THROW(Query(source, q), std::invalid_argument);
  q.sky.columns = std::numeric_limits<size_t>::max();
  EXPECT_THROW(Query(source, q), std::invalid_argument);
}

TEST(LampQuery, FloatConeTiesUsePropagationAndNeverChordDistance) {
  // Real weak-path placement, row 192212 in the independently checked dataset.
  // Its float direction is not exactly unit length. In double diagnostic
  // arithmetic a chord test includes it while the dot test excludes it.
  const std::array<double, 3> sky{ .551772952079773, .7808933258056641, .29283463954925537 };
  const std::array<double, 3> center{ std::cos(kPi / 12) * std::cos(50 * kPi / 180),
                                      std::cos(kPi / 12) * std::sin(50 * kPi / 180), std::sin(kPi / 12) };
  double dot = 0, chord = 0;
  for (size_t i = 0; i < 3; ++i) {
    dot += sky[i] * center[i];
    chord += (sky[i] - center[i]) * (sky[i] - center[i]);
  }
  EXPECT_LT(dot, std::cos(5 * kPi / 180));
  EXPECT_LT(chord, 2 - 2 * std::cos(5 * kPi / 180));

  const auto source = Side();
  // Find an actual placement whose x component exactly equals a float cosine.
  // That tie is included; the first smaller radius with a larger cosine is out.
  size_t event_index = source->EventCount();
  float radius = 0;
  for (size_t i = 0; i < source->EventCount(); ++i) {
    const float x = source->EventAt(i).placement.sky.x;
    const float candidate = std::acos(x);
    if (x > -.95f && x < .95f && std::cos(candidate) == x) {
      event_index = i;
      radius = candidate;
      break;
    }
  }
  ASSERT_LT(event_index, source->EventCount());
  LampQueryRequest q;
  q.roi = { true, { -1, 0, 0 }, radius };
  const auto tie = Query(source, q);
  Reconcile(*source, *tie, q);
  auto includes = [&](const auto& result) {
    return std::any_of(result->identities.begin(), result->identities.end(),
                       [&](const auto& id) { return id.event == event_index; });
  };
  EXPECT_TRUE(includes(tie));
  const float x = source->EventAt(event_index).placement.sky.x;
  do {
    q.roi.radius_rad = std::nextafter(q.roi.radius_rad, 0.0f);
  } while (std::cos(q.roi.radius_rad) == x);
  const auto outside = Query(source, q);
  Reconcile(*source, *outside, q);
  EXPECT_FALSE(includes(outside));
}

TEST(LampQuery, RetainedSubmittedConeSurvivesNonAxisAlignedTieRoundTrip) {
  const auto source = Side();
  LampQueryRequest submitted;
  submitted.roi = Cone(15, 34, 10);
  auto predicate = submitted.roi;
  predicate.Normalize();
  const auto& sky = source->EventAt(0).placement.sky;
  const auto& c = predicate.outgoing_center;
  const float dot = c[0] * -sky.x + c[1] * -sky.y + c[2] * -sky.z;
  submitted.roi.radius_rad = std::acos(dot);
  ASSERT_EQ(std::cos(submitted.roi.radius_rad), dot);
  LampQuerySession session;
  auto job = session.Replace(source, submitted);
  const auto original = job->Run();
  ASSERT_TRUE(original->HasEstimate());
  ASSERT_TRUE(session.Publish(job, original));
  Reconcile(*source, *original, submitted);
  EXPECT_TRUE(std::any_of(original->identities.begin(), original->identities.end(),
                          [](const auto& id) { return id.event == 0; }));
  auto retained_request = session.Retained()->request;
  retained_request.sky.rotation = { 0, -1, 0, 1, 0, 0, 0, 0, 1 };
  const auto rotated = session.Replace(source, retained_request)->Run();
  ASSERT_TRUE(rotated->HasEstimate());
  Reconcile(*source, *rotated, retained_request);
  EXPECT_DOUBLE_EQ(original->selected.y, rotated->selected.y);
  EXPECT_DOUBLE_EQ(original->roi.y, rotated->roi.y);
  ASSERT_EQ(original->identities.size(), rotated->identities.size());
  for (size_t i = 0; i < original->identities.size(); ++i) {
    EXPECT_EQ(original->identities[i].run, rotated->identities[i].run);
    EXPECT_EQ(original->identities[i].event, rotated->identities[i].event);
  }
}

TEST(LampQuery, ConditionalPrecisionRequiresBothSidesIncludingBins) {
  const auto source = Side();
  double maximum = 0;
  for (size_t i = 0; i < source->EventCount(); ++i) {
    maximum = std::max(maximum, double(source->EventAt(i).placement.b));
  }
  auto check_split = [&](double upper, lumice::LampPrecision precision) {
    LampQueryRequest q;
    q.upper_m = upper;
    const auto brush = Query(source, q);
    q.complement = true;
    const auto inverted = Query(source, q);
    EXPECT_EQ(brush->selected.fraction.precision, precision);
    EXPECT_EQ(brush->complement.fraction.precision, precision);
    EXPECT_EQ(inverted->selected.fraction.precision, precision);
    EXPECT_EQ(inverted->complement.fraction.precision, precision);
    std::vector<bool> selected_support(source->Request().replications), other_support(source->Request().replications);
    for (size_t i = 0; i < source->BatchCount(); ++i) {
      const auto& batch = source->BatchAt(i);
      for (size_t j = batch.event_begin; j < batch.event_begin + batch.event_count; ++j) {
        const auto& e = source->EventAt(j);
        if (e.y > 0) {
          (e.placement.b < upper ? selected_support : other_support)[batch.replication] = true;
        }
      }
    }
    const auto selected_reps = std::count(selected_support.begin(), selected_support.end(), true);
    const auto other_reps = std::count(other_support.begin(), other_support.end(), true);
    EXPECT_EQ(brush->selected.fraction.useful_replications, selected_reps);
    EXPECT_EQ(brush->selected.fraction.complement_useful_replications, other_reps);
    EXPECT_EQ(inverted->selected.fraction.useful_replications, other_reps);
    EXPECT_EQ(inverted->selected.fraction.complement_useful_replications, selected_reps);
    if (precision == lumice::LampPrecision::kEstimated) {
      EXPECT_TRUE(std::isfinite(brush->selected.fraction.standard_error));
      EXPECT_NEAR(brush->selected.fraction.standard_error, inverted->selected.fraction.standard_error, 1e-14);
    } else {
      EXPECT_TRUE(std::isnan(brush->selected.fraction.standard_error));
      EXPECT_TRUE(std::isnan(inverted->selected.fraction.standard_error));
    }
    EXPECT_DOUBLE_EQ(brush->selected.y, inverted->complement.y);
    EXPECT_DOUBLE_EQ(brush->complement.y, inverted->selected.y);
    EXPECT_NEAR(brush->selected.fraction.value + inverted->selected.fraction.value, 1, 1e-14);
    // The identical split as a histogram must make the same precision decision.
    q = {};
    q.distance_edges_m = { upper };
    q.sky.columns = q.sky.rows = 1;
    const auto bins = Query(source, q);
    EXPECT_EQ(bins->distance[0].mass.fraction.precision, precision);
    EXPECT_EQ(bins->distance[1].mass.fraction.precision, precision);
    EXPECT_EQ(bins->distance[0].mass.fraction.useful_replications, selected_reps);
    EXPECT_EQ(bins->distance[0].mass.fraction.complement_useful_replications, other_reps);
    EXPECT_EQ(bins->distance[1].mass.fraction.useful_replications, other_reps);
    EXPECT_EQ(bins->distance[1].mass.fraction.complement_useful_replications, selected_reps);
    if (precision == lumice::LampPrecision::kEstimated) {
      EXPECT_NEAR(bins->distance[0].mass.fraction.standard_error, bins->distance[1].mass.fraction.standard_error,
                  1e-14);
    } else {
      EXPECT_TRUE(std::isnan(bins->distance[0].mass.fraction.standard_error));
      EXPECT_TRUE(std::isnan(bins->distance[1].mass.fraction.standard_error));
    }
    EXPECT_DOUBLE_EQ(bins->distance[0].mass.y, brush->selected.y);
    EXPECT_DOUBLE_EQ(bins->distance[1].mass.y, brush->complement.y);
    EXPECT_EQ(bins->sky[0].fraction.precision, lumice::LampPrecision::kNoUsefulSamples);
    EXPECT_TRUE(std::isnan(bins->sky[0].fraction.standard_error));
    EXPECT_EQ(bins->roi.fraction.precision, lumice::LampPrecision::kEstimated);
    EXPECT_DOUBLE_EQ(bins->roi.fraction.standard_error, 0);
    return brush;
  };
  const auto zero = check_split(std::nextafter(maximum, INFINITY), lumice::LampPrecision::kNoUsefulSamples);
  EXPECT_DOUBLE_EQ(zero->selected.fraction.value, 1);
  EXPECT_EQ(zero->complement.events, 0u);
  const auto few = check_split(maximum, lumice::LampPrecision::kFewReplications);
  EXPECT_GT(few->complement.events, 0u);
  EXPECT_LT(few->complement.fraction.useful_replications, 4u);
  check_split(15, lumice::LampPrecision::kEstimated);
}
