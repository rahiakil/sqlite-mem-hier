#pragma once

#include "memhier/types.hpp"

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace memhier {

struct HnswConfig {
  size_t max_elements = 100000;
  int m = 16;
  int ef_construction = 200;
  int ef_search = 50;
  int dim = 384;
};

// L1 approximate nearest-neighbor index (HNSW graph).
class HnswIndex {
 public:
  explicit HnswIndex(HnswConfig config);
  ~HnswIndex();

  HnswIndex(const HnswIndex&) = delete;
  HnswIndex& operator=(const HnswIndex&) = delete;

  void insert(const std::string& id, const float* vec, const Scope& scope);
  void remove(const std::string& id);
  void clear();

  std::vector<SearchResult> search(const float* query, int top_k,
                                   const Scope& filter,
                                   float min_similarity) const;

  size_t size() const;
  TierStats stats() const;

 private:
  struct Node;

  HnswConfig config_;
  mutable std::mutex mu_;
  mutable TierStats stats_;

  std::vector<std::unique_ptr<Node>> nodes_;
  std::unordered_map<std::string, size_t> id_to_idx_;
  int enter_point_ = -1;
  int max_level_ = 0;

  int random_level();
  float dist(const float* a, const float* b) const;
  std::vector<int> search_layer(const float* query, int ep, int ef, int layer,
                                const Scope* filter) const;
};

}  // namespace memhier
