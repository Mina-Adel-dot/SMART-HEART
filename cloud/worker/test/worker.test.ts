
import { exports } from "cloudflare:workers";
import { describe, expect, it } from "vitest";

const API_TOKEN = "smart-heart-test-api-token";
const DEVICE_TOKEN = "smart-heart-test-device-token";

function createMessage(
  deviceId: string,
  idempotencyKey: string,
  content: string,
  sender = "Test User"
) {
  return exports.default.fetch(
    `http://localhost/api/devices/${deviceId}/messages`,
    {
      method: "POST",
      headers: {
        Authorization: `Bearer ${API_TOKEN}`,
        "Content-Type": "application/json",
        "Idempotency-Key": idempotencyKey,
      },
      body: JSON.stringify({ content, sender }),
    }
  );
}

function getMessages(deviceId: string) {
  return exports.default.fetch(
    `http://localhost/api/devices/${deviceId}/messages`,
    {
      headers: {
        Authorization: `Bearer ${API_TOKEN}`,
      },
    }
  );
}

describe("SMART HEART Cloud Worker", () => {
  it("returns a healthy service status", async () => {
    const response = await exports.default.fetch(
      "http://localhost/health"
    );

    expect(response.status).toBe(200);
    expect(await response.json()).toEqual({
      service: "smart-heart-cloud",
      status: "ok",
      protocolVersion: 1,
    });
  });

  it("serves the versioned quick-action catalog only to the device token", async () => {
    const deviceId = `catalog-${crypto.randomUUID()}`;
    const authorizedResponse = await exports.default.fetch(
      `http://localhost/api/devices/${deviceId}/quick-actions`,
      {
        headers: {
          Authorization: `Bearer ${DEVICE_TOKEN}`,
        },
      }
    );

    expect(authorizedResponse.status).toBe(200);
    expect(await authorizedResponse.json()).toEqual({
      schemaVersion: 1,
      catalogVersion: 1,
      quickActions: [
        { id: "thinking_of_you", label: "Thinking of you" },
        { id: "miss_you", label: "I miss you" },
        { id: "thank_you", label: "Thank you" },
        { id: "good_night", label: "Good night" },
        { id: "send_message", label: "Message me" },
      ],
    });

    const ownerTokenResponse = await exports.default.fetch(
      `http://localhost/api/devices/${deviceId}/quick-actions`,
      {
        headers: {
          Authorization: `Bearer ${API_TOKEN}`,
        },
      }
    );
    expect(ownerTokenResponse.status).toBe(401);
    expect(await ownerTokenResponse.json()).toEqual({ error: "unauthorized" });
  });

  it("rejects message requests without API authorization", async () => {
    const response = await exports.default.fetch(
      "http://localhost/api/devices/test-device/messages",
      {
        method: "POST",
        headers: {
          "Content-Type": "application/json",
        },
        body: JSON.stringify({
          content: "Test message",
        }),
      }
    );

    expect(response.status).toBe(401);
    expect(await response.json()).toEqual({
      error: "unauthorized",
    });
  });

  it("creates a message successfully", async () => {
    const deviceId = `test-${crypto.randomUUID()}`;
    const idempotencyKey = crypto.randomUUID();

    const response = await createMessage(
      deviceId,
      idempotencyKey,
      "Hello SMART HEART"
    );

    const result = await response.json() as {
      command: {
        eventId: string;
        deviceId: string;
        content: string;
        delivery: string;
      };
      queued: boolean;
    };

    expect(response.status).toBe(201);
    expect(result.command.deviceId).toBe(deviceId);
    expect(result.command.content).toBe("Hello SMART HEART");
    expect(result.command.delivery).toBe("pending");
    expect(result.queued).toBe(true);
  });

  it("stores messages and retrieves them", async () => {
    const deviceId = `test-${crypto.randomUUID()}`;
    const idempotencyKey = crypto.randomUUID();

    const createResponse = await createMessage(
      deviceId,
      idempotencyKey,
      "Persistent message"
    );

    expect(createResponse.status).toBe(201);

    const createResult = await createResponse.json() as {
      command: {
        eventId: string;
        content: string;
      };
    };

    const getResponse = await getMessages(deviceId);
    const getResult = await getResponse.json() as {
      messages: Array<{
        eventId: string;
        content: string;
        delivery: string;
      }>;
    };

    expect(getResponse.status).toBe(200);
    expect(getResult.messages).toHaveLength(1);
    expect(getResult.messages[0].eventId).toBe(
      createResult.command.eventId
    );
    expect(getResult.messages[0].content).toBe(
      "Persistent message"
    );
    expect(getResult.messages[0].delivery).toBe("pending");
  });

  it("returns the existing message for a duplicate request", async () => {
    const deviceId = `test-${crypto.randomUUID()}`;
    const idempotencyKey = crypto.randomUUID();

    const firstResponse = await createMessage(
      deviceId,
      idempotencyKey,
      "Same message"
    );

    const firstResult = await firstResponse.json() as {
      command: { eventId: string };
    };

    const secondResponse = await createMessage(
      deviceId,
      idempotencyKey,
      "Same message"
    );

    const secondResult = await secondResponse.json() as {
      command: { eventId: string };
      duplicateRequest: boolean;
    };

    expect(firstResponse.status).toBe(201);
    expect(secondResponse.status).toBe(200);
    expect(secondResult.command.eventId).toBe(
      firstResult.command.eventId
    );
    expect(secondResult.duplicateRequest).toBe(true);

    const getResponse = await getMessages(deviceId);
    const getResult = await getResponse.json() as {
      messages: unknown[];
    };

    expect(getResult.messages).toHaveLength(1);
  });

  it("rejects an idempotency key reused with different content", async () => {
    const deviceId = `test-${crypto.randomUUID()}`;
    const idempotencyKey = crypto.randomUUID();

    const firstResponse = await createMessage(
      deviceId,
      idempotencyKey,
      "Original message"
    );

    expect(firstResponse.status).toBe(201);

    const secondResponse = await createMessage(
      deviceId,
      idempotencyKey,
      "Different message"
    );

    expect(secondResponse.status).toBe(409);
    expect(await secondResponse.json()).toEqual({
      error: "idempotency_key_reused_with_different_payload",
    });
  });

  it("rejects an idempotency key reused with a different sender", async () => {
    const deviceId = `test-${crypto.randomUUID()}`;
    const idempotencyKey = crypto.randomUUID();

    const firstResponse = await createMessage(
      deviceId,
      idempotencyKey,
      "Same message",
      "User One"
    );

    expect(firstResponse.status).toBe(201);

    const secondResponse = await createMessage(
      deviceId,
      idempotencyKey,
      "Same message",
      "User Two"
    );

    expect(secondResponse.status).toBe(409);
    expect(await secondResponse.json()).toEqual({
      error: "idempotency_key_reused_with_different_payload",
    });
  });

  it("treats surrounding content whitespace as the same request", async () => {
    const deviceId = `test-${crypto.randomUUID()}`;
    const idempotencyKey = crypto.randomUUID();

    const firstResponse = await createMessage(
      deviceId,
      idempotencyKey,
      "Same message"
    );

    const firstResult = await firstResponse.json() as {
      command: { eventId: string };
    };

    const secondResponse = await createMessage(
      deviceId,
      idempotencyKey,
      "  Same message  "
    );

    const secondResult = await secondResponse.json() as {
      command: { eventId: string };
      duplicateRequest: boolean;
    };

    expect(secondResponse.status).toBe(200);
    expect(secondResult.command.eventId).toBe(
      firstResult.command.eventId
    );
    expect(secondResult.duplicateRequest).toBe(true);
  });

  it("treats an omitted sender as the default sender", async () => {
    const deviceId = `test-${crypto.randomUUID()}`;
    const idempotencyKey = crypto.randomUUID();

    const sendRequest = (content: string) =>
      exports.default.fetch(
        `http://localhost/api/devices/${deviceId}/messages`,
        {
          method: "POST",
          headers: {
            Authorization: `Bearer ${API_TOKEN}`,
            "Content-Type": "application/json",
            "Idempotency-Key": idempotencyKey,
          },
          body: JSON.stringify({ content }),
        }
      );

    const firstResponse = await sendRequest("Same message");
    const firstResult = await firstResponse.json() as {
      command: { eventId: string };
    };

    const secondResponse = await sendRequest("Same message");
    const secondResult = await secondResponse.json() as {
      command: { eventId: string };
      duplicateRequest: boolean;
    };

    expect(firstResponse.status).toBe(201);
    expect(secondResponse.status).toBe(200);
    expect(secondResult.command.eventId).toBe(
      firstResult.command.eventId
    );
    expect(secondResult.duplicateRequest).toBe(true);
  });
});
