import { exports } from "cloudflare:workers";
import { env } from "cloudflare:test";
import { describe, expect, it } from "vitest";
import { ownerHeaders, seedDevice, seedOwner } from "./test-helpers";

async function connectSocket(deviceId: string, role: "device" | "web") {
  const headers = role === "device"
    ? { Authorization: `Bearer ${await seedDevice(deviceId)}` }
    : await ownerHeaders();
  const socketPath = role === "device"
    ? `/ws/device/devices/${deviceId}`
    : `/ws/owner/devices/${deviceId}`;
  const response = await exports.default.fetch(`http://localhost${socketPath}`, {
    headers: { ...headers, Upgrade: "websocket" },
  });
  expect(response.status).toBe(101);
  const socket = response.webSocket;
  if (!socket) throw new Error("Expected a WebSocket connection");
  const firstMessage = new Promise<MessageEvent>((resolve, reject) => {
    socket.addEventListener("message", resolve, { once: true });
    socket.addEventListener("error", () => reject(new Error("WebSocket connection failed")), { once: true });
  });
  // The credential-rotation test intentionally closes a socket before its first message.
  // Attach a handler immediately so that expected closure cannot become an unhandled rejection;
  // awaiting firstMessage elsewhere still observes the original rejection.
  void firstMessage.catch(() => undefined);
  socket.accept();
  return { socket, firstMessage };
}

async function postMessage(deviceId: string, content: string) {
  return exports.default.fetch(`http://localhost/api/v1/devices/${deviceId}/messages`, {
    method: "POST",
    headers: { ...(await ownerHeaders()), "Content-Type": "application/json", "Idempotency-Key": crypto.randomUUID() },
    body: JSON.stringify({ content }),
  });
}

async function getMessages(deviceId: string) {
  return exports.default.fetch(`http://localhost/api/v1/devices/${deviceId}/messages`, {
    headers: await ownerHeaders(),
  });
}

function closeSocket(socket: WebSocket) {
  if (socket.readyState === WebSocket.OPEN) socket.close(1000, "Test completed");
}

