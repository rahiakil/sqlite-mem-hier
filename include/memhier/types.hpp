#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace memhier {

enum class ScopeLevel : uint8_t {
  User = 0,
  Session = 1,
  Agent = 2,
  Turn = 3,
};

struct Scope {
  std::string user_id;
  std::string session_id;
  std::string agent_id;
  std::string turn_id;

  ScopeLevel level() const;
  bool matches(const Scope& filter) const;
};

struct MemoryRecord {
  std::string id;
  Scope scope;
  std::string content;
  std::vector<float> embedding;
  float importance = 0.5f;
  int access_count = 0;
  int64_t created_at = 0;
  int64_t valid_until = 0;  // 0 = current
  std::string metadata;
};

struct SearchResult {
  std::string id;
  std::string content;
  float similarity = 0.f;
  float distance = 0.f;
  ScopeLevel scope = ScopeLevel::User;
  int tier_hit = 2;  // 0=cache, 1=hnsw, 2=sqlite
};

struct TierStats {
  uint64_t hits = 0;
  uint64_t misses = 0;
  uint64_t size = 0;
  double avg_latency_us = 0.0;
};

struct EngineConfig {
  int vector_dim = 384;
  size_t cache_max_entries = 1000;
  size_t hnsw_max_elements = 100000;
  int hnsw_m = 16;
  int hnsw_ef_construction = 200;
  int hnsw_ef_search = 50;
  float promotion_importance = 0.7f;
};

}  // namespace memhier
