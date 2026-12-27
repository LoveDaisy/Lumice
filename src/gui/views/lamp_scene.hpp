#pragma once

#include <optional>
#include <string>

#include "gui/components/controls.hpp"
#include "gui/components/window_shell.hpp"
#include "presenter/lamp_scene_interaction.hpp"
#include "presenter/scene_document.hpp"

namespace lumice::gui {
struct GuiState;
namespace views {
// Session-only tool state. original is exclusively a press rollback, never a live document mirror.
struct LampSceneView {
  bool open = false, focus = false, fitted = false, grid = true;
  components::FloatingWindowState window;
  lamp_scene::Camera camera;
  components::PressCapture press;
  lamp_scene::Drag drag;
  std::optional<LampConfig> original;
  lamp_scene::Object target = lamp_scene::Object::kNone;
  lamp_scene::Object hover = lamp_scene::Object::kNone;
  lamp_scene::Object field_hover = lamp_scene::Object::kNone;
  components::CanvasRect canvas{};  // Current screen-coordinate canvas, including detached viewport origin.
};
enum class LampEditor { kMainPanel, kScene };
void DrawLampPositionChoice(LampEditor editor);

LampSceneView& LampSceneSession();
void OpenLampScene();
void ResetLampScene();  // Document replacement/Revert drops rollback without writing into the new document.
void RenderLampScene(GuiState& state);
lamp_scene::Scene LampSceneSnapshot(const LampConfig& lamp);
std::string LampSceneSummary(const LampConfig& lamp);
void DrawLampMediumNotice(const SceneDocument& scene);
}  // namespace views
}  // namespace lumice::gui
