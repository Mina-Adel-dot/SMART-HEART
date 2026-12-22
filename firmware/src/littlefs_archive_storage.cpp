#include "smart_heart/littlefs_archive_storage.hpp"
#include "smart_heart/archive_codec.hpp"

#include <cstdio>
#include <limits>
#include <string>
#include <vector>

namespace smart_heart {
namespace platform {
namespace {

const char* kSlotA = "/archive.a";
const char* kSlotB = "/archive.b";
const char* kTemporary = "/archive.tmp";
const std::uint8_t kMagic[4] = {'S', 'H', 'L', 'S'};
const std::uint8_t kFormatVersion = 1;
const std::size_t kHeaderSize = 17;
const std::size_t kMaximumArchiveBytes = core::kMaximumArchiveEncodedBytes;

struct Slot {
    bool exists;
    bool valid;
    std::uint32_t generation;
    std::vector<std::uint8_t> payload;

    Slot() : exists(false), valid(false), generation(0) {}
};

void appendU32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
    out.push_back(static_cast<std::uint8_t>(value >> 16));
    out.push_back(static_cast<std::uint8_t>(value >> 24));
}

std::uint32_t readU32(const std::uint8_t* data) {
    return static_cast<std::uint32_t>(data[0]) |
        (static_cast<std::uint32_t>(data[1]) << 8) |
        (static_cast<std::uint32_t>(data[2]) << 16) |
        (static_cast<std::uint32_t>(data[3]) << 24);
}

std::uint32_t crc32(const std::uint8_t* data, std::size_t size) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }
    return ~crc;
}

std::uint32_t recordCrc(const std::uint8_t* metadata,
                       const std::vector<std::uint8_t>& payload) {
    // Protect version, generation, payload length, and payload as one record.
    std::vector<std::uint8_t> integrity;
    integrity.reserve(9 + payload.size());
    integrity.insert(integrity.end(), metadata, metadata + 9);
    integrity.insert(integrity.end(), payload.begin(), payload.end());
    return crc32(integrity.data(), integrity.size());
}

bool readExact(fs::FS& filesystem, const char* path,
               std::vector<std::uint8_t>& bytes) {
    File file = filesystem.open(path, "r");
    if (!file) return false;

    const std::size_t size = file.size();
    if (size < kHeaderSize || size > kHeaderSize + kMaximumArchiveBytes) {
        file.close();
        return false;
    }

    bytes.resize(size);
    const std::size_t count = file.read(bytes.data(), size);
    file.close();
    return count == size;
}

Slot readSlot(fs::FS& filesystem, const char* path) {
    Slot slot;
    slot.exists = filesystem.exists(path);
    if (!slot.exists) return slot;

    std::vector<std::uint8_t> bytes;
    if (!readExact(filesystem, path, bytes)) return slot;
    if (bytes[0] != kMagic[0] || bytes[1] != kMagic[1] ||
        bytes[2] != kMagic[2] || bytes[3] != kMagic[3] ||
        bytes[4] != kFormatVersion) return slot;

    const std::uint32_t generation = readU32(&bytes[5]);
    const std::uint32_t payloadSize = readU32(&bytes[9]);
    const std::uint32_t expectedCrc = readU32(&bytes[13]);
    if (payloadSize > kMaximumArchiveBytes ||
        bytes.size() != kHeaderSize + payloadSize) return slot;

    slot.payload.assign(bytes.begin() + kHeaderSize, bytes.end());
    if (recordCrc(&bytes[4], slot.payload) != expectedCrc) {
        slot.payload.clear();
        return slot;
    }

    slot.generation = generation;
    slot.valid = true;
    return slot;
}

bool writeAndVerify(fs::FS& filesystem, const char* path,
                    const std::vector<std::uint8_t>& bytes) {
    File file = filesystem.open(path, "w");
    if (!file) return false;

    const std::size_t written = file.write(bytes.data(), bytes.size());
    file.flush();
    file.close();
    if (written != bytes.size()) return false;

    std::vector<std::uint8_t> verify;
    return readExact(filesystem, path, verify) && verify == bytes;
}

std::vector<std::uint8_t> makeRecord(
    const std::vector<std::uint8_t>& payload, std::uint32_t generation) {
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

}  // namespace

LittleFsArchiveStorage::LittleFsArchiveStorage()
    : filesystem_(LittleFS), mounted_(false) {}

bool LittleFsArchiveStorage::begin() {
    // Never format on mount failure: unreadable user data must be preserved.
    mounted_ = LittleFS.begin(false, "/littlefs", 5, "spiffs");
    return mounted_;
}

core::StorageStatus LittleFsArchiveStorage::read(
    std::vector<std::uint8_t>& data) {
    if (!mounted_) return core::StorageStatus::IoError;

    const Slot a = readSlot(filesystem_, kSlotA);
    const Slot b = readSlot(filesystem_, kSlotB);
    if (!a.valid && !b.valid) {
        return (!a.exists && !b.exists)
            ? core::StorageStatus::NotFound
            : core::StorageStatus::IoError;
    }

    const Slot& selected = (!b.valid ||
        (a.valid && a.generation >= b.generation)) ? a : b;
    data = selected.payload;
    return core::StorageStatus::Ok;
}

core::StorageStatus LittleFsArchiveStorage::write(
    const std::vector<std::uint8_t>& data) {
    if (!mounted_ || data.size() > kMaximumArchiveBytes ||
        data.size() > std::numeric_limits<std::uint32_t>::max()) {
        return core::StorageStatus::IoError;
    }

    const Slot a = readSlot(filesystem_, kSlotA);
    const Slot b = readSlot(filesystem_, kSlotB);
    const bool aActive = a.valid && (!b.valid || a.generation >= b.generation);
    const bool bActive = b.valid && (!a.valid || b.generation > a.generation);

    std::uint32_t generation = 1;
    const char* target = kSlotA;
    if (aActive) {
        if (a.generation == std::numeric_limits<std::uint32_t>::max())
            return core::StorageStatus::IoError;
        generation = a.generation + 1;
        target = kSlotB;
    } else if (bActive) {
        if (b.generation == std::numeric_limits<std::uint32_t>::max())
            return core::StorageStatus::IoError;
        generation = b.generation + 1;
        target = kSlotA;
    }

    const std::vector<std::uint8_t> record = makeRecord(data, generation);
    if (filesystem_.exists(kTemporary) &&
        !filesystem_.remove(kTemporary)) return core::StorageStatus::IoError;
    if (!writeAndVerify(filesystem_, kTemporary, record))
        return core::StorageStatus::IoError;

    // The currently selected slot is never removed. A reset during replacement
    // therefore leaves the previous committed generation available.
    if (filesystem_.exists(target) && !filesystem_.remove(target))
        return core::StorageStatus::IoError;
    if (!filesystem_.rename(kTemporary, target))
        return core::StorageStatus::IoError;

    const Slot committed = readSlot(filesystem_, target);
    return committed.valid && committed.generation == generation &&
        committed.payload == data
        ? core::StorageStatus::Ok : core::StorageStatus::IoError;
}

core::StorageStatus LittleFsArchiveStorage::clear() {
    if (!mounted_) return core::StorageStatus::IoError;

    const char* paths[] = {kTemporary, kSlotA, kSlotB};
    for (std::size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); ++i) {
        if (filesystem_.exists(paths[i]) && !filesystem_.remove(paths[i]))
            return core::StorageStatus::IoError;
    }
    return core::StorageStatus::Ok;
}

}  // namespace platform
}  // namespace smart_heart
