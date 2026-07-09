```
     ███████╗ ██████╗ ██╗     ██╗████████╗███████╗
     ██╔════╝██╔═══██╗██║     ██║╚══██╔══╝██╔════╝
     ███████╗██║   ██║██║     ██║   ██║   █████╗  
     ╚════██║██║▄▄ ██║██║     ██║   ██║   ██╔══╝  
     ███████║╚██████╔╝███████╗██║   ██║   ███████╗
     ╚══════╝ ╚══▀▀═╝ ╚══════╝╚═╝   ╚═╝   ╚══════╝

     ███╗   ███╗███████╗███╗   ███╗      ██╗  ██╗██╗███████╗██████╗ 
     ████╗ ████║██╔════╝████╗ ████║      ██║  ██║██║██╔════╝██╔══██╗
     ██╔████╔██║█████╗  ██╔████╔██║█████╗███████║██║█████╗  ██████╔╝
     ██║╚██╔╝██║██╔══╝  ██║╚██╔╝██║╚════╝██╔══██║██║██╔══╝  ██╔══██╗
     ██║ ╚═╝ ██║███████╗██║ ╚═╝ ██║      ██║  ██║██║███████╗██║  ██║
     ╚═╝     ╚═╝╚══════╝╚═╝     ╚═╝      ╚═╝  ╚═╝╚═╝╚══════╝╚═╝  ╚═╝
```

<h1 align="center">sqlite-mem-hier</h1>

<p align="center">
  <strong>Local AI memory. One SQLite file. Four speed tiers.</strong>
</p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache%202.0-blue.svg" alt="License"></a>
  <a href="#"><img src="https://img.shields.io/badge/language-C%2B%2B17-red.svg" alt="C++17"></a>
  <a href="#"><img src="https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20%7C%20Windows-lightgrey.svg" alt="Platform"></a>
  <a href="#"><img src="https://img.shields.io/badge/SQLite-extension-green.svg" alt="SQLite Extension"></a>
</p>

<p align="center">
  <a href="#-what-is-this">What is this?</a> •
  <a href="#-quick-start">Quick Start</a> •
  <a href="#-how-it-works">How It Works</a> •
  <a href="#-sql-api">SQL API</a> •
  <a href="#-roadmap">Roadmap</a> •
  <a href="#-contributing">Contributing</a>
</p>

---

## 💡 What is this?

**sqlite-mem-hier** is an open-source C++ SQLite extension that gives your app a **fast, tiered memory system** — entirely on the user's machine.

Think of it as a brain-in-a-box for AI agents:

- 🧠 **Remember things** across conversations (preferences, facts, context)
- 🔍 **Search by meaning** using vector embeddings (semantic search)
- 📝 **Search by keywords** using full-text search (FTS5)
- ⚡ **Stay fast** with a built-in cache + vector index hierarchy
- 📦 **Stay simple** — everything lives in **one `.db` file**. No Redis. No Pinecone. No extra services.

