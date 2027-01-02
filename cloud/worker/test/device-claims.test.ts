import { beforeEach, describe, expect, it } from "vitest";
import { env } from "cloudflare:test";
import worker from "../src/index";
import { handleClaimRequest } from "../src/device-claims";
import { ownerHeaders } from "./test-helpers";

async function createClaim() {
  const response = await worker.fetch(new Request("http://localhost/api/v1/device-claims", {
    method: "POST",
    headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
    body: JSON.stringify({ displayName: "SMART HEART Gift" }),
  }), env as never);
  expect(response.status).toBe(201);
  return await response.json() as { setupCode: string };
}
let claimSourceCounter = 0;
async function requestClaim(setupCode: string, ip = `198.51.100.${++claimSourceCounter}`) {
  return handleClaimRequest(new Request("http://localhost/api/v1/device-claims/request", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ setupCode }),
  }), env as never, ip);
}
describe("owner-approved device claim flow", () => {
  beforeEach(async () => {
    const expiredAt = Math.floor(Date.now() / 1000) - 1;
    await env.DB.prepare("UPDATE device_setup_claims SET expires_at = ? WHERE redeemed_at IS NULL")
      .bind(expiredAt).run();
    await env.DB.prepare("DELETE FROM device_claim_attempts").run();
  });
  it("rejects oversized claim request bodies without parsing them", async () => {
    const response = await handleClaimRequest(new Request("http://localhost/api/v1/device-claims/request", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ setupCode: "A".repeat(20), padding: "x".repeat(2048) }),
    }), env as never, crypto.randomUUID());
    expect(response.status).toBe(400);
    expect(await response.json()).toEqual({ error: "invalid_claim_payload" });
  });
  it("rate-limits repeated setup-code requests from one source", async () => {
    const claim = await createClaim();
    const ip = "203.0.113.77";
    expect((await requestClaim(claim.setupCode, ip)).status).toBe(201);
    for (let attempt = 0; attempt < 9; attempt += 1) {
      expect((await requestClaim(claim.setupCode, ip)).status).toBe(409);
    }
    const limited = await requestClaim(claim.setupCode, ip);
    expect(limited.status).toBe(429);
    expect(await limited.json()).toEqual({ error: "too_many_claim_attempts" });
  });

  it("does not create a device or consume the claim before approval", async () => {
    const claim = await createClaim();
    const response = await requestClaim(claim.setupCode);
    expect(response.status).toBe(201);
    const pending = await response.json() as { requestId: string; pollToken: string; comparisonPhrase: string };
    expect(pending.pollToken).toMatch(/^[a-f0-9]{64}$/);
    expect(pending.comparisonPhrase).toMatch(/^[a-z]+-[a-z]+$/);
    const poll = await worker.fetch(new Request("http://localhost/api/v1/device-claims/poll", {
      method: "POST", headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ requestId: pending.requestId, pollToken: pending.pollToken }),
    }), env as never);
    expect(poll.status).toBe(200);
    expect(await poll.json()).toEqual({ status: "pending" });
    const devices = await env.DB.prepare("SELECT COUNT(*) AS count FROM devices").first<{ count: number }>();
    expect(devices?.count ?? 0).toBe(0);
  });
  it("requires owner approval and returns the credential only once", async () => {
    const claim = await createClaim();
    const response = await requestClaim(claim.setupCode);
    const pending = await response.json() as { requestId: string; pollToken: string; comparisonPhrase: string };
    const list = await worker.fetch(new Request("http://localhost/api/v1/device-claims/requests", {
      headers: await ownerHeaders(),
    }), env as never);
    expect(list.status).toBe(200);
    const listBody = await list.json() as { requests: Array<{ requestId: string }> };
    expect(listBody.requests.some((row) => row.requestId === pending.requestId)).toBe(true);
    const missingPhrase = await worker.fetch(new Request(`http://localhost/api/v1/device-claims/requests/${pending.requestId}/approve`, {
      method: "POST", headers: await ownerHeaders(),
    }), env as never);
    expect(missingPhrase.status).toBe(400);
    const wrongPhrase = await worker.fetch(new Request(`http://localhost/api/v1/device-claims/requests/${pending.requestId}/approve`, {
      method: "POST", headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
      body: JSON.stringify({ comparisonPhrase: "not-the-phrase" }),
    }), env as never);
    expect(wrongPhrase.status).toBe(409);
    const approved = await worker.fetch(new Request(`http://localhost/api/v1/device-claims/requests/${pending.requestId}/approve`, {
      method: "POST", headers: { ...(await ownerHeaders()), "Content-Type": "application/json" },
      body: JSON.stringify({ comparisonPhrase: pending.comparisonPhrase }),
    }), env as never);
    expect(approved.status).toBe(200);
    const poll = () => worker.fetch(new Request("http://localhost/api/v1/device-claims/poll", {
      method: "POST", headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ requestId: pending.requestId, pollToken: pending.pollToken }),
    }), env as never);
    const completed = await poll();
    expect(completed.status).toBe(201);
    const payload = await completed.json() as { credential: string; device: { id: string } };
    expect(payload.credential).toMatch(/^[a-f0-9]{64}$/);
    expect((await poll()).status).toBe(410);
    const stored = await env.DB.prepare("SELECT credential_hash AS hash FROM devices WHERE id = ? LIMIT 1")
      .bind(payload.device.id).first<{ hash: string }>();
    const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(payload.credential));
    expect(stored?.hash).toBe(Array.from(new Uint8Array(digest), (v) => v.toString(16).padStart(2, "0")).join(""));
  });
  it("rejects unauthenticated owner actions and supports rejection", async () => {
    const claim = await createClaim();
    const response = await requestClaim(claim.setupCode);
    const pending = await response.json() as { requestId: string; pollToken: string };
    const unauth = await worker.fetch(new Request(`http://localhost/api/v1/device-claims/requests/${pending.requestId}/approve`, { method: "POST" }), env as never);
    expect(unauth.status).toBe(401);
    const rejected = await worker.fetch(new Request(`http://localhost/api/v1/device-claims/requests/${pending.requestId}/reject`, {
      method: "POST", headers: await ownerHeaders(),
    }), env as never);
    expect(rejected.status).toBe(200);
    const poll = await worker.fetch(new Request("http://localhost/api/v1/device-claims/poll", {
      method: "POST", headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ requestId: pending.requestId, pollToken: pending.pollToken }),
    }), env as never);
    expect(poll.status).toBe(410);
    expect(await poll.json()).toEqual({ status: "rejected" });
  });
  it("does not disclose request state to an incorrect poll token", async () => {
    const claim = await createClaim();
    const response = await requestClaim(claim.setupCode);
    const pending = await response.json() as { requestId: string; pollToken: string };
    const poll = await worker.fetch(new Request("http://localhost/api/v1/device-claims/poll", {
      method: "POST", headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ requestId: pending.requestId, pollToken: "0".repeat(64) }),
    }), env as never);
    expect(poll.status).toBe(404);
    expect(await poll.json()).toEqual({ error: "claim_request_not_found" });
  });
  it("allows only one active request for a setup claim", async () => {
    const claim = await createClaim();
    const first = await requestClaim(claim.setupCode, "192.0.2.101");
    expect(first.status).toBe(201);
    const second = await requestClaim(claim.setupCode);
    expect(second.status).toBe(409);
    expect(await second.json()).toEqual({ error: "claim_request_already_pending" });
  });
  it("allows a new claim request after an abandoned request expires", async () => {
    const claim = await createClaim();
    const first = await requestClaim(claim.setupCode);
    expect(first.status).toBe(201);
    const firstRequest = await first.json() as { requestId: string; pollToken: string };

    await env.DB.prepare(
      "UPDATE device_claim_requests SET expires_at = ? WHERE request_id = ?",
    ).bind(Math.floor(Date.now() / 1000) - 1, firstRequest.requestId).run();

    const retry = await requestClaim(claim.setupCode, "192.0.2.102");
    expect(retry.status).toBe(201);
    const retried = await retry.json() as { requestId: string };
    expect(retried.requestId).not.toBe(firstRequest.requestId);

    const firstPoll = await worker.fetch(new Request("http://localhost/api/v1/device-claims/poll", {
      method: "POST", headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ requestId: firstRequest.requestId, pollToken: firstRequest.pollToken }),
    }), env as never);
    expect(firstPoll.status).toBe(410);
    expect(await firstPoll.json()).toEqual({ status: "expired" });
  });
  it("disables the legacy bearer-only redemption endpoint", async () => {
    const response = await worker.fetch(new Request("http://localhost/api/v1/device-claims/redeem", {
      method: "POST", headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ setupCode: "A".repeat(20) }),
    }), env as never);
    expect(response.status).toBe(410);
  });
});
