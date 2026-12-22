# SMART HEART — Cloudflare bootstrap checkpoint

**Date:** 2026-12-22  
**Branch:** `upload/full-local-project-ready`  
**Deployment:** Not deployed. No public Worker URL is active.

## Verified account state

The connected Cloudflare session is authenticated to the account used for this project. The following account resources were inspected through the Cloudflare API:

- No existing Worker scripts were present.
- No D1 databases existed before this setup.
- No DNS zones/custom domains were present.
- The account does not yet have a `workers.dev` subdomain. Cloudflare's API directs the account owner to open Workers & Pages in the dashboard once to initialize it.
- R2 is not enabled for this account. The R2 API returned error 10042 and explicitly requires enabling R2 through the Cloudflare Dashboard. No paid subscription was created.

## Completed

- Created D1 database `smart-heart-db` in the WEUR region.
- Database ID: `ed88dd47-f3f8-4658-b754-de37990dd6ca`.
- Applied schema migrations 0001 through 0005 to the remote database.
- Verified the tables `owner_accounts`, `devices`, `device_configurations`, `time_capsules`, `device_media`, and `d1_migrations` exist.
- Verified all five migration names are recorded in `d1_migrations`.
- Updated `cloud/worker/wrangler.toml` to reference the created D1 database.

## Owner dashboard actions still required

1. Open the Cloudflare Dashboard → Workers & Pages once to initialize the account's `workers.dev` subdomain. Choose the desired public subdomain.
2. Open R2 in the Cloudflare Dashboard and enable R2 for the account. Review any billing/plan prompt before accepting; no paid subscription has been initiated by this work.
3. Confirm the intended public hostname and owner-only access policy. The owner dashboard is not intended to be anonymously accessible; personal photos remain private.
4. Provide/enter the Access team domain, exact application AUD values, and one-time owner bootstrap secret through Wrangler/Cloudflare secret prompts. Never place secrets in Git or chat.

## Not completed or claimed

- No R2 bucket has been created.
- No Worker script has been deployed.
- No Access applications/policies have been created.
- No owner bootstrap or device credential provisioning has been performed.
- No ESP32 credentials have been provisioned; firmware network startup remains fail-closed.
- No firmware upload or physical acceptance test has been performed.

The D1 database is provisioned and its schema is ready, but the application is not public or production-operational until the remaining Cloudflare account setup, Worker deployment, protected owner access, secure device provisioning, firmware integration, and hardware tests pass.
