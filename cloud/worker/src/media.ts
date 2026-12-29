export interface MediaEnv {
  DB: D1Database;
  DEVICE_ROOMS: DurableObjectNamespace;
  IMAGEKIT_PRIVATE_KEY?: string;
  IMAGEKIT_URL_ENDPOINT?: string;
}

const MAX_MEDIA_BYTES = 10 * 1024 * 1024;
const MAX_IMAGE_DIMENSION = 4096;
const MEDIA_ID_PATTERN = /^[0-9a-f]{8}-[0-9a-f]{4}-[1-8][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i;
const IMAGEKIT_UPLOAD_ENDPOINT = "https://upload.imagekit.io/api/v1/files/upload";

interface MediaRow {
  mediaId: string;
  deviceId: string;
  objectKey: string;
  mimeType: string;
  sizeBytes: number;
  width: number;
  height: number;
  sha256: string;
  createdAt: string;
  state: string;
}

interface ImageKitUploadResult {
  fileId?: string;
  filePath?: string;
  fileType?: string;
  size?: number;
  isPrivateFile?: boolean;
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
    `SELECT media_id AS mediaId, device_id AS deviceId, object_key AS objectKey,
            mime_type AS mimeType, size_bytes AS sizeBytes, width, height,
            sha256, created_at AS createdAt, state
     FROM device_media
     WHERE media_id = ? AND device_id = ? AND deleted_at IS NULL LIMIT 1`,
  ).bind(mediaId, deviceId).first<MediaRow>();
}

async function signedImageKitUrl(env: MediaEnv, filePath: string): Promise<string | null> {
  if (!env.IMAGEKIT_PRIVATE_KEY || !env.IMAGEKIT_URL_ENDPOINT ||
      !filePath.startsWith("/smart-heart/") || filePath.includes("..")) return null;
  const endpoint = env.IMAGEKIT_URL_ENDPOINT.replace(/\/+$/, "");
  const expiresAt = Math.floor(Date.now() / 1000) + 300;
  // ImageKit signs the URL path (without the endpoint) concatenated with expiry.
  const signingInput = filePath + expiresAt;
  const key = await crypto.subtle.importKey(
    "raw", new TextEncoder().encode(env.IMAGEKIT_PRIVATE_KEY),
    { name: "HMAC", hash: "SHA-1" }, false, ["sign"],
  );
  const signatureBytes = new Uint8Array(await crypto.subtle.sign(
    "HMAC", key, new TextEncoder().encode(signingInput),
  ));
  const signature = Array.from(signatureBytes, (byte) => byte.toString(16).padStart(2, "0")).join("");
  return endpoint + filePath + "?ik-t=" + expiresAt + "&ik-s=" + signature;
}

async function uploadPrivateImageKitFile(
  env: MediaEnv,
  deviceId: string,
  mediaId: string,
  bytes: Uint8Array,
): Promise<string | null> {
  if (!env.IMAGEKIT_PRIVATE_KEY || !env.IMAGEKIT_URL_ENDPOINT) return null;

  const fileName = mediaId + ".jpg";
  const folder = "/smart-heart/" + deviceId;
  const form = new FormData();
  const imageBuffer = new ArrayBuffer(bytes.byteLength);
  new Uint8Array(imageBuffer).set(bytes);
  form.append("file", new Blob([imageBuffer], { type: "image/jpeg" }), fileName);
  form.append("fileName", fileName);
  form.append("folder", folder);
  form.append("isPrivateFile", "true");
  form.append("useUniqueFileName", "false");
  form.append("responseFields", "fileId,filePath,fileType,size,isPrivateFile");

  let response: Response;
  try {
    response = await fetch(IMAGEKIT_UPLOAD_ENDPOINT, {
      method: "POST",
      headers: {
        Authorization: "Basic " + btoa(env.IMAGEKIT_PRIVATE_KEY + ":"),
      },
      body: form,
    });
  } catch {
    return null;
  }
  if (!response.ok) return null;

  let uploaded: ImageKitUploadResult;
  try { uploaded = await response.json() as ImageKitUploadResult; }
  catch { return null; }

  const expectedPrefix = folder + "/";
  if (typeof uploaded.filePath !== "string" ||
      !uploaded.filePath.startsWith(expectedPrefix) ||
      uploaded.filePath.includes("..") ||
      uploaded.filePath.includes("?") ||
      uploaded.size !== bytes.length ||
      uploaded.isPrivateFile !== true) return null;

  return uploaded.filePath;
}

