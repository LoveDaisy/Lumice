#include "analytic/random_radial.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "analytic/dp_chromatic.hpp"
#include "analytic/dp_focus.hpp"

namespace lumice::analytic {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

bool Poll(const DiscoveryStop* stop) {
  if (stop && stop->token) {
    stop->token->NotePoll(kPollRandomRadial);
  }
  return stop && stop->Stopped();
}

struct Terrain {
  IntrinsicBoundary boundary;
  std::vector<CriticalOnset> onsets;
  std::vector<InteriorCriticalPoint> interior;
  DegenerateFoldSet fold;
};
Terrain ReadTerrain(const PathIntrinsic& path, int n, const DiscoveryStop* stop) {
  Terrain out;
  // Use the same boundary authority as PathIntrinsic::Boundary, with cancellation and
  // this call's seed budget. Never put a stopped walk in the intrinsic's immutable cache.
  BoundaryWalkOptions walk;
  walk.lattice_n = n;
  walk.stop = stop;
  out.boundary.result = WalkBoundary(path.field(), walk, &out.boundary.record);
  if (Poll(stop)) {
    return out;
  }
  if (path.decomposition().slab) {
    out.fold = BuildDegenerateFoldSet(path.field(), kFocusingCircleSamples);
  }
  InteriorNewtonOptions newton;
  newton.lattice_n = n;
  newton.stop = stop;
  out.onsets = FieldOnsets(path.field(), path.decomposition().slab ? &out.fold : nullptr, out.boundary.result.loop,
                           newton, &out.interior);
  return out;
}

bool Witness(const PathIntrinsic& path, const double u[3], RandomRadialFeature* feature) {
  const auto sample = path.EvaluateU(u);
  if (!sample.v_p || !(sample.a_p > path.corridor().Eps())) {
    return false;
  }
  feature->corridor_open = true;
  const double power = sample.a_p * sample.t_p;
  if (!feature->has_witness || power > feature->witness_area * feature->witness_transmission) {
    feature->has_witness = true;
    std::copy_n(u, 3, feature->witness_u.begin());
    feature->witness_area = sample.a_p;
    feature->witness_transmission = sample.t_p;
  }
  return true;
}

void CircleWitness(const PathIntrinsic& path, const double axis[3], RandomRadialFeature* feature,
                   const DiscoveryStop* stop) {
  double basis[2][3];
  TangentBasis(axis, basis);
  for (int i = 0; i < kFocusingCircleSamples; ++i) {
    if (i % 128 == 0 && Poll(stop)) {
      return;
    }
    const double angle = 2 * kPi * i / kFocusingCircleSamples;
    double u[3];
    for (int j = 0; j < 3; ++j) {
      u[j] = std::cos(angle) * basis[0][j] + std::sin(angle) * basis[1][j];
    }
    if (Witness(path, u, feature)) {
      feature->locus_u.push_back({ u[0], u[1], u[2] });
    }
  }
}

bool SameOnset(const CriticalOnset& x, const CriticalOnset& y) {
  return x.location == y.location && x.source == y.source && x.profile == y.profile;
}

// Pair only a unique vocabulary tuple. Repeated tuples/topology changes are not
// silently paired by proximity (which could associate unrelated critical branches).
const CriticalOnset* Match(const CriticalOnset& x, const Terrain& terrain) {
  const CriticalOnset* found = nullptr;
  for (const auto& y : terrain.onsets) {
    if (SameOnset(x, y)) {
      if (found) {
        return nullptr;
      }
      found = &y;
    }
  }
  return found;
}

void CriticalFeatures(const PathIntrinsic& path, const Terrain& terrain, const DiscoveryStop* stop,
                      std::vector<RandomRadialFeature>* features) {
  for (const auto& onset : terrain.onsets) {
    if (Poll(stop)) {
      return;
    }
    RandomRadialFeature f;
    f.delta_rad = onset.value;
    f.onset_location = onset.location;
    f.onset_source = onset.source;
    f.onset_profile = onset.profile;
    f.gradient_norm = onset.gradient_norm;
    f.has_measure_limit = onset.has_measure_limit;
    f.measure_limit = onset.measure_limit;
    f.multiplicity = onset.multiplicity;
    if (onset.source == OnsetSource::kSlabCircle && terrain.fold.has_axis) {
      CircleWitness(path, terrain.fold.axis, &f, stop);
    } else if (onset.source == OnsetSource::kSlabAxis) {
      for (int i = 0; i < terrain.fold.axis_point_count; ++i) {
        const auto& p = terrain.fold.axis_points[i];
        if (std::abs(path.field().DSlab(p.position) - onset.value) <= kExtremumAtol) {
          Witness(path, p.position, &f);
        }
      }
    } else if (onset.location == OnsetLocation::kInterior) {
      for (const auto& p : terrain.interior) {
        if (std::abs(p.value - onset.value) <= kExtremumAtol) {
          Witness(path, p.position, &f);
        }
      }
    } else {
      const auto& loop = terrain.boundary.result.loop;
      for (const auto& p : loop.critical_points) {
        if (onset.source == OnsetSource::kBoundaryExtremum && !p.corner &&
            std::abs(p.value - onset.value) <= kExtremumAtol) {
          Witness(path, p.position, &f);
        }
      }
      for (const auto& p : loop.corners) {
        if (onset.source == OnsetSource::kCorner && std::abs(p.value - onset.value) <= kExtremumAtol) {
          Witness(path, p.position, &f);
        }
      }
    }
    features->push_back(std::move(f));
  }
  const auto& fold = path.field().fold();
  const double* m = fold.fold_matrix;
  const double det =
      m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
  // Unit orthogonal product: cosine-space tolerance is PathIntrinsic's algebra budget,
  // not an angular/display cutoff. At pi the circle-to-sky Jacobian collapses to a pole.
  if (fold.degenerate && fold.has_axis && det > 0 &&
      std::abs(m[0] + m[4] + m[8] + 1.0) <= 2 * path.decomposition().cosine_tolerance) {
    RandomRadialFeature f;
    f.kind = RandomRadialFeatureKind::kPoleSingularity;
    f.delta_rad = kPi;
    CircleWitness(path, fold.axis, &f, stop);
    features->push_back(std::move(f));
  }
}

struct Event {
  double delta, area, transmission;
  std::array<double, 3> u;
};
struct Scan {
  int used = 0, optical = 0;
  std::vector<Event> kept;
};
Scan Sample(const PathIntrinsic& path, int n, const DiscoveryStop* stop) {
  Scan scan;
  for (int i = 0; i < n; ++i) {
    if (i % 128 == 0 && Poll(stop)) {
      break;
    }
    double u[3];
    FibonacciAntipodePoint(n, i, u);
    const auto s = path.EvaluateU(u);
    ++scan.used;
    if (!s.v_p || !std::isfinite(s.d_value)) {
      continue;
    }
    ++scan.optical;
    if (s.a_p > path.corridor().Eps()) {
      scan.kept.push_back({ path.decomposition().identity ? 0.0 : s.d_value, s.a_p, s.t_p, { u[0], u[1], u[2] } });
    }
  }
  return scan;
}

// Stable exact spherical-zone area, including either pole. cos(lo)-cos(hi)
// suffers cancellation for tiny bins next to 0/pi; this identical trig form does not.
double Zone(double lo, double hi) {
  return 4 * kPi * std::sin((lo + hi) / 2) * std::sin((hi - lo) / 2);
}

void Bin(const Scan& scan, int n, double lo, double hi, std::vector<RandomRadialBin>* bins) {
  const auto count = bins->size();
  const double width = hi - lo;
  std::vector<double> areas(count), powers(count);
  for (size_t i = 0; i < count; ++i) {
    auto& b = (*bins)[i];
    b.delta_lo_rad = lo + width * static_cast<double>(i) / count;
    b.delta_hi_rad = i + 1 == count ? hi : lo + width * static_cast<double>(i + 1) / count;
    b.delta_center_rad = (b.delta_lo_rad + b.delta_hi_rad) / 2;
  }
  for (const auto& e : scan.kept) {
    if (e.delta < lo || e.delta > hi) {
      continue;
    }
    const size_t index = width > 0 ? std::min(count - 1, static_cast<size_t>((e.delta - lo) / width * count)) : 0;
    auto& b = (*bins)[index];
    ++b.sample_count;
    areas[index] += e.area;
    powers[index] += e.area * e.transmission;
    if (!b.has_witness || e.area * e.transmission > b.witness_area * b.witness_transmission) {
      b.has_witness = true;
      b.witness_u = e.u;
      b.witness_area = e.area;
      b.witness_transmission = e.transmission;
    }
  }
  for (size_t i = 0; i < count; ++i) {
    auto& b = (*bins)[i];
    const double omega = Zone(b.delta_lo_rad, b.delta_hi_rad);
    b.radiance = omega > 0 ? powers[i] / n / omega : kNaN;
    b.mean_area = b.sample_count ? areas[i] / b.sample_count : 0;
    b.effective_transmission = areas[i] > 0 ? powers[i] / areas[i] : kNaN;
  }
}
}  // namespace

