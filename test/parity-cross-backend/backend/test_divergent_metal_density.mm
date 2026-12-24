#include <gtest/gtest.h>

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "core/axis_pose_density.hpp"
#include "core/backend/divergent_params.hpp"
#include "core/math.hpp"
#include "lumice_trace_src_embed.h"
#include "metal_test_helpers.hpp"

namespace lumice {
namespace {

TEST(DivergentMetalDensity, ShaderEvaluatesAllLawsAndFoldSheetsAgainstDoubleHost) {
  if (metal_test::ShouldSkipMetalTests()) {
    GTEST_SKIP() << "Metal unavailable";
  }
  @autoreleasepool {
    struct Input {
      divergent::PoseDensity density;
      float azimuth, latitude, roll;
    };
    std::vector<Input> input;
    std::vector<double> expected;
    for (auto type : { DistributionType::kUniform, DistributionType::kGaussian, DistributionType::kZigzag,
                       DistributionType::kLaplacian, DistributionType::kGaussianLegacy }) {
      for (float spread : { 0.001f, 3.0f, 32.0f, 360.0f }) {
        AxisDistribution axis;
        axis.latitude_dist = { type, 90.0f, spread };
        axis.azimuth_dist = { DistributionType::kGaussian, 25.0f, 65.0f };
        axis.roll_dist = { DistributionType::kLaplacian, -40.0f, 80.0f };
        const auto params = MakeDeviceDivergentParams(LampParam{}, axis, {});
        const AxisPoseDensity host(axis);
        for (int i = 0; i < 17; ++i) {
          const float latitude = math::kPi_2 - std::min(spread, 80.0f) * (0.073f + 0.051f * i) * math::kDegreeToRad;
          const float az = -2.7f + 0.31f * i;
          const float roll = 2.3f - 0.27f * i;
          input.push_back({ params.density, az, latitude, roll });
          expected.push_back(host.EvaluateAngles(az, latitude, roll).value);
        }
      }
    }
    const std::string source = std::string(kLumiceCombinedKernelSrc) + R"(
struct DensityProbeInput {
  lumice::divergent::PoseDensity density;
  float azimuth, latitude, roll;
};
kernel void divergent_density_probe(device const DensityProbeInput* input [[buffer(0)]],
                                    device float* output [[buffer(1)]], uint tid [[thread_position_in_grid]]) {
  DensityProbeInput p = input[tid];
  output[tid] = lumice::divergent::DensityAngles(p.density, p.azimuth, p.latitude, p.roll);
}
)";
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    if (device == nil) {
      NSArray<id<MTLDevice>>* all = MTLCopyAllDevices();
      if (all.count > 0) { device = all[0]; }
    }
    ASSERT_NE(device, nil) << "No Metal device";
    NSString* shader_source = [NSString stringWithUTF8String:source.c_str()];
    ASSERT_NE(shader_source, nil) << "Invalid shader UTF-8";
    MTLCompileOptions* options = [[MTLCompileOptions alloc] init];
    options.languageVersion = MTLLanguageVersion3_0;
    options.fastMathEnabled = NO;
    NSError* error = nil;
    id<MTLLibrary> library = [device newLibraryWithSource:shader_source
                                                options:options error:&error];
    ASSERT_NE(library, nil) << (error ? [[error localizedDescription] UTF8String] : "library missing");
    id<MTLComputePipelineState> pipeline = [device newComputePipelineStateWithFunction:
        [library newFunctionWithName:@"divergent_density_probe"] error:&error];
    ASSERT_NE(pipeline, nil);
    id<MTLBuffer> in = [device newBufferWithBytes:input.data() length:input.size() * sizeof(Input)
                                        options:MTLResourceStorageModeShared];
    id<MTLBuffer> out = [device newBufferWithLength:input.size() * sizeof(float) options:MTLResourceStorageModeShared];
    id<MTLCommandQueue> queue = [device newCommandQueue];
    id<MTLCommandBuffer> command = [queue commandBuffer];
    id<MTLComputeCommandEncoder> encoder = [command computeCommandEncoder];
    [encoder setComputePipelineState:pipeline];
    [encoder setBuffer:in offset:0 atIndex:0];
    [encoder setBuffer:out offset:0 atIndex:1];
    [encoder dispatchThreads:MTLSizeMake(input.size(), 1, 1) threadsPerThreadgroup:MTLSizeMake(32, 1, 1)];
    [encoder endEncoding];
    [command commit];
    [command waitUntilCompleted];
    ASSERT_EQ(command.status, MTLCommandBufferStatusCompleted);
    const auto* actual = static_cast<const float*>([out contents]);
    for (size_t i = 0; i < expected.size(); ++i) {
      EXPECT_NEAR(actual[i], expected[i], 0.0005 * expected[i] + 1e-30) << "sample=" << i;
    }
  }
}

}  // namespace
}  // namespace lumice
