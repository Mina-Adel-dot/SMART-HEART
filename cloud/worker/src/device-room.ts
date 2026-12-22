import {
  validateDeviceConfiguration,
  type DeviceConfiguration,
} from "./device-config";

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
const MAX_MESSAGE_CONTENT_CODE_POINTS = 2_000;
const MAX_MESSAGE_SENDER_CODE_POINTS = 80;
const CONFIG_COMMAND_KEYS = ["schemaVersion", "version", "updatedAt", "config"];
const TEXT_ENCODER = new TextEncoder();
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

type PreparedDeviceFrame =
  | { ok: true; serialized: string; byteLength: number }
  | { ok: false; reason: "oversized"; byteLength: number }
  | { ok: false; reason: "serialization_failed" };

function prepareDeviceFrame(frame: unknown): PreparedDeviceFrame {
  let serialized: string;
  try {
    serialized = JSON.stringify(frame);
  } catch {
    return { ok: false, reason: "serialization_failed" };
  }
  if (typeof serialized !== "string") {
    return { ok: false, reason: "serialization_failed" };
  }
  const byteLength = TEXT_ENCODER.encode(serialized).byteLength;
  if (byteLength > MAX_WEBSOCKET_FRAME_BYTES) {
    return { ok: false, reason: "oversized", byteLength };
  }
  return { ok: true, serialized, byteLength };
}

function hasExactKeys(value: Record<string, unknown>, expected: string[]): boolean {
  return Object.keys(value).length === expected.length &&
    expected.every((key) => Object.prototype.hasOwnProperty.call(value, key));
}

function hasLoneSurrogate(value: string): boolean {
  for (let index = 0; index < value.length; index += 1) {
    const code = value.charCodeAt(index);
    if (code >= 0xd800 && code <= 0xdbff) {
      const next = value.charCodeAt(index + 1);
      if (next < 0xdc00 || next > 0xdfff) return true;
      index += 1;
    } else if (code >= 0xdc00 && code <= 0xdfff) {
      return true;
    }
  }
  return false;
}

function countCodePoints(value: string): number {
  let count = 0;
  for (const _char of value) {
    count += 1;
  }
  return count;
}

function toMessageCommand(row: StoredMessage, deliveryOverride?: "pending"): MessageCommand {
  return {
    schemaVersion: 1,
    eventId: row.eventId,
    deviceId: row.deviceId,
    messageId: row.messageId,
    createdAt: row.createdAt,
    sender: row.sender ?? undefined,
    content: row.content,
    delivery: deliveryOverride ?? row.delivery,
  };
}

