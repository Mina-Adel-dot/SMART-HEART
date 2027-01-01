CREATE TABLE IF NOT EXISTS device_setup_claims (
  code_hash TEXT PRIMARY KEY CHECK (length(code_hash) = 64),
  device_id TEXT NOT NULL UNIQUE CHECK (length(device_id) BETWEEN 1 AND 64),
  owner_id INTEGER NOT NULL REFERENCES owner_accounts(id) ON DELETE CASCADE,
  display_name TEXT NOT NULL CHECK (length(trim(display_name)) BETWEEN 1 AND 80),
  created_at TEXT NOT NULL,
  expires_at INTEGER NOT NULL,
  redeemed_at TEXT
);

CREATE INDEX IF NOT EXISTS idx_device_setup_claims_owner_expiry
  ON device_setup_claims(owner_id, expires_at);

CREATE TABLE IF NOT EXISTS device_claim_attempts (
  ip_hash TEXT PRIMARY KEY CHECK (length(ip_hash) = 64),
  window_started_at INTEGER NOT NULL,
  attempts INTEGER NOT NULL CHECK (attempts >= 0)
);
