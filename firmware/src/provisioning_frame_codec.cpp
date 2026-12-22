#include "smart_heart/provisioning_frame_codec.hpp"

#include <cstring>
#include <string>

namespace smart_heart {
namespace core {
namespace {

const std::uint8_t kMagic[4] = {'S', 'H', 'P', 'R'};
const std::uint8_t kProtocolVersion = 1;
const std::uint8_t kProvisionMessageType = 1;
const std::uint16_t kRecordSchemaVersion = 1;
const std::size_t kHeaderSize = 8;
const std::size_t kChecksumSize = 4;

enum FieldTag : std::uint8_t {
    SchemaVersion = 1,
    WifiSsid = 2,
    WifiPassword = 3,
    Host = 4,
    Port = 5,
    DeviceId = 6,
    DeviceToken = 7,
    RootCaPem = 8
};

void appendU16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

std::uint16_t readU16(const std::uint8_t* data) {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(data[0]) << 8) |
        static_cast<std::uint16_t>(data[1]));
}

void appendU32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

std::uint32_t readU32(const std::uint8_t* data) {
    return (static_cast<std::uint32_t>(data[0]) << 24) |
           (static_cast<std::uint32_t>(data[1]) << 16) |
           (static_cast<std::uint32_t>(data[2]) << 8) |
           static_cast<std::uint32_t>(data[3]);
}

std::uint32_t crc32(const std::uint8_t* data, std::size_t size) {
    std::uint32_t crc = 0xFFFFFFFFUL;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned int bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320UL & mask);
        }
    }
    return ~crc;
}

void appendField(
    std::vector<std::uint8_t>& payload,
    std::uint8_t tag,
    const std::uint8_t* data,
    std::size_t size) {
    payload.push_back(tag);
    appendU16(payload, static_cast<std::uint16_t>(size));
    payload.insert(payload.end(), data, data + size);
}

void appendStringField(
    std::vector<std::uint8_t>& payload,
    std::uint8_t tag,
    const std::string& value) {
    appendField(payload, tag,
        reinterpret_cast<const std::uint8_t*>(value.data()), value.size());
}

bool readString(
    const std::uint8_t* data,
    std::size_t size,
    std::string& value) {
    if (size == 0) return false;
    value.assign(reinterpret_cast<const char*>(data), size);
    return true;
}

}  // namespace

ProvisioningFrameStatus ProvisioningFrameCodec::encode(
    const DeviceConnectionConfig& config,
    std::vector<std::uint8_t>& frame) {
    if (!config.isValid()) return ProvisioningFrameStatus::InvalidConfiguration;

    std::vector<std::uint8_t> payload;
    const std::uint8_t schema[2] = {
        static_cast<std::uint8_t>((kRecordSchemaVersion >> 8) & 0xFFU),
        static_cast<std::uint8_t>(kRecordSchemaVersion & 0xFFU)
    };
    appendField(payload, SchemaVersion, schema, sizeof(schema));
    appendStringField(payload, WifiSsid, config.wifiSsid);
    appendStringField(payload, WifiPassword, config.wifiPassword);
    appendStringField(payload, Host, config.host);

    const std::uint8_t port[2] = {
        static_cast<std::uint8_t>((config.port >> 8) & 0xFFU),
        static_cast<std::uint8_t>(config.port & 0xFFU)
    };
    appendField(payload, Port, port, sizeof(port));
    appendStringField(payload, DeviceId, config.deviceId);
    appendStringField(payload, DeviceToken, config.deviceToken);
    appendStringField(payload, RootCaPem, config.rootCaPem);

    if (payload.size() > kMaximumPayloadBytes) {
        return ProvisioningFrameStatus::TooLarge;
    }

    std::vector<std::uint8_t> candidate;
    candidate.reserve(kHeaderSize + payload.size() + kChecksumSize);
    candidate.insert(candidate.end(), kMagic, kMagic + sizeof(kMagic));
    candidate.push_back(kProtocolVersion);
    candidate.push_back(kProvisionMessageType);
    appendU16(candidate, static_cast<std::uint16_t>(payload.size()));
    candidate.insert(candidate.end(), payload.begin(), payload.end());
    appendU32(candidate, crc32(candidate.data(), candidate.size()));

    if (candidate.size() > kMaximumFrameBytes) {
        return ProvisioningFrameStatus::TooLarge;
    }
    frame.swap(candidate);
    return ProvisioningFrameStatus::Ok;
}