function isMessageInput(value: unknown): value is { content: string; sender?: string } {
  if (!value || typeof value !== "object" || Array.isArray(value)) return false;
  const candidate = value as Record<string, unknown>;
  if (typeof candidate.content !== "string" || hasLoneSurrogate(candidate.content)) {
    return false;
  }
  if (candidate.content.trim().length === 0 ||
      countCodePoints(candidate.content) > MAX_MESSAGE_CONTENT_CODE_POINTS) {
    return false;
  }
  if (candidate.sender !== undefined) {
    if (typeof candidate.sender !== "string" ||
        hasLoneSurrogate(candidate.sender) ||
        countCodePoints(candidate.sender) > MAX_MESSAGE_SENDER_CODE_POINTS) {
      return false;
    }
  }
  return true;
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
    `);
  }

  async fetch(request: Request): Promise<Response> {
    const url = new URL(request.url);
    const deviceId = request.headers.get("X-SH-Device-Id");
    const role = request.headers.get("X-SH-Client-Role") ?? "web";

    if (!deviceId) return json({ error: "missing_device_id" }, 400);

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
      if (!payload || typeof payload !== "object" || Array.isArray(payload)) {
        return json({ error: "invalid_configuration_command" }, 400);
      }
      const record = payload as Record<string, unknown>;
      if (!hasExactKeys(record, CONFIG_COMMAND_KEYS) ||
          record.schemaVersion !== 1 ||
          !Number.isInteger(record.version) ||
          (record.version as number) < 1 ||
          !isCanonicalIsoTimestamp(record.updatedAt) ||
          !validateDeviceConfiguration(record.config)) {
        return json({ error: "invalid_configuration_command" }, 400);
      }
      const command = {
        schemaVersion: 1 as const,
        version: record.version as number,
        updatedAt: record.updatedAt as string,
        config: record.config as DeviceConfiguration,
      };
      const prepared = prepareDeviceFrame({ type: "command.config", payload: command });
      if (!prepared.ok) {
        return json(
          prepared.reason === "oversized"
            ? {
                error: "configuration_frame_too_large",
                maxBytes: MAX_WEBSOCKET_FRAME_BYTES,
                actualBytes: prepared.byteLength,
              }
            : { error: "invalid_configuration_command" },
          prepared.reason === "oversized" ? 413 : 400,
        );
      }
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

      const sent = this.sendToDevices(prepared, "configuration_delivery_failed");
      return json({ connectedDevices: sent });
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
      const messages = rows.map((row) => {
        if (row.ackStatus !== null) return row;
        const check = prepareDeviceFrame({
          type: "command.message",
          payload: toMessageCommand(row, "pending"),
        });
        if (check.ok) return row;
        return {
          ...row,
          deliveryBlocked: true,
          deliveryError: check.reason === "oversized" ? "frame_too_large" : "serialization_failed",
          ...(check.reason === "oversized" ? { frameBytes: check.byteLength } : {}),
        };
      });
      return json({ messages });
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

      const existingCommand = toMessageCommand(existing);
      const replayCheck = existing.ackStatus === null
        ? prepareDeviceFrame({
            type: "command.message",
            payload: toMessageCommand(existing, "pending"),
          })
        : null;
      if (replayCheck && !replayCheck.ok) {
        return json({
          command: existingCommand,
          queued: false,
          deliveryBlocked: true,
          deliveryError: replayCheck.reason === "oversized" ? "frame_too_large" : "serialization_failed",
          ...(replayCheck.reason === "oversized" ? { frameBytes: replayCheck.byteLength } : {}),
          duplicateRequest: true,
        }, 200);
      }

      return json({
        command: existingCommand,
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
      sender: normalizedSender,
      content: normalizedContent,
      delivery: "pending",
    };

    const prepared = prepareDeviceFrame({ type: "command.message", payload: command });
    if (!prepared.ok) {
      return json(
        prepared.reason === "oversized"
          ? {
              error: "message_frame_too_large",
              maxBytes: MAX_WEBSOCKET_FRAME_BYTES,
              actualBytes: prepared.byteLength,
            }
          : { error: "invalid_message_payload" },
        prepared.reason === "oversized" ? 413 : 400,
      );
    }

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

    this.sendToDevices(prepared);

    return json({ command, queued: true }, 201);
  }

  private handleWebSocket(request: Request, deviceId: string, role: string): Response {
    if (request.headers.get("Upgrade")?.toLowerCase() !== "websocket") {
      return json({ error: "websocket_upgrade_required" }, 426);
    }
    if (role !== "device" && role !== "web") {
      return json({ error: "invalid_role" }, 400);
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
        const prepared = prepareDeviceFrame({
          type: "command.message",
          payload: toMessageCommand(command, "pending"),
        });
        if (!prepared.ok) {
          console.warn("Skipped undeliverable pending message frame", {
            deviceId,
            eventId: command.eventId,
            reason: prepared.reason,
            ...(prepared.reason === "oversized"
              ? { byteLength: prepared.byteLength, maxBytes: MAX_WEBSOCKET_FRAME_BYTES }
              : {}),
          });
          const errorFrame: Record<string, unknown> = {
            type: "error",
            code: prepared.reason === "oversized"
              ? "outbound_message_frame_too_large"
              : "outbound_message_serialization_failed",
          };
          if (typeof command.eventId === "string" && command.eventId.length <= 64) {
            errorFrame.eventId = command.eventId;
          }
          this.sendControlFrameToDevice(server, errorFrame);
          continue;
        }
        try {
          server.send(prepared.serialized);
        } catch {
          try {
            server.close(1011, "delivery_failed");
          } catch {
            // Ignore close errors on an already-closing socket.
          }
          return new Response(null, { status: 101, webSocket: client });
        }
      }

      // Configuration is a durable desired state in this room, not a
      // one-shot socket event. The Worker writes it here before attempting
      // live delivery, so reconnects always receive the latest committed version.
      const configuration = this.state.storage.sql
        .exec<{ version: number; configJson: string; updatedAt: string }>(
          `SELECT version, config_json AS configJson, updated_at AS updatedAt
           FROM device_configuration WHERE device_id = ? LIMIT 1`,
          deviceId,
        )
        .toArray()[0];
      if (configuration) {
        const configJsonBytes = TEXT_ENCODER.encode(configuration.configJson).byteLength;
        if (configJsonBytes > MAX_WEBSOCKET_FRAME_BYTES) {
          console.warn("Skipped oversized stored device configuration", {
            deviceId,
            version: configuration.version,
            reason: "oversized",
            byteLength: configJsonBytes,
            maxBytes: MAX_WEBSOCKET_FRAME_BYTES,
          });
          this.sendControlFrameToDevice(server, {
            type: "error",
            code: "stored_configuration_frame_too_large",
          });
        } else {
          let parsedConfig: unknown;
          let parseFailed = false;
          try {
            parsedConfig = JSON.parse(configuration.configJson);
          } catch {
            parseFailed = true;
          }
          if (parseFailed || !validateDeviceConfiguration(parsedConfig)) {
            console.warn("Skipped invalid stored device configuration", {
              deviceId,
              version: configuration.version,
              reason: parseFailed ? "invalid_json" : "invalid_schema",
            });
            this.sendControlFrameToDevice(server, {
              type: "error",
              code: "stored_configuration_invalid",
            });
          } else {
            const prepared = prepareDeviceFrame({
              type: "command.config",
              payload: {
                schemaVersion: 1,
                version: configuration.version,
                updatedAt: configuration.updatedAt,
                config: parsedConfig,
              },
            });
            if (!prepared.ok) {
              console.warn("Skipped oversized stored device configuration", {
                deviceId,
                version: configuration.version,
                reason: prepared.reason,
                ...(prepared.reason === "oversized"
                  ? { byteLength: prepared.byteLength, maxBytes: MAX_WEBSOCKET_FRAME_BYTES }
                  : {}),
              });
              this.sendControlFrameToDevice(server, {
                type: "error",
                code: "stored_configuration_frame_too_large",
              });
            } else {
              try {
                server.send(prepared.serialized);
              } catch {
                try {
                  server.close(1011, "configuration_delivery_failed");
                } catch {
                  // Ignore close errors on an already-closing socket.
                }
              }
            }
          }
        }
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
      this.sendControlFrameToDevice(ws, { type: "error", code: "invalid_json" });
      return;
    }

    if (!frame || typeof frame !== "object") return;
    const record = frame as Record<string, unknown>;
    if (record.type === "config.ack") {
      await this.handleConfigurationAck(ws, attachment.deviceId ?? "", record.payload);
      return;
    }
    if (record.type === "device.quick_action") {
      if (!attachment.deviceId || !isQuickActionPayload(record.payload, attachment.deviceId)) {
        this.sendControlFrameToDevice(ws, { type: "error", code: "invalid_quick_action" });
        return;
      }
      this.handleDeviceQuickAction(ws, attachment.deviceId, record.payload);
      return;
    }

    if (record.type !== "ack" || !record.payload || typeof record.payload !== "object") {
      this.sendControlFrameToDevice(ws, { type: "error", code: "unsupported_frame" });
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
      this.sendControlFrameToDevice(ws, { type: "error", code: "invalid_ack" });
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
      this.sendControlFrameToDevice(ws, { type: "error", code: "unknown_command" });
      return;
    }

    if (existing.ackStatus !== null) {
      const isAllowedProgression =
        existing.ackStatus === "accepted" &&
        (ackEvent.status === "applied" || ackEvent.status === "failed");
      if (existing.ackStatus === ackEvent.status) return;
      if (!isAllowedProgression) {
        this.sendControlFrameToDevice(ws, { type: "error", code: "ack_state_conflict" });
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

  private async handleConfigurationAck(
    ws: WebSocket,
    deviceId: string,
    value: unknown,
  ): Promise<void> {
    if (!deviceId || !value || typeof value !== "object") {
      this.sendControlFrameToDevice(ws, { type: "error", code: "invalid_configuration_ack" });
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
      this.sendControlFrameToDevice(ws, { type: "error", code: "invalid_configuration_ack" });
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
      this.sendControlFrameToDevice(ws, { type: "error", code: "unknown_configuration_version" });
      return;
    }
    if ((ack.version as number) < row.lastAckVersion) {
      this.sendControlFrameToDevice(ws, { type: "error", code: "stale_configuration_ack" });
      return;
    }
    if ((ack.version as number) === row.lastAckVersion) {
      if (ack.status !== row.lastAckStatus) {
        this.sendControlFrameToDevice(ws, { type: "error", code: "configuration_ack_conflict" });
        return;
      }
      this.sendControlFrameToDevice(ws, {
        type: "config.ack.received",
        payload: { schemaVersion: 1, deviceId, version: ack.version, status: ack.status, duplicate: true },
      });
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
    this.sendControlFrameToDevice(ws, {
      type: "config.ack.received",
      payload: { schemaVersion: 1, deviceId, version: ack.version, status: ack.status, duplicate: false },
    });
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
      this.sendControlFrameToDevice(ws, { type: "error", code: "event_id_conflict" });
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
        this.sendControlFrameToDevice(ws, { type: "error", code: "event_id_reused_with_different_payload" });
        return;
      }

      this.sendControlFrameToDevice(ws, {
        type: "device.quick_action.accepted",
        payload: {
          schemaVersion: 1,
          eventId: payload.eventId,
          messageId: existing.messageId,
          acceptedAt: new Date().toISOString(),
          duplicate: true,
        },
      });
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

    this.sendControlFrameToDevice(ws, {
      type: "device.quick_action.accepted",
      payload: {
        schemaVersion: 1,
        eventId: payload.eventId,
        messageId,
        acceptedAt: now,
        duplicate: false,
      },
    });
  }

  webSocketClose(ws: WebSocket): void {
    ws.close();
  }

  webSocketError(_ws: WebSocket): void {
    // The client is expected to reconnect and restore state from the HTTPS API.
  }

  private sendControlFrameToDevice(socket: WebSocket, frame: unknown): boolean {
    const prepared = prepareDeviceFrame(frame);
    if (!prepared.ok) {
      console.warn("Blocked oversized outbound device control frame", {
        reason: prepared.reason,
        ...(prepared.reason === "oversized"
          ? { byteLength: prepared.byteLength, maxBytes: MAX_WEBSOCKET_FRAME_BYTES }
          : {}),
      });
      try {
        socket.close(1009, "outbound_frame_too_large");
      } catch {
        // Ignore close errors on an already-closing socket.
      }
      return false;
    }
    try {
      socket.send(prepared.serialized);
      return true;
    } catch {
      try {
        socket.close(1011, "delivery_failed");
      } catch {
        // Ignore close errors on an already-closing socket.
      }
      return false;
    }
  }

  private sendToDevices(
    prepared: Extract<PreparedDeviceFrame, { ok: true }>,
    closeReason = "delivery_failed",
  ): number {
    let sent = 0;
    for (const socket of this.state.getWebSockets("device")) {
      try {
        socket.send(prepared.serialized);
        sent += 1;
      } catch {
        try {
          socket.close(1011, closeReason);
        } catch {
          // Ignore close errors on an already-closing socket.
        }
      }
    }
    return sent;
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
