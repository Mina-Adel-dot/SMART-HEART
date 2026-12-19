import { DeviceRoom } from "./device-room";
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
  DEVICE_ROOMS: DurableObjectNamespace;
  ASSETS: Fetcher;
}

const DEVICE_ID_PATTERN = /^[A-Za-z0-9_-]{1,64}$/;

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