RandomRadialResult RandomRadial(const PathIntrinsic& path, const std::vector<const PathIntrinsic*>& wavelengths,
                                const RandomRadialOptions& options, const DiscoveryStop* stop) {
  if (options.lattice_n < 1 || options.adaptive_lattice_n < options.lattice_n || options.adaptive_min_kept < 0 ||
      options.bin_count < 1 || std::any_of(wavelengths.begin(), wavelengths.end(), [](const auto* w) { return !w; })) {
    throw std::invalid_argument("invalid radial options/wavelengths");
  }
  RandomRadialResult out;
  out.rank_zero = path.decomposition().identity;
  const auto stopped = [&] {
    if (!Poll(stop)) {
      return false;
    }
    out.stop_requested = true;
    out.bins.clear();
    out.wavelength_bins.clear();
    out.features.clear();
    return true;
  };
  if (stopped()) {
    return out;
  }
  Terrain terrain;
  if (out.rank_zero) {
    out.has_optical_domain = true;
    out.optical_min_rad = out.optical_max_rad = 0;
    out.boundary_complete = true;  // constant image, no boundary walk needed
  } else {
    terrain = ReadTerrain(path, options.lattice_n, stop);
    if (stopped()) {
      return out;
    }
    out.boundary_complete = terrain.boundary.result.status == WalkStatus::kOk;
    if (out.boundary_complete) {
      double lo = std::numeric_limits<double>::infinity(), hi = -lo;
      const auto add = [&](double d) {
        if (std::isfinite(d)) {
          lo = std::min(lo, d);
          hi = std::max(hi, d);
        }
      };
      const auto& loop = terrain.boundary.result.loop;
      add(path.EvaluateU(loop.first_point).d_value);
      if (loop.has_plateau) {
        add(loop.plateau_value);
      }
      for (const auto& onset : terrain.onsets) {
        add(onset.value);
      }
      if (lo <= hi) {
        out.has_optical_domain = true;
        out.optical_min_rad = lo;
        out.optical_max_rad = hi;
      }
    }
    CriticalFeatures(path, terrain, stop, &out.features);
    if (stopped()) {
      return out;
    }
  }
  // Rank zero still needs a Haar area/throughput quadrature; no terrain search is run.
  int n = options.lattice_n;
  Scan scan = Sample(path, n, stop);
  const auto record = [&] {
    out.lattice_used = scan.used;
    out.optical_samples = scan.optical;
    out.kept_samples = static_cast<int>(scan.kept.size());
  };
  record();
  if (stopped()) {
    return out;
  }
  // Zero hits cannot distinguish a closed corridor from an unresolved narrow lobe.
  // Refine once for any nonempty optical domain, never declare it geometrically empty.
  if (!out.rank_zero && options.adaptive_lattice_n > n &&
      ((!scan.kept.empty() && out.kept_samples < options.adaptive_min_kept) ||
       (scan.kept.empty() && (out.has_optical_domain || scan.optical > 0)))) {
    n = options.adaptive_lattice_n;
    out.adaptive_refined = true;
    scan = Sample(path, n, stop);
    record();
    if (stopped()) {
      return out;
    }
  }
  out.has_optical_domain = out.has_optical_domain || scan.optical > 0;
  if (!scan.kept.empty()) {
    out.has_corridor_open = true;
    out.corridor_min_rad = kPi;
    out.corridor_max_rad = 0;
    for (const auto& e : scan.kept) {
      out.corridor_min_rad = std::min(out.corridor_min_rad, e.delta);
      out.corridor_max_rad = std::max(out.corridor_max_rad, e.delta);
    }
  }
  if (out.rank_zero) {
    RandomRadialFeature f;
    f.kind = RandomRadialFeatureKind::kPointMass;
    for (const auto& e : scan.kept) {
      f.mass += e.area * e.transmission / n;
      Witness(path, e.u.data(), &f);
    }
    out.features.push_back(std::move(f));
  }
  out.domain_min_rad = out.has_corridor_open ? out.corridor_min_rad : out.optical_min_rad;
  out.domain_max_rad = out.has_corridor_open ? out.corridor_max_rad : out.optical_max_rad;
  if (std::isfinite(out.domain_min_rad) && std::isfinite(out.domain_max_rad)) {
    out.bins.resize(static_cast<size_t>(options.bin_count));
    Bin(scan, n, out.domain_min_rad, out.domain_max_rad, &out.bins);
    for (const auto* w : wavelengths) {
      const auto wavelength_scan = Sample(*w, n, stop);
      if (stopped()) {
        return out;
      }
      std::vector<RandomRadialBin> bins(out.bins.size());
      Bin(wavelength_scan, n, out.domain_min_rad, out.domain_max_rad, &bins);
      std::vector<RandomRadialWavelengthBin> values;
      for (const auto& b : bins) {
        values.push_back({ b.radiance, b.effective_transmission });
      }
      out.wavelength_bins.push_back(std::move(values));
    }
  }
  if (!out.rank_zero && wavelengths.size() >= 2) {
    const auto red = ReadTerrain(*wavelengths.front(), options.lattice_n, stop);
    if (stopped()) {
      return out;
    }
    const auto blue = ReadTerrain(*wavelengths.back(), options.lattice_n, stop);
    if (stopped()) {
      return out;
    }
    for (size_t i = 0; i < terrain.onsets.size(); ++i) {
      const auto& onset = terrain.onsets[i];
      const auto* r = Match(onset, red);
      const auto* b = Match(onset, blue);
      auto& f = out.features[i];
      if (Match(onset, terrain) && r && b) {
        f.has_chromatic_match = true;
        f.delta_red_rad = r->value;
        f.delta_blue_rad = b->value;
      }
    }
    if (options.include_chromatic_edges) {
      const auto& field = path.field();
      ChromaticOptions chromatic;
      chromatic.lattice_n = options.lattice_n;
      chromatic.stop = stop;
      const auto verdict = Diagnose(field.table(), field.polygons(), field.slots(), field.SlotCount(),
                                    wavelengths.front()->field().RefractiveIndex(),
                                    wavelengths.back()->field().RefractiveIndex(), chromatic);
      out.chromatic_complete = verdict.coverage_complete;
      for (const auto& source : verdict.features) {
        RandomRadialFeature f;
        f.kind = RandomRadialFeatureKind::kChromaticEdgeRing;
        f.delta_red_rad = source.delta_red;
        f.delta_blue_rad = source.delta_blue;
        f.delta_rad = source.color == ChromaticColor::kBlue ? source.delta_blue : source.delta_red;
        f.shift_rad = source.shift;
        f.spread_rad = source.spread;
        f.contrast = source.contrast;
        f.lit_fraction = source.lit_fraction;
        f.color = source.color;
        f.source_kind = source.kind;
        f.visible_by_default_snapshot = source.visible;
        out.features.push_back(std::move(f));
      }
    }
  }
  stopped();
  return out;
}
}  // namespace lumice::analytic
