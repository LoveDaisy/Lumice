#ifndef LUMICE_SUN_ENTRY_SHARED_H_
#define LUMICE_SUN_ENTRY_SHARED_H_

#if !defined(__METAL_VERSION__)
#include <cstring>
#endif
#include "pcg_shared.h"

namespace lumice {
namespace sun_entry {

// Dedicated Philox4x32-10 counter stream. Keep root, seed and entry slot as
// separate coordinates; each refinement block adds a fresh 64-bit counter.
// Transport and triangle point slots never advance during refinement.
struct Bits {
  uint32_t seed, root, slot;
  uint32_t counter_lo = 0, counter_hi = 0;
  uint32_t words[4]{};
  uint32_t index = 4;
  LM_FN uint32_t Next();
};
LM_FN Bits MakeBits(uint32_t seed, uint32_t root, uint32_t slot) {
  Bits bits{};
  bits.seed = seed;
  bits.root = root;
  bits.slot = slot;
  return bits;
}
LM_FN uint32_t Next(LM_THREAD Bits& bits) {
  if (bits.index == 4u) {
    uint32_t x0 = bits.counter_lo, x1 = bits.counter_hi, x2 = bits.root, x3 = bits.slot;
    uint32_t k0 = bits.seed, k1 = 0x4cf5ad43u;
    for (uint32_t round = 0; round < 10u; ++round) {
      const uint64_t p0 = uint64_t(0xd2511f53u) * x0;
      const uint64_t p1 = uint64_t(0xcd9e8d57u) * x2;
      const uint32_t y0 = uint32_t(p1 >> 32u) ^ x1 ^ k0;
      const uint32_t y2 = uint32_t(p0 >> 32u) ^ x3 ^ k1;
      x0 = y0;
      x1 = uint32_t(p1);
      x2 = y2;
      x3 = uint32_t(p0);
      k0 += 0x9e3779b9u;
      k1 += 0xbb67ae85u;
    }
    bits.words[0] = x0;
    bits.words[1] = x1;
    bits.words[2] = x2;
    bits.words[3] = x3;
    if (++bits.counter_lo == 0u) {
      ++bits.counter_hi;
    }
    bits.index = 0;
  }
  return bits.words[bits.index++];
}
LM_FN uint32_t Bits::Next() {
  return sun_entry::Next(*this);
}
LM_FN uint32_t Word(float x) {
#if defined(__METAL_VERSION__)
  return as_type<uint32_t>(x);
#elif defined(__CUDA_ARCH__)
  return __float_as_uint(x);
#else
  uint32_t word;
  std::memcpy(&word, &x, sizeof(word));
  return word;
#endif
}
template <class WordSource>
LM_FN uint32_t Bounded(LM_THREAD WordSource& bits, uint32_t count) {
  const uint32_t threshold = (0u - count) % count;
  uint32_t word;
  do {
    word = bits.Next();
  } while (word < threshold);
  return word % count;
}
// area / 2^power, evaluated with integer bits, including float subnormals.
// power strictly exceeds floor(log2(maximum area)), hence prefix >= 0.
template <class WordSource>
LM_FN bool Accept(LM_THREAD WordSource& bits, float area, int power) {
  const uint32_t word = Word(area);
  const uint32_t biased = (word >> 23u) & 255u;
  const uint32_t mantissa = (word & 0x7fffffu) | (biased ? 0x800000u : 0u);
  if (!mantissa) {
    return false;
  }
  const int exponent = biased ? int(biased) - 150 : -149;
  uint32_t width = 0;
  for (uint32_t n = mantissa; n; n >>= 1u) {
    ++width;
  }
  int prefix = power - exponent - int(width);
  while (prefix > 0) {
    const uint32_t take = prefix > 32 ? 32u : uint32_t(prefix);
    const uint32_t word_bits = bits.Next();
    if ((take == 32u ? word_bits : word_bits >> (32u - take)) != 0u) {
      return false;
    }
    prefix -= int(take);
  }
  return (bits.Next() >> (32u - width)) < mantissa;
}
struct Entry {
  uint32_t triangle;
  float weight;
};
struct Measure {
  float surface;
  float admitted;
  uint32_t positive;
  int power;
  int min_exponent;
  uint32_t total_mass;
  bool common_mantissa;
};
struct Dyadic {
  uint32_t mantissa;
  int exponent;
};
LM_FN Dyadic Decompose(float area) {
  const uint32_t word = Word(area);
  const uint32_t biased = (word >> 23u) & 255u;
  uint32_t mantissa = (word & 0x7fffffu) | (biased ? 0x800000u : 0u);
  int exponent = biased ? int(biased) - 150 : -149;
  if (mantissa) {
    while (mantissa < 0x800000u) {
      mantissa <<= 1u;
      --exponent;
    }
  }
  return { mantissa, exponent };
}
LM_FN Measure Prepare(LM_DEVICE const float* areas, uint32_t offset, uint32_t count) {
  Measure measure{ 0, 0, 0, 0, 0, 0, false };
  uint32_t common_mantissa = 0;
  int minimum = 1000, maximum_exponent = -1000;
  bool common = true;
  float maximum = 0;
  for (uint32_t i = 0; i < count; ++i) {
    const float area = areas[offset + i];
    measure.surface += LM_FABS(area);
    if (area > 0) {
      measure.admitted += area;
      maximum = LM_FMAX(maximum, area);
      ++measure.positive;
      const auto dyadic = Decompose(area);
      if (common_mantissa == 0) {
        common_mantissa = dyadic.mantissa;
      }
      common = common && common_mantissa == dyadic.mantissa;
      minimum = LM_MIN(minimum, dyadic.exponent);
      maximum_exponent = LM_MAX(maximum_exponent, dyadic.exponent);
    }
  }
  const uint32_t word = Word(maximum);
  measure.power = int((word >> 23u) & 255u) - 126;
  if (measure.power == -126) {
    uint32_t n = word & 0x7fffffu;
    measure.power = -149;
    while (n) {
      ++measure.power;
      n >>= 1u;
    }
  }
  if (measure.positive && maximum_exponent - minimum < 32) {
    bool fits = true;
    uint32_t sum = 0;
    for (uint32_t i = 0; i < count; ++i) {
      if (areas[offset + i] <= 0) {
        continue;
      }
      const auto dyadic = Decompose(areas[offset + i]);
      const uint32_t delta = uint32_t(dyadic.exponent - minimum);
      const uint32_t significand = common ? 1u : dyadic.mantissa;
      if (significand > (0xffffffffu >> delta)) {
        fits = false;
        break;
      }
      const uint32_t mass = significand << delta;
      if (sum > 0xffffffffu - mass) {
        fits = false;
        break;
      }
      sum += mass;
    }
    if (fits) {
      measure.total_mass = sum;
      measure.min_exponent = minimum;
      measure.common_mantissa = common;
    }
  }
  return measure;
}
template <class WordSource>
LM_FN uint32_t Choose(LM_THREAD WordSource& bits, LM_DEVICE const float* areas, uint32_t offset, uint32_t count,
                      LM_THREAD const Measure& measure) {
  for (;;) {
    uint32_t ordinal = Bounded(bits, measure.positive);
    uint32_t selected = offset;
    for (uint32_t i = 0; i < count; ++i) {
      if (areas[offset + i] > 0 && ordinal-- == 0u) {
        selected = offset + i;
        break;
      }
    }
    if (Accept(bits, areas[selected], measure.power)) {
      return selected;
    }
  }
}
// Exact integer masses are used whenever the represented dyadic sum fits.
// Equal normalized significands reduce to powers of two before summation.
// No float probability rounding is used; wider sums retain the general path.
template <class WordSource>
LM_FN uint32_t ChooseFromWord(uint32_t word, LM_THREAD WordSource& bits, LM_DEVICE const float* areas, uint32_t offset,
                              uint32_t count, LM_THREAD const Measure& measure) {
  if (measure.total_mass) {
    const uint32_t threshold = (0u - measure.total_mass) % measure.total_mass;
    uint32_t ticket;
    if (word >= threshold) {
      ticket = word % measure.total_mass;
    } else {
      ticket = Bounded(bits, measure.total_mass);
    }
    for (uint32_t i = 0; i < count; ++i) {
      if (areas[offset + i] <= 0) {
        continue;
      }
      const auto dyadic = Decompose(areas[offset + i]);
      const uint32_t mass = (measure.common_mantissa ? 1u : dyadic.mantissa)
                            << uint32_t(dyadic.exponent - measure.min_exponent);
      if (ticket < mass) {
        return offset + i;
      }
      ticket -= mass;
    }
  }
  return Choose(bits, areas, offset, count, measure);
}
LM_FN float Weight(LM_THREAD const float* direction, LM_DEVICE const float* normal, LM_THREAD const Measure& measure) {
  const float dot = direction[0] * normal[0] + direction[1] * normal[1] + direction[2] * normal[2];
  return LM_FMAX(-dot, 0.f) * (measure.admitted / (measure.surface * .5f));
}
// Keep refinement state out of stock-kernel register allocation. This is a
// separate device call only on restricted slices, not a stock-path register tax.
#if defined(__METAL_VERSION__)
#define LM_ENTRY_FN LM_FN __attribute__((noinline))
#elif defined(__CUDACC__)
#define LM_ENTRY_FN LM_FN __noinline__
#else
#define LM_ENTRY_FN LM_FN
#endif
LM_ENTRY_FN Entry SampleRestricted(LM_THREAD lm_pcg::PcgStream& stream, LM_THREAD const float* direction,
                                   LM_DEVICE const float* normals, LM_DEVICE const float* areas,
                                   LM_DEVICE const float* vertices, uint32_t offset, uint32_t count,
                                   LM_THREAD float* point) {
  const Measure measure = Prepare(areas, offset, count);
  if (measure.positive == 0u) {
    point[0] = point[1] = point[2] = 0;
    return { offset, 0 };
  }
  Bits bits = MakeBits(stream.seed, stream.global_idx, stream.slot);
  const uint32_t word = lm_pcg::pcg_hash(stream.seed ^ lm_pcg::pcg_hash(stream.global_idx * 1000003u + stream.slot));
  ++stream.slot;
  const uint32_t selected = ChooseFromWord(word, bits, areas, offset, count, measure);
  lm_pcg::sample_triangle(stream, vertices + selected * 9u, point);
  return { selected, Weight(direction, normals + selected * 3u, measure) };
}
#undef LM_ENTRY_FN
// Tagged area wire contract: negative = excluded positive physical area,
// positive = admitted area. Restricted slices put an excluded triangle first.
// A nonnegative first area retains stock sampling without scanning the slice.
// Negative values are metadata, never passed to the projected-area primitive.
LM_FN Entry Sample(LM_THREAD lm_pcg::PcgStream& stream, LM_THREAD const float* direction,
                   LM_DEVICE const float* normals, LM_DEVICE const float* areas, LM_DEVICE const float* vertices,
                   uint32_t offset, uint32_t count, LM_THREAD float* point) {
  if (count == 0u || !(areas[offset] < 0)) {
    float projected, surface;
    const auto triangle = lm_pcg::sample_projected_entry(stream, direction, normals, areas, vertices, offset, count,
                                                         point, projected, surface);
    return { triangle, lm_pcg::entry_weight(projected, surface) };
  }
  return SampleRestricted(stream, direction, normals, areas, vertices, offset, count, point);
}

}  // namespace sun_entry
}  // namespace lumice
#endif