describe("SMART HEART WebSocket delivery", () => {
  it("reports live device and owner socket counts to the authenticated owner", async () => {
    await seedOwner();
    const deviceId = `health-live-${crypto.randomUUID()}`;
    const device = await connectSocket(deviceId, "device");
    const web = await connectSocket(deviceId, "web");
    try {
      const response = await exports.default.fetch(
        `http://localhost/api/v1/devices/${deviceId}/health`,
        { headers: await ownerHeaders() },
      );
      const health = await response.json() as {
        connection: string;
        activeDeviceSockets: number;
        activeOwnerSockets: number;
      };
      expect(response.status).toBe(200);
      expect(health.connection).toBe("connected");
      expect(health.activeDeviceSockets).toBe(1);
      expect(health.activeOwnerSockets).toBe(1);
    } finally {
      closeSocket(device.socket);
      closeSocket(web.socket);
    }
  }, 10000);

  it("persists authenticated device lighting telemetry and broadcasts it to the owner", async () => {
    await seedOwner();
    const deviceId = `lighting-live-${crypto.randomUUID()}`;
    const device = await connectSocket(deviceId, "device");
    const web = await connectSocket(deviceId, "web");
    try {
      const reportedAt = new Date().toISOString();
      const webUpdatePromise = new Promise<MessageEvent>((resolve) => {
        const listener = (event: MessageEvent) => {
          const frame = JSON.parse(event.data as string) as { type: string };
          if (frame.type === "lighting.status.updated") {
            web.socket.removeEventListener("message", listener);
            resolve(event);
          }
        };
        web.socket.addEventListener("message", listener);
      });
      const deviceAckPromise = new Promise<MessageEvent>((resolve) => {
        const listener = (event: MessageEvent) => {
          const frame = JSON.parse(event.data as string) as { type: string };
          if (frame.type === "lighting.status.accepted") {
            device.socket.removeEventListener("message", listener);
            resolve(event);
          }
        };
        device.socket.addEventListener("message", listener);
      });
      device.socket.send(JSON.stringify({
        type: "lighting.status",
        payload: {
          schemaVersion: 1,
          deviceId,
          reportedAt,
          output: { red: 220, green: 12, blue: 48 },
          effect: "breathing",
          brightnessPercent: 70,
        },
      }));

      const update = JSON.parse((await webUpdatePromise).data as string) as {
        type: string;
        payload: {
          deviceId: string;
          reportedAt: string;
          output: { red: number; green: number; blue: number };
          effect: string;
          brightnessPercent: number;
        };
      };
      expect(update.type).toBe("lighting.status.updated");
      expect(update.payload).toMatchObject({
        deviceId,
        reportedAt,
        output: { red: 220, green: 12, blue: 48 },
        effect: "breathing",
        brightnessPercent: 70,
      });
      const ack = JSON.parse((await deviceAckPromise).data as string) as { type: string };
      expect(ack.type).toBe("lighting.status.accepted");

      const healthResponse = await exports.default.fetch(
        `http://localhost/api/v1/devices/${deviceId}/health`,
        { headers: await ownerHeaders() },
      );
      const health = await healthResponse.json() as {
        lightingStatus: {
          reportedAt: string;
          output: { red: number; green: number; blue: number };
          effect: string;
          brightnessPercent: number;
        } | null;
      };
      expect(healthResponse.status).toBe(200);
      expect(health.lightingStatus).toMatchObject({
        reportedAt,
        output: { red: 220, green: 12, blue: 48 },
        effect: "breathing",
        brightnessPercent: 70,
      });
    } finally {
      closeSocket(device.socket);
      closeSocket(web.socket);
    }
  }, 10000);

  it("delivers a message and processes device acknowledgment", async () => {
    await seedOwner();
    const deviceId = `live-${crypto.randomUUID()}`;
    const device = await connectSocket(deviceId, "device");
    const web = await connectSocket(deviceId, "web");
    try {
      const deviceMessagePromise = device.firstMessage;
      const webAckPromise = web.firstMessage;
      const createResponse = await postMessage(deviceId, "Live WebSocket delivery test");
      expect(createResponse.status).toBe(201);
      const created = await createResponse.json() as { command: { eventId: string; content: string } };
      const deviceEvent = JSON.parse((await deviceMessagePromise).data as string) as { type: string; payload: { eventId: string; content: string } };
      expect(deviceEvent.type).toBe("command.message");
      expect(deviceEvent.payload.eventId).toBe(created.command.eventId);
      expect(deviceEvent.payload.content).toBe("Live WebSocket delivery test");
      device.socket.send(JSON.stringify({
        type: "ack",
        payload: { schemaVersion: 1, eventId: deviceEvent.payload.eventId, deviceId, receivedAt: new Date().toISOString(), status: "accepted" },
      }));
      const webEvent = JSON.parse((await webAckPromise).data as string) as { type: string; payload: { eventId: string; status: string } };
      expect(webEvent.type).toBe("message.acknowledged");
      expect(webEvent.payload.eventId).toBe(deviceEvent.payload.eventId);
      expect(webEvent.payload.status).toBe("accepted");
      const history = await (await getMessages(deviceId)).json() as { messages: Array<{ delivery: string; ackStatus: string | null }> };
      expect(history.messages[0].delivery).toBe("delivered");
      expect(history.messages[0].ackStatus).toBe("accepted");
    } finally {
      closeSocket(device.socket);
      closeSocket(web.socket);
    }
  }, 10000);

  it("stores owner reactions on messages and supports removing them", async () => {
    await seedOwner();
    const deviceId = `reaction-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const createdResponse = await postMessage(deviceId, "A message worth remembering");
    expect(createdResponse.status).toBe(201);
    const created = await createdResponse.json() as { command: { messageId: string } };
    const reactionUrl = `/api/v1/devices/${deviceId}/messages/${created.command.messageId}/reaction`;

    const setResponse = await exports.default.fetch(`http://localhost${reactionUrl}`, {
      method: "PUT",
      headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
      body: JSON.stringify({ reaction: "heart" }),
    });
    expect(setResponse.status).toBe(200);
    expect(await setResponse.json()).toMatchObject({
      deviceId,
      messageId: created.command.messageId,
      reaction: "heart",
    });

    const history = await (await getMessages(deviceId)).json() as {
      messages: Array<{ messageId: string; reaction: string | null }>;
    };
    expect(history.messages[0]).toMatchObject({
      messageId: created.command.messageId,
      reaction: "heart",
    });

    const updateResponse = await exports.default.fetch(`http://localhost${reactionUrl}`, {
      method: "PUT",
      headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
      body: JSON.stringify({ reaction: "sparkles" }),
    });
    expect(updateResponse.status).toBe(200);

    const clearResponse = await exports.default.fetch(`http://localhost${reactionUrl}`, {
      method: "PUT",
      headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
      body: JSON.stringify({ reaction: null }),
    });
    expect(clearResponse.status).toBe(200);
    const cleared = await (await getMessages(deviceId)).json() as {
      messages: Array<{ reaction: string | null }>;
    };
    expect(cleared.messages[0].reaction).toBeNull();

    const invalidResponse = await exports.default.fetch(`http://localhost${reactionUrl}`, {
      method: "PUT",
      headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
      body: JSON.stringify({ reaction: "custom-script" }),
    });
    expect(invalidResponse.status).toBe(400);
  }, 10000);

  it("pushes live reaction updates to the owner dashboard WebSocket", async () => {
    await seedOwner();
    const deviceId = `reaction-live-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const createdResponse = await postMessage(deviceId, "Live reaction event test");
    expect(createdResponse.status).toBe(201);
    const created = await createdResponse.json() as { command: { messageId: string } };
    const web = await connectSocket(deviceId, "web");
    try {
      const updatePromise = new Promise<MessageEvent>((resolve) => {
        web.socket.addEventListener("message", resolve, { once: true });
      });
      const response = await exports.default.fetch(
        `http://localhost/api/v1/devices/${deviceId}/messages/${created.command.messageId}/reaction`,
        {
          method: "PUT",
          headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
          body: JSON.stringify({ reaction: "heart" }),
        },
      );
      expect(response.status).toBe(200);
      const event = JSON.parse((await updatePromise).data as string) as {
        type: string;
        payload: { deviceId: string; messageId: string; reaction: string };
      };
      expect(event.type).toBe("message.reaction.updated");
      expect(event.payload).toMatchObject({
        deviceId,
        messageId: created.command.messageId,
        reaction: "heart",
      });
    } finally {
      closeSocket(web.socket);
    }
  }, 10000);

  it("replays pending messages when the device reconnects", async () => {
    await seedOwner();
    const deviceId = `replay-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const createdResponse = await postMessage(deviceId, "Offline replay test");
    expect(createdResponse.status).toBe(201);
    const created = await createdResponse.json() as { command: { eventId: string } };
    const before = await (await getMessages(deviceId)).json() as { messages: Array<{ eventId: string; delivery: string; ackStatus: string | null }> };
    expect(before.messages[0].delivery).toBe("pending");
    expect(before.messages[0].ackStatus).toBeNull();
    const device = await connectSocket(deviceId, "device");
    try {
      const replay = JSON.parse((await device.firstMessage).data as string) as { type: string; payload: { eventId: string; content: string; delivery: string } };
      expect(replay.type).toBe("command.message");
      expect(replay.payload.eventId).toBe(created.command.eventId);
      expect(replay.payload.content).toBe("Offline replay test");
      expect(replay.payload.delivery).toBe("pending");
    } finally {
      closeSocket(device.socket);
    }
  }, 10000);

  it("persists a fixed device quick action and notifies the owner dashboard", async () => {
    await seedOwner();
    const deviceId = `quick-action-${crypto.randomUUID()}`;
    const device = await connectSocket(deviceId, "device");
    const web = await connectSocket(deviceId, "web");
    try {
      const eventId = crypto.randomUUID();
      const webEventPromise = web.firstMessage;
      const deviceAckPromise = device.firstMessage;
      device.socket.send(JSON.stringify({
        type: "device.quick_action",
        payload: { schemaVersion: 1, eventId, deviceId, quickActionId: "miss_you", catalogVersion: 1, createdAt: new Date().toISOString() },
      }));
      const webEvent = JSON.parse((await webEventPromise).data as string) as { type: string; payload: { eventId: string; deviceId: string; messageId: string; content: string; sender: string; source: string; quickActionId: string } };
      expect(webEvent.type).toBe("device.message.created");
      expect(webEvent.payload.eventId).toBe(eventId);
      expect(webEvent.payload.deviceId).toBe(deviceId);
      expect(webEvent.payload.messageId).toBeTruthy();
      expect(webEvent.payload.content).toBe("I miss you ❤️");
      expect(webEvent.payload.sender).toBe("SMART HEART Device");
      expect(webEvent.payload.source).toBe("device");
      expect(webEvent.payload.quickActionId).toBe("miss_you");
      const ack = JSON.parse((await deviceAckPromise).data as string) as { type: string; payload: { eventId: string; duplicate: boolean } };
      expect(ack.type).toBe("device.quick_action.accepted");
      expect(ack.payload.eventId).toBe(eventId);
      expect(ack.payload.duplicate).toBe(false);
      const history = await (await getMessages(deviceId)).json() as { messages: Array<{ eventId: string; content: string; delivery: string }> };
      expect(history.messages).toHaveLength(1);
      expect(history.messages[0].eventId).toBe(eventId);
      expect(history.messages[0].content).toBe("I miss you ❤️");
      expect(history.messages[0].delivery).toBe("delivered");
    } finally {
      closeSocket(device.socket);
      closeSocket(web.socket);
    }
  }, 10000);

  it("deduplicates a replayed device quick action event", async () => {
    await seedOwner();
    const deviceId = `quick-action-retry-${crypto.randomUUID()}`;
    const device = await connectSocket(deviceId, "device");
    try {
      const event = {
        type: "device.quick_action",
        payload: { schemaVersion: 1, eventId: crypto.randomUUID(), deviceId, quickActionId: "thank_you", catalogVersion: 1, createdAt: new Date().toISOString() },
      };
      device.socket.send(JSON.stringify(event));
      const first = JSON.parse((await device.firstMessage).data as string) as { type: string; payload: { messageId: string; duplicate: boolean } };
      expect(first.type).toBe("device.quick_action.accepted");
      expect(first.payload.duplicate).toBe(false);
      const secondPromise = new Promise<MessageEvent>((resolve) => device.socket.addEventListener("message", resolve, { once: true }));
      device.socket.send(JSON.stringify(event));
      const second = JSON.parse((await secondPromise).data as string) as { type: string; payload: { messageId: string; duplicate: boolean } };
      expect(second.type).toBe("device.quick_action.accepted");
      expect(second.payload.messageId).toBe(first.payload.messageId);
      expect(second.payload.duplicate).toBe(true);
      const history = await (await getMessages(deviceId)).json() as { messages: unknown[] };
      expect(history.messages).toHaveLength(1);
    } finally {
      closeSocket(device.socket);
    }
  }, 10000);

  it("rejects a device event ID that collides with an existing owner message", async () => {
    await seedOwner();
    const deviceId = `quick-action-collision-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const ownerResponse = await postMessage(deviceId, "Owner-originated message");
    const ownerResult = await ownerResponse.json() as { command: { eventId: string } };
    const device = await connectSocket(deviceId, "device");
    try {
      const pending = JSON.parse((await device.firstMessage).data as string) as { type: string };
      expect(pending.type).toBe("command.message");
      const errorPromise = new Promise<MessageEvent>((resolve) => device.socket.addEventListener("message", resolve, { once: true }));
      device.socket.send(JSON.stringify({
        type: "device.quick_action",
        payload: { schemaVersion: 1, eventId: ownerResult.command.eventId, deviceId, quickActionId: "miss_you", catalogVersion: 1, createdAt: new Date().toISOString() },
      }));
      const error = JSON.parse((await errorPromise).data as string) as { type: string; code: string };
      expect(error.type).toBe("error");
      expect(error.code).toBe("event_id_conflict");
      const history = await (await getMessages(deviceId)).json() as { messages: Array<{ content: string }> };
      expect(history.messages).toHaveLength(1);
      expect(history.messages[0].content).toBe("Owner-originated message");
    } finally {
      closeSocket(device.socket);
    }
  }, 10000);

  it("rejects unknown quick actions and stale catalog versions", async () => {
    await seedOwner();
    for (const invalid of [
      { quickActionId: "arbitrary_text", catalogVersion: 1 },
      { quickActionId: "miss_you", catalogVersion: 999 },
    ]) {
      const deviceId = `quick-action-invalid-${crypto.randomUUID()}`;
      const device = await connectSocket(deviceId, "device");
      try {
        device.socket.send(JSON.stringify({
          type: "device.quick_action",
          payload: { schemaVersion: 1, eventId: crypto.randomUUID(), deviceId, createdAt: new Date().toISOString(), ...invalid },
        }));
        const error = JSON.parse((await device.firstMessage).data as string) as { type: string; code: string };
        expect(error.type).toBe("error");
        expect(error.code).toBe("invalid_quick_action");
        const history = await (await getMessages(deviceId)).json() as { messages: unknown[] };
        expect(history.messages).toHaveLength(0);
      } finally {
        closeSocket(device.socket);
      }
    }
  }, 10000);
  it("closes device sockets that send oversized frames", async () => {
    await seedOwner();
    const deviceId = `oversized-frame-${crypto.randomUUID()}`;
    const device = await connectSocket(deviceId, "device");
    try {
      const closed = new Promise<CloseEvent>((resolve) => {
        device.socket.addEventListener("close", resolve, { once: true });
      });
      device.socket.send("x".repeat(8_193));
      const closeEvent = await closed;
      expect(closeEvent.code).toBe(1009);
    } finally {
      closeSocket(device.socket);
    }
  }, 10000);

  it("closes an active device WebSocket during credential rotation", async () => {
    await seedOwner();
    const deviceId = `credential-rotation-${crypto.randomUUID()}`;
    const device = await connectSocket(deviceId, "device");
    try {
      const closed = new Promise<CloseEvent>((resolve) => {
        device.socket.addEventListener("close", resolve, { once: true });
      });
      const response = await exports.default.fetch(
        `http://localhost/api/v1/devices/${deviceId}/credential/rotate`,
        { method: "POST", headers: await ownerHeaders() },
      );
      expect(response.status).toBe(201);
      const result = await response.json() as { credential: string; activeConnectionsDisconnected: boolean };
      expect(result.credential).toBeTruthy();
      expect(result.activeConnectionsDisconnected).toBe(true);
      const closeEvent = await closed;
      expect(closeEvent.code).toBe(4001);
    } finally {
      closeSocket(device.socket);
    }
  }, 10000);

  it("replays the latest committed configuration when a device reconnects", async () => {
    await seedOwner();
    const deviceId = `config-reconnect-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const config = {
      schemaVersion: 1,
      lighting: {
        mode: "custom", preset: "rose",
        color: { red: 12, green: 34, blue: 56 },
        brightness: 42, effect: "breathing", periodMs: 2600,
      },
      ambient: {
        enabled: false,
        quietHours: { enabled: true, start: "23:15", end: "06:45" },
      },
      privacy: { pinEnabled: false, hideSecretMessagePreviews: true },
    };

    const update = await exports.default.fetch(
      `http://localhost/api/v1/devices/${deviceId}/config`,
      {
        method: "PUT",
        headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
        body: JSON.stringify({ expectedVersion: 0, config }),
      },
    );
    expect(update.status).toBe(200);
    const saved = await update.json() as { version: number; delivery: string; connectedDevices: number };
    expect(saved).toMatchObject({ version: 1, delivery: "stored_for_sync", connectedDevices: 0 });

    const device = await connectSocket(deviceId, "device");
    try {
      const replay = JSON.parse((await device.firstMessage).data as string) as {
        type: string;
        payload: { schemaVersion: number; version: number; updatedAt: string; config: typeof config };
      };
      expect(replay.type).toBe("command.config");
      expect(replay.payload.schemaVersion).toBe(1);
      expect(replay.payload.version).toBe(1);
      expect(Number.isFinite(Date.parse(replay.payload.updatedAt))).toBe(true);
      expect(replay.payload.config).toEqual(config);
    } finally {
      closeSocket(device.socket);
    }
  }, 10000);

  it("replays the latest D1 configuration when the Durable Object cache is stale", async () => {
    await seedOwner();
    const deviceId = `config-d1-authority-${crypto.randomUUID()}`;
    await seedDevice(deviceId);

    const initialConfig = {
      schemaVersion: 1,
      lighting: {
        mode: "custom", preset: "rose",
        color: { red: 12, green: 34, blue: 56 },
        brightness: 42, effect: "breathing", periodMs: 2600,
      },
      ambient: {
        enabled: false,
        quietHours: { enabled: true, start: "23:15", end: "06:45" },
      },
      privacy: { pinEnabled: false, hideSecretMessagePreviews: true },
    };

    const initialUpdate = await exports.default.fetch(
      `http://localhost/api/v1/devices/${deviceId}/config`,
      {
        method: "PUT",
        headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
        body: JSON.stringify({ expectedVersion: 0, config: initialConfig }),
      },
    );
    expect(initialUpdate.status).toBe(200);

    // Simulate D1 committing version 2 while the Durable Object still has v1.
    const latestConfig = {
      ...initialConfig,
      lighting: { ...initialConfig.lighting, brightness: 78 },
    };
    const latestUpdatedAt = new Date(Date.now() + 1000).toISOString();
    const databaseUpdate = await env.DB.prepare(
      `UPDATE device_configurations
       SET version = 2,
           schema_version = 1,
           config_json = ?,
           updated_at = ?
       WHERE device_id = ? AND version = 1`,
    ).bind(JSON.stringify(latestConfig), latestUpdatedAt, deviceId).run();
    expect(databaseUpdate.meta.changes).toBe(1);

    const device = await connectSocket(deviceId, "device");
    try {
      const replay = JSON.parse((await device.firstMessage).data as string) as {
        type: string;
        payload: {
          schemaVersion: number;
          version: number;
          updatedAt: string;
          config: typeof latestConfig;
        };
      };
      expect(replay.type).toBe("command.config");
      expect(replay.payload.schemaVersion).toBe(1);
      expect(replay.payload.version).toBe(2);
      expect(replay.payload.updatedAt).toBe(latestUpdatedAt);
      expect(replay.payload.config).toEqual(latestConfig);
    } finally {
      closeSocket(device.socket);
    }
  }, 10000);

  it("pushes a committed remote configuration to a connected device", async () => {
    await seedOwner();
    const deviceId = `config-push-${crypto.randomUUID()}`;
    const device = await connectSocket(deviceId, "device");
    try {
      const pushedFrame = new Promise<MessageEvent>((resolve) => {
        device.socket.addEventListener("message", resolve, { once: true });
      });
      const config = {
        schemaVersion: 1,
        lighting: {
          mode: "preset", preset: "rose",
          color: { red: 255, green: 80, blue: 120 },
          brightness: 65, effect: "pulse", periodMs: 1800,
        },
        ambient: {
          enabled: true,
          quietHours: { enabled: true, start: "22:30", end: "06:30" },
        },
        privacy: { pinEnabled: false, hideSecretMessagePreviews: true },
      };
      const response = await exports.default.fetch(
        `http://localhost/api/v1/devices/${deviceId}/config`,
        {
          method: "PUT",
          headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
          body: JSON.stringify({ expectedVersion: 0, config }),
        },
      );
      const result = await response.json() as { version: number; delivery: string; connectedDevices: number };
      expect(response.status).toBe(200);
      expect(result.version).toBe(1);
      expect(result.delivery).toBe("pushed");
      expect(result.connectedDevices).toBe(1);

      const frame = JSON.parse((await pushedFrame).data as string) as {
        type: string;
        payload: { schemaVersion: number; version: number; config: typeof config };
      };
      expect(frame.type).toBe("command.config");
      expect(frame.payload.schemaVersion).toBe(1);
      expect(frame.payload.version).toBe(1);
      expect(frame.payload.config).toEqual(config);
    } finally {
      closeSocket(device.socket);
    }
  }, 10000);

  it("records applied configuration acknowledgements and notifies the owner", async () => {
    await seedOwner();
    const deviceId = `config-ack-${crypto.randomUUID()}`;
    const device = await connectSocket(deviceId, "device");
    const web = await connectSocket(deviceId, "web");
    try {
      const config = {
        schemaVersion: 1,
        lighting: {
          mode: "preset", preset: "violet",
          color: { red: 120, green: 60, blue: 220 },
          brightness: 45, effect: "steady", periodMs: 2400,
        },
        ambient: {
          enabled: true,
          quietHours: { enabled: false, start: "22:00", end: "07:00" },
        },
        privacy: { pinEnabled: false, hideSecretMessagePreviews: true },
      };
      const commandPromise = new Promise<MessageEvent>((resolve) => {
        device.socket.addEventListener("message", resolve, { once: true });
      });
      const update = await exports.default.fetch(
        `http://localhost/api/v1/devices/${deviceId}/config`,
        {
          method: "PUT",
          headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
          body: JSON.stringify({ expectedVersion: 0, config }),
        },
      );
      expect(update.status).toBe(200);
      const command = JSON.parse((await commandPromise).data as string) as {
        type: string; payload: { version: number };
      };
      expect(command.type).toBe("command.config");
      expect(command.payload.version).toBe(1);

      const ownerEventPromise = new Promise<MessageEvent>((resolve) => {
        web.socket.addEventListener("message", resolve, { once: true });
      });
      const deviceAckPromise = new Promise<MessageEvent>((resolve) => {
        device.socket.addEventListener("message", resolve, { once: true });
      });
      device.socket.send(JSON.stringify({
        type: "config.ack",
        payload: {
          schemaVersion: 1,
          deviceId,
          version: 1,
          status: "applied",
          receivedAt: new Date().toISOString(),
        },
      }));
      const deviceAck = JSON.parse((await deviceAckPromise).data as string) as { type: string };
      expect(deviceAck.type).toBe("config.ack.received");
      const ownerEvent = JSON.parse((await ownerEventPromise).data as string) as {
        type: string; payload: { version: number; status: string };
      };
      expect(ownerEvent.type).toBe("device.configuration.acknowledged");
      expect(ownerEvent.payload).toMatchObject({ version: 1, status: "applied" });

      const statusResponse = await exports.default.fetch(
        `http://localhost/api/v1/devices/${deviceId}/config`,
        { headers: await ownerHeaders() },
      );
      const status = await statusResponse.json() as {
        version: number; applyStatus: string; lastAckVersion: number;
      };
      expect(status.applyStatus).toBe("applied");
      expect(status.lastAckVersion).toBe(1);
    } finally {
      closeSocket(device.socket);
      closeSocket(web.socket);
    }
  }, 10000);

  it("replays queued media commands, processes media.ack, and notifies the owner", async () => {
    await seedOwner();
    const deviceId = `media-ws-${crypto.randomUUID()}`;
    const jpeg = new Uint8Array([
      0xff, 0xd8, 0xff, 0xc0, 0x00, 0x11, 0x08, 0x00, 0x01, 0x00, 0x01,
      0x03, 0x01, 0x11, 0x00, 0x02, 0x11, 0x00, 0x03, 0x11, 0x00, 0xff, 0xd9,
    ]);
    const digest = await crypto.subtle.digest("SHA-256", jpeg);
    const sha256 = Array.from(new Uint8Array(digest), (b) => b.toString(16).padStart(2, "0")).join("");

    // Upload media before the device connects so it is queued for replay.
    const credential = await seedDevice(deviceId);
    const form = new FormData();
    form.append("file", new File([jpeg], "memory.jpg", { type: "image/jpeg" }));
    const upload = await exports.default.fetch(
      `http://localhost/api/v1/devices/${deviceId}/media`,
      { method: "POST", headers: await ownerHeaders(), body: form },
    );
    expect(upload.status).toBe(201);
    const uploaded = await upload.json() as { media: { mediaId: string } };
    const mediaId = uploaded.media.mediaId;

    const web = await connectSocket(deviceId, "web");
    const deviceResponse = await exports.default.fetch(
      `http://localhost/ws/device/devices/${deviceId}`,
      { headers: { Authorization: `Bearer ${credential}`, Upgrade: "websocket" } },
    );
    expect(deviceResponse.status).toBe(101);
    const deviceSocket = deviceResponse.webSocket!;
    const replayedPromise = new Promise<MessageEvent>((resolve) => {
      deviceSocket.addEventListener("message", resolve, { once: true });
    });
    deviceSocket.accept();

    try {
      const replayed = JSON.parse((await replayedPromise).data as string) as {
        type: string;
        payload: {
          schemaVersion: number;
          eventId: string;
          mediaId: string;
          deviceId: string;
          sha256: string;
          sizeBytes: number;
          downloadPath: string;
        };
      };
      expect(replayed.type).toBe("command.media");
      expect(replayed.payload).toMatchObject({
        schemaVersion: 1,
        eventId: mediaId,
        mediaId,
        deviceId,
        sha256,
        sizeBytes: jpeg.length,
        downloadPath: `/api/devices/${deviceId}/media/${mediaId}/content`,
      });

      // Mismatched sha256 must be rejected without changing D1 media state.
      const mismatchAck = new Promise<MessageEvent>((resolve) => {
        deviceSocket.addEventListener("message", resolve, { once: true });
      });
      deviceSocket.send(JSON.stringify({
        type: "media.ack",
        payload: {
          schemaVersion: 1,
          eventId: mediaId,
          deviceId,
          mediaId,
          sha256: "0".repeat(64),
          status: "displayed",
          receivedAt: new Date().toISOString(),
        },
      }));
      const mismatchFrame = JSON.parse((await mismatchAck).data as string) as {
        type: string; code?: string;
      };
      expect(mismatchFrame).toEqual({ type: "error", code: "unknown_media_command" });

      // Valid displayed ACK updates D1, notifies owner, and returns non-duplicate receipt.
      const ownerMediaUpdate = new Promise<MessageEvent>((resolve) => {
        web.socket.addEventListener("message", resolve, { once: true });
      });
      const deviceAckPromise = new Promise<MessageEvent>((resolve) => {
        deviceSocket.addEventListener("message", resolve, { once: true });
      });
      deviceSocket.send(JSON.stringify({
        type: "media.ack",
        payload: {
          schemaVersion: 1,
          eventId: mediaId,
          deviceId,
          mediaId,
          sha256,
          status: "displayed",
          receivedAt: new Date().toISOString(),
        },
      }));

      const deviceAck = JSON.parse((await deviceAckPromise).data as string) as {
        type: string;
        payload: { mediaId: string; status: string; duplicate: boolean };
      };
      expect(deviceAck.type).toBe("media.ack.received");
      expect(deviceAck.payload).toMatchObject({
        mediaId,
        status: "displayed",
        duplicate: false,
      });

      const ownerEvent = JSON.parse((await ownerMediaUpdate).data as string) as {
        type: string;
        payload: { mediaId: string; status: string };
      };
      expect(ownerEvent.type).toBe("media.status.updated");
      expect(ownerEvent.payload).toMatchObject({
        mediaId,
        status: "displayed",
      });

      // Duplicate replay of the same media.ack succeeds idempotently as duplicate=true.
      const duplicateAckPromise = new Promise<MessageEvent>((resolve) => {
        deviceSocket.addEventListener("message", resolve, { once: true });
      });
      deviceSocket.send(JSON.stringify({
        type: "media.ack",
        payload: {
          schemaVersion: 1,
          eventId: mediaId,
          deviceId,
          mediaId,
          sha256,
          status: "displayed",
          receivedAt: new Date().toISOString(),
        },
      }));
      const dupAck = JSON.parse((await duplicateAckPromise).data as string) as {
        type: string;
        payload: { duplicate: boolean; status: string };
      };
      expect(dupAck.type).toBe("media.ack.received");
      expect(dupAck.payload).toMatchObject({ duplicate: true, status: "displayed" });

      const listResponse = await exports.default.fetch(
        `http://localhost/api/v1/devices/${deviceId}/media`,
        { headers: await ownerHeaders() },
      );
      const list = await listResponse.json() as { media: Array<{ mediaId: string; state: string }> };
      expect(list.media.find((item) => item.mediaId === mediaId)?.state).toBe("displayed");
    } finally {
      closeSocket(deviceSocket);
      closeSocket(web.socket);
    }
  }, 10000);

});
