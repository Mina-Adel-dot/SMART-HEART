import { exports } from "cloudflare:workers";
import { describe, expect, it } from "vitest";

const API_TOKEN = "smart-heart-test-api-token";
const DEVICE_TOKEN = "smart-heart-test-device-token";

async function connectSocket(
  deviceId: string,
  role: "device" | "web"
) {
  const token = role === "device" ? DEVICE_TOKEN : API_TOKEN;

  const response = await exports.default.fetch(
    `http://localhost/ws/devices/${deviceId}?role=${role}`,
    {
      headers: {
        Upgrade: "websocket",
        Authorization: `Bearer ${token}`,
      },
    }
  );

  expect(response.status).toBe(101);

  const socket = response.webSocket;

  if (!socket) {
    throw new Error("Expected a WebSocket connection");
  }

  const firstMessage = new Promise<MessageEvent>((resolve, reject) => {
    socket.addEventListener("message", resolve, { once: true });
    socket.addEventListener(
      "error",
      () => reject(new Error("WebSocket connection failed")),
      { once: true }
    );
  });

  socket.accept();

  return { socket, firstMessage };
}

async function postMessage(
  deviceId: string,
  content: string
) {
  return exports.default.fetch(
    `http://localhost/api/devices/${deviceId}/messages`,
    {
      method: "POST",
      headers: {
        Authorization: `Bearer ${API_TOKEN}`,
        "Content-Type": "application/json",
        "Idempotency-Key": crypto.randomUUID(),
      },
      body: JSON.stringify({ content }),
    }
  );
}

async function getMessages(deviceId: string) {
  return exports.default.fetch(
    `http://localhost/api/devices/${deviceId}/messages`,
    {
      headers: {
        Authorization: `Bearer ${API_TOKEN}`,
      },
    }
  );
}

function closeSocket(socket: WebSocket) {
  if (socket.readyState === WebSocket.OPEN) {
    socket.close(1000, "Test completed");
  }
}

