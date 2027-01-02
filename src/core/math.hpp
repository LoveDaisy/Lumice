#ifndef SRC_CORE_MYMATH_H_
#define SRC_CORE_MYMATH_H_

#include <limits>
#include <memory>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#include "core/def.hpp"

namespace lumice {

namespace math {

constexpr float kPi = 3.14159265359f;
constexpr float kPi_2 = kPi / 2.0f;  // NOLINT(readability-identifier-naming) math notation π/2
constexpr float kPi_3 = kPi / 3.0f;  // NOLINT(readability-identifier-naming) math notation π/3
constexpr float kPi_4 = kPi / 4.0f;  // NOLINT(readability-identifier-naming) math notation π/4
constexpr float kPi_6 = kPi / 6.0f;  // NOLINT(readability-identifier-naming) math notation π/6
constexpr float kSqrt3 = 1.73205080757f;
constexpr float kSqrt3_2 = kSqrt3 / 2.0f;  // NOLINT(readability-identifier-naming) math notation √3/2
constexpr float kSqrt3_4 = kSqrt3 / 4.0f;  // NOLINT(readability-identifier-naming) math notation √3/4
constexpr float kFloatEps = 1e-5;
constexpr float kDegreeToRad = kPi / 180.0f;
constexpr float kRadToDegree = 180.0f / kPi;

// Double-precision constants, the single authority for the double `kPi` / angle-conversion /
// special-value family that used to be redefined file-locally across core/raypath/analytic.
// The trailing `D` marks a double variant of a float twin above (the convention of
// SolvePlanesD / IsInPolyhedron3D); constants with no float twin carry no D.
constexpr double kPiD = 3.14159265358979323846;
constexpr double kHalfPi = kPiD / 2.0;
constexpr double kTwoPi = 2.0 * kPiD;
constexpr double kDegreeToRadD = kPiD / 180.0;
constexpr double kRadToDegreeD = 180.0 / kPiD;
constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

// Clamps to [-1, 1] — the domain precondition of std::acos, applied before every acos on a
// computed dot product (rounding can push a legitimate result just outside the domain).
constexpr double Clamp1(double x) {
  return x < -1.0 ? -1.0 : (x > 1.0 ? 1.0 : x);
}

}  // namespace math


enum class AngleUnit {
  kDegree,
  kRad,
};


template <typename T>
class Vec3 {
 public:
  explicit Vec3(const T* data);
  Vec3(T x, T y, T z);

  T x() const;
  T y() const;
  T z() const;
  void x(T x);
  void y(T y);
  void z(T z);

  const T* val() const;
  void val(T x, T y, T z);
  void val(const T* data);

  Vec3<T> Normalized();
  void Normalize();

  Vec3<T>& operator+=(const Vec3<T>& v);
  Vec3<T>& operator+=(T a);
  Vec3<T>& operator-=(const Vec3<T>& v);
  Vec3<T>& operator-=(T a);
  Vec3<T>& operator/=(T a);
  Vec3<T>& operator*=(T a);


  static Vec3<T> Normalized(const Vec3<T>& v);
  static T Dot(const Vec3<T>& v1, const Vec3<T>& v2);
  static T Norm(const Vec3<T>& v);
  static Vec3<T> Cross(const Vec3<T>& v1, const Vec3<T>& v2);
  static Vec3<T> FromTo(const Vec3<T>& v1, const Vec3<T>& v2);

 private:
  T val_[3];
};

bool operator==(const Vec3<float>& lhs, const Vec3<float>& rhs);

using Vec3f = Vec3<float>;


template <class T>
class Pose3 {
 public:
  explicit Pose3(const T* data, AngleUnit unit = AngleUnit::kDegree);
  Pose3(T lon, T lat, T roll, AngleUnit unit = AngleUnit::kDegree);

  T lon() const;
  T lat() const;
  T roll() const;
  void lon(T lon);
  void lat(T lat);
  void roll(T roll);

  const T* val() const;
  void val(T lat, T lon, T roll);
  void val(const T* data);

  AngleUnit unit() const;
  void ToDegree();
  void ToRad();

 private:
  Vec3<T> val_;
  AngleUnit unit_;
};

using Pose3f = Pose3<float>;


class TriangleIdx {
 public:
  TriangleIdx(ShortIdType id1, ShortIdType id2, ShortIdType id3);

  const ShortIdType* idx() const;

 private:
  ShortIdType idx_[3];
};


bool FloatEqual(float a, float b, float threshold = math::kFloatEps);
bool FloatEqualZero(float a, float threshold = math::kFloatEps);

float Dot3(const float* vec1, const float* vec2);
void Cross3(const float* vec1, const float* vec2, float* vec);
float Norm3(const float* vec);
float DiffNorm3(const float* vec1, const float* vec2);
void Normalize3(float* vec);
void Normalized3(const float* vec, float* vec_out);
void Vec3FromTo(const float* vec1, const float* vec2, float* vec);
void TriangleNormal(const float* p1, const float* p2, const float* p3, float* normal);

namespace detail {
// Internal — not part of public API.
// Normalize an arbitrary latitude (radians) to [-π/2, π/2] using spherical folding.
// Returns {normalized_latitude, flip} where flip=true means an odd number of pole
// reflections occurred (azimuth should be shifted by π).
std::pair<float, bool> NormalizeLatitude(float latitude_rad);
}  // namespace detail


/**
 * @brief Find the intersection point of two 2D lines. Lines have forms of a*x + b*y + c = 0
 *
 * @param coef1 Coefficients for first line. [a, b, c]
 * @param coef2 Coefficients for second line. [a, b, c]
 * @param res Intersection point. [x, y]
 * @return true Find the intersection.
 * @return false No intersection.
 */
bool SolveLines(const float* coef1, const float* coef2, float* res);

/**
 * @brief Check if a 2D point locates **IN** a polygon. The polygon is defined by intersection of
 *        multiple half planes: a*x + b*y + c <= 0
 *
 * @param n Polygon edge number. The number of half planes.
 * @param coef Coefficients of half planes.
 * @param xy Point to be checked.
 * @param boundary Whether include boundary.
 * @return true
 * @return false
 */
bool IsInPolygon2(int n, const float* coef, const float xy[2], bool boundary = true);

}  // namespace lumice

#endif  // SRC_CORE_MYMATH_H_
