#ifndef LUMICE_TEST_PREVIEW_PRESENTATION_HPP
#define LUMICE_TEST_PREVIEW_PRESENTATION_HPP

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <set>
#include <utility>
#include <vector>

namespace lumice::test {

// Spatial RGB means tolerate desktop scaling without confusing a UI redraw with a new picture.
// Retain the full captures as well: this signature is an association instrument, not a visual
// parity ruler. All inputs are top-down RGBA; alpha is deliberately excluded.
using PreviewSignature = std::array<double, 32 * 24 * 3>;

inline PreviewSignature SignPreview(const std::vector<unsigned char>& rgba, int width, int height) {
  PreviewSignature out{};
  if (width < 32 || height < 24 || rgba.size() != static_cast<size_t>(width) * height * 4) {
    return out;
  }
  for (int y = 0; y < 24; ++y) {
    for (int x = 0; x < 32; ++x) {
      const int x0 = x * width / 32, x1 = (x + 1) * width / 32;
      const int y0 = y * height / 24, y1 = (y + 1) * height / 24;
      for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
          for (int c = 0; c < 3; ++c) {
            out[(y * 32 + x) * 3 + c] += rgba[(static_cast<size_t>(py) * width + px) * 4 + c];
          }
        }
      }
      for (int c = 0; c < 3; ++c) {
        out[(y * 32 + x) * 3 + c] /= (x1 - x0) * (y1 - y0);
      }
    }
  }
  return out;
}

inline double PreviewDistance(const PreviewSignature& a, const PreviewSignature& b) {
  double sum = 0;
  for (size_t i = 0; i < a.size(); ++i) {
    sum += (a[i] - b[i]) * (a[i] - b[i]);
  }
  return std::sqrt(sum / a.size());
}

// A uniform clear colour, including a saturated RGB colour, is not simulation evidence.
inline bool PreviewHasSignal(const PreviewSignature& s) {
  bool signal = false;
  for (size_t c = 0; c < 3; ++c) {
    double low = s[c], high = s[c];
    for (size_t i = c; i < s.size(); i += 3) {
      if (!std::isfinite(s[i]))
        return false;
      low = std::min(low, s[i]);
      high = std::max(high, s[i]);
    }
    signal = signal || high - low > 8.0;
  }
  return signal;
}

struct PreviewSubmission {
  uint64_t epoch = 0, serial = 0;
  double draw_ms = 0, swap_ms = 0;
  bool overridden = false;
  PreviewSignature expected{}, drawn{}, submitted{};
};

struct PreviewAssociation {
  const PreviewSubmission* matched = nullptr;
  double distance = 1e9;
  bool pixels_match = false, epoch_ambiguous = false, serial_ambiguous = false;
  std::set<std::pair<uint64_t, uint64_t>> possible_sources;
};

// Match the replay analyzer: both reference and submitted pixels must agree with the
// observation; either witness from any prior submission can make its identity ambiguous.
template <typename Frames>
PreviewAssociation AssociatePreview(const Frames& frames, const PreviewSignature& observed, double capture_begin_ms,
                                    double tolerance) {
  PreviewAssociation out;
  if (!PreviewHasSignal(observed))
    return out;
  for (auto it = frames.rbegin(); it != frames.rend(); ++it) {
    if (it->overridden || it->swap_ms <= 0 || it->draw_ms > it->swap_ms || it->swap_ms > capture_begin_ms)
      continue;
    const double ref = PreviewDistance(it->expected, observed);
    const double submitted = PreviewDistance(it->submitted, observed);
    if (ref <= tolerance || submitted <= tolerance)
      out.possible_sources.emplace(it->epoch, it->serial);
    if (ref <= tolerance && submitted <= tolerance && ref < out.distance && PreviewHasSignal(it->expected) &&
        PreviewHasSignal(it->drawn) && PreviewHasSignal(it->submitted) &&
        PreviewDistance(it->drawn, it->expected) <= tolerance &&
        PreviewDistance(it->submitted, it->expected) <= tolerance) {
      out.distance = ref;
      out.matched = &*it;
    }
  }
  if (out.matched) {
    for (const auto& source : out.possible_sources) {
      out.epoch_ambiguous = out.epoch_ambiguous || source.first != out.matched->epoch;
      out.serial_ambiguous = out.serial_ambiguous || source.second != out.matched->serial;
    }
    out.pixels_match = !out.epoch_ambiguous;
  }
  return out;
}

inline bool IsNewPresentedPreview(uint64_t expected_epoch, uint64_t wanted_epoch, const PreviewSignature& expected,
                                  const PreviewSignature& observed, const PreviewSignature& old_picture,
                                  double tolerance) {
  return expected_epoch == wanted_epoch && PreviewHasSignal(expected) && PreviewHasSignal(observed) &&
         PreviewDistance(expected, old_picture) > 2 * tolerance &&
         PreviewDistance(observed, old_picture) > 2 * tolerance && PreviewDistance(expected, observed) <= tolerance;
}

}  // namespace lumice::test

#endif
