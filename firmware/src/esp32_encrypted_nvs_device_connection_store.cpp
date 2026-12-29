#include "smart_heart/esp32_encrypted_nvs_device_connection_store.hpp"

#include <Preferences.h>
#include <esp_flash_encrypt.h>
#include <esp_partition.h>
#include <nvs_flash.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <string>

namespace smart_heart {
namespace platform {
namespace {

constexpr char kNamespace[] = "shconn";
constexpr char kSlotZero[] = "cfg0";
constexpr char kSlotOne[] = "cfg1";
constexpr std::uint32_t kRecordMagic = 0x5348434EU;  // SHCN
constexpr std::uint16_t kRecordSchema = 1;

struct __attribute__((packed)) StoredConnectionRecord {
    std::uint32_t magic;
    std::uint16_t schema;
    std::uint16_t reserved;
    std::uint32_t generation;
    std::uint16_t ssidLength;
    std::uint16_t wifiPasswordLength;
    std::uint16_t hostLength;
    std::uint16_t deviceIdLength;
    std::uint16_t tokenLength;
    std::uint16_t caLength;
    std::uint16_t port;
    char wifiSsid[33];
    char wifiPassword[65];
    char host[254];
    char deviceId[65];
    char deviceToken[65];
    char rootCaPem[4097];
    std::uint32_t checksum;
};

enum class SlotStatus { Valid, Missing, Corrupt, Unsupported };

struct SlotValue {
    SlotStatus status = SlotStatus::Missing;
    std::uint32_t generation = 0;
    core::DeviceConnectionConfig config;
};

std::uint32_t crc32(const std::uint8_t* data, std::size_t size) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1U) ^ (0xEDB88320U & mask);
        }
    }
    return ~crc;
}

std::uint32_t recordChecksum(const StoredConnectionRecord& record) {
    return crc32(reinterpret_cast<const std::uint8_t*>(&record),
                 offsetof(StoredConnectionRecord, checksum));
}

bool encodeRecord(
    const core::DeviceConnectionConfig& config,
    std::uint32_t generation,
    StoredConnectionRecord& record) {
    if (!config.isValid() || generation == 0 ||
        config.wifiSsid.size() > 32 || config.wifiPassword.size() > 64 ||
        config.host.size() > 253 || config.deviceId.size() > 64 ||
        config.deviceToken.size() > 64 || config.rootCaPem.size() > 4096) {
        return false;
    }

    std::memset(&record, 0, sizeof(record));
    record.magic = kRecordMagic;
    record.schema = kRecordSchema;
    record.generation = generation;
    record.ssidLength = static_cast<std::uint16_t>(config.wifiSsid.size());
    record.wifiPasswordLength = static_cast<std::uint16_t>(config.wifiPassword.size());
    record.hostLength = static_cast<std::uint16_t>(config.host.size());
    record.deviceIdLength = static_cast<std::uint16_t>(config.deviceId.size());
    record.tokenLength = static_cast<std::uint16_t>(config.deviceToken.size());
    record.caLength = static_cast<std::uint16_t>(config.rootCaPem.size());
    record.port = config.port;

    std::memcpy(record.wifiSsid, config.wifiSsid.data(), config.wifiSsid.size());
    std::memcpy(record.wifiPassword, config.wifiPassword.data(), config.wifiPassword.size());
    std::memcpy(record.host, config.host.data(), config.host.size());
    std::memcpy(record.deviceId, config.deviceId.data(), config.deviceId.size());
    std::memcpy(record.deviceToken, config.deviceToken.data(), config.deviceToken.size());
    std::memcpy(record.rootCaPem, config.rootCaPem.data(), config.rootCaPem.size());
    record.checksum = recordChecksum(record);
    return true;
}

