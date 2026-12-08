
import { cloudflareTest } from "@cloudflare/vitest-plugin";
import { defineConfig } from "vitest/config";

export default defineConfig({
  plugins: [
    cloudflareTest({
      wrangler: {
        configPath: "./wrangler.toml",
      },
      miniflare: {
        bindings: {
          API_TOKEN: "smart-heart-test-api-token",
          DEVICE_TOKEN: "smart-heart-test-device-token",
        },
      },
      remoteBindings: false,
    }),
  ],
});
