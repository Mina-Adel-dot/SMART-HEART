-- Private owner/device image metadata. The R2 bucket remains private.
CREATE TABLE IF NOT EXISTS device_media (
  media_id TEXT PRIMARY KEY,
  device_id TEXT NOT NULL REFERENCES devices(id) ON DELETE CASCADE,
  owner_id INTEGER NOT NULL REFERENCES owner_accounts(id),
  object_key TEXT NOT NULL UNIQUE,
  mime_type TEXT NOT NULL CHECK (mime_type = 'image/jpeg'),
  size_bytes INTEGER NOT NULL CHECK (size_bytes BETWEEN 4 AND 10485760),
  width INTEGER NOT NULL CHECK (width BETWEEN 1 AND 4096),
  height INTEGER NOT NULL CHECK (height BETWEEN 1 AND 4096),
  sha256 TEXT NOT NULL CHECK (length(sha256) = 64),
  created_at TEXT NOT NULL,
  state TEXT NOT NULL DEFAULT 'uploaded'
    CHECK (state IN ('uploaded', 'queued', 'downloading', 'stored', 'displayed', 'failed')),
  last_error_code TEXT,
  stored_at TEXT,
  displayed_at TEXT,
  deleted_at TEXT
);

CREATE INDEX IF NOT EXISTS idx_device_media_timeline
ON device_media(device_id, created_at DESC);

CREATE INDEX IF NOT EXISTS idx_device_media_state
ON device_media(device_id, state);
