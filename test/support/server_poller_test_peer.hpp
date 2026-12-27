#ifndef LUMICE_TEST_SUPPORT_SERVER_POLLER_TEST_PEER_HPP
#define LUMICE_TEST_SUPPORT_SERVER_POLLER_TEST_PEER_HPP

#include <atomic>
#include <chrono>
#include <mutex>

#include "gui/server_poller.hpp"

namespace lumice::gui {

// Observes real worker state without manufacturing it. Holding the publication lock parks
// PollOnce before GetDrainStatus, which still dereferences the server wrapper after publishing.
struct ServerPollerTestPeer {
  // Publish a controlled lifecycle after Stop() has quiesced the real publisher.
  static void Publish(ServerPoller& poller, std::shared_ptr<const PreviewSnapshot> snapshot) {
    std::lock_guard<std::mutex> lock(poller.publish_mutex_);
    poller.StorePublished(std::move(snapshot));
  }

  static std::unique_lock<std::mutex> HoldPublication(ServerPoller& poller) {
    return std::unique_lock<std::mutex>(poller.publish_mutex_);
  }

  static bool WaitForActive(ServerPoller& poller, bool paused) {
    std::unique_lock<std::mutex> lock(poller.mutex_);
    return poller.cv_.wait_for(lock, std::chrono::seconds(5), [&] {
      return poller.active_ && (!paused || poller.state_.load() == ServerPoller::State::kPaused);
    });
  }

  // The publication lock keeps active_ persistent. Scheduling delay is not a failure;
  // completion of the observed stop without reaching its barrier is. The short CV wait
  // only resamples that completion flag (which has no CV notification), never a deadline.
  // If neither event arrives, the harness run is stuck, never a satisfied premise.
  static bool AwaitActive(ServerPoller& poller, bool paused, const std::atomic<bool>* stop_inflight = nullptr) {
    std::unique_lock<std::mutex> lock(poller.mutex_);
    while (!(poller.active_ && (!paused || poller.state_.load() == ServerPoller::State::kPaused))) {
      if (stop_inflight && !stop_inflight->load()) {
        return false;
      }
      poller.cv_.wait_for(lock, std::chrono::milliseconds(10));
    }
    return true;
  }

  static bool Active(ServerPoller& poller) {
    std::lock_guard<std::mutex> lock(poller.mutex_);
    return poller.active_;
  }
};

}  // namespace lumice::gui

#endif  // LUMICE_TEST_SUPPORT_SERVER_POLLER_TEST_PEER_HPP
