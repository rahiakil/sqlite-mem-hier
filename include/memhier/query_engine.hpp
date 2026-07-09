#pragma once

#include "memhier/hnsw_index.hpp"
#include "memhier/lru_cache.hpp"
#include "memhier/memory_store.hpp"
#include "memhier/types.hpp"

#include <memory>
#include <vector>

namespace memhier {

// Unified query engine spanning L0 (cache) → L1 (HNSW) → L2 (SQLite).
class QueryEngine {
 public:
  QueryEngine(sqlite3* db, EngineConfig config);

  bool init();
  bool store(MemoryRecord record);
  std::vector<SearchResult> search(const float* query_vec, int top_k,
                                   const Scope& filter, float min_similarity);
  std::vector<SearchResult> search_text(const std::string& query, int top_k,
                                        const Scope& filter);
  void promote(const std::string& id);
  TierStats cache_stats() const;
  TierStats hnsw_stats() const;
  TierStats store_stats() const;

 private:
  EngineConfig config_;
  std::unique_ptr<MemoryStore> store_;
  std::unique_ptr<HnswIndex> hnsw_;
  std::unique_ptr<LruCache> cache_;

  void maybe_promote_to_hnsw(const MemoryRecord& record);
  void maybe_promote_to_cache(const MemoryRecord& record);
  static std::vector<SearchResult> merge_results(std::vector<SearchResult> a,
                                                   std::vector<SearchResult> b,
                                                   int top_k);
};

}  // namespace memhier
