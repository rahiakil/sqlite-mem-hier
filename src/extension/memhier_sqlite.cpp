// SQLite loadable extension for sqlite-mem-hier.
// Exposes memhier_init, memhier_store, memhier_search, memhier_search_text, memhier_stats.

#include "memhier/query_engine.hpp"

#include <sqlite3ext.h>

#include <cstring>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

SQLITE_EXTENSION_INIT1

namespace {

struct DbState {
  std::unique_ptr<memhier::QueryEngine> engine;
};

DbState* state_from_ctx(sqlite3_context* ctx) {
  return static_cast<DbState*>(sqlite3_user_data(ctx));
}

std::vector<float> blob_to_vec(const void* blob, int bytes) {
  if (!blob || bytes <= 0) return {};
  size_t n = static_cast<size_t>(bytes) / sizeof(float);
  std::vector<float> v(n);
  std::memcpy(v.data(), blob, static_cast<size_t>(bytes));
  return v;
}

void fn_init(sqlite3_context* ctx, int, sqlite3_value**) {
  auto* st = state_from_ctx(ctx);
  if (!st || !st->engine) {
    sqlite3_result_error(ctx, "memhier not initialized", -1);
    return;
  }
  if (st->engine->init()) {
    sqlite3_result_text(ctx, "ok", -1, SQLITE_TRANSIENT);
  } else {
    sqlite3_result_error(ctx, "schema init failed", -1);
  }
}

void fn_store(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
  if (argc < 5) {
    sqlite3_result_error(ctx, "memhier_store(user, session, content, embedding, importance)", -1);
    return;
  }
  auto* st = state_from_ctx(ctx);
  if (!st || !st->engine) {
    sqlite3_result_error(ctx, "memhier not initialized", -1);
    return;
  }

  memhier::MemoryRecord rec;
  rec.scope.user_id = reinterpret_cast<const char*>(sqlite3_value_text(argv[0]));
  if (sqlite3_value_type(argv[1]) != SQLITE_NULL) {
    rec.scope.session_id = reinterpret_cast<const char*>(sqlite3_value_text(argv[1]));
  }
  rec.content = reinterpret_cast<const char*>(sqlite3_value_text(argv[2]));
  rec.embedding = blob_to_vec(sqlite3_value_blob(argv[3]), sqlite3_value_bytes(argv[3]));
  rec.importance = static_cast<float>(sqlite3_value_double(argv[4]));

  rec.id = "mem-" + std::to_string(std::hash<std::string>{}(rec.scope.user_id + rec.content));
  std::string saved_id = rec.id;

  if (st->engine->store(std::move(rec))) {
    sqlite3_result_text(ctx, saved_id.c_str(), -1, SQLITE_TRANSIENT);
  } else {
    sqlite3_result_error(ctx, "store failed", -1);
  }
}

void fn_search(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
  if (argc < 5) {
    sqlite3_result_error(ctx, "memhier_search(user, session, query_vec, top_k, min_sim)", -1);
    return;
  }
  auto* st = state_from_ctx(ctx);
  if (!st || !st->engine) {
    sqlite3_result_error(ctx, "memhier not initialized", -1);
    return;
  }

  memhier::Scope filter;
  filter.user_id = reinterpret_cast<const char*>(sqlite3_value_text(argv[0]));
  if (sqlite3_value_type(argv[1]) != SQLITE_NULL) {
    filter.session_id = reinterpret_cast<const char*>(sqlite3_value_text(argv[1]));
  }
  const void* blob = sqlite3_value_blob(argv[2]);
  int bytes = sqlite3_value_bytes(argv[2]);
  auto qvec = blob_to_vec(blob, bytes);
  if (qvec.empty()) {
    sqlite3_result_error(ctx, "empty query vector", -1);
    return;
  }
  int top_k = sqlite3_value_int(argv[3]);
  float min_sim = static_cast<float>(sqlite3_value_double(argv[4]));

  auto results = st->engine->search(qvec.data(), top_k, filter, min_sim);

  std::ostringstream json;
  json << "[";
  for (size_t i = 0; i < results.size(); ++i) {
    if (i) json << ",";
    json << "{\"id\":\"" << results[i].id << "\",\"content\":\"" << results[i].content
         << "\",\"similarity\":" << results[i].similarity << ",\"tier\":" << results[i].tier_hit
         << "}";
  }
  json << "]";
  sqlite3_result_text(ctx, json.str().c_str(), -1, SQLITE_TRANSIENT);
}

void fn_search_text(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
  if (argc < 4) {
    sqlite3_result_error(ctx, "memhier_search_text(user, session, query, top_k)", -1);
    return;
  }
  auto* st = state_from_ctx(ctx);
  if (!st || !st->engine) {
    sqlite3_result_error(ctx, "memhier not initialized", -1);
    return;
  }
  memhier::Scope filter;
  filter.user_id = reinterpret_cast<const char*>(sqlite3_value_text(argv[0]));
  if (sqlite3_value_type(argv[1]) != SQLITE_NULL) {
    filter.session_id = reinterpret_cast<const char*>(sqlite3_value_text(argv[1]));
  }
  std::string query = reinterpret_cast<const char*>(sqlite3_value_text(argv[2]));
  int top_k = sqlite3_value_int(argv[3]);
  auto results = st->engine->search_text(query, top_k, filter);

  std::ostringstream json;
  json << "[";
  for (size_t i = 0; i < results.size(); ++i) {
    if (i) json << ",";
    json << "{\"id\":\"" << results[i].id << "\",\"content\":\"" << results[i].content << "\"}";
  }
  json << "]";
  sqlite3_result_text(ctx, json.str().c_str(), -1, SQLITE_TRANSIENT);
}

void fn_stats(sqlite3_context* ctx, int, sqlite3_value**) {
  auto* st = state_from_ctx(ctx);
  if (!st || !st->engine) {
    sqlite3_result_error(ctx, "memhier not initialized", -1);
    return;
  }
  auto c = st->engine->cache_stats();
  auto h = st->engine->hnsw_stats();
  auto s = st->engine->store_stats();
  std::ostringstream json;
  json << "{\"L0_cache\":{\"hits\":" << c.hits << ",\"size\":" << c.size << "},"
       << "\"L1_hnsw\":{\"hits\":" << h.hits << ",\"size\":" << h.size
       << ",\"avg_us\":" << h.avg_latency_us << "},"
       << "\"L2_sqlite\":{\"hits\":" << s.hits << ",\"avg_us\":" << s.avg_latency_us << "}}";
  sqlite3_result_text(ctx, json.str().c_str(), -1, SQLITE_TRANSIENT);
}

void fn_promote(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
  if (argc < 1) {
    sqlite3_result_error(ctx, "memhier_promote(memory_id)", -1);
    return;
  }
  auto* st = state_from_ctx(ctx);
  if (!st || !st->engine) {
    sqlite3_result_error(ctx, "memhier not initialized", -1);
    return;
  }
  std::string id = reinterpret_cast<const char*>(sqlite3_value_text(argv[0]));
  st->engine->promote(id);
  sqlite3_result_text(ctx, "ok", -1, SQLITE_TRANSIENT);
}

void destroy_state(void* p) { delete static_cast<DbState*>(p); }

}  // namespace

