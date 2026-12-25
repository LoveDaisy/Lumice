#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <limits>
#include <random>
#include <vector>

#include "config/sim_data.hpp"
#include "core/anchor_buffer.hpp"
#include "core/color_util.hpp"
#include "server/render.hpp"
#include "support/lumice_test_api.h"
#include "support/portable_random.hpp"
#include "support/thread_budget.hpp"

namespace {

TEST(McVerification, DisplayMatchesPostSnapshotBytes) {
  // A 2:1 rectangular canvas has no unimaged polar caps.
  constexpr int kWidth = 262;
  constexpr int kHeight = 131;
  constexpr int kPixels = kWidth * kHeight;
  std::mt19937 rng(725);
  std::vector<float> xyz(kPixels * 3);
  for (auto& value : xyz) {
    value = lumice::test::PortableUniformFloat(rng, -0.1f, 2.0f);
  }
  // Black, saturated primaries, near-neutral and low-light transfer-curve inputs.
  const float edges[]{ 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0.95047f, 1, 1.08883f, 0.002975f, 0.0031308f, 0.003409f };
  std::copy(std::begin(edges), std::end(edges), xyz.begin());
  const auto verify_gain = [&](float gain) {
    lumice::RenderConfig config{};
    config.resolution_[0] = kWidth;
    config.resolution_[1] = kHeight;
    config.lens_ = { lumice::LensParam::kRectangular, 180.0f };
    config.visible_ = lumice::RenderConfig::kFull;
    config.ev_mode_ = lumice::RenderConfig::kAbsolute;
    config.intensity_factor_ = gain;
    lumice::RenderConsumer renderer(config, lumice::test::kTestThreadBudget);
    lumice::SimData data{};
    data.emitted_energy_ = lumice::kNormScale * static_cast<float>(kPixels);
    data.xyz_landed_weight_ = { 1.0f };
    data.xyz_pixel_data_ = { xyz };
    renderer.ConsumeDeviceFused(data);
    renderer.PrepareSnapshot();
    ASSERT_EQ(renderer.ExposureScale(), gain);
    renderer.PostSnapshot();
    std::vector<unsigned char> offline(xyz.size());
    ASSERT_EQ(LUMICE_TEST_DisplayXyzToSrgb(xyz.data(), offline.data(), kPixels, gain), LUMICE_OK);
    const auto actual = renderer.SnapshotImageStorage();
    ASSERT_NE(actual, nullptr);
    EXPECT_EQ(std::memcmp(offline.data(), actual.get(), offline.size()), 0) << "gain=" << gain;
  };
  for (float gain : { 0.0f, 0.03125f, 1.0f, 4.0f }) {
    verify_gain(gain);
  }
}

TEST(McVerification, AnchorMatchesCoreAndKnownRadiance) {
  int width = 0, height = 0;
  ASSERT_EQ(LUMICE_TEST_GetAnchorLayout(&width, &height), LUMICE_OK);
  ASSERT_EQ(width, lumice::kAnchorWidth);
  ASSERT_EQ(height, lumice::kAnchorHeight);
  std::vector<double> plane(static_cast<size_t>(width) * height, 2.0);
  float result = -1;
  ASSERT_EQ(LUMICE_TEST_AnchorL99Sky(plane.data(), width, height, &result), LUMICE_OK);
  EXPECT_EQ(result, 2.0f / lumice::kAnchorPixelSolidAngle);
  for (size_t i = 0; i < plane.size(); ++i) {
    plane[i] = static_cast<double>((i * 37) % 1021) / 1024;
  }
  ASSERT_EQ(LUMICE_TEST_AnchorL99Sky(plane.data(), width, height, &result), LUMICE_OK);
  EXPECT_EQ(result, lumice::AnchorL99Sky(plane.data()));
}

TEST(McVerification, InvalidArgumentsPreserveOutput) {
  unsigned char rgb[]{ 11, 12, 13 };
  const float xyz[]{ 1, 1, 1 };
  EXPECT_EQ(LUMICE_TEST_DisplayXyzToSrgb(nullptr, rgb, 1, 1), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_TEST_DisplayXyzToSrgb(xyz, rgb, -1, 1), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(LUMICE_TEST_DisplayXyzToSrgb(xyz, rgb, 1, std::numeric_limits<float>::infinity()),
            LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(rgb[0], 11);
  double plane = 0;
  float result = 19;
  EXPECT_EQ(LUMICE_TEST_AnchorL99Sky(nullptr, 1, 1, &result), LUMICE_ERR_NULL_ARG);
  EXPECT_EQ(LUMICE_TEST_AnchorL99Sky(&plane, 1, 1, &result), LUMICE_ERR_INVALID_VALUE);
  EXPECT_EQ(result, 19);
  EXPECT_EQ(LUMICE_TEST_GetAnchorLayout(nullptr, nullptr), LUMICE_ERR_NULL_ARG);
  float ranges[8]{};
  EXPECT_EQ(LUMICE_TEST_Prism35Ranges(1, 0.35f, 17, 1, xyz, xyz, xyz, ranges), LUMICE_ERR_INVALID_VALUE);
}

}  // namespace
