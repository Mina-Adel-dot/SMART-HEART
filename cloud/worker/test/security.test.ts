import { exports } from "cloudflare:workers";
import { describe, expect, it } from "vitest";

const API_TOKEN = "smart-heart-test-api-token";
const DEVICE_TOKEN = "smart-heart-test-device-token";

function postMessage(
  deviceId: string,
  body: string,
  idempotencyKey?: string
) {
  const headers = new Headers({
    Authorization: `Bearer ${API_TOKEN}`,
    "Content-Type": "application/json",
  });

  if (idempotencyKey) {
    headers.set("Idempotency-Key", idempotencyKey);
  }

  return exports.default.fetch(
    `http://localhost/api/devices/${deviceId}/messages`,
    {
      method: "POST",
      headers,
      body,
    }
  );
}

describe("SMART HEART API validation and security", () => {
  it("rejects invalid JSON", async () => {
    const response = await postMessage("validation-test", "{");

    expect(response.status).toBe(400);
    expect(await response.json()).toEqual({
      error: "invalid_json",
    });
  });

  it("rejects an empty message", async () => {
    const response = await postMessage(
      "validation-test",
      JSON.stringify({ content: "   " }),
      crypto.randomUUID()
    );

    expect(response.status).toBe(400);
    expect(await response.json()).toEqual({
      error: "invalid_message_payload",
    });
  });

  it("rejects a message longer than 2000 characters", async () => {
    const response = await postMessage(
      "validation-test",
      JSON.stringify({ content: "A".repeat(2001) }),
      crypto.randomUUID()
    );

    expect(response.status).toBe(400);
  });

  it("requires a valid idempotency key", async () => {
    const response = await postMessage(
      "validation-test",
      JSON.stringify({ content: "Valid message" }),
      "invalid-key"
    );

    expect(response.status).toBe(400);
    expect(await response.json()).toEqual({
      error: "valid_idempotency_key_required",
    });
  });

  it("requires a WebSocket upgrade", async () => {
    const response = await exports.default.fetch(
      "http://localhost/ws/devices/validation-test?role=device",
      {
        headers: {
          Authorization: `Bearer ${DEVICE_TOKEN}`,
        },
      }
    );

    expect(response.status).toBe(426);
    expect(await response.json()).toEqual({
      error: "websocket_upgrade_required",
    });
  });

  it("rejects unauthorized device WebSocket connections", async () => {
    const response = await exports.default.fetch(
      "http://localhost/ws/devices/validation-test?role=device",
      {
        headers: {
          Upgrade: "websocket",
        },
      }
    );

    expect(response.status).toBe(401);
    expect(await response.json()).toEqual({
      error: "unauthorized",
    });
  });

  it("rejects an invalid WebSocket role", async () => {
    const response = await exports.default.fetch(
      "http://localhost/ws/devices/validation-test?role=admin",
      {
        headers: {
          Upgrade: "websocket",
          Authorization: `Bearer ${API_TOKEN}`,
        },
      }
    );

    expect(response.status).toBe(400);
    expect(await response.json()).toEqual({
      error: "invalid_role",
    });
  });
});
