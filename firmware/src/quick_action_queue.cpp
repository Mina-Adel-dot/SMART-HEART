#include "smart_heart/quick_action_queue.hpp"

#include "smart_heart/message.hpp"

#include <cstdint>
#include <limits>

namespace smart_heart {
namespace core {
namespace {

const std::uint8_t kMagic[] = {'S', 'H', 'Q', 'A'};
const std::uint8_t kFormatVersion = 1;
const std::size_t kMinimumEncodedSize = 10;
const std::size_t kMaximumEncodedSize = 8192;

bool isAllowedQuickAction(const std::string& value) {
    return value == "thinking_of_you" ||
           value == "miss_you" ||
           value == "thank_you" ||
           value == "good_night" ||
           value == "send_message";
}

void appendU16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
}

void appendU32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
}

bool readU16(const std::vector<std::uint8_t>& bytes, std::size_t& offset,
             std::uint16_t& value, std::size_t limit) {
    if (offset > limit || limit - offset < 2) return false;
    value = static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(bytes[offset]) << 8) | bytes[offset + 1]);
    offset += 2;
    return true;
}

bool readU32(const std::vector<std::uint8_t>& bytes, std::size_t& offset,
             std::uint32_t& value, std::size_t limit) {
    if (offset > limit || limit - offset < 4) return false;
    value = (static_cast<std::uint32_t>(bytes[offset]) << 24) |
            (static_cast<std::uint32_t>(bytes[offset + 1]) << 16) |
            (static_cast<std::uint32_t>(bytes[offset + 2]) << 8) |
            static_cast<std::uint32_t>(bytes[offset + 3]);
    offset += 4;
    return true;
}

std::uint32_t crc32(const std::vector<std::uint8_t>& bytes, std::size_t length) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (std::size_t i = 0; i < length; ++i) {
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }
    return ~crc;
}

void appendString(std::vector<std::uint8_t>& out, const std::string& value) {
    appendU16(out, static_cast<std::uint16_t>(value.size()));
    out.insert(out.end(), value.begin(), value.end());
}

bool readString(const std::vector<std::uint8_t>& bytes, std::size_t& offset,
                std::string& value, std::size_t maxLength, std::size_t limit) {
    std::uint16_t length = 0;
    if (!readU16(bytes, offset, length, limit) || length > maxLength ||
        offset > limit || limit - offset < length) {
        return false;
    }
    value.assign(bytes.begin() + static_cast<std::ptrdiff_t>(offset),
                 bytes.begin() + static_cast<std::ptrdiff_t>(offset + length));
    offset += length;
    return true;
}

bool encodeEvents(const std::vector<QuickActionEvent>& events,
                  std::vector<std::uint8_t>& bytes) {
    if (events.size() > kMaximumPendingQuickActions) return false;
    bytes.assign(kMagic, kMagic + sizeof(kMagic));
    bytes.push_back(kFormatVersion);
    bytes.push_back(static_cast<std::uint8_t>(events.size()));

    for (const QuickActionEvent& event : events) {
        if (!isValidQuickActionEvent(event)) return false;
        appendString(bytes, event.eventId);
        appendString(bytes, event.deviceId);
        appendString(bytes, event.quickActionId);
        appendU32(bytes, event.catalogVersion);
        appendString(bytes, event.createdAt);
        if (bytes.size() > kMaximumEncodedSize - 4) return false;
    }

    appendU32(bytes, crc32(bytes, bytes.size()));
    return bytes.size() <= kMaximumEncodedSize;
}

bool decodeEvents(const std::vector<std::uint8_t>& bytes,
                  std::vector<QuickActionEvent>& events) {
    if (bytes.size() < kMinimumEncodedSize || bytes.size() > kMaximumEncodedSize) {
        return false;
    }
    for (std::size_t i = 0; i < sizeof(kMagic); ++i) {
        if (bytes[i] != kMagic[i]) return false;
    }
    if (bytes[4] != kFormatVersion) return false;

    const std::size_t payloadEnd = bytes.size() - 4;
    std::size_t checksumOffset = payloadEnd;
    std::uint32_t expectedChecksum = 0;
    if (!readU32(bytes, checksumOffset, expectedChecksum, bytes.size()) ||
        crc32(bytes, payloadEnd) != expectedChecksum) {
        return false;
    }

    const std::size_t count = bytes[5];
    if (count > kMaximumPendingQuickActions) return false;

    std::vector<QuickActionEvent> decoded;
    decoded.reserve(count);
    std::size_t offset = 6;
    for (std::size_t i = 0; i < count; ++i) {
        QuickActionEvent event;
        std::uint32_t catalogVersion = 0;
        if (!readString(bytes, offset, event.eventId, 36, payloadEnd) ||
            !readString(bytes, offset, event.deviceId, 64, payloadEnd) ||
            !readString(bytes, offset, event.quickActionId, 32, payloadEnd) ||
            !readU32(bytes, offset, catalogVersion, payloadEnd) ||
            !readString(bytes, offset, event.createdAt, 40, payloadEnd)) {
            return false;
        }
        event.catalogVersion = catalogVersion;
        if (!isValidQuickActionEvent(event)) return false;
        for (const QuickActionEvent& previous : decoded) {
            if (previous.eventId == event.eventId) return false;
        }
        decoded.push_back(event);
    }

    if (offset != payloadEnd) return false;
    events.swap(decoded);
    return true;
}

}  // namespace

