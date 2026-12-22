export interface MediaEnv {
  DB: D1Database;
  MEDIA_BUCKET: R2Bucket;
  DEVICE_ROOMS: DurableObjectNamespace;
}

const MAX_MEDIA_BYTES = 10 * 1024 * 1024;
const MAX_IMAGE_DIMENSION = 4096;
const MEDIA_ID_PATTERN = /^[0-9a-f]{8}-[0-9a-f]{4}-[1-8][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i;

interface MediaRow {
  mediaId: string;
  deviceId: string;
  mimeType: string;
  sizeBytes: number;
  width: number;
  height: number;
  sha256: string;
  createdAt: string;
  state: string;
}

function json(data: unknown, status = 200): Response {
  return Response.json(data, {
    status,
    headers: { "Cache-Control": "no-store", "Pragma": "no-cache" },
  });
}

function jpegDimensions(bytes: Uint8Array): { width: number; height: number } | null {
  if (bytes.length < 4 || bytes[0] !== 0xff || bytes[1] !== 0xd8) return null;
  let offset = 2;
  while (offset + 4 <= bytes.length) {
    if (bytes[offset] !== 0xff) return null;
    while (offset < bytes.length && bytes[offset] === 0xff) offset += 1;
    if (offset >= bytes.length) return null;
    const marker = bytes[offset++];
    if (marker === 0xd9 || marker === 0xda) break;
    if (marker === 0x01 || (marker >= 0xd0 && marker <= 0xd7)) continue;
    if (offset + 2 > bytes.length) return null;
    const segmentLength = (bytes[offset] << 8) | bytes[offset + 1];
    if (segmentLength < 2 || offset + segmentLength > bytes.length) return null;
    const isStartOfFrame = [0xc0,0xc1,0xc2,0xc3,0xc5,0xc6,0xc7,0xc9,0xca,0xcb,0xcd,0xce,0xcf].includes(marker);
    if (isStartOfFrame) {
      if (segmentLength < 7) return null;
      const height = (bytes[offset + 3] << 8) | bytes[offset + 4];
      const width = (bytes[offset + 5] << 8) | bytes[offset + 6];
      if (width < 1 || height < 1 || width > MAX_IMAGE_DIMENSION || height > MAX_IMAGE_DIMENSION) return null;
      return { width, height };
    }
    offset += segmentLength;
  }
  return null;
}

async function findMedia(env: MediaEnv, deviceId: string, mediaId: string): Promise<MediaRow | null> {
  if (!MEDIA_ID_PATTERN.test(mediaId)) return null;
  return env.DB.prepare(
    `SELECT media_id AS mediaId, device_id AS deviceId, mime_type AS mimeType,
            size_bytes AS sizeBytes, width, height, sha256, created_at AS createdAt,
            state
     FROM device_media
     WHERE media_id = ? AND device_id = ? AND deleted_at IS NULL LIMIT 1`,
  ).bind(mediaId, deviceId).first<MediaRow>();
}

export async function handleOwnerMediaRequest(
  request: Request,
  env: MediaEnv,
  deviceId: string,
  mediaId?: string,
): Promise<Response> {
  if (request.method === "GET" && !mediaId) {
    const result = await env.DB.prepare(
      `SELECT media_id AS mediaId, device_id AS deviceId, mime_type AS mimeType,
              size_bytes AS sizeBytes, width, height, sha256, created_at AS createdAt,
              state
       FROM device_media
       WHERE device_id = ? AND deleted_at IS NULL
       ORDER BY created_at DESC LIMIT 100`,
    ).bind(deviceId).all<MediaRow>();
    return json({ media: result.results ?? [] });
  }

  if (request.method === "GET" && mediaId) {
    const row = await findMedia(env, deviceId, mediaId);
    if (!row) return json({ error: "media_not_found" }, 404);
    const object = await env.MEDIA_BUCKET.get(`devices/${deviceId}/media/${mediaId}.jpg`);
    if (!object) return json({ error: "media_content_missing" }, 404);
    const headers = new Headers({
      "Content-Type": "image/jpeg",
      "Content-Length": String(object.size),
      "Cache-Control": "private, no-store",
      "X-Content-Type-Options": "nosniff",
      "Content-Security-Policy": "default-src 'none'; sandbox",
      "ETag": object.httpEtag,
    });
    return new Response(object.body, { headers });
  }

  if (request.method !== "POST" || mediaId) return json({ error: "method_not_allowed" }, 405);
  const contentLength = Number(request.headers.get("Content-Length") ?? 0);
  if (Number.isFinite(contentLength) && contentLength > MAX_MEDIA_BYTES + 64 * 1024) {
    return json({ error: "media_too_large" }, 413);
  }

  let form: FormData;
  try {
    form = await request.formData();
  } catch {
    return json({ error: "invalid_multipart_payload" }, 400);
  }
  const file = form.get("file");
  if (!(file instanceof File)) return json({ error: "media_file_required" }, 400);
  if (file.size < 4 || file.size > MAX_MEDIA_BYTES) return json({ error: "media_size_out_of_range" }, 413);
  if (file.type !== "image/jpeg") return json({ error: "jpeg_required" }, 415);

  const bytes = new Uint8Array(await file.arrayBuffer());
  if (bytes.length !== file.size || bytes[0] !== 0xff || bytes[1] !== 0xd8 || bytes[2] !== 0xff) {
    return json({ error: "invalid_jpeg" }, 400);
  }
  const dimensions = jpegDimensions(bytes);
  if (!dimensions) return json({ error: "invalid_or_unsupported_jpeg_dimensions" }, 400);

  const digest = await crypto.subtle.digest("SHA-256", bytes);
  const sha256 = Array.from(new Uint8Array(digest), (byte) => byte.toString(16).padStart(2, "0")).join("");
  const mediaId = crypto.randomUUID();
  const objectKey = `devices/${deviceId}/media/${mediaId}.jpg`;
  const createdAt = new Date().toISOString();

  await env.MEDIA_BUCKET.put(objectKey, bytes, {
    httpMetadata: { contentType: "image/jpeg", cacheControl: "private, no-store" },
    customMetadata: { deviceId, mediaId, sha256 },
  });

  try {
    await env.DB.prepare(
      `INSERT INTO device_media
       (media_id, device_id, owner_id, object_key, mime_type, size_bytes,
        width, height, sha256, created_at, state)
       SELECT ?, id, owner_id, ?, 'image/jpeg', ?, ?, ?, ?, ?, 'uploaded'
       FROM devices WHERE id = ? AND revoked_at IS NULL`,
    ).bind(mediaId, objectKey, bytes.length, dimensions.width, dimensions.height, sha256, createdAt, deviceId).run();
  } catch {
    await env.MEDIA_BUCKET.delete(objectKey);
    return json({ error: "media_metadata_write_failed" }, 503);
  }

  let deliveryQueued = false;
  try {
    const stub = env.DEVICE_ROOMS.get(env.DEVICE_ROOMS.idFromName(deviceId));
    const command = {
      schemaVersion: 1, eventId: mediaId, deviceId, mediaId,
      mimeType: "image/jpeg", sizeBytes: bytes.length, sha256, createdAt,
      downloadPath: `/api/devices/${deviceId}/media/${mediaId}/content`,
    };
    const queued = await stub.fetch(new Request("https://device-room.internal/media", {
      method: "POST",
      headers: { "Content-Type": "application/json", "X-SH-Device-Id": deviceId, "X-SH-Client-Role": "worker" },
      body: JSON.stringify(command),
    }));
    if (queued.ok) {
      await env.DB.prepare("UPDATE device_media SET state = 'queued' WHERE media_id = ? AND device_id = ? AND state = 'uploaded'").bind(mediaId, deviceId).run();
      deliveryQueued = true;
    }
  } catch {
    // Retain the private upload if the device room cannot accept the command.
  }
  return json({
    media: {
      mediaId, deviceId, mimeType: "image/jpeg", sizeBytes: bytes.length,
      width: dimensions.width, height: dimensions.height, sha256, createdAt,
      state: deliveryQueued ? "queued" : "uploaded",
    },
    deliveryQueued,
  }, 201);
}

export async function getDeviceMediaContent(
  env: MediaEnv,
  deviceId: string,
  mediaId: string,
): Promise<Response> {
  const row = await findMedia(env, deviceId, mediaId);
  if (!row) return json({ error: "media_not_found" }, 404);
  const object = await env.MEDIA_BUCKET.get(`devices/${deviceId}/media/${mediaId}.jpg`);
  if (!object || object.size !== row.sizeBytes) return json({ error: "media_content_missing" }, 404);
  return new Response(object.body, {
    headers: {
      "Content-Type": "image/jpeg",
      "Content-Length": String(object.size),
      "Cache-Control": "private, no-store",
      "X-Content-Type-Options": "nosniff",
      "ETag": object.httpEtag,
      "X-SH-Media-Id": row.mediaId,
      "X-SH-Media-SHA256": row.sha256,
      "X-SH-Media-Size": String(row.sizeBytes),
    },
  });
}
