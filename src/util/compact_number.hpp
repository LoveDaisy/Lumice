#pragma once

#include <cmath>
#include <cstdio>
#include <string>

namespace lumice {
// Presentation only: preserve small nonzero values and keep large readings bounded.
inline const char* CompactNumberFormat(double value) {
  const double magnitude = std::abs(value);
  return (magnitude != 0 && magnitude < 0.01) || magnitude >= 1e7 ? "%.3g" : "%.2f";
}
inline std::string FormatCompactNumber(double value) {
  char text[64];
  std::snprintf(text, sizeof(text), CompactNumberFormat(value), value == 0 ? 0.0 : value);
  return text;
}
}  // namespace lumice
