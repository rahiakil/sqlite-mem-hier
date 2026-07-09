-- sqlite-mem-hier schema
-- Hierarchical memory store with FTS5 and temporal versioning

PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS memories (
  id            TEXT PRIMARY KEY,
  user_id       TEXT NOT NULL,
  session_id    TEXT,
  agent_id      TEXT,
  turn_id       TEXT,
  content       TEXT NOT NULL,
  embedding     BLOB,
  importance    REAL NOT NULL DEFAULT 0.5,
  access_count  INTEGER NOT NULL DEFAULT 0,
  created_at    INTEGER NOT NULL,
  valid_until   INTEGER,
  metadata      TEXT NOT NULL DEFAULT '{}'
);

CREATE INDEX IF NOT EXISTS idx_memories_user ON memories(user_id);
CREATE INDEX IF NOT EXISTS idx_memories_session ON memories(user_id, session_id);
CREATE INDEX IF NOT EXISTS idx_memories_scope ON memories(user_id, session_id, agent_id, turn_id);
CREATE INDEX IF NOT EXISTS idx_memories_current ON memories(user_id) WHERE valid_until IS NULL;

-- Full-text search (L3 keyword tier)
CREATE VIRTUAL TABLE IF NOT EXISTS memories_fts USING fts5(
  content,
  content='memories',
  content_rowid='rowid',
  tokenize='porter unicode61'
);

-- Triggers to keep FTS in sync
CREATE TRIGGER IF NOT EXISTS memories_ai AFTER INSERT ON memories BEGIN
  INSERT INTO memories_fts(rowid, content) VALUES (new.rowid, new.content);
END;

CREATE TRIGGER IF NOT EXISTS memories_ad AFTER DELETE ON memories BEGIN
  INSERT INTO memories_fts(memories_fts, rowid, content) VALUES('delete', old.rowid, old.content);
END;

CREATE TRIGGER IF NOT EXISTS memories_au AFTER UPDATE ON memories BEGIN
  INSERT INTO memories_fts(memories_fts, rowid, content) VALUES('delete', old.rowid, old.content);
  INSERT INTO memories_fts(rowid, content) VALUES (new.rowid, new.content);
END;

-- Engine metadata
CREATE TABLE IF NOT EXISTS memhier_meta (
  key   TEXT PRIMARY KEY,
  value TEXT NOT NULL
);

INSERT OR IGNORE INTO memhier_meta(key, value) VALUES ('schema_version', '1');
INSERT OR IGNORE INTO memhier_meta(key, value) VALUES ('vector_dim', '384');
