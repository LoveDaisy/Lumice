#include "gui/views/inspector_drawing.hpp"

namespace lumice::gui::views {
namespace {
void Brightness(const InspectorFrame& frame, comp::CanvasRect rect) {
  if (!frame.display.brightness) {
    return;
  }
  const auto map = frame.data.raster.map.View();
  if (!map) {
    CanvasText(rect, frame.data.raster.error == LUMICE_OK ?
                         "BandSum pending" :
                         "BandSum call refused: " + std::to_string(frame.data.raster.error));
    return;
  }
  if (map->pinned) {
    CanvasText(rect, "Pinned pose law: no 2D brightness raster. Exact curves and along-arc factors below.");
    return;
  }
  if (map->truncated) {
    CanvasText(rect, "Stopped / truncated BandSum: no completed raster is asserted.");
    return;
  }
  double maximum = 0;
  for (int i = 0; i < map->pixel_count; ++i) {
    if (std::isfinite(map->brightness[i])) {
      maximum = std::max(maximum, map->brightness[i]);
    }
  }
  auto* ink = ImGui::GetWindowDrawList();
  ink->PushClipRect(rect.min, rect.max, true);
  constexpr int width = InspectorRaster::kWidth, height = InspectorRaster::kHeight;
  for (int i = 0; i < std::min(width * height, map->pixel_count); ++i) {
    const double value = map->brightness[i];
    const auto a = Plus(rect.min, ImVec2((i % width) * Width(rect) / width, (i / width) * Height(rect) / height));
    const auto b = Plus(a, ImVec2(Width(rect) / width + 0.5f, Height(rect) / height + 0.5f));
    if (!std::isfinite(value) || value < 0) {
      ink->AddLine(a, b, ImGui::GetColorU32(ImGuiCol_TextDisabled));
      continue;
    }
    const double level = maximum > 0 ? std::log1p(100 * value / maximum) / std::log(101.0) : 0;
    // One-hue sequential magnitude; unavailable pixels are hatched, never black zeros.
    const int c = static_cast<int>(28 + 180 * level);
    ink->AddRectFilled(a, b, IM_COL32(c / 3, c * 2 / 3, c, 255));
  }
  ink->PopClipRect();
  CanvasText(rect,
             "BandSum: 0 .. " + Number(maximum, " power/sr") + "; log display; " +
                 std::to_string(map->completed_samples) + " lattice samples",
             8);
  if (map->rank_zero) {
    CanvasText(rect,
               "Point-image total power " + Number(map->mass) + "; change " + Number(map->mass_error) +
                   (map->mass_converged ? "; refinement criterion met, not an error bound" : "; not converged"),
               28);
  }
  if (map->density_flags) {
    CanvasText(rect, "Density flags: " + std::to_string(map->density_flags), 48);
  }
}

void BlurEnvelope(const InspectorFrame& frame, int index, const presenter::Curve& curve, comp::CanvasRect rect) {
  const auto profile = frame.data.profiles.find(index);
  if (!frame.display.blur || profile == frame.data.profiles.end()) {
    return;
  }
  const auto& nodes = profile->second.nodes;
  auto* ink = ImGui::GetWindowDrawList();
  ink->PushClipRect(rect.min, rect.max, true);
  for (const auto& segment : curve.segments) {
    ImVec2 previous_upper{}, previous_lower{};
    int previous_index = -2;
    for (int i = segment.start_idx + 1; i <= segment.end_idx; ++i) {
      if (i <= 0 || i >= static_cast<int>(curve.nodes.size()) || i >= static_cast<int>(nodes.size())) {
        continue;
      }
      if (!nodes[i].raw_blur || !nodes[i].raw_blur->projection_available || nodes[i].raw_blur->status != 0) {
        continue;
      }
      const auto a = SkyProject(rect, curve.nodes[i - 1].sky), b = SkyProject(rect, curve.nodes[i].sky);
      if (!Finite(a) || !Finite(b) || std::abs(b.x - a.x) > Width(rect) / 2) {
        continue;
      }
      // Screen normal is derived from a physical great-circle normal, then projected.
      const auto& u = curve.nodes[i - 1].sky;
      const auto& v = curve.nodes[i].sky;
      double normal[]{ u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
      const double norm = std::hypot(normal[0], std::hypot(normal[1], normal[2]));
      if (norm < 1e-10) {
        continue;
      }  // unit-sphere normalized, not crystal-scale geometry
      const double sigma = nodes[i].raw_blur->sigma_perp;
      if (!std::isfinite(sigma) || sigma < 0) {
        continue;
      }
      double upper[3], lower[3];
      for (int j = 0; j < 3; ++j) {
        upper[j] = v[j] * std::cos(sigma) + normal[j] / norm * std::sin(sigma);
        lower[j] = v[j] * std::cos(sigma) - normal[j] / norm * std::sin(sigma);
      }
      auto up = SkyProject(rect, upper), down = SkyProject(rect, lower);
      if (!Finite(up) || !Finite(down) || std::abs(up.x - down.x) > Width(rect) / 2) {
        continue;
      }
      if (previous_index == i - 1) {
        const float orientation = (up.x - down.x) * (previous_upper.x - previous_lower.x) +
                                  (up.y - down.y) * (previous_upper.y - previous_lower.y);
        if (orientation < 0) {
          std::swap(up, down);
        }
        if (std::abs(up.x - previous_upper.x) <= Width(rect) / 2 &&
            std::abs(down.x - previous_lower.x) <= Width(rect) / 2) {
          ink->AddQuadFilled(previous_upper, up, down, previous_lower, IM_COL32(51, 140, 237, 50));
        }
      }
      previous_upper = up;
      previous_lower = down;
      previous_index = i;
    }
  }
  ink->PopClipRect();
}
void Chromatic(const InspectorFrame& frame, comp::CanvasRect rect) {
  if (!frame.display.chromatic || !CurrentDetails(frame)) {
    return;
  }
  auto* ink = ImGui::GetWindowDrawList();
  ink->PushClipRect(rect.min, rect.max, true);
  for (const auto& shift : frame.data.selected.chromatic) {
    if (!shift.raw || !shift.raw->available) {
      continue;
    }
    const auto red = SkyProject(rect, shift.raw->red.node.sky), blue = SkyProject(rect, shift.raw->blue.node.sky);
    if (!Finite(red) || !Finite(blue) || std::abs(red.x - blue.x) > Width(rect) / 2) {
      continue;
    }
    ink->AddLine(red, blue, ImGui::GetColorU32(ImGuiCol_Text), UiPx(1));
    ink->AddCircle(red, UiPx(4), kComparisonOrange, 0, UiPx(2));
    ink->AddRect(Plus(blue, ImVec2(-UiPx(4), -UiPx(4))), Plus(blue, ImVec2(UiPx(4), UiPx(4))), kComparisonBlue);
    const std::string label =
        shift.internal_index < 0 ? "Position dispersion" : "TIR turn " + std::to_string(shift.internal_index);
    ink->AddText(Plus(blue, ImVec2(UiPx(6), 0)), ImGui::GetColorU32(ImGuiCol_Text), label.c_str());
  }
  ink->PopClipRect();
}
}  // namespace

void DrawInspectorSky(const InspectorFrame& frame, comp::PressCapture& press, InspectorEdits& edits) {
  const auto rect = Canvas("Sky Map / equal-area longitude x sin(latitude)", UiPx(44));
  CanvasBackground(rect);
  Brightness(frame, rect);
  auto* ink = ImGui::GetWindowDrawList();
  ink->PushClipRect(rect.min, rect.max, true);
  for (int i = 1; i < 4; ++i) {
    const float x = rect.min.x + Width(rect) * i / 4;
    ink->AddLine(ImVec2(x, rect.min.y), ImVec2(x, rect.max.y), ImGui::GetColorU32(ImGuiCol_Border));
  }
  ink->AddLine(ImVec2(rect.min.x, rect.min.y + Height(rect) / 2), ImVec2(rect.max.x, rect.min.y + Height(rect) / 2),
               ImGui::GetColorU32(ImGuiCol_Border));
  ink->PopClipRect();
  const comp::InputRoute route{ "pick", rect };
  const auto event = comp::RouteCanvasInput("sky_pick", rect, { { &route, 1 } }, press);
  const comp::PickRequest pick{ event.stationary_release, event.position };
  std::optional<comp::NodeHit> hit;
  const auto selection = frame.model.Selection().arc;
  comp::CurveCursor cursor;
  if (selection) {
    cursor.selected = comp::NodeHit{ static_cast<uint64_t>(selection->curve), static_cast<size_t>(selection->node) };
  }
  const auto& curves = frame.model.Curves().curves;
  for (int c = 0; c < static_cast<int>(curves.size()); ++c) {
    const auto& curve = curves[c];
    if (!frame.model.LayerVisible(curve.layer) || !presenter::InspectorCurveSelectable(curve)) {
      continue;
    }
    BlurEnvelope(frame, c, curve, rect);
    std::vector<std::vector<comp::ScreenNode>> storage;
    std::vector<bool> point_images;
    for (const auto& segment : curve.segments) {
      const bool point_image = segment.kind == 1 || curve.layer == presenter::CurveLayer::kFiber;
      storage.emplace_back();
      point_images.push_back(point_image);
      for (int n = segment.start_idx; n <= segment.end_idx && n < static_cast<int>(curve.nodes.size()); ++n) {
        if (n < 0) {
          continue;
        }
        if (curve.layer == presenter::CurveLayer::kFiber) {
          // A sky-point Fiber has one point image. Retain an actual native node
          // (the selected one when present), not a fabricated arc on the sky.
          const int representative = selection && selection->curve == c ? selection->node : segment.start_idx;
          if (n != representative) {
            continue;
          }
        }
        const auto point = SkyProject(rect, curve.nodes[n].sky);
        if (!storage.back().empty() && std::abs(storage.back().back().position.x - point.x) > Width(rect) / 2) {
          storage.emplace_back();
          point_images.push_back(point_image);
        }
        storage.back().push_back({ point, comp::NodeHit{ static_cast<uint64_t>(c), static_cast<size_t>(n) } });
      }
    }
    std::vector<comp::ScreenRun> runs;
    for (size_t i = 0; i < storage.size(); ++i) {
      const auto& run = storage[i];
      runs.push_back({ { run.data(), run.size() }, point_images[i] });
    }
    std::vector<comp::EventMark> marks;
    for (const auto& mark : curve.events) {
      marks.push_back({ SkyProject(rect, mark.value.sky) });
    }
    if (auto result =
            comp::DrawCurveInk(rect, { runs.data(), runs.size() }, { marks.data(), marks.size() }, cursor, pick)) {
      hit = result;
    }
  }
  Chromatic(frame, rect);
  if (frame.model.Selection().sky) {
    const auto point = SkyProject(rect, frame.model.Selection().sky->data());
    ink->PushClipRect(rect.min, rect.max, true);
    ink->AddCircle(point, UiPx(7), ImGui::GetColorU32(ImGuiCol_Text), 0, UiPx(2));
    ink->PopClipRect();
  }
  if (event.stationary_release) {
    if (hit) {
      auto edit = ModeEdit(InspectorEdit::Kind::kArcNode, static_cast<int>(hit->curve));
      edit.node = static_cast<int>(hit->node);
      edits.push_back(edit);
    } else {
      auto edit = ModeEdit(InspectorEdit::Kind::kSkyPoint, 0);
      edit.vector = SkyUnproject(rect, event.position);
      edits.push_back(edit);
    }
  }
  ReserveCanvas(rect);
  ImGui::TextDisabled("Click a curve node or an independent sky point. Diamonds: exact events.");
  ImGui::TextDisabled("Blur: profiled curves only (select arc); circle/square: red/blue correctors.");
}
}  // namespace lumice::gui::views
