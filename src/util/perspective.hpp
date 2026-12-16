#ifndef LUMICE_UTIL_PERSPECTIVE_HPP_
#define LUMICE_UTIL_PERSPECTIVE_HPP_

#include <cmath>

namespace lumice::perspective {
// Vertical field of view shared by the object viewers, independent of scene units.
constexpr double kFovDeg = 30;
template <typename T>
T HalfTangent() {
  constexpr T kDeg = static_cast<T>(3.14159265358979323846) / static_cast<T>(180);
  return std::tan(static_cast<T>(kFovDeg) * kDeg * static_cast<T>(0.5));
}
template <typename T>
T Distance(T half_height) {
  return half_height / HalfTangent<T>();
}
// Column-major OpenGL projection. Callers own scene-specific clip distances.
template <typename T>
void Matrix(T aspect, T near_plane, T far_plane, T out[16]) {
  for (int i = 0; i < 16; ++i)
    out[i] = 0;
  const T f = 1 / HalfTangent<T>();
  out[0] = f / aspect;
  out[5] = f;
  out[10] = -(far_plane + near_plane) / (far_plane - near_plane);
  out[11] = -1;
  out[14] = -2 * far_plane * near_plane / (far_plane - near_plane);
}
}  // namespace lumice::perspective
#endif