describe("SMART HEART WebSocket delivery", () => {
  it("delivers a message and processes device acknowledgment", async () => {
    const deviceId = `live-${crypto.randomUUID()}`;

    const device = await connectSocket(deviceId, "device");
    const web = await connectSocket(deviceId, "web");

    try {
      const deviceMessagePromise = device.firstMessage;
      const webAckPromise = web.firstMessage;

      const createResponse = await postMessage(
        deviceId,
        "Live WebSocket delivery test"
      );

      expect(createResponse.status).toBe(201);

      const createResult = await createResponse.json() as {
        command: {
          eventId: string;
          content: string;
        };
      };

      const deviceEvent = JSON.parse(
        (await deviceMessagePromise).data as string
      ) as {
        type: string;
        payload: {
          eventId: string;
          content: string;
        };
      };

      expect(deviceEvent.type).toBe("command.message");
      expect(deviceEvent.payload.eventId).toBe(
        createResult.command.eventId
      );
      expect(deviceEvent.payload.content).toBe(
        "Live WebSocket delivery test"
      );

      device.socket.send(JSON.stringify({
        type: "ack",
        payload: {
          schemaVersion: 1,
          eventId: deviceEvent.payload.eventId,
          deviceId,
          receivedAt: new Date().toISOString(),
          status: "accepted",
        },
      }));

      const webEvent = JSON.parse(
        (await webAckPromise).data as string
      ) as {
        type: string;
        payload: {
          eventId: string;
          status: string;
        };
      };

      expect(webEvent.type).toBe("message.acknowledged");
      expect(webEvent.payload.eventId).toBe(
        deviceEvent.payload.eventId
      );
      expect(webEvent.payload.status).toBe("accepted");

      const getResponse = await getMessages(deviceId);
      const getResult = await getResponse.json() as {
        messages: Array<{
          eventId: string;
          delivery: string;
          ackStatus: string | null;
        }>;
      };

      expect(getResponse.status).toBe(200);
      expect(getResult.messages[0].delivery).toBe("delivered");
      expect(getResult.messages[0].ackStatus).toBe("accepted");
    } finally {
      closeSocket(device.socket);
      closeSocket(web.socket);
    }
  }, 10000);

  it("replays pending messages when the device reconnects", async () => {
    const deviceId = `replay-${crypto.randomUUID()}`;

    const createResponse = await postMessage(
      deviceId,
      "Offline replay test"
    );

    expect(createResponse.status).toBe(201);

    const createResult = await createResponse.json() as {
      command: {
        eventId: string;
      };
    };

    const beforeReconnect = await getMessages(deviceId);
    const beforeResult = await beforeReconnect.json() as {
      messages: Array<{
        eventId: string;
        delivery: string;
        ackStatus: string | null;
      }>;
    };

    expect(beforeResult.messages).toHaveLength(1);
    expect(beforeResult.messages[0].delivery).toBe("pending");
    expect(beforeResult.messages[0].ackStatus).toBeNull();

    const device = await connectSocket(deviceId, "device");

    try {
      const replayEvent = JSON.parse(
        (await device.firstMessage).data as string
      ) as {
        type: string;
        payload: {
          eventId: string;
          content: string;
          delivery: string;
        };
      };

      expect(replayEvent.type).toBe("command.message");
      expect(replayEvent.payload.eventId).toBe(
        createResult.command.eventId
      );
      expect(replayEvent.payload.content).toBe("Offline replay test");
      expect(replayEvent.payload.delivery).toBe("pending");
    } finally {
      closeSocket(device.socket);
    }
  }, 10000);

  it("persists a fixed device quick action and notifies the owner dashboard", async () => {
    const deviceId = `quick-action-${crypto.randomUUID()}`;
    const device = await connectSocket(deviceId, "device");
    const web = await connectSocket(deviceId, "web");

    try {
      const eventId = crypto.randomUUID();
      const webEventPromise = web.firstMessage;
      const deviceAckPromise = device.firstMessage;

      device.socket.send(JSON.stringify({
        type: "device.quick_action",
        payload: {
          schemaVersion: 1,
          eventId,
          deviceId,
          quickActionId: "miss_you",
          catalogVersion: 1,
          createdAt: new Date().toISOString(),
        },
      }));

      const webEvent = JSON.parse((await webEventPromise).data as string) as {
        type: string;
        payload: {
          eventId: string;
          deviceId: string;
          messageId: string;
          content: string;
          sender: string;
          source: string;
          quickActionId: string;
        };
      };
      expect(webEvent.type).toBe("device.message.created");
      expect(webEvent.payload.eventId).toBe(eventId);
      expect(webEvent.payload.deviceId).toBe(deviceId);
      expect(webEvent.payload.messageId).toBeTruthy();
      expect(webEvent.payload.content).toBe("I miss you ❤️");
      expect(webEvent.payload.sender).toBe("SMART HEART Device");
      expect(webEvent.payload.source).toBe("device");
      expect(webEvent.payload.quickActionId).toBe("miss_you");

      const deviceAck = JSON.parse((await deviceAckPromise).data as string) as {
        type: string;
        payload: { eventId: string; duplicate: boolean };
      };
      expect(deviceAck.type).toBe("device.quick_action.accepted");
      expect(deviceAck.payload.eventId).toBe(eventId);
      expect(deviceAck.payload.duplicate).toBe(false);

      const historyResponse = await getMessages(deviceId);
      const history = await historyResponse.json() as {
        messages: Array<{ eventId: string; content: string; delivery: string }>;
      };
      expect(historyResponse.status).toBe(200);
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
    const deviceId = `quick-action-retry-${crypto.randomUUID()}`;
    const device = await connectSocket(deviceId, "device");

    try {
      const event = {
        type: "device.quick_action",
        payload: {
          schemaVersion: 1,
          eventId: crypto.randomUUID(),
          deviceId,
          quickActionId: "thank_you",
          catalogVersion: 1,
          createdAt: new Date().toISOString(),
        },
      };

      device.socket.send(JSON.stringify(event));
      const firstAck = JSON.parse((await device.firstMessage).data as string) as {
        type: string;
        payload: { messageId: string; duplicate: boolean };
      };
      expect(firstAck.type).toBe("device.quick_action.accepted");
      expect(firstAck.payload.duplicate).toBe(false);

      const secondAckPromise = new Promise<MessageEvent>((resolve) => {
        device.socket.addEventListener("message", resolve, { once: true });
      });
      device.socket.send(JSON.stringify(event));
      const secondAck = JSON.parse((await secondAckPromise).data as string) as {
        type: string;
        payload: { messageId: string; duplicate: boolean };
      };
      expect(secondAck.type).toBe("device.quick_action.accepted");
      expect(secondAck.payload.messageId).toBe(firstAck.payload.messageId);
      expect(secondAck.payload.duplicate).toBe(true);

      const historyResponse = await getMessages(deviceId);
      const history = await historyResponse.json() as { messages: unknown[] };
      expect(history.messages).toHaveLength(1);
    } finally {
      closeSocket(device.socket);
    }
  }, 10000);

  it("rejects a device event ID that collides with an existing owner message", async () => {
    const deviceId = `quick-action-collision-${crypto.randomUUID()}`;
    const ownerResponse = await postMessage(deviceId, "Owner-originated message");
    expect(ownerResponse.status).toBe(201);
    const ownerResult = await ownerResponse.json() as {
      command: { eventId: string };
    };

    const device = await connectSocket(deviceId, "device");
    try {
      const replayedCommand = JSON.parse((await device.firstMessage).data as string) as {
        type: string;
      };
      expect(replayedCommand.type).toBe("command.message");

      const errorPromise = new Promise<MessageEvent>((resolve) => {
        device.socket.addEventListener("message", resolve, { once: true });
      });
      device.socket.send(JSON.stringify({
        type: "device.quick_action",
        payload: {
          schemaVersion: 1,
          eventId: ownerResult.command.eventId,
          deviceId,
          quickActionId: "miss_you",
          catalogVersion: 1,
          createdAt: new Date().toISOString(),
        },
      }));

      const error = JSON.parse((await errorPromise).data as string) as {
        type: string;
        code: string;
      };
      expect(error.type).toBe("error");
      expect(error.code).toBe("event_id_conflict");

      const historyResponse = await getMessages(deviceId);
      const history = await historyResponse.json() as {
        messages: Array<{ content: string }>;
      };
      expect(history.messages).toHaveLength(1);
      expect(history.messages[0].content).toBe("Owner-originated message");
    } finally {
      closeSocket(device.socket);
    }
  }, 10000);

  it("rejects unknown quick actions and stale catalog versions", async () => {
    for (const invalidPayload of [
      { quickActionId: "arbitrary_text", catalogVersion: 1 },
      { quickActionId: "miss_you", catalogVersion: 999 },
    ]) {
      const deviceId = `quick-action-invalid-${crypto.randomUUID()}`;
      const device = await connectSocket(deviceId, "device");

      try {
        device.socket.send(JSON.stringify({
          type: "device.quick_action",
          payload: {
            schemaVersion: 1,
            eventId: crypto.randomUUID(),
            deviceId,
            createdAt: new Date().toISOString(),
            ...invalidPayload,
          },
        }));

        const error = JSON.parse((await device.firstMessage).data as string) as {
          type: string;
          code: string;
        };
        expect(error.type).toBe("error");
        expect(error.code).toBe("invalid_quick_action");

        const historyResponse = await getMessages(deviceId);
        const history = await historyResponse.json() as { messages: unknown[] };
        expect(history.messages).toHaveLength(0);
      } finally {
        closeSocket(device.socket);
      }
    }
  }, 10000);
});
