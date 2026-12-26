import { validateDeviceConfiguration } from "./device-config.js";
interface MessageCommand {
  schemaVersion: 1;
  eventId: string;
  deviceId: string;
  messageId: string;
  createdAt: string;
  sender?: string;
  content: string;
  delivery: "pending" | "delivered" | "read";
}

interface AckEvent {
  schemaVersion: 1;
  eventId: string;
  deviceId: string;
  receivedAt: string;
  status: "accepted" | "rejected" | "applied" | "failed";
  errorCode?: string;
}

interface StoredMessage extends Record<string, SqlStorageValue> {
  eventId: string;
  deviceId: string;
  messageId: string;
  createdAt: string;
  sender: string | null;
  content: string;
  delivery: "pending" | "delivered" | "read";
  ackStatus: string | null;
}

interface Env { DB: D1Database }

const UUID_PATTERN = /^[0-9a-f]{8}-[0-9a-f]{4}-[1-8][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i;
const QUICK_ACTION_CATALOG_VERSION = 1;
const MAX_WEBSOCKET_FRAME_BYTES = 8_192;
const MAX_MESSAGE_REQUEST_BYTES = 16_384;
const MESSAGE_REACTIONS = new Set(["heart", "love", "hug", "kiss", "sparkles"]);
const QUICK_ACTIONS = {
  thinking_of_you: "I'm thinking of you ❤️",
  miss_you: "I miss you ❤️",
  thank_you: "Thank you for being there for me ❤️",
  good_night: "Good night. Sweet dreams ❤️",
  send_message: "Send me a message when you can ❤️",
} as const;

const QUICK_ACTION_LABELS = {
  thinking_of_you: "Thinking of you",
  miss_you: "I miss you",
  thank_you: "Thank you",
  good_night: "Good night",
  send_message: "Message me",
} as const;

type QuickActionId = keyof typeof QUICK_ACTIONS;

function isQuickActionId(value: unknown): value is QuickActionId {
  return typeof value === "string" &&
    Object.prototype.hasOwnProperty.call(QUICK_ACTIONS, value);
}

function isQuickActionPayload(
  value: unknown,
  deviceId: string,
): value is {
  schemaVersion: 1;
  eventId: string;
  deviceId: string;
  quickActionId: QuickActionId;
  catalogVersion: 1;
  createdAt: string;
} {
  if (!value || typeof value !== "object") return false;
  const candidate = value as Record<string, unknown>;
  return (
    candidate.schemaVersion === 1 &&
    typeof candidate.eventId === "string" &&
    UUID_PATTERN.test(candidate.eventId) &&
    candidate.deviceId === deviceId &&
    isQuickActionId(candidate.quickActionId) &&
    candidate.catalogVersion === QUICK_ACTION_CATALOG_VERSION &&
    typeof candidate.createdAt === "string" &&
    candidate.createdAt.length <= 40 &&
    Number.isFinite(Date.parse(candidate.createdAt))
  );
}


function json(data: unknown, status = 200): Response {
  return Response.json(data, {
    status,
    headers: { "Cache-Control": "no-store" },
  });
}

function isCanonicalIsoTimestamp(value: unknown): value is string {
  if (typeof value !== "string" || value.length !== 24) return false;
  const parsed = new Date(value);
  return Number.isFinite(parsed.getTime()) && parsed.toISOString() === value;
}

function isMessageInput(value: unknown): value is { content: string; sender?: string } {
  if (!value || typeof value !== "object") return false;
  const candidate = value as Record<string, unknown>;
  return (
    typeof candidate.content === "string" &&
    candidate.content.trim().length > 0 &&
    candidate.content.length <= 2000 &&
    (candidate.sender === undefined ||
      (typeof candidate.sender === "string" && candidate.sender.length <= 80))
  );
}

export class DeviceRoom {
  private readonly state: DurableObjectState;
  private readonly env: Env;

  constructor(state: DurableObjectState, env: Env) {
    this.state = state;
    this.env = env;
    this.state.storage.sql.exec(`
      CREATE TABLE IF NOT EXISTS messages (
        event_id TEXT PRIMARY KEY,
        message_id TEXT NOT NULL UNIQUE,
        idempotency_key TEXT NOT NULL,
        device_id TEXT NOT NULL,
        created_at TEXT NOT NULL,
        sender TEXT,
        content TEXT NOT NULL,
        delivery TEXT NOT NULL DEFAULT 'pending',
        ack_status TEXT,
        ack_received_at TEXT
      );
      CREATE INDEX IF NOT EXISTS idx_messages_created_at
      ON messages(created_at DESC);
      CREATE UNIQUE INDEX IF NOT EXISTS idx_messages_idempotency
      ON messages(device_id, idempotency_key);
      CREATE TABLE IF NOT EXISTS device_configuration (
        device_id TEXT PRIMARY KEY,
        version INTEGER NOT NULL CHECK (version >= 1),
        updated_at TEXT NOT NULL,
        config_json TEXT NOT NULL
      );
      CREATE TABLE IF NOT EXISTS message_reactions (
        device_id TEXT NOT NULL,
        message_id TEXT NOT NULL,
        reaction TEXT NOT NULL CHECK (reaction IN ('heart', 'love', 'hug', 'kiss', 'sparkles')),
        updated_at TEXT NOT NULL,
        PRIMARY KEY (device_id, message_id)
      );
      CREATE TABLE IF NOT EXISTS media_commands (
        event_id TEXT PRIMARY KEY,
        media_id TEXT NOT NULL UNIQUE,
        device_id TEXT NOT NULL,
        sha256 TEXT NOT NULL,
        size_bytes INTEGER NOT NULL,
        created_at TEXT NOT NULL,
        state TEXT NOT NULL DEFAULT 'queued'
      );
      CREATE TABLE IF NOT EXISTS lighting_status (
        device_id TEXT PRIMARY KEY,
        reported_at TEXT NOT NULL,
        red INTEGER NOT NULL CHECK (red BETWEEN 0 AND 255),
        green INTEGER NOT NULL CHECK (green BETWEEN 0 AND 255),
        blue INTEGER NOT NULL CHECK (blue BETWEEN 0 AND 255),
        effect TEXT NOT NULL CHECK (effect IN ('off', 'solid', 'breathing', 'pulse')),
        brightness_percent INTEGER NOT NULL CHECK (brightness_percent BETWEEN 0 AND 100)
      );
    `);
  }

  async fetch(request: Request): Promise<Response> {
    const url = new URL(request.url);
    const deviceId = request.headers.get("X-SH-Device-Id");
    const role = request.headers.get("X-SH-Client-Role") ?? "web";

    if (!deviceId) return json({ error: "missing_device_id" }, 400);

    if (request.method === "GET" && url.pathname === "/health") {
      if (role !== "worker") return json({ error: "forbidden" }, 403);
      const latest = this.state.storage.sql.exec<Record<string, SqlStorageValue> & { reportedAt: string; red: number; green: number; blue: number; effect: string; brightnessPercent: number }>(
        `SELECT reported_at AS reportedAt, red, green, blue, effect, brightness_percent AS brightnessPercent
         FROM lighting_status WHERE device_id = ? LIMIT 1`, deviceId,
      ).toArray()[0] ?? null;
      return json({
        deviceSocketCount: this.state.getWebSockets("device").length,
        ownerSocketCount: this.state.getWebSockets("web").length,
        lightingStatus: latest ? { reportedAt: latest.reportedAt, output: { red: latest.red, green: latest.green, blue: latest.blue }, effect: latest.effect, brightnessPercent: latest.brightnessPercent } : null,
      });
    }

    if (request.method === "POST" && url.pathname === "/disconnect") {
      if (role !== "worker" || request.headers.get("X-SH-Disconnect-Role") !== "device") {
        return json({ error: "forbidden" }, 403);
      }
      const sockets = this.state.getWebSockets("device");
      for (const socket of sockets) {
        try {
          socket.close(4001, "device_credential_changed");
        } catch {
          // A socket that is already closing does not block credential rotation.
        }
      }
      return json({ disconnected: sockets.length, role: "device" });
    }

    if (request.method === "POST" && url.pathname === "/config") {
      if (role !== "worker") return json({ error: "forbidden" }, 403);
      let payload: unknown;
      try { payload = await request.json(); } catch { return json({ error: "invalid_json" }, 400); }
      if (!payload || typeof payload !== "object" || Array.isArray(payload) ||
          (payload as Record<string, unknown>).schemaVersion !== 1 ||
          !Number.isInteger((payload as Record<string, unknown>).version) ||
          ((payload as Record<string, unknown>).version as number) < 1 ||
          !isCanonicalIsoTimestamp((payload as Record<string, unknown>).updatedAt) ||
          !("config" in payload) ||
          !(payload as Record<string, unknown>).config ||
          typeof (payload as Record<string, unknown>).config !== "object" ||
          Array.isArray((payload as Record<string, unknown>).config)) {
        return json({ error: "invalid_configuration_command" }, 400);
      }
      const command = payload as {
        schemaVersion: number;
        version: number;
        updatedAt: string;
        config: unknown;
      };
      const configJson = JSON.stringify(command.config);
      const existing = this.state.storage.sql
        .exec<{ version: number; updatedAt: string; configJson: string }>(
          `SELECT version, updated_at AS updatedAt, config_json AS configJson
           FROM device_configuration WHERE device_id = ? LIMIT 1`,
          deviceId,
        )
        .toArray()[0];
      if (existing && command.version < existing.version) {
        return json({ error: "stale_configuration" }, 409);
      }
      if (existing && command.version === existing.version &&
          (configJson !== existing.configJson || command.updatedAt !== existing.updatedAt)) {
        return json({ error: "configuration_version_conflict" }, 409);
      }
      if (!existing || command.version > existing.version) {
        this.state.storage.sql.exec(
          `INSERT INTO device_configuration (device_id, version, updated_at, config_json)
           VALUES (?, ?, ?, ?)
           ON CONFLICT(device_id) DO UPDATE SET
             version = excluded.version,
             updated_at = excluded.updated_at,
             config_json = excluded.config_json
           WHERE excluded.version > device_configuration.version`,
          deviceId,
          command.version,
          command.updatedAt,
          configJson,
        );
      }

      const sockets = this.state.getWebSockets("device");
      const frame = JSON.stringify({ type: "command.config", payload });
      let sent = 0;
      for (const socket of sockets) {
        try {
          socket.send(frame);
          sent += 1;
        } catch {
          socket.close(1011, "configuration_delivery_failed");
        }
      }
      return json({ connectedDevices: sent });
    }

    if (request.method === "POST" && url.pathname === "/media") {
      if (role !== "worker") return json({ error: "forbidden" }, 403);
      let payload: unknown;
      try { payload = await request.json(); } catch { return json({ error: "invalid_json" }, 400); }
      if (!payload || typeof payload !== "object" || Array.isArray(payload)) return json({ error: "invalid_media_command" }, 400);
      const command = payload as Record<string, unknown>;
      if (command.schemaVersion !== 1 || command.deviceId !== deviceId ||
          typeof command.eventId !== "string" || !UUID_PATTERN.test(command.eventId) ||
          command.mediaId !== command.eventId || typeof command.sha256 !== "string" ||
          !/^[a-f0-9]{64}$/i.test(command.sha256) || command.mimeType !== "image/jpeg" ||
          !Number.isInteger(command.sizeBytes) || (command.sizeBytes as number) < 4 ||
          (command.sizeBytes as number) > 10 * 1024 * 1024 ||
          !isCanonicalIsoTimestamp(command.createdAt) ||
          command.downloadPath !== `/api/devices/${deviceId}/media/${command.mediaId}/content`) {
        return json({ error: "invalid_media_command" }, 400);
      }
      const mediaRow = await this.env.DB.prepare(
        "SELECT sha256, size_bytes AS sizeBytes FROM device_media WHERE media_id = ? AND device_id = ? AND deleted_at IS NULL LIMIT 1",
      ).bind(command.mediaId, deviceId).first<{ sha256: string; sizeBytes: number }>();
      if (!mediaRow || mediaRow.sha256 !== command.sha256 || mediaRow.sizeBytes !== command.sizeBytes) {
        return json({ error: "media_record_mismatch" }, 409);
      }
      const existing = this.state.storage.sql.exec<Record<string, SqlStorageValue> & { sha256: string; sizeBytes: number }>(
        "SELECT sha256, size_bytes AS sizeBytes FROM media_commands WHERE event_id = ? LIMIT 1",
        command.eventId,
      ).toArray()[0];
      if (existing && (existing.sha256 !== command.sha256 || existing.sizeBytes !== command.sizeBytes)) {
        return json({ error: "media_event_conflict" }, 409);
      }
      this.state.storage.sql.exec(
        "INSERT OR IGNORE INTO media_commands (event_id, media_id, device_id, sha256, size_bytes, created_at, state) VALUES (?, ?, ?, ?, ?, ?, 'queued')",
        command.eventId, command.mediaId, deviceId, command.sha256, command.sizeBytes, command.createdAt,
      );
      this.sendToDevices({ type: "command.media", payload: command });
      return json({ queued: true, connectedDevices: this.state.getWebSockets("device").length });
    }

    if (url.pathname.endsWith("/ws")) {
      return this.handleWebSocket(request, deviceId, role);
    }

    if (request.method === "POST" && url.pathname.endsWith("/messages")) {
      return this.createMessage(request, deviceId);
    }

    if (request.method === "GET" && url.pathname.endsWith("/quick-actions")) {
      const quickActions = Object.keys(QUICK_ACTIONS).map((id) => ({
        id,
        label: QUICK_ACTION_LABELS[id as QuickActionId],
      }));
      return json({
        schemaVersion: 1,
        catalogVersion: QUICK_ACTION_CATALOG_VERSION,
        quickActions,
      });
    }

    const reactionPath = url.pathname.match(/^\/messages\/([0-9a-f-]{36})\/reaction$/i);
    if (reactionPath && request.method === "PUT") {
      return this.setMessageReaction(request, deviceId, role, reactionPath[1]);
    }

    if (request.method === "GET" && url.pathname.endsWith("/messages")) {
      const rows = this.state.storage.sql
        .exec<StoredMessage>(
          `SELECT m.event_id AS eventId, m.message_id AS messageId, m.device_id AS deviceId,
                  m.created_at AS createdAt, m.sender, m.content, m.delivery,
                  m.ack_status AS ackStatus, r.reaction AS reaction,
                  r.updated_at AS reactionUpdatedAt
           FROM messages m
           LEFT JOIN message_reactions r
             ON r.device_id = m.device_id AND r.message_id = m.message_id
           WHERE m.device_id = ? ORDER BY m.created_at DESC LIMIT 100`,
          deviceId,
        )
        .toArray();
      return json({ messages: rows });
    }

    return json({ error: "not_found" }, 404);
  }

  private async setMessageReaction(
    request: Request,
    deviceId: string,
    role: string,
    messageId: string,
  ): Promise<Response> {
    if (role !== "web") return json({ error: "forbidden" }, 403);
    let body: unknown;
    try { body = await request.json(); } catch { return json({ error: "invalid_json" }, 400); }
    if (!body || typeof body !== "object" || Array.isArray(body) ||
        Object.keys(body).length !== 1 ||
        !Object.prototype.hasOwnProperty.call(body, "reaction")) {
      return json({ error: "invalid_reaction_payload" }, 400);
    }

    const reaction = (body as Record<string, unknown>).reaction;
    if (reaction !== null &&
        (typeof reaction !== "string" || !MESSAGE_REACTIONS.has(reaction))) {
      return json({ error: "unsupported_reaction" }, 400);
    }

    const message = this.state.storage.sql
      .exec<{ eventId: string }>(
        `SELECT event_id AS eventId FROM messages
         WHERE device_id = ? AND message_id = ? LIMIT 1`,
        deviceId,
        messageId,
      )
      .toArray()[0];
    if (!message) return json({ error: "message_not_found" }, 404);

    const updatedAt = new Date().toISOString();
    if (reaction === null) {
      this.state.storage.sql.exec(
        "DELETE FROM message_reactions WHERE device_id = ? AND message_id = ?",
        deviceId,
        messageId,
      );
    } else {
      this.state.storage.sql.exec(
        `INSERT INTO message_reactions (device_id, message_id, reaction, updated_at)
         VALUES (?, ?, ?, ?)
         ON CONFLICT(device_id, message_id) DO UPDATE SET
           reaction = excluded.reaction, updated_at = excluded.updated_at`,
        deviceId,
        messageId,
        reaction,
        updatedAt,
      );
    }

    this.sendToWebClients({
      type: "message.reaction.updated",
      payload: {
        schemaVersion: 1,
        eventId: message.eventId,
        deviceId,
        messageId,
        reaction,
        updatedAt,
      },
    });
    return json({ deviceId, messageId, reaction, updatedAt });
  }

  private async createMessage(request: Request, deviceId: string): Promise<Response> {
    const contentLength = request.headers.get("Content-Length");
    if (contentLength && Number.isFinite(Number(contentLength)) &&
        Number(contentLength) > MAX_MESSAGE_REQUEST_BYTES) {
      return json({ error: "request_body_too_large" }, 413);
    }

    let rawBody: string;
    try {
      rawBody = await request.text();
    } catch {
      return json({ error: "invalid_json" }, 400);
    }
    if (new TextEncoder().encode(rawBody).byteLength > MAX_MESSAGE_REQUEST_BYTES) {
      return json({ error: "request_body_too_large" }, 413);
    }

    let body: unknown;
    try {
      body = JSON.parse(rawBody);
    } catch {
      return json({ error: "invalid_json" }, 400);
    }

    if (!isMessageInput(body)) {
      return json({ error: "invalid_message_payload" }, 400);
    }

    const idempotencyKey = request.headers.get("Idempotency-Key");
    if (!idempotencyKey || !UUID_PATTERN.test(idempotencyKey)) {
      return json({ error: "valid_idempotency_key_required" }, 400);
    }

    const existing = this.state.storage.sql
      .exec<StoredMessage>(
        `SELECT event_id AS eventId, message_id AS messageId, device_id AS deviceId,
                created_at AS createdAt, sender, content, delivery, ack_status AS ackStatus
         FROM messages WHERE idempotency_key = ? AND device_id = ? LIMIT 1`,
        idempotencyKey,
        deviceId,
      )
      .toArray()[0];

    const normalizedSender = body.sender ?? "Web App";
    const normalizedContent = body.content.trim();

    if (existing) {
      if (
        (existing.sender ?? "Web App") !== normalizedSender ||
        existing.content !== normalizedContent
      ) {
        return json({
          error: "idempotency_key_reused_with_different_payload",
        }, 409);
      }

      return json({
        command: {
          schemaVersion: 1,
          eventId: existing.eventId,
          deviceId: existing.deviceId,
          messageId: existing.messageId,
          createdAt: existing.createdAt,
          sender: existing.sender ?? undefined,
          content: existing.content,
          delivery: existing.delivery,
        },
        queued: existing.ackStatus === null,
        duplicateRequest: true,
      }, 200);
    }

    const now = new Date().toISOString();
    const command: MessageCommand = {
      schemaVersion: 1,
      eventId: crypto.randomUUID(),
      deviceId,
      messageId: crypto.randomUUID(),
      createdAt: now,
      sender: body.sender ?? "Web App",
      content: body.content.trim(),
      delivery: "pending",
    };

    this.state.storage.sql.exec(
      `INSERT INTO messages
       (event_id, message_id, idempotency_key, device_id, created_at, sender, content, delivery)
       VALUES (?, ?, ?, ?, ?, ?, ?, 'pending')`,
      command.eventId,
      command.messageId,
      idempotencyKey,
      command.deviceId,
      command.createdAt,
      command.sender ?? null,
      command.content,
    );

    this.sendToDevices({ type: "command.message", payload: command });

    return json({ command, queued: true }, 201);
  }

  private async handleWebSocket(
    request: Request,
    deviceId: string,
    role: string,
  ): Promise<Response> {
    if (request.headers.get("Upgrade")?.toLowerCase() !== "websocket") {
      return json({ error: "websocket_upgrade_required" }, 426);
    }
    if (role !== "device" && role !== "web") {
      return json({ error: "invalid_role" }, 400);
    }

    // D1 is the source of truth. A Durable Object cache may be stale when a
    // previous D1 commit succeeded but its best-effort DO sync did not.
    let configuration: {
      version: number;
      schemaVersion: number;
      configJson: string;
      updatedAt: string;
    } | null = null;

    if (role === "device") {
      try {
        configuration = await this.env.DB.prepare(
          `SELECT version,
                  schema_version AS schemaVersion,
                  config_json AS configJson,
                  updated_at AS updatedAt
           FROM device_configurations
           WHERE device_id = ?
           LIMIT 1`,
        ).bind(deviceId).first<{
          version: number;
          schemaVersion: number;
          configJson: string;
          updatedAt: string;
        }>();
      } catch {
        // Fail closed: never reconnect a device using an unverified cache.
        return json({ error: "configuration_sync_unavailable" }, 503);
      }

      if (!configuration) {
        this.state.storage.sql.exec(
          "DELETE FROM device_configuration WHERE device_id = ?",
          deviceId,
        );
      } else {
        let parsedConfig: unknown;
        try {
          parsedConfig = JSON.parse(configuration.configJson);
        } catch {
          return json({ error: "stored_configuration_invalid" }, 500);
        }

        if (
          configuration.schemaVersion !== 1 ||
          !Number.isInteger(configuration.version) ||
          configuration.version < 1 ||
          !isCanonicalIsoTimestamp(configuration.updatedAt) ||
          !validateDeviceConfiguration(parsedConfig)
        ) {
          return json({ error: "stored_configuration_invalid" }, 500);
        }

        // Refresh the local cache without allowing an older concurrent read
        // to roll it back after a newer version has already been observed.
        this.state.storage.sql.exec(
          `INSERT INTO device_configuration
             (device_id, version, updated_at, config_json)
           VALUES (?, ?, ?, ?)
           ON CONFLICT(device_id) DO UPDATE SET
             version = excluded.version,
             updated_at = excluded.updated_at,
             config_json = excluded.config_json
           WHERE excluded.version >= device_configuration.version`,
          deviceId,
          configuration.version,
          configuration.updatedAt,
          configuration.configJson,
        );
      }
    }

    const pair = new WebSocketPair();
    const client = pair[0];
    const server = pair[1];

    this.state.acceptWebSocket(server, [role]);
    server.serializeAttachment({ deviceId, role });

    if (role === "device") {
      const pending = this.state.storage.sql
        .exec<StoredMessage>(
          `SELECT event_id AS eventId, message_id AS messageId, device_id AS deviceId,
                  created_at AS createdAt, sender, content, delivery
           FROM messages WHERE device_id = ? AND ack_status IS NULL
           ORDER BY created_at ASC LIMIT 100`,
          deviceId,
        )
        .toArray();

      for (const command of pending) {
        server.send(JSON.stringify({
          type: "command.message",
          payload: {
            schemaVersion: 1,
            eventId: command.eventId,
            deviceId: command.deviceId,
            messageId: command.messageId,
            createdAt: command.createdAt,
            sender: command.sender ?? undefined,
            content: command.content,
            delivery: "pending",
          },
        }));
      }

      const pendingMedia = this.state.storage.sql.exec<Record<string, SqlStorageValue> & {
        eventId: string; mediaId: string; deviceId: string;
        sha256: string; sizeBytes: number; createdAt: string;
      }>(
        "SELECT event_id AS eventId, media_id AS mediaId, device_id AS deviceId, sha256, size_bytes AS sizeBytes, created_at AS createdAt FROM media_commands WHERE device_id = ? AND state NOT IN ('displayed','failed') ORDER BY created_at ASC LIMIT 50",
        deviceId,
      ).toArray();
      for (const command of pendingMedia) {
        server.send(JSON.stringify({
          type: "command.media",
          payload: {
            schemaVersion: 1, eventId: command.eventId, deviceId: command.deviceId,
            mediaId: command.mediaId, mimeType: "image/jpeg", sizeBytes: command.sizeBytes,
            sha256: command.sha256, createdAt: command.createdAt,
            downloadPath: `/api/devices/${deviceId}/media/${command.mediaId}/content`,
          },
        }));
      }

      // Replay the validated D1 row itself, not the potentially stale cache.
      if (configuration) {
        server.send(JSON.stringify({
          type: "command.config",
          payload: {
            schemaVersion: configuration.schemaVersion,
            version: configuration.version,
            updatedAt: configuration.updatedAt,
            config: JSON.parse(configuration.configJson),
          },
        }));
      }
    }

    return new Response(null, { status: 101, webSocket: client });
  }

  async webSocketMessage(ws: WebSocket, message: string | ArrayBuffer): Promise<void> {
    const attachment = ws.deserializeAttachment() as { deviceId?: string; role?: string } | null;
    if (attachment?.role !== "device") return;
    if (typeof message !== "string") {
      ws.close(1003, "text_frames_only");
      return;
    }
    if (new TextEncoder().encode(message).byteLength > MAX_WEBSOCKET_FRAME_BYTES) {
      ws.close(1009, "frame_too_large");
      return;
    }

    let frame: unknown;
    try {
      frame = JSON.parse(message);
    } catch {
      ws.send(JSON.stringify({ type: "error", code: "invalid_json" }));
      return;
    }

    if (!frame || typeof frame !== "object") return;
    const record = frame as Record<string, unknown>;
    if (record.type === "lighting.status") {
      await this.handleLightingStatus(ws, attachment.deviceId ?? "", record.payload);
      return;
    }
    if (record.type === "media.ack") {
      await this.handleMediaAck(ws, attachment.deviceId ?? "", record.payload);
      return;
    }
    if (record.type === "config.ack") {
      await this.handleConfigurationAck(ws, attachment.deviceId ?? "", record.payload);
      return;
    }
    if (record.type === "device.quick_action") {
      if (!attachment.deviceId || !isQuickActionPayload(record.payload, attachment.deviceId)) {
        ws.send(JSON.stringify({ type: "error", code: "invalid_quick_action" }));
        return;
      }
      this.handleDeviceQuickAction(ws, attachment.deviceId, record.payload);
      return;
    }

    if (record.type !== "ack" || !record.payload || typeof record.payload !== "object") {
      ws.send(JSON.stringify({ type: "error", code: "unsupported_frame" }));
      return;
    }

    const ack = record.payload as Record<string, unknown>;
    const deviceId = attachment.deviceId;
    if (
      !deviceId ||
      ack.schemaVersion !== 1 ||
      ack.deviceId !== deviceId ||
      typeof ack.eventId !== "string" ||
      !UUID_PATTERN.test(ack.eventId) ||
      typeof ack.receivedAt !== "string" ||
      !Number.isFinite(Date.parse(ack.receivedAt)) ||
      !["accepted", "rejected", "applied", "failed"].includes(String(ack.status))
    ) {
      ws.send(JSON.stringify({ type: "error", code: "invalid_ack" }));
      return;
    }

    const ackEvent = ack as unknown as AckEvent;
    const existing = this.state.storage.sql
      .exec<Record<string, SqlStorageValue> & { ackStatus: string | null }>(
        `SELECT ack_status AS ackStatus
         FROM messages WHERE event_id = ? AND device_id = ? LIMIT 1`,
        ackEvent.eventId,
        deviceId,
      )
      .toArray()[0];

    if (!existing) {
      ws.send(JSON.stringify({ type: "error", code: "unknown_command" }));
      return;
    }

    if (existing.ackStatus !== null) {
      const isAllowedProgression =
        existing.ackStatus === "accepted" &&
        (ackEvent.status === "applied" || ackEvent.status === "failed");
      if (existing.ackStatus === ackEvent.status) return;
      if (!isAllowedProgression) {
        ws.send(JSON.stringify({ type: "error", code: "ack_state_conflict" }));
        return;
      }
    }

    this.state.storage.sql.exec(
      `UPDATE messages
       SET ack_status = ?, ack_received_at = ?,
           delivery = CASE WHEN ? IN ('accepted', 'applied') THEN 'delivered' ELSE delivery END
       WHERE event_id = ? AND device_id = ?`,
      ackEvent.status,
      ackEvent.receivedAt,
      ackEvent.status,
      ackEvent.eventId,
      deviceId,
    );

    const update = {
      type: "message.acknowledged",
      payload: {
        schemaVersion: 1,
        eventId: ackEvent.eventId,
        deviceId,
        receivedAt: ackEvent.receivedAt,
        status: ackEvent.status,
        ...(typeof ack.errorCode === "string" ? { errorCode: ack.errorCode } : {}),
      },
    };
    this.sendToWebClients(update);
  }

  private async handleLightingStatus(ws: WebSocket, deviceId: string, value: unknown): Promise<void> {
    if (!deviceId || !value || typeof value !== "object" || Array.isArray(value)) {
      ws.send(JSON.stringify({ type: "error", code: "invalid_lighting_status" }));
      return;
    }
    const status = value as Record<string, unknown>;
    const output = status.output;
    if (!output || typeof output !== "object" || Array.isArray(output)) {
      ws.send(JSON.stringify({ type: "error", code: "invalid_lighting_status" }));
      return;
    }
    const rgb = output as Record<string, unknown>;
    const effects = ["off", "solid", "breathing", "pulse"];
    const channels = [rgb.red, rgb.green, rgb.blue];
    if (status.schemaVersion !== 1 || status.deviceId !== deviceId ||
        !isCanonicalIsoTimestamp(status.reportedAt) ||
        !channels.every((v) => Number.isInteger(v) && Number(v) >= 0 && Number(v) <= 255) ||
        typeof status.effect !== "string" || !effects.includes(status.effect) ||
        !Number.isInteger(status.brightnessPercent) ||
        Number(status.brightnessPercent) < 0 || Number(status.brightnessPercent) > 100) {
      ws.send(JSON.stringify({ type: "error", code: "invalid_lighting_status" }));
      return;
    }
    const reportedAt = status.reportedAt as string;
    const effect = status.effect as string;
    const brightnessPercent = Number(status.brightnessPercent);
    this.state.storage.sql.exec(
      `INSERT INTO lighting_status
       (device_id, reported_at, red, green, blue, effect, brightness_percent)
       VALUES (?, ?, ?, ?, ?, ?, ?)
       ON CONFLICT(device_id) DO UPDATE SET
         reported_at = excluded.reported_at, red = excluded.red,
         green = excluded.green, blue = excluded.blue,
         effect = excluded.effect, brightness_percent = excluded.brightness_percent
       WHERE excluded.reported_at >= lighting_status.reported_at`,
      deviceId, reportedAt, Number(rgb.red), Number(rgb.green), Number(rgb.blue), effect, brightnessPercent,
    );
    this.sendToWebClients({
      type: "lighting.status.updated",
      payload: { schemaVersion: 1, deviceId, reportedAt,
        output: { red: Number(rgb.red), green: Number(rgb.green), blue: Number(rgb.blue) },
        effect, brightnessPercent },
    });
    ws.send(JSON.stringify({ type: "lighting.status.accepted", payload: { schemaVersion: 1, deviceId, reportedAt } }));
  }

  private async handleMediaAck(ws: WebSocket, deviceId: string, value: unknown): Promise<void> {
    if (!deviceId || !value || typeof value !== "object" || Array.isArray(value)) {
      ws.send(JSON.stringify({ type: "error", code: "invalid_media_ack" })); return;
    }
    const ack = value as Record<string, unknown>;
    const states = ["downloading", "stored", "displayed", "failed"];
    if (ack.schemaVersion !== 1 || ack.deviceId !== deviceId ||
        typeof ack.eventId !== "string" || !UUID_PATTERN.test(ack.eventId) ||
        ack.mediaId !== ack.eventId || typeof ack.sha256 !== "string" ||
        !/^[a-f0-9]{64}$/i.test(ack.sha256) || !states.includes(String(ack.status)) ||
        !isCanonicalIsoTimestamp(ack.receivedAt)) {
      ws.send(JSON.stringify({ type: "error", code: "invalid_media_ack" })); return;
    }
    const row = await this.env.DB.prepare(
      "SELECT state, sha256 FROM device_media WHERE media_id = ? AND device_id = ? AND deleted_at IS NULL LIMIT 1",
    ).bind(ack.mediaId, deviceId).first<{ state: string; sha256: string }>();
    if (!row || row.sha256 !== ack.sha256) {
      ws.send(JSON.stringify({ type: "error", code: "unknown_media_command" })); return;
    }
    const next = String(ack.status);
    const allowed: Record<string, string[]> = {
      uploaded: ["downloading", "stored", "displayed", "failed"],
      queued: ["downloading", "stored", "displayed", "failed"],
      downloading: ["stored", "displayed", "failed"],
      stored: ["displayed", "failed"], displayed: [], failed: [],
    };
    if (row.state === next) {
      ws.send(JSON.stringify({ type: "media.ack.received", payload: { schemaVersion: 1, deviceId, mediaId: ack.mediaId, status: next, duplicate: true } }));
      return;
    }
    if (!allowed[row.state]?.includes(next)) {
      ws.send(JSON.stringify({ type: "error", code: "media_state_conflict" })); return;
    }
    await this.env.DB.prepare(
      "UPDATE device_media SET state = ?, last_error_code = ?, stored_at = CASE WHEN ? IN ('stored','displayed') THEN COALESCE(stored_at, ?) ELSE stored_at END, displayed_at = CASE WHEN ? = 'displayed' THEN COALESCE(displayed_at, ?) ELSE displayed_at END WHERE media_id = ? AND device_id = ? AND sha256 = ?",
    ).bind(next, typeof ack.errorCode === "string" ? ack.errorCode.slice(0,64) : null,
      next, ack.receivedAt, next, ack.receivedAt, ack.mediaId, deviceId, ack.sha256).run();
    this.state.storage.sql.exec("UPDATE media_commands SET state = ? WHERE event_id = ? AND device_id = ?", next, ack.eventId, deviceId);
    this.sendToWebClients({ type: "media.status.updated", payload: {
      schemaVersion: 1, eventId: ack.eventId, mediaId: ack.mediaId, deviceId,
      status: next, receivedAt: ack.receivedAt,
      ...(typeof ack.errorCode === "string" ? { errorCode: ack.errorCode.slice(0,64) } : {}),
    }});
    ws.send(JSON.stringify({ type: "media.ack.received", payload: { schemaVersion: 1, deviceId, mediaId: ack.mediaId, status: next, duplicate: false } }));
  }

  private async handleConfigurationAck(
    ws: WebSocket,
    deviceId: string,
    value: unknown,
  ): Promise<void> {
    if (!deviceId || !value || typeof value !== "object") {
      ws.send(JSON.stringify({ type: "error", code: "invalid_configuration_ack" }));
      return;
    }
    const ack = value as Record<string, unknown>;
    if (ack.schemaVersion !== 1 || ack.deviceId !== deviceId ||
        !Number.isInteger(ack.version) || (ack.version as number) < 1 ||
        !["applied", "rejected"].includes(String(ack.status)) ||
        typeof ack.receivedAt !== "string" ||
        !Number.isFinite(Date.parse(ack.receivedAt)) ||
        (ack.errorCode !== undefined &&
          (typeof ack.errorCode !== "string" || ack.errorCode.length > 64))) {
      ws.send(JSON.stringify({ type: "error", code: "invalid_configuration_ack" }));
      return;
    }

    const row = await this.env.DB.prepare(
      `SELECT version, last_ack_version AS lastAckVersion,
              last_ack_status AS lastAckStatus
       FROM device_configurations WHERE device_id = ? LIMIT 1`,
    ).bind(deviceId).first<{
      version: number;
      lastAckVersion: number;
      lastAckStatus: string;
    }>();
    if (!row || (ack.version as number) > row.version) {
      ws.send(JSON.stringify({ type: "error", code: "unknown_configuration_version" }));
      return;
    }
    if ((ack.version as number) < row.lastAckVersion) {
      ws.send(JSON.stringify({ type: "error", code: "stale_configuration_ack" }));
      return;
    }
    if ((ack.version as number) === row.lastAckVersion) {
      if (ack.status !== row.lastAckStatus) {
        ws.send(JSON.stringify({ type: "error", code: "configuration_ack_conflict" }));
        return;
      }
      ws.send(JSON.stringify({
        type: "config.ack.received",
        payload: { schemaVersion: 1, deviceId, version: ack.version, status: ack.status, duplicate: true },
      }));
      return;
    }

    await this.env.DB.prepare(
      `UPDATE device_configurations
       SET last_ack_version = ?, last_ack_status = ?, last_ack_at = ?, last_ack_error = ?
       WHERE device_id = ? AND version >= ?`,
    ).bind(
      ack.version as number,
      ack.status as string,
      ack.receivedAt as string,
      typeof ack.errorCode === "string" ? ack.errorCode : null,
      deviceId,
      ack.version as number,
    ).run();

    const update = {
      type: "device.configuration.acknowledged",
      payload: {
        schemaVersion: 1,
        deviceId,
        version: ack.version,
        status: ack.status,
        receivedAt: ack.receivedAt,
        ...(typeof ack.errorCode === "string" ? { errorCode: ack.errorCode } : {}),
      },
    };
    this.sendToWebClients(update);
    ws.send(JSON.stringify({
      type: "config.ack.received",
      payload: { schemaVersion: 1, deviceId, version: ack.version, status: ack.status, duplicate: false },
    }));
  }

  private handleDeviceQuickAction(
    ws: WebSocket,
    deviceId: string,
    payload: {
      schemaVersion: 1;
      eventId: string;
      deviceId: string;
      quickActionId: QuickActionId;
      catalogVersion: 1;
      createdAt: string;
    },
  ): void {
    const content = QUICK_ACTIONS[payload.quickActionId];
    const idempotencyKey = `device-event:${payload.eventId}`;
    const eventIdCollision = this.state.storage.sql
      .exec<Record<string, SqlStorageValue> & { idempotencyKey: string }>(
        `SELECT idempotency_key AS idempotencyKey
         FROM messages WHERE event_id = ? LIMIT 1`,
        payload.eventId,
      )
      .toArray()[0];

    if (eventIdCollision && eventIdCollision.idempotencyKey !== idempotencyKey) {
      ws.send(JSON.stringify({ type: "error", code: "event_id_conflict" }));
      return;
    }

    const existing = this.state.storage.sql
      .exec<StoredMessage>(
        `SELECT event_id AS eventId, message_id AS messageId, device_id AS deviceId,
                created_at AS createdAt, sender, content, delivery, ack_status AS ackStatus
         FROM messages WHERE device_id = ? AND idempotency_key = ? LIMIT 1`,
        deviceId,
        idempotencyKey,
      )
      .toArray()[0];

    if (existing) {
      if (existing.content !== content || existing.sender !== "SMART HEART Device") {
        ws.send(JSON.stringify({ type: "error", code: "event_id_reused_with_different_payload" }));
        return;
      }

      ws.send(JSON.stringify({
        type: "device.quick_action.accepted",
        payload: {
          schemaVersion: 1,
          eventId: payload.eventId,
          messageId: existing.messageId,
          acceptedAt: new Date().toISOString(),
          duplicate: true,
        },
      }));
      return;
    }

    const now = new Date().toISOString();
    const messageId = crypto.randomUUID();
    this.state.storage.sql.exec(
      `INSERT INTO messages
       (event_id, message_id, idempotency_key, device_id, created_at, sender, content,
        delivery, ack_status, ack_received_at)
       VALUES (?, ?, ?, ?, ?, ?, ?, 'delivered', 'accepted', ?)`,
      payload.eventId,
      messageId,
      idempotencyKey,
      deviceId,
      payload.createdAt,
      "SMART HEART Device",
      content,
      now,
    );

    this.sendToWebClients({
      type: "device.message.created",
      payload: {
        schemaVersion: 1,
        eventId: payload.eventId,
        deviceId,
        messageId,
        createdAt: payload.createdAt,
        receivedAt: now,
        sender: "SMART HEART Device",
        content,
        delivery: "delivered",
        source: "device",
        quickActionId: payload.quickActionId,
        catalogVersion: payload.catalogVersion,
      },
    });

    ws.send(JSON.stringify({
      type: "device.quick_action.accepted",
      payload: {
        schemaVersion: 1,
        eventId: payload.eventId,
        messageId,
        acceptedAt: now,
        duplicate: false,
      },
    }));
  }

  webSocketClose(ws: WebSocket): void {
    ws.close();
  }

  webSocketError(_ws: WebSocket): void {
    // The client is expected to reconnect and restore state from the HTTPS API.
  }

  private sendToDevices(frame: unknown): void {
    for (const socket of this.state.getWebSockets("device")) {
      try {
        socket.send(JSON.stringify(frame));
      } catch {
        socket.close(1011, "delivery_failed");
      }
    }
  }

  private sendToWebClients(frame: unknown): void {
    for (const socket of this.state.getWebSockets("web")) {
      try {
        socket.send(JSON.stringify(frame));
      } catch {
        socket.close(1011, "delivery_failed");
      }
    }
  }
}
