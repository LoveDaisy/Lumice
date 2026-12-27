#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <thread>
#include <type_traits>

#include "config/config_manager.hpp"
#include "core/lamp_query.hpp"
#include "core/selected_lamp_detail.hpp"

namespace {
using lumice::LampPointStatus;
using lumice::LampQueryPointStream;
using lumice::LampQueryRequest;
using lumice::LampQueryResult;
using lumice::SelectedLampResult;

static_assert(std::is_trivially_copyable_v<lumice::LampQueryPoint>);
static_assert(!std::is_copy_constructible_v<LampQueryPointStream>);
static_assert(std::is_default_constructible_v<LampQueryResult>);
static_assert(!std::is_copy_constructible_v<LampQueryResult>);
static_assert(!std::is_copy_assignable_v<LampQueryResult>);
static_assert(!std::is_move_constructible_v<LampQueryResult>);
static_assert(!std::is_move_assignable_v<LampQueryResult>);

lumice::SceneConfig Scene(int kind = 0) {
  auto j = nlohmann::json::parse(R"({"crystal":[{"id":7,"type":"prism","shape":{"height":0.3},
    "axis":{"zenith":{"type":"uniform","mean":90,"std":180}}}],"filter":[],"render":[],
    "scene":{"ray_num":8192,"max_hits":8,"light_source":{"type":"lamp","altitude":15,
      "azimuth":27,"distance":20,"radius":0.15,"range":0,"extinction":0,
      "spectrum":[{"wavelength":550.2,"weight":1.3}]},
      "scattering":[{"prob":0,"entries":[{"crystal":7,"proportion":1}]}]}})");
  if (kind == 1) {
    j["crystal"][0]["shape"]["height"] = 1;
  } else if (kind == 2) {
    j["scene"]["light_source"]["distance"] = 200;
  }
  return j.get<lumice::ConfigManager>().scene_;
}
lumice::SelectedLampRequest Request(int kind = 0) {
  lumice::SelectedLampRequest r;
  r.capture_id = 71;
  r.discovery_generation = 19;
  r.crystal_id = 7;
  r.representative = kind == 1 ? std::vector<lumice::IdType>{ 3, 1, 5, 8, 2 } : std::vector<lumice::IdType>{ 3, 5 };
  r.physical_symmetry = 7;
  r.replications = 8;
  r.roots_per_replication = 8192;
  r.memory_bytes = 128 * 1024 * 1024;
  return r;
}
std::shared_ptr<const SelectedLampResult> Side() {
  static auto source = lumice::RunSelectedLamp(Scene(), Request());
  return source;
}
std::shared_ptr<const LampQueryResult> Query(std::shared_ptr<const SelectedLampResult> source,
                                             LampQueryRequest q = {}) {
  lumice::LampQuerySession session;
  return session.Replace(std::move(source), std::move(q))->Run();
}

// Independent submitted-input oracle. No query predicate, normalized echo,
// identity prefix, Position(), or streamed values determine membership.
std::vector<size_t> Oracle(const SelectedLampResult& source, LampQueryRequest q) {
  const auto& sampled = source.Request().roi;
  if (q.roi.cone && !(sampled.cone && sampled.outgoing_center == q.roi.outgoing_center)) {
    auto& c = q.roi.outgoing_center;
    const float length = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
    for (auto& v : c) {
      v /= length;
    }
  }
  std::vector<size_t> ids;
  for (size_t i = 0; i < source.EventCount(); ++i) {
    const auto& p = source.EventAt(i).placement;
    const auto& c = q.roi.outgoing_center;
    const float dot = -p.sky.x * c[0] + -p.sky.y * c[1] + -p.sky.z * c[2];
    if (q.roi.cone && dot < std::cos(q.roi.radius_rad)) {
      continue;
    }
    const std::array<float, 3> x{ p.b * p.sky.x, p.b * p.sky.y, p.b * p.sky.z };
    bool inside = p.b >= q.lower_m && p.b < q.upper_m;
    for (const auto& plane : q.planes) {
      inside = inside && std::inner_product(plane.normal.begin(), plane.normal.end(), x.begin(), 0.0) <= plane.offset;
    }
    if (inside != q.complement) {
      ids.push_back(i);
    }
  }
  return ids;
}