async function getPrivateMediaContent(
  env: MediaEnv,
  row: MediaRow,
): Promise<{ body: ReadableStream<Uint8Array>; etag: string } | null> {
  // New and legacy records both use private ImageKit paths in D1.
  const signedUrl = await signedImageKitUrl(env, row.objectKey);
  if (!signedUrl) return null;
  let response: Response;
  try {
    response = await fetch(signedUrl, { headers: { Accept: "image/jpeg" } });
  } catch {
    return null;
  }
  if (!response.ok || !response.body) return null;
  const contentLength = response.headers.get("Content-Length");
  if (contentLength !== null && Number(contentLength) !== row.sizeBytes) return null;
  return { body: response.body, etag: response.headers.get("ETag") ?? "" };
}

export async function handleOwnerMediaRequest(
  request: Request,
  env: MediaEnv,
  deviceId: string,
  requestedMediaId?: string,
): Promise<Response> {
  if (request.method === "GET" && !requestedMediaId) {
    const result = await env.DB.prepare(
      `SELECT media_id AS mediaId, device_id AS deviceId, mime_type AS mimeType,
              size_bytes AS sizeBytes, width, height, sha256, created_at AS createdAt,
              state
       FROM device_media
       WHERE device_id = ? AND deleted_at IS NULL
       ORDER BY created_at DESC LIMIT 100`,
    ).bind(deviceId).all<Omit<MediaRow, "objectKey">>();
    return json({ media: result.results ?? [] });
  }

  if (request.method === "GET" && requestedMediaId) {
    const row = await findMedia(env, deviceId, requestedMediaId);
    if (!row) return json({ error: "media_not_found" }, 404);
    const content = await getPrivateMediaContent(env, row);
    if (!content) return json({ error: "media_content_unavailable" }, 502);
    return new Response(content.body, {
      headers: {
        "Content-Type": "image/jpeg",
        "Content-Length": String(row.sizeBytes),
        "Cache-Control": "private, no-store",
        "X-Content-Type-Options": "nosniff",
        "Content-Security-Policy": "default-src 'none'; sandbox",
        "ETag": content.etag,
      },
    });
  }

  if (request.method !== "POST" || requestedMediaId) return json({ error: "method_not_allowed" }, 405);
  const contentLength = Number(request.headers.get("Content-Length") ?? 0);
  if (Number.isFinite(contentLength) && contentLength > MAX_MEDIA_BYTES + 64 * 1024) {
    return json({ error: "media_too_large" }, 413);
  }

  let form: FormData;
  try { form = await request.formData(); }
  catch { return json({ error: "invalid_multipart_payload" }, 400); }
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
  const createdAt = new Date().toISOString();

  const objectKey = await uploadPrivateImageKitFile(env, deviceId, mediaId, bytes);
  if (!objectKey) return json({ error: "media_storage_unavailable" }, 502);

  try {
    const inserted = await env.DB.prepare(
      `INSERT INTO device_media
       (media_id, device_id, owner_id, object_key, mime_type, size_bytes,
        width, height, sha256, created_at, state)
       SELECT ?, id, owner_id, ?, 'image/jpeg', ?, ?, ?, ?, ?, 'uploaded'
       FROM devices WHERE id = ? AND revoked_at IS NULL`,
    ).bind(mediaId, objectKey, bytes.length, dimensions.width, dimensions.height, sha256, createdAt, deviceId).run();
    if (inserted.meta.changes !== 1) return json({ error: "device_not_found" }, 404);
  } catch {
    // Keep the private ImageKit file rather than risk deleting it after an ambiguous D1 failure.
    return json({ error: "media_metadata_write_failed", mediaId }, 503);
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
      await env.DB.prepare(
        "UPDATE device_media SET state = 'queued' WHERE media_id = ? AND device_id = ? AND state = 'uploaded'",
      ).bind(mediaId, deviceId).run();
      deliveryQueued = true;
    }
  } catch {
    // Retain the private upload and metadata so delivery can be retried.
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
  const content = await getPrivateMediaContent(env, row);
  if (!content) return json({ error: "media_integrity_check_failed" }, 502);
  return new Response(content.body, {
    headers: {
      "Content-Type": "image/jpeg",
      "Content-Length": String(row.sizeBytes),
      "Cache-Control": "private, no-store",
      "X-Content-Type-Options": "nosniff",
      "ETag": content.etag,
      "X-SH-Media-Id": row.mediaId,
      "X-SH-Media-SHA256": row.sha256,
      "X-SH-Media-Size": String(row.sizeBytes),
    },
  });
}
