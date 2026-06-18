#ifndef MINISQL_VECTOR_DISTANCE_H
#define MINISQL_VECTOR_DISTANCE_H

#include <cmath>
#include <cstdint>

enum class DistanceType { L2 = 0, Cosine = 1, InnerProduct = 2 };

class VectorDistance {
 public:
  /// Euclidean (L2) distance: sqrt(sum((a-b)^2))
  static float L2Distance(const float *a, const float *b, uint32_t dim) {
    float sum = 0.0f;
    for (uint32_t i = 0; i < dim; i++) {
      float diff = a[i] - b[i];
      sum += diff * diff;
    }
    return std::sqrt(sum);
  }

  /// Cosine similarity as distance: 1 - (a.b)/(|a|*|b|)
  static float CosineDistance(const float *a, const float *b, uint32_t dim) {
    float dot = 0.0f, norm_a = 0.0f, norm_b = 0.0f;
    for (uint32_t i = 0; i < dim; i++) {
      dot += a[i] * b[i];
      norm_a += a[i] * a[i];
      norm_b += b[i] * b[i];
    }
    if (norm_a == 0.0f || norm_b == 0.0f) return 1.0f;
    float sim = dot / (std::sqrt(norm_a) * std::sqrt(norm_b));
    if (sim > 1.0f) sim = 1.0f;
    if (sim < -1.0f) sim = -1.0f;
    return 1.0f - sim;
  }

  /// Inner product as distance (negated): -sum(a*b)
  static float InnerProductDistance(const float *a, const float *b, uint32_t dim) {
    float dot = 0.0f;
    for (uint32_t i = 0; i < dim; i++) {
      dot += a[i] * b[i];
    }
    return -dot;  // negate so "smaller = closer"
  }

  /// Generic distance by type
  static float Compute(DistanceType type, const float *a, const float *b, uint32_t dim) {
    switch (type) {
      case DistanceType::L2: return L2Distance(a, b, dim);
      case DistanceType::Cosine: return CosineDistance(a, b, dim);
      case DistanceType::InnerProduct: return InnerProductDistance(a, b, dim);
    }
    return L2Distance(a, b, dim);
  }

  /// L2 squared (avoids sqrt for speed)
  static float L2Squared(const float *a, const float *b, uint32_t dim) {
    float sum = 0.0f;
    for (uint32_t i = 0; i < dim; i++) {
      float diff = a[i] - b[i];
      sum += diff * diff;
    }
    return sum;
  }
};

#endif  // MINISQL_VECTOR_DISTANCE_H
