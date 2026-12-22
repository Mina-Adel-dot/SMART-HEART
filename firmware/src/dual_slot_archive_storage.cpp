#include "smart_heart/dual_slot_archive_storage.hpp"

#include <limits>
#include <string>
#include <vector>

namespace smart_heart {
namespace core {
namespace {

const char* kSlotA = "/archive.a";
const char* kSlotB = "/archive.b";
const char* kTemporary = "/archive.tmp";

const std::uint8_t kMagic[4] = {'S', 'H', 'L', 'S'};
const std::uint8_t kFormatVersion = 1;
const std::size_t kHeaderSize = 17;
const std::size_t kMaximumPayloadSize = 64U * 1024U;

struct Slot {
    bool exists;
    bool valid;
    bool readFailed;
    std::uint32_t generation;
    std::vector<std::uint8_t> payload;

    Slot()
        : exists(false), valid(false), readFailed(false), generation(0) {}
};

void appendU32(std::vector<std::uint8_t>& output, std::uint32_t value) {
    output.push_back(static_cast<std::uint8_t>(value));
    output.push_back(static_cast<std::uint8_t>(value >> 8));
    output.push_back(static_cast<std::uint8_t>(value >> 16));
    output.push_back(static_cast<std::uint8_t>(value >> 24));
}

std::uint32_t readU32(const std::uint8_t* data) {
    return static_cast<std::uint32_t>(data[0]) |
        (static_cast<std::uint32_t>(data[1]) << 8) |
        (static_cast<std::uint32_t>(data[2]) << 16) |
        (static_cast<std::uint32_t>(data[3]) << 24);
}

std::uint32_t crc32(const std::uint8_t* data, std::size_t size) {
    std::uint32_t crc = 0xFFFFFFFFU;

    for (std::size_t index = 0; index < size; ++index) {
        crc ^= data[index];

        for (unsigned bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }

    return ~crc;
}

std::uint32_t recordCrc(
    const std::uint8_t* metadata,
    const std::vector<std::uint8_t>& payload) {
    std::vector<std::uint8_t> integrity;
    integrity.reserve(9U + payload.size());
    integrity.insert(integrity.end(), metadata, metadata + 9);
    integrity.insert(integrity.end(), payload.begin(), payload.end());

    return crc32(integrity.data(), integrity.size());
}

Slot readSlot(IArchiveFileSystem& filesystem, const char* path) {
    Slot slot;
    std::vector<std::uint8_t> record;

    const ArchiveFileStatus status = filesystem.readFile(path, record);

    if (status == ArchiveFileStatus::NotFound) {
        return slot;
    }

    if (status != ArchiveFileStatus::Ok) {
        slot.readFailed = true;
        return slot;
    }

    slot.exists = true;

    if (record.size() < kHeaderSize ||
        record.size() > kHeaderSize + kMaximumPayloadSize) {
        return slot;
    }

    if (record[0] != kMagic[0] || record[1] != kMagic[1] ||
        record[2] != kMagic[2] || record[3] != kMagic[3] ||
        record[4] != kFormatVersion) {
        return slot;
    }

    const std::uint32_t generation = readU32(&record[5]);
    const std::uint32_t payloadSize = readU32(&record[9]);
    const std::uint32_t expectedCrc = readU32(&record[13]);

    if (payloadSize > kMaximumPayloadSize ||
        record.size() != kHeaderSize + payloadSize) {
        return slot;
    }

    slot.payload.assign(record.begin() + kHeaderSize, record.end());

    if (recordCrc(&record[4], slot.payload) != expectedCrc) {
        slot.payload.clear();
        return slot;
    }

    slot.generation = generation;
    slot.valid = true;
    return slot;
}

std::vector<std::uint8_t> makeRecord(
    const std::vector<std::uint8_t>& payload,
    std::uint32_t generation) {
    std::vector<std::uint8_t> record;
    record.reserve(kHeaderSize + payload.size());

    record.insert(record.end(), kMagic, kMagic + sizeof(kMagic));
    record.push_back(kFormatVersion);
    appendU32(record, generation);
    appendU32(record, static_cast<std::uint32_t>(payload.size()));
    appendU32(record, recordCrc(&record[4], payload));
    record.insert(record.end(), payload.begin(), payload.end());

    return record;
}

bool removeIfPresent(
    IArchiveFileSystem& filesystem,
    const char* path) {
    const ArchiveFileStatus status = filesystem.removeFile(path);
    return status == ArchiveFileStatus::Ok ||
        status == ArchiveFileStatus::NotFound;
}

}  // namespace

DualSlotArchiveStorage::DualSlotArchiveStorage(
    IArchiveFileSystem& filesystem)
    : filesystem_(filesystem) {}

StorageStatus DualSlotArchiveStorage::read(
    std::vector<std::uint8_t>& data) {
    const Slot a = readSlot(filesystem_, kSlotA);
    const Slot b = readSlot(filesystem_, kSlotB);

    // A real read error is not equivalent to a corrupt or missing slot.
    // Fail closed because the unreadable slot might contain a newer archive.
    if (a.readFailed || b.readFailed) {
        return StorageStatus::IoError;
    }

    if (!a.exists && !b.exists) {
        return StorageStatus::NotFound;
    }

    if (!a.valid && !b.valid) {
        return StorageStatus::IoError;
    }

    if (a.valid && b.valid && a.generation == b.generation &&
        a.payload != b.payload) {
        return StorageStatus::IoError;
    }

    const Slot& selected = (!b.valid ||
        (a.valid && a.generation >= b.generation)) ? a : b;

    data = selected.payload;
    return StorageStatus::Ok;
}

StorageStatus DualSlotArchiveStorage::write(
    const std::vector<std::uint8_t>& data) {
    if (data.size() > kMaximumPayloadSize ||
        data.size() > std::numeric_limits<std::uint32_t>::max()) {
        return StorageStatus::IoError;
    }

    const Slot a = readSlot(filesystem_, kSlotA);
    const Slot b = readSlot(filesystem_, kSlotB);

    if (a.readFailed || b.readFailed) {
        return StorageStatus::IoError;
    }

    // Equal generations with different payloads are ambiguous.
    // Never choose one arbitrarily or overwrite either committed copy.
    if (a.valid && b.valid &&
        a.generation == b.generation &&
        a.payload != b.payload) {
        return StorageStatus::IoError;
    }

    const bool aActive = a.valid &&
        (!b.valid || a.generation >= b.generation);
    const bool bActive = b.valid &&
        (!a.valid || b.generation > a.generation);

    // Existing but invalid slots must not be silently overwritten when
    // there is no known-good archive to preserve.
    if (!aActive && !bActive && (a.exists || b.exists)) {
        return StorageStatus::IoError;
    }

    std::uint32_t generation = 1;
    const char* target = kSlotA;

    if (aActive) {
        if (a.generation == std::numeric_limits<std::uint32_t>::max()) {
            return StorageStatus::IoError;
        }

        generation = a.generation + 1;
        target = kSlotB;
    } else if (bActive) {
        if (b.generation == std::numeric_limits<std::uint32_t>::max()) {
            return StorageStatus::IoError;
        }

        generation = b.generation + 1;
        target = kSlotA;
    }

    const std::vector<std::uint8_t> record =
        makeRecord(data, generation);

    // The temporary file is never considered a committed archive.
    if (!removeIfPresent(filesystem_, kTemporary)) {
        return StorageStatus::IoError;
    }

    if (filesystem_.writeFile(kTemporary, record) !=
        ArchiveFileStatus::Ok) {
        return StorageStatus::IoError;
    }

    std::vector<std::uint8_t> verification;
    if (filesystem_.readFile(kTemporary, verification) !=
            ArchiveFileStatus::Ok ||
        verification != record) {
        return StorageStatus::IoError;
    }

    // Only the inactive slot is replaced. The active slot remains untouched.
    if (!removeIfPresent(filesystem_, target)) {
        return StorageStatus::IoError;
    }

    if (filesystem_.renameFile(kTemporary, target) !=
        ArchiveFileStatus::Ok) {
        return StorageStatus::IoError;
    }

    const Slot committed = readSlot(filesystem_, target);

    return committed.valid &&
        committed.generation == generation &&
        committed.payload == data
        ? StorageStatus::Ok : StorageStatus::IoError;
}

StorageStatus DualSlotArchiveStorage::clear() {
    const char* paths[] = {kTemporary, kSlotA, kSlotB};

    for (std::size_t index = 0;
         index < sizeof(paths) / sizeof(paths[0]);
         ++index) {
        if (!removeIfPresent(filesystem_, paths[index])) {
            return StorageStatus::IoError;
        }
    }

    return StorageStatus::Ok;
}

}  // namespace core
}  // namespace smart_heart