Inspired by [Headroom](https://github.com/chopratejas/headroom)'s hierarchical memory model, but implemented as a **native SQLite extension** you can call from Python, Rust, Go, Node, or any language with a SQLite driver.

---

## 🤔 The problem

Most AI memory setups look like this today:

```
  Your App
     │
     ├── SQLite          → structured data, no vectors
     ├── Chroma/Qdrant   → vectors, separate process
     ├── Elasticsearch   → keyword search, another service
     └── Redis           → hot cache, yet another thing
```

Four systems. Four sync paths. Four things to deploy.

**sqlite-mem-hier** collapses that into one:

```
  Your App
     │
     └── sqlite-mem-hier  →  cache + vectors + FTS + storage
                                    │
                              memory.db
```

---

## ✨ Features

| | Feature | What it means for you |
|---|---------|----------------------|
| 🗂️ | **Tiered memory hierarchy** | Hot data in RAM, warm data in HNSW, everything durable in SQLite |
| 🎯 | **Hierarchical scopes** | Memories scoped to User → Session → Agent → Turn |
| 🕐 | **Temporal versioning** | Track when facts changed; query point-in-time state |
| 🔎 | **Hybrid search** | Semantic (vectors) + keyword (FTS5) in one query path |
| 🚀 | **SIMD distance kernels** | AVX2-accelerated vector math with scalar fallback |
| 🔌 | **Drop-in SQLite extension** | Load `memhier.so` and call SQL functions — done |
| 🏠 | **100% local / on-device** | Privacy-friendly, offline-first, edge-ready |

---

## 🚀 Quick Start

### 1. Install dependencies

```bash
# Debian / Ubuntu
sudo apt install build-essential cmake libsqlite3-dev sqlite3

# macOS
brew install cmake sqlite
```

> **No dev headers?** The Makefile auto-downloads the SQLite amalgamation into `vendor/`.

### 2. Build

```bash
git clone https://github.com/rahiakil/sqlite-mem-hier.git
cd sqlite-mem-hier

make              # → build/libmemhier.a + build/memhier.so
make test         # → run unit tests
make example      # → run end-to-end demo
```

Optional SIMD acceleration (requires AVX2 CPU):

```bash
make AVX2=1
```

### 3. Use it

```bash
sqlite3 my_memory.db
```

```sql
-- Load the extension
.load ./build/memhier

-- Set up tables (memories, FTS5, metadata)
SELECT memhier_init();

-- Save a memory
SELECT memhier_store(
  'user-1',              -- who
  NULL,                  -- session (NULL = user-level memory)
  'Prefers Python',      -- what to remember
  X'0000803f...',         -- embedding blob (float32[])
  0.9                    -- importance (0.0 – 1.0)
);

-- Search by meaning
SELECT memhier_search(
  'user-1',              -- filter by user
  NULL,                  -- filter by session
  X'0000803f...',         -- query embedding
  10,                    -- top K results
  0.5                    -- minimum similarity
);

-- Search by keyword
SELECT memhier_search_text('user-1', NULL, 'Python', 5);

-- See what's happening under the hood
SELECT memhier_stats();
```

---

## 🏗️ How It Works

### The memory pyramid

When you search, sqlite-mem-hier walks down a pyramid of speed tiers until it finds what you need:

```
                    ┌─────────────────────┐
                    │   memhier_search()  │
                    │   one function call │
                    └──────────┬──────────┘
                               │
           ┌───────────────────┼───────────────────┐
           ▼                   ▼                   ▼
    ┌─────────────┐    ┌─────────────┐    ┌─────────────┐
    │  L0  CACHE  │    │  L1  HNSW   │    │  L2 SQLITE  │
    │  ▓▓▓▓▓▓▓▓▓  │    │  ▒▒▒▒▒▒▒▒▒  │    │  ░░░░░░░░░  │
    │   < 1 ms    │───▶│  1–5 ms     │───▶│  5–20 ms    │
    │  LRU in RAM │miss│  ANN graph   │miss│  BLOB store │
    └─────────────┘    └─────────────┘    └──────┬──────┘
                                                  │
                                           ┌──────▼──────┐
                                           │  L3  FTS5   │
                                           │  keyword    │
                                           │  1–10 ms    │
                                           └─────────────┘
                                                  │
                                           ┌──────▼──────┐
                                           │  memory.db  │
                                           │  one file   │
                                           └─────────────┘
```

### Tier cheat sheet

| Tier | Nickname | Lives in | Speed | Holds |
|:----:|----------|----------|-------|-------|
| **L0** | 🔥 Hot cache | RAM (LRU) | < 1 ms | Recently touched memories |
| **L1** | 🕸️ Vector index | RAM (HNSW) | 1–5 ms | Embedding graph for ANN search |
| **L2** | 💾 Persistent store | `memory.db` | 5–20 ms | All memories + embeddings (BLOB) |
| **L3** | 📖 Full-text index | `memory.db` (FTS5) | 1–10 ms | Keyword search index |

**Promotion** — important or frequently accessed memories float up (L2 → L1 → L0).  
**Demotion** — LRU eviction drops cache entries, but data stays safe in SQLite.

### Memory scopes

Memories are organized like folders — from broadest to narrowest:

```
  USER ──────► SESSION ──────► AGENT ──────► TURN
   │              │               │              │
 persists      this chat       this bot       this one
 forever       only            only           message
```

A search with `session_id = 'abc'` only scans memories in that session — at every tier.

---

## 📖 SQL API

| Function | Arguments | Returns | Description |
|----------|-----------|---------|-------------|
| `memhier_init()` | — | `"ok"` | Create schema (run once per database) |
| `memhier_store()` | `user, session, content, embedding, importance` | memory ID | Save or update a memory |
| `memhier_search()` | `user, session, query_vec, top_k, min_sim` | JSON array | Semantic search across all tiers |
| `memhier_search_text()` | `user, session, query, top_k` | JSON array | Keyword search via FTS5 |
| `memhier_stats()` | — | JSON object | Per-tier hit counts, sizes, latency |
| `memhier_promote()` | `memory_id` | `"ok"` | Force-promote a memory to hotter tiers |

<details>
<summary><strong>Example <code>memhier_stats()</code> output</strong></summary>

```json
{
  "L0_cache":  { "hits": 42,  "size": 128 },
  "L1_hnsw":   { "hits": 310, "size": 5000, "avg_us": 2.1 },
  "L2_sqlite": { "hits": 18,  "avg_us": 12.4 }
}
```

</details>

---

## 🗄️ Schema

The core `memories` table (see [`sql/schema.sql`](sql/schema.sql) for the full DDL):

```sql
CREATE TABLE memories (
  id            TEXT PRIMARY KEY,
  user_id       TEXT NOT NULL,       -- always set
  session_id    TEXT,                -- optional scope
  agent_id      TEXT,                -- optional scope
  turn_id       TEXT,                -- optional scope
  content       TEXT NOT NULL,       -- human-readable memory
  embedding     BLOB,                -- float32[dim] vector
  importance    REAL DEFAULT 0.5,    -- 0.0 (low) to 1.0 (critical)
  access_count  INTEGER DEFAULT 0,   -- drives promotion
  created_at    INTEGER NOT NULL,
  valid_until   INTEGER,             -- NULL = current version
  metadata      TEXT DEFAULT '{}'    -- free-form JSON
);
```

---

## 📁 Project layout

```
sqlite-mem-hier/
│
├── include/memhier/        # Public C++ headers
│   ├── lru_cache.hpp     #   L0 tier
│   ├── hnsw_index.hpp    #   L1 tier
│   ├── memory_store.hpp  #   L2 tier
│   ├── query_engine.hpp  #   unified search
│   └── simd_distance.hpp #   vector math
│
├── src/
│   ├── extension/        # SQLite loadable module (memhier.so)
│   └── *.cpp             # Core engine implementation
│
├── sql/schema.sql        # Database DDL
├── examples/             # Runnable demos
├── tests/                # Unit tests (SIMD, cache, HNSW)
├── Makefile              # Primary build (also fetches SQLite if needed)
└── CMakeLists.txt        # Alternative CMake build
```

---

## ⚖️ How we compare

| | sqlite-mem-hier | [Headroom](https://github.com/chopratejas/headroom) | [sqlite-vec](https://github.com/asg017/sqlite-vec) | [vectorlite](https://github.com/1yefuwang1/vectorlite) |
|---|:---:|:---:|:---:|:---:|
| Language | C++ | Python | C | C++ |
| Memory hierarchy (L0–L3) | ✅ | partial | ❌ | partial |
| Hierarchical scopes | ✅ | ✅ | ❌ | ❌ |
| Temporal versioning | ✅ | ✅ | ❌ | ❌ |
| FTS5 keyword search | ✅ | ✅ | ❌ | ❌ |
| Single `.db` file | ✅ | ✅ | ✅ | ❌ (separate index file) |
| SIMD distances | ✅ | via numpy | ✅ | ✅ |

---

## 🛣️ Roadmap

- [ ] **Quantized L3 tier** — int8 / 1-bit scans for massive local memory sets
- [ ] **Memory bubbling** — auto-promote TURN → SESSION → USER
- [ ] **Graph relationships** — entity refs between memories
- [ ] **WASM build** — run in browser / edge workers
- [ ] **Python bindings** — `pip install sqlite-mem-hier` via `apsw`
- [ ] **Benchmark suite** — head-to-head vs sqlite-vec and vectorlite

Want to help? Pick an item and [open a PR](#-contributing)!

---

## 🤝 Contributing

We welcome contributions of all sizes — bug fixes, docs, benchmarks, new language bindings.

```bash
git clone https://github.com/rahiakil/sqlite-mem-hier.git
cd sqlite-mem-hier
make test    # make sure everything passes before you PR
```

See [CONTRIBUTING.md](CONTRIBUTING.md) for code style and PR guidelines.

---

## 📜 License

[Apache License 2.0](LICENSE) — free for personal and commercial use.

---

<p align="center">
  <sub>Built for developers who want AI memory that stays on the user's machine.</sub><br>
  <sub>No cloud required. No vendor lock-in. Just SQLite.</sub>
</p>
