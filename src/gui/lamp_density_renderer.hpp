#pragma once

#include <cstdint>
#include <vector>

namespace lumice::gui {
// Projected NDC point, normalized linear Y, selected flag. No document or GUI state.
struct LampDensityVertex {
  float x, y, weight, selected;
  bool operator==(const LampDensityVertex& b) const {
    return x == b.x && y == b.y && weight == b.weight && selected == b.selected;
  }
};
class LampDensityRenderer {
 public:
  // GL context required; Destroy is explicit, including before context teardown.
  bool Render(int width, int height, const std::vector<LampDensityVertex>& points, float diameter, bool selected_only,
              bool auto_scale);
  void Destroy();
  uintptr_t Texture() const { return color_; }
  // Linear RG32F reference/selected accumulation, also useful for independent readback.
  unsigned AccumulationFramebuffer() const { return accumulation_fbo_; }

 private:
  bool Initialize();
  bool Resize(int width, int height);
  unsigned point_program_ = 0, tone_program_ = 0, vao_ = 0, vbo_ = 0;
  unsigned accumulation_fbo_ = 0, accumulation_ = 0, color_fbo_ = 0, color_ = 0;
  int width_ = 0, height_ = 0;
  float diameter_ = 0;
  bool selected_only_ = false, auto_scale_ = false, valid_ = false;
  std::vector<LampDensityVertex> points_;
};
}  // namespace lumice::gui
