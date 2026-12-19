import { DeviceRoom } from "./device-room";

export { DeviceRoom };

interface Env {
  DEVICE_ROOMS: DurableObjectNamespace;
  API_TOKEN: string;
  DEVICE_TOKEN: string;
}

const DEVICE_ID_PATTERN = /^[A-Za-z0-9_-]{1,64}$/;

function json(data: unknown, status = 200): Response {
  return Response.json(data, {
    status,
    headers: { "Cache-Control": "no-store" },
  });
}

function authorized(request: Request, expected: string | undefined): boolean {
  if (!expected) return false;
  const supplied = request.headers.get("Authorization") ?? "";
  const expectedHeader = `Bearer ${expected}`;
  if (supplied.length !== expectedHeader.length) return false;

  let difference = 0;
  for (let index = 0; index < supplied.length; index += 1) {
    difference |= supplied.charCodeAt(index) ^ expectedHeader.charCodeAt(index);
  }
  return difference === 0;
}

function deviceIdFromPath(pathname: string): string | null {
  const match = pathname.match(/^\/(?:api\/|ws\/)?devices\/([A-Za-z0-9_-]{1,64})(?:\/|$)/);
  return match?.[1] ?? null;
}

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    const url = new URL(request.url);

    if (request.method === "GET" && url.pathname === "/health") {
      return json({ service: "smart-heart-cloud", status: "ok", protocolVersion: 1 });
    }

    const deviceId = deviceIdFromPath(url.pathname);
    if (!deviceId || !DEVICE_ID_PATTERN.test(deviceId)) {
      return json({ error: "not_found" }, 404);
    }

    const isWebSocket = url.pathname === `/ws/devices/${deviceId}`;
    const isMessagesRoute = url.pathname === `/api/devices/${deviceId}/messages`;
    const isQuickActionsRoute = url.pathname === `/api/devices/${deviceId}/quick-actions`;

    if (isWebSocket) {
      const role = url.searchParams.get("role");
      if (request.headers.get("Upgrade")?.toLowerCase() !== "websocket") {
        return json({ error: "websocket_upgrade_required" }, 426);
      }

      if (role === "device") {
        if (!authorized(request, env.DEVICE_TOKEN)) {
          return json({ error: "unauthorized" }, env.DEVICE_TOKEN ? 401 : 503);
        }
      } else if (role === "web") {
        if (!authorized(request, env.API_TOKEN)) {
          return json({ error: "unauthorized" }, env.API_TOKEN ? 401 : 503);
        }
      } else {
        return json({ error: "invalid_role" }, 400);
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

    if (isMessagesRoute) {
      if (!authorized(request, env.API_TOKEN)) {
        return json({ error: "unauthorized" }, env.API_TOKEN ? 401 : 503);
      }

      const id = env.DEVICE_ROOMS.idFromName(deviceId);
      const stub = env.DEVICE_ROOMS.get(id);
      const headers = new Headers(request.headers);
      headers.set("X-SH-Device-Id", deviceId);
      return stub.fetch(new Request(request, { headers }));
    }

    if (isQuickActionsRoute) {
      if (request.method !== "GET") {
        return json({ error: "method_not_allowed" }, 405);
      }
      if (!authorized(request, env.DEVICE_TOKEN)) {
        return json({ error: "unauthorized" }, env.DEVICE_TOKEN ? 401 : 503);
      }

      const id = env.DEVICE_ROOMS.idFromName(deviceId);
      const stub = env.DEVICE_ROOMS.get(id);
      const headers = new Headers(request.headers);
      headers.set("X-SH-Device-Id", deviceId);
      headers.set("X-SH-Client-Role", "device");
      const catalogUrl = new URL(request.url);
      catalogUrl.pathname = "/quick-actions";
      return stub.fetch(new Request(catalogUrl, { method: "GET", headers }));
    }

    return json({ error: "not_found" }, 404);
  },
};
