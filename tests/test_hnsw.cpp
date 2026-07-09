#include "memhier/hnsw_index.hpp"
#include "memhier/simd_distance.hpp"

#include <cstdio>
#include <vector>

int main() {
  memhier::HnswConfig cfg;
  cfg.dim = 4;
  cfg.max_elements = 1000;
  cfg.m = 8;
  cfg.ef_construction = 40;
  cfg.ef_search = 20;

  memhier::HnswIndex index(cfg);
  memhier::Scope scope;
  scope.user_id = "user-1";

  std::vector<float> v1 = {1, 0, 0, 0};
  std::vector<float> v2 = {0.9f, 0.1f, 0, 0};
  std::vector<float> v3 = {0, 1, 0, 0};

  index.insert("near-a", v1.data(), scope);
  index.insert("near-b", v2.data(), scope);
  index.insert("far", v3.data(), scope);

  std::vector<float> query = {1, 0, 0, 0};
  auto results = index.search(query.data(), 2, scope, 0.f);
  if (results.empty()) {
    std::fprintf(stderr, "hnsw search returned no results\n");
    return 1;
  }
  if (results[0].id != "near-a" && results[0].id != "near-b") {
    std::fprintf(stderr, "hnsw top result unexpected: %s\n", results[0].id.c_str());
    return 1;
  }

  std::printf("test_hnsw: ok (size=%zu)\n", index.size());
  return 0;
}
