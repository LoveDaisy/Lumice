#include "core/lat_lut.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "core/math.hpp"
#include "core/shared/pcg_shared.h"

namespace lumice {
namespace {

using math::kPiD;
using math::kTwoPi;
constexpr int kBins = LatLut::kNodes - 1;
using Nodes = std::array<double, LatLut::kNodes>;

// Position a knot at the folded cusp. Resolve both sides in sqrt(distance / scale)
// so neither a narrow core nor a long exponential tail consumes the whole table.
// Reserve the outer cells for the rest of the sphere, not a clamp at the last knot.
Nodes SmoothNodes(double center, double radius) {
  Nodes nodes{};
  const double left = std::min(center, radius);
  const double right = std::min(kPiD - center, radius);
  const int first = left < center ? 1 : 0;
  const int last = right < kPiD - center ? kBins - 1 : kBins;
  const double fraction = std::sqrt(left) / (std::sqrt(left) + std::sqrt(right));
  const int pivot = std::clamp(first + static_cast<int>(std::round(fraction * (last - first))), first + (left > 0),
                               last - (right > 0));
  for (int i = first; i <= last; ++i) {
    if (i == pivot) {
      nodes[i] = center;
    } else {
      const double t = static_cast<double>(i - pivot) / (i < pivot ? pivot - first : last - pivot);
      nodes[i] = center + (i < pivot ? -left : right) * t * t;
    }
  }
  nodes.front() = 0;
  nodes.back() = kPiD;
  return nodes;
}

// Integral of the wrapped Laplace density times sin(theta). Between cusps the two
// geometric series decay from opposite ends. Their common factors (including
// scale/(1+scale^2) from the primitive) cancel across both branches on normalization.
double LaplaceMass(double a, double b, double center, double scale) {
  const double decay = std::exp((a - b) / scale);
  const double sa = std::sin(a), sb = std::sin(b);
  const double ca = scale * std::cos(a), cb = scale * std::cos(b);
  const double forward = sa + ca - decay * (sb + cb);
  const double backward = sb - cb - decay * (sa - ca);
  const double da = a - center, db = center - b;
  return std::max(0.0, std::exp(-(da < 0 ? da + kTwoPi : da) / scale) * forward +
                           std::exp(-(db < 0 ? db + kTwoPi : db) / scale) * backward);
}

template <typename F>
double Integrate(double a, double b, F density) {
  // Four-point Gauss-Legendre in a smooth coordinate (no arcsine singularity).
  const double mid = 0.5 * (a + b), h = 0.5 * (b - a);
  auto pair = [&](double x) { return density(mid - h * x) + density(mid + h * x); };
  return h * (0.3478548451374539 * pair(0.8611363115940526) + 0.6521451548625461 * pair(0.3399810435848563));
}

double Area(double a, double b) {
  return 2 * std::sin((a + b) / 2) * std::sin((b - a) / 2);
}

double GaussianMass(double a, double b, double center, double scale) {
  const double first = std::ceil((a - center - 12 * scale) / kTwoPi);
  const double last = std::floor((b - center + 12 * scale) / kTwoPi);
  double mass = 0;
  for (double k = first; k <= last; ++k) {
    const double mu = center + k * kTwoPi;
    mass += Integrate(std::max(a, mu - 12 * scale), std::min(b, mu + 12 * scale), [&](double t) {
      const double x = (t - mu) / scale;
      return std::exp(-0.5 * x * x) * std::sin(t);
    });
  }
  return mass;
}

// A compact proposal is piecewise isometric in raw latitude. Split at the poles
// and at the zigzag rectification point. Each piece owns one flip state.
struct Piece {
  double lo, hi, raw_lo, raw_hi;
  bool flip;
};

std::vector<Piece> CompactPieces(double mean, double width, bool zigzag) {
  std::vector<Piece> pieces;
  // Split in degrees: all pole boundaries and their images are exactly
  // representable, even for proposals covering several turns.
  const double end = mean + width;
  for (double a = mean - width; a < end;) {
    double b = std::min(end, (std::floor((a - 90) / 180) + 1) * 180 + 90);
    if (zigzag && a < 0 && b > 0) {
      b = 0;
    }
    auto fold = [=](double x) { return std::remainder(90 - (zigzag ? std::abs(x) : x), 360.0); };
    const bool flip = fold((a + b) / 2) < 0;
    const double lo = std::abs(fold(a)) * math::kDegreeToRadD, hi = std::abs(fold(b)) * math::kDegreeToRadD;
    if (lo < hi) {
      pieces.push_back({ lo, hi, a, b, flip });
    } else {
      pieces.push_back({ hi, lo, b, a, flip });
    }
    a = b;
  }
  return pieces;
}

Nodes CompactNodes(const std::vector<Piece>& pieces) {
  std::vector<double> edges;
  for (const auto& p : pieces) {
    edges.push_back(p.lo);
    edges.push_back(p.hi);
  }
  std::sort(edges.begin(), edges.end());
  edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
  Nodes nodes{};
  nodes[0] = edges.front();
  int start = 0;
  for (size_t j = 1; j < edges.size(); ++j) {
    const double t = (edges[j] - edges.front()) / (edges.back() - edges.front());
    const int stop = static_cast<int>(j) + static_cast<int>(std::round(t * (kBins + 1 - edges.size())));
    for (int i = start + 1; i < stop; ++i) {
      // Cluster near both integrable endpoint singularities.
      const double u = 0.5 - 0.5 * std::cos(kPiD * (i - start) / (stop - start));
      nodes[i] = edges[j - 1] + u * (edges[j] - edges[j - 1]);
    }
    nodes[stop] = edges[j];
    start = stop;
  }
  return nodes;
}

double CompactMass(const std::vector<Piece>& pieces, double a, double b, bool flip, bool zigzag, double mean,
                   double width) {
  double mass = 0;
  for (const auto& p : pieces) {
    if (p.flip != flip || a < p.lo || b > p.hi) {
      continue;
    }
    if (!zigzag) {
      mass += Area(a, b);
      continue;
    }
    auto phase = [&](double t) {
      const double raw =
          t == p.hi ? p.raw_hi : p.raw_lo + std::copysign((t - p.lo) * math::kRadToDegreeD, p.raw_hi - p.raw_lo);
      return std::asin(std::clamp((raw - mean) / width, -1.0, 1.0));
    };
    mass += std::abs(Integrate(phase(a), phase(b), [&](double x) {
      return std::abs(std::cos((mean + width * std::sin(x)) * math::kDegreeToRadD));
    }));
  }
  return mass;
}

}  // namespace

LatLut BuildLatLut(const Distribution& dist) {
  const bool zigzag = dist.type == DistributionType::kZigzag;
  const bool compact = zigzag || dist.type == DistributionType::kUniform;
  const bool laplace = dist.type == DistributionType::kLaplacian;
  const double spread = std::abs(static_cast<double>(dist.spread));
  const double scale = spread * math::kDegreeToRadD;
  const double width = zigzag ? spread : spread / 2;
  // Rectification commutes with whole-turn reduction only if the interval
  // does not straddle zero. Reflect an entirely negative interval first.
  double mean = zigzag ? std::abs(dist.center) : dist.center;
  if (!zigzag || mean > width + 360) {
    mean = std::remainder(mean, 360.0) + (zigzag ? 360 * std::ceil((width + 180) / 360) : 0);
  }
  const double center = std::remainder(90 - mean, 360.0) * math::kDegreeToRadD;
  auto point_mass = [&]() {
    LatLut point;
    point.theta.fill(static_cast<float>(std::abs(center)));
    point.cdf.back() = 1;
    point.cells.fill(lm_pcg::lat_cell(0, center < 0 && center > -kPiD ? 1 : 0));
    return point;
  };
  if (!(spread > 0) || width < 1e-12) {
    return point_mass();
  }
  // The stochastic axis domain extends to 360 degrees. Bound setup even
  // for unchecked inputs thousands of turns wide, using the wrapped limit.
  // For Gaussian the first wrapped Fourier harmonic at one turn is <6e-9;
  // the Laplace harmonic is 1/(1+scale^2).
  const bool diffuse = compact ? width > 4096 * 180 : scale >= (laplace ? 1e5 : kTwoPi);
  const auto pieces = compact && !diffuse ? CompactPieces(mean, width, zigzag) : std::vector<Piece>{};
  const auto nodes = pieces.empty() ? SmoothNodes(std::abs(center), (laplace ? 24 : 9) * scale) : CompactNodes(pieces);
  auto integrate = [&](double a, double b, bool flip) {
    if (diffuse) {
      return Area(a, b);
    }
    if (compact) {
      return CompactMass(pieces, a, b, flip, zigzag, mean, width);
    }
    const double mu = flip ? -center : center;
    return laplace ? LaplaceMass(a, b, mu, scale) : GaussianMass(a, b, mu, scale);
  };
  LatLut lut;
  Nodes cumulative{};
  for (int i = 0; i < kBins; ++i) {
    const double a = nodes[i], b = nodes[i + 1], mid = (a + b) / 2;
    const double fl = integrate(a, mid, true), fr = integrate(mid, b, true);
    const double left = fl + integrate(a, mid, false), right = fr + integrate(mid, b, false);
    const double mass = left + right;
    cumulative[i + 1] = cumulative[i] + mass;
    if (mass > 0) {
      // Match the two half-cell integrals with a nonnegative linear density.
      // At a pole the density itself must vanish, even in the first cell.
      const double slope = a == 0 ? 1 : b == kPiD ? -1 : std::clamp(2 * (right - left) / mass, -1.0, 1.0);
      lut.cells[i] = lm_pcg::lat_cell(static_cast<float>(slope), static_cast<float>((fl + fr) / mass));
    }
  }
  if (!(cumulative.back() > 0)) {
    return point_mass();
  }
  for (int i = 0; i <= kBins; ++i) {
    lut.theta[i] = static_cast<float>(nodes[i]);
    lut.cdf[i] = static_cast<float>(cumulative[i] / cumulative.back());
  }
  return lut;
}

namespace {

// Cache key: the (type, center, spread) triple that fully determines a LatLut. Exact
// float bit-equality matches the semantics of the old single-entry cache (a
// re-configured but numerically identical distribution reuses the same LUT).
struct LatLutKey {
  DistributionType type;
  float center;
  float spread;
  bool operator==(const LatLutKey& o) const { return type == o.type && center == o.center && spread == o.spread; }
};

struct LatLutKeyHash {
  size_t operator()(const LatLutKey& k) const {
    size_t h = std::hash<int>{}(static_cast<int>(k.type));
    h = h * 1000003u ^ std::hash<float>{}(k.center);
    h = h * 1000003u ^ std::hash<float>{}(k.spread);
    return h;
  }
};

}  // namespace

const LatLut* GetSharedLatLut(const Distribution& lat_dist) {
  // Process-lifetime memoization. unique_ptr gives a stable pointee address
  // (unordered_map never rehashes the managed object, and we never erase), so
  // the returned pointer stays valid and the immutable LatLut is safe to read
  // concurrently without the lock. The mutex only serializes lookup/insert.
  static std::mutex mu;
  static std::unordered_map<LatLutKey, std::unique_ptr<LatLut>, LatLutKeyHash> cache;
  const LatLutKey key{ lat_dist.type, lat_dist.center, lat_dist.spread };
  std::lock_guard<std::mutex> lock(mu);
  auto it = cache.find(key);
  if (it == cache.end()) {
    it = cache.emplace(key, std::make_unique<LatLut>(BuildLatLut(lat_dist))).first;
  }
  return it->second.get();
}

}  // namespace lumice
