#ifndef LUMICE_COLOR_ASSIGNMENT_H_
#define LUMICE_COLOR_ASSIGNMENT_H_

#if defined(__METAL_VERSION__)
#define LM_COLOR_CONST constant
#define LM_COLOR_FN inline
#else
#define LM_COLOR_CONST const
#if defined(__CUDACC__)
#define LM_COLOR_FN __host__ __device__ inline
#else
#define LM_COLOR_FN inline
#endif
#endif

namespace lumice {
// POD shared by the host compiler and both device kernels. Each DNF term
// requires the low 16 bits and sets the class bit in the high half.
struct ColorProgram {
  unsigned enabled;
  unsigned count;
  unsigned terms[32];
  unsigned suppress[16];
  unsigned created[16];
};

struct ColorDecision {
  unsigned winner;  // class_count means natural
  unsigned tied;    // other surviving rules only
};

LM_COLOR_FN unsigned ColorMatches(LM_COLOR_CONST ColorProgram& program, unsigned mask) {
  unsigned hits = 0;
  for (unsigned i = 0; i < program.count; ++i) {
    unsigned term = program.terms[i];
    unsigned required = term & 65535u;
    if ((mask & required) == required)
      hits |= term >> 16;
  }
  return hits;
}

LM_COLOR_FN ColorDecision AssignColor(LM_COLOR_CONST ColorProgram& program, unsigned mask, unsigned class_count) {
  unsigned hits = ColorMatches(program, mask);
  unsigned remaining = hits;
  for (unsigned i = 0; i < class_count; ++i) {
    if (hits & (1u << i))
      remaining &= ~program.suppress[i];
  }
  unsigned winner = class_count;
  unsigned newest = 0;
  for (unsigned i = 0; i < class_count; ++i) {
    if ((remaining & (1u << i)) && program.created[i] > newest) {
      newest = program.created[i];
      winner = i;
    }
  }
  return { winner, remaining & ~(1u << winner) };
}

// Device region: class Y planes, planar natural XYZ, then a small matrix
// of actual winner/loser flags (not a full frame per possible conflict).
#if defined(__METAL_VERSION__) || defined(__CUDACC__)
#if defined(__METAL_VERSION__)
#define LM_COLOR_BUFFER device metal::atomic_float*
#define LM_COLOR_ADD(ptr, v) metal::atomic_fetch_add_explicit(ptr, v, metal::memory_order_relaxed)
#else
#define LM_COLOR_BUFFER float*
#define LM_COLOR_ADD(ptr, v) atomicAdd(ptr, v)
#endif
#if defined(__CUDACC__)
__device__
#endif
    inline void
    AccumulateExclusive(LM_COLOR_BUFFER buf, LM_COLOR_CONST ColorProgram& program, unsigned mask, unsigned n,
                        unsigned stride, unsigned pixel, float x, float y, float z) {
  ColorDecision result = AssignColor(program, mask, n);
  if (result.winner == n) {
    LM_COLOR_ADD(buf + n * stride + pixel, x);
    LM_COLOR_ADD(buf + (n + 1) * stride + pixel, y);
    LM_COLOR_ADD(buf + (n + 2) * stride + pixel, z);
  } else {
    LM_COLOR_ADD(buf + result.winner * stride + pixel, y);
    if (result.tied) {
      for (unsigned i = 0; i < n; ++i) {
        if (result.tied & (1u << i)) {
          LM_COLOR_ADD(buf + (n + 3) * stride + result.winner * n + i, 1.0f);
        }
      }
    }
  }
}
#undef LM_COLOR_BUFFER
#undef LM_COLOR_ADD
#endif
}  // namespace lumice
#undef LM_COLOR_FN
#undef LM_COLOR_CONST
#endif
