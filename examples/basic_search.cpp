// End-to-end demo: SQLite + tiered vector memory hierarchy
#include "memhier/query_engine.hpp"

#include <cstdio>
#include <sqlite3.h>
#include <vector>

static std::vector<float> make_vec(int seed, int dim) {
  std::vector<float> v(static_cast<size_t>(dim));
  for (int i = 0; i < dim; ++i) {
    v[static_cast<size_t>(i)] = static_cast<float>((seed + i) % 7) / 7.f;
  }
  return v;
}

int main() {
  sqlite3* db = nullptr;
  if (sqlite3_open(":memory:", &db) != SQLITE_OK) {
    std::fprintf(stderr, "sqlite open failed\n");
    return 1;
  }

  memhier::EngineConfig cfg;
  cfg.vector_dim = 8;
  cfg.cache_max_entries = 100;
  cfg.promotion_importance = 0.5f;

  memhier::QueryEngine engine(db, cfg);
  if (!engine.init()) {
    std::fprintf(stderr, "init failed\n");
    return 1;
  }

  memhier::Scope scope;
  scope.user_id = "demo-user";

  memhier::MemoryRecord r1;
  r1.id = "mem-python";
  r1.scope = scope;
  r1.content = "User prefers Python for backend work";
  r1.embedding = make_vec(1, cfg.vector_dim);
  r1.importance = 0.9f;

  memhier::MemoryRecord r2;
  r2.id = "mem-rust";
  r2.scope = scope;
  r2.content = "User likes Rust for systems programming";
  r2.embedding = make_vec(50, cfg.vector_dim);
  r2.importance = 0.8f;

  engine.store(r1);
  engine.store(r2);

  auto query = make_vec(1, cfg.vector_dim);
  auto results = engine.search(query.data(), 2, scope, 0.f);

  std::printf("=== memhier basic_search ===\n");
  std::printf("Stored 2 memories, searched with query similar to Python pref\n");
  for (const auto& r : results) {
    std::printf("  [%s] sim=%.3f tier=L%d: %s\n", r.id.c_str(), r.similarity, r.tier_hit,
                r.content.c_str());
  }

  auto text_results = engine.search_text("Python", 5, scope);
  std::printf("\nFTS search 'Python': %zu hits\n", text_results.size());
  for (const auto& r : text_results) {
    std::printf("  %s: %s\n", r.id.c_str(), r.content.c_str());
  }

  auto cs = engine.cache_stats();
  auto hs = engine.hnsw_stats();
  auto ss = engine.store_stats();
  std::printf("\nTier stats: L0 hits=%lu size=%lu | L1 hits=%lu size=%lu | L2 hits=%lu\n",
              cs.hits, cs.size, hs.hits, hs.size, ss.hits);

  sqlite3_close(db);
  return results.empty() ? 1 : 0;
}