void CheckStream(const std::shared_ptr<const LampQueryResult>& query, const LampQueryRequest& submitted,
                 size_t capacity = 31, size_t scan_limit = 257) {
  ASSERT_TRUE(query->HasEstimate());
  const auto& source = *query->source;
  const auto expected = Oracle(source, submitted);
  ASSERT_EQ(expected.size(), query->selected.events);
  std::array<lumice::LampQueryPoint, 31> points;
  ASSERT_LE(capacity, points.size());
  LampQueryPointStream stream(query);
  size_t count = 0, scanned = 0, calls = 0;
  long double y = 0;
  LampPointStatus status;
  do {
    const auto page = stream.Read(query, points.data(), capacity, scan_limit);
    status = page.status;
    EXPECT_TRUE(status == LampPointStatus::kMore || status == LampPointStatus::kComplete);
    ASSERT_LE(page.count, capacity);
    ASSERT_LE(page.scanned, scan_limit);
    ASSERT_LE(count + page.count, expected.size());
    ASSERT_LE(++calls, source.EventCount() + 1);
    if (status == LampPointStatus::kMore) {
      EXPECT_GT(page.scanned, 0u);
    }
    scanned += page.scanned;
    for (size_t j = 0; j < page.count; ++j, ++count) {
      const auto& point = points[j];
      const auto& e = source.EventAt(expected[count]);
      EXPECT_EQ(point.identity.run, source.RunId());
      EXPECT_EQ(point.identity.event, expected[count]);
      EXPECT_DOUBLE_EQ(point.y, e.y);
      EXPECT_DOUBLE_EQ(point.b, e.placement.b);
      EXPECT_EQ(point.sky.x, e.placement.sky.x);
      EXPECT_EQ(point.sky.y, e.placement.sky.y);
      EXPECT_EQ(point.sky.z, e.placement.sky.z);
      EXPECT_EQ(point.position.x, e.placement.b * e.placement.sky.x);
      EXPECT_EQ(point.position.y, e.placement.b * e.placement.sky.y);
      EXPECT_EQ(point.position.z, e.placement.b * e.placement.sky.z);
      y += point.y;
      if (count == 0 || count == expected.size() / 2 || count + 1 == expected.size()) {
        const auto detail = lumice::InspectSelectedLamp(query->source, point.identity, { 71, 19 });
        EXPECT_EQ(detail.status, lumice::SelectedLampDetailStatus::kReady);
        EXPECT_DOUBLE_EQ(detail.event.y, point.y);
        EXPECT_NEAR(detail.position[0], point.position.x, std::abs(point.position.x) * 1e-7);
        EXPECT_NEAR(detail.position[1], point.position.y, std::abs(point.position.y) * 1e-7);
        EXPECT_NEAR(detail.position[2], point.position.z, std::abs(point.position.z) * 1e-7);
      }
    }
    // A bad status cannot turn a regression into an infinite loop.
    if (status != LampPointStatus::kMore && status != LampPointStatus::kComplete) {
      break;
    }
  } while (status == LampPointStatus::kMore);
  EXPECT_EQ(count, expected.size());
  EXPECT_EQ(scanned, source.EventCount());  // Includes every rejected record exactly once.
  EXPECT_NEAR(double(y), query->selected.y, std::abs(query->selected.y) * 2e-12);
  const auto empty_page = stream.Read(query, points.data(), capacity, scan_limit);
  EXPECT_EQ(empty_page.status, LampPointStatus::kComplete);
  EXPECT_EQ(empty_page.count, 0u);
  EXPECT_EQ(empty_page.scanned, 0u);
}
}  // namespace

TEST(LampQueryPoints, CompleteRealSideWeakAndLongSelectionsIgnoreZeroAndTinyIdentityCaps) {
  auto check_capture = [&](int kind) {
    SCOPED_TRACE(kind);
    const auto source = kind == 0 ? Side() : lumice::RunSelectedLamp(Scene(kind), Request(kind));
    ASSERT_TRUE(source->HasEstimate());
    ASSERT_GT(source->EventCount(), 50000u);
    auto check_cap = [&](size_t cap) {
      LampQueryRequest q;
      q.identity_limit = cap;
      auto result = Query(source, q);
      ASSERT_TRUE(result->HasEstimate());
      EXPECT_TRUE(result->identities_capped);
      EXPECT_EQ(result->identities.size(), cap);
      CheckStream(result, q);
    };
    for (size_t cap : { 0u, 3u }) {
      check_cap(cap);
    }
    LampQueryRequest q;
    q.identity_limit = 1;
    q.lower_m = kind == 2 ? 128 : 4;
    q.upper_m = kind == 2 ? INFINITY : 15;
    q.planes = { { { 0, 0, 1 }, 3 }, { { -1, 0, 0 }, -2 } };
    CheckStream(Query(source, q), q);
    q.complement = true;
    CheckStream(Query(source, q), q);
    if (kind == 2) {
      q = {};
      q.lower_m = 128;
      auto tail = Query(source, q);
      ASSERT_GT(tail->selected.events, 0u);
      CheckStream(tail, q);
    }
  };
  for (int kind = 0; kind < 3; ++kind) {
    check_capture(kind);
  }
}