ProvisioningFrameStatus ProvisioningFrameCodec::decode(
    const std::uint8_t* frame,
    std::size_t frameSize,
    DeviceConnectionConfig& config) {
    if (frame == nullptr || frameSize == 0) {
        return ProvisioningFrameStatus::InvalidArgument;
    }
    if (frameSize > kMaximumFrameBytes) return ProvisioningFrameStatus::TooLarge;
    if (frameSize < kHeaderSize + kChecksumSize) {
        return ProvisioningFrameStatus::InvalidLength;
    }
    if (std::memcmp(frame, kMagic, sizeof(kMagic)) != 0) {
        return ProvisioningFrameStatus::InvalidMagic;
    }
    if (frame[4] != kProtocolVersion || frame[5] != kProvisionMessageType) {
        return ProvisioningFrameStatus::UnsupportedVersion;
    }

    const std::size_t payloadSize = readU16(frame + 6);
    if (payloadSize > kMaximumPayloadBytes ||
        frameSize != kHeaderSize + payloadSize + kChecksumSize) {
        return ProvisioningFrameStatus::InvalidLength;
    }

    const std::uint32_t expectedCrc = readU32(frame + frameSize - kChecksumSize);
    if (crc32(frame, frameSize - kChecksumSize) != expectedCrc) {
        return ProvisioningFrameStatus::ChecksumMismatch;
    }

    DeviceConnectionConfig candidate;
    bool seen[9] = {};
    std::size_t cursor = kHeaderSize;
    const std::size_t payloadEnd = kHeaderSize + payloadSize;
    while (cursor < payloadEnd) {
        if (payloadEnd - cursor < 3) return ProvisioningFrameStatus::InvalidPayload;
        const std::uint8_t tag = frame[cursor++];
        const std::size_t length = readU16(frame + cursor);
        cursor += 2;
        if (length > payloadEnd - cursor || tag < SchemaVersion || tag > RootCaPem ||
            seen[tag]) {
            return ProvisioningFrameStatus::InvalidPayload;
        }
        seen[tag] = true;
        const std::uint8_t* value = frame + cursor;

        switch (tag) {
            case SchemaVersion:
                if (length != 2 || readU16(value) != kRecordSchemaVersion) {
                    return ProvisioningFrameStatus::InvalidPayload;
                }
                break;
            case WifiSsid:
                if (!readString(value, length, candidate.wifiSsid))
                    return ProvisioningFrameStatus::InvalidPayload;
                break;
            case WifiPassword:
                if (!readString(value, length, candidate.wifiPassword))
                    return ProvisioningFrameStatus::InvalidPayload;
                break;
            case Host:
                if (!readString(value, length, candidate.host))
                    return ProvisioningFrameStatus::InvalidPayload;
                break;
            case Port:
                if (length != 2) return ProvisioningFrameStatus::InvalidPayload;
                candidate.port = readU16(value);
                break;
            case DeviceId:
                if (!readString(value, length, candidate.deviceId))
                    return ProvisioningFrameStatus::InvalidPayload;
                break;
            case DeviceToken:
                if (!readString(value, length, candidate.deviceToken))
                    return ProvisioningFrameStatus::InvalidPayload;
                break;
            case RootCaPem:
                if (!readString(value, length, candidate.rootCaPem))
                    return ProvisioningFrameStatus::InvalidPayload;
                break;
            default:
                return ProvisioningFrameStatus::InvalidPayload;
        }
        cursor += length;
    }

    for (std::size_t tag = SchemaVersion; tag <= RootCaPem; ++tag) {
        if (!seen[tag]) return ProvisioningFrameStatus::InvalidPayload;
    }
    if (!candidate.isValid()) return ProvisioningFrameStatus::InvalidConfiguration;

    config = candidate;
    return ProvisioningFrameStatus::Ok;
}

}  // namespace core
}  // namespace smart_heart
