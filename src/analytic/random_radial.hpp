#ifndef LUMICE_ANALYTIC_RANDOM_RADIAL_HPP_
#define LUMICE_ANALYTIC_RANDOM_RADIAL_HPP_

#include <array>
#include <limits>
#include <vector>

#include "analytic/chromatic_types.hpp"
#include "analytic/path_intrinsic.hpp"

namespace lumice::analytic {

inline constexpr int kPollRandomRadial = 10;

struct RandomRadialOptions {
  int lattice_n = 20000;
  int adaptive_lattice_n = 80000;
  int adaptive_min_kept = 4000;
  int bin_count = 256;
  bool include_chromatic_edges = true;
};

enum class RandomRadialFeatureKind { kPointMass, kPoleSingularity, kCriticalRing, kChromaticEdgeRing };

struct RandomRadialWavelengthBin {
  double radiance = 0.0;
  double effective_transmission = std::numeric_limits<double>::quiet_NaN();
};
struct RandomRadialBin : RandomRadialWavelengthBin {
  double delta_lo_rad = 0.0, delta_hi_rad = 0.0, delta_center_rad = 0.0;
  double mean_area = 0.0;
  int sample_count = 0;
  bool has_witness = false;
  std::array<double, 3> witness_u{};
  double witness_area = 0.0, witness_transmission = 0.0;
};
struct RandomRadialFeature {
  RandomRadialFeatureKind kind = RandomRadialFeatureKind::kCriticalRing;
  double delta_rad = 0.0;
  OnsetLocation onset_location = OnsetLocation::kInterior;
  OnsetSource onset_source = OnsetSource::kInteriorMinimum;
  OnsetProfile onset_profile = OnsetProfile::kFiniteJump;
  double gradient_norm = 0.0;
  bool has_measure_limit = false;
  double measure_limit = 0.0;
  int multiplicity = 1;
  bool corridor_open = false, has_witness = false;
  std::array<double, 3> witness_u{};
  double witness_area = 0.0, witness_transmission = 0.0;
  std::vector<std::array<double, 3>> locus_u;  // sampled open points, not connected arcs
  double mass = 0.0;                           // point mass only, Haar mean A*T
  bool has_chromatic_match = false;
  double delta_red_rad = std::numeric_limits<double>::quiet_NaN();
  double delta_blue_rad = std::numeric_limits<double>::quiet_NaN();
  double shift_rad = 0.0, spread_rad = 0.0, contrast = 0.0, lit_fraction = 0.0;
  ChromaticColor color = ChromaticColor::kNone;
  ChromaticFeatureKind source_kind = ChromaticFeatureKind::kEdge;
  // Historical Diagnose criterion only; NEVER used to include/exclude a feature here.
  bool visible_by_default_snapshot = false;
};

struct RandomRadialResult {
  bool rank_zero = false, has_optical_domain = false, has_corridor_open = false;
  double optical_min_rad = std::numeric_limits<double>::quiet_NaN();
  double optical_max_rad = std::numeric_limits<double>::quiet_NaN();
  double corridor_min_rad = std::numeric_limits<double>::quiet_NaN();
  double corridor_max_rad = std::numeric_limits<double>::quiet_NaN();
  double domain_min_rad = std::numeric_limits<double>::quiet_NaN();
  double domain_max_rad = std::numeric_limits<double>::quiet_NaN();
  int lattice_used = 0, optical_samples = 0, kept_samples = 0;
  bool adaptive_refined = false, boundary_complete = false, chromatic_complete = false, stop_requested = false;
  std::vector<RandomRadialBin> bins;
  std::vector<std::vector<RandomRadialWavelengthBin>> wavelength_bins;  // wavelength-major, same grid
  std::vector<RandomRadialFeature> features;
};

// Uniform Haar SO(3) only: u is uniform on S^2 and the remaining twist distributes
// power uniformly around the sky ring. No sun direction or pose law enters this query.
// Boundary/focus determine optical extrema; Newton and corridor coverage remain numerical,
// not a proof of finding every critical point or arbitrarily narrow open corridor.
// Bounds are NaN when unavailable (e.g. a refused boundary). A stop retains coverage counters
// but publishes no partial profile/features. Rank zero bypasses topology; only its mass is
// integrated. Its zero-width bins have NaN radiance (a Dirac mass is not an ordinary density).
// Wavelengths must refer to the same shape and literal path, in red-to-blue order. The C bridge
// validates shape equality; native callers are responsible for it. Null entries are rejected.
RandomRadialResult RandomRadial(const PathIntrinsic& main_path,
                                const std::vector<const PathIntrinsic*>& wavelengths = {},
                                const RandomRadialOptions& options = {}, const DiscoveryStop* stop = nullptr);

}  // namespace lumice::analytic

#endif  // LUMICE_ANALYTIC_RANDOM_RADIAL_HPP_
