export interface AuthEnv {
  DB: D1Database;
  ACCESS_TEAM_DOMAIN: string;
  ACCESS_AUD: string;
  OWNER_BOOTSTRAP_SECRET: string;
}

interface AccessClaims {
  iss?: string;
  aud?: string | string[];
  exp?: number;
  nbf?: number;
  iat?: number;
  email?: string;
}

interface AccessJwk extends JsonWebKey {
  kid?: string;
}

interface JwkSet {
  keys: AccessJwk[];
}

function decodeBase64Url(value: string): Uint8Array {
  const normalized = value.replace(/-/g, "+").replace(/_/g, "/");
  const padded = normalized + "=".repeat((4 - (normalized.length % 4)) % 4);
  const binary = atob(padded);
  return Uint8Array.from(binary, (character) => character.charCodeAt(0));
}

function decodeJsonPart<T>(value: string): T {
  return JSON.parse(new TextDecoder().decode(decodeBase64Url(value))) as T;
}

function issuerFor(teamDomain: string): string {
  const normalized = teamDomain.trim().replace(/^https?:\/\//, "").replace(/\/$/, "");
  const host = normalized.includes(".") ? normalized : `${normalized}.cloudflareaccess.com`;
  return `https://${host}`;
}

export async function verifyAccessIdentity(
  request: Request,
  env: AuthEnv,
): Promise<string | null> {
  const token = request.headers.get("Cf-Access-Jwt-Assertion");
  if (!token || token.length > 16_384 || !env.ACCESS_TEAM_DOMAIN || !env.ACCESS_AUD) return null;

  const parts = token.split(".");
  if (parts.length !== 3 || parts.some((part) => !part)) return null;

  try {
    const header = decodeJsonPart<{ alg?: string; kid?: string }>(parts[0]);
    const claims = decodeJsonPart<AccessClaims>(parts[1]);
    if (header.alg !== "RS256" || !header.kid) return null;

    const issuer = issuerFor(env.ACCESS_TEAM_DOMAIN);
    if (claims.iss !== issuer) return null;
    const audiences = Array.isArray(claims.aud) ? claims.aud : [claims.aud];
    const acceptedAudiences = env.ACCESS_AUD.split(",").map((value) => value.trim()).filter(Boolean);
    if (!acceptedAudiences.length || !acceptedAudiences.some((audience) => audiences.includes(audience))) {
      return null;
    }

    const now = Math.floor(Date.now() / 1000);
    if (typeof claims.exp !== "number" || !Number.isFinite(claims.exp) || claims.exp <= now) return null;
    if (typeof claims.iat !== "number" || !Number.isFinite(claims.iat) ||
        claims.iat > now + 60 || claims.iat >= claims.exp) return null;
    if (claims.nbf !== undefined &&
        (typeof claims.nbf !== "number" || !Number.isFinite(claims.nbf) || claims.nbf > now)) return null;

    const jwksResponse = await fetch(`${issuer}/cdn-cgi/access/certs`, {
      headers: { Accept: "application/json" },
      cf: { cacheTtl: 300, cacheEverything: true },
    } as RequestInit);
    if (!jwksResponse.ok) return null;
    const jwks = await jwksResponse.json() as JwkSet;
    const jwk = jwks.keys.find((candidate) => candidate.kid === header.kid);
    if (!jwk || jwk.kty !== "RSA" ||
        (jwk.use !== undefined && jwk.use !== "sig") ||
        (jwk.alg !== undefined && jwk.alg !== "RS256")) return null;

    const key = await crypto.subtle.importKey(
      "jwk",
      jwk,
      { name: "RSASSA-PKCS1-v1_5", hash: "SHA-256" },
      false,
      ["verify"],
    );
    const signingInput = new TextEncoder().encode(`${parts[0]}.${parts[1]}`);
    const signature = decodeBase64Url(parts[2]);
    const valid = await crypto.subtle.verify(
      "RSASSA-PKCS1-v1_5",
      key,
      signature,
      signingInput,
    );
    if (!valid) return null;

    const email = claims.email?.trim().toLowerCase();
    if (!email || email.length > 254 ||
        !/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(email)) return null;
    return email;
  } catch {
    return null;
  }
}

export async function sha256Hex(value: string): Promise<string> {
  const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(value));
  return Array.from(new Uint8Array(digest), (byte) => byte.toString(16).padStart(2, "0")).join("");
}

export function constantTimeEqual(left: string, right: string): boolean {
  if (!left || left.length !== right.length) return false;
  let difference = 0;
  for (let index = 0; index < left.length; index += 1) {
    difference |= left.charCodeAt(index) ^ right.charCodeAt(index);
  }
  return difference === 0;
}

export function ownerSessionToken(request: Request): string | null {
  const header = request.headers.get("Cookie") ?? "";
  for (const part of header.split(";")) {
    const [name, value] = part.trim().split("=");
    if (name === "sh_owner_session" && /^[a-f0-9]{64}$/i.test(value ?? "")) return value;
  }
  return null;
}

export interface OwnerCredential {
  username: string;
  saltHex: string;
  passwordHashHex: string;
  iterations: number;
}

export async function deriveOwnerPasswordHash(
  password: string,
  salt: Uint8Array,
  iterations = 310_000,
): Promise<string> {
  if (password.length < 12 || password.length > 256 ||
      salt.length !== 16 || !Number.isInteger(iterations) ||
      iterations < 50_000 || iterations > 500_000) {
    throw new Error("invalid_owner_password_parameters");
  }
  const key = await crypto.subtle.importKey(
    "raw",
    new TextEncoder().encode(password),
    "PBKDF2",
    false,
    ["deriveBits"],
  );
  const bits = new Uint8Array(await crypto.subtle.deriveBits(
    { name: "PBKDF2", salt, iterations, hash: "SHA-256" },
    key,
    256,
  ));
  return Array.from(bits, (byte) => byte.toString(16).padStart(2, "0")).join("");
}

export async function verifyOwnerPassword(
  password: string,
  credential: OwnerCredential,
): Promise<boolean> {
  if (!/^[a-f0-9]{32}$/i.test(credential.saltHex) ||
      !/^[a-f0-9]{64}$/i.test(credential.passwordHashHex) ||
      !Number.isInteger(credential.iterations) ||
      credential.iterations < 50_000 || credential.iterations > 500_000) return false;
  const salt = Uint8Array.from(
    credential.saltHex.match(/.{2}/g) ?? [],
    (part) => Number.parseInt(part, 16),
  );
  const key = await crypto.subtle.importKey(
    "raw",
    new TextEncoder().encode(password),
    "PBKDF2",
    false,
    ["deriveBits"],
  );
  const bits = new Uint8Array(await crypto.subtle.deriveBits(
    { name: "PBKDF2", salt, iterations: credential.iterations, hash: "SHA-256" },
    key,
    256,
  ));
  const actual = Array.from(bits, (byte) => byte.toString(16).padStart(2, "0")).join("");
  return constantTimeEqual(actual, credential.passwordHashHex);
}

export async function ownerEmailFor(
  request: Request,
  env: AuthEnv,
): Promise<string | null> {
  const token = ownerSessionToken(request);
  if (!token) return null;
  const tokenHash = await sha256Hex(token);
  const owner = await env.DB.prepare(
    `SELECT o.email AS email
     FROM owner_sessions s
     JOIN owner_accounts o ON o.id = s.owner_id
     WHERE s.token_hash = ? AND s.expires_at > ? LIMIT 1`,
  ).bind(tokenHash, Math.floor(Date.now() / 1000)).first<{ email: string }>();
  return owner?.email ?? null;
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
