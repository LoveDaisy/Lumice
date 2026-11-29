#ifndef LUMICE_TEST_SUPPORT_GUI_READINESS_HPP
#define LUMICE_TEST_SUPPORT_GUI_READINESS_HPP

#include <memory>

#include "gui/analyze_survey.hpp"
#include "gui/server_poller.hpp"
#include "imgui_te_context.h"

namespace lumice::test {

// Persistent work/identity acknowledgements, not elapsed time, establish a correctness premise.
// The harness watchdog still bounds a stuck case. Never keep pumping a poisoned coroutine.
template <typename Predicate>
bool AwaitGuiReady(ImGuiTestContext* ctx, Predicate ready) {
  while (!ctx->IsError()) {
    if (ready()) {
      return true;
    }
    ctx->Yield();
  }
  return false;
}

inline bool NewPreviewPayload(const std::shared_ptr<const gui::PreviewSnapshot>& current,
                              const std::shared_ptr<const gui::PreviewSnapshot>& baseline) {
  return current && current->valid && current->payload && baseline &&
         current->texture_serial > baseline->texture_serial && current->payload != baseline->payload &&
         current->payload->payload_epoch == current->epoch;
}

// Completion alone need not mean the final texture has reached the main thread. Require the
// current epoch's fixed-work payload AND its consumed serial before inspecting rendered pixels.
inline bool ConsumedPreviewPayload(const std::shared_ptr<const gui::PreviewSnapshot>& snapshot,
                                   unsigned long long epoch, unsigned long long consumed_serial,
                                   unsigned long long expected_rays) {
  return snapshot && snapshot->valid && snapshot->epoch == epoch && snapshot->payload &&
         snapshot->payload->payload_epoch == epoch && snapshot->payload->texture_ray_count == expected_rays &&
         snapshot->texture_serial != 0 && snapshot->texture_serial == consumed_serial;
}

// Presentation correctness needs a complete document, not a prefix chosen by machine speed.
// Only test scopes disable the executor's numerical deadline; the real worker, cancellation,
// identity/adoption gates and drawing all remain in use. Production never constructs this guard.
class ScopedDeadlineFreeQueries {
 public:
  explicit ScopedDeadlineFreeQueries(gui::SurveyExecutor& executor) : executor_(executor) {
    executor_.SetQueryDeadlineDisabledForTest(true);
  }
  ~ScopedDeadlineFreeQueries() { executor_.SetQueryDeadlineDisabledForTest(false); }
  ScopedDeadlineFreeQueries(const ScopedDeadlineFreeQueries&) = delete;
  ScopedDeadlineFreeQueries& operator=(const ScopedDeadlineFreeQueries&) = delete;

 private:
  gui::SurveyExecutor& executor_;
};

}  // namespace lumice::test

#endif  // LUMICE_TEST_SUPPORT_GUI_READINESS_HPP
