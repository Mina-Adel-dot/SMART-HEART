import { env } from "cloudflare:test";
import { beforeAll } from "vitest";

// Keep this local D1 test schema aligned with migrations/0001_owner_identity.sql.
beforeAll(async () => {
  await env.DB.prepare(`
    CREATE TABLE IF NOT EXISTS owner_accounts (
      id INTEGER PRIMARY KEY CHECK (id = 1),
      email TEXT NOT NULL UNIQUE CHECK (
        email = lower(email) AND email = trim(email) AND length(email) BETWEEN 3 AND 254
      ),
      created_at TEXT NOT NULL
    )
  `).run();
  await env.DB.prepare(`
    CREATE TABLE IF NOT EXISTS devices (
      id TEXT PRIMARY KEY CHECK (length(id) BETWEEN 1 AND 64),
      owner_id INTEGER NOT NULL REFERENCES owner_accounts(id) ON DELETE CASCADE,
      display_name TEXT NOT NULL CHECK (length(trim(display_name)) BETWEEN 1 AND 80),
      credential_hash TEXT NOT NULL CHECK (length(credential_hash) = 64),
      credential_version INTEGER NOT NULL DEFAULT 1 CHECK (credential_version >= 1),
      created_at TEXT NOT NULL,
      last_seen_at TEXT,
      revoked_at TEXT
    )
  `).run();
  await env.DB.prepare(`
    CREATE INDEX IF NOT EXISTS idx_devices_owner_active
      ON devices(owner_id, created_at) WHERE revoked_at IS NULL
  `).run();
  await env.DB.prepare(`
    CREATE TABLE IF NOT EXISTS device_configurations (
      device_id TEXT PRIMARY KEY REFERENCES devices(id) ON DELETE CASCADE,
      version INTEGER NOT NULL CHECK (version >= 1),
      schema_version INTEGER NOT NULL CHECK (schema_version = 1),
      config_json TEXT NOT NULL CHECK (length(config_json) BETWEEN 2 AND 8192),
      updated_at TEXT NOT NULL,
      last_ack_version INTEGER NOT NULL DEFAULT 0 CHECK (last_ack_version >= 0),
      last_ack_status TEXT NOT NULL DEFAULT 'pending' CHECK (last_ack_status IN ('pending', 'applied', 'rejected')),
      last_ack_at TEXT,
      last_ack_error TEXT
    )
  `).run();
});

  await env.DB.prepare(`
    CREATE TABLE IF NOT EXISTS time_capsules (
      capsule_id TEXT PRIMARY KEY,
      device_id TEXT NOT NULL REFERENCES devices(id) ON DELETE CASCADE,
      title TEXT NOT NULL CHECK (length(trim(title)) BETWEEN 1 AND 80),
      content TEXT NOT NULL CHECK (length(trim(content)) BETWEEN 1 AND 2000),
      unlock_at TEXT NOT NULL,
      created_at TEXT NOT NULL,
      status TEXT NOT NULL DEFAULT 'sealed' CHECK (status IN ('sealed', 'unlocked')),
      unlocked_at TEXT
    )
  `).run();
