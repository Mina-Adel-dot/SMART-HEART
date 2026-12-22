import { env } from "cloudflare:test";
import { exports } from "cloudflare:workers";
import { describe, expect, it } from "vitest";
import { ownerHeaders, seedDevice, seedOwner } from "./test-helpers";

async function createMessage(deviceId: string, idempotencyKey: string, content: string, sender = "Test User") {
  return exports.default.fetch(`http://localhost/api/v1/devices/${deviceId}/messages`, {
    method: "POST",
    headers: {
      ...(await ownerHeaders()),
      "Content-Type": "application/json",
      "Idempotency-Key": idempotencyKey,
    },
    body: JSON.stringify({ content, sender }),
  });
}

async function getMessages(deviceId: string) {
  return exports.default.fetch(`http://localhost/api/v1/devices/${deviceId}/messages`, {
    headers: await ownerHeaders(),
  });
}

describe("SMART HEART Cloud Worker", () => {
  it("returns a healthy service status", async () => {
    const response = await exports.default.fetch("http://localhost/health");
    expect(response.status).toBe(200);
    expect(await response.json()).toEqual({
      service: "smart-heart-cloud",
      status: "ok",
      protocolVersion: 1,
    });
  });

  it("serves the versioned quick-action catalog only to the provisioned device", async () => {
    const deviceId = `catalog-${crypto.randomUUID()}`;
    const credential = await seedDevice(deviceId);
    const authorizedResponse = await exports.default.fetch(
      `http://localhost/api/devices/${deviceId}/quick-actions`,
      { headers: { Authorization: `Bearer ${credential}` } },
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

    const wrongCredential = await exports.default.fetch(
      `http://localhost/api/devices/${deviceId}/quick-actions`,
      { headers: { Authorization: "Bearer " + "0".repeat(64) } },
    );
    expect(wrongCredential.status).toBe(401);
  });

  it("returns owner-scoped live device health without inventing hardware telemetry", async () => {
    await seedOwner();
    const deviceId = `health-${crypto.randomUUID()}`;
    await seedDevice(deviceId);

    const response = await exports.default.fetch(
      `http://localhost/api/v1/devices/${deviceId}/health`,
      { headers: await ownerHeaders() },
    );
    const health = await response.json() as {
      deviceId: string;
      observedAt: string;
      connection: string;
      activeDeviceSockets: number;
      activeOwnerSockets: number;
      lastSeenAt: string | null;
    };

    expect(response.status).toBe(200);
    expect(health.deviceId).toBe(deviceId);
    expect(Number.isFinite(Date.parse(health.observedAt))).toBe(true);
    expect(health.connection).toBe("disconnected");
    expect(health.activeDeviceSockets).toBe(0);
    expect(health.activeOwnerSockets).toBe(0);
    expect(health.lastSeenAt).toBeNull();

    const unauthorized = await exports.default.fetch(
      `http://localhost/api/v1/devices/${deviceId}/health`,
    );
    expect(unauthorized.status).toBe(401);

    const unowned = await exports.default.fetch(
      `http://localhost/api/v1/devices/other-${crypto.randomUUID()}/health`,
      { headers: await ownerHeaders() },
    );
    expect(unowned.status).toBe(404);
  });

  it("rejects message requests without owner authentication", async () => {
    const response = await exports.default.fetch(
      "http://localhost/api/v1/devices/test-device/messages",
      { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ content: "No auth" }) },
    );
    expect(response.status).toBe(401);
    expect(await response.json()).toEqual({ error: "unauthorized" });
  });

  it("creates a message successfully for the bound owner", async () => {
    await seedOwner();
    const deviceId = `test-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const response = await createMessage(deviceId, crypto.randomUUID(), "Hello SMART HEART");
    const result = await response.json() as { command: { deviceId: string; content: string; delivery: string }; queued: boolean };
    expect(response.status).toBe(201);
    expect(result.command.deviceId).toBe(deviceId);
    expect(result.command.content).toBe("Hello SMART HEART");
    expect(result.command.delivery).toBe("pending");
    expect(result.queued).toBe(true);
  });

  it("stores messages and retrieves them", async () => {
    await seedOwner();
    const deviceId = `test-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const createResponse = await createMessage(deviceId, crypto.randomUUID(), "Persistent message");
    const created = await createResponse.json() as { command: { eventId: string } };
    const getResponse = await getMessages(deviceId);
    const history = await getResponse.json() as { messages: Array<{ eventId: string; content: string; delivery: string }> };
    expect(createResponse.status).toBe(201);
    expect(getResponse.status).toBe(200);
    expect(history.messages).toHaveLength(1);
    expect(history.messages[0].eventId).toBe(created.command.eventId);
    expect(history.messages[0].content).toBe("Persistent message");
    expect(history.messages[0].delivery).toBe("pending");
  });

  it("sets, updates, and removes an owner-scoped message reaction", async () => {
    await seedOwner();
    const deviceId = `reaction-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const created = await createMessage(deviceId, crypto.randomUUID(), "A message to react to");
    expect(created.status).toBe(201);
    const command = (await created.json() as { command: { messageId: string } }).command;
    const url = `http://localhost/api/v1/devices/${deviceId}/messages/${command.messageId}/reaction`;
    const owner = await ownerHeaders();

    const set = await exports.default.fetch(url, {
      method: "PUT",
      headers: { ...owner, "Content-Type": "application/json" },
      body: JSON.stringify({ reaction: "heart" }),
    });
    expect(set.status).toBe(200);
    expect(await set.json()).toMatchObject({ deviceId, messageId: command.messageId, reaction: "heart" });

    const update = await exports.default.fetch(url, {
      method: "PUT",
      headers: { ...owner, "Content-Type": "application/json" },
      body: JSON.stringify({ reaction: "sparkles" }),
    });
    expect(update.status).toBe(200);

    const history = await (await getMessages(deviceId)).json() as {
      messages: Array<{ messageId: string; reaction: string | null }>;
    };
    expect(history.messages[0]).toMatchObject({
      messageId: command.messageId,
      reaction: "sparkles",
    });

    const remove = await exports.default.fetch(url, {
      method: "PUT",
      headers: { ...owner, "Content-Type": "application/json" },
      body: JSON.stringify({ reaction: null }),
    });
    expect(remove.status).toBe(200);
    const afterRemoval = await (await getMessages(deviceId)).json() as {
      messages: Array<{ messageId: string; reaction: string | null }>;
    };
    expect(afterRemoval.messages[0].reaction).toBeNull();
  });

  it("rejects invalid reactions and prevents another owner from reacting", async () => {
    await seedOwner();
    const deviceId = `reaction-isolation-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const created = await createMessage(deviceId, crypto.randomUUID(), "Private message");
    const command = (await created.json() as { command: { messageId: string } }).command;
    const url = `http://localhost/api/v1/devices/${deviceId}/messages/${command.messageId}/reaction`;

    const invalid = await exports.default.fetch(url, {
      method: "PUT",
      headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
      body: JSON.stringify({ reaction: "fire" }),
    });
    expect(invalid.status).toBe(400);
    expect(await invalid.json()).toEqual({ error: "unsupported_reaction" });

    const otherOwner = await exports.default.fetch(url, {
      method: "PUT",
      headers: { ...(await ownerHeaders("other-owner@example.com")), "Content-Type": "application/json" },
      body: JSON.stringify({ reaction: "heart" }),
    });
    expect(otherOwner.status).toBe(401);
  });

  it("returns the existing message for a duplicate request", async () => {
    await seedOwner();
    const deviceId = `test-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const key = crypto.randomUUID();
    const first = await createMessage(deviceId, key, "Same message");
    const firstResult = await first.json() as { command: { eventId: string } };
    const second = await createMessage(deviceId, key, "Same message");
    const secondResult = await second.json() as { command: { eventId: string }; duplicateRequest: boolean };
    expect(first.status).toBe(201);
    expect(second.status).toBe(200);
    expect(secondResult.command.eventId).toBe(firstResult.command.eventId);
    expect(secondResult.duplicateRequest).toBe(true);
    const history = await (await getMessages(deviceId)).json() as { messages: unknown[] };
    expect(history.messages).toHaveLength(1);
  });

  it("rejects an idempotency key reused with a different payload", async () => {
    await seedOwner();
    const deviceId = `test-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const key = crypto.randomUUID();
    expect((await createMessage(deviceId, key, "Original message")).status).toBe(201);
    const response = await createMessage(deviceId, key, "Different message");
    expect(response.status).toBe(409);
    expect(await response.json()).toEqual({ error: "idempotency_key_reused_with_different_payload" });
  });

  it("does not expose another owner's device messages", async () => {
    await seedOwner();
    const deviceId = `test-${crypto.randomUUID()}`;
    // This device is not registered to the authenticated owner.
    const response = await getMessages(deviceId);
    expect(response.status).toBe(404);
    expect(await response.json()).toEqual({ error: "device_not_found" });
  });
  it("rotates and revokes an individual device credential", async () => {
    await seedOwner();
    const deviceId = `lifecycle-${crypto.randomUUID()}`;
    const oldCredential = await seedDevice(deviceId);
    const rotate = await exports.default.fetch(
      `http://localhost/api/v1/devices/${deviceId}/credential/rotate`,
      { method: "POST", headers: await ownerHeaders() },
    );
    expect(rotate.status).toBe(201);
    const rotated = await rotate.json() as { credential: string };
    expect(rotated.credential).toBeTruthy();

    const oldAccess = await exports.default.fetch(
      `http://localhost/api/devices/${deviceId}/quick-actions`,
      { headers: { Authorization: `Bearer ${oldCredential}` } },
    );
    expect(oldAccess.status).toBe(401);

    const newAccess = await exports.default.fetch(
      `http://localhost/api/devices/${deviceId}/quick-actions`,
      { headers: { Authorization: `Bearer ${rotated.credential}` } },
    );
    expect(newAccess.status).toBe(200);

    const revoke = await exports.default.fetch(
      `http://localhost/api/v1/devices/${deviceId}/revoke`,
      { method: "POST", headers: await ownerHeaders() },
    );
    expect(revoke.status).toBe(200);

    const revokedAccess = await exports.default.fetch(
      `http://localhost/api/devices/${deviceId}/quick-actions`,
      { headers: { Authorization: `Bearer ${rotated.credential}` } },
    );
    expect(revokedAccess.status).toBe(401);
  });

  it("rejects cross-origin state-changing owner requests", async () => {
    await seedOwner();
    const response = await exports.default.fetch(
      "http://localhost/api/v1/devices",
      {
        method: "POST",
        headers: {
          ...(await ownerHeaders()),
          Origin: "https://attacker.example",
          "Content-Type": "application/json",
        },
        body: JSON.stringify({ displayName: "Injected device" }),
      },
    );
    expect(response.status).toBe(403);
    expect(await response.json()).toEqual({ error: "cross_origin_request_denied" });
  });

  it("rejects oversized message request bodies", async () => {
    await seedOwner();
    const deviceId = `oversized-${crypto.randomUUID()}`;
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
        body: " ".repeat(16_385),
      },
    );
    expect(response.status).toBe(413);
    expect(await response.json()).toEqual({ error: "request_body_too_large" });
  });

  it("serves defaults and versions owner configuration updates", async () => {
    await seedOwner();
    const deviceId = `config-${crypto.randomUUID()}`;
    const credential = await seedDevice(deviceId);
    const owner = await ownerHeaders();

    const initial = await exports.default.fetch(
      `http://localhost/api/v1/devices/${deviceId}/config`,
      { headers: owner },
    );
    const initialData = await initial.json() as { version: number; config: { lighting: { preset: string } } };
    expect(initial.status).toBe(200);
    expect(initialData.version).toBe(0);
    expect(initialData.config.lighting.preset).toBe("ruby_red");

    const config = {
      schemaVersion: 1,
      lighting: {
        mode: "custom",
        preset: "ruby_red",
        color: { red: 180, green: 20, blue: 70 },
        brightness: 55,
        effect: "breathing",
        periodMs: 3200,
      },
      ambient: {
        enabled: true,
        quietHours: { enabled: true, start: "23:00", end: "07:30" },
      },
      privacy: { pinEnabled: true, hideSecretMessagePreviews: true },
    };
    const update = await exports.default.fetch(
      `http://localhost/api/v1/devices/${deviceId}/config`,
      {
        method: "PUT",
        headers: { ...owner, "Content-Type": "application/json" },
        body: JSON.stringify({ expectedVersion: 0, config }),
      },
    );
    const updated = await update.json() as { version: number; delivery: string; config: typeof config };
    expect(update.status).toBe(200);
    expect(updated.version).toBe(1);
    expect(updated.delivery).toBe("stored_for_sync");
    expect(updated.config).toEqual(config);

    const deviceRead = await exports.default.fetch(
      `http://localhost/api/devices/${deviceId}/config`,
      { headers: { Authorization: `Bearer ${credential}` } },
    );
    const deviceData = await deviceRead.json() as { version: number; config: typeof config };
    expect(deviceRead.status).toBe(200);
    expect(deviceData.version).toBe(1);
    expect(deviceData.config).toEqual(config);
  });

  it("rejects stale configuration versions and unsafe configuration fields", async () => {
    await seedOwner();
    const deviceId = `config-conflict-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const url = `http://localhost/api/v1/devices/${deviceId}/config`;
    const owner = await ownerHeaders();
    const validConfig = {
      schemaVersion: 1,
      lighting: {
        mode: "preset", preset: "ruby_red",
        color: { red: 220, green: 12, blue: 48 },
        brightness: 70, effect: "steady", periodMs: 2400,
      },
      ambient: {
        enabled: true,
        quietHours: { enabled: false, start: "22:00", end: "07:00" },
      },
      privacy: { pinEnabled: false, hideSecretMessagePreviews: true },
    };

    const first = await exports.default.fetch(url, {
      method: "PUT",
      headers: { ...owner, "Content-Type": "application/json" },
      body: JSON.stringify({ expectedVersion: 0, config: validConfig }),
    });
    expect(first.status).toBe(200);

    const stale = await exports.default.fetch(url, {
      method: "PUT",
      headers: { ...owner, "Content-Type": "application/json" },
      body: JSON.stringify({ expectedVersion: 0, config: validConfig }),
    });
    expect(stale.status).toBe(409);
    expect(await stale.json()).toMatchObject({
      error: "configuration_version_conflict",
      currentVersion: 1,
    });

    const unsafe = {
      ...validConfig,
      privacy: { ...validConfig.privacy, pin: "1234" },
    };
    const invalid = await exports.default.fetch(url, {
      method: "PUT",
      headers: { ...owner, "Content-Type": "application/json" },
      body: JSON.stringify({ expectedVersion: 1, config: unsafe }),
    });
    expect(invalid.status).toBe(400);
    expect(await invalid.json()).toEqual({ error: "invalid_configuration_request" });
  });

  it("creates, lists, and unlocks time capsules when their release time arrives", async () => {
    await seedOwner();
    const deviceId = `capsule-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const url = `http://localhost/api/v1/devices/${deviceId}/time-capsules`;
    const unlockAt = new Date(Date.now() + 60_000).toISOString();

    const create = await exports.default.fetch(url, {
      method: "POST",
      headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
      body: JSON.stringify({
        title: "A future memory",
        content: "Open this when the time is right.",
        unlockAt,
      }),
    });
    expect(create.status).toBe(201);
    const created = await create.json() as {
      capsule: { capsuleId: string; title: string; status: string; unlockAt: string; content: string | null };
    };
    expect(created.capsule).toMatchObject({
      title: "A future memory",
      status: "sealed",
      unlockAt,
      content: null,
    });

    const before = await exports.default.fetch(url, { headers: await ownerHeaders() });
    const beforeData = await before.json() as { capsules: Array<{ capsuleId: string; status: string; content: string | null }> };
    expect(before.status).toBe(200);
    expect(beforeData.capsules[0]).toMatchObject({
      capsuleId: created.capsule.capsuleId,
      status: "sealed",
      content: null,
    });

    await env.DB.prepare(
      "UPDATE time_capsules SET unlock_at = ? WHERE capsule_id = ?",
    ).bind(new Date(Date.now() - 1000).toISOString(), created.capsule.capsuleId).run();

    const after = await exports.default.fetch(url, { headers: await ownerHeaders() });
    const afterData = await after.json() as {
      capsules: Array<{ capsuleId: string; status: string; unlockedAt: string | null; content: string | null }>;
    };
    expect(after.status).toBe(200);
    expect(afterData.capsules[0].status).toBe("unlocked");
    expect(afterData.capsules[0].unlockedAt).toBeTruthy();
    expect(afterData.capsules[0].content).toBe("Open this when the time is right.");
  });

  it("keeps time capsules isolated between devices owned by the same account", async () => {
    await seedOwner();
    const firstDevice = `capsule-owner-a-${crypto.randomUUID()}`;
    const secondDevice = `capsule-owner-b-${crypto.randomUUID()}`;
    await seedDevice(firstDevice);
    await seedDevice(secondDevice);
    const unlockAt = new Date(Date.now() + 60_000).toISOString();

    const create = await exports.default.fetch(
      `http://localhost/api/v1/devices/${firstDevice}/time-capsules`,
      {
        method: "POST",
        headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
        body: JSON.stringify({
          title: "Private to one device",
          content: "This must not appear in another device timeline.",
          unlockAt,
        }),
      },
    );
    expect(create.status).toBe(201);

    const otherDevice = await exports.default.fetch(
      `http://localhost/api/v1/devices/${secondDevice}/time-capsules`,
      { headers: await ownerHeaders() },
    );
    expect(otherDevice.status).toBe(200);
    expect(await otherDevice.json()).toEqual({ capsules: [] });
  });

  it("rejects invalid time capsules and unauthorized capsule access", async () => {
    await seedOwner();
    const deviceId = `capsule-validation-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const url = `http://localhost/api/v1/devices/${deviceId}/time-capsules`;
    const past = new Date(Date.now() - 60_000).toISOString();

    const invalid = await exports.default.fetch(url, {
      method: "POST",
      headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
      body: JSON.stringify({ title: "Expired", content: "Too late", unlockAt: past }),
    });
    expect(invalid.status).toBe(400);

    const unauthorized = await exports.default.fetch(url, {
      headers: await ownerHeaders("different-owner@example.com"),
    });
    expect(unauthorized.status).toBe(401);
  });

  it("does not expose device configuration to invalid device credentials", async () => {
    await seedOwner();
    const deviceId = `config-auth-${crypto.randomUUID()}`;
    await seedDevice(deviceId);
    const response = await exports.default.fetch(
      `http://localhost/api/devices/${deviceId}/config`,
      { headers: { Authorization: "Bearer invalid-credential" } },
    );
    expect(response.status).toBe(401);
    expect(await response.json()).toEqual({ error: "unauthorized" });
  });

});