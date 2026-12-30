#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <future>
#include <stdexcept>
#include <thread>

#include "presenter/derived_query_node.hpp"

namespace lumice::presenter {
namespace {
using Node = DerivedQueryNode<int, int>;

std::optional<Node::Completion> Await(Node& node) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (std::chrono::steady_clock::now() < deadline) {
    if (auto completed = node.Poll()) {
      return completed;
    }
    std::this_thread::yield();
  }
  return std::nullopt;
}

// Hold an actual running execution across a host-side state transition. Release
// before asserting so a failed assertion cannot strand a worker at teardown.
struct Gate {
  std::promise<void> entered, release;
  std::shared_future<void> released = release.get_future().share();
  auto Compute() {
    return [this](int key, const auto& ticket) {
      entered.set_value();
      released.wait();
      return QueryTicket::ShouldStop(ticket.get()) ? -key : key;
    };
  }
  void Wait() { EXPECT_EQ(entered.get_future().wait_for(std::chrono::seconds(5)), std::future_status::ready); }
};

TEST(DerivedQueryNode, EqualKeysReuseResultsAndLruEvictsTheLeastRecentlyUsed) {
  Node node(CachePolicy::Lru(2));
  int calls = 0;
  const auto compute = [&calls](int key, const auto&) { return ++calls * 10 + key; };
  ASSERT_TRUE(node.Start(1, compute));
  ASSERT_TRUE(Await(node));
  EXPECT_EQ(*node.Value(), 11);
  EXPECT_FALSE(node.Start(1, compute));
  ASSERT_TRUE(node.Start(2, compute));
  ASSERT_TRUE(Await(node));
  node.SetKey(1);  // Touch 1; inserting 3 must evict 2.
  EXPECT_FALSE(node.Start(1, compute));
  EXPECT_EQ(*node.Value(), 11);
  ASSERT_TRUE(node.Start(3, compute));
  ASSERT_TRUE(Await(node));
  EXPECT_EQ(node.RetainedCount(), 2u);
  node.SetKey(2);
  EXPECT_FALSE(node.Value());
  ASSERT_TRUE(node.Start(2, compute));
  ASSERT_TRUE(Await(node));
  EXPECT_EQ(calls, 4);
}

TEST(DerivedQueryNode, PinLatestReleasesOldPayloadWithoutAnLruAndNoneRetainsNothing) {
  Node latest(CachePolicy::PinLatest()), none(CachePolicy::None());
  int calls = 0;
  const auto compute = [&calls](int key, const auto&) {
    ++calls;
    return key;
  };
  ASSERT_TRUE(latest.Start(1, compute));
  ASSERT_TRUE(Await(latest));
  std::weak_ptr<int> first = latest.Value();
  EXPECT_EQ(latest.RetainedCount(), 1u);
  EXPECT_FALSE(latest.Start(1, compute));
  latest.SetKey(2);
  EXPECT_TRUE(first.expired());
  EXPECT_EQ(latest.RetainedCount(), 0u);
  ASSERT_TRUE(latest.Start(2, compute));
  ASSERT_TRUE(Await(latest));
  EXPECT_EQ(latest.RetainedCount(), 1u);
  latest.SetKey(1);
  EXPECT_FALSE(latest.Value());
  ASSERT_TRUE(latest.Start(1, compute));
  ASSERT_TRUE(Await(latest));
  ASSERT_TRUE(none.Start(1, compute));
  ASSERT_TRUE(Await(none));
  EXPECT_FALSE(none.Value());
  EXPECT_EQ(none.RetainedCount(), 0u);
  ASSERT_TRUE(none.Start(1, compute));
  ASSERT_TRUE(Await(none));
  EXPECT_EQ(calls, 5);
}

TEST(DerivedQueryNode, CancellationIsIsolatedAndStoppedPartialResultsAreNeverCached) {
  Node a(CachePolicy::Lru(8)), b(CachePolicy::PinLatest());
  Gate ga, gb;
  EXPECT_TRUE(a.Start(1, ga.Compute()));
  EXPECT_TRUE(b.Start(2, gb.Compute()));
  ga.Wait();
  gb.Wait();
  a.Cancel();
  ga.release.set_value();
  gb.release.set_value();
  const auto cancelled = Await(a), independent = Await(b);
  ASSERT_TRUE(cancelled);
  ASSERT_TRUE(independent);
  EXPECT_TRUE(cancelled->key_current);
  EXPECT_TRUE(cancelled->stopped);
  EXPECT_EQ(*cancelled->result, -1);
  EXPECT_EQ(a.RetainedCount(), 0u);
  EXPECT_FALSE(independent->stopped);
  EXPECT_EQ(*b.Value(), 2);
}

TEST(DerivedQueryNode, ChangedUpstreamKeysInvalidateAndCancelTheEntireDownstreamChain) {
  Node upstream, child(CachePolicy::Lru(8)), leaf(CachePolicy::PinLatest()), unrelated;
  child.DependsOn(upstream);
  leaf.DependsOn(child);
  upstream.SetKey(1);
  Gate gc, gl, gu;
  EXPECT_TRUE(child.Start(7, gc.Compute()));
  EXPECT_TRUE(leaf.Start(9, gl.Compute()));
  EXPECT_TRUE(unrelated.Start(11, gu.Compute()));
  gc.Wait();
  gl.Wait();
  gu.Wait();
  upstream.SetKey(1);
  EXPECT_TRUE(child.WorkerCurrent());
  EXPECT_TRUE(leaf.WorkerCurrent());
  upstream.SetKey(2);
  EXPECT_FALSE(child.WorkerCurrent());
  EXPECT_FALSE(leaf.WorkerCurrent());
  gc.release.set_value();
  gl.release.set_value();
  gu.release.set_value();
  const auto c = Await(child), l = Await(leaf), u = Await(unrelated);
  ASSERT_TRUE(c);
  ASSERT_TRUE(l);
  ASSERT_TRUE(u);
  EXPECT_FALSE(c->key_current);
  EXPECT_FALSE(l->key_current);
  EXPECT_TRUE(c->stopped);
  EXPECT_TRUE(l->stopped);
  EXPECT_FALSE(u->stopped);
  EXPECT_EQ(child.RetainedCount(), 0u);
  EXPECT_EQ(leaf.RetainedCount(), 0u);
  ASSERT_TRUE(child.Start(7, [](int key, const auto&) { return key; }));
  ASSERT_TRUE(Await(child));
  ASSERT_TRUE(child.Value());
  upstream.SetKey(3);
  EXPECT_FALSE(child.Value());
  EXPECT_EQ(child.RetainedCount(), 0u);
}

TEST(DerivedQueryNode, ReplacementFencesAnUncooperativeWorkerAndCapturesExceptions) {
  Node node(CachePolicy::Lru(8));
  Gate gate;
  EXPECT_TRUE(node.Start(1, [&gate](int key, const auto&) {
    gate.entered.set_value();
    gate.released.wait();
    return key;  // Deliberately ignores stop.
  }));
  gate.Wait();
  node.SetKey(2);
  EXPECT_FALSE(node.Start(2, [](int key, const auto&) { return key; }));
  gate.release.set_value();
  const auto stale = Await(node);
  ASSERT_TRUE(stale);
  EXPECT_EQ(stale->key, 1);
  EXPECT_FALSE(stale->key_current);
  EXPECT_TRUE(stale->stopped);
  EXPECT_FALSE(node.Value());
  ASSERT_TRUE(node.Start(2, [](int, const auto&) -> int { throw std::runtime_error("query failure"); }));
  const auto failure = Await(node);
  ASSERT_TRUE(failure);
  EXPECT_TRUE(failure->key_current);
  ASSERT_TRUE(failure->error);
  EXPECT_THROW(std::rethrow_exception(failure->error), std::runtime_error);
  EXPECT_EQ(node.RetainedCount(), 0u);
}

TEST(DerivedQueryNode, DestructionJoinsWorkersBeforeReleasingUpstreamOwnedState) {
  Node child;
  std::atomic<int> observed{ 0 };
  std::promise<void> entered;
  {
    Node upstream(CachePolicy::PinLatest());
    upstream.SetKey(1);
    upstream.Publish(std::make_shared<int>(42));
    child.DependsOn(upstream);
    const int* borrowed = upstream.Value().get();
    EXPECT_TRUE(child.Start(1, [borrowed, &observed, &entered](int, const auto& ticket) {
      entered.set_value();
      while (!QueryTicket::ShouldStop(ticket.get())) {
        std::this_thread::yield();
      }
      observed = *borrowed;
      return *borrowed;
    }));
    EXPECT_EQ(entered.get_future().wait_for(std::chrono::seconds(5)), std::future_status::ready);
  }
  EXPECT_FALSE(child.Busy());
  EXPECT_EQ(observed.load(), 42);
  {
    Node own;
    EXPECT_TRUE(own.Start(1, [&observed](int, const auto& ticket) {
      while (!QueryTicket::ShouldStop(ticket.get())) {
        std::this_thread::yield();
      }
      observed = 43;
      return 0;
    }));
  }
  EXPECT_EQ(observed.load(), 43);
}
}  // namespace
}  // namespace lumice::presenter
