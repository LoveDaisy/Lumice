#include "core/math.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <memory>


namespace lumice {

bool FloatEqual(float a, float b, float threshold) {
  return std::abs(a - b) < threshold;
}


bool FloatEqualZero(float a, float threshold) {
  return a > -threshold && a < threshold;
}


float Dot3(const float* vec1, const float* vec2) {
  return vec1[0] * vec2[0] + vec1[1] * vec2[1] + vec1[2] * vec2[2];
}


void Cross3(const float* vec1, const float* vec2, float* vec) {
  vec[0] = -vec2[1] * vec1[2] + vec1[1] * vec2[2];
  vec[1] = vec2[0] * vec1[2] - vec1[0] * vec2[2];
  vec[2] = -vec2[0] * vec1[1] + vec1[0] * vec2[1];
}


float Norm3(const float* vec) {
  return std::sqrt(Dot3(vec, vec));
}


float DiffNorm3(const float* vec1, const float* vec2) {
  float v[3];
  Vec3FromTo(vec1, vec2, v);
  return Norm3(v);
}


void Normalize3(float* vec) {
  float len = Norm3(vec);
  vec[0] /= len;
  vec[1] /= len;
  vec[2] /= len;
}


void Normalized3(const float* vec, float* vec_n) {
  float len = Norm3(vec);
  vec_n[0] = vec[0] / len;
  vec_n[1] = vec[1] / len;
  vec_n[2] = vec[2] / len;
}


void Vec3FromTo(const float* vec1, const float* vec2, float* vec) {
  vec[0] = vec2[0] - vec1[0];
  vec[1] = vec2[1] - vec1[1];
  vec[2] = vec2[2] - vec1[2];
}


void TriangleNormal(const float* p1, const float* p2, const float* p3, float* normal) {
  float v1[3]{};
  float v2[3]{};
  Vec3FromTo(p1, p2, v1);
  Vec3FromTo(p1, p3, v2);
  Cross3(v1, v2, normal);
  Normalize3(normal);
}


template <typename T>
Vec3<T>::Vec3(T x, T y, T z) : val_{ x, y, z } {}


template <typename T>
Vec3<T>::Vec3(const T* data) : val_{ data[0], data[1], data[2] } {}


template <typename T>
const T* Vec3<T>::val() const {
  return val_;
}


template <typename T>
void Vec3<T>::val(T x, T y, T z) {
  val_[0] = x;
  val_[1] = y;
  val_[2] = z;
}


template <typename T>
void Vec3<T>::val(const T* data) {
  val_[0] = data[0];
  val_[1] = data[1];
  val_[2] = data[2];
}


template <typename T>
T Vec3<T>::x() const {
  return val_[0];
}


template <typename T>
T Vec3<T>::y() const {
  return val_[1];
}


template <typename T>
T Vec3<T>::z() const {
  return val_[2];
}


template <typename T>
void Vec3<T>::x(T x) {
  val_[0] = x;
}


template <typename T>
void Vec3<T>::y(T y) {
  val_[1] = y;
}


template <typename T>
void Vec3<T>::z(T z) {
  val_[2] = z;
}


template <typename T>
Vec3<T> Vec3<T>::Normalized() {
  return Vec3<T>::Normalized(*this);
}


template <typename T>
void Vec3<T>::Normalize() {
  Normalize3(val_);
}


bool operator==(const Vec3f& lhs, const Vec3f& rhs) {
  for (int i = 0; i < 3; i++) {
    if (!FloatEqual(lhs.val()[i], rhs.val()[i])) {
      return false;
    }
  }
  return true;
}


template <typename T>
Vec3<T> Vec3<T>::Normalized(const Vec3<T>& v) {
  T data[3];
  Normalized3(v.val_, data);
  return Vec3<T>(data);
}


template <typename T>
Vec3<T>& Vec3<T>::operator+=(const Vec3<T>& v) {
  for (int i = 0; i < 3; i++) {
    val_[i] += v.val_[i];
  }
  return *this;
}


template <typename T>
Vec3<T>& Vec3<T>::operator+=(T a) {
  for (auto& i : val_) {
    i += a;
  }
  return *this;
}


template <typename T>
Vec3<T>& Vec3<T>::operator-=(const Vec3<T>& v) {
  for (int i = 0; i < 3; i++) {
    val_[i] -= v.val_[i];
  }
  return *this;
}


template <typename T>
Vec3<T>& Vec3<T>::operator-=(T a) {
  for (auto& i : val_) {
    i -= a;
  }
  return *this;
}


template <typename T>
Vec3<T>& Vec3<T>::operator/=(T a) {
  for (auto& i : val_) {
    i /= a;
  }
  return *this;
}


template <typename T>
Vec3<T>& Vec3<T>::operator*=(T a) {
  for (auto& i : val_) {
    i *= a;
  }
  return *this;
}


template <typename T>
T Vec3<T>::Dot(const Vec3<T>& v1, const Vec3<T>& v2) {
  return Dot3(v1.val_, v2.val_);
}


template <typename T>
T Vec3<T>::Norm(const Vec3<T>& v) {
  return Norm3(v.val_);
}


template <typename T>
Vec3<T> Vec3<T>::Cross(const Vec3<T>& v1, const Vec3<T>& v2) {
  T data[3];
  Cross3(v1.val_, v2.val_, data);
  return Vec3<T>(data);
}


template <typename T>
Vec3<T> Vec3<T>::FromTo(const Vec3<T>& v1, const Vec3<T>& v2) {
  T data[3];
  Vec3FromTo(v1.val_, v2.val_, data);
  return Vec3<T>(data);
}

template class Vec3<float>;


template <class T>
Pose3<T>::Pose3(const T* data, AngleUnit unit) : val_(data), unit_(unit) {}

template <class T>
Pose3<T>::Pose3(T lon, T lat, T roll, AngleUnit unit) : val_(lon, lat, roll), unit_(unit) {}

template <class T>
T Pose3<T>::lon() const {
  return val_.x();
}

template <class T>
T Pose3<T>::lat() const {
  return val_.y();
}

template <class T>
T Pose3<T>::roll() const {
  return val_.z();
}

template <class T>
void Pose3<T>::lon(T lon) {
  val_.x(lon);
}

template <class T>
void Pose3<T>::lat(T lat) {
  val_.y(lat);
}

template <class T>
void Pose3<T>::roll(T roll) {
  val_.z(roll);
}

template <class T>
const T* Pose3<T>::val() const {
  return val_.val();
}

template <class T>
void Pose3<T>::val(const T* data) {
  val_.val(data);
}

template <class T>
void Pose3<T>::val(T lat, T lon, T roll) {
  val_.val(lat, lon, roll);
}

template <class T>
AngleUnit Pose3<T>::unit() const {
  return unit_;
}

template <class T>
void Pose3<T>::ToDegree() {
  if (unit_ == AngleUnit::kRad) {
    val_ *= math::kRadToDegree;
  }
}

template <class T>
void Pose3<T>::ToRad() {
  if (unit_ == AngleUnit::kDegree) {
    val_ *= math::kDegreeToRad;
  }
}

template class Pose3<float>;


TriangleIdx::TriangleIdx(ShortIdType id1, ShortIdType id2, ShortIdType id3) : idx_{ id1, id2, id3 } {}


const ShortIdType* TriangleIdx::idx() const {
  return idx_;
}


std::pair<float, bool> detail::NormalizeLatitude(float latitude_rad) {
  float theta = math::kPi_2 - latitude_rad;    // latitude → colatitude
  theta = std::fmod(theta, 2.0f * math::kPi);  // periodic normalization
  if (theta < 0) {
    theta += 2.0f * math::kPi;  // ensure [0, 2π)
  }
  bool flip = theta > math::kPi;
  if (flip) {
    theta = 2.0f * math::kPi - theta;  // reflect to [0, π]
  }
  return { math::kPi_2 - theta, flip };  // colatitude → latitude
}


// Singularity threshold for Cramer's-rule det computed on UNIT-NORMALIZED line /
// plane normals. After in-function normalization, det = sin(angle-between-normals)
// (2D) or det = scalar triple product of three unit normals = sin(trihedral angle)
// (3D), both bounded in [-1, 1]. The threshold therefore measures angular
// degeneracy and is scale-invariant w.r.t. the caller's normal magnitudes (see
// doc/geometry/numerical-robustness.md §2).
// Calibrated against the double-precision sweep: legitimate triples in wedge
// 60-89.9° geometry have min|det_norm| ≈ 2.6e-6, spurious near-degenerate
// triples tail off below 1.6e-7 — 1e-6 sits inside that gap with margin to
// both sides. Float follows the same calibration (tail is wider in float but
// the legitimate floor is the same, since the geometry is the same).
constexpr float kSingularDetNormF = 1e-6f;

bool SolveLines(const float* coef1, const float* coef2, float* res) {
  // Normalize each line normal (a, b) so the det becomes scale-invariant.
  float mag1 = std::sqrt(coef1[0] * coef1[0] + coef1[1] * coef1[1]);
  float mag2 = std::sqrt(coef2[0] * coef2[0] + coef2[1] * coef2[1]);
  if (mag1 < math::kFloatEps || mag2 < math::kFloatEps) {
    res[0] = std::numeric_limits<float>::quiet_NaN();
    res[1] = std::numeric_limits<float>::quiet_NaN();
    return false;
  }
  float c1[3]{ coef1[0] / mag1, coef1[1] / mag1, coef1[2] / mag1 };
  float c2[3]{ coef2[0] / mag2, coef2[1] / mag2, coef2[2] / mag2 };

  float det = c1[0] * c2[1] - c2[0] * c1[1];
  if (FloatEqualZero(det, kSingularDetNormF)) {
    res[0] = std::numeric_limits<float>::quiet_NaN();
    res[1] = std::numeric_limits<float>::quiet_NaN();
    return false;
  }
  float x = (c1[1] * c2[2] - c2[1] * c1[2]) / det;
  float y = (c1[2] * c2[0] - c2[2] * c1[0]) / det;
  res[0] = x;
  res[1] = y;
  return true;
}


bool IsInPolygon2(int n, const float* coef, const float xy[2], bool boundary) {
  auto th = boundary ? math::kFloatEps : -math::kFloatEps;
  bool in = true;
  float tmp[3]{ xy[0], xy[1], 1.0f };
  for (int j = 0; j < n; j++) {
    if (Dot3(coef + j * 3, tmp) > th) {
      in = false;
      break;
    }
  }
  return in;
}


}  // namespace lumice
