# Message Archive Capacity and Recovery Audit

**Audit date:** 2026-12-22  
**Scope:** Current firmware source on `main`; no hardware assumptions.

## Findings

The archive codec and LittleFS adapter enforce related but different size semantics:

- The SHAR codec has a **15-byte archive header**.
- The LittleFS adapter accepts a maximum `data.size()` of **65,536 bytes**. That `data` is the complete encoded SHAR archive, including its 15-byte header. The LittleFS storage-record header (17 bytes) is additional.
- Therefore, the maximum SHAR payload is **65,521 bytes**, so the complete encoded archive cannot exceed the adapter's 65,536-byte input limit.
- `MessageArchive` defaults to **20 messages**.
- Message validation allows content up to **2,000 Unicode code points** per message.

A message archive can still exceed the byte budget before reaching 20 records. The current worst-case UTF-8 test fixture (2,000 four-byte code points per message plus its fixed metadata) fits eight records; the ninth is rejected. The codec rejects such an archive before storage; the persistent store does not commit the candidate snapshot, and the inbound handler must not send an acceptance ACK. This is fail-closed behavior, but it means the maximum message count and per-message length cannot all be assumed to fit simultaneously.

## Interim code-level safeguard

The codec now caps the SHAR payload at **65,521 bytes**, making the complete encoded archive at most **65,536 bytes**. The LittleFS adapter uses the matching **65,536-byte complete-archive limit**. This avoids the previous 15-byte header-accounting mismatch and prevents the codec from producing a snapshot that the adapter must reject solely because of its own size bound.

This does **not** guarantee that 20 maximum-length messages fit, and it does not evict old messages. An over-budget insert remains rejected; the last committed archive is preserved and the inbound message receives no acceptance ACK.

This is a conservative compatibility bound, not the final storage architecture. SD-backed storage, streaming/chunked persistence, and measured partition/heap limits remain separate release gates.

## What is safe today

- Failed archive writes do not update the committed in-memory snapshot.
- The LittleFS adapter uses two committed slots and a staging file, checksums records, reads staged bytes back, and verifies the committed slot.
- Mount failure does not auto-format the LittleFS partition.
- A corrupt archive produces `RecoveryRequired`; the store refuses new commits rather than silently replacing unreadable data.
- The archive adapter's two-slot behavior is recovery-oriented, not a guarantee of power-loss atomicity.

## Required engineering decision

Before increasing the storage ceiling or enabling SD-backed application storage, choose and document one bounded strategy:

1. **Bounded archive policy:** define a product-level maximum serialized archive size and deterministic retention/eviction behavior. Any eviction must be explicit and must not silently discard unread/unacknowledged messages.
2. **Streaming/chunked persistence:** redesign serialization and storage so large archives do not require several full-size buffers in ESP32 RAM. Define recovery behavior for partial chunks and metadata updates.
3. **Partition-aware capacity:** size the archive against the actual firmware partition table and measured free heap, with headroom for the UI/network runtime. Do not infer partition capacity from the generic ESP32 build.

The decision must include worst-case UTF-8 payloads, sender metadata, message IDs, delivery state, temporary write buffers, and two-slot coexistence.

## Tests required before closing this finding

- [ ] Add tests for archives just below, at, and above the chosen maximum.
- [x] Verify eight maximum-length four-byte UTF-8 messages fit the current test fixture and the ninth is rejected without eviction.
- [x] Verify storage-limit rejection does not mutate the committed archive or send an acceptance ACK through the existing persistence-failure contract tests.
- [ ] Verify a restart restores the last committed generation after a failed replacement.
- [ ] Measure peak heap use during read, encode, stage, verify and restore on the actual ESP32 board.
- [ ] Test storage-full and interrupted-write behavior without formatting or deleting the last valid generation.
- [ ] Repeat equivalent tests for SD only after the SD adapter is integrated and the physical bus plan is approved.

## Release rule

Do not claim the 20-message archive capacity is guaranteed at the maximum allowed message length until the size policy and target-device memory/storage measurements pass. Do not raise the 64 KiB adapter limit merely to match a larger codec limit: that can increase RAM pressure and may exceed the available partition or safe free heap.

**Status:** Codec payload and complete-archive storage limits are aligned; full capacity, power-loss and on-device memory guarantees remain unverified.
