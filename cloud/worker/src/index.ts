import { DeviceRoom } from "./device-room";
import { handleClaimPoll, handleClaimRequest, handleOwnerClaimRequests, legacyClaimRedemptionDisabled } from "./device-claims";
import { getDeviceMediaContent, handleOwnerMediaRequest } from "./media";
import {
  DEFAULT_DEVICE_CONFIGURATION,
  validateDeviceConfiguration,
} from "./device-config";
import {
  constantTimeEqual,
  deriveOwnerPasswordHash,
  deviceFor,
  ownerEmailFor,
  ownerOwnsDevice,
  sha256Hex,
  ownerSessionToken,
  verifyOwnerPassword,
  verifyAccessIdentity,
  type AuthEnv,
} from "./auth";

export { DeviceRoom };

interface Env extends AuthEnv {
  DEVICE_ROOMS: DurableObjectNamespace;
  IMAGEKIT_PRIVATE_KEY?: string;
  IMAGEKIT_URL_ENDPOINT?: string;
  ASSETS: Fetcher;
}

const DEVICE_ID_PATTERN = /^[A-Za-z0-9_-]{1,64}$/;
const MESSAGE_ID_PATTERN = /^[0-9a-f]{8}-[0-9a-f]{4}-[1-8][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i;

function json(data: unknown, status = 200): Response {
  return Response.json(data, {
    status,
    headers: { "Cache-Control": "no-store", "Pragma": "no-cache" },
  });
}

function sameOrigin(request: Request): boolean {
  const origin = request.headers.get("Origin");
  return !origin || origin === new URL(request.url).origin;
}

function deviceIdFromPath(pathname: string): string | null {
  const match = pathname.match(/^\/(?:api\/v1\/|api\/|ws\/(?:device\/|owner\/|))devices\/([A-Za-z0-9_-]{1,64})(?:\/|$)/);
  return match?.[1] ?? null;
}

function randomToken(): string {
  const bytes = crypto.getRandomValues(new Uint8Array(32));
  return Array.from(bytes, (byte) => byte.toString(16).padStart(2, "0")).join("");
}

async function requireOwner(request: Request, env: Env): Promise<string | Response> {
  const email = await ownerEmailFor(request, env);
  return email ?? json({ error: "unauthorized" }, 401);
}

async function disconnectDeviceSockets(env: Env, deviceId: string): Promise<boolean> {
  const id = env.DEVICE_ROOMS.idFromName(deviceId);
  const stub = env.DEVICE_ROOMS.get(id);
  const headers = new Headers({
    "X-SH-Device-Id": deviceId,
    "X-SH-Client-Role": "worker",
    "X-SH-Disconnect-Role": "device",
  });
  try {
    const response = await stub.fetch(new Request("https://device-room.internal/disconnect", {
      method: "POST",
      headers,
    }));
    return response.ok;
  } catch {
    return false;
  }
}

async function handleDeviceClaimRedemption(request: Request, env: Env): Promise<Response> {
  const now = Math.floor(Date.now() / 1000);
  const ipHash = await sha256Hex(request.headers.get("CF-Connecting-IP") || "unknown");
  const attemptState = await env.DB.prepare(
    "INSERT INTO device_claim_attempts (ip_hash, window_started_at, attempts) VALUES (?, ?, 1) ON CONFLICT(ip_hash) DO UPDATE SET window_started_at = CASE WHEN device_claim_attempts.window_started_at <= ? THEN excluded.window_started_at ELSE device_claim_attempts.window_started_at END, attempts = CASE WHEN device_claim_attempts.window_started_at <= ? THEN 1 ELSE device_claim_attempts.attempts + 1 END RETURNING attempts",
  ).bind(ipHash, now, now - 900, now - 900).first<{ attempts: number }>();
  if (!attemptState || attemptState.attempts > 10) {
    return json({ error: "too_many_claim_attempts" }, 429);
  }

  const contentLength = Number(request.headers.get("Content-Length") ?? 0);
  if (Number.isFinite(contentLength) && contentLength > 1024) {
    return json({ error: "claim_payload_too_large" }, 413);
  }
  let rawBody: string;
  try { rawBody = await request.text(); } catch { return json({ error: "invalid_json" }, 400); }
  if (new TextEncoder().encode(rawBody).byteLength > 1024) {
    return json({ error: "claim_payload_too_large" }, 413);
  }

  let body: unknown;
  try { body = JSON.parse(rawBody); } catch { return json({ error: "invalid_json" }, 400); }
  if (!body || typeof body !== "object" || Array.isArray(body) ||
      Object.keys(body).length !== 1 ||
      typeof (body as Record<string, unknown>).setupCode !== "string") {
    return json({ error: "invalid_claim_payload" }, 400);
  }

  const normalizedCode = (body as { setupCode: string }).setupCode
    .trim().replace(/-/g, "").toUpperCase();
  if (!/^[A-F0-9]{20}$/.test(normalizedCode)) {
    return json({ error: "invalid_or_expired_setup_code" }, 400);
  }

  const codeHash = await sha256Hex(normalizedCode);
  const claim = await env.DB.prepare(
    "UPDATE device_setup_claims SET redeemed_at = ? WHERE code_hash = ? AND redeemed_at IS NULL AND expires_at > ? RETURNING device_id AS deviceId, owner_id AS ownerId, display_name AS displayName",
  ).bind(new Date().toISOString(), codeHash, now).first<{
    deviceId: string;
    ownerId: number;
    displayName: string;
  }>();
  if (!claim) return json({ error: "invalid_or_expired_setup_code" }, 400);

  const credential = randomToken();
  const credentialHash = await sha256Hex(credential);
  try {
    await env.DB.prepare(
      "INSERT INTO devices (id, owner_id, display_name, credential_hash, created_at) VALUES (?, ?, ?, ?, ?)",
    ).bind(claim.deviceId, claim.ownerId, claim.displayName, credentialHash, new Date().toISOString()).run();
  } catch {
    // The one-time code remains consumed. The owner can issue a fresh code;
    // never return a credential unless its hash was committed successfully.
    return json({ error: "claim_finalization_failed" }, 503);
  }

  return json({
    device: { id: claim.deviceId, displayName: claim.displayName },
    credential,
    credentialNotice: "Store this credential securely; it is shown only once.",
  }, 201);
}
export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    const url = new URL(request.url);

    if (request.method === "GET" && url.pathname === "/health") {
      return json({ service: "smart-heart-cloud", status: "ok", protocolVersion: 1 });
    }

    if (url.pathname === "/api/v1/auth/setup" && request.method === "POST") {
      if (!sameOrigin(request)) return json({ error: "cross_origin_request_denied" }, 403);

      const suppliedSecret = request.headers.get("X-Owner-Bootstrap-Secret") ?? "";
      if (suppliedSecret.length > 256) return json({ error: "invalid_setup_secret" }, 401);
      const configuredSecret = env.OWNER_BOOTSTRAP_SECRET ?? "";
      const ipHash = await sha256Hex(request.headers.get("CF-Connecting-IP") || "unknown");
      const now = Math.floor(Date.now() / 1000);
      const attempts = await env.DB.prepare(
        "SELECT window_started_at AS windowStartedAt, attempts FROM owner_login_attempts WHERE ip_hash = ? LIMIT 1",
      ).bind(ipHash).first<{ windowStartedAt: number; attempts: number }>();
      if (attempts && now - attempts.windowStartedAt < 900 && attempts.attempts >= 5) {
        return json({ error: "too_many_setup_attempts" }, 429);
      }

      if (!configuredSecret || !constantTimeEqual(suppliedSecret, configuredSecret)) {
        if (!attempts || now - attempts.windowStartedAt >= 900) {
          await env.DB.prepare(
            "INSERT INTO owner_login_attempts (ip_hash, window_started_at, attempts) VALUES (?, ?, 1) ON CONFLICT(ip_hash) DO UPDATE SET window_started_at = excluded.window_started_at, attempts = 1",
          ).bind(ipHash, now).run();
        } else {
          await env.DB.prepare(
            "UPDATE owner_login_attempts SET attempts = attempts + 1 WHERE ip_hash = ?",
          ).bind(ipHash).run();
        }
        return json({ error: "invalid_setup_secret" }, 401);
      }

      const contentLength = Number(request.headers.get("Content-Length") ?? 0);
      if (Number.isFinite(contentLength) && contentLength > 1024) {
        return json({ error: "setup_payload_too_large" }, 413);
      }
      let rawBody: string;
      try { rawBody = await request.text(); } catch { return json({ error: "invalid_json" }, 400); }
      if (new TextEncoder().encode(rawBody).byteLength > 1024) {
        return json({ error: "setup_payload_too_large" }, 413);
      }
      let body: unknown;
      try { body = JSON.parse(rawBody); } catch { return json({ error: "invalid_json" }, 400); }
      if (!body || typeof body !== "object" || Array.isArray(body) ||
          Object.keys(body).length !== 2 ||
          typeof (body as Record<string, unknown>).username !== "string" ||
          typeof (body as Record<string, unknown>).password !== "string") {
        return json({ error: "invalid_setup_payload" }, 400);
      }

      const candidate = body as { username: string; password: string };
      const username = candidate.username.trim().toLowerCase();
      if (!/^[a-z0-9][a-z0-9._-]{2,63}$/.test(username) ||
          candidate.password.length < 12 || candidate.password.length > 256) {
        return json({ error: "invalid_setup_credentials" }, 400);
      }

      const existing = await env.DB.prepare(
        "SELECT owner_id FROM owner_credentials WHERE owner_id = 1 LIMIT 1",
      ).first<{ owner_id: number }>();
      if (existing) return json({ error: "owner_credentials_already_initialized" }, 409);

      const owner = await env.DB.prepare(
        "SELECT id FROM owner_accounts WHERE id = 1 LIMIT 1",
      ).first<{ id: number }>();
      if (!owner) return json({ error: "owner_not_initialized" }, 503);

      const salt = crypto.getRandomValues(new Uint8Array(16));
      const saltHex = Array.from(salt, (byte) => byte.toString(16).padStart(2, "0")).join("");
      const iterations = 310_000;
      const passwordHashHex = await deriveOwnerPasswordHash(candidate.password, salt, iterations);
      try {
        await env.DB.prepare(
          "INSERT INTO owner_credentials (owner_id, username, salt_hex, password_hash_hex, iterations, updated_at) VALUES (1, ?, ?, ?, ?, ?)",
        ).bind(username, saltHex, passwordHashHex, iterations, new Date().toISOString()).run();
      } catch {
        return json({ error: "owner_credentials_already_initialized" }, 409);
      }

      await env.DB.prepare("DELETE FROM owner_login_attempts WHERE ip_hash = ?").bind(ipHash).run();
      return json({ status: "credentials_initialized", username }, 201);
    }

    if (url.pathname === "/api/v1/auth/login" && request.method === "POST") {
      if (!sameOrigin(request)) return json({ error: "cross_origin_request_denied" }, 403);
      let body: unknown;
      try { body = await request.json(); } catch { return json({ error: "invalid_json" }, 400); }
      if (!body || typeof body !== "object" || Array.isArray(body) ||
          typeof (body as Record<string, unknown>).username !== "string" ||
          typeof (body as Record<string, unknown>).password !== "string") {
        return json({ error: "invalid_credentials" }, 400);
      }
      const candidate = body as { username: string; password: string };
      const username = candidate.username.trim().toLowerCase();
      if (!/^[a-z0-9][a-z0-9._-]{2,63}$/.test(username) ||
          candidate.password.length > 256) {
        return json({ error: "invalid_credentials" }, 400);
      }
      const now = Math.floor(Date.now() / 1000);
      const ipHash = await sha256Hex(request.headers.get("CF-Connecting-IP") || "unknown");
      const attempts = await env.DB.prepare(
        "SELECT window_started_at AS windowStartedAt, attempts FROM owner_login_attempts WHERE ip_hash = ? LIMIT 1",
      ).bind(ipHash).first<{ windowStartedAt: number; attempts: number }>();
      if (attempts && now - attempts.windowStartedAt < 900 && attempts.attempts >= 10) {
        return json({ error: "too_many_login_attempts" }, 429);
      }
      if (!attempts || now - attempts.windowStartedAt >= 900) {
        await env.DB.prepare(
          "INSERT INTO owner_login_attempts (ip_hash, window_started_at, attempts) VALUES (?, ?, 1) ON CONFLICT(ip_hash) DO UPDATE SET window_started_at = excluded.window_started_at, attempts = 1",
        ).bind(ipHash, now).run();
      } else {
        await env.DB.prepare(
          "UPDATE owner_login_attempts SET attempts = attempts + 1 WHERE ip_hash = ?",
        ).bind(ipHash).run();
      }
      const credential = await env.DB.prepare(
        "SELECT username, salt_hex AS saltHex, password_hash_hex AS passwordHashHex, iterations FROM owner_credentials WHERE owner_id = 1 LIMIT 1",
      ).first<{ username: string; saltHex: string; passwordHashHex: string; iterations: number }>();
      if (!credential || username !== credential.username ||
          !await verifyOwnerPassword(candidate.password, credential)) {
        return json({ error: "invalid_credentials" }, 401);
      }
      const owner = await env.DB.prepare(
        "SELECT email FROM owner_accounts WHERE id = 1 LIMIT 1",
      ).first<{ email: string }>();
      if (!owner) return json({ error: "owner_not_initialized" }, 503);
      const token = randomToken();
      const tokenHash = await sha256Hex(token);
      const expiresAt = now + 12 * 60 * 60;
      await env.DB.prepare("DELETE FROM owner_sessions WHERE expires_at <= ?").bind(now).run();
      await env.DB.prepare(
        "INSERT INTO owner_sessions (token_hash, owner_id, expires_at, created_at) VALUES (?, 1, ?, ?)",
      ).bind(tokenHash, expiresAt, new Date().toISOString()).run();
      await env.DB.prepare("DELETE FROM owner_login_attempts WHERE ip_hash = ?").bind(ipHash).run();
      const headers = new Headers({
        "Cache-Control": "no-store",
        "Pragma": "no-cache",
        "Set-Cookie": `sh_owner_session=${token}; Path=/; HttpOnly; Secure; SameSite=Strict; Max-Age=43200`,
      });
      return Response.json({ owner: { email: owner.email }, expiresAt }, { status: 200, headers });
    }

    if (url.pathname === "/api/v1/auth/logout" && request.method === "POST") {
      if (!sameOrigin(request)) return json({ error: "cross_origin_request_denied" }, 403);
      const token = ownerSessionToken(request);
      if (token) {
        await env.DB.prepare("DELETE FROM owner_sessions WHERE token_hash = ?")
          .bind(await sha256Hex(token)).run();
      }
      return new Response(null, {
        status: 204,
        headers: {
          "Cache-Control": "no-store",
          "Set-Cookie": "sh_owner_session=; Path=/; HttpOnly; Secure; SameSite=Strict; Max-Age=0",
        },
      });
    }

    if (url.pathname === "/api/v1/auth/bootstrap" && request.method === "POST") {
      if (!sameOrigin(request)) return json({ error: "cross_origin_request_denied" }, 403);
      const email = await verifyAccessIdentity(request, env);
      const suppliedSecret = request.headers.get("X-Owner-Bootstrap-Secret") ?? "";
      if (!email || !env.OWNER_BOOTSTRAP_SECRET ||
          !constantTimeEqual(suppliedSecret, env.OWNER_BOOTSTRAP_SECRET)) {
        return json({ error: "unauthorized" }, 401);
      }
      const existing = await env.DB.prepare(
        "SELECT id FROM owner_accounts WHERE id = 1 LIMIT 1",
      ).first<{ id: number }>();
      if (existing) return json({ error: "owner_already_initialized" }, 409);
      try {
        await env.DB.prepare(
          "INSERT INTO owner_accounts (id, email, created_at) VALUES (1, ?, ?)",
        ).bind(email, new Date().toISOString()).run();
      } catch {
        return json({ error: "owner_bootstrap_conflict" }, 409);
      }
      return json({ owner: { email }, status: "initialized" }, 201);
    }

    if (url.pathname === "/api/v1/device-claims/redeem" && request.method === "POST") {
      return legacyClaimRedemptionDisabled();
    }
    if (url.pathname === "/api/v1/device-claims/request" && request.method === "POST") {
      return handleClaimRequest(request, env);
    }
    if (url.pathname === "/api/v1/device-claims/poll" && request.method === "POST") {
      return handleClaimPoll(request, env);
    }

    if (url.pathname.startsWith("/api/v1/")) {
      if (request.method !== "GET" && !sameOrigin(request)) {
        return json({ error: "cross_origin_request_denied" }, 403);
      }
      const ownerEmail = await requireOwner(request, env);
      if (ownerEmail instanceof Response) return ownerEmail;

      if (url.pathname === "/api/v1/device-claims/requests" || /^\/api\/v1\/device-claims\/requests\/[0-9a-f-]{36}\/(?:approve|reject)$/i.test(url.pathname)) {
        return handleOwnerClaimRequests(request, env, ownerEmail);
      }

      if (url.pathname === "/api/v1/auth/me" && request.method === "GET") {
        return json({ owner: { email: ownerEmail } });
      }

      if (url.pathname === "/api/v1/device-claims" && request.method === "POST") {
        const contentLength = Number(request.headers.get("Content-Length") ?? 0);
        if (Number.isFinite(contentLength) && contentLength > 1024) return json({ error: "claim_payload_too_large" }, 413);
        let rawBody: string;
        try { rawBody = await request.text(); } catch { return json({ error: "invalid_json" }, 400); }
        if (new TextEncoder().encode(rawBody).byteLength > 1024) return json({ error: "claim_payload_too_large" }, 413);
        let body: unknown;
        try { body = JSON.parse(rawBody); } catch { return json({ error: "invalid_json" }, 400); }
        if (!body || typeof body !== "object" || Array.isArray(body) || Object.keys(body).length !== 1 ||
            typeof (body as Record<string, unknown>).displayName !== "string") {
          return json({ error: "invalid_device_claim_payload" }, 400);
        }
        const displayName = (body as { displayName: string }).displayName.trim();
        if (!displayName || displayName.length > 80) return json({ error: "invalid_device_name" }, 400);
        const now = Math.floor(Date.now() / 1000);
        const activeClaims = await env.DB.prepare(
          "SELECT COUNT(*) AS count FROM device_setup_claims WHERE owner_id = 1 AND redeemed_at IS NULL AND expires_at > ?",
        ).bind(now).first<{ count: number }>();
        if ((activeClaims?.count ?? 0) >= 5) return json({ error: "too_many_active_device_claims" }, 429);
        const rawCode = Array.from(crypto.getRandomValues(new Uint8Array(10)), (byte) => byte.toString(16).padStart(2, "0")).join("").toUpperCase();
        const setupCode = rawCode.match(/.{4}/g)?.join("-") ?? rawCode;
        const codeHash = await sha256Hex(rawCode);
        const deviceId = crypto.randomUUID().replace(/-/g, "");
        const createdAt = new Date().toISOString();
        const expiresAt = now + 900;
        await env.DB.prepare(
          "INSERT INTO device_setup_claims (code_hash, device_id, owner_id, display_name, created_at, expires_at) VALUES (?, ?, 1, ?, ?, ?)",
        ).bind(codeHash, deviceId, displayName, createdAt, expiresAt).run();
        return json({
          setupCode,
          displayName,
          expiresAt: new Date(expiresAt * 1000).toISOString(),
          expiresInSeconds: 900,
          notice: "This setup code is shown once. Share it with the person setting up this device.",
        }, 201);
      }

      if (url.pathname === "/api/v1/devices" && request.method === "GET") {
        const result = await env.DB.prepare(
          `SELECT id, display_name AS displayName, created_at AS createdAt,
                  last_seen_at AS lastSeenAt
           FROM devices WHERE owner_id = 1 AND revoked_at IS NULL ORDER BY created_at ASC`,
        ).all();
        return json({ devices: result.results ?? [] });
      }

      if (url.pathname === "/api/v1/devices" && request.method === "POST") {
        let body: unknown;
        try { body = await request.json(); } catch { return json({ error: "invalid_json" }, 400); }
        if (!body || typeof body !== "object" ||
            typeof (body as Record<string, unknown>).displayName !== "string") {
          return json({ error: "invalid_device_payload" }, 400);
        }
        const displayName = ((body as { displayName: string }).displayName).trim();
        if (!displayName || displayName.length > 80) {
          return json({ error: "invalid_device_name" }, 400);
        }
        const deviceId = crypto.randomUUID().replace(/-/g, "");
        const credential = randomToken();
        const credentialHash = await sha256Hex(credential);
        await env.DB.prepare(
          `INSERT INTO devices
           (id, owner_id, display_name, credential_hash, created_at)
           VALUES (?, 1, ?, ?, ?)`,
        ).bind(deviceId, displayName, credentialHash, new Date().toISOString()).run();
        return json({
          device: { id: deviceId, displayName },
          credential,
          credentialNotice: "Store this credential securely; it is shown only once.",
        }, 201);
      }

      const deviceId = deviceIdFromPath(url.pathname);
      if (!deviceId || !DEVICE_ID_PATTERN.test(deviceId)) {
        return json({ error: "not_found" }, 404);
      }
      if (!await ownerOwnsDevice(env, ownerEmail, deviceId)) {
        return json({ error: "device_not_found" }, 404);
      }

      const ownerMediaBase = `/api/v1/devices/${deviceId}/media`;
      if (url.pathname === ownerMediaBase) {
        return handleOwnerMediaRequest(request, env, deviceId);
      }
      const ownerMediaMatch = url.pathname.match(
        new RegExp(`^/api/v1/devices/${deviceId}/media/([0-9a-f-]{36})/preview$`, "i"),
      );
      if (ownerMediaMatch) {
        return handleOwnerMediaRequest(request, env, deviceId, ownerMediaMatch[1]);
      }

      if (url.pathname === `/api/v1/devices/${deviceId}/health` && request.method === "GET") {
        const stub = env.DEVICE_ROOMS.get(env.DEVICE_ROOMS.idFromName(deviceId));
        const headers = new Headers({
          "X-SH-Device-Id": deviceId,
          "X-SH-Client-Role": "worker",
        });
        const internalResponse = await stub.fetch(new Request("https://device-room.internal/health", {
          method: "GET",
          headers,
        }));
        if (!internalResponse.ok) return json({ error: "device_health_unavailable" }, 503);
        const liveState = await internalResponse.json() as {
          deviceSocketCount: number;
          ownerSocketCount: number;
          lightingStatus: {
            reportedAt: string;
            output: { red: number; green: number; blue: number };
            effect: string;
            brightnessPercent: number;
          } | null;
        };
        const device = await env.DB.prepare(
          "SELECT last_seen_at AS lastSeenAt FROM devices WHERE id = ? AND owner_id = 1 AND revoked_at IS NULL LIMIT 1",
        ).bind(deviceId).first<{ lastSeenAt: string | null }>();
        return json({
          deviceId,
          observedAt: new Date().toISOString(),
          connection: liveState.deviceSocketCount > 0 ? "connected" : "disconnected",
          activeDeviceSockets: liveState.deviceSocketCount,
          activeOwnerSockets: liveState.ownerSocketCount,
          lastSeenAt: device?.lastSeenAt ?? null,
          lightingStatus: liveState.lightingStatus,
        });
      }

      const reactionPrefix = `/api/v1/devices/${deviceId}/messages/`;
      if (url.pathname.startsWith(reactionPrefix) && url.pathname.endsWith("/reaction")) {
        if (request.method !== "PUT") return json({ error: "method_not_allowed" }, 405);
        const messageId = url.pathname.slice(reactionPrefix.length, -"/reaction".length);
        if (!MESSAGE_ID_PATTERN.test(messageId)) return json({ error: "message_not_found" }, 404);
        const id = env.DEVICE_ROOMS.idFromName(deviceId);
        const stub = env.DEVICE_ROOMS.get(id);
        const headers = new Headers(request.headers);
        headers.set("X-SH-Device-Id", deviceId);
        headers.set("X-SH-Client-Role", "web");
        const internalUrl = new URL(request.url);
        internalUrl.pathname = `/messages/${messageId}/reaction`;
        return stub.fetch(new Request(internalUrl, { method: "PUT", headers, body: request.body }));
      }

      const capsulesPath = `/api/v1/devices/${deviceId}/time-capsules`;
      if (url.pathname === capsulesPath && request.method === "GET") {
        const now = new Date().toISOString();
        await env.DB.prepare(
          `UPDATE time_capsules
           SET status = 'unlocked', unlocked_at = ?
           WHERE device_id = ? AND status = 'sealed' AND unlock_at <= ?`,
        ).bind(now, deviceId, now).run();
        const capsules = await env.DB.prepare(
          `SELECT capsule_id AS capsuleId, device_id AS deviceId,
                  title, content, unlock_at AS unlockAt, created_at AS createdAt,
                  status, unlocked_at AS unlockedAt
           FROM time_capsules WHERE device_id = ?
           ORDER BY unlock_at DESC, created_at DESC LIMIT 100`,
        ).bind(deviceId).all<{
          capsuleId: string;
          deviceId: string;
          title: string;
          content: string;
          unlockAt: string;
          createdAt: string;
          status: "sealed" | "unlocked";
          unlockedAt: string | null;
        }>();
        return json({
          capsules: (capsules.results ?? []).map((capsule) => ({
            ...capsule,
            content: capsule.status === "unlocked" ? capsule.content : null,
          })),
        });
      }

      if (url.pathname === capsulesPath && request.method === "POST") {
        const rawBody = await request.text();
        if (new TextEncoder().encode(rawBody).byteLength > 4096) {
          return json({ error: "time_capsule_too_large" }, 413);
        }
        let body: unknown;
        try { body = JSON.parse(rawBody); } catch { return json({ error: "invalid_json" }, 400); }
        if (!body || typeof body !== "object" || Array.isArray(body)) {
          return json({ error: "invalid_time_capsule" }, 400);
        }
        const candidate = body as Record<string, unknown>;
        if (Object.keys(candidate).length !== 3 ||
            typeof candidate.title !== "string" ||
            typeof candidate.content !== "string" ||
            typeof candidate.unlockAt !== "string") {
          return json({ error: "invalid_time_capsule" }, 400);
        }
        const title = candidate.title.trim();
        const content = candidate.content.trim();
        const unlockAtMs = Date.parse(candidate.unlockAt);
        const nowMs = Date.now();
        if (!title || title.length > 80 || !content || content.length > 2000 ||
            !Number.isFinite(unlockAtMs) ||
            new Date(unlockAtMs).toISOString() !== candidate.unlockAt ||
            unlockAtMs <= nowMs ||
            unlockAtMs > nowMs + 20 * 365 * 24 * 60 * 60 * 1000) {
          return json({ error: "invalid_time_capsule" }, 400);
        }

        const capsule = {
          capsuleId: crypto.randomUUID(),
          deviceId,
          title,
          content,
          unlockAt: candidate.unlockAt,
          createdAt: new Date().toISOString(),
          status: "sealed",
          unlockedAt: null,
        };
        await env.DB.prepare(
          `INSERT INTO time_capsules
           (capsule_id, device_id, title, content, unlock_at, created_at, status)
           VALUES (?, ?, ?, ?, ?, ?, 'sealed')`,
        ).bind(
          capsule.capsuleId,
          deviceId,
          capsule.title,
          capsule.content,
          capsule.unlockAt,
          capsule.createdAt,
        ).run();
        return json({ capsule: { ...capsule, content: null } }, 201);
      }

      if (url.pathname === `/api/v1/devices/${deviceId}/config` && request.method === "GET") {
        const row = await env.DB.prepare(
          `SELECT version, config_json AS configJson, updated_at AS updatedAt,
                  last_ack_version AS lastAckVersion, last_ack_status AS lastAckStatus,
                  last_ack_at AS lastAckAt, last_ack_error AS lastAckError
           FROM device_configurations WHERE device_id = ? LIMIT 1`,
        ).bind(deviceId).first<{ version: number; configJson: string; updatedAt: string; lastAckVersion: number; lastAckStatus: string; lastAckAt: string | null; lastAckError: string | null }>();
        return json({
          schemaVersion: 1,
          version: row?.version ?? 0,
          updatedAt: row?.updatedAt ?? null,
          applyStatus: row && row.lastAckVersion === row.version ? row.lastAckStatus : "pending",
          lastAckVersion: row?.lastAckVersion ?? 0,
          lastAckAt: row?.lastAckAt ?? null,
          lastAckError: row?.lastAckError ?? null,
          config: row ? JSON.parse(row.configJson) : DEFAULT_DEVICE_CONFIGURATION,
        });
      }

      if (url.pathname === `/api/v1/devices/${deviceId}/config` && request.method === "PUT") {
        const rawBody = await request.text();
        if (new TextEncoder().encode(rawBody).byteLength > 8192) {
          return json({ error: "configuration_too_large" }, 413);
        }
        let body: unknown;
        try { body = JSON.parse(rawBody); } catch { return json({ error: "invalid_json" }, 400); }
        if (!body || typeof body !== "object" || Array.isArray(body)) {
          return json({ error: "invalid_configuration_request" }, 400);
        }
        const requestBody = body as Record<string, unknown>;
        if (Object.keys(requestBody).length !== 2 ||
            !Object.prototype.hasOwnProperty.call(requestBody, "expectedVersion") ||
            !Object.prototype.hasOwnProperty.call(requestBody, "config") ||
            !Number.isInteger(requestBody.expectedVersion) ||
            (requestBody.expectedVersion as number) < 0 ||
            !validateDeviceConfiguration(requestBody.config)) {
          return json({ error: "invalid_configuration_request" }, 400);
        }

        const existing = await env.DB.prepare(
          "SELECT version FROM device_configurations WHERE device_id = ? LIMIT 1",
        ).bind(deviceId).first<{ version: number }>();
        const currentVersion = existing?.version ?? 0;
        if (currentVersion !== requestBody.expectedVersion) {
          return json({ error: "configuration_version_conflict", currentVersion }, 409);
        }

        const nextVersion = currentVersion + 1;
        const updatedAt = new Date().toISOString();
        const configJson = JSON.stringify(requestBody.config);
        try {
          if (currentVersion === 0) {
            await env.DB.prepare(
              `INSERT INTO device_configurations
               (device_id, version, schema_version, config_json, updated_at)
               VALUES (?, ?, 1, ?, ?)`,
            ).bind(deviceId, nextVersion, configJson, updatedAt).run();
          } else {
            const result = await env.DB.prepare(
              `UPDATE device_configurations
               SET version = ?, schema_version = 1, config_json = ?, updated_at = ?
               WHERE device_id = ? AND version = ?`,
            ).bind(nextVersion, configJson, updatedAt, deviceId, currentVersion).run();
            if (result.meta.changes !== 1) {
              const latest = await env.DB.prepare(
                "SELECT version FROM device_configurations WHERE device_id = ? LIMIT 1",
              ).bind(deviceId).first<{ version: number }>();
              return json({
                error: "configuration_version_conflict",
                currentVersion: latest?.version ?? 0,
              }, 409);
            }
          }
        } catch {
          const latest = await env.DB.prepare(
            "SELECT version FROM device_configurations WHERE device_id = ? LIMIT 1",
          ).bind(deviceId).first<{ version: number }>();
          return json({
            error: "configuration_version_conflict",
            currentVersion: latest?.version ?? 0,
          }, 409);
        }

        let connectedDevices = 0;
        try {
          const id = env.DEVICE_ROOMS.idFromName(deviceId);
          const stub = env.DEVICE_ROOMS.get(id);
          const pushed = await stub.fetch(new Request("https://device-room.internal/config", {
            method: "POST",
            headers: {
              "X-SH-Device-Id": deviceId,
              "X-SH-Client-Role": "worker",
              "Content-Type": "application/json",
            },
            body: JSON.stringify({
              schemaVersion: 1,
              version: nextVersion,
              updatedAt,
              config: requestBody.config,
            }),
          }));
          if (pushed.ok) {
            const result = await pushed.json() as { connectedDevices?: number };
            connectedDevices = result.connectedDevices ?? 0;
          }
        } catch {
          // The committed configuration remains available for device reconnect sync.
        }

        return json({
          schemaVersion: 1,
          version: nextVersion,
          updatedAt,
          applyStatus: "pending",
          config: requestBody.config,
          delivery: connectedDevices > 0 ? "pushed" : "stored_for_sync",
          connectedDevices,
        });
      }

      if (url.pathname === `/api/v1/devices/${deviceId}/credential/rotate` && request.method === "POST") {
        if (!await disconnectDeviceSockets(env, deviceId)) {
          return json({ error: "device_disconnect_failed" }, 503);
        }
        const credential = randomToken();
        const credentialHash = await sha256Hex(credential);
        await env.DB.prepare(
          `UPDATE devices
           SET credential_hash = ?, credential_version = credential_version + 1, last_seen_at = NULL
           WHERE id = ? AND revoked_at IS NULL`,
        ).bind(credentialHash, deviceId).run();
        const activeConnectionsDisconnected = await disconnectDeviceSockets(env, deviceId);
        return json({
          device: { id: deviceId },
          credential,
          activeConnectionsDisconnected,
          credentialNotice: "The previous credential is now invalid. Store this new credential securely; it is shown only once.",
        }, 201);
      }

      if (url.pathname === `/api/v1/devices/${deviceId}/revoke` && request.method === "POST") {
        if (!await disconnectDeviceSockets(env, deviceId)) {
          return json({ error: "device_disconnect_failed" }, 503);
        }
        await env.DB.prepare(
          "UPDATE devices SET revoked_at = ? WHERE id = ? AND revoked_at IS NULL",
        ).bind(new Date().toISOString(), deviceId).run();
        const activeConnectionsDisconnected = await disconnectDeviceSockets(env, deviceId);
        return json({
          device: { id: deviceId, status: "revoked" },
          activeConnectionsDisconnected,
        });
      }

      if (url.pathname === `/api/v1/devices/${deviceId}/messages`) {
        const id = env.DEVICE_ROOMS.idFromName(deviceId);
        const stub = env.DEVICE_ROOMS.get(id);
        const headers = new Headers(request.headers);
        headers.set("X-SH-Device-Id", deviceId);
        headers.set("X-SH-Client-Role", "web");
        const internalUrl = new URL(request.url);
        internalUrl.pathname = "/messages";
        return stub.fetch(new Request(internalUrl, { method: request.method, headers, body: request.body }));
      }
      return json({ error: "not_found" }, 404);
    }

    if (!url.pathname.startsWith("/api/") && !url.pathname.startsWith("/ws/")) {
      const asset = await env.ASSETS.fetch(request);
      if (request.method === "GET" && (url.pathname === "/" || url.pathname === "/index.html") && asset.ok) {
        let html = await asset.text();
        html = html.replace(
          "Sign in through the protected Cloudflare Access Email OTP page to open your SMART HEART dashboard.",
          "Sign in with your private SMART HEART owner account.",
        );
        const form = `<form id="owner-login-form" class="owner-login-form"><label for="owner-username">Username</label><input id="owner-username" name="username" value="owner" autocomplete="username" required><label for="owner-password">Password</label><input id="owner-password" name="password" type="password" autocomplete="current-password" required><button class="button primary" type="submit">Sign in</button><p id="owner-login-status" class="muted small" role="status"></p></form><button id="retry-auth" type="button" hidden aria-hidden="true"></button>`;
        const buttonStart = html.indexOf('<button id="retry-auth"');
        const buttonEnd = buttonStart < 0 ? -1 : html.indexOf("</button>", buttonStart);
        if (buttonStart >= 0 && buttonEnd >= 0) html = html.slice(0, buttonStart) + form + html.slice(buttonEnd + 9);
        const script = `<style>.owner-login-form{display:grid;gap:10px;max-width:360px;margin-top:22px}.owner-login-form input{width:100%;padding:13px;border:1px solid #39434d;border-radius:10px;background:#101820;color:#fff}.owner-login-form label{font-size:13px;color:#c6cbd1}.owner-login-form button{margin-top:8px}</style><script>(function(){const f=document.getElementById('owner-login-form');if(!f)return;f.addEventListener('submit',async function(e){e.preventDefault();const status=document.getElementById('owner-login-status');const button=f.querySelector('button');button.disabled=true;status.textContent='Signing in…';try{const response=await fetch('/api/v1/auth/login',{method:'POST',credentials:'same-origin',headers:{'Content-Type':'application/json'},body:JSON.stringify({username:document.getElementById('owner-username').value.trim(),password:document.getElementById('owner-password').value})});const data=await response.json().catch(()=>({}));if(!response.ok)throw new Error(data.error==='too_many_login_attempts'?'Too many attempts. Try again in 15 minutes.':data.error==='owner_not_initialized'?'Owner account is not configured yet.':'Username or password is incorrect.');location.reload()}catch(error){status.textContent=error.message;button.disabled=false}})})();</script>`;
        html = html.replace("</body>", script + "</body>");
        const headers = new Headers(asset.headers);
        headers.delete("content-length");
        headers.delete("content-encoding");
        headers.delete("etag");
        return new Response(html, { status: asset.status, headers });
      }
      return asset;
    }

    const deviceId = deviceIdFromPath(url.pathname);
    if (!deviceId || !DEVICE_ID_PATTERN.test(deviceId)) {
      return json({ error: "not_found" }, 404);
    }

    const deviceMediaMatch = url.pathname.match(
      new RegExp(`^/api/devices/${deviceId}/media/([0-9a-f-]{36})/content$`, "i"),
    );
    if (deviceMediaMatch) {
      if (request.method !== "GET") return json({ error: "method_not_allowed" }, 405);
      if (!await deviceFor(request, env, deviceId)) return json({ error: "unauthorized" }, 401);
      return getDeviceMediaContent(env, deviceId, deviceMediaMatch[1]);
    }

    if (url.pathname === `/api/devices/${deviceId}/config`) {
      if (request.method !== "GET") return json({ error: "method_not_allowed" }, 405);
      if (!await deviceFor(request, env, deviceId)) return json({ error: "unauthorized" }, 401);
      const row = await env.DB.prepare(
        `SELECT version, config_json AS configJson, updated_at AS updatedAt,
                last_ack_version AS lastAckVersion, last_ack_status AS lastAckStatus,
                last_ack_at AS lastAckAt, last_ack_error AS lastAckError
         FROM device_configurations WHERE device_id = ? LIMIT 1`,
      ).bind(deviceId).first<{ version: number; configJson: string; updatedAt: string }>();
      return json({
        schemaVersion: 1,
        version: row?.version ?? 0,
        updatedAt: row?.updatedAt ?? null,
        config: row ? JSON.parse(row.configJson) : DEFAULT_DEVICE_CONFIGURATION,
      });
    }

    if (url.pathname === `/api/devices/${deviceId}/quick-actions`) {
      if (request.method !== "GET") return json({ error: "method_not_allowed" }, 405);
      if (!await deviceFor(request, env, deviceId)) return json({ error: "unauthorized" }, 401);
      const id = env.DEVICE_ROOMS.idFromName(deviceId);
      const stub = env.DEVICE_ROOMS.get(id);
      const headers = new Headers(request.headers);
      headers.set("X-SH-Device-Id", deviceId);
      headers.set("X-SH-Client-Role", "device");
      const catalogUrl = new URL(request.url);
      catalogUrl.pathname = "/quick-actions";
      return stub.fetch(new Request(catalogUrl, { method: "GET", headers }));
    }

    const isDeviceWebSocket = url.pathname === `/ws/device/devices/${deviceId}`;
    const isOwnerWebSocket = url.pathname === `/ws/owner/devices/${deviceId}`;
    if (isDeviceWebSocket || isOwnerWebSocket) {
      if (request.headers.get("Upgrade")?.toLowerCase() !== "websocket") {
        return json({ error: "websocket_upgrade_required" }, 426);
      }

      let role: "device" | "web";
      if (isDeviceWebSocket) {
        if (!await deviceFor(request, env, deviceId)) {
          return json({ error: "unauthorized" }, 401);
        }
        role = "device";
      } else {
        if (!sameOrigin(request)) return json({ error: "cross_origin_request_denied" }, 403);
        const ownerEmail = await ownerEmailFor(request, env);
        if (!ownerEmail || !await ownerOwnsDevice(env, ownerEmail, deviceId)) {
          return json({ error: "unauthorized" }, 401);
        }
        role = "web";
      }

      const id = env.DEVICE_ROOMS.idFromName(deviceId);
      const stub = env.DEVICE_ROOMS.get(id);
      const headers = new Headers(request.headers);
      headers.set("X-SH-Device-Id", deviceId);
      headers.set("X-SH-Client-Role", role);
      const roomUrl = new URL(request.url);
      roomUrl.pathname = "/ws";
      roomUrl.search = "";
      return stub.fetch(new Request(roomUrl, { method: "GET", headers }));
    }

    return json({ error: "not_found" }, 404);
  },
};
