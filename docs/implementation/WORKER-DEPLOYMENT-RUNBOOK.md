# Cloud Worker Production Deployment Runbook

## Purpose

Deploy the checked-in Worker source and `web-app/public` static assets to the canonical Cloudflare Worker:

`https://smart-heart-api.smartheart.workers.dev`

The deployment workflow is intentionally manual. Pull requests run typecheck, Worker tests, and a Wrangler dry run, but never publish to production.

## Required GitHub Actions secrets

Configure these repository or environment secrets before using the production workflow:

- `CLOUDFLARE_API_TOKEN`: Cloudflare API token scoped to the account with permission to edit Workers scripts and deploy Worker assets.
- `CLOUDFLARE_ACCOUNT_ID`: Cloudflare account ID for the existing SMART HEART Worker.

Do not paste either value into source code, a pull request, a chat message, or workflow logs. The token should be least-privilege and should not grant unrelated account access.

The existing Worker secret bindings `IMAGEKIT_PRIVATE_KEY`, `OWNER_BOOTSTRAP_SECRET`, and `OWNER_PASSWORD_HASH` are managed in Cloudflare. Do not copy their values into GitHub Actions. Do not run `wrangler secret delete` or overwrite them as part of a routine deployment.

## Deployment procedure

1. Merge the intended Worker and dashboard source changes into `main`.
2. Open GitHub Actions → **Deploy Cloud Worker** → **Run workflow**.
3. Select the `main` branch.
4. Leave `confirm_production` unchecked for validation only. Set it to true only when the production deployment is intended.
5. The workflow re-runs Worker typecheck, tests, and the Wrangler dry run before publishing.
6. After deployment, the workflow checks `/health` and requires the expected service/status response.

The workflow deploys the Worker and the static assets configured by `cloud/worker/wrangler.toml`. It does not run D1 migrations or create devices.

## After deployment

A successful health check is only a deployment smoke test. Complete the separate acceptance checklist:

- Owner login and session cookie.
- Device list/create/credential lifecycle.
- Owner and device WebSocket authentication and reconnect.
- Messages, reactions, configuration, and lighting telemetry.
- Private ImageKit upload, signed owner preview, and device-authorized download.
- Static dashboard loads from the same Worker origin.

Use a controlled test device and test image. Do not use personal photos or real device credentials until the privacy and provisioning controls are accepted.

## Rollback

Before rolling back, inspect the currently deployed and previous Worker versions. A Worker code rollback does not roll back D1 data or Durable Object storage. Never pair a code rollback with an unreviewed database restore or destructive migration.
