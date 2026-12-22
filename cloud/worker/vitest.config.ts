import { cloudflareTest } from "@cloudflare/vitest-plugin";
import { defineConfig } from "vitest/config";

export default defineConfig({
  plugins: [
    cloudflareTest({
      wrangler: { configPath: "./wrangler.toml" },
      miniflare: {
        bindings: {
          OWNER_ACCESS_KEY: "smart-heart-test-owner-access-key-32chars",
        },
      },
      remoteBindings: false,
    }),
  ],
  test: { setupFiles: ["./test/setup.ts"] },
});
