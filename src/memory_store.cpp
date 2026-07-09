#include "memhier/memory_store.hpp"
#include "memhier/simd_distance.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <sstream>

namespace memhier {

namespace {

std::string read_file(const char* path) {
  std::ifstream in(path);
  if (!in) return {};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

int64_t now_unix() {
  return static_cast<int64_t>(
      std::chrono::duration_cast<std::chrono::seconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count());
}

}  // namespace

MemoryStore::MemoryStore(sqlite3* db) : db_(db) {}

bool MemoryStore::init_schema() {
  std::string ddl = read_file("sql/schema.sql");
  if (ddl.empty()) {
    ddl = R"(
CREATE TABLE IF NOT EXISTS memories (
  id TEXT PRIMARY KEY, user_id TEXT NOT NULL, session_id TEXT,
  agent_id TEXT, turn_id TEXT, content TEXT NOT NULL, embedding BLOB,
  importance REAL NOT NULL DEFAULT 0.5, access_count INTEGER NOT NULL DEFAULT 0,
  created_at INTEGER NOT NULL, valid_until INTEGER, metadata TEXT NOT NULL DEFAULT '{}'
);
CREATE INDEX IF NOT EXISTS idx_memories_user ON memories(user_id);
CREATE VIRTUAL TABLE IF NOT EXISTS memories_fts USING fts5(content, content='memories', content_rowid='rowid');
)";
  }
  char* err = nullptr;
  int rc = sqlite3_exec(db_, ddl.c_str(), nullptr, nullptr, &err);
  if (rc != SQLITE_OK) {
    if (err) sqlite3_free(err);
    return false;
  }
  return true;
}

std::vector<float> MemoryStore::blob_to_floats(const void* blob, int bytes) {
  if (!blob || bytes <= 0) return {};
  size_t n = static_cast<size_t>(bytes) / sizeof(float);
  std::vector<float> out(n);
  std::memcpy(out.data(), blob, static_cast<size_t>(bytes));
  return out;
}

Scope MemoryStore::scope_from_row(sqlite3_stmt* stmt) {
  Scope s;
  const unsigned char* u = sqlite3_column_text(stmt, 1);
  s.user_id = u ? reinterpret_cast<const char*>(u) : "";
  u = sqlite3_column_text(stmt, 2);
  s.session_id = u ? reinterpret_cast<const char*>(u) : "";
  u = sqlite3_column_text(stmt, 3);
  s.agent_id = u ? reinterpret_cast<const char*>(u) : "";
  u = sqlite3_column_text(stmt, 4);
  s.turn_id = u ? reinterpret_cast<const char*>(u) : "";
  return s;
}

bool MemoryStore::save(const MemoryRecord& record) {
  const char* sql = R"(
    INSERT INTO memories(id, user_id, session_id, agent_id, turn_id, content,
      embedding, importance, access_count, created_at, valid_until, metadata)
    VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
    ON CONFLICT(id) DO UPDATE SET
      content=excluded.content, embedding=excluded.embedding,
      importance=excluded.importance, access_count=excluded.access_count,
      valid_until=excluded.valid_until, metadata=excluded.metadata
  )";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

  sqlite3_bind_text(stmt, 1, record.id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, record.scope.user_id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 3, record.scope.session_id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 4, record.scope.agent_id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 5, record.scope.turn_id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 6, record.content.c_str(), -1, SQLITE_TRANSIENT);
  if (!record.embedding.empty()) {
    sqlite3_bind_blob(stmt, 7, record.embedding.data(),
                      static_cast<int>(record.embedding.size() * sizeof(float)),
                      SQLITE_TRANSIENT);
  } else {
    sqlite3_bind_null(stmt, 7);
  }
  sqlite3_bind_double(stmt, 8, record.importance);
  sqlite3_bind_int(stmt, 9, record.access_count);
  sqlite3_bind_int64(stmt, 10, record.created_at ? record.created_at : now_unix());
  if (record.valid_until) {
    sqlite3_bind_int64(stmt, 11, record.valid_until);
  } else {
    sqlite3_bind_null(stmt, 11);
  }
  sqlite3_bind_text(stmt, 12, record.metadata.c_str(), -1, SQLITE_TRANSIENT);

  bool ok = sqlite3_step(stmt) == SQLITE_DONE;
  sqlite3_finalize(stmt);
  return ok;
}

std::optional<MemoryRecord> MemoryStore::get(const std::string& id) {
  const char* sql = "SELECT id, user_id, session_id, agent_id, turn_id, content, "
                    "embedding, importance, access_count, created_at, valid_until, metadata "
                    "FROM memories WHERE id = ? AND valid_until IS NULL";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return std::nullopt;
  sqlite3_bind_text(stmt, 1, id.c_str(), -1, SQLITE_TRANSIENT);
  if (sqlite3_step(stmt) != SQLITE_ROW) {
    sqlite3_finalize(stmt);
    return std::nullopt;
  }
  MemoryRecord r;
  r.id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
  r.scope = scope_from_row(stmt);
  r.content = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5));
  r.embedding = blob_to_floats(sqlite3_column_blob(stmt, 6), sqlite3_column_bytes(stmt, 6));
  r.importance = static_cast<float>(sqlite3_column_double(stmt, 7));
  r.access_count = sqlite3_column_int(stmt, 8);
  r.created_at = sqlite3_column_int64(stmt, 9);
  r.valid_until = sqlite3_column_int64(stmt, 10);
  const unsigned char* meta = sqlite3_column_text(stmt, 11);
  r.metadata = meta ? reinterpret_cast<const char*>(meta) : "{}";
  sqlite3_finalize(stmt);
  return r;
}