TEST(LampQueryPoints, SubmittedConeTiesHalfOpenDistanceAndInclusivePlanesShareOnePredicate) {
  const auto source = Side();
  LampQueryRequest q;
  q.identity_limit = 0;
  q.roi = { true, { -.19f, -.32f, -.71f }, 1.0f };
  auto normalized = q.roi;
  normalized.Normalize();
  const auto& c = normalized.outgoing_center;
  size_t boundary = source->EventCount();
  // acos/cos need not round-trip every float. Select an actual exact tie,
  // rather than assuming an arbitrary record has that platform-dependent property.
  for (size_t i = 0; i < source->EventCount(); ++i) {
    const auto& sky = source->EventAt(i).placement.sky;
    const float dot = c[0] * -sky.x + c[1] * -sky.y + c[2] * -sky.z;
    const float radius = std::acos(dot);
    if (dot > -.95f && dot < .95f && std::cos(radius) == dot) {
      boundary = i;
      q.roi.radius_rad = radius;
      break;
    }
  }
  ASSERT_LT(boundary, source->EventCount());
  const auto& p = source->EventAt(boundary).placement;
  q.lower_m = p.b;
  q.upper_m = std::nextafter(q.lower_m, INFINITY);
  q.planes = { { { 0, 0, 1 }, float(p.b * p.sky.z) } };
  auto tie = Query(source, q);
  ASSERT_GT(tie->selected.events, 0u);
  CheckStream(tie, q, 1, 7);
  // Retained submitted input is normalized only by its new job, never by the stream.
  q = tie->request;
  q.sky.rotation = { 0, -1, 0, 1, 0, 0, 0, 0, 1 };
  auto rotated = Query(source, q);
  EXPECT_DOUBLE_EQ(rotated->selected.y, tie->selected.y);
  CheckStream(rotated, q);
  q.lower_m = 0;
  q.upper_m = p.b;
  CheckStream(Query(source, q), q);
  q.complement = true;
  CheckStream(Query(source, q), q);

  auto request = Request();
  request.roots_per_replication = 256;
  request.roi = { true, { -.19f, -.32f, -.71f }, 2.0f };
  const auto cone_source = lumice::RunSelectedLamp(Scene(), request);
  q = {};
  q.roi = cone_source->Request().roi;
  q.roi.radius_rad *= .75f;
  CheckStream(Query(cone_source, q), q);
}

TEST(LampQueryPoints, MultipleWavelengthBatchesAndBackwardLongTailRemainComplete) {
  auto scene = Scene();
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 460, .2f }, { 550.2f, 1.3f }, { 650, .4f } };
  auto request = Request();
  request.roots_per_replication = 600;  // Includes each wavelength's short final chunk.
  request.replications = 4;
  auto source = lumice::RunSelectedLamp(scene, request);
  ASSERT_TRUE(source->HasEstimate());
  EXPECT_EQ(
      source->BatchCount(),
      request.replications * 3 * ((request.roots_per_replication + request.batch_roots - 1) / request.batch_roots));
  LampQueryRequest q;
  q.identity_limit = 1;
  CheckStream(Query(source, q), q);
  request.representative = { 3 };
  request.roots_per_replication = 8192;
  scene.light_source_.spectrum_ = std::vector<lumice::WlParam>{ { 550.2f, 1.3f } };
  source = lumice::RunSelectedLamp(scene, request);
  ASSERT_TRUE(source->HasEstimate());
  q.lower_m = 64;
  const auto tail = Query(source, q);
  ASSERT_GT(tail->selected.events, 0u);
  CheckStream(tail, q, 1, 17);
}

