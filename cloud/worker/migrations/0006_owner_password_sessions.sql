CREATE TABLE IF NOT EXISTS owner_login_attempts (
  ip_hash TEXT PRIMARY KEY,
  window_started_at INTEGER NOT NULL,
  attempts INTEGER NOT NULL CHECK (attempts >= 0)
);

CREATE TABLE IF NOT EXISTS owner_credentials (
  owner_id INTEGER PRIMARY KEY REFERENCES owner_accounts(id) ON DELETE CASCADE,
  username TEXT NOT NULL UNIQUE,
  salt_hex TEXT NOT NULL CHECK (length(salt_hex) = 32),
  password_hash_hex TEXT NOT NULL CHECK (length(password_hash_hex) = 64),
  iterations INTEGER NOT NULL CHECK (iterations BETWEEN 50000 AND 500000),
  updated_at TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS owner_sessions (
  token_hash TEXT PRIMARY KEY,
  owner_id INTEGER NOT NULL REFERENCES owner_accounts(id) ON DELETE CASCADE,
  expires_at INTEGER NOT NULL,
  created_at TEXT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_owner_sessions_expiry ON owner_sessions(expires_at);

INSERT INTO owner_accounts (id, email, created_at)
VALUES (1, 'owner@smart-heart.local', datetime('now'))
ON CONFLICT(id) DO NOTHING;
