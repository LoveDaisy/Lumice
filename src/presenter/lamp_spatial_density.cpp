#include "presenter/lamp_spatial_density.hpp"

#include <algorithm>
#include <cmath>

namespace lumice::presenter {
LampSpatialDensity ReadLampSpatialDensity(const SelectedLampCapture& capture, const LUMICE_QueryControl* control) {
  LampSpatialDensity out;
  const auto query = ReduceSelectedLamp(capture, {}, control);
  out.error = query.error;
  if (query.summary.status == LUMICE_LAMP_QUERY_CANCELLED) {
    out.status = LUMICE_LAMP_POINT_CANCELLED;
  }
  if (out.error != LUMICE_OK || query.summary.status != LUMICE_LAMP_QUERY_COMPLETE || !query.summary.has_estimate) {
    return out;
  }
  LUMICE_LampPointStream* raw = nullptr;
  out.error = LUMICE_LampPointStreamOpen(query.owner.get(), &raw);
  const std::unique_ptr<LUMICE_LampPointStream, void (*)(LUMICE_LampPointStream*)> stream(
      raw, [](LUMICE_LampPointStream* p) { LUMICE_LampPointStreamDestroy(&p); });
  if (out.error != LUMICE_OK) {
    return out;
  }
  std::vector<LUMICE_LampQueryPoint> page(LUMICE_LAMP_POINT_MAX_POINTS);
  do {
    LUMICE_LampPointPage result{};
    out.error = LUMICE_LampPointStreamRead(raw, query.owner.get(), page.data(), page.size(), LUMICE_LAMP_POINT_MAX_SCAN,
                                           control, &result);
    out.status = result.status;
    if (out.error != LUMICE_OK || (out.status != LUMICE_LAMP_POINT_MORE && out.status != LUMICE_LAMP_POINT_COMPLETE)) {
      out.points.clear();
      return out;
    }
    for (std::size_t i = 0; i < result.count; ++i) {
      const auto& p = page[i];
      out.points.push_back({ { p.position[0], p.position[1], p.position[2] }, p.b, p.y, p.run, p.event });
      out.maximum_y = std::max(out.maximum_y, p.y);
    }
  } while (out.status == LUMICE_LAMP_POINT_MORE);
  return out;
}
std::optional<std::size_t> PickLampDensity(const LampSpatialDensity& data, const LampQuerySlice& slice,
                                           const LampDensityCamera& camera, lamp_scene::Viewport viewport,
                                           const LUMICE_AnnotationView& eye, std::optional<lamp_scene::Vec2> pixel,
                                           double radius, std::optional<std::size_t> after) {
  if (data.error != LUMICE_OK || data.status != LUMICE_LAMP_POINT_COMPLETE) {
    return std::nullopt;
  }
  std::optional<std::size_t> best;
  for (std::size_t step = 0; step < data.points.size(); ++step) {
    const auto i = after ? (*after + 1 + step) % data.points.size() : step;
    const auto& p = data.points[i];
    if (!(p.y > 0) || !std::isfinite(p.y) || !LampPointSelected(p, slice)) {
      continue;
    }
    if (pixel) {
      const auto q = ProjectLampDensity(camera, viewport, p.position, eye);
      if (!q || std::hypot(q->x - pixel->x, q->y - pixel->y) > radius) {
        continue;
      }
    }
    if (after) {
      return i;
    }
    if (!best || p.y > data.points[*best].y) {
      best = i;
    }
  }
  return best;
}
const char* LampDensityBoxView(const std::vector<LUMICE_LampSelectionPlane>& planes) {
  if (planes.size() != 4) {
    return "custom";
  }
  for (const auto view : { LampDensityView::kSide, LampDensityView::kTop }) {
    LampDensityCamera camera;
    SetLampDensityView(camera, view);
    const auto basis = lamp_scene::CameraFrame(camera.spatial);
    const auto matches = [](const double* normal, lamp_scene::Vec3 expected) {
      return std::abs(normal[0] - expected.x) < 1e-9 && std::abs(normal[1] - expected.y) < 1e-9 &&
             std::abs(normal[2] - expected.z) < 1e-9;
    };
    if (matches(planes[0].normal, basis.right) && matches(planes[1].normal, basis.right * -1) &&
        matches(planes[2].normal, basis.up) && matches(planes[3].normal, basis.up * -1)) {
      return view == LampDensityView::kSide ? "Side" : "Top";
    }
  }
  return "custom";
}

bool SameLampPlanes(const std::vector<LUMICE_LampSelectionPlane>& a, const std::vector<LUMICE_LampSelectionPlane>& b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const auto& x, const auto& y) {
           return std::equal(std::begin(x.normal), std::end(x.normal), y.normal) && x.offset == y.offset;
         });
}
bool LampPointSelected(const LampDensityPoint& p, const LampQuerySlice& slice) {
  const bool distance = (p.b >= slice.lower_m && p.b < slice.upper_m) != slice.complement;
  bool inside = true;
  for (const auto& plane : slice.planes) {
    inside &= lamp_scene::Dot(p.position, { plane.normal[0], plane.normal[1], plane.normal[2] }) <= plane.offset;
  }
  return inside && distance;
}
void SetLampDensityView(LampDensityCamera& c, LampDensityView view) {
  c.view = view;
  c.spatial.view = view == LampDensityView::kTop  ? lamp_scene::View::kTop :
                   view == LampDensityView::kSide ? lamp_scene::View::kSide :
                                                    lamp_scene::View::kOblique;
}
std::optional<lamp_scene::Vec2> ProjectLampDensity(const LampDensityCamera& c, lamp_scene::Viewport v,
                                                   lamp_scene::Vec3 p, const LUMICE_AnnotationView& eye,
                                                   double radius) {
  if (c.view != LampDensityView::kEye) {
    if (!lamp_scene::Visible(c.spatial, v, p, radius)) {
      return std::nullopt;
    }
    return lamp_scene::Project(c.spatial, v, p);
  }
  // Projection consumes light travel toward the observer, opposite the world offset.
  const auto direction = lamp_scene::Unit(p) * -1;
  if (lamp_scene::Length(p) == 0 || eye.width <= 0 || eye.height <= 0) {
    return std::nullopt;
  }
  const float sky[]{ static_cast<float>(direction.x), static_cast<float>(direction.y),
                     static_cast<float>(direction.z) };
  float x = 0, y = 0;
  int valid = 0;
  if (LUMICE_ProjectDirection(&eye, sky, &x, &y, &valid) != LUMICE_OK || !valid) {
    return std::nullopt;
  }
  const double scale = std::min(v.width / eye.width, v.height / eye.height);
  return lamp_scene::Vec2{ (v.width - eye.width * scale) * 0.5 + x * scale,
                           (v.height - eye.height * scale) * 0.5 + y * scale };
}
void FitLampDensity(LampDensityCamera& c, lamp_scene::Viewport v, const LampSpatialDensity& data,
                    lamp_scene::Vec3 lamp) {
  lamp_scene::Geometry g;
  g.valid = true;
  g.markers = { { lamp_scene::Object::kEye, {}, 0 }, { lamp_scene::Object::kLamp, lamp, 0 } };
  for (const auto& p : data.points) {
    g.markers.push_back({ lamp_scene::Object::kNone, p.position, 0 });
  }
  lamp_scene::Fit(c.spatial, v, g, 18);
  c.fitted = true;
}
std::vector<LUMICE_LampSelectionPlane> LampDensityBoxPlanes(const LampDensityCamera& c, lamp_scene::Viewport v,
                                                            lamp_scene::Vec2 a, lamp_scene::Vec2 b) {
  if ((c.view != LampDensityView::kSide && c.view != LampDensityView::kTop) || !lamp_scene::Valid(c.spatial, v) ||
      !std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(b.x) || !std::isfinite(b.y) ||
      std::abs(a.x - b.x) < 2 || std::abs(a.y - b.y) < 2) {
    return {};
  }
  a.x = std::clamp(a.x, 0.0, v.width);
  a.y = std::clamp(a.y, 0.0, v.height);
  b.x = std::clamp(b.x, 0.0, v.width);
  b.y = std::clamp(b.y, 0.0, v.height);
  if (std::abs(a.x - b.x) < 2 || std::abs(a.y - b.y) < 2) {
    return {};
  }
  const auto low = lamp_scene::Unproject(c.spatial, v, { std::min(a.x, b.x), std::max(a.y, b.y) });
  const auto high = lamp_scene::Unproject(c.spatial, v, { std::max(a.x, b.x), std::min(a.y, b.y) });
  const auto f = lamp_scene::CameraFrame(c.spatial);
  std::vector<LUMICE_LampSelectionPlane> planes;
  for (const auto normal : { f.right, f.up }) {
    planes.push_back({ { normal.x, normal.y, normal.z }, lamp_scene::Dot(normal, high) });
    planes.push_back({ { -normal.x, -normal.y, -normal.z }, -lamp_scene::Dot(normal, low) });
  }
  return planes;
}
}  // namespace lumice::presenter
