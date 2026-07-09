#include "memhier/query_engine.hpp"

#include <algorithm>
#include <ctime>
#include <unordered_set>

namespace memhier {

QueryEngine::QueryEngine(sqlite3* db, EngineConfig config) : config_(config) {
  store_ = std::make_unique<MemoryStore>(db);
  HnswConfig hc;
  hc.max_elements = config.hnsw_max_elements;
  hc.m = config.hnsw_m;
  hc.ef_construction = config.hnsw_ef_construction;
  hc.ef_search = config.hnsw_ef_search;
  hc.dim = config.vector_dim;
  hnsw_ = std::make_unique<HnswIndex>(hc);
  cache_ = std::make_unique<LruCache>(config.cache_max_entries);
}

bool QueryEngine::init() { return store_->init_schema(); }

bool QueryEngine::store(MemoryRecord record) {
  if (record.created_at == 0) {
    record.created_at = static_cast<int64_t>(time(nullptr));
  }
  if (!store_->save(record)) return false;
  maybe_promote_to_hnsw(record);
  maybe_promote_to_cache(record);
  return true;
}

void QueryEngine::maybe_promote_to_hnsw(const MemoryRecord& record) {
  if (record.embedding.empty()) return;
  if (record.importance >= config_.promotion_importance ||
      record.access_count >= 3) {
    hnsw_->insert(record.id, record.embedding.data(), record.scope);
  }
}

void QueryEngine::maybe_promote_to_cache(const MemoryRecord& record) {
  if (record.access_count >= 5 || record.importance >= 0.9f) {
    cache_->put(record);
  }
}

void QueryEngine::promote(const std::string& id) {
  auto rec = store_->get(id);
  if (!rec) return;
  rec->access_count++;
  store_->increment_access(id);
  maybe_promote_to_hnsw(*rec);
  cache_->put(*rec);
}

std::vector<SearchResult> QueryEngine::merge_results(std::vector<SearchResult> a,
                                                     std::vector<SearchResult> b,
                                                     int top_k) {
  std::unordered_set<std::string> seen;
  std::vector<SearchResult> merged;
  merged.reserve(static_cast<size_t>(top_k));
  auto append = [&](std::vector<SearchResult>& src) {
    for (auto& r : src) {
      if (seen.count(r.id)) continue;
      seen.insert(r.id);
      merged.push_back(std::move(r));
      if (static_cast<int>(merged.size()) >= top_k) return;
    }
  };
  append(a);
  if (static_cast<int>(merged.size()) < top_k) append(b);
  std::sort(merged.begin(), merged.end(),
            [](const SearchResult& x, const SearchResult& y) {
              return x.similarity > y.similarity;
            });
  return merged;
}

std::vector<SearchResult> QueryEngine::search(const float* query_vec, int top_k,
                                              const Scope& filter,
                                              float min_similarity) {
  // L0: scan cache for matches (small set, brute-force is fine)
  std::vector<SearchResult> cache_hits;
  // Cache doesn't expose iteration; HNSW + SQLite cover retrieval.
  // On hit during promote path, cache serves get-by-id.

  // L1: HNSW
  auto hnsw_results = hnsw_->search(query_vec, top_k, filter, min_similarity);
  for (auto& r : hnsw_results) {
    auto rec = store_->get(r.id);
    if (rec) {
      r.content = rec->content;
      store_->increment_access(r.id);
      cache_->put(*rec);
    }
  }
  if (static_cast<int>(hnsw_results.size()) >= top_k) return hnsw_results;

  // L2: SQLite brute-force fallback for cold / unindexed memories
  auto sqlite_results =
      store_->brute_force_search(query_vec, top_k, filter, min_similarity);
  return merge_results(hnsw_results, sqlite_results, top_k);
}

std::vector<SearchResult> QueryEngine::search_text(const std::string& query, int top_k,
                                                   const Scope& filter) {
  return store_->fts_search(query, top_k, filter);
}

TierStats QueryEngine::cache_stats() const { return cache_->stats(); }
TierStats QueryEngine::hnsw_stats() const { return hnsw_->stats(); }
TierStats QueryEngine::store_stats() const { return store_->stats(); }

}  // namespace memhier
