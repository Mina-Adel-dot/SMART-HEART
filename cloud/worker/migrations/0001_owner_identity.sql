-- SMART HEART D1: single-owner identity and device registry.
-- This migration intentionally does not create a default owner or device.
-- The first owner is created only through the protected bootstrap flow.

PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS owner_accounts (
  id INTEGER PRIMARY KEY CHECK (id = 1),
  email TEXT NOT NULL UNIQUE
    CHECK (email = lower(email) AND email = trim(email) AND length(email) BETWEEN 3 AND 254),
  password_hash TEXT NOT NULL CHECK (length(password_hash) > 0),
  password_salt TEXT NOT NULL CHECK (length(password_salt) > 0),
  password_algorithm TEXT NOT NULL CHECK (length(password_algorithm) BETWEEN 3 AND 64),
  status TEXT NOT NULL DEFAULT 'active'
    CHECK (status IN ('active', 'disabled')),
  created_at TEXT NOT NULL,
  updated_at TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS owner_sessions (
  id TEXT PRIMARY KEY,
  owner_id INTEGER NOT NULL
    REFERENCES owner_accounts(id) ON DELETE CASCADE,
  token_hash TEXT NOT NULL UNIQUE
    CHECK (length(token_hash) = 64),
  created_at TEXT NOT NULL,
  expires_at TEXT NOT NULL,
  last_seen_at TEXT NOT NULL,
  revoked_at TEXT,
  CHECK (expires_at > created_at)
);

CREATE INDEX IF NOT EXISTS idx_owner_sessions_owner_active
  ON owner_sessions(owner_id, expires_at)
  WHERE revoked_at IS NULL;

CREATE TABLE IF NOT EXISTS devices (
  id TEXT PRIMARY KEY
    CHECK (length(id) BETWEEN 1 AND 64),
  owner_id INTEGER NOT NULL
    REFERENCES owner_accounts(id) ON DELETE CASCADE,
  display_name TEXT NOT NULL
    CHECK (length(trim(display_name)) BETWEEN 1 AND 80),
  credential_hash TEXT NOT NULL
    CHECK (length(credential_hash) = 64),
  credential_version INTEGER NOT NULL DEFAULT 1
    CHECK (credential_version >= 1),
  created_at TEXT NOT NULL,
  last_seen_at TEXT,
  revoked_at TEXT
);

CREATE INDEX IF NOT EXISTS idx_devices_owner_active
  ON devices(owner_id, created_at)
  WHERE revoked_at IS NULL;
