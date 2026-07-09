#pragma once

#include "memhier/types.hpp"

#include <sqlite3.h>

#include <optional>
#include <string>
#include <vector>

namespace memhier {

// L2 persistent SQLite-backed memory store.
class MemoryStore {
 public:
  explicit MemoryStore(sqlite3* db);

  bool init_schema();
  bool save(const MemoryRecord& record);
  std::optional<MemoryRecord> get(const std::string& id);
  std::vector<SearchResult> brute_force_search(const float* query, int top_k,
                                               const Scope& filter,
                                               float min_similarity);
  std::vector<SearchResult> fts_search(const std::string& query_text, int top_k,
                                       const Scope& filter);
  void increment_access(const std::string& id);
  TierStats stats() const;

 private:
  sqlite3* db_;
  mutable TierStats stats_;
  int vector_dim_ = 384;

  static std::vector<float> blob_to_floats(const void* blob, int bytes);
  static Scope scope_from_row(sqlite3_stmt* stmt);
};

}  // namespace memhier
