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
});
