# Message Archive Capacity and Recovery Audit

**Audit date:** 2026-12-22  
**Scope:** Current firmware source on `main`; no hardware assumptions.

## Findings

The current archive pipeline has two different size ceilings:

- `firmware/src/archive_codec.cpp` allows an encoded archive payload up to **180,000 bytes** (the archive header is additional).
- `firmware/src/littlefs_archive_storage.cpp` allows a storage payload up to **64 × 1024 bytes (65,536 bytes)** (the storage record header is additional).
- `MessageArchive` defaults to **20 messages**.
- Message validation allows content up to **2,000 Unicode code points** per message.

Therefore, an archive can be valid according to the message and archive codecs but exceed the LittleFS adapter's write limit. In that case, the adapter returns `IoError`; `PersistentMessageStore` does not commit the new in-memory snapshot, and the inbound handler must not send an acceptance ACK. This is fail-closed behavior, but it means the advertised maximum message count and per-message length cannot all be assumed to fit in persistent storage simultaneously.

## Interim code-level safeguard

The archive codec now enforces the same **65,536-byte payload ceiling** as the LittleFS adapter. This prevents the codec from constructing a larger archive snapshot that the current storage adapter is guaranteed to reject. It does **not** guarantee that 20 maximum-length messages fit, and it does not evict old messages. An over-budget insert remains rejected; the last committed archive is preserved and the inbound message receives no acceptance ACK.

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
- [x] Verify over-budget archive encoding is rejected before storage without evicting records.
- [x] Verify storage-limit rejection does not mutate the committed archive or send an acceptance ACK through the existing persistence-failure contract tests.
- [ ] Verify a restart restores the last committed generation after a failed replacement.
- [ ] Measure peak heap use during read, encode, stage, verify and restore on the actual ESP32 board.
- [ ] Test storage-full and interrupted-write behavior without formatting or deleting the last valid generation.
- [ ] Repeat equivalent tests for SD only after the SD adapter is integrated and the physical bus plan is approved.

## Release rule

Do not claim the 20-message archive capacity is guaranteed at the maximum allowed message length until the size policy and target-device memory/storage measurements pass. Do not raise the 64 KiB adapter limit merely to match the codec's 180,000-byte limit: that can increase RAM pressure and may exceed the available partition or safe free heap.

**Status:** Interim codec/storage bound enforced; full capacity, power-loss and on-device memory guarantees remain unverified.
