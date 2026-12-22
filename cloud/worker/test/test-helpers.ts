import { env } from "cloudflare:test";

export const TEST_OWNER_KEY = "smart-heart-test-owner-access-key-32chars";

export async function ownerHeaders(): Promise<Record<string, string>> {
  return { "X-SH-Owner-Key": TEST_OWNER_KEY };
}

export async function seedOwner() {
  await env.DB.prepare(
    "INSERT OR IGNORE INTO owner_accounts (id, email, created_at) VALUES (1, ?, ?)",
  ).bind("owner@smart-heart.local", new Date().toISOString()).run();
}

export async function seedDevice(deviceId: string): Promise<string> {
  await seedOwner();
  const credential = crypto.randomUUID().replace(/-/g, "") + crypto.randomUUID().replace(/-/g, "");
  const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(credential));
  const credentialHash = Array.from(new Uint8Array(digest), (byte) => byte.toString(16).padStart(2, "0")).join("");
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
