import { exports } from "cloudflare:workers";
import { env } from "cloudflare:test";
import { describe, expect, it } from "vitest";
import { ownerHeaders, seedDevice, seedOwner } from "./test-helpers";

function jpegFixture(): Uint8Array {
  // Minimal bounded SOF fixture for Worker metadata validation.
  return new Uint8Array([
    0xff, 0xd8, 0xff, 0xc0, 0x00, 0x11, 0x08, 0x00, 0x01, 0x00, 0x01,
    0x03, 0x01, 0x11, 0x00, 0x02, 0x11, 0x00, 0x03, 0x11, 0x00, 0xff, 0xd9,
  ]);
}

describe("private image media API", () => {
  it("stores an owner-uploaded JPEG privately and scopes preview and device download", async () => {
    await seedOwner();
    const deviceId = "media-" + crypto.randomUUID();
    const credential = await seedDevice(deviceId);
    const form = new FormData();
    form.append("file", new File([jpegFixture()], "owner-photo.jpg", { type: "image/jpeg" }));
    const upload = await exports.default.fetch(
      "http://localhost/api/v1/devices/" + deviceId + "/media",
      { method: "POST", headers: await ownerHeaders(), body: form },
    );
    expect(upload.status).toBe(201);
    const created = await upload.json() as {
      media: { mediaId: string; deviceId: string; state: string; mimeType: string; sizeBytes: number };
      deliveryQueued: boolean;
    };
    expect(created.media).toMatchObject({
      deviceId, state: "queued", mimeType: "image/jpeg", sizeBytes: jpegFixture().length,
    });
    expect(created.deliveryQueued).toBe(true);
    const storedObject = await env.MEDIA_BUCKET.get(
      "devices/" + deviceId + "/media/" + created.media.mediaId + ".jpg",
    );
    expect(storedObject).not.toBeNull();
    expect(storedObject?.size).toBe(jpegFixture().length);
    expect(storedObject?.httpMetadata?.contentType).toBe("image/jpeg");
    expect(storedObject?.customMetadata).toMatchObject({
      mediaId: created.media.mediaId,
      deviceId,
      sha256: created.media.sha256,
    });
    const list = await exports.default.fetch(
      "http://localhost/api/v1/devices/" + deviceId + "/media",
      { headers: await ownerHeaders() },
    );
    expect(list.status).toBe(200);
    expect((await list.json() as { media: unknown[] }).media).toHaveLength(1);
    const preview = await exports.default.fetch(
      "http://localhost/api/v1/devices/" + deviceId + "/media/" + created.media.mediaId + "/preview",
      { headers: await ownerHeaders() },
    );
    expect(preview.status).toBe(200);
    expect(preview.headers.get("Content-Type")).toBe("image/jpeg");
    expect(preview.headers.get("Cache-Control")).toContain("no-store");
    const denied = await exports.default.fetch(
      "http://localhost/api/devices/" + deviceId + "/media/" + created.media.mediaId + "/content",
    );
    expect(denied.status).toBe(401);
    const download = await exports.default.fetch(
      "http://localhost/api/devices/" + deviceId + "/media/" + created.media.mediaId + "/content",
      { headers: { Authorization: "Bearer " + credential } },
    );
    expect(download.status).toBe(200);
    expect(download.headers.get("X-SH-Media-SHA256")).toMatch(/^[a-f0-9]{64}$/);
    expect(new Uint8Array(await download.arrayBuffer())).toEqual(jpegFixture());
  });

  it("rejects a non-JPEG upload before writing an object", async () => {
    await seedOwner();
    const deviceId = "media-invalid-" + crypto.randomUUID();
    await seedDevice(deviceId);
    const form = new FormData();
    form.append("file", new File([new Uint8Array([1, 2, 3, 4])], "not.jpg", { type: "image/jpeg" }));
    const response = await exports.default.fetch(
      "http://localhost/api/v1/devices/" + deviceId + "/media",
      { method: "POST", headers: await ownerHeaders(), body: form },
    );
    expect(response.status).toBe(400);
    expect(await response.json()).toEqual({ error: "invalid_jpeg" });
  });

  it("does not expose media belonging to another device", async () => {
    await seedOwner();
    const deviceId = "media-scope-" + crypto.randomUUID();
    await seedDevice(deviceId);
    const response = await exports.default.fetch(
      "http://localhost/api/v1/devices/other-" + crypto.randomUUID() + "/media",
      { headers: await ownerHeaders() },
    );
    expect(response.status).toBe(404);
  });
});
