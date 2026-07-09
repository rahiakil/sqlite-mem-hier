#include "memhier/simd_distance.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace memhier {

bool simd_avx2_available() {
#if defined(__AVX2__)
  return true;
#else
  return false;
#endif
}

float l2_squared(const float* a, const float* b, size_t dim) {
#if defined(__AVX2__)
  __m256 sum = _mm256_setzero_ps();
  size_t i = 0;
  for (; i + 8 <= dim; i += 8) {
    __m256 va = _mm256_loadu_ps(a + i);
    __m256 vb = _mm256_loadu_ps(b + i);
    __m256 diff = _mm256_sub_ps(va, vb);
    sum = _mm256_fmadd_ps(diff, diff, sum);
  }
  alignas(32) float partial[8];
  _mm256_store_ps(partial, sum);
  float result = partial[0] + partial[1] + partial[2] + partial[3] +
                 partial[4] + partial[5] + partial[6] + partial[7];
  for (; i < dim; ++i) {
    float d = a[i] - b[i];
    result += d * d;
  }
  return result;
#else
  float sum = 0.f;
  for (size_t i = 0; i < dim; ++i) {
    float d = a[i] - b[i];
    sum += d * d;
  }
  return sum;
#endif
}

float cosine_similarity(const float* a, const float* b, size_t dim) {
  float dot = 0.f, na = 0.f, nb = 0.f;
#if defined(__AVX2__)
  __m256 vdot = _mm256_setzero_ps();
  __m256 vna = _mm256_setzero_ps();
  __m256 vnb = _mm256_setzero_ps();
  size_t i = 0;
  for (; i + 8 <= dim; i += 8) {
    __m256 va = _mm256_loadu_ps(a + i);
    __m256 vb = _mm256_loadu_ps(b + i);
    vdot = _mm256_fmadd_ps(va, vb, vdot);
    vna = _mm256_fmadd_ps(va, va, vna);
    vnb = _mm256_fmadd_ps(vb, vb, vnb);
  }
  alignas(32) float pd[8], pna[8], pnb[8];
  _mm256_store_ps(pd, vdot);
  _mm256_store_ps(pna, vna);
  _mm256_store_ps(pnb, vnb);
  for (int j = 0; j < 8; ++j) {
    dot += pd[j];
    na += pna[j];
    nb += pnb[j];
  }
  for (; i < dim; ++i) {
    dot += a[i] * b[i];
    na += a[i] * a[i];
    nb += b[i] * b[i];
  }
#else
  for (size_t i = 0; i < dim; ++i) {
    dot += a[i] * b[i];
    na += a[i] * a[i];
    nb += b[i] * b[i];
  }
#endif
  if (na <= 0.f || nb <= 0.f) return 0.f;
  return dot / (std::sqrt(na) * std::sqrt(nb));
}

float distance_to_similarity(float l2_sq, size_t dim) {
  // Map L2^2 to (0,1]: similarity = 1 / (1 + normalized_distance)
  float norm = l2_sq / static_cast<float>(std::max<size_t>(dim, 1));
  return 1.f / (1.f + norm);
}

}  // namespace memhier