TEST(LampQueryPoints, SparseAndEmptyPagesAdvanceAcrossRejectedRecordsAndFinishExactly) {
  const auto source = Side();
  float maximum = 0;
  for (size_t i = 0; i < source->EventCount(); ++i) {
    maximum = std::max(maximum, source->EventAt(i).placement.b);
  }
  LampQueryRequest q;
  q.identity_limit = 0;
  q.lower_m = maximum;
  auto sparse = Query(source, q);
  ASSERT_GT(sparse->selected.events, 0u);
  ASSERT_LT(sparse->selected.events, 100u);
  CheckStream(sparse, q, 1, 17);
  q.lower_m = 1e9;
  const auto empty = Query(source, q);
  EXPECT_EQ(empty->selected.events, 0u);
  CheckStream(empty, q, 1, 17);

  // Complete source with no observed selected member is still a valid empty stream.
  auto request = Request();
  request.representative.assign(8, 3);
  request.roots_per_replication = 32;
  const auto no_events = lumice::RunSelectedLamp(Scene(), request);
  ASSERT_TRUE(no_events->HasEstimate());
  ASSERT_EQ(no_events->EventCount(), 0u);
  CheckStream(Query(no_events), {});

  // Output capacity exactly fills at the final source event: no extra call needed.
  q = {};
  q.lower_m = source->EventAt(source->EventCount() - 1).placement.b;
  q.upper_m = std::nextafter(q.lower_m, INFINITY);
  const auto last = Query(source, q);
  LampQueryPointStream stream(last);
  std::array<lumice::LampQueryPoint, 1> point;
  lumice::LampPointPage page;
  do {
    page = stream.Read(last, point.data(), 1);
    if (page.status != LampPointStatus::kMore && page.status != LampPointStatus::kComplete) {
      FAIL() << "invalid terminal status";
    }
  } while (page.status == LampPointStatus::kMore);
  EXPECT_EQ(page.status, LampPointStatus::kComplete);
  ASSERT_EQ(page.count, 1u);
  EXPECT_EQ(point[0].identity.event, source->EventCount() - 1);
}

TEST(LampQueryPoints, ExactViewIdentityRetainedLifetimeAndCancellationAreIndependentOfSession) {
  std::array<lumice::LampQueryPoint, 2> points;
  std::weak_ptr<const LampQueryResult> weak;
  std::weak_ptr<const SelectedLampResult> backing;
  std::unique_ptr<LampQueryPointStream> stream;
  {
    lumice::LampQuerySession session;
    auto source = lumice::RunSelectedLamp(Scene(), Request());
    backing = source;
    auto job = session.Replace(source, {});
    const auto first = job->Run();
    weak = first;
    ASSERT_TRUE(session.Publish(job, first));
    stream = std::make_unique<LampQueryPointStream>(weak);
    auto page = stream->Read(first, points.data(), 2, 2);
    ASSERT_EQ(page.count, 2u);
    EXPECT_EQ(points[0].identity.event, 0u);
    auto next_job = session.Replace(source, {});
    const auto replacement = next_job->Run();
    EXPECT_EQ(stream->Read(replacement, points.data(), 2).status, LampPointStatus::kStaleView);
    EXPECT_FALSE(session.Publish(job, first));
    lumice::LampQuerySession peer;
    LampQueryRequest other_request;
    other_request.complement = true;
    const auto peer_result = peer.Replace(source, other_request)->Run();
    EXPECT_EQ(peer_result->revision, first->revision);
    EXPECT_EQ(stream->Read(peer_result, points.data(), 2).status, LampPointStatus::kStaleView);
    auto other_source = lumice::RunSelectedLamp(Scene(), Request());
    auto other = Query(other_source);
    EXPECT_EQ(stream->Read(other, points.data(), 2).status, LampPointStatus::kStaleView);
    EXPECT_EQ(stream->Read(nullptr, points.data(), 2).status, LampPointStatus::kStaleView);
  }
  ASSERT_FALSE(weak.expired());
  ASSERT_FALSE(backing.expired());
  auto view = weak.lock();
  auto page = stream->Read(view, points.data(), 2, 2);
  ASSERT_EQ(page.count, 2u);
  EXPECT_EQ(points[0].identity.event, 2u);  // Rejected view reads never advanced.
  const auto saved = points[0];
  std::atomic<bool> cancel{ true };
  page = stream->Read(view, points.data(), 2, 2, &cancel);
  EXPECT_EQ(page.status, LampPointStatus::kCancelled);
  EXPECT_EQ(page.count, 0u);
  cancel.store(false);
  EXPECT_EQ(stream->Read(view, points.data(), 2).status, LampPointStatus::kCancelled);
  {
    LampQueryPointStream independent(view);
    independent.Cancel();
    EXPECT_EQ(independent.Read(view, points.data(), 2).status, LampPointStatus::kCancelled);
  }
  stream.reset();
  view.reset();
  EXPECT_TRUE(weak.expired());
  EXPECT_TRUE(backing.expired());
  EXPECT_GT(saved.y, 0);
  EXPECT_GT(saved.identity.run, 0u);
}

