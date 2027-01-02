import { sha256Hex } from "./auth";

interface ClaimEnv { DB: D1Database; }

function reply(data: unknown, status = 200): Response {
  return Response.json(data, { status, headers: { "Cache-Control": "no-store", "Pragma": "no-cache" } });
}

function randomHex(bytes: number): string {
  return Array.from(crypto.getRandomValues(new Uint8Array(bytes)), (value) => value.toString(16).padStart(2, "0")).join("");
}

const WORDS = ["amber", "apricot", "birch", "cobalt", "comet", "coral", "dawn", "ember", "fern", "harbor", "indigo", "jade", "lilac", "maple", "meadow", "orbit", "pebble", "pluto", "raven", "river", "spruce", "velvet", "willow", "zephyr"];

async function parseSmallJson(request: Request, maxBytes = 1024): Promise<Record<string, unknown> | null> {
  const contentLength = request.headers.get("Content-Length");
  if (contentLength !== null) {
    if (!/^\d+$/.test(contentLength)) return null;
    const length = Number(contentLength);
    if (!Number.isSafeInteger(length) || length > maxBytes) return null;
  }

  const reader = request.body?.getReader();
  if (!reader) return null;

  const chunks: Uint8Array[] = [];
  let totalBytes = 0;
  try {
    while (true) {
      const { done, value } = await reader.read();
      if (done) break;
      totalBytes += value.byteLength;
      if (totalBytes > maxBytes) {
        try { await reader.cancel(); } catch { /* The oversized body is already rejected. */ }
        return null;
      }
      chunks.push(value);
    }
  } catch {
    return null;
  } finally {
    try { reader.releaseLock(); } catch { /* A cancelled stream may already be released. */ }
  }

  const bytes = new Uint8Array(totalBytes);
  let offset = 0;
  for (const chunk of chunks) {
    bytes.set(chunk, offset);
    offset += chunk.byteLength;
  }

  let raw: string;
  try {
    raw = new TextDecoder("utf-8", { fatal: true, ignoreBOM: true }).decode(bytes);
  } catch {
    return null;
  }

  try {
    const value: unknown = JSON.parse(raw);
    return value && typeof value === "object" && !Array.isArray(value) ? value as Record<string, unknown> : null;
  } catch { return null; }
}

export async function handleClaimRequest(
  request: Request,
  env: ClaimEnv,
  sourceIp = request.headers.get("CF-Connecting-IP") || "unknown",
): Promise<Response> {
  const now = Math.floor(Date.now() / 1000);
  const ipHash = await sha256Hex(sourceIp);
  const attempts = await env.DB.prepare(
    "INSERT INTO device_claim_attempts (ip_hash, window_started_at, attempts) VALUES (?, ?, 1) ON CONFLICT(ip_hash) DO UPDATE SET window_started_at = CASE WHEN device_claim_attempts.window_started_at <= ? THEN excluded.window_started_at ELSE device_claim_attempts.window_started_at END, attempts = CASE WHEN device_claim_attempts.window_started_at <= ? THEN 1 ELSE device_claim_attempts.attempts + 1 END RETURNING attempts",
  ).bind(ipHash, now, now - 900, now - 900).first<{ attempts: number }>();
  if (!attempts || attempts.attempts > 10) return reply({ error: "too_many_claim_attempts" }, 429);

  const body = await parseSmallJson(request);
  if (!body || Object.keys(body).length !== 1 || typeof body.setupCode !== "string") {
    return reply({ error: "invalid_claim_payload" }, 400);
  }
  const normalized = body.setupCode.trim().replace(/-/g, "").toUpperCase();
  if (!/^[A-F0-9]{20}$/.test(normalized)) return reply({ error: "invalid_or_expired_setup_code" }, 400);

  const codeHash = await sha256Hex(normalized);
  const claim = await env.DB.prepare(
    "SELECT code_hash AS codeHash, expires_at AS expiresAt, redeemed_at AS redeemedAt FROM device_setup_claims WHERE code_hash = ? LIMIT 1",
  ).bind(codeHash).first<{ codeHash: string; expiresAt: number; redeemedAt: string | null }>();
  if (!claim || claim.redeemedAt || claim.expiresAt <= now) {
    return reply({ error: "invalid_or_expired_setup_code" }, 400);
  }

  // Expired pending/approved rows still occupy the partial unique index.
  // Retire them before inserting so an abandoned setup attempt can be retried.
  await env.DB.prepare(
    "UPDATE device_claim_requests SET status = 'expired' WHERE code_hash = ? AND status IN ('pending', 'approved') AND expires_at <= ?",
  ).bind(codeHash, now).run();

  const requestId = crypto.randomUUID();
  const pollToken = randomHex(32);
  const pollTokenHash = await sha256Hex(pollToken);
  const phrase = WORDS[crypto.getRandomValues(new Uint8Array(1))[0] % WORDS.length] + "-" +
    WORDS[crypto.getRandomValues(new Uint8Array(1))[0] % WORDS.length];
  const expiresAt = Math.min(claim.expiresAt, now + 600);
  try {
    await env.DB.prepare(
      "INSERT INTO device_claim_requests (request_id, code_hash, poll_token_hash, comparison_phrase, status, created_at, expires_at) VALUES (?, ?, ?, ?, 'pending', ?, ?)",
    ).bind(requestId, codeHash, pollTokenHash, phrase, new Date().toISOString(), expiresAt).run();
  } catch {
    return reply({ error: "claim_request_already_pending" }, 409);
  }

  return reply({
    requestId,
    pollToken,
    comparisonPhrase: phrase,
    expiresAt: new Date(expiresAt * 1000).toISOString(),
    expiresInSeconds: expiresAt - now,
    nextStep: "Tell the owner this comparison phrase through a separate private channel. Wait for owner approval.",
  }, 201);
}

