import { DeviceRoom } from "./device-room";
import { getDeviceMediaContent, handleOwnerMediaRequest } from "./media";
import {
  DEFAULT_DEVICE_CONFIGURATION,
  validateDeviceConfiguration,
} from "./device-config";
import {
  constantTimeEqual,
  deviceFor,
  ownerEmailFor,
  ownerOwnsDevice,
  sha256Hex,
  verifyAccessIdentity,
  type AuthEnv,
} from "./auth";

export { DeviceRoom };

interface Env extends AuthEnv {
  MEDIA_BUCKET: R2Bucket;
  DEVICE_ROOMS: DurableObjectNamespace;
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

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    const url = new URL(request.url);

    if (request.method === "GET" && url.pathname === "/health") {
      return json({ service: "smart-heart-cloud", status: "ok", protocolVersion: 1 });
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

    if (url.pathname.startsWith("/api/v1/")) {
      if (request.method !== "GET" && !sameOrigin(request)) {
        return json({ error: "cross_origin_request_denied" }, 403);
      }
      const ownerEmail = await requireOwner(request, env);
      if (ownerEmail instanceof Response) return ownerEmail;

      if (url.pathname === "/api/v1/auth/me" && request.method === "GET") {
        return json({ owner: { email: ownerEmail } });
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
        new RegExp(`^/api/v1/devices/${deviceId}/media/([0-9a-f-]{36})/previewimport { DeviceRoom } from "./device-room";
import { getDeviceMediaContent, handleOwnerMediaRequest } from "./media";
import {
  DEFAULT_DEVICE_CONFIGURATION,
  validateDeviceConfiguration,
} from "./device-config";
import {
  constantTimeEqual,
  deviceFor,
  ownerEmailFor,
  ownerOwnsDevice,
  sha256Hex,
  verifyAccessIdentity,
  type AuthEnv,
} from "./auth";

export { DeviceRoom };

interface Env extends AuthEnv {
  MEDIA_BUCKET: R2Bucket;
  DEVICE_ROOMS: DurableObjectNamespace;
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

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    const url = new URL(request.url);

    if (request.method === "GET" && url.pathname === "/health") {
      return json({ service: "smart-heart-cloud", status: "ok", protocolVersion: 1 });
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

    if (url.pathname.startsWith("/api/v1/")) {
      if (request.method !== "GET" && !sameOrigin(request)) {
        return json({ error: "cross_origin_request_denied" }, 403);
      }
      const ownerEmail = await requireOwner(request, env);
      if (ownerEmail instanceof Response) return ownerEmail;

      if (url.pathname === "/api/v1/auth/me" && request.method === "GET") {
        return json({ owner: { email: ownerEmail } });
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
, "i"),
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
      return env.ASSETS.fetch(request);
    }

    const deviceId = deviceIdFromPath(url.pathname);
    if (!deviceId || !DEVICE_ID_PATTERN.test(deviceId)) {
      return json({ error: "not_found" }, 404);
    }

    const deviceMediaMatch = url.pathname.match(
      new RegExp(`^/api/devices/${deviceId}/media/([0-9a-f-]{36})/contentimport { DeviceRoom } from "./device-room";
import { getDeviceMediaContent, handleOwnerMediaRequest } from "./media";
import {
  DEFAULT_DEVICE_CONFIGURATION,
  validateDeviceConfiguration,
} from "./device-config";
import {
  constantTimeEqual,
  deviceFor,
  ownerEmailFor,
  ownerOwnsDevice,
  sha256Hex,
  verifyAccessIdentity,
  type AuthEnv,
} from "./auth";

export { DeviceRoom };

interface Env extends AuthEnv {
  MEDIA_BUCKET: R2Bucket;
  DEVICE_ROOMS: DurableObjectNamespace;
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

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    const url = new URL(request.url);

    if (request.method === "GET" && url.pathname === "/health") {
      return json({ service: "smart-heart-cloud", status: "ok", protocolVersion: 1 });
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

    if (url.pathname.startsWith("/api/v1/")) {
      if (request.method !== "GET" && !sameOrigin(request)) {
        return json({ error: "cross_origin_request_denied" }, 403);
      }
      const ownerEmail = await requireOwner(request, env);
      if (ownerEmail instanceof Response) return ownerEmail;

      if (url.pathname === "/api/v1/auth/me" && request.method === "GET") {
        return json({ owner: { email: ownerEmail } });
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
        new RegExp(`^/api/v1/devices/${deviceId}/media/([0-9a-f-]{36})/previewimport { DeviceRoom } from "./device-room";
import { getDeviceMediaContent, handleOwnerMediaRequest } from "./media";
import {
  DEFAULT_DEVICE_CONFIGURATION,
  validateDeviceConfiguration,
} from "./device-config";
import {
  constantTimeEqual,
  deviceFor,
  ownerEmailFor,
  ownerOwnsDevice,
  sha256Hex,
  verifyAccessIdentity,
  type AuthEnv,
} from "./auth";

export { DeviceRoom };

interface Env extends AuthEnv {
  MEDIA_BUCKET: R2Bucket;
  DEVICE_ROOMS: DurableObjectNamespace;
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

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    const url = new URL(request.url);

    if (request.method === "GET" && url.pathname === "/health") {
      return json({ service: "smart-heart-cloud", status: "ok", protocolVersion: 1 });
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

    if (url.pathname.startsWith("/api/v1/")) {
      if (request.method !== "GET" && !sameOrigin(request)) {
        return json({ error: "cross_origin_request_denied" }, 403);
      }
      const ownerEmail = await requireOwner(request, env);
      if (ownerEmail instanceof Response) return ownerEmail;

      if (url.pathname === "/api/v1/auth/me" && request.method === "GET") {
        return json({ owner: { email: ownerEmail } });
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
, "i"),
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
      return env.ASSETS.fetch(request);
    }

    const deviceId = deviceIdFromPath(url.pathname);
    if (!deviceId || !DEVICE_ID_PATTERN.test(deviceId)) {
      return json({ error: "not_found" }, 404);
    }

, "i"),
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