TEST(LampQueryPoints, ConcurrentCancelDiscardsAnyInFlightPageAndLatchesAfterFlagReset) {
  LampQueryRequest q;
  q.lower_m = 1e9;  // All rejected: cancellation must still be observed.
  const auto view = Query(Side(), q);
  size_t stopped_in_flight = 0;
  for (size_t trial = 0; trial < 32; ++trial) {
    LampQueryPointStream stream(view);
    std::atomic<bool> entered{ false }, cancel{ false };
    lumice::LampQueryPoint point;
    lumice::LampPointPage page;
    std::thread worker([&] {
      entered.store(true, std::memory_order_release);
      page = stream.Read(view, &point, 1, LampQueryPointStream::kMaxScan, &cancel);
    });
    while (!entered.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
    cancel.store(true, std::memory_order_relaxed);
    worker.join();
    EXPECT_EQ(page.count, 0u);
    stopped_in_flight += page.status == LampPointStatus::kCancelled && page.scanned > 0;
    // If the first call won the race, the next call observes the persistent stop.
    EXPECT_EQ(stream.Read(view, &point, 1, 1, &cancel).status, LampPointStatus::kCancelled);
    cancel.store(false);
    EXPECT_EQ(stream.Read(view, &point, 1).status, LampPointStatus::kCancelled);
  }
  // Diagnostic only: scheduling cannot guarantee cancellation during a page.
  RecordProperty("cancelled_after_scan_started", static_cast<int>(stopped_in_flight));
}

TEST(LampQueryPoints, InvalidBoundsExpiredUnavailableAndFailedQueriesYieldNoValidPoints) {
  auto view = Query(Side());
  LampQueryPointStream stream(view);
  std::array<lumice::LampQueryPoint, 1> point;
  EXPECT_THROW(stream.Read(view, nullptr, 1), std::invalid_argument);
  EXPECT_THROW(stream.Read(view, point.data(), 0), std::invalid_argument);
  EXPECT_THROW(stream.Read(view, point.data(), LampQueryPointStream::kMaxPoints + 1), std::invalid_argument);
  EXPECT_THROW(stream.Read(view, point.data(), 1, 0), std::invalid_argument);
  EXPECT_THROW(stream.Read(view, point.data(), 1, LampQueryPointStream::kMaxScan + 1), std::invalid_argument);
  ASSERT_EQ(stream.Read(view, point.data(), 1, 1).count, 1u);
  EXPECT_EQ(point[0].identity.event, 0u);

  std::weak_ptr<const LampQueryResult> expired;
  {
    const auto temporary = Query(Side());
    expired = temporary;
  }
  LampQueryPointStream gone(expired);
  EXPECT_EQ(gone.Read(nullptr, point.data(), 1).status, LampPointStatus::kUnavailable);
  auto forged = std::make_shared<LampQueryResult>();
  forged->source = Side();
  forged->status = lumice::LampQueryStatus::kComplete;
  LampQueryPointStream invalid(forged);
  EXPECT_EQ(invalid.Read(forged, point.data(), 1).status, LampPointStatus::kUnavailable);

  auto request = Request();
  request.memory_bytes = 1;
  auto incomplete = Query(lumice::RunSelectedLamp(Scene(), request));
  LampQueryRequest q;
  q.memory_bytes = 1;
  auto limited = Query(Side(), q);
  std::atomic<bool> cancelled{ true };
  auto cancelled_source = Query(lumice::RunSelectedLamp(Scene(), Request(), &cancelled));
  request = Request();
  request.roots_per_replication = 32;
  request.roi = { true, { 0, 0, -1 }, 1.0f };
  auto uncovered = Query(lumice::RunSelectedLamp(Scene(), request));
  lumice::LampQuerySession session;
  auto job = session.Replace(Side(), {});
  job->Cancel();
  auto cancelled_query = job->Run();
  for (const auto& failed : { incomplete, limited, cancelled_source, uncovered, cancelled_query }) {
    EXPECT_FALSE(failed->HasEstimate());
    LampQueryPointStream failed_stream(failed);
    const auto page = failed_stream.Read(failed, point.data(), 1);
    EXPECT_EQ(page.status, LampPointStatus::kUnavailable);
    EXPECT_EQ(page.count, 0u);
    EXPECT_EQ(page.scanned, 0u);
  }
}
