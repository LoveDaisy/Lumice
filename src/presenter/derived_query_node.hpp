#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <exception>
#include <functional>
#include <future>
#include <list>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "presenter/analyze_viewmodel.hpp"

namespace lumice::presenter {

struct CachePolicy {
  enum class Kind { kLru, kPinLatest, kNone };
  Kind kind;
  std::size_t capacity;
  static CachePolicy Lru(std::size_t capacity) { return { Kind::kLru, capacity }; }
  static CachePolicy PinLatest() { return { Kind::kPinLatest, 1 }; }
  static CachePolicy None() { return { Kind::kNone, 0 }; }
};

// Owner-thread dependency edges. Declare an acyclic upstream chain before execution;
// weak edges permit either destruction order. Workers never touch the graph.
class QueryDependency {
 public:
  QueryDependency();
  virtual ~QueryDependency();
  QueryDependency(const QueryDependency&) = delete;
  QueryDependency& operator=(const QueryDependency&) = delete;
  void DependsOn(QueryDependency& upstream);

 protected:
  void OnInvalidation(std::function<void(bool)> callback);
  void InvalidateDependents(bool join = false);

 private:
  struct State;
  std::shared_ptr<State> state_;
};

// One asynchronous slot, with immutable execution keys and explicit retained-result
// ownership. A changed key cancels immediately; Poll drains the old worker before
// Start can launch another. Callers may inspect stopped partial results, but only
// an unstopped, current completion enters the cache. All methods except the compute
// callback run on the owner thread. Captured inputs must outlive Join/Reset.
template <class Key, class Result>
class DerivedQueryNode : public QueryDependency {
 public:
  struct Completion {
    const Key key;
    std::shared_ptr<Result> result;
    std::exception_ptr error;
    bool key_current, stopped;
  };
  explicit DerivedQueryNode(CachePolicy policy = CachePolicy::None()) : policy_(policy) {
    OnInvalidation([this](bool join) {
      if (join) {
        Reset();
      } else {
        Invalidate();
        ClearCache();
      }
    });
  }
  ~DerivedQueryNode() override { Reset(); }

  void SetKey(Key key) {
    if (key_ && *key_ == key) {
      return;
    }
    Invalidate();
    key_ = std::make_shared<const Key>(std::move(key));
    const auto found =
        std::find_if(cache_.begin(), cache_.end(), [&](const auto& entry) { return entry.first == *key_; });
    if (found != cache_.end()) {
      value_ = found->second;
      cache_.splice(cache_.begin(), cache_, found);
    }
  }
  void Invalidate() {
    Cancel();
    key_.reset();
    value_.reset();
    InvalidateDependents();
  }
  void Cancel() {
    if (ticket_) {
      ticket_->RequestStop();
    }
  }
  bool Busy() const { return worker_.valid(); }
  bool WorkerCurrent() const { return Busy() && worker_key_ == key_; }
  const std::shared_ptr<Result>& Value() const { return value_; }
  std::size_t RetainedCount() const {
    return policy_.kind == CachePolicy::Kind::kLru ? cache_.size() : (value_ ? 1 : 0);
  }

  // Also supports externally assembled results, e.g. an aggregate document cache.
  void Publish(std::shared_ptr<Result> value) {
    if (!key_ || policy_.kind == CachePolicy::Kind::kNone) {
      return;
    }
    value_ = std::move(value);
    if (policy_.kind == CachePolicy::Kind::kLru) {
      cache_.remove_if([&](const auto& entry) { return entry.first == *key_; });
      if (policy_.capacity) {
        cache_.emplace_front(*key_, value_);
        while (cache_.size() > policy_.capacity) {
          cache_.pop_back();
        }
      } else {
        value_.reset();
      }
    }
  }
  template <class Compute>
  bool Start(Key key, Compute compute, std::uint64_t sequence = 0) {
    SetKey(std::move(key));
    if (Busy() || value_) {
      return false;
    }
    ticket_ = std::make_shared<QueryTicket>();
    ticket_->sequence = sequence;
    worker_key_ = key_;
    worker_ =
        std::async(std::launch::async, [key = worker_key_, ticket = ticket_, compute = std::move(compute)]() mutable {
          return std::make_shared<Result>(compute(*key, ticket));
        });
    return true;
  }
  std::optional<Completion> Poll() {
    if (!Busy() || worker_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
      return std::nullopt;
    }
    Completion out{ *worker_key_, nullptr, nullptr, worker_key_ == key_, QueryTicket::ShouldStop(ticket_.get()) != 0 };
    try {
      out.result = worker_.get();
    } catch (...) {
      out.error = std::current_exception();
    }
    ticket_.reset();
    worker_key_.reset();
    if (out.key_current && !out.stopped && !out.error) {
      Publish(out.result);
    }
    return out;
  }
  void Join() {
    Cancel();
    if (Busy()) {
      worker_.wait();
      worker_ = {};
    }
    ticket_.reset();
    worker_key_.reset();
  }
  void ClearCache() {
    value_.reset();
    cache_.clear();
  }
  void Reset() {
    Cancel();
    InvalidateDependents(true);
    Join();
    key_.reset();
    ClearCache();
  }

 private:
  const CachePolicy policy_;
  std::shared_ptr<const Key> key_, worker_key_;
  std::shared_ptr<Result> value_;
  std::list<std::pair<Key, std::shared_ptr<Result>>> cache_;
  std::shared_ptr<QueryTicket> ticket_;
  std::future<std::shared_ptr<Result>> worker_;
};

}  // namespace lumice::presenter
