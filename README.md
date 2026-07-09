# sqlite-mem-hier

**Embedded memory hierarchy for SQLite + vector search — all on the user's machine.**

`sqlite-mem-hier` is an open-source C++ SQLite extension that combines structured relational storage, semantic vector search, and full-text search into a single local database file. It is inspired by systems like [Headroom](https://github.com/chopratejas/headroom) (hierarchical AI memory) and vector extensions like [sqlite-vec](https://github.com/asg017/sqlite-vec), [sqlite-vector](https://github.com/sqliteai/sqlite-vector), and [vectorlite](https://github.com/1yefuwang1/vectorlite) — but unifies them behind one **tiered memory hierarchy** optimized for edge / on-device AI workloads.

No external services. No cloud. One `.db` file in the user's box.

## Why this exists

Most AI memory stacks today split concerns across multiple stores:

| Layer | Typical tool | Problem |
|-------|-------------|---------|
| Structured CRUD | SQLite | No vectors |
| Semantic search | Chroma / Qdrant / HNSW sidecar | Separate process, sync pain |
| Keyword search | Elasticsearch / separate FTS | Another dependency |
| Hot cache | Redis / in-process dict | Eviction not coordinated |

Headroom solves this elegantly in Python (SQLite + HNSW + FTS5). `sqlite-mem-hier` takes the same idea into **low-level C++** with explicit cache tiers, SIMD distance kernels, and a SQLite loadable extension so any language with a SQLite driver can use it.

## Architecture

```
┌─────────────────────────────────────────────────────────────┐
│                     memhier_search()                        │
│              unified query across all tiers                 │
└──────────────────────────┬──────────────────────────────────┘
                           │
     ┌─────────────────────┼─────────────────────┐
     ▼                     ▼                     ▼
┌─────────┐          ┌───────────┐         ┌──────────┐
│ L0 LRU  │          │ L1 HNSW   │         │ L2 SQLite│
│  Cache  │  miss →  │  Graph    │  miss → │  + BLOB  │
│  <1ms   │          │  ~1-5ms   │         │  + FTS5  │
└─────────┘          └───────────┘         └──────────┘
     │                     │                     │
     └─────────────────────┴─────────────────────┘
                           │
                    single .db file
```

### Memory tiers

| Tier | Name | Storage | Latency target | Purpose |
|------|------|---------|----------------|---------|
| **L0** | Hot cache | In-process LRU | <1 ms | Recently accessed / promoted memories |
| **L1** | Vector index | In-process HNSW graph | 1–5 ms | Approximate nearest-neighbor search |
| **L2** | Persistent store | SQLite tables + BLOB embeddings | 5–20 ms | Durable CRUD, scope filtering, versioning |
| **L3** | Full-text | SQLite FTS5 | 1–10 ms | Keyword / hybrid search |

### Hierarchical scopes (Headroom-compatible model)

Memories exist at four scope levels, narrowest wins on conflict:

```
USER  →  SESSION  →  AGENT  →  TURN
  │         │           │         │
  all      one         one       one
 sessions  session    agent     turn
```

Scope filters are **pushed down** to every tier so a `session_id` query never scans unrelated user data.

### Promotion & demotion

- **Promotion**: on cache hit or high `access_count`, memories move L2 → L1 → L0
- **Demotion**: LRU eviction drops L0 entries back to L1/L2 (data stays in SQLite)
- **Importance**: `importance >= threshold` triggers eager HNSW indexing

## Quick start

### Prerequisites

```bash
# Debian/Ubuntu
sudo apt install build-essential cmake libsqlite3-dev sqlite3

# macOS
brew install cmake sqlite
```

### Build

```bash
make              # builds libmemhier.a + memhier.so extension
make test         # runs unit tests
make example      # runs basic_search demo
```

Or with CMake:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
```

### Load the extension

```bash
sqlite3 memory.db
```

```sql
.load ./build/memhier

-- Initialize schema (creates memories table, FTS5, metadata)
SELECT memhier_init();

-- Store a memory with embedding
SELECT memhier_store(
  'user-1',           -- user_id
  NULL,               -- session_id (NULL = user scope)
  'Prefers Python',   -- content
  X'...',             -- embedding BLOB (float32[])
  0.8                 -- importance
);

-- Semantic search
SELECT memhier_search(
  'user-1',           -- user_id
  NULL,               -- session_id filter
  X'...',             -- query embedding
  10,                 -- top_k
  0.5                 -- min_similarity
);
```

## SQL functions

| Function | Description |
|----------|-------------|
| `memhier_init()` | Create schema (memories, FTS5, index metadata) |
| `memhier_store(user, session, content, embedding, importance)` | Insert/update memory |
| `memhier_search(user, session, query_vec, top_k, min_sim)` | Tiered semantic search |
| `memhier_search_text(user, session, query, top_k)` | FTS5 keyword search |
| `memhier_stats()` | JSON stats per tier (hits, size, latency) |
| `memhier_promote(memory_id)` | Force L2 → L1 → L0 promotion |

## Schema

See [`sql/schema.sql`](sql/schema.sql). Core table:

```sql
CREATE TABLE memories (
  id            TEXT PRIMARY KEY,
  user_id       TEXT NOT NULL,
  session_id    TEXT,
  agent_id      TEXT,
  turn_id       TEXT,
  content       TEXT NOT NULL,
  embedding     BLOB,          -- float32[dimension]
  importance    REAL DEFAULT 0.5,
  access_count  INTEGER DEFAULT 0,
  created_at    INTEGER NOT NULL,
  valid_until   INTEGER,       -- NULL = current (temporal versioning)
  metadata      TEXT           -- JSON
);
```

## Performance design choices

1. **SIMD distance kernels** — AVX2/FMA when available, scalar fallback otherwise (`src/simd_distance.cpp`)
2. **HNSW with incremental insert** — tuned for single-vector queries (like vectorlite), not batch Faiss workloads
3. **Predicate pushdown** — scope filters applied during HNSW traversal, not post-filter
4. **Zero-copy embedding reads** — SQLite BLOBs mapped directly into distance functions where safe
5. **Connection-local L0/L1** — hot tiers live in-process; L2 persists across restarts

## Comparison

| Feature | sqlite-mem-hier | Headroom | sqlite-vec | vectorlite |
|---------|----------------|----------|------------|------------|
| Language | C++ extension | Python | C extension | C++ extension |
| Memory hierarchy | Explicit L0–L3 | LRU cache + HNSW | Flat | In-memory HNSW only |
| Hierarchical scopes | Yes | Yes | No | No |
| Temporal versioning | Yes | Yes | No | No |
| FTS5 hybrid search | Yes | Yes | No | No |
| Single .db file | Yes | Yes | Yes | Index file separate |
| SIMD distances | Yes | Via numpy | Yes | Yes (Highway) |

## Project layout

```
sqlite-mem-hier/
├── include/memhier/     # Public C++ headers
├── src/                 # Core engine + SQLite extension
├── sql/                 # Schema DDL
├── examples/            # Usage demos
├── tests/               # Unit tests
├── CMakeLists.txt
└── Makefile
```

## Roadmap

- [ ] Quantized L3 tier (int8 / 1-bit TurboQuant-style scans)
- [ ] Graph relationships (entity refs, `sqlite-graph` integration)
- [ ] WASM build for browser / edge
- [ ] Python bindings via `apsw`
- [ ] Memory bubbling (auto-promote TURN → SESSION → USER)
- [ ] Benchmark suite vs sqlite-vec / vectorlite

## Contributing

Contributions welcome. See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

Apache 2.0 — see [LICENSE](LICENSE).
