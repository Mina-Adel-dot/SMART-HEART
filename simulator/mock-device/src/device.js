import WebSocket from "ws";

const deviceId = process.env.DEVICE_ID ?? "demo-heart";
const token = process.env.DEVICE_TOKEN;
const baseUrl = process.env.CLOUD_WS_URL ?? "ws://127.0.0.1:8787";
const quickActionId = process.env.QUICK_ACTION_ID;
const pendingQuickAction = quickActionId
  ? {
      type: "device.quick_action",
      payload: {
        schemaVersion: 1,
        eventId: crypto.randomUUID(),
        deviceId,
        quickActionId,
        catalogVersion: 1,
        createdAt: new Date().toISOString(),
      },
    }
  : null;
const seenEvents = new Set();
let quickActionAccepted = false;

if (!token) {
  console.error("Missing DEVICE_TOKEN environment variable.");
  process.exit(1);
}

const url = `${baseUrl}/ws/devices/${encodeURIComponent(deviceId)}?role=device`;
let reconnectDelayMs = 1000;

function connect() {
  console.log(`Connecting mock device: ${deviceId}`);
  const socket = new WebSocket(url, {
    headers: { Authorization: `Bearer ${token}` },
  });

  socket.on("open", () => {
    reconnectDelayMs = 1000;
    console.log("Connected to SMART HEART cloud.");

    if (pendingQuickAction && !quickActionAccepted) {
      socket.send(JSON.stringify(pendingQuickAction));
      console.log("Quick action sent:", quickActionId, pendingQuickAction.payload.eventId);
    }
  });

  socket.on("message", (raw) => {
    let frame;
    try {
      frame = JSON.parse(raw.toString());
    } catch {
      console.error("Received invalid JSON frame.");
      return;
    }

    if (
      frame.type === "device.quick_action.accepted" &&
      frame.payload?.eventId === pendingQuickAction?.payload.eventId
    ) {
      quickActionAccepted = true;
      console.log(
        "Quick action accepted:",
        frame.payload.messageId,
        frame.payload.duplicate ? "(duplicate retry)" : ""
      );
      return;
    }

    if (frame.type === "error") {
      console.error("Cloud rejected event:", frame.code ?? "unknown_error");
      return;
    }

    if (frame.type !== "command.message" || !frame.payload) {
      console.log("Cloud event:", frame.type ?? "unknown");
      return;
    }

    const command = frame.payload;
    if (
      command.schemaVersion !== 1 ||
      command.deviceId !== deviceId ||
      typeof command.eventId !== "string" ||
      typeof command.messageId !== "string" ||
      typeof command.content !== "string"
    ) {
      console.error("Rejected malformed message command.");
      return;
    }

    if (seenEvents.has(command.eventId)) {
      console.log("Duplicate command ignored:", command.eventId);
    } else {
      seenEvents.add(command.eventId);
      console.log("\nNew message received");
      console.log("From:", command.sender ?? "Unknown");
      console.log("Content:", command.content);
      console.log("Event ID:", command.eventId);
    }

    const ack = {
      type: "ack",
      payload: {
        schemaVersion: 1,
        eventId: command.eventId,
        deviceId,
        receivedAt: new Date().toISOString(),
        status: "accepted",
      },
    };

    if (socket.readyState === WebSocket.OPEN) {
      socket.send(JSON.stringify(ack));
      console.log("ACK sent:", command.eventId);
    }
  });

  socket.on("close", (code) => {
    console.log(`Disconnected (code ${code}). Reconnecting in ${reconnectDelayMs}ms...`);
    setTimeout(connect, reconnectDelayMs);
    reconnectDelayMs = Math.min(reconnectDelayMs * 2, 30000);
  });

  socket.on("error", (error) => {
    console.error("WebSocket error:", error.message);
  });
}

connect();
