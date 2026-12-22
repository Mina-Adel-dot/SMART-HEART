import { env, runInDurableObject } from "cloudflare:test";
import { exports } from "cloudflare:workers";
import { describe, expect, it } from "vitest";
import { DEFAULT_DEVICE_CONFIGURATION } from "../src/device-config";
import { ownerHeaders, seedDevice, seedOwner } from "./test-helpers";

const MAX_FRAME_BYTES = 8_192;
const ENCODER = new TextEncoder();

async function connectDeviceSocket(deviceId: string, token: string) {
  const response = await exports.default.fetch(
    `http://localhost/ws/device/devices/${deviceId}`,
    { headers: { Authorization: `Bearer ${token}`, Upgrade: "websocket" } },
  );
  expect(response.status).toBe(101);
  const socket = response.webSocket;
  if (!socket) throw new Error("Expected a device WebSocket connection");
  const received: string[] = [];
  socket.addEventListener("message", (event) => {
    received.push(String(event.data));
  });
  socket.accept();
  return { socket, received };
}

async function waitForMessages(received: string[], count: number, timeoutMs = 2000): Promise<void> {
  const deadline = Date.now() + timeoutMs;
  while (received.length < count && Date.now() < deadline) {
    await new Promise((resolve) => setTimeout(resolve, 10));
  }
  expect(received.length).toBeGreaterThanOrEqual(count);
}

async function postMessage(
  deviceId: string,
  content: string,
  options: { sender?: string; idempotencyKey?: string } = {},
) {
  return exports.default.fetch(`http://localhost/api/v1/devices/${deviceId}/messages`, {
    method: "POST",
    headers: {
      ...(await ownerHeaders()),
      "Content-Type": "application/json",
      "Idempotency-Key": options.idempotencyKey ?? crypto.randomUUID(),
    },
    body: JSON.stringify({
      content,
      ...(options.sender !== undefined ? { sender: options.sender } : {}),
    }),
  });
}

async function getMessages(deviceId: string) {
  return exports.default.fetch(`http://localhost/api/v1/devices/${deviceId}/messages`, {
    headers: await ownerHeaders(),
  });
}

function measureAsciiCommandFrameOverhead(deviceId: string, sender: string): number {
  const sample = {
    type: "command.message",
    payload: {
      schemaVersion: 1,
      eventId: "00000000-0000-4000-8000-000000000000",
      deviceId,
      messageId: "11111111-1111-4111-8111-111111111111",
      createdAt: "2026-12-22T00:00:00.000Z",
      sender,
      content: "",
      delivery: "pending",
    },
  };
  return ENCODER.encode(JSON.stringify(sample)).byteLength;
}