bool decodeRecord(
    const StoredConnectionRecord& record,
    core::DeviceConnectionConfig& config,
    SlotStatus& failure) {
    if (record.magic != kRecordMagic) {
        failure = SlotStatus::Corrupt;
        return false;
    }
    if (record.schema != kRecordSchema) {
        failure = SlotStatus::Unsupported;
        return false;
    }
    if (record.generation == 0 ||
        record.ssidLength > sizeof(record.wifiSsid) - 1 ||
        record.wifiPasswordLength > sizeof(record.wifiPassword) - 1 ||
        record.hostLength > sizeof(record.host) - 1 ||
        record.deviceIdLength > sizeof(record.deviceId) - 1 ||
        record.tokenLength > sizeof(record.deviceToken) - 1 ||
        record.caLength > sizeof(record.rootCaPem) - 1 ||
        record.checksum != recordChecksum(record)) {
        failure = SlotStatus::Corrupt;
        return false;
    }

    core::DeviceConnectionConfig candidate;
    candidate.wifiSsid.assign(record.wifiSsid, record.ssidLength);
    candidate.wifiPassword.assign(record.wifiPassword, record.wifiPasswordLength);
    candidate.host.assign(record.host, record.hostLength);
    candidate.port = record.port;
    candidate.deviceId.assign(record.deviceId, record.deviceIdLength);
    candidate.deviceToken.assign(record.deviceToken, record.tokenLength);
    candidate.rootCaPem.assign(record.rootCaPem, record.caLength);
    if (!candidate.isValid()) {
        failure = SlotStatus::Corrupt;
        return false;
    }
    config = candidate;
    failure = SlotStatus::Valid;
    return true;
}

SlotValue readSlot(Preferences& preferences, const char* key) {
    SlotValue slot;
    if (!preferences.isKey(key)) return slot;
    const std::size_t length = preferences.getBytesLength(key);
    if (length != sizeof(StoredConnectionRecord)) {
        slot.status = SlotStatus::Corrupt;
        return slot;
    }
    std::unique_ptr<StoredConnectionRecord> record(new (std::nothrow) StoredConnectionRecord{});
    if (!record) {
        slot.status = SlotStatus::Corrupt;
        return slot;
    }
    if (preferences.getBytes(key, record.get(), sizeof(*record)) != sizeof(*record)) {
        slot.status = SlotStatus::Corrupt;
        return slot;
    }
    decodeRecord(*record, slot.config, slot.status);
    if (slot.status == SlotStatus::Valid) slot.generation = record->generation;
    return slot;
}

bool sameConfig(
    const core::DeviceConnectionConfig& left,
    const core::DeviceConnectionConfig& right) {
    return left.wifiSsid == right.wifiSsid &&
        left.wifiPassword == right.wifiPassword &&
        left.host == right.host && left.port == right.port &&
        left.deviceId == right.deviceId &&
        left.deviceToken == right.deviceToken &&
        left.rootCaPem == right.rootCaPem;
}

}  // namespace

bool Esp32EncryptedNvsDeviceConnectionStore::protectedNvsReady() const {
    // NVS encryption alone is insufficient if its key partition is not itself
    // protected by hardware Flash Encryption. Never enable either feature here.
#if defined(CONFIG_NVS_ENCRYPTION) && CONFIG_NVS_ENCRYPTION
    if (!esp_flash_encryption_enabled() ||
        !esp_flash_encryption_cfg_verify_release_mode()) return false;
    return esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA,
        ESP_PARTITION_SUBTYPE_DATA_NVS_KEYS,
        nullptr) != nullptr;
#else
    // The ordinary esp32dev environment intentionally has NVS encryption off.
    return false;
#endif
}

