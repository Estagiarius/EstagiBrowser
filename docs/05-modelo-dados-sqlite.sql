-- Modelo de Dados SQLite (WAL) — EstagiBrowser
-- Fonte unica de verdade compilada para estagibrowser/core/SchemaSql.hpp

CREATE TABLE IF NOT EXISTS schema_meta (
    key TEXT PRIMARY KEY,
    value TEXT NOT NULL
);

INSERT OR IGNORE INTO schema_meta(key, value) VALUES ('schema_version', '1');

CREATE TABLE IF NOT EXISTS bookmark_folders (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    parent_id INTEGER REFERENCES bookmark_folders(id) ON DELETE CASCADE,
    name TEXT NOT NULL,
    sort_order INTEGER NOT NULL DEFAULT 0,
    created_at INTEGER NOT NULL
);

INSERT OR IGNORE INTO bookmark_folders(id, parent_id, name, sort_order, created_at)
VALUES (1, NULL, 'Favoritos', 0, 0);

CREATE TABLE IF NOT EXISTS bookmarks (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    folder_id INTEGER NOT NULL DEFAULT 1 REFERENCES bookmark_folders(id) ON DELETE CASCADE,
    title TEXT NOT NULL,
    url TEXT NOT NULL,
    is_pinned INTEGER NOT NULL DEFAULT 0,
    sort_order INTEGER NOT NULL DEFAULT 0,
    created_at INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_bookmarks_folder ON bookmarks(folder_id, sort_order);
CREATE INDEX IF NOT EXISTS idx_bookmarks_pinned ON bookmarks(is_pinned, sort_order);

CREATE TABLE IF NOT EXISTS history (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    url TEXT NOT NULL UNIQUE,
    title TEXT NOT NULL DEFAULT '',
    visit_count INTEGER NOT NULL DEFAULT 1,
    last_visited INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_history_visited ON history(last_visited DESC);
CREATE INDEX IF NOT EXISTS idx_history_title ON history(title);

CREATE TABLE IF NOT EXISTS downloads (
    id TEXT PRIMARY KEY,
    url TEXT NOT NULL,
    filename TEXT NOT NULL,
    target_path TEXT NOT NULL,
    mime_type TEXT NOT NULL DEFAULT 'application/octet-stream',
    total_bytes INTEGER NOT NULL DEFAULT 0,
    received_bytes INTEGER NOT NULL DEFAULT 0,
    status TEXT NOT NULL DEFAULT 'queued',
    error_message TEXT NOT NULL DEFAULT '',
    created_at INTEGER NOT NULL,
    updated_at INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_downloads_updated ON downloads(updated_at DESC);

CREATE TABLE IF NOT EXISTS tabs_session (
    id INTEGER PRIMARY KEY,
    url TEXT NOT NULL,
    title TEXT NOT NULL DEFAULT '',
    desktop_ua INTEGER NOT NULL DEFAULT 0,
    zoom_factor REAL NOT NULL DEFAULT 1.0,
    is_active INTEGER NOT NULL DEFAULT 0,
    sort_order INTEGER NOT NULL DEFAULT 0,
    updated_at INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS adblock_rules (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    pattern TEXT NOT NULL UNIQUE,
    is_exception INTEGER NOT NULL DEFAULT 0,
    enabled INTEGER NOT NULL DEFAULT 1,
    created_at INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS preferences (
    key TEXT PRIMARY KEY,
    value TEXT NOT NULL
);

INSERT OR IGNORE INTO preferences(key, value) VALUES
    ('search_engine', 'duckduckgo'),
    ('custom_search_url', 'https://duckduckgo.com/?q={query}'),
    ('default_desktop_ua', '0'),
    ('default_zoom', '1.0'),
    ('ram_soft_limit_mb', '560'),
    ('ram_hard_limit_mb', '680'),
    ('ram_hysteresis_target_mb', '520'),
    ('ram_emergency_limit_mb', '760'),
    ('max_live_tabs', '3'),
    ('adblock_enabled', '1'),
    ('graphics_mode', 'auto'),
    ('notify_downloads', '1'),
    ('retract_bars_on_scroll', '1');
