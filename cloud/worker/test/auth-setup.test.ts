import { env } from "cloudflare:test";
import { describe, expect, it } from "vitest";
import { exports } from "cloudflare:workers";

describe("one-time owner credential setup", () => {
  it("initializes a PBKDF2 credential once and permits password login", async () => {
    const bootstrapSecret = ["smart-heart", "test", "bootstrap", "secret"].join("-");
    const password = ["Valid", "Owner", "Passphrase", "2026", "!"].join("-");
    await env.DB.prepare(
      "INSERT OR IGNORE INTO owner_accounts (id, email, created_at) VALUES (1, ?, ?)",
    ).bind("owner@smart-heart.local", new Date().toISOString()).run();
    await env.DB.prepare("DELETE FROM owner_credentials WHERE owner_id = 1").run();

    const weakPassword = await exports.default.fetch("http://localhost/api/v1/auth/setup", {
      method: "POST",
      headers: {
        "Content-Type": "application/json",
        "X-Owner-Bootstrap-Secret": bootstrapSecret,
      },
      body: JSON.stringify({ username: "mina.owner", password: "short" }),
    });
    expect(weakPassword.status).toBe(400);

    const setup = await exports.default.fetch("http://localhost/api/v1/auth/setup", {
      method: "POST",
      headers: {
        "Content-Type": "application/json",
        "X-Owner-Bootstrap-Secret": bootstrapSecret,
      },
      body: JSON.stringify({ username: "Mina.Owner", password }),
    });
    expect(setup.status).toBe(201);
    expect(await setup.json()).toEqual({
      status: "credentials_initialized",
      username: "mina.owner",
    });

    const stored = await env.DB.prepare(
      "SELECT username, salt_hex AS saltHex, password_hash_hex AS passwordHashHex, iterations FROM owner_credentials WHERE owner_id = 1",
    ).first<{ username: string; saltHex: string; passwordHashHex: string; iterations: number }>();
    expect(stored?.username).toBe("mina.owner");
    expect(stored?.saltHex).toMatch(/^[a-f0-9]{32}$/);
    expect(stored?.passwordHashHex).toMatch(/^[a-f0-9]{64}$/);
    expect(stored?.passwordHashHex).not.toContain(password);
    expect(stored?.iterations).toBe(310_000);

    const login = await exports.default.fetch("http://localhost/api/v1/auth/login", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ username: "mina.owner", password }),
    });
    expect(login.status).toBe(200);
    expect(await login.json()).toMatchObject({ owner: { email: "owner@smart-heart.local" } });
    const cookie = login.headers.get("Set-Cookie");
    expect(cookie).toContain("HttpOnly");
    expect(cookie).toContain("Secure");
    expect(cookie).toContain("SameSite=Strict");

    const me = await exports.default.fetch("http://localhost/api/v1/auth/me", {
      headers: { Cookie: cookie?.split(";")[0] ?? "" },
    });
    expect(me.status).toBe(200);
    expect(await me.json()).toEqual({ owner: { email: "owner@smart-heart.local" } });

    const duplicateSetup = await exports.default.fetch("http://localhost/api/v1/auth/setup", {
      method: "POST",
      headers: {
        "Content-Type": "application/json",
        "X-Owner-Bootstrap-Secret": bootstrapSecret,
      },
      body: JSON.stringify({
        username: "another.owner",
        password: ["Another", "Owner", "Passphrase", "2026", "!"].join("-"),
      }),
    });
    expect(duplicateSetup.status).toBe(409);

    const wrongSecret = await exports.default.fetch("http://localhost/api/v1/auth/setup", {
      method: "POST",
      headers: {
        "Content-Type": "application/json",
        "X-Owner-Bootstrap-Secret": "wrong-value",
      },
      body: JSON.stringify({
        username: "another.owner",
        password: ["Another", "Owner", "Passphrase", "2026", "!"].join("-"),
      }),
    });
    expect(wrongSecret.status).toBe(401);
  });
});