core::ConnectionStorageStatus Esp32EncryptedNvsDeviceConnectionStore::load(
    core::DeviceConnectionConfig& config) {
    if (!protectedNvsReady()) return core::ConnectionStorageStatus::IoFailure;

    Preferences preferences;
    if (!preferences.begin(kNamespace, true)) return core::ConnectionStorageStatus::IoFailure;
    const SlotValue zero = readSlot(preferences, kSlotZero);
    const SlotValue one = readSlot(preferences, kSlotOne);
    preferences.end();

    const bool zeroValid = zero.status == SlotStatus::Valid;
    const bool oneValid = one.status == SlotStatus::Valid;
    if (!zeroValid && !oneValid) {
        if (zero.status == SlotStatus::Missing && one.status == SlotStatus::Missing)
            return core::ConnectionStorageStatus::NotProvisioned;
        if (zero.status == SlotStatus::Unsupported || one.status == SlotStatus::Unsupported)
            return core::ConnectionStorageStatus::UnsupportedSchema;
        return core::ConnectionStorageStatus::IntegrityFailure;
    }

    const SlotValue& selected = (!oneValid ||
        (zeroValid && zero.generation >= one.generation)) ? zero : one;
    config = selected.config;
    return core::ConnectionStorageStatus::ProtectedReady;
}

core::ConnectionStorageStatus Esp32EncryptedNvsDeviceConnectionStore::save(
    const core::DeviceConnectionConfig& config) {
    if (!protectedNvsReady()) return core::ConnectionStorageStatus::IoFailure;
    if (!config.isValid()) return core::ConnectionStorageStatus::UnsupportedSchema;

    Preferences preferences;
    if (!preferences.begin(kNamespace, false)) return core::ConnectionStorageStatus::IoFailure;
    const SlotValue zero = readSlot(preferences, kSlotZero);
    const SlotValue one = readSlot(preferences, kSlotOne);
    const bool zeroValid = zero.status == SlotStatus::Valid;
    const bool oneValid = one.status == SlotStatus::Valid;

    std::uint32_t currentGeneration = 0;
    int activeSlot = -1;
    if (zeroValid && (!oneValid || zero.generation >= one.generation)) {
        currentGeneration = zero.generation;
        activeSlot = 0;
    } else if (oneValid) {
        currentGeneration = one.generation;
        activeSlot = 1;
    } else if (zero.status != SlotStatus::Missing || one.status != SlotStatus::Missing) {
        preferences.end();
        return (zero.status == SlotStatus::Unsupported || one.status == SlotStatus::Unsupported)
            ? core::ConnectionStorageStatus::UnsupportedSchema
            : core::ConnectionStorageStatus::IntegrityFailure;
    }

    if (currentGeneration == std::numeric_limits<std::uint32_t>::max()) {
        preferences.end();
        return core::ConnectionStorageStatus::IoFailure;
    }
    const std::uint32_t nextGeneration = currentGeneration + 1;
    const int targetSlot = activeSlot == 0 ? 1 : 0;
    const char* targetKey = targetSlot == 0 ? kSlotZero : kSlotOne;
    std::unique_ptr<StoredConnectionRecord> candidate(new (std::nothrow) StoredConnectionRecord{});
    if (!candidate || !encodeRecord(config, nextGeneration, *candidate)) {
        preferences.end();
        return core::ConnectionStorageStatus::UnsupportedSchema;
    }

    const std::size_t written = preferences.putBytes(targetKey, candidate.get(), sizeof(*candidate));
    std::unique_ptr<StoredConnectionRecord> readback(new (std::nothrow) StoredConnectionRecord{});
    const std::size_t read = written == sizeof(*candidate) && readback
        ? preferences.getBytes(targetKey, readback.get(), sizeof(*readback)) : 0;
    preferences.end();
    if (written != sizeof(*candidate) || !readback || read != sizeof(*readback) ||
        std::memcmp(candidate.get(), readback.get(), sizeof(*candidate)) != 0) {
        return core::ConnectionStorageStatus::IoFailure;
    }

    core::DeviceConnectionConfig verified;
    SlotStatus decodeStatus = SlotStatus::Corrupt;
    if (!decodeRecord(*readback, verified, decodeStatus) ||
        !sameConfig(config, verified)) {
        return core::ConnectionStorageStatus::IntegrityFailure;
    }
    return core::ConnectionStorageStatus::ProtectedReady;
}

}  // namespace platform
}  // namespace smart_heart
