#include "gui/components/object_orbit.hpp"

#include <algorithm>
#include <cmath>

#include "gui/theme.hpp"

namespace lumice::gui::components {

TrackballInput RouteTrackballInput(const char* id, CanvasRect rect, PressCapture& press) {
  const InputRoute orbit{ "trackball", rect };
  const auto event = RouteCanvasInput(id, rect, { { &orbit, 1 } }, press);
  TrackballInput input;
  if (event.phase == CanvasPhase::kHeld && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
    input.delta = event.delta;
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
    input.wheel = ImGui::GetIO().MouseWheel;
  }
  // The router borrows a stable canvas without advancing layout. This preview is a form row:
  // reserve its footprint before the style/reset controls, as its former hit target did.
  ImGui::Dummy({ rect.max.x - rect.min.x, rect.max.y - rect.min.y });
  return input;
}

ObjectOrbitView ApplyObjectOrbit(ObjectOrbitView view, const ObjectOrbitEdit& edit) {
  switch (edit.kind) {
    case ObjectOrbitEdit::Kind::kDrag:
      if (std::isfinite(edit.horizontal) && std::isfinite(edit.vertical)) {
        const auto angles = object_orbit::Drag({ view.yaw, view.pitch }, edit.horizontal, edit.vertical);
        view.yaw = angles.yaw;
        view.pitch = angles.pitch;
      }
      break;
    case ObjectOrbitEdit::Kind::kZoom:
      if (std::isfinite(edit.zoom_factor) && edit.zoom_factor > 0) {
        view.zoom = std::clamp(view.zoom * edit.zoom_factor, 0.2, 5.0);
      }
      break;
    case ObjectOrbitEdit::Kind::kReset:
      view = {};
      break;
    case ObjectOrbitEdit::Kind::kNone:
      break;
  }
  return view;
}

ObjectOrbitEdit RouteObjectOrbitInput(const char* id, CanvasRect rect, PressCapture& press, ImGuiID wheel_owner,
                                      CanvasEvent* routed_event) {
  const InputRoute route{ "orbit", rect };
  InputRoutes routes{ { &route, 1 }, wheel_owner, "zoom" };
  const auto event = RouteCanvasInput(id, rect, routes, press);
  if (routed_event) {
    *routed_event = event;
  }
  if (event.phase == CanvasPhase::kPress && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
    // Reset consumes the second press through release; it must not immediately orbit again.
    press.action.clear();
    press.suppressed = true;
    return { ObjectOrbitEdit::Kind::kReset };
  }
  if (event.phase == CanvasPhase::kHeld) {
    const auto delta = object_orbit::PixelDrag(event.delta.x, event.delta.y, UiPx(1));
    return { ObjectOrbitEdit::Kind::kDrag, delta.yaw, delta.pitch };
  }
  if (event.phase == CanvasPhase::kWheel) {
    return { ObjectOrbitEdit::Kind::kZoom, 0, 0, std::pow(1.2, -event.wheel) };
  }
  return {};
}

}  // namespace lumice::gui::components
