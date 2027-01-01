import { env } from "cloudflare:test";
import { beforeAll, vi } from "vitest";

// Keep the local D1 test schema aligned with the Worker migrations.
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
    CREATE TABLE IF NOT EXISTS owner_credentials (
      owner_id INTEGER PRIMARY KEY REFERENCES owner_accounts(id) ON DELETE CASCADE,
      username TEXT NOT NULL UNIQUE,
      salt_hex TEXT NOT NULL CHECK (length(salt_hex) = 32),
      password_hash_hex TEXT NOT NULL CHECK (length(password_hash_hex) = 64),
      iterations INTEGER NOT NULL CHECK (iterations BETWEEN 50000 AND 500000),
      updated_at TEXT NOT NULL
    )
  `).run();
  await env.DB.prepare(`
    CREATE TABLE IF NOT EXISTS owner_sessions (
      token_hash TEXT PRIMARY KEY,
      owner_id INTEGER NOT NULL REFERENCES owner_accounts(id) ON DELETE CASCADE,
      expires_at INTEGER NOT NULL,
      created_at TEXT NOT NULL
    )
  `).run();
  await env.DB.prepare(`
    CREATE INDEX IF NOT EXISTS idx_owner_sessions_expiry ON owner_sessions(expires_at)
  `).run();
  await env.DB.prepare(`
    CREATE TABLE IF NOT EXISTS owner_login_attempts (
      ip_hash TEXT PRIMARY KEY,
      window_started_at INTEGER NOT NULL,
      attempts INTEGER NOT NULL CHECK (attempts >= 0)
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
    CREATE TABLE IF NOT EXISTS device_setup_claims (
      code_hash TEXT PRIMARY KEY CHECK (length(code_hash) = 64),
      device_id TEXT NOT NULL UNIQUE CHECK (length(device_id) BETWEEN 1 AND 64),
      owner_id INTEGER NOT NULL REFERENCES owner_accounts(id) ON DELETE CASCADE,
      display_name TEXT NOT NULL CHECK (length(trim(display_name)) BETWEEN 1 AND 80),
      created_at TEXT NOT NULL,
      expires_at INTEGER NOT NULL,
      redeemed_at TEXT
    )
  `).run();
  await env.DB.prepare(`
    CREATE INDEX IF NOT EXISTS idx_device_setup_claims_owner_expiry
      ON device_setup_claims(owner_id, expires_at)
  `).run();
  await env.DB.prepare(`
    CREATE TABLE IF NOT EXISTS device_claim_attempts (
      ip_hash TEXT PRIMARY KEY CHECK (length(ip_hash) = 64),
      window_started_at INTEGER NOT NULL,
      attempts INTEGER NOT NULL CHECK (attempts >= 0)
    )
  `).run();

  await env.DB.prepare(`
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
    )
  `).run();
  await env.DB.prepare(`
    CREATE UNIQUE INDEX IF NOT EXISTS idx_device_claim_requests_active_claim
      ON device_claim_requests(code_hash) WHERE status IN ('pending', 'approved')
  `).run();
  await env.DB.prepare(`
    CREATE INDEX IF NOT EXISTS idx_device_claim_requests_expiry
      ON device_claim_requests(status, expires_at)
  `).run();

  await env.DB.prepare(`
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
      state TEXT NOT NULL DEFAULT 'uploaded' CHECK (state IN ('uploaded', 'queued', 'downloading', 'stored', 'displayed', 'failed')),
      last_error_code TEXT,
      stored_at TEXT,
      displayed_at TEXT,
      deleted_at TEXT
    )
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

  const jpegFixture = new Uint8Array([
    0xff, 0xd8, 0xff, 0xc0, 0x00, 0x11, 0x08, 0x00, 0x01, 0x00, 0x01,
    0x03, 0x01, 0x11, 0x00, 0x02, 0x11, 0x00, 0x03, 0x11, 0x00, 0xff, 0xd9,
  ]);
  const originalFetch = globalThis.fetch.bind(globalThis);
  const imageKitFetch = vi.fn(async (input: RequestInfo | URL, init?: RequestInit): Promise<Response> => {
    const url = input instanceof Request ? input.url : String(input);
    if (url === "https://upload.imagekit.io/api/v1/files/upload") {
      const body = init?.body as FormData | undefined;
      if (!body || typeof body.get !== "function") {
        return Response.json({ error: "multipart_required" }, { status: 400 });
      }
      const folder = String(body.get("folder") ?? "");
      const fileName = String(body.get("fileName") ?? "");
      const file = body.get("file") as { size?: number } | null;
      const size = typeof file?.size === "number" ? file.size : 0;
      return Response.json({
        fileId: "smart-heart-test-file",
        filePath: folder + "/" + fileName,
        fileType: "image",
        size,
        isPrivateFile: String(body.get("isPrivateFile")) === "true",
      });
    }
    if (url.startsWith("https://ik.imagekit.io/test/")) {
      return new Response(jpegFixture, {
        headers: { "Content-Type": "image/jpeg", "Content-Length": String(jpegFixture.length) },
      });
    }
    return originalFetch(input, init);
  });
  vi.stubGlobal("fetch", imageKitFetch);
});
