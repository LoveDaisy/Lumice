#pragma once

#include <cstdio>
#include <string>

namespace lumice {

// Circle anchors and the picker must distinguish radii a hundredth of a degree apart.
// Keep existing integer and tenth-degree labels compact; do not round the stored angle.
inline std::string FormatCircleAngle(float degrees) {
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.3f", degrees);
  std::string text(buf);
  while (!text.empty() && text.back() == '0')
    text.pop_back();
  if (!text.empty() && text.back() == '.')
    text.pop_back();
  return text + "\xc2\xb0";
}

}  // namespace lumice