extern "C" {

#ifdef _WIN32
__declspec(dllexport)
#endif
    int sqlite3_memhier_init(sqlite3* db, char** pzErrMsg, const sqlite3_api_routines* pApi) {
  SQLITE_EXTENSION_INIT2(pApi);
  (void)pzErrMsg;

  auto* state = new DbState();
  memhier::EngineConfig cfg;
  state->engine = std::make_unique<memhier::QueryEngine>(db, cfg);

  sqlite3_create_function_v2(db, "memhier_init", 0, SQLITE_UTF8, state, fn_init, nullptr, nullptr,
                             destroy_state);
  sqlite3_create_function(db, "memhier_store", 5, SQLITE_UTF8, state, fn_store, nullptr, nullptr);
  sqlite3_create_function(db, "memhier_search", 5, SQLITE_UTF8, state, fn_search, nullptr, nullptr);
  sqlite3_create_function(db, "memhier_search_text", 4, SQLITE_UTF8, state, fn_search_text,
                          nullptr, nullptr);
  sqlite3_create_function(db, "memhier_stats", 0, SQLITE_UTF8, state, fn_stats, nullptr, nullptr);
  sqlite3_create_function(db, "memhier_promote", 1, SQLITE_UTF8, state, fn_promote, nullptr,
                          nullptr);

  return SQLITE_OK;
}

}  // extern "C"
