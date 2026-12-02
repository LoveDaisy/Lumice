#ifndef LUMICE_ANALYTIC_EULER_POSE_HPP_
#define LUMICE_ANALYTIC_EULER_POSE_HPP_

#include <algorithm>
#include <cmath>

#include "analytic/so3.hpp"
#include "core/math.hpp"

namespace lumice::analytic {

// Production body-to-world Euler convention: Rz(azimuth - pi) Ry(-zenith) Rz(roll).
// The templated expression is shared by scalar and automatic-differentiation callers.
template <class S>
void EulerPose(const S& azimuth, const S& zenith, const S& roll, S pose[9]) {
  S rz_az[9];
  {
    const S w[3] = { S(0.0), S(0.0), azimuth - math::kPiD };
    so3::Exp(w, rz_az);
  }
  S ry_t[9];
  {
    const S w[3] = { S(0.0), -zenith, S(0.0) };
    so3::Exp(w, ry_t);
  }
  S rz_r[9];
  {
    const S w[3] = { S(0.0), S(0.0), roll };
    so3::Exp(w, rz_r);
  }
  S tmp[9];
  so3::MatMul(rz_az, ry_t, tmp);
  so3::MatMul(tmp, rz_r, pose);
}

// The degree-taking entry of the same chart (survey-side poses arrive in degrees, PoseDensity's
// unit): a thin unit conversion onto EulerPose, the kernel expression untouched.
inline void EulerPoseDeg(double azimuth_deg, double zenith_deg, double roll_deg, double pose[9]) {
  EulerPose(azimuth_deg * math::kDegreeToRadD, zenith_deg * math::kDegreeToRadD, roll_deg * math::kDegreeToRadD, pose);
}

// The sky position of the image direction -outgoing: altitude above the world equator,
// azimuth atan2(y, x) — the corpus anchors' target fields are exactly these two.
inline void ImageAltAzDeg(const double outgoing[3], double* alt_deg, double* az_deg) {
  const double z = std::max(-1.0, std::min(1.0, -outgoing[2]));
  *alt_deg = std::asin(z) / math::kDegreeToRadD;
  *az_deg = std::atan2(-outgoing[1], -outgoing[0]) / math::kDegreeToRadD;
}

}  // namespace lumice::analytic

#endif  // LUMICE_ANALYTIC_EULER_POSE_HPP_
