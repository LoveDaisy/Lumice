#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <future>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <thread>
#include <utility>
#include <vector>

#include "server/server.hpp"
#include "server/server_snapshot_test_hooks.hpp"
#include "support/env_var.hpp"
#include "support/live_server.hpp"

namespace {

using lumice::ResultFrame;
using lumice::Server;
using lumice::ServerSnapshotTestHooks;

nlohmann::json Scene(int width = 64) {
  auto config = nlohmann::json::parse(lumice::test::kColorSceneJson);
  config["scene"]["ray_num"] = 20000;
  config["render"][0]["resolution"] = { width, 32 };
  auto second = config["render"][0];
  second["id"] = 2;
  config["render"].push_back(second);
  return config;
}

// Drain is a persistent level, so yielding until it holds has no timing-luck premise.
// The deadline only bounds a broken run; it does not select the race interleaving.
bool Drain(Server& server) {
  const auto epoch = server.CommittedEpoch();
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (server.DrainedEpoch() != epoch && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  return epoch != 0 && server.DrainedEpoch() == epoch;
}

void ExpectMetadata(const ResultFrame& frame, uint64_t epoch, bool valid) {
  EXPECT_EQ(frame.epoch_, epoch);
  EXPECT_EQ(frame.has_valid_data_, valid);
  ASSERT_EQ(frame.xyz_results_.size(), 2u);
  for (const auto& row : frame.xyz_results_) {
    EXPECT_EQ(row.epoch_, epoch);
    EXPECT_EQ(row.has_valid_data_, valid);
    EXPECT_EQ(row.snapshot_generation_, frame.snapshot_generation_);
    EXPECT_EQ(row.anchor_l99_sky_, frame.anchor_l99_sky_);
  }
}

// Keep byte copies independent of the frame's ownership anchors. A retained handle must
// preserve its metadata and every exposed payload across commit, publication and Stop.
struct Retained {
  explicit Retained(std::shared_ptr<const ResultFrame> value)
      : frame(std::move(value)), epoch(frame->epoch_), generation(frame->snapshot_generation_) {
    for (const auto& row : frame->xyz_results_) {
      xyz.emplace_back(row.xyz_buffer_, row.xyz_buffer_ + row.img_width_ * row.img_height_ * 3);
    }
    for (const auto& row : frame->render_results_) {
      rgb.emplace_back(row.img_buffer_, row.img_buffer_ + row.img_width_ * row.img_height_ * 3);
    }
    for (const auto& row : frame->composite_results_) {
      composite.push_back(*row.rgb_);
    }
  }

  void ExpectUnchanged() const {
    ExpectMetadata(*frame, epoch, true);
    EXPECT_EQ(frame->snapshot_generation_, generation);
    for (size_t i = 0; i < xyz.size(); ++i) {
      const auto* data = frame->xyz_results_[i].xyz_buffer_;
      EXPECT_EQ(std::vector<float>(data, data + xyz[i].size()), xyz[i]);
      const auto* image = frame->render_results_[i].img_buffer_;
      EXPECT_EQ(std::vector<uint8_t>(image, image + rgb[i].size()), rgb[i]);
    }
    for (size_t i = 0; i < composite.size(); ++i) {
      EXPECT_EQ(*frame->composite_results_[i].rgb_, composite[i]);
    }
  }

  std::shared_ptr<const ResultFrame> frame;
  uint64_t epoch;
  uint64_t generation;
  std::vector<std::vector<float>> xyz;
  std::vector<std::vector<uint8_t>> rgb;
  std::vector<std::vector<uint8_t>> composite;
};

TEST(SnapshotEpoch, CommitBetweenFreezeAndAssemblyCannotValidateOldPixels) {
  Server server(1, 2468);
  ASSERT_FALSE(server.CommitConfig(Scene()));
  ASSERT_TRUE(Drain(server));
  const auto old_epoch = server.CommittedEpoch();
  Retained retained(server.AcquireResultFrame());
  ExpectMetadata(*retained.frame, old_epoch, true);
  ASSERT_EQ(retained.composite.size(), 2u);
  ASSERT_GT(retained.frame->anchor_l99_sky_, 0);

  // A display edit freezes the same accumulated XYZ. At the actual Phase-1 exit,
  // complete a rebuild commit AND consume its data before the old frame is assembled.
  ASSERT_FALSE(server.SetCompositeExposure(1.0f));
  std::shared_ptr<const ResultFrame> stale;
  {
    ServerSnapshotTestHooks hooks(server, [&] {
      bool reused = true;
      ASSERT_FALSE(server.CommitConfig(Scene(96), &reused));
      ASSERT_FALSE(reused);
      ASSERT_TRUE(Drain(server));
    });
    stale = server.AcquireResultFrame();
  }
  const auto new_epoch = server.CommittedEpoch();
  ASSERT_GT(new_epoch, old_epoch);
  ExpectMetadata(*stale, new_epoch, false);
  ASSERT_EQ(stale->xyz_results_.size(), 2u);
  for (size_t i = 0; i < 2; ++i) {
    const auto& row = stale->xyz_results_[i];
    if (row.img_width_ != 64) {
      ADD_FAILURE() << "Expected old pixel dimensions, got " << row.img_width_;
      continue;
    }
    EXPECT_EQ(std::vector<float>(row.xyz_buffer_, row.xyz_buffer_ + retained.xyz[i].size()), retained.xyz[i]);
    EXPECT_EQ(row.snapshot_intensity_, retained.frame->xyz_results_[i].snapshot_intensity_);
    EXPECT_EQ(row.snapshot_emitted_energy_, retained.frame->xyz_results_[i].snapshot_emitted_energy_);
  }
  EXPECT_EQ(stale->stats_result_.value().sim_ray_num_, retained.frame->stats_result_.value().sim_ray_num_);
  auto fresh = server.AcquireResultFrame();
  ExpectMetadata(*fresh, new_epoch, true);
  EXPECT_EQ(fresh->xyz_results_[0].img_width_, 96);
  EXPECT_GT(fresh->snapshot_generation_, stale->snapshot_generation_);
  EXPECT_EQ(server.GetSimLifecycle(), lumice::SimLifecycle::kCompleted);
  retained.ExpectUnchanged();
  server.Stop();
  ExpectMetadata(*server.AcquireResultFrame(), new_epoch, false);
  retained.ExpectUnchanged();
  ExpectMetadata(*stale, new_epoch, false);
}

TEST(SnapshotEpoch, LoadedPublicationStaysStaleAfterNewEpochConsumes) {
  Server server(1, 2468);
  ASSERT_FALSE(server.CommitConfig(Scene()));
  ASSERT_TRUE(Drain(server));
  Retained retained(server.AcquireResultFrame());
  const auto old_epoch = retained.frame->epoch_;
  std::shared_ptr<const ResultFrame> stale;
  {
    // No dirty snapshot: Acquire has already loaded the old publication. The new run
    // now drains before Acquire samples live validity. Pixel origin must still win.
    ServerSnapshotTestHooks hooks(server, {}, [&] {
      ASSERT_FALSE(server.CommitConfig(Scene(96)));
      ASSERT_TRUE(Drain(server));
    });
    stale = server.AcquireResultFrame();
  }
  const auto epoch = server.CommittedEpoch();
  ASSERT_GT(epoch, old_epoch);
  ExpectMetadata(*stale, epoch, false);
  EXPECT_EQ(stale->xyz_results_[0].xyz_buffer_, retained.frame->xyz_results_[0].xyz_buffer_);
  EXPECT_EQ(stale->snapshot_generation_, retained.frame->snapshot_generation_);
  auto fresh = server.AcquireResultFrame();
  ExpectMetadata(*fresh, epoch, true);
  retained.ExpectUnchanged();
  ExpectMetadata(*stale, epoch, false);
}

TEST(SnapshotEpoch, ContinuedRunDoesNotRelabelItsPreviousPublicationValid) {
  Server server(1, 2468);
  ASSERT_FALSE(server.CommitConfig(Scene()));
  ASSERT_TRUE(Drain(server));
  Retained retained(server.AcquireResultFrame());
  server.Stop();
  EXPECT_EQ(server.GetSimLifecycle(), lumice::SimLifecycle::kIdle);
  ExpectMetadata(*server.AcquireResultFrame(), retained.frame->epoch_, false);
  std::shared_ptr<const ResultFrame> stale;
  {
    ServerSnapshotTestHooks hooks(server, {}, [&] {
      ASSERT_FALSE(server.ContinueRun(20000));
      ASSERT_TRUE(Drain(server));
    });
    stale = server.AcquireResultFrame();
  }
  const auto epoch = server.CommittedEpoch();
  ASSERT_GT(epoch, retained.frame->epoch_);
  ExpectMetadata(*stale, epoch, false);
  auto fresh = server.AcquireResultFrame();
  ExpectMetadata(*fresh, epoch, true);
  EXPECT_EQ(fresh->stats_result_.value().sim_ray_num_, 40000u);
  retained.ExpectUnchanged();
}

TEST(SnapshotEpoch, ConsumerReuseWaitsForFrozenSnapshotMetadata) {
  Server server(1, 2468);
  ASSERT_FALSE(server.CommitConfig(Scene()));
  ASSERT_TRUE(Drain(server));
  Retained retained(server.AcquireResultFrame());
  ASSERT_FALSE(server.SetCompositeExposure(0.0f));
  std::mutex mutex;
  std::condition_variable cv;
  bool frozen = false;
  bool reusing = false;
  std::shared_ptr<const ResultFrame> old;
  auto next = Scene();
  next["render"][0]["intensity_factor"] = 2.0;
  {
    ServerSnapshotTestHooks hooks(
        server,
        [&] {
          std::unique_lock<std::mutex> lock(mutex);
          frozen = true;
          cv.notify_all();
          EXPECT_TRUE(cv.wait_for(lock, std::chrono::seconds(10), [&] { return reusing; }));
        },
        {},
        [&] {
          std::lock_guard<std::mutex> lock(mutex);
          reusing = true;
          cv.notify_all();
        });
    // Join on every assertion path; the CV deadline is a deadlock safeguard only.
    auto reader = std::async(std::launch::async, [&] { old = server.AcquireResultFrame(); });
    {
      std::unique_lock<std::mutex> lock(mutex);
      EXPECT_TRUE(cv.wait_for(lock, std::chrono::seconds(10), [&] { return frozen; }));
    }
    bool reused = false;
    EXPECT_FALSE(server.CommitConfig(next, &reused));
    EXPECT_TRUE(reused);
    reader.get();
  }
  ASSERT_NE(old, nullptr);
  ExpectMetadata(*old, old->epoch_, false);
  EXPECT_EQ(old->stats_result_.value().sim_ray_num_, retained.frame->stats_result_.value().sim_ray_num_);
  EXPECT_EQ(old->anchor_l99_sky_, retained.frame->anchor_l99_sky_);
  for (size_t i = 0; i < old->xyz_results_.size(); ++i) {
    EXPECT_EQ(old->xyz_results_[i].snapshot_intensity_, retained.frame->xyz_results_[i].snapshot_intensity_);
    EXPECT_EQ(old->xyz_results_[i].snapshot_emitted_energy_, retained.frame->xyz_results_[i].snapshot_emitted_energy_);
    EXPECT_EQ(old->xyz_results_[i].intensity_factor_, retained.frame->xyz_results_[i].intensity_factor_);
    EXPECT_EQ(old->xyz_results_[i].effective_pixels_, retained.frame->xyz_results_[i].effective_pixels_);
  }
  ASSERT_TRUE(Drain(server));
  auto fresh = server.AcquireResultFrame();
  ExpectMetadata(*fresh, server.CommittedEpoch(), true);
  EXPECT_EQ(fresh->xyz_results_[0].intensity_factor_, 2.0f);
  retained.ExpectUnchanged();
}

TEST(SnapshotEpoch, SingleFilteredBatchPublishesValidBlackFrameDuringAcquisition) {
  lumice::test::SetEnvVar("LUMICE_TRACE_BACKEND", "cpu_backend");
  struct EnvGuard {
    ~EnvGuard() { lumice::test::UnsetEnvVar("LUMICE_TRACE_BACKEND"); }
  } env_guard;
  Server server(1, 2468);
  auto config = Scene();
  config["scene"]["ray_num"] = 1;
  config["scene"]["light_source"]["spectrum"] = nlohmann::json::array({ { { "wavelength", 550 }, { "weight", 1.0 } } });
  config["filter"] = nlohmann::json::array({ { { "id", 1 }, { "type", "none" }, { "action", "filter_out" } } });
  config["scene"]["scattering"][0]["entries"][0]["filter"] = 1;

  std::mutex mutex;
  std::condition_variable cv;
  bool dirty = false;
  std::atomic<bool> acquired{ false };
  int filtered_batches = 0;
  ServerSnapshotTestHooks* probe = nullptr;
  ServerSnapshotTestHooks hooks(server, {}, {}, {}, [&] {
    ++filtered_batches;
    {
      std::lock_guard<std::mutex> lock(mutex);
      dirty = true;
      cv.notify_all();
    }
    // Fixed: the reader queues behind the accounting lock. Broken: it finishes
    // freezing an invalid frame before consumed becomes true. Both are persistent
    // observations; the deadline only bounds a broken harness, never selects timing.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!acquired.load() && !probe->ConsumerLockContended() && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
    EXPECT_TRUE(acquired.load() || probe->ConsumerLockContended());
  });
  probe = &hooks;
  ASSERT_FALSE(server.CommitConfig(config));
  {
    std::unique_lock<std::mutex> lock(mutex);
    EXPECT_TRUE(cv.wait_for(lock, std::chrono::seconds(10), [&] { return dirty; }));
  }
  auto concurrent = server.AcquireResultFrame();
  acquired = true;
  const bool drained = Drain(server);
  // No display edit, commit, Stop or other dirtying operation before final acquire.
  auto final = server.AcquireResultFrame();
  const auto lifecycle = server.GetSimLifecycle();
  server.Stop();
  EXPECT_TRUE(drained);
  EXPECT_EQ(filtered_batches, 1);
  const auto epoch = server.CommittedEpoch();
  ExpectMetadata(*concurrent, epoch, true);
  ExpectMetadata(*final, epoch, true);
  EXPECT_EQ(final->snapshot_generation_, concurrent->snapshot_generation_);
  EXPECT_EQ(final->stats_result_.value().sim_ray_num_, 1u);
  for (const auto& row : final->xyz_results_) {
    EXPECT_GT(row.snapshot_emitted_energy_, 0);
    EXPECT_TRUE(std::all_of(row.xyz_buffer_, row.xyz_buffer_ + row.img_width_ * row.img_height_ * 3,
                            [](float value) { return value == 0.0f; }));
  }
  EXPECT_EQ(lifecycle, lumice::SimLifecycle::kCompleted);
}

}  // namespace
