#include <gtest/gtest.h>

#include "core/spectral_sampling.hpp"

namespace lumice {
namespace {
// No crystal, refractive index, lamp placement or path-plan dependency.
struct SpectralEntry {
  float spd_weight, cmf_x, cmf_y, cmf_z;
};

TEST(SpectralSampling, WavelengthTicketsRecoverUniformPool) {
  // Deliberately coarse grid. Using ideal rather than rounded masses would
  // fail to recover 1/M for each slot. Include both kinds of zero signal.
  const std::vector<SpectralEntry> pool{ { 1, 3, 4, 0 }, { 0, 1, 1, 1 }, { 2, 0, 0, 5 }, { 1, 0, 0, 0 } };
  constexpr uint32_t kTickets = 101;
  const auto cdf = spectral::WavelengthCdf(pool, kTickets);
  // Norms 5,0,10,0 with 1/16 uniform mass.
  ASSERT_EQ(cdf, (std::vector<uint32_t>{ 0, 33, 35, 99, 101 }));
  double totals[4]{};
  for (uint32_t ticket = 0; ticket < kTickets; ++ticket) {
    const auto draw = spectral::SelectWavelength(cdf.data(), 4, ticket);
    if (draw.index >= 4) {
      ADD_FAILURE() << ticket;
      continue;
    }
    EXPECT_LE(cdf[draw.index], ticket);
    EXPECT_GT(cdf[draw.index + 1], ticket);
    totals[draw.index] += draw.correction;
  }
  for (double total : totals) {
    EXPECT_NEAR(total / kTickets, .25, 1e-7);
  }
  const auto dark = spectral::WavelengthCdf(std::vector<SpectralEntry>(255), 1u << 24);
  EXPECT_EQ(dark.front(), 0u);
  EXPECT_EQ(dark.back(), 1u << 24);
  for (size_t i = 1; i < dark.size(); ++i) {
    EXPECT_GT(dark[i], dark[i - 1]);
  }
}

TEST(SpectralSampling, CpuIlluminantPreservesContinuousBandAndActualIntervalMass) {
  // Nonuniform integer breakpoints, including a one-ticket interval.
  const std::vector<uint32_t> cdf{ 0, 1, 5, 14, 16 };
  double mass = 0, moment = 0;
  for (unsigned k = 0; k < 32; ++k) {
    const float u = (k + .5f) / 32;
    const auto wl = lumice::spectral::SampleContinuousWavelength(cdf, u);
    const unsigned i = k < 2 ? 0 : k < 10 ? 1 : k < 28 ? 2 : 3;
    const unsigned width = cdf[i + 1] - cdf[i];
    EXPECT_NEAR(wl.wavelength, 380 + 100 * (i + (16 * u - cdf[i]) / width), 1e-4);
    EXPECT_FLOAT_EQ(wl.correction, 4.f / width);
    mass += wl.correction;
    moment += wl.correction * wl.wavelength;
  }
  EXPECT_NEAR(mass / 32, 1, 1e-6);
  EXPECT_NEAR(moment / 32, 580, 1e-4);
  EXPECT_FLOAT_EQ(lumice::spectral::SampleContinuousWavelength(cdf, 5.f / 16).wavelength, 580);
  EXPECT_FLOAT_EQ(lumice::spectral::SampleContinuousWavelength({ 0, 16 }, .125f).wavelength, 430);
}

}  // namespace
}  // namespace lumice
