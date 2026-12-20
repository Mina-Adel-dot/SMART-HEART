CREATE TABLE IF NOT EXISTS time_capsules (
  capsule_id TEXT PRIMARY KEY,
  device_id TEXT NOT NULL REFERENCES devices(id) ON DELETE CASCADE,
  title TEXT NOT NULL CHECK (length(trim(title)) BETWEEN 1 AND 80),
  content TEXT NOT NULL CHECK (length(trim(content)) BETWEEN 1 AND 2000),
  unlock_at TEXT NOT NULL,
  created_at TEXT NOT NULL,
  status TEXT NOT NULL DEFAULT 'sealed' CHECK (status IN ('sealed', 'unlocked')),
  unlocked_at TEXT
);

CREATE INDEX IF NOT EXISTS idx_time_capsules_device_unlock
  ON time_capsules(device_id, unlock_at, created_at);
