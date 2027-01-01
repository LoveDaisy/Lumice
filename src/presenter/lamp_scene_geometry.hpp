#ifndef LUMICE_PRESENTER_LAMP_SCENE_GEOMETRY_HPP_
#define LUMICE_PRESENTER_LAMP_SCENE_GEOMETRY_HPP_

#include <optional>
#include <vector>

namespace lumice::lamp_scene {

// World lengths are metres, angles are degrees. This is a value snapshot,
// not a document/configuration owner. The caller alone converts document coordinates.
// Missing layer bounds and range=0 are unbounded. Negative heights and inverted
// layer bounds are retained: the latter describe an empty intersection, not a
// request to silently reorder the document. Link the lumice_lamp_scene target.
struct Scene {
  double eye_height = 1.6;
  double lamp_x = 20;
  double lamp_height = 6;
  double lamp_radius = 0.15;
  std::optional<double> layer_lower = 0;
  std::optional<double> layer_upper = 30;
  double range = 0;  // Zero means unlimited, never the display clipping distance.
  bool beam_enabled = false;
  double tilt = 0;
  double azimuth = 0;
  double half_angle = 90;
};
struct Vec2 {
  double x = 0, y = 0;
};
struct Vec3 {
  double x = 0, y = 0, z = 0;
};
Vec3 operator+(Vec3 a, Vec3 b);
Vec3 operator-(Vec3 a, Vec3 b);
Vec3 operator*(Vec3 a, double b);
double Dot(Vec3 a, Vec3 b);
Vec3 Cross(Vec3 a, Vec3 b);
double Length(Vec3 a);
Vec3 Unit(Vec3 a);
Vec3 Lamp(const Scene& scene);
Vec3 Eye(const Scene& scene);
// Tilt=0 is down, tilt=180 is up; local azimuth=0 points towards the
// observer's horizontal projection (-x), +90 points +y, also for X=0.
Vec3 BeamDirection(const Scene& scene);
// Returns {tilt, azimuth} in degrees. Pole azimuth is underdetermined: preserve
// the supplied value there. A caller must supply a nonzero finite direction.
Vec2 BeamAngles(Vec3 direction, double pole_azimuth);
bool Valid(const Scene& scene);

// Semantic IDs survive camera changes and geometry rebuilding. Part indices only
// distinguish strokes belonging to the same object; never use vector indices as IDs.
enum class Object {
  kNone,
  kGround,
  kLamp,
  kLampX,
  kLampHeight,
  kEye,
  kBeamAxis,
  kBeamWidth,
  kLayerLower,
  kLayerUpper,
  kRange,
  kLampRadius  // field-only identity; the sphere is not a radius drag handle
};
struct Stroke {
  Object object = Object::kNone;
  int part = 0;
  std::vector<Vec3> points;
  bool inside_layer = true;
  bool inside_range = true;
};
struct Marker {
  Object object;
  Vec3 position;
  double radius;
};
struct Anchor {
  Object object;
  Vec3 position;
  const char* label;
  const char* unit;
};
struct Geometry {
  bool valid = false;
  double display_extent = 1;
  std::vector<Stroke> strokes;
  std::vector<Marker> markers;
  std::vector<Anchor> anchors;
};
// Unlimited regions are clipped for presentation only; finite inputs remain untouched.
Geometry BuildGeometry(const Scene& scene);
// Shared local illustration length used by geometry and manipulator endpoints.
// This is not a physical illumination cutoff.
double DisplayExtent(const Scene& scene);
double BeamDisplayLength(const Scene& scene);
// Horizontal anchors must not move when the corresponding height is edited.
Vec3 LayerAnchor(const Scene& scene, bool upper);

}  // namespace lumice::lamp_scene
#endif
