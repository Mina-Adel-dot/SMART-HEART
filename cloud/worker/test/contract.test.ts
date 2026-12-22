import { exports } from "cloudflare:workers";
import { describe, expect, it } from "vitest";
import { DEFAULT_DEVICE_CONFIGURATION } from "../src/device-config";
import { ownerHeaders, seedDevice, seedOwner } from "./test-helpers";

const FIRMWARE_QUICK_ACTION_IDS = [
  "thinking_of_you",
  "miss_you",
  "thank_you",
  "good_night",
  "send_message",
];

describe("SMART HEART cross-layer compatibility contracts", () => {
  it("keeps device and owner authentication strictly separated across HTTP and WebSocket routes", async () => {
    await seedOwner();
    const deviceId = `auth-sep-${crypto.randomUUID()}`;
    const deviceToken = await seedDevice(deviceId);
    const owner = await ownerHeaders();

    // Device bearer credential must not access owner /api/v1/* endpoints.
    for (const path of [
      `/api/v1/auth/me`,
      `/api/v1/devices`,
      `/api/v1/devices/${deviceId}/messages`,
      `/api/v1/devices/${deviceId}/config`,
      `/api/v1/devices/${deviceId}/time-capsules`,
    ]) {
      const response = await exports.default.fetch(`http://localhost${path}`, {
        headers: { Authorization: `Bearer ${deviceToken}` },
      });
      expect(response.status, `device token should be rejected on ${path}`).toBe(401);
    }

    // Device bearer credential must not open owner WebSocket.
    const deviceOnOwnerWs = await exports.default.fetch(
      `http://localhost/ws/owner/devices/${deviceId}`,
      { headers: { Authorization: `Bearer ${deviceToken}`, Upgrade: "websocket" } },
    );
    expect(deviceOnOwnerWs.status).toBe(401);

    // Owner Access JWT must not access device-only endpoints or device WebSocket.
    for (const path of [
      `/api/devices/${deviceId}/quick-actions`,
      `/api/devices/${deviceId}/config`,
    ]) {
      const response = await exports.default.fetch(`http://localhost${path}`, {
        headers: owner,
      });
      expect(response.status, `owner JWT should be rejected on ${path}`).toBe(401);
    }

    const ownerOnDeviceWs = await exports.default.fetch(
      `http://localhost/ws/device/devices/${deviceId}`,
      { headers: { ...owner, Upgrade: "websocket" } },
    );
    expect(ownerOnDeviceWs.status).toBe(401);
  });

  it("enforces device-scoped authorization for device bearer credentials", async () => {
    await seedOwner();
    const deviceA = `scope-a-${crypto.randomUUID()}`;
    const deviceB = `scope-b-${crypto.randomUUID()}`;
    const tokenA = await seedDevice(deviceA);
    await seedDevice(deviceB);

    const crossConfig = await exports.default.fetch(
      `http://localhost/api/devices/${deviceB}/config`,
      { headers: { Authorization: `Bearer ${tokenA}` } },
    );
    expect(crossConfig.status).toBe(401);

    const crossCatalog = await exports.default.fetch(
      `http://localhost/api/devices/${deviceB}/quick-actions`,
      { headers: { Authorization: `Bearer ${tokenA}` } },
    );
    expect(crossCatalog.status).toBe(401);

    const crossWs = await exports.default.fetch(
      `http://localhost/ws/device/devices/${deviceB}`,
      { headers: { Authorization: `Bearer ${tokenA}`, Upgrade: "websocket" } },
    );
    expect(crossWs.status).toBe(401);
  });

  it("matches the firmware quick-action ID catalog exactly", async () => {
    await seedOwner();
    const deviceId = `catalog-sync-${crypto.randomUUID()}`;
    const token = await seedDevice(deviceId);

    const response = await exports.default.fetch(
      `http://localhost/api/devices/${deviceId}/quick-actions`,
      { headers: { Authorization: `Bearer ${token}` } },
    );
    expect(response.status).toBe(200);
    const body = await response.json() as {
      schemaVersion: number;
      catalogVersion: number;
      quickActions: Array<{ id: string; label: string }>;
    };
    expect(body.schemaVersion).toBe(1);
    expect(body.catalogVersion).toBe(1);
    expect(body.quickActions.map((item) => item.id)).toEqual(FIRMWARE_QUICK_ACTION_IDS);
  });

  it("emits command.config with the exact 4-key contract expected by firmware", async () => {
    await seedOwner();
    const deviceId = `cfg-contract-${crypto.randomUUID()}`;
    const token = await seedDevice(deviceId);
    const owner = await ownerHeaders();

    const update = await exports.default.fetch(
      `http://localhost/api/v1/devices/${deviceId}/config`,
      {
        method: "PUT",
        headers: { ...owner, "Content-Type": "application/json" },
        body: JSON.stringify({ expectedVersion: 0, config: DEFAULT_DEVICE_CONFIGURATION }),
      },
    );
    expect(update.status).toBe(200);

    const wsResponse = await exports.default.fetch(
      `http://localhost/ws/device/devices/${deviceId}`,
      { headers: { Authorization: `Bearer ${token}`, Upgrade: "websocket" } },
    );
    expect(wsResponse.status).toBe(101);
    const socket = wsResponse.webSocket;
    if (!socket) throw new Error("Expected device WebSocket");
    const firstFramePromise = new Promise<MessageEvent>((resolve) => {
      socket.addEventListener("message", resolve, { once: true });
    });
    socket.accept();
    try {
      const frame = JSON.parse((await firstFramePromise).data as string) as {
        type: string;
        payload: Record<string, unknown>;
      };
      expect(frame.type).toBe("command.config");
      expect(Object.keys(frame.payload).sort()).toEqual([
        "config",
        "schemaVersion",
        "updatedAt",
        "version",
      ]);
      const cfg = frame.payload.config as Record<string, unknown>;
      expect(Object.keys(cfg).sort()).toEqual([
        "ambient",
        "lighting",
        "privacy",
        "schemaVersion",
      ]);
      expect(cfg.schemaVersion).toBe(1);
      expect(Object.keys(cfg.lighting as object).sort()).toEqual([
        "brightness",
        "color",
        "effect",
        "mode",
        "periodMs",
        "preset",
      ]);
      expect(Object.keys(cfg.ambient as object).sort()).toEqual(["enabled", "quietHours"]);
      expect(Object.keys(cfg.privacy as object).sort()).toEqual([
        "hideSecretMessagePreviews",
        "pinEnabled",
      ]);
    } finally {
      socket.close(1000, "done");
    }
  });

  it("handles rejected and conflicting config.ack frames safely", async () => {
    await seedOwner();
    const deviceId = `cfg-ack-neg-${crypto.randomUUID()}`;
    const token = await seedDevice(deviceId);
    const owner = await ownerHeaders();

    await exports.default.fetch(`http://localhost/api/v1/devices/${deviceId}/config`, {
      method: "PUT",
      headers: { ...owner, "Content-Type": "application/json" },
      body: JSON.stringify({ expectedVersion: 0, config: DEFAULT_DEVICE_CONFIGURATION }),
    });

    const wsResponse = await exports.default.fetch(
      `http://localhost/ws/device/devices/${deviceId}`,
      { headers: { Authorization: `Bearer ${token}`, Upgrade: "websocket" } },
    );
    const socket = wsResponse.webSocket;
    if (!socket) throw new Error("Expected device WebSocket");

    const received: Array<{ type: string; code?: string; payload?: Record<string, unknown> }> = [];
    const waitForCount = (count: number) =>
      new Promise<void>((resolve) => {
        const check = () => {
          if (received.length >= count) resolve();
        };
        socket.addEventListener("message", (event) => {
          received.push(JSON.parse(event.data as string));
          check();
        });
        check();
      });
    const threeMessages = waitForCount(3);
    socket.accept();
    try {
      // First message is replayed command.config; now send rejected ack for version 1.
      socket.send(JSON.stringify({
        type: "config.ack",
        payload: {
          schemaVersion: 1,
          deviceId,
          version: 1,
          status: "rejected",
          receivedAt: new Date().toISOString(),
          errorCode: "invalid_configuration",
        },
      }));
      // Conflicting status for same version must be rejected.
      socket.send(JSON.stringify({
        type: "config.ack",
        payload: {
          schemaVersion: 1,
          deviceId,
          version: 1,
          status: "applied",
          receivedAt: new Date().toISOString(),
        },
      }));
      await threeMessages;
      expect(received[0].type).toBe("command.config");
      expect(received[1].type).toBe("config.ack.received");
      expect(received[1].payload?.status).toBe("rejected");
      expect(received[2]).toMatchObject({
        type: "error",
        code: "configuration_ack_conflict",
      });
    } finally {
      socket.close(1000, "done");
    }
  });

  it("ignores device-protocol frames sent by an owner WebSocket client", async () => {
    await seedOwner();
    const deviceId = `web-role-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const owner = await ownerHeaders();

    const wsResponse = await exports.default.fetch(
      `http://localhost/ws/owner/devices/${deviceId}`,
      { headers: { ...owner, Upgrade: "websocket" } },
    );
    expect(wsResponse.status).toBe(101);
    const socket = wsResponse.webSocket;
    if (!socket) throw new Error("Expected web WebSocket");
    socket.accept();
    try {
      socket.send(JSON.stringify({
        type: "device.quick_action",
        payload: {
          schemaVersion: 1,
          eventId: crypto.randomUUID(),
          deviceId,
          quickActionId: "miss_you",
          catalogVersion: 1,
          createdAt: new Date().toISOString(),
        },
      }));
      // Allow Worker to process the frame, then confirm no message was persisted.
      await new Promise((resolve) => setTimeout(resolve, 50));
      const history = await (await exports.default.fetch(
        `http://localhost/api/v1/devices/${deviceId}/messages`,
        { headers: owner },
      )).json() as { messages: unknown[] };
      expect(history.messages).toHaveLength(0);
    } finally {
      socket.close(1000, "done");
    }
  });

  it("documents the UTF-8 4-byte emoji message size discrepancy versus firmware 8 KiB frame cap", async () => {
    await seedOwner();
    const deviceId = `utf8-cap-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const owner = await ownerHeaders();

    // 1000 heart-face emojis = 2000 UTF-16 code units (passes Cloud limit)
    // and 4000 UTF-8 bytes. Using 2000 BMP 3-byte chars ("❤" = 3 bytes UTF-8,
    // 1 UTF-16 unit) is 6000 bytes + envelope < 8192. Using 1500 U+2764 ("❤")
    // passes Cloud, while 2000 3-byte chars stay under 8192. However, 1000
    // 4-byte astral emojis (2000 UTF-16 units) fit in 4200 bytes. So Cloud's
    // 2000 UTF-16 unit cap actually keeps ALL valid JS strings <= ~6200 UTF-8 bytes!
    const maxBmpThreeByte = "❤".repeat(2000);
    const response = await exports.default.fetch(
      `http://localhost/api/v1/devices/${deviceId}/messages`,
      {
        method: "POST",
        headers: { ...owner, "Content-Type": "application/json", "Idempotency-Key": crypto.randomUUID() },
        body: JSON.stringify({ content: maxBmpThreeByte }),
      },
    );
    expect(response.status).toBe(201);
    const created = await response.json() as { command: Record<string, unknown> };
    const serializedBytes = new TextEncoder().encode(
      JSON.stringify({ type: "command.message", payload: created.command }),
    ).byteLength;
    expect(serializedBytes).toBeLessThanOrEqual(8192);
  });
});
