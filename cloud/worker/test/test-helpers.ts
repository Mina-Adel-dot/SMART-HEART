import { env } from "cloudflare:test";
import { vi } from "vitest";

const OWNER_EMAIL = "smart-heart-owner@example.com";
const TEAM_DOMAIN = "smart-heart-test.cloudflareaccess.com";
const ACCESS_AUD = "smart-heart-test-aud";
const ISSUER = `https://${TEAM_DOMAIN}`;
const BOOTSTRAP_SECRET = "smart-heart-test-bootstrap-secret";

let keyPairPromise: Promise<CryptoKeyPair> | undefined;
let publicJwkPromise: Promise<JsonWebKey> | undefined;
let fetchMockInstalled = false;

function toBase64Url(bytes: Uint8Array): string {
  let binary = "";
  for (const byte of bytes) binary += String.fromCharCode(byte);
  return btoa(binary).replace(/=/g, "").replace(/\+/g, "-").replace(/\//g, "_");
}

async function signingKeys() {
  keyPairPromise ??= crypto.subtle.generateKey(
    { name: "RSASSA-PKCS1-v1_5", modulusLength: 2048, publicExponent: new Uint8Array([1, 0, 1]), hash: "SHA-256" },
    true,
    ["sign", "verify"],
  ) as Promise<CryptoKeyPair>;
  publicJwkPromise ??= keyPairPromise.then(async (pair) => ({
    ...await crypto.subtle.exportKey("jwk", pair.publicKey),
    kid: "smart-heart-test-key",
    alg: "RS256",
    use: "sig",
  }));
  return { pair: await keyPairPromise, publicJwk: await publicJwkPromise };
}

async function installJwksMock() {
  if (fetchMockInstalled) return;
  const originalFetch = globalThis.fetch.bind(globalThis);
  vi.stubGlobal("fetch", async (input: RequestInfo | URL, init?: RequestInit) => {
    const url = input instanceof Request ? input.url : String(input);
    if (url === `${ISSUER}/cdn-cgi/access/certs`) {
      const { publicJwk } = await signingKeys();
      return Response.json({ keys: [publicJwk] });
    }
    return originalFetch(input, init);
  });
  fetchMockInstalled = true;
}

export async function accessToken(email = OWNER_EMAIL): Promise<string> {
  await installJwksMock();
  const { pair } = await signingKeys();
  const now = Math.floor(Date.now() / 1000);
  const header = toBase64Url(new TextEncoder().encode(JSON.stringify({ alg: "RS256", kid: "smart-heart-test-key", typ: "JWT" })));
  const payload = toBase64Url(new TextEncoder().encode(JSON.stringify({
    iss: ISSUER,
    aud: [ACCESS_AUD],
    exp: now + 300,
    iat: now,
    email,
  })));
  const input = `${header}.${payload}`;
  const signature = await crypto.subtle.sign("RSASSA-PKCS1-v1_5", pair.privateKey, new TextEncoder().encode(input));
  return `${input}.${toBase64Url(new Uint8Array(signature))}`;
}

export async function ownerHeaders(email = OWNER_EMAIL): Promise<Record<string, string>> {
  return { "Cf-Access-Jwt-Assertion": await accessToken(email) };
}

export async function seedOwner() {
  await installJwksMock();
  await env.DB.prepare(
    "INSERT OR IGNORE INTO owner_accounts (id, email, created_at) VALUES (1, ?, ?)",
  ).bind(OWNER_EMAIL, new Date().toISOString()).run();
}

export async function seedDevice(deviceId: string, ownerEmail = OWNER_EMAIL): Promise<string> {
  await seedOwner();
  const credential = crypto.randomUUID().replace(/-/g, "") + crypto.randomUUID().replace(/-/g, "");
  const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(credential));
  const credentialHash = Array.from(new Uint8Array(digest), (byte) => byte.toString(16).padStart(2, "0")).join("");
  const ownerId = ownerEmail === OWNER_EMAIL ? 1 : 2;
  if (ownerId === 2) {
    await env.DB.prepare(
      "INSERT OR IGNORE INTO owner_accounts (id, email, created_at) VALUES (2, ?, ?)",
    ).bind(ownerEmail, new Date().toISOString()).run();
  }
  await env.DB.prepare(
    "INSERT OR REPLACE INTO devices (id, owner_id, display_name, credential_hash, created_at) VALUES (?, ?, ?, ?, ?)",
  ).bind(deviceId, ownerId, "Test SMART HEART", credentialHash, new Date().toISOString()).run();
  return credential;
}