bool isValidQuickActionEvent(const QuickActionEvent& event) {
    return isValidUuid(event.eventId) &&
           isValidDeviceId(event.deviceId) &&
           isAllowedQuickAction(event.quickActionId) &&
           event.catalogVersion == kQuickActionCatalogVersion &&
           isValidIso8601Timestamp(event.createdAt);
}

bool encodeQuickActionFrame(const QuickActionEvent& event, std::string& output) {
    if (!isValidQuickActionEvent(event)) {
        output.clear();
        return false;
    }
    // All interpolated fields are strictly validated ASCII tokens/timestamps;
    // no user-authored text is accepted in this protocol frame.
    output = "{\\"type\\":\\"device.quick_action\\",\\"payload\\":{" 
             "\\"schemaVersion\\":1,"
             "\\"eventId\\":\\"" + event.eventId + "\\","
             "\\"deviceId\\":\\"" + event.deviceId + "\\","
             "\\"quickActionId\\":\\"" + event.quickActionId + "\\","
             "\\"catalogVersion\\":" + std::to_string(event.catalogVersion) + ","
             "\\"createdAt\\":\\"" + event.createdAt + "\\""
             "}}";
    return true;
}

QuickActionQueue::QuickActionQueue(IArchiveStorage& storage, std::size_t capacity)
    : storage_(storage),
      capacity_(capacity == 0 ? 1 :
          (capacity > kMaximumPendingQuickActions
              ? kMaximumPendingQuickActions : capacity)),
      loaded_(false) {}

QuickActionQueueStatus QuickActionQueue::load() {
    std::vector<std::uint8_t> bytes;
    const StorageStatus status = storage_.read(bytes);
    if (status == StorageStatus::NotFound) {
        events_.clear();
        loaded_ = true;
        return QuickActionQueueStatus::Ok;
    }
    if (status != StorageStatus::Ok) return QuickActionQueueStatus::StorageError;

    std::vector<QuickActionEvent> decoded;
    if (!decodeEvents(bytes, decoded) || decoded.size() > capacity_) {
        return QuickActionQueueStatus::CorruptData;
    }
    events_.swap(decoded);
    loaded_ = true;
    return QuickActionQueueStatus::Ok;
}

QuickActionQueueStatus QuickActionQueue::enqueue(const QuickActionEvent& event) {
    if (!loaded_) return QuickActionQueueStatus::NotLoaded;
    if (!isValidQuickActionEvent(event)) return QuickActionQueueStatus::InvalidEvent;
    for (const QuickActionEvent& queued : events_) {
        if (queued.eventId == event.eventId) return QuickActionQueueStatus::Duplicate;
    }
    if (events_.size() >= capacity_) return QuickActionQueueStatus::Full;

    events_.push_back(event);
    const QuickActionQueueStatus status = persist();
    if (status != QuickActionQueueStatus::Ok) events_.pop_back();
    return status;
}

QuickActionQueueStatus QuickActionQueue::acknowledge(const std::string& eventId) {
    if (!loaded_) return QuickActionQueueStatus::NotLoaded;
    for (std::size_t i = 0; i < events_.size(); ++i) {
        if (events_[i].eventId != eventId) continue;
        const QuickActionEvent removed = events_[i];
        events_.erase(events_.begin() + static_cast<std::ptrdiff_t>(i));
        const QuickActionQueueStatus status = persist();
        if (status != QuickActionQueueStatus::Ok) {
            events_.insert(events_.begin() + static_cast<std::ptrdiff_t>(i), removed);
        }
        return status;
    }
    return QuickActionQueueStatus::Duplicate;
}

bool QuickActionQueue::peek(QuickActionEvent& event) const {
    if (!loaded_ || events_.empty()) return false;
    event = events_.front();
    return true;
}

std::size_t QuickActionQueue::size() const { return events_.size(); }
std::size_t QuickActionQueue::capacity() const { return capacity_; }
bool QuickActionQueue::isLoaded() const { return loaded_; }

QuickActionQueueStatus QuickActionQueue::persist() {
    std::vector<std::uint8_t> bytes;
    if (!encodeEvents(events_, bytes)) return QuickActionQueueStatus::InvalidEvent;
    return storage_.write(bytes) == StorageStatus::Ok
        ? QuickActionQueueStatus::Ok : QuickActionQueueStatus::StorageError;
}

}  // namespace core
}  // namespace smart_heart
