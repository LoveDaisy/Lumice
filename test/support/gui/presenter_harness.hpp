#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "gui/gui_state.hpp"
#include "gui/server_poller.hpp"
#include "presenter/entry_editor_presenter.hpp"

namespace lumice::test {

inline gui::EntryEditorPresenter EntryPresenter(gui::GuiState& state) {
  return gui::EntryEditorPresenter(state, state);
}

// A deterministic source of backend observations, not a second lifecycle implementation.
// Feed Snapshot() to the real reconciler/presenter under test; epochs are deliberately NOT filtered
// here so stale-delivery tests exercise the production gate rather than the mock.
class FakeEngineSession {
 public:
  void PublishAt(int64_t millisecond, gui::PreviewSnapshot snapshot) {
    if (millisecond < now_) {
      throw std::invalid_argument("Cannot schedule an observation in the past");
    }
    pending_.push_back({ millisecond, std::move(snapshot) });
    std::stable_sort(pending_.begin(), pending_.end(), [](const auto& a, const auto& b) { return a.at < b.at; });
  }
  void Advance(int64_t milliseconds) {
    if (milliseconds < 0) {
      throw std::invalid_argument("Cannot reverse the test clock");
    }
    now_ += milliseconds;
    while (!pending_.empty() && pending_.front().at <= now_) {
      snapshot_ = std::move(pending_.front().snapshot);
      pending_.erase(pending_.begin());
      ++deliveries_;
    }
  }
  int64_t Now() const { return now_; }
  size_t Deliveries() const { return deliveries_; }
  const gui::PreviewSnapshot* Snapshot() const { return snapshot_ ? &*snapshot_ : nullptr; }

 private:
  struct Publication {
    int64_t at;
    gui::PreviewSnapshot snapshot;
  };
  int64_t now_ = 0;
  size_t deliveries_ = 0;
  std::vector<Publication> pending_;
  std::optional<gui::PreviewSnapshot> snapshot_;
};

// One pump per integer millisecond, including boundary publications, with no wall clock or sleep.
// A pump can dispatch commands, adopt a snapshot, and inspect the actual model's transitions.
template <typename Pump>
void DriveMilliseconds(FakeEngineSession& engine, int64_t duration, Pump&& pump) {
  if (duration < 0) {
    throw std::invalid_argument("Negative drive duration");
  }
  engine.Advance(0);
  pump(engine);
  for (int64_t tick = 0; tick < duration; ++tick) {
    engine.Advance(1);
    pump(engine);
  }
}

}  // namespace lumice::test
