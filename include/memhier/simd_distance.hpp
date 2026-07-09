#pragma once

#include <cstddef>
#include <cstdint>

namespace memhier {

// Squared L2 distance between float32 vectors.
// Uses AVX2 when compiled with -mavx2 -mfma, otherwise scalar.
float l2_squared(const float* a, const float* b, size_t dim);

// Cosine similarity (assumes non-zero vectors).
float cosine_similarity(const float* a, const float* b, size_t dim);

// Convert squared L2 distance to similarity score in [0, 1].
float distance_to_similarity(float l2_sq, size_t dim);

bool simd_avx2_available();

}  // namespace memhier