describe("SMART HEART outbound WebSocket frame-size and DO validation", () => {
  it("rejects 2000 U+0001 control characters before persistence", async () => {
    await seedOwner();
    const deviceId = `ctrl-chars-${crypto.randomUUID()}`;
    const token = await seedDevice(deviceId);
    const { socket, received } = await connectDeviceSocket(deviceId, token);
    try {
      const content = "\u0001".repeat(2000);
      const response = await postMessage(deviceId, content);
      expect(response.status).toBe(413);
      const error = await response.json() as { error: string; maxBytes: number; actualBytes: number };
      expect(error.error).toBe("message_frame_too_large");
      expect(error.maxBytes).toBe(MAX_FRAME_BYTES);
      expect(error.actualBytes).toBeGreaterThan(MAX_FRAME_BYTES);

      // Must not be persisted in DO storage.
      const history = await (await getMessages(deviceId)).json() as { messages: unknown[] };
      expect(history.messages).toHaveLength(0);

      // Must not be sent to connected device.
      await new Promise((resolve) => setTimeout(resolve, 40));
      expect(received).toHaveLength(0);
    } finally {
      socket.close(1000, "done");
    }
  });

  it("accepts and replays valid Unicode messages within 8192 bytes (BMP multibyte and astral)", async () => {
    await seedOwner();
    const deviceId = `unicode-ok-${crypto.randomUUID()}`;
    const token = await seedDevice(deviceId);

    const bmpMessage = "❤".repeat(2000);
    const bmpResponse = await postMessage(deviceId, bmpMessage);
    expect(bmpResponse.status).toBe(201);

    // 1900 astral 4-byte emoji = 1900 code points, 3800 UTF-16 units, ~7820 UTF-8 bytes (< 8192).
    const astralMessage = "🥰".repeat(1900);
    const astralResponse = await postMessage(deviceId, astralMessage);
    expect(astralResponse.status).toBe(201);

    // 2000 astral 4-byte emoji = 2000 code points, ~8220 UTF-8 bytes (> 8192) -> rejected before persistence.
    const oversizedAstral = "🥰".repeat(2000);
    const oversizedAstralResponse = await postMessage(deviceId, oversizedAstral);
    expect(oversizedAstralResponse.status).toBe(413);
    expect((await oversizedAstralResponse.json() as { error: string }).error).toBe("message_frame_too_large");

    const { socket, received } = await connectDeviceSocket(deviceId, token);
    try {
      await waitForMessages(received, 2);
      expect(received).toHaveLength(2);
      for (const raw of received) {
        expect(ENCODER.encode(raw).byteLength).toBeLessThanOrEqual(MAX_FRAME_BYTES);
        const parsed = JSON.parse(raw) as { type: string; payload: { content: string } };
        expect(parsed.type).toBe("command.message");
      }
    } finally {
      socket.close(1000, "done");
    }
  });

  it("rejects messages containing lone UTF-16 surrogates before persistence", async () => {
    await seedOwner();
    const deviceId = `surrogate-${crypto.randomUUID()}`;
    await seedDevice(deviceId);

    const response = await exports.default.fetch(
      `http://localhost/api/v1/devices/${deviceId}/messages`,
      {
        method: "POST",
        headers: {
          ...(await ownerHeaders()),
          "Content-Type": "application/json",
          "Idempotency-Key": crypto.randomUUID(),
        },
        body: '{"content":"bad \\ud800 surrogate"}',
      },
    );
    expect(response.status).toBe(400);
    expect(await response.json()).toEqual({ error: "invalid_message_payload" });

    const history = await (await getMessages(deviceId)).json() as { messages: unknown[] };
    expect(history.messages).toHaveLength(0);
  });

  it("enforces exact 8192-byte limit and rejects 8193-byte frames identically on live send", async () => {
    await seedOwner();
    const deviceId = "exact-frame-limit-device";
    const sender = "Web App";
    const token = await seedDevice(deviceId);
    const { socket, received } = await connectDeviceSocket(deviceId, token);
    try {
      const overhead = measureAsciiCommandFrameOverhead(deviceId, sender);
      // Combine JSON-escaped U+0001 (6 bytes serialized each) with 'a' (1 byte each)
      // to stay well under the 2000 code-point cap while hitting exact 8192 and 8193 bytes.
      const remaining = MAX_FRAME_BYTES - overhead;
      const ctrlCount = Math.floor(remaining / 6);
      const padCount = remaining - ctrlCount * 6;
      const exactContent = `${"\u0001".repeat(ctrlCount)}${"a".repeat(padCount)}`;
      expect(exactContent.length).toBeLessThanOrEqual(2000);
      expect(overhead + ctrlCount * 6 + padCount).toBe(MAX_FRAME_BYTES);

      const exactResponse = await postMessage(deviceId, exactContent, { sender });
      expect(exactResponse.status).toBe(201);
      await waitForMessages(received, 1);
      expect(ENCODER.encode(received[0]).byteLength).toBe(MAX_FRAME_BYTES);

      // Exactly 1 byte over the 8192-byte limit (8193 bytes).
      const overContent = `${exactContent}a`;
      expect(overContent.length).toBeLessThanOrEqual(2000);
      expect(overhead + ctrlCount * 6 + padCount + 1).toBe(MAX_FRAME_BYTES + 1);

      const overResponse = await postMessage(deviceId, overContent, { sender });
      expect(overResponse.status).toBe(413);
      const overError = await overResponse.json() as { error: string; actualBytes: number };
      expect(overError.error).toBe("message_frame_too_large");
      expect(overError.actualBytes).toBe(MAX_FRAME_BYTES + 1);

      // Only the 8192-byte message should exist and have been sent.
      const history = await (await getMessages(deviceId)).json() as { messages: unknown[] };
      expect(history.messages).toHaveLength(1);
      await new Promise((resolve) => setTimeout(resolve, 40));
      expect(received).toHaveLength(1);
    } finally {
      socket.close(1000, "done");
    }

    // Reconnect replay must also accept and deliver the exact 8192-byte frame unchanged.
    const reconnected = await connectDeviceSocket(deviceId, token);
    try {
      await waitForMessages(reconnected.received, 1);
      expect(ENCODER.encode(reconnected.received[0]).byteLength).toBe(MAX_FRAME_BYTES);
    } finally {
      reconnected.socket.close(1000, "done");
    }
  });

  it("isolates oversized legacy pending messages on reconnect while preserving them and replaying later valid messages", async () => {
    await seedOwner();
    const deviceId = `legacy-oversized-${crypto.randomUUID()}`;
    const token = await seedDevice(deviceId);
    const oversizedEventId = crypto.randomUUID();
    const oversizedMessageId = crypto.randomUUID();
    const oversizedKey = crypto.randomUUID();
    const validEventId = crypto.randomUUID();
    const validMessageId = crypto.randomUUID();

    // Inject a legacy oversized pending row followed by a valid pending row directly in DO SQLite.
    const stub = env.DEVICE_ROOMS.get(env.DEVICE_ROOMS.idFromName(deviceId));
    await runInDurableObject(stub, async (_instance, state) => {
      state.storage.sql.exec(
        `INSERT INTO messages
         (event_id, message_id, idempotency_key, device_id, created_at, sender, content, delivery)
         VALUES (?, ?, ?, ?, ?, ?, ?, 'pending')`,
        oversizedEventId,
        oversizedMessageId,
        oversizedKey,
        deviceId,
        "2026-12-22T00:00:00.000Z",
        "Web App",
        "\u0001".repeat(2000),
      );
      state.storage.sql.exec(
        `INSERT INTO messages
         (event_id, message_id, idempotency_key, device_id, created_at, sender, content, delivery)
         VALUES (?, ?, ?, ?, ?, ?, ?, 'pending')`,
        validEventId,
        validMessageId,
        crypto.randomUUID(),
        deviceId,
        "2026-12-22T00:01:00.000Z",
        "Web App",
        "Valid message after oversized legacy record",
      );
    });

    const { socket, received } = await connectDeviceSocket(deviceId, token);
    try {
      await waitForMessages(received, 2);
      const frames = received.map((raw) => {
        expect(ENCODER.encode(raw).byteLength).toBeLessThanOrEqual(MAX_FRAME_BYTES);
        return JSON.parse(raw) as { type: string; code?: string; eventId?: string; payload?: { eventId: string; content: string } };
      });
      expect(frames[0]).toMatchObject({
        type: "error",
        code: "outbound_message_frame_too_large",
        eventId: oversizedEventId,
      });
      expect(frames[1]).toMatchObject({
        type: "command.message",
        payload: {
          eventId: validEventId,
          content: "Valid message after oversized legacy record",
        },
      });
    } finally {
      socket.close(1000, "done");
    }

    // Legacy oversized record must remain preserved, unacknowledged, and surfaced as blocked.
    const history = await (await getMessages(deviceId)).json() as {
      messages: Array<{
        eventId: string;
        delivery: string;
        ackStatus: string | null;
        deliveryBlocked?: boolean;
        deliveryError?: string;
        frameBytes?: number;
      }>;
    };
    expect(history.messages).toHaveLength(2);
    const oversizedRow = history.messages.find((m) => m.eventId === oversizedEventId);
    expect(oversizedRow).toMatchObject({
      delivery: "pending",
      ackStatus: null,
      deliveryBlocked: true,
      deliveryError: "frame_too_large",
    });
    expect(oversizedRow?.frameBytes).toBeGreaterThan(MAX_FRAME_BYTES);

    // Duplicate idempotency request for the legacy oversized row must surface blocked status.
    const dupResponse = await postMessage(deviceId, "\u0001".repeat(2000), {
      idempotencyKey: oversizedKey,
    });
    expect(dupResponse.status).toBe(200);
    expect(await dupResponse.json()).toMatchObject({
      queued: false,
      deliveryBlocked: true,
      deliveryError: "frame_too_large",
      duplicateRequest: true,
    });
  });

  it("handles oversized and corrupt legacy stored configurations on reconnect without crashing", async () => {
    await seedOwner();
    const oversizedDeviceId = `legacy-cfg-big-${crypto.randomUUID()}`;
    const oversizedToken = await seedDevice(oversizedDeviceId);
    const oversizedStub = env.DEVICE_ROOMS.get(env.DEVICE_ROOMS.idFromName(oversizedDeviceId));
    await runInDurableObject(oversizedStub, async (_instance, state) => {
      state.storage.sql.exec(
        `INSERT INTO device_configuration (device_id, version, updated_at, config_json)
         VALUES (?, ?, ?, ?)`,
        oversizedDeviceId,
        1,
        "2026-12-22T00:00:00.000Z",
        JSON.stringify({
          ...DEFAULT_DEVICE_CONFIGURATION,
          extraPadding: "x".repeat(9000),
        }),
      );
    });

    // Also store a valid pending message to prove reconnect still replays it.
    const validMsgRes = await postMessage(oversizedDeviceId, "Still replays after bad config");
    expect(validMsgRes.status).toBe(201);

    const bigConn = await connectDeviceSocket(oversizedDeviceId, oversizedToken);
    try {
      await waitForMessages(bigConn.received, 2);
      const frames = bigConn.received.map((raw) => JSON.parse(raw) as { type: string; code?: string });
      expect(frames[0].type).toBe("command.message");
      expect(frames[1]).toEqual({ type: "error", code: "stored_configuration_frame_too_large" });
    } finally {
      bigConn.socket.close(1000, "done");
    }

    // Verify the legacy row was preserved (not silently deleted).
    const preserved = await runInDurableObject(oversizedStub, async (_instance, state) =>
      state.storage.sql
        .exec<{ version: number }>("SELECT version FROM device_configuration WHERE device_id = ?", oversizedDeviceId)
        .toArray(),
    );
    expect(preserved).toHaveLength(1);

    // Corrupt JSON configuration must also fail safely without crashing reconnect.
    const corruptDeviceId = `legacy-cfg-bad-${crypto.randomUUID()}`;
    const corruptToken = await seedDevice(corruptDeviceId);
    const corruptStub = env.DEVICE_ROOMS.get(env.DEVICE_ROOMS.idFromName(corruptDeviceId));
    await runInDurableObject(corruptStub, async (_instance, state) => {
      state.storage.sql.exec(
        `INSERT INTO device_configuration (device_id, version, updated_at, config_json)
         VALUES (?, ?, ?, ?)`,
        corruptDeviceId,
        1,
        "2026-12-22T00:00:00.000Z",
        "{not valid json",
      );
    });

    const corruptConn = await connectDeviceSocket(corruptDeviceId, corruptToken);
    try {
      await waitForMessages(corruptConn.received, 1);
      expect(JSON.parse(corruptConn.received[0])).toEqual({
        type: "error",
        code: "stored_configuration_invalid",
      });
    } finally {
      corruptConn.socket.close(1000, "done");
    }
  });

  it("rejects invalid configurations inside the Durable Object /config route before persistence", async () => {
    await seedOwner();
    const deviceId = `do-cfg-invalid-${crypto.randomUUID()}`;
    const token = await seedDevice(deviceId);
    const stub = env.DEVICE_ROOMS.get(env.DEVICE_ROOMS.idFromName(deviceId));

    const invalidPayloads = [
      // Missing config.schemaVersion
      {
        schemaVersion: 1,
        version: 1,
        updatedAt: "2026-12-22T00:00:00.000Z",
        config: {
          lighting: DEFAULT_DEVICE_CONFIGURATION.lighting,
          ambient: DEFAULT_DEVICE_CONFIGURATION.ambient,
          privacy: DEFAULT_DEVICE_CONFIGURATION.privacy,
        },
      },
      // Unknown privacy.pin field
      {
        schemaVersion: 1,
        version: 1,
        updatedAt: "2026-12-22T00:00:00.000Z",
        config: {
          ...DEFAULT_DEVICE_CONFIGURATION,
          privacy: { ...DEFAULT_DEVICE_CONFIGURATION.privacy, pin: "1234" },
        },
      },
      // Extra top-level envelope key
      {
        schemaVersion: 1,
        version: 1,
        updatedAt: "2026-12-22T00:00:00.000Z",
        config: DEFAULT_DEVICE_CONFIGURATION,
        unexpected: true,
      },
      // Out-of-range periodMs
      {
        schemaVersion: 1,
        version: 1,
        updatedAt: "2026-12-22T00:00:00.000Z",
        config: {
          ...DEFAULT_DEVICE_CONFIGURATION,
          lighting: { ...DEFAULT_DEVICE_CONFIGURATION.lighting, periodMs: 50 },
        },
      },
    ];

    for (const payload of invalidPayloads) {
      const response = await stub.fetch(
        new Request("https://device-room.internal/config", {
          method: "POST",
          headers: {
            "X-SH-Device-Id": deviceId,
            "X-SH-Client-Role": "worker",
            "Content-Type": "application/json",
          },
          body: JSON.stringify(payload),
        }),
      );
      expect(response.status).toBe(400);
      expect(await response.json()).toEqual({ error: "invalid_configuration_command" });
    }

    // Confirm nothing was persisted.
    const rows = await runInDurableObject(stub, async (_instance, state) =>
      state.storage.sql
        .exec("SELECT version FROM device_configuration WHERE device_id = ?", deviceId)
        .toArray(),
    );
    expect(rows).toHaveLength(0);

    // Confirm a valid configuration is accepted, persisted, and replayed on reconnect.
    const validPayload = {
      schemaVersion: 1,
      version: 1,
      updatedAt: "2026-12-22T00:00:00.000Z",
      config: DEFAULT_DEVICE_CONFIGURATION,
    };
    const okResponse = await stub.fetch(
      new Request("https://device-room.internal/config", {
        method: "POST",
        headers: {
          "X-SH-Device-Id": deviceId,
          "X-SH-Client-Role": "worker",
          "Content-Type": "application/json",
        },
        body: JSON.stringify(validPayload),
      }),
    );
    expect(okResponse.status).toBe(200);

    const { socket, received } = await connectDeviceSocket(deviceId, token);
    try {
      await waitForMessages(received, 1);
      expect(ENCODER.encode(received[0]).byteLength).toBeLessThanOrEqual(MAX_FRAME_BYTES);
      expect(JSON.parse(received[0])).toEqual({
        type: "command.config",
        payload: validPayload,
      });
    } finally {
      socket.close(1000, "done");
    }
  });
});
