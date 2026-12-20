# LittleFS archive storage

## Design

`LittleFsArchiveStorage` implements the platform `IArchiveStorage` contract using
two alternating archive slots:

- `/archive.a` and `/archive.b` are committed generations.
- `/archive.tmp` is a staging record.
- Each record contains a magic value, format version, monotonically increasing
  generation, payload length, and CRC32 covering the format version, generation, payload length, and payload.
- Reads validate both slots and return the newest valid generation. A corrupt
  newest slot falls back to the other valid slot.
- Writes stage and read back a complete record before replacing the inactive
  slot. The active slot is not touched during that replacement.
- Mounting explicitly disables format-on-failure. A mount error must never
  trigger automatic formatting of user data.

## Integration

Create one `LittleFsArchiveStorage` instance, call `begin()`, and only pass it
to `PersistentMessageStore` after a successful mount. Do not initialize the
message store after a failed mount.

The adapter uses the existing partition label `spiffs`; it does not require a
partition-table change. It does not initialize the SD card.

## Reliability boundaries

Arduino `File::flush()` does not expose the return values of its underlying
flush/sync calls. The adapter therefore checks write length, closes and
reopens the staged file, verifies the complete record, and verifies the
committed slot after rename.

This is a recovery-oriented two-slot scheme, not a claim of mathematically
atomic flash transactions. Actual power-cut behavior, filesystem rename
semantics, and the selected ESP32 core/LittleFS build must be verified on the
target board before production acceptance. Never report hardware validation
until that test has been performed.

A failed or interrupted clear may leave a prior valid slot behind; callers
must treat a non-OK clear result as not cleared.
