#include "memhier/simd_distance.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

static bool approx(float a, float b, float eps = 1e-4f) {
  return std::fabs(a - b) < eps;
}

int main() {
  const size_t dim = 8;
  std::vector<float> a = {1, 0, 0, 0, 0, 0, 0, 0};
  std::vector<float> b = {0, 1, 0, 0, 0, 0, 0, 0};
  std::vector<float> c = {1, 0, 0, 0, 0, 0, 0, 0};

  float d_ab = memhier::l2_squared(a.data(), b.data(), dim);
  float d_ac = memhier::l2_squared(a.data(), c.data(), dim);
  if (!approx(d_ab, 2.f) || !approx(d_ac, 0.f)) {
    std::fprintf(stderr, "l2_squared failed: d_ab=%f d_ac=%f\n", d_ab, d_ac);
    return 1;
  }

  float cos_ab = memhier::cosine_similarity(a.data(), b.data(), dim);
  if (!approx(cos_ab, 0.f)) {
    std::fprintf(stderr, "cosine_similarity orthogonal failed: %f\n", cos_ab);
    return 1;
  }

  float cos_ac = memhier::cosine_similarity(a.data(), c.data(), dim);
  if (!approx(cos_ac, 1.f)) {
    std::fprintf(stderr, "cosine_similarity identical failed: %f\n", cos_ac);
    return 1;
  }

  std::printf("test_simd: ok (avx2=%d)\n", memhier::simd_avx2_available() ? 1 : 0);
  return 0;
}
