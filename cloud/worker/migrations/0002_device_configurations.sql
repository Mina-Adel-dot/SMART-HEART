CREATE TABLE IF NOT EXISTS device_configurations (
  device_id TEXT PRIMARY KEY REFERENCES devices(id) ON DELETE CASCADE,
  version INTEGER NOT NULL CHECK (version >= 1),
  schema_version INTEGER NOT NULL CHECK (schema_version = 1),
  config_json TEXT NOT NULL CHECK (length(config_json) BETWEEN 2 AND 8192),
  updated_at TEXT NOT NULL
);
