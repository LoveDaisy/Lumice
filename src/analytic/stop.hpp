#ifndef LUMICE_ANALYTIC_STOP_HPP_
#define LUMICE_ANALYTIC_STOP_HPP_

// Shared cooperative cancellation for the analytic kernels and Analyze query faces: a one-way,
// thread-safe token with a raw poll ledger. A loop observes cancellation at its next poll; this
// header introduces no dependency on frontend bridges. There is no reset.
//
// NotePoll/PollCount let tests wait until a loop has actually polled before requesting cancel.
// Sites are small dense ints: kernels use ids below 16; the remaining ids are reserved for callers.
// LastPolledSite/TotalPolls are raw liveness evidence, not an atomic stage transition or progress
// percentage. The last site does not clear during a pause, and no site-to-stage mapping lives here.

#include <atomic>
#include <cassert>

namespace lumice::analytic {

// Thread-safe one-way cancellation with a poll ledger.
class StopToken {
 public:
  // Any thread. One-way: the first call wins and sticks; later calls are no-ops.
  void RequestCancel() { cancelled_.store(true, std::memory_order_relaxed); }
  bool CancelRequested() const { return cancelled_.load(std::memory_order_relaxed); }

  // Called by polling sites only; `site` in [0, kSiteCount). Relaxed: the ledger is evidence,
  // not ordering — the loop's own next read of CancelRequested() is what acts on the request.
  // The assert is the guard rail for the site constants' growth: a 33rd site fails loudly in
  // every debug/test build instead of writing out of bounds silently in release.
  void NotePoll(int site) const {
    assert(site >= 0 && site < kSiteCount);
    polls_[static_cast<size_t>(site)].fetch_add(1, std::memory_order_relaxed);
    // The liveness snapshot's two writes, same relaxed evidence discipline: last_site_ is the
    // active stage's data source, total_polls_ the monotonic tick (fetch_add only, so readers
    // across threads never see it decrease — that monotonicity is structural, not enforced).
    last_site_.store(site, std::memory_order_relaxed);
    total_polls_.fetch_add(1, std::memory_order_relaxed);
  }
  long PollCount(int site) const { return polls_[static_cast<size_t>(site)].load(std::memory_order_relaxed); }

  // The liveness snapshot (read from any thread): the last polled site (-1 before the first
  // poll — never a valid site id, so "no poll yet" and "site 0" stay distinct) and the total
  // poll count across all sites. These are raw liveness reads, not a named-stage API.
  int LastPolledSite() const { return last_site_.load(std::memory_order_relaxed); }
  long TotalPolls() const { return total_polls_.load(std::memory_order_relaxed); }

  static constexpr int kSiteCount = 32;

 private:
  std::atomic<bool> cancelled_{ false };
  mutable std::atomic<long> polls_[kSiteCount]{};
  mutable std::atomic<int> last_site_{ -1 };
  mutable std::atomic<long> total_polls_{ 0 };
};

// Why a stop fired. The legacy volatile flag is an explicit cancel (the signal entry's
// documented semantics), so it reports kCancelled, not a third word; deadline exhaustion is
// its own value because the query outcome axis keeps them distinct. When both fired, the
// explicit intent outranks the timer.
enum class StopReason { kNone, kCancelled, kDeadline };

}  // namespace lumice::analytic

#endif  // LUMICE_ANALYTIC_STOP_HPP_
