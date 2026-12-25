#ifndef LUMICE_SUN_ENTRY_SHARED_H_
#define LUMICE_SUN_ENTRY_SHARED_H_

#if !defined(__METAL_VERSION__)
#include <cstring>
#endif
#include "pcg_shared.h"

namespace lumice {
namespace sun_entry {

// WELL512a is local to entry selection. Its 512-bit state avoids the
// counter-permutation's prohibition on repeated full words. As with the
// transport RNG, seeded trials are reproducibility controls, not a proof of
// global independence. The selector below is exact conditional on random bits.
struct Bits {
  uint32_t state[16];
  uint32_t index;
};
LM_FN Bits MakeBits(uint32_t seed) {
  Bits bits;
  bits.index = 0;
  for (uint32_t i = 0; i < 16; ++i) {
    bits.state[i] = lm_pcg::pcg_hash(seed + i * 0x9e3779b9u);
  }
  return bits;
}
LM_FN uint32_t Next(LM_THREAD Bits& bits) {
  uint32_t a = bits.state[bits.index];
  uint32_t c = bits.state[(bits.index + 13u) & 15u];
  const uint32_t b = a ^ c ^ (a << 16u) ^ (c << 15u);
  c = bits.state[(bits.index + 9u) & 15u];
  c ^= c >> 11u;
  a = bits.state[bits.index] = b ^ c;
  const uint32_t d = a ^ ((a << 5u) & 0xda442d24u);
  bits.index = (bits.index + 15u) & 15u;
  a = bits.state[bits.index];
  bits.state[bits.index] = a ^ b ^ d ^ (a << 2u) ^ (b << 18u) ^ (c << 28u);
  return bits.state[bits.index];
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
LM_FN uint32_t Bounded(LM_THREAD Bits& bits, uint32_t count) {
  const uint32_t threshold = (0u - count) % count;
  uint32_t word;
  do {
    word = Next(bits);
  } while (word < threshold);
  return word % count;
}
// area / 2^power, evaluated with integer bits, including float subnormals.
// power strictly exceeds floor(log2(maximum area)), hence prefix >= 0.
LM_FN bool Accept(LM_THREAD Bits& bits, float area, int power) {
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
    const uint32_t word_bits = Next(bits);
    if ((take == 32u ? word_bits : word_bits >> (32u - take)) != 0u) {
      return false;
    }
    prefix -= int(take);
  }
  return (Next(bits) >> (32u - width)) < mantissa;
}
struct Entry {
  uint32_t triangle;
  float weight;
};
// Tagged area wire contract: negative = excluded positive physical area,
// positive = admitted area. An all-nonnegative slice retains stock sampling.
// Negative values are metadata, never passed to the projected-area primitive.
LM_FN Entry Sample(LM_THREAD lm_pcg::PcgStream& stream, LM_THREAD const float* direction,
                   LM_DEVICE const float* normals, LM_DEVICE const float* areas, LM_DEVICE const float* vertices,
                   uint32_t offset, uint32_t count, LM_THREAD float* point) {
  bool restricted = false;
  for (uint32_t i = 0; i < count; ++i) {
    if (areas[offset + i] < 0) {
      restricted = true;
      break;
    }
  }
  if (!restricted) {
    float projected, surface;
    const auto triangle = lm_pcg::sample_projected_entry(stream, direction, normals, areas, vertices, offset, count,
                                                         point, projected, surface);
    return { triangle, lm_pcg::entry_weight(projected, surface) };
  }
  float total = 0, admitted = 0, maximum = 0;
  uint32_t positive = 0;
  for (uint32_t i = 0; i < count; ++i) {
    const float a = areas[offset + i];
    total += LM_FABS(a);
    if (a > 0) {
      admitted += a;
      maximum = LM_FMAX(maximum, a);
      ++positive;
    }
  }
  if (positive == 0u) {
    point[0] = point[1] = point[2] = 0;
    return { offset, 0 };
  }
  const uint32_t seed = lm_pcg::pcg_hash(stream.seed ^ lm_pcg::pcg_hash(stream.global_idx * 1000003u + stream.slot));
  ++stream.slot;
  Bits bits = MakeBits(seed ^ 0x4cf5ad43u);
  const uint32_t word = Word(maximum);
  int power = int((word >> 23u) & 255u) - 126;
  if (power == -126) {
    uint32_t n = word & 0x7fffffu;
    power = -149;
    while (n) {
      ++power;
      n >>= 1u;
    }
  }
  uint32_t selected = 0;
  for (;;) {
    uint32_t ordinal = Bounded(bits, positive);
    for (uint32_t i = 0; i < count; ++i) {
      if (areas[offset + i] > 0 && ordinal-- == 0u) {
        selected = offset + i;
        break;
      }
    }
    if (Accept(bits, areas[selected], power)) {
      break;
    }
  }
  lm_pcg::sample_triangle(stream, vertices + selected * 9u, point);
  const float dot = direction[0] * normals[selected * 3u] + direction[1] * normals[selected * 3u + 1u] +
                    direction[2] * normals[selected * 3u + 2u];
  return { selected, LM_FMAX(-dot, 0.0f) * (admitted / (total * 0.5f)) };
}

}  // namespace sun_entry
}  // namespace lumice
#endif
