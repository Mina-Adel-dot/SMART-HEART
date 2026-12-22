import { exports } from "cloudflare:workers";
import { describe, expect, it } from "vitest";

describe("SMART HEART production authentication boundary", () => {
  it("keeps health public without exposing owner or device data", async () => {
    const response = await exports.default.fetch("http://localhost/health");
    expect(response.status).toBe(200);
    expect(await response.json()).toMatchObject({
      service: "smart-heart-cloud",
      status: "ok",
    });
  });

  it("rejects unauthenticated owner identity requests", async () => {
    const response = await exports.default.fetch("http://localhost/api/v1/auth/me");
    expect(response.status).toBe(401);
    expect(await response.json()).toEqual({ error: "unauthorized" });
  });

  it("rejects a wrong shared owner key", async () => {
    const response = await exports.default.fetch(
      "http://localhost/api/v1/devices",
      { headers: { "X-SH-Owner-Key": "wrong-owner-key" } },
    );
    expect(response.status).toBe(401);
  });

  it("does not accept the former shared device token for device routes", async () => {
    const response = await exports.default.fetch(
      "http://localhost/api/devices/demo-heart/quick-actions",
      { headers: { Authorization: "Bearer smart-heart-test-device-token" } },
    );
    expect(response.status).toBe(401);
  });

  it("rejects owner WebSockets without a short-lived HttpOnly ticket cookie", async () => {
    const response = await exports.default.fetch(
      "http://localhost/ws/owner/devices/demo-heart",
      { headers: { Upgrade: "websocket" } },
    );
    expect(response.status).toBe(401);
  });

  it("rejects caller-selected WebSocket roles", async () => {
    const response = await exports.default.fetch(
      "http://localhost/ws/device/devices/demo-heart?role=web",
      { headers: { Upgrade: "websocket" } },
    );
    expect(response.status).toBe(401);
  });

  it("rejects legacy unauthenticated message endpoints", async () => {
    const response = await exports.default.fetch(
      "http://localhost/api/devices/demo-heart/messages",
      { method: "GET" },
    );
    expect(response.status).toBe(404);
  });
  it("rejects legacy Access JWT headers", async () => {
    const response = await exports.default.fetch(
      "http://localhost/api/v1/auth/me",
      { headers: { "Cf-Access-Jwt-Assertion": "not-a-jwt" } },
    );
    expect(response.status).toBe(401);
  });

  it("rejects oversized shared owner keys", async () => {
    const response = await exports.default.fetch(
      "http://localhost/api/v1/auth/me",
      { headers: { "X-SH-Owner-Key": "a".repeat(257) } },
    );
    expect(response.status).toBe(401);
  });

  it("serves the owner dashboard shell from the same Worker origin", async () => {
    const response = await exports.default.fetch("http://localhost/");
    expect(response.status).toBe(200);
    expect(response.headers.get("Content-Type")).toContain("text/html");
    expect(await response.text()).toContain("SMART HEART");
  });

});