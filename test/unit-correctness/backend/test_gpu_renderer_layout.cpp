#include <gtest/gtest.h>

#include <array>
#include <vector>

#include "core/backend/gpu_renderer_layout.hpp"

namespace lumice {
namespace {

TEST(GpuRendererLayout, MixedPlanesAndExclusiveRegions) {
  GpuRendererLayout layout;
  const std::vector<std::pair<int, int>> dims{ { 2, 3 }, { 5, 7 }, { 3, 4 }, { 7, 2 } };
  layout.Build(dims, { true, false, true, false });
  EXPECT_EQ(layout.pixels, 67u);
  EXPECT_EQ(layout.far_pixels, 18u);
  EXPECT_EQ(layout.XyzSize(), 255u);
  const std::array<size_t, 4> xyz{ 0, 18, 123, 159 };
  const std::array<size_t, 4> far_offsets{ 201, UINT32_MAX, 219, UINT32_MAX };
  const auto* storage = layout.slices.data();
  layout.Build(dims, { true, false, true, false });
  EXPECT_EQ(layout.slices.data(), storage);
  ColorClassTable table;
  table.classes_.resize(2);
  table.program_.enabled = true;
  layout.PrepareLanes(table, 2);
  const std::array<size_t, 4> lanes{ 0, 34, 213, 277 };
  const std::array<size_t, 4> sizes{ 34, 179, 64, 74 };
  for (size_t i = 0; i < dims.size(); ++i) {
    EXPECT_EQ(layout.slices[i].xyz_off, xyz[i]);
    EXPECT_EQ(layout.slices[i].far_off, far_offsets[i]);
    EXPECT_EQ(layout.slices[i].lane_off, lanes[i]);
    EXPECT_EQ(layout.slices[i].lane_size, sizes[i]);
  }
  EXPECT_EQ(layout.lane_size, 351u);
  table.program_.enabled = false;
  layout.PrepareLanes(table, 2);
  EXPECT_EQ(layout.lane_size, 134u);
  EXPECT_EQ(layout.slices[2].lane_off, 82u);
  layout.PrepareLanes(table, 0);
  EXPECT_EQ(layout.lane_size, 0u);
  EXPECT_EQ(layout.slices[3].lane_size, 0u);
}

TEST(GpuRendererLayout, RebuildReordersShrinksAndClearsFarAndLaneState) {
  GpuRendererLayout layout;
  std::vector<std::pair<int, int>> dims{ { 2, 3 }, { 5, 7 } };
  layout.Build(dims, { true, true });
  ColorClassTable table;
  layout.PrepareLanes(table, 3);
  dims = { { 7, 5 }, { 3, 2 } };
  layout.Build(dims, { false, true });
  layout.PrepareLanes(table, 1);
  EXPECT_EQ(layout.slices[1].xyz_off, 105u);
  EXPECT_EQ(layout.slices[0].far_off, UINT32_MAX);
  EXPECT_EQ(layout.slices[1].far_off, 123u);
  EXPECT_EQ(layout.XyzSize(), 141u);
  EXPECT_EQ(layout.lane_size, 41u);
  dims.resize(1);
  layout.Build(dims, { false });
  EXPECT_EQ(layout.slices.size(), 1u);
  EXPECT_EQ(layout.XyzSize(), 105u);
  EXPECT_EQ(layout.lane_size, 0u);
  EXPECT_EQ(layout.slices[0].far_off, UINT32_MAX);
}

TEST(GpuRendererLayout, CameraUsesExistingRotationOrderAtNonzeroPose) {
  RenderConfig render;
  render.resolution_[0] = 137;
  render.resolution_[1] = 93;
  render.view_.ro_ = 17.0f;
  render.view_.el_ = 31.0f;
  render.view_.az_ = -53.0f;
  Rotation rotation;
  float z_axis[3]{ 0, 0, 1 };
  float y_axis[3]{ 0, 1, 0 };
  rotation.Chain({ z_axis, -73.0f * math::kDegreeToRad })
      .Chain({ y_axis, 59.0f * math::kDegreeToRad })
      .Chain({ z_axis, -53.0f * math::kDegreeToRad });
  const auto expected = BuildProjParams(render, rotation, 93.0f);
  const auto actual = BuildGpuRendererProjection(render);
  for (size_t i = 0; i < 9; ++i) {
    EXPECT_FLOAT_EQ(actual.rot[i], expected.rot[i]);
  }
}

}  // namespace
}  // namespace lumice
