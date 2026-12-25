import { env } from "cloudflare:test";

const OWNER_EMAIL = "owner@smart-heart.local";

async function sha256Hex(value: string): Promise<string> {
  const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(value));
  return Array.from(new Uint8Array(digest), (byte) => byte.toString(16).padStart(2, "0")).join("");
}

export async function ownerHeaders(email = OWNER_EMAIL): Promise<Record<string, string>> {
  await seedOwner();
  // A different email must not inherit the singleton owner's authenticated session.
  if (email !== OWNER_EMAIL) {
    return { Cookie: "sh_owner_session=" + "0".repeat(64) };
  }

  const token = Array.from(crypto.getRandomValues(new Uint8Array(32)), (byte) =>
    byte.toString(16).padStart(2, "0"),
  ).join("");
  const tokenHash = await sha256Hex(token);
  const now = Math.floor(Date.now() / 1000);
  await env.DB.prepare(
    "INSERT INTO owner_sessions (token_hash, owner_id, expires_at, created_at) VALUES (?, 1, ?, ?)",
  ).bind(tokenHash, now + 3600, new Date().toISOString()).run();

  return { Cookie: "sh_owner_session=" + token };
}

export async function seedOwner() {
  await env.DB.prepare(
    "INSERT OR IGNORE INTO owner_accounts (id, email, created_at) VALUES (1, ?, ?)",
  ).bind(OWNER_EMAIL, new Date().toISOString()).run();
}

export async function seedDevice(deviceId: string): Promise<string> {
  await seedOwner();
  const credential = crypto.randomUUID().replace(/-/g, "") + crypto.randomUUID().replace(/-/g, "");
  const credentialHash = await sha256Hex(credential);
  await env.DB.prepare(
    `INSERT INTO devices (id, owner_id, display_name, credential_hash, created_at)
     VALUES (?, 1, ?, ?, ?)
     ON CONFLICT(id) DO UPDATE SET
       owner_id = excluded.owner_id,
       display_name = excluded.display_name,
       credential_hash = excluded.credential_hash,
       revoked_at = NULL`,
  ).bind(deviceId, "Test SMART HEART", credentialHash, new Date().toISOString()).run();
  return credential;
}