export async function handleOwnerClaimRequests(request: Request, env: ClaimEnv, ownerEmail: string): Promise<Response> {
  const owner = await env.DB.prepare("SELECT id FROM owner_accounts WHERE email = ? LIMIT 1")
    .bind(ownerEmail).first<{ id: number }>();
  if (!owner) return reply({ error: "unauthorized" }, 401);

  const url = new URL(request.url);
  if (url.pathname === "/api/v1/device-claims/requests" && request.method === "GET") {
    const rows = await env.DB.prepare(
      `SELECT r.request_id AS requestId, c.display_name AS displayName,
              r.comparison_phrase AS comparisonPhrase, r.status,
              r.created_at AS createdAt, r.expires_at AS expiresAt
       FROM device_claim_requests r
       JOIN device_setup_claims c ON c.code_hash = r.code_hash
       WHERE c.owner_id = ? AND r.status IN ('pending', 'approved')
         AND r.expires_at > ?
       ORDER BY r.created_at ASC LIMIT 50`,
    ).bind(owner.id, Math.floor(Date.now() / 1000)).all();
    return reply({ requests: rows.results ?? [] });
  }

  const match = url.pathname.match(/^\/api\/v1\/device-claims\/requests\/([0-9a-f-]{36})\/(approve|reject)$/i);
  if (!match || request.method !== "POST") return reply({ error: "not_found" }, 404);
  const [, requestId, action] = match;
  let comparisonPhrase: string | null = null;
  if (action === "approve") {
    const body = await parseSmallJson(request);
    if (!body || Object.keys(body).length !== 1 ||
        typeof body.comparisonPhrase !== "string" ||
        body.comparisonPhrase.length < 3 || body.comparisonPhrase.length > 40) {
      return reply({ error: "comparison_phrase_required" }, 400);
    }
    comparisonPhrase = body.comparisonPhrase;
  }
  const now = Math.floor(Date.now() / 1000);
  const status = action === "approve" ? "approved" : "rejected";
  const updated = await env.DB.prepare(
    `UPDATE device_claim_requests
     SET status = ?, approved_at = CASE WHEN ? = 'approved' THEN ? ELSE approved_at END
     WHERE request_id = ? AND status = 'pending' AND expires_at > ?
       AND (? IS NULL OR comparison_phrase = ?)
       AND code_hash IN (SELECT code_hash FROM device_setup_claims WHERE owner_id = ? AND redeemed_at IS NULL AND expires_at > ?)
     RETURNING request_id`,
  ).bind(status, status, new Date().toISOString(), requestId, now,
    comparisonPhrase, comparisonPhrase, owner.id, now)
    .first<{ request_id: string }>();
  if (!updated) return reply({ error: "claim_request_not_actionable" }, 409);
  return reply({ requestId, status });
}

