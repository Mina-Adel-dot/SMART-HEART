import { cloudflareTest } from "@cloudflare/vitest-plugin";
import { defineConfig } from "vitest/config";

export default defineConfig({
  plugins: [
    cloudflareTest({
      wrangler: { configPath: "./wrangler.toml" },
      miniflare: {
        bindings: {
          ACCESS_TEAM_DOMAIN: "smart-heart-test.cloudflareaccess.com",
          ACCESS_AUD: "smart-heart-test-aud",
          OWNER_BOOTSTRAP_SECRET: "smart-heart-test-bootstrap-secret",
          IMAGEKIT_PRIVATE_KEY: "smart-heart-test-private-key",
          IMAGEKIT_URL_ENDPOINT: "https://ik.imagekit.io/test",
        },
      },
      remoteBindings: false,
    }),
  ],
  test: { setupFiles: ["./test/setup.ts"] },
});
