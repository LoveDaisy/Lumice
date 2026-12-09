#ifndef LUMICE_TEST_SUPPORT_GUI_FAKE_ENGINE_SESSION_HPP
#define LUMICE_TEST_SUPPORT_GUI_FAKE_ENGINE_SESSION_HPP

#include <memory>
#include <vector>

#include "presenter/render_session_presenter.hpp"

namespace lumice::test {

// A scriptable command/observation port, not a simulator. No server, worker or clock exists here.
class FakeEngineSession final : public gui::IEngineSession {
 public:
  enum class Command { kCommit, kContinue, kPause, kStart, kRestart, kStop, kDisplay };
  std::vector<Command> commands;
  gui::EngineCommit commit{ LUMICE_OK, true, 1 };
  gui::EngineCommit continuation{ LUMICE_OK, true, 2 };
  bool display_succeeds = true;
  bool stop_inflight = false;
  bool continued_infinite = false;
  LUMICE_RayCount continued_rays = 0;
  std::optional<gui::RenderSessionPresenter::DisplayStateBaseline> pushed_display;
  std::shared_ptr<gui::PreviewSnapshot> snapshot;

  gui::EngineCommit Commit() override {
    commands.push_back(Command::kCommit);
    return commit;
  }
  gui::EngineCommit Continue(bool infinite, LUMICE_RayCount rays) override {
    commands.push_back(Command::kContinue);
    continued_infinite = infinite;
    continued_rays = rays;
    return continuation;
  }
  void PausePolling() override { commands.push_back(Command::kPause); }
  void StartPolling() override { commands.push_back(Command::kStart); }
  void WakeForRestart() override { commands.push_back(Command::kRestart); }
  void Stop() override {
    commands.push_back(Command::kStop);
    stop_inflight = true;
  }
  bool PushDisplay(const gui::SceneDocument& document) override {
    commands.push_back(Command::kDisplay);
    if (display_succeeds) {
      pushed_display = gui::RenderSessionPresenter::SnapshotDisplayState(document);
    }
    return display_succeeds;
  }

  gui::PreviewSnapshot& Publish(uint64_t epoch, int lifecycle = LUMICE_LIFECYCLE_RUNNING) {
    snapshot = std::make_shared<gui::PreviewSnapshot>();
    snapshot->valid = true;
    snapshot->epoch = epoch;
    snapshot->lifecycle = lifecycle;
    return *snapshot;
  }
  std::shared_ptr<gui::TexturePayload> Texture(uint64_t epoch, unsigned long long serial, float intensity = 2.0f) {
    auto payload = std::make_shared<gui::TexturePayload>();
    payload->payload_epoch = epoch;
    payload->snapshot_intensity = intensity;
    payload->texture_ray_count = 100;
    payload->emitted_energy = 17;
    payload->effective_pixels = 64;
    payload->axis_solid_angle = 0.125f;
    payload->anchor_l99_sky = 4;
    snapshot->payload = payload;
    snapshot->texture_serial = serial;
    return payload;
  }
  void Observe(gui::RenderSessionPresenter& session) const { session.Observe(snapshot.get(), stop_inflight); }
  void Tail(gui::RenderSessionPresenter& session, const gui::SceneDocument& document) {
    session.ApplyEffects(document, this, gui::ReconcileGuiEffects(document, session));
  }
};

}  // namespace lumice::test
#endif
