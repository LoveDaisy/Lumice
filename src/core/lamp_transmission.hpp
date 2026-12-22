#ifndef LUMICE_LAMP_TRANSMISSION_HPP_
#define LUMICE_LAMP_TRANSMISSION_HPP_

#include <array>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

#include "core/random.hpp"

namespace lm_proj {
struct ProjParams;
}
namespace lumice {
class Crystal;
struct SceneConfig;
struct DeviceFilterDesc;
struct WlEntry;

// Select complete directed exits among the eligible LampExitBit families.
// The default tests only the eight straight pairs.
uint32_t TransmissionMask(const Crystal& crystal, const DeviceFilterDesc& filter, uint32_t eligible = 255u);

struct TransmissionPlan {
  uint32_t mask = 0;
  float height = 0;
  size_t roots = 0;
  size_t attempts = 0;
  size_t equator_attempts = 0;
  size_t TotalAttempts() const { return attempts + equator_attempts; }
};

TransmissionPlan PlanTransmission(const SceneConfig& scene, const Crystal& crystal, const DeviceFilterDesc& filter,
                                  const std::vector<WlEntry>& pool, size_t roots);

struct TransmissionSample {
  float x, y, z, weight;
  size_t wavelength;
};

// Independent stream per worker Run, advanced even on a fully clipped batch.
std::vector<TransmissionSample> SampleTransmission(const SceneConfig& scene, const TransmissionPlan& plan,
                                                   const std::vector<WlEntry>& pool, uint32_t seed,
                                                   std::optional<RandomNumberGenerator>& stream);

struct TransmissionStats {
  size_t count = 0;
  double weight = 0;
  double landed = 0;
};

// GPU companion to the persistent device planes. Sparse doubles avoid
// contended fp32 atomics at a point light. Each plane drains independently.
class TransmissionWindow {
 public:
  TransmissionStats Accumulate(const SceneConfig& scene, const TransmissionPlan& plan, const std::vector<WlEntry>& pool,
                               uint32_t seed, const lm_proj::ProjParams& view, bool far_shadow);
  void DrainImage(float* xyz, float& landed);
  void DrainFar(float* xyz);
  void DrainAnchor(std::vector<float>& anchor);

 private:
  using Plane = std::unordered_map<int, std::array<double, 3>>;
  static void Drain(Plane& plane, float* xyz);
  Plane image_, far_image_;
  std::unordered_map<int, double> anchor_;
  double landed_ = 0;
  std::optional<RandomNumberGenerator> stream_;
};
}  // namespace lumice
#endif
