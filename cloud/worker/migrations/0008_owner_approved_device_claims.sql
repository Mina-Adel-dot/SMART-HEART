CREATE TABLE IF NOT EXISTS device_claim_requests (
  request_id TEXT PRIMARY KEY CHECK (length(request_id) = 36),
  code_hash TEXT NOT NULL REFERENCES device_setup_claims(code_hash) ON DELETE CASCADE,
  poll_token_hash TEXT NOT NULL UNIQUE CHECK (length(poll_token_hash) = 64),
  comparison_phrase TEXT NOT NULL CHECK (length(comparison_phrase) BETWEEN 3 AND 40),
  status TEXT NOT NULL CHECK (status IN ('pending', 'approved', 'rejected', 'completed', 'expired')),
  created_at TEXT NOT NULL,
  expires_at INTEGER NOT NULL,
  approved_at TEXT,
  completed_at TEXT
);

CREATE UNIQUE INDEX IF NOT EXISTS idx_device_claim_requests_active_claim
  ON device_claim_requests(code_hash) WHERE status IN ('pending', 'approved');

CREATE INDEX IF NOT EXISTS idx_device_claim_requests_expiry
  ON device_claim_requests(status, expires_at);
