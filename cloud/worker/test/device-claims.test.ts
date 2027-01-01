import { env } from "cloudflare:test";
import { exports } from "cloudflare:workers";
import { describe, expect, it } from "vitest";
import { ownerHeaders } from "./test-helpers";

async function sha256Hex(value: string): Promise<string> {
  const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(value));
  return Array.from(new Uint8Array(digest), (byte) => byte.toString(16).padStart(2, "0")).join("");
}

async function createClaim(displayName = "SMART HEART Gift") {
  return exports.default.fetch("http://localhost/api/v1/device-claims", {
    method: "POST",
    headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
    body: JSON.stringify({ displayName }),
  });
}

async function redeem(setupCode: string, ip = "192.0.2.41") {
  return exports.default.fetch("http://localhost/api/v1/device-claims/redeem", {
    method: "POST",
    headers: { "Content-Type": "application/json", "CF-Connecting-IP": ip },
    body: JSON.stringify({ setupCode }),
  });
}

describe("one-time device claim codes", () => {
  it("creates a short-lived code for an authenticated owner and stores only its hash", async () => {
    const unauthorized = await exports.default.fetch("http://localhost/api/v1/device-claims", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ displayName: "No owner" }),
    });
    expect(unauthorized.status).toBe(401);

    const response = await createClaim("Mina's SMART HEART");
    expect(response.status).toBe(201);
    const payload = await response.json() as {
      setupCode: string;
      displayName: string;
      expiresAt: string;
      expiresInSeconds: number;
    };
    expect(payload.setupCode).toMatch(/^[A-F0-9]{4}(?:-[A-F0-9]{4}){4}$/);
    expect(payload.displayName).toBe("Mina's SMART HEART");
    expect(payload.expiresInSeconds).toBe(900);
    expect(Number.isFinite(Date.parse(payload.expiresAt))).toBe(true);

    const codeHash = await sha256Hex(payload.setupCode.replace(/-/g, ""));
    const stored = await env.DB.prepare(
      "SELECT code_hash AS codeHash, device_id AS deviceId, expires_at AS expiresAt, redeemed_at AS redeemedAt FROM device_setup_claims WHERE code_hash = ? LIMIT 1",
    ).bind(codeHash).first<{
      codeHash: string;
      deviceId: string;
      expiresAt: number;
      redeemedAt: string | null;
    }>();
    expect(stored).toBeTruthy();
    expect(stored?.codeHash).toBe(codeHash);
    expect(stored?.deviceId).toMatch(/^[a-f0-9]{32}$/);
    expect(stored?.redeemedAt).toBeNull();
    expect(stored?.expiresAt).toBeGreaterThan(Math.floor(Date.now() / 1000));
  });

  it("redeems once, creates the device credential hash, and never stores the bearer token in plaintext", async () => {
    const issued = await createClaim();
    const claim = await issued.json() as { setupCode: string };
    const response = await redeem(claim.setupCode, "192.0.2.42");
    expect(response.status).toBe(201);

    const payload = await response.json() as {
      device: { id: string; displayName: string };
      credential: string;
      credentialNotice: string;
    };
    expect(payload.device.id).toMatch(/^[a-f0-9]{32}$/);
    expect(payload.device.displayName).toBe("SMART HEART Gift");
    expect(payload.credential).toMatch(/^[a-f0-9]{64}$/);
    expect(payload.credentialNotice).toContain("shown only once");

    const stored = await env.DB.prepare(
      "SELECT credential_hash AS credentialHash, display_name AS displayName FROM devices WHERE id = ? LIMIT 1",
    ).bind(payload.device.id).first<{ credentialHash: string; displayName: string }>();
    expect(stored?.credentialHash).toBe(await sha256Hex(payload.credential));
    expect(stored?.credentialHash).not.toBe(payload.credential);
    expect(stored?.displayName).toBe("SMART HEART Gift");

    const replay = await redeem(claim.setupCode, "192.0.2.43");
    expect(replay.status).toBe(400);
    expect(await replay.json()).toEqual({ error: "invalid_or_expired_setup_code" });
  });

  it("rejects expired, malformed, and unknown setup codes", async () => {
    const issued = await createClaim();
    const claim = await issued.json() as { setupCode: string };
    const normalized = claim.setupCode.replace(/-/g, "");
    const codeHash = await sha256Hex(normalized);
    await env.DB.prepare(
      "UPDATE device_setup_claims SET expires_at = ? WHERE code_hash = ?",
    ).bind(Math.floor(Date.now() / 1000) - 1, codeHash).run();

    const expired = await redeem(claim.setupCode, "192.0.2.44");
    expect(expired.status).toBe(400);
    expect(await expired.json()).toEqual({ error: "invalid_or_expired_setup_code" });

    const malformed = await redeem("not-a-valid-code", "192.0.2.45");
    expect(malformed.status).toBe(400);
    expect(await malformed.json()).toEqual({ error: "invalid_or_expired_setup_code" });
  });

  it("rate limits repeated claim attempts by source IP", async () => {
    const ip = "192.0.2.46";
    for (let attempt = 0; attempt < 10; attempt += 1) {
      const response = await redeem("00000000000000000000", ip);
      expect(response.status).toBe(400);
    }
    const limited = await redeem("00000000000000000000", ip);
    expect(limited.status).toBe(429);
    expect(await limited.json()).toEqual({ error: "too_many_claim_attempts" });
  });

  it("rejects malformed owner claim requests and caps active claims", async () => {
    await env.DB.prepare("DELETE FROM device_setup_claims WHERE owner_id = 1 AND redeemed_at IS NULL").run();
    const malformed = await exports.default.fetch("http://localhost/api/v1/device-claims", {
      method: "POST",
      headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
      body: JSON.stringify({ displayName: "Good", extra: true }),
    });
    expect(malformed.status).toBe(400);

    for (let index = 0; index < 5; index += 1) {
      const response = await createClaim("Gift " + index);
      expect(response.status).toBe(201);
    }
    const capped = await createClaim("Sixth Gift");
    expect(capped.status).toBe(429);
    expect(await capped.json()).toEqual({ error: "too_many_active_device_claims" });
  });
});