export async function handleClaimPoll(request: Request, env: ClaimEnv): Promise<Response> {
  const body = await parseSmallJson(request);
  if (!body || Object.keys(body).length !== 2 ||
      typeof body.requestId !== "string" || !/^[0-9a-f-]{36}$/i.test(body.requestId) ||
      typeof body.pollToken !== "string" || !/^[a-f0-9]{64}$/i.test(body.pollToken)) {
    return reply({ error: "invalid_claim_poll" }, 400);
  }
  const tokenHash = await sha256Hex(body.pollToken);
  const now = Math.floor(Date.now() / 1000);
  const pending = await env.DB.prepare(
    `SELECT r.status, r.expires_at AS expiresAt, r.code_hash AS codeHash,
            c.device_id AS deviceId, c.owner_id AS ownerId, c.display_name AS displayName,
            c.expires_at AS claimExpiresAt
     FROM device_claim_requests r
     JOIN device_setup_claims c ON c.code_hash = r.code_hash
     WHERE r.request_id = ? AND r.poll_token_hash = ? LIMIT 1`,
  ).bind(body.requestId, tokenHash).first<{
    status: string; expiresAt: number; codeHash: string; deviceId: string;
    ownerId: number; displayName: string; claimExpiresAt: number;
  }>();
  if (!pending) return reply({ error: "claim_request_not_found" }, 404);
  if (pending.status === "completed") return reply({ error: "claim_already_completed" }, 410);
  if (pending.status === "rejected") return reply({ status: "rejected" }, 410);
  if (pending.status === "expired" || pending.expiresAt <= now || pending.claimExpiresAt <= now) {
    await env.DB.prepare(
      "UPDATE device_claim_requests SET status = 'expired' WHERE request_id = ? AND status IN ('pending', 'approved')",
    ).bind(body.requestId).run();
    return reply({ status: "expired" }, 410);
  }
  if (pending.status === "pending") return reply({ status: "pending" });
  if (pending.status !== "approved") return reply({ error: "claim_request_not_actionable" }, 409);

  const credential = randomHex(32);
  const credentialHash = await sha256Hex(credential);
  const createdAt = new Date().toISOString();
  try {
    const results = await env.DB.batch([
      env.DB.prepare(
        `INSERT INTO devices (id, owner_id, display_name, credential_hash, created_at)
         SELECT c.device_id, c.owner_id, c.display_name, ?, ?
         FROM device_claim_requests r JOIN device_setup_claims c ON c.code_hash = r.code_hash
         WHERE r.request_id = ? AND r.poll_token_hash = ? AND r.status = 'approved'
           AND r.expires_at > ? AND c.redeemed_at IS NULL AND c.expires_at > ?`,
      ).bind(credentialHash, createdAt, body.requestId, tokenHash, now, now),
      env.DB.prepare(
        "UPDATE device_setup_claims SET redeemed_at = ? WHERE code_hash = ? AND redeemed_at IS NULL AND expires_at > ?",
      ).bind(createdAt, pending.codeHash, now),
      env.DB.prepare(
        "UPDATE device_claim_requests SET status = 'completed', completed_at = ? WHERE request_id = ? AND poll_token_hash = ? AND status = 'approved'",
      ).bind(createdAt, body.requestId, tokenHash),
    ]);
    if ((results[0]?.meta.changes ?? 0) !== 1 ||
        (results[1]?.meta.changes ?? 0) !== 1 ||
        (results[2]?.meta.changes ?? 0) !== 1) {
      return reply({ error: "claim_finalization_failed" }, 409);
    }
  } catch {
    const current = await env.DB.prepare(
      "SELECT status FROM device_claim_requests WHERE request_id = ? AND poll_token_hash = ? LIMIT 1",
    ).bind(body.requestId, tokenHash).first<{ status: string }>();
    if (current?.status === "completed") return reply({ error: "claim_already_completed" }, 410);
    return reply({ error: "claim_finalization_failed" }, 503);
  }

  return reply({
    status: "completed",
    device: { id: pending.deviceId, displayName: pending.displayName },
    credential,
    credentialNotice: "Store this credential securely; it is shown only once. If the response is lost, revoke and issue a new setup code.",
  }, 201);
}

export function legacyClaimRedemptionDisabled(): Response {
  return reply({ error: "legacy_claim_redemption_disabled", next: "/api/v1/device-claims/request" }, 410);
}
