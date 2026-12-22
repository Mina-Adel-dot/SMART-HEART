export interface AuthEnv {
  DB: D1Database;
  OWNER_ACCESS_KEY: string;
}

const OWNER_EMAIL = "owner@smart-heart.local";

export function constantTimeEqual(left: string, right: string): boolean {
  if (!left || left.length !== right.length) return false;
  let difference = 0;
  for (let index = 0; index < left.length; index += 1) {
    difference |= left.charCodeAt(index) ^ right.charCodeAt(index);
  }
  return difference === 0;
}

export async function sha256Hex(value: string): Promise<string> {
  const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(value));
  return Array.from(new Uint8Array(digest), (byte) => byte.toString(16).padStart(2, "0")).join("");
}

export async function ownerEmailFor(
  request: Request,
  env: AuthEnv,
): Promise<string | null> {
  const supplied = request.headers.get("X-SH-Owner-Key") ?? "";
  if (!env.OWNER_ACCESS_KEY || env.OWNER_ACCESS_KEY.length < 32 ||
      !constantTimeEqual(supplied, env.OWNER_ACCESS_KEY)) return null;

  // Preserve existing device ownership; create an internal owner row only on first use.
  const owner = await env.DB.prepare(
    "SELECT email FROM owner_accounts WHERE id = 1 LIMIT 1",
  ).first<{ email: string }>();
  if (owner?.email) return owner.email;
  await env.DB.prepare(
    "INSERT OR IGNORE INTO owner_accounts (id, email, created_at) VALUES (1, ?, ?)",
  ).bind(OWNER_EMAIL, new Date().toISOString()).run();
  return OWNER_EMAIL;
}

async function socketSignature(
  deviceId: string,
  expiresAt: number,
  secret: string,
): Promise<string> {
  const key = await crypto.subtle.importKey(
    "raw",
    new TextEncoder().encode(secret),
    { name: "HMAC", hash: "SHA-256" },
    false,
    ["sign"],
  );
  const bytes = await crypto.subtle.sign(
    "HMAC",
    key,
    new TextEncoder().encode(`smart-heart-owner-ws-v1:${deviceId}:${expiresAt}`),
  );
  return Array.from(new Uint8Array(bytes), (byte) => byte.toString(16).padStart(2, "0")).join("");
}

export async function createOwnerSocketTicket(
  deviceId: string,
  env: AuthEnv,
): Promise<string> {
  const expiresAt = Math.floor(Date.now() / 1000) + 60;
  const signature = await socketSignature(deviceId, expiresAt, env.OWNER_ACCESS_KEY);
  return `${expiresAt}.${signature}`;
}

export async function verifyOwnerSocketTicket(
  ticket: string,
  deviceId: string,
  env: AuthEnv,
): Promise<boolean> {
  if (!env.OWNER_ACCESS_KEY || env.OWNER_ACCESS_KEY.length < 32 ||
      ticket.length > 160) return false;
  const [expiryText, suppliedSignature, extra] = ticket.split(".");
  if (extra !== undefined || !/^\d{10}$/.test(expiryText) ||
      !/^[a-f0-9]{64}$/.test(suppliedSignature)) return false;
  const expiresAt = Number(expiryText);
  const now = Math.floor(Date.now() / 1000);
  if (expiresAt < now || expiresAt > now + 60) return false;
  const expected = await socketSignature(deviceId, expiresAt, env.OWNER_ACCESS_KEY);
  return constantTimeEqual(suppliedSignature, expected);
}

export async function deviceFor(
  request: Request,
  env: AuthEnv,
  deviceId: string,
): Promise<boolean> {
  const authorization = request.headers.get("Authorization") ?? "";
  const match = authorization.match(/^Bearer ([A-Za-z0-9_-]{40,128})$/);
  if (!match) return false;
  const credentialHash = await sha256Hex(match[1]);
  const device = await env.DB.prepare(
    "SELECT id FROM devices WHERE id = ? AND credential_hash = ? AND revoked_at IS NULL LIMIT 1",
  ).bind(deviceId, credentialHash).first<{ id: string }>();
  if (!device) return false;
  await env.DB.prepare(
    "UPDATE devices SET last_seen_at = ? WHERE id = ?",
  ).bind(new Date().toISOString(), deviceId).run();
  return true;
}

export async function ownerOwnsDevice(
  env: AuthEnv,
  ownerEmail: string,
  deviceId: string,
): Promise<boolean> {
  const row = await env.DB.prepare(
    `SELECT d.id FROM devices d
     JOIN owner_accounts o ON o.id = d.owner_id
     WHERE d.id = ? AND o.email = ? AND d.revoked_at IS NULL LIMIT 1`,
  ).bind(deviceId, ownerEmail).first<{ id: string }>();
  return Boolean(row);
}