std::vector<SearchResult> MemoryStore::brute_force_search(const float* query, int top_k,
                                                          const Scope& filter,
                                                          float min_similarity) {
  auto t0 = std::chrono::steady_clock::now();
  std::ostringstream sql;
  sql << "SELECT id, user_id, session_id, agent_id, turn_id, content, embedding "
      << "FROM memories WHERE valid_until IS NULL";
  if (!filter.user_id.empty()) sql << " AND user_id = ?";
  if (!filter.session_id.empty()) sql << " AND session_id = ?";
  if (!filter.agent_id.empty()) sql << " AND agent_id = ?";
  if (!filter.turn_id.empty()) sql << " AND turn_id = ?";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_, sql.str().c_str(), -1, &stmt, nullptr) != SQLITE_OK) return {};

  int bind = 1;
  if (!filter.user_id.empty())
    sqlite3_bind_text(stmt, bind++, filter.user_id.c_str(), -1, SQLITE_TRANSIENT);
  if (!filter.session_id.empty())
    sqlite3_bind_text(stmt, bind++, filter.session_id.c_str(), -1, SQLITE_TRANSIENT);
  if (!filter.agent_id.empty())
    sqlite3_bind_text(stmt, bind++, filter.agent_id.c_str(), -1, SQLITE_TRANSIENT);
  if (!filter.turn_id.empty())
    sqlite3_bind_text(stmt, bind++, filter.turn_id.c_str(), -1, SQLITE_TRANSIENT);

  struct Candidate {
    float sim;
    SearchResult result;
  };
  std::vector<Candidate> cands;

  while (sqlite3_step(stmt) == SQLITE_ROW) {
    auto emb = blob_to_floats(sqlite3_column_blob(stmt, 6), sqlite3_column_bytes(stmt, 6));
    if (emb.empty() || static_cast<int>(emb.size()) != vector_dim_) continue;
    float d = l2_squared(query, emb.data(), emb.size());
    float sim = distance_to_similarity(d, emb.size());
    if (sim < min_similarity) continue;
    SearchResult r;
    r.id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
    r.content = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5));
    r.similarity = sim;
    r.distance = d;
    r.scope = scope_from_row(stmt).level();
    r.tier_hit = 2;
    cands.push_back({sim, std::move(r)});
  }
  sqlite3_finalize(stmt);

  std::sort(cands.begin(), cands.end(),
            [](const Candidate& a, const Candidate& b) { return a.sim > b.sim; });
  if (static_cast<int>(cands.size()) > top_k) cands.resize(static_cast<size_t>(top_k));

  std::vector<SearchResult> out;
  out.reserve(cands.size());
  for (auto& c : cands) out.push_back(std::move(c.result));

  auto t1 = std::chrono::steady_clock::now();
  stats_.hits++;
  stats_.avg_latency_us = std::chrono::duration<double, std::micro>(t1 - t0).count();
  return out;
}

std::vector<SearchResult> MemoryStore::fts_search(const std::string& query_text, int top_k,
                                                  const Scope& filter) {
  std::ostringstream sql;
  sql << "SELECT m.id, m.content FROM memories_fts f "
      << "JOIN memories m ON m.rowid = f.rowid "
      << "WHERE memories_fts MATCH ? AND m.valid_until IS NULL";
  if (!filter.user_id.empty()) sql << " AND m.user_id = ?";
  if (!filter.session_id.empty()) sql << " AND m.session_id = ?";
  sql << " LIMIT ?";

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_, sql.str().c_str(), -1, &stmt, nullptr) != SQLITE_OK) return {};

  int bind = 1;
  sqlite3_bind_text(stmt, bind++, query_text.c_str(), -1, SQLITE_TRANSIENT);
  if (!filter.user_id.empty())
    sqlite3_bind_text(stmt, bind++, filter.user_id.c_str(), -1, SQLITE_TRANSIENT);
  if (!filter.session_id.empty())
    sqlite3_bind_text(stmt, bind++, filter.session_id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, bind++, top_k);

  std::vector<SearchResult> out;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    SearchResult r;
    r.id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
    r.content = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
    r.similarity = 1.f;
    r.tier_hit = 3;
    out.push_back(std::move(r));
  }
  sqlite3_finalize(stmt);
  return out;
}

void MemoryStore::increment_access(const std::string& id) {
  const char* sql = "UPDATE memories SET access_count = access_count + 1 WHERE id = ?";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return;
  sqlite3_bind_text(stmt, 1, id.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_step(stmt);
  sqlite3_finalize(stmt);
}

TierStats MemoryStore::stats() const { return stats_; }

}  // namespace memhier
