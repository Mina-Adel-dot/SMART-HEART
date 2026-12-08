#include "smart_heart/message.hpp"

#include <cctype>

namespace smart_heart {
namespace core {
namespace {

bool isHex(char value) {
    return std::isxdigit(static_cast<unsigned char>(value)) != 0;
}

bool isDigits(const std::string& value, std::size_t start, std::size_t count) {
    if (start + count > value.size()) return false;
    for (std::size_t i = start; i < start + count; ++i) {
        if (std::isdigit(static_cast<unsigned char>(value[i])) == 0) return false;
    }
    return true;
}

bool isDeliveryStateValid(DeliveryState state) {
    return state == DeliveryState::Pending ||
           state == DeliveryState::Delivered ||
           state == DeliveryState::Read;
}

}  // namespace

bool isValidUuid(const std::string& value) {
    if (value.size() != 36) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (value[i] != '-') return false;
        } else if (!isHex(value[i])) {
            return false;
        }
    }
    return true;
}

bool isValidDeviceId(const std::string& value) {
    if (value.empty() || value.size() > 64) return false;
    for (char character : value) {
        const unsigned char c = static_cast<unsigned char>(character);
        if (!(std::isalnum(c) || character == '_' || character == '-')) return false;
    }
    return true;
}

bool isValidIso8601Timestamp(const std::string& value) {
    // Accept RFC 3339-style timestamps with UTC Z or an explicit +/-HH:MM offset.
    if (value.size() < 20) return false;
    if (value[4] != '-' || value[7] != '-' || value[10] != 'T' ||
        value[13] != ':' || value[16] != ':') return false;
    if (!isDigits(value, 0, 4) || !isDigits(value, 5, 2) ||
        !isDigits(value, 8, 2) || !isDigits(value, 11, 2) ||
        !isDigits(value, 14, 2) || !isDigits(value, 17, 2)) return false;

    const int year = std::stoi(value.substr(0, 4));
    const int month = std::stoi(value.substr(5, 2));
    const int day = std::stoi(value.substr(8, 2));
    const int hour = std::stoi(value.substr(11, 2));
    const int minute = std::stoi(value.substr(14, 2));
    const int second = std::stoi(value.substr(17, 2));
    if (month < 1 || month > 12 || hour > 23 || minute > 59 || second > 60) return false;

    const bool leapYear = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
    const int daysInMonth[] = {31, leapYear ? 29 : 28, 31, 30, 31, 30,
                               31, 31, 30, 31, 30, 31};
    if (day < 1 || day > daysInMonth[month - 1]) return false;

    std::size_t suffix = 19;
    if (suffix < value.size() && value[suffix] == '.') {
        ++suffix;
        const std::size_t fractionStart = suffix;
        while (suffix < value.size() &&
               std::isdigit(static_cast<unsigned char>(value[suffix])) != 0) ++suffix;
        if (suffix == fractionStart) return false;
    }

    if (suffix + 1 == value.size() && value[suffix] == 'Z') return true;
    if (suffix + 6 == value.size() &&
        (value[suffix] == '+' || value[suffix] == '-') &&
        isDigits(value, suffix + 1, 2) && value[suffix + 3] == ':' &&
        isDigits(value, suffix + 4, 2)) {
        const int offsetHour = std::stoi(value.substr(suffix + 1, 2));
        const int offsetMinute = std::stoi(value.substr(suffix + 4, 2));
        return offsetHour <= 23 && offsetMinute <= 59;
    }
    return false;
}

MessageValidationResult validateMessage(const Message& message) {
    if (message.schemaVersion != 1) return {MessageValidationError::UnsupportedSchemaVersion};
    if (!isValidUuid(message.eventId)) return {MessageValidationError::InvalidEventId};
    if (!isValidDeviceId(message.deviceId)) return {MessageValidationError::InvalidDeviceId};
    if (!isValidUuid(message.messageId)) return {MessageValidationError::InvalidMessageId};
    if (!isValidIso8601Timestamp(message.createdAt)) return {MessageValidationError::InvalidCreatedAt};
    if (message.sender.size() > 80) return {MessageValidationError::SenderTooLong};
    if (message.content.empty()) return {MessageValidationError::EmptyContent};
    if (message.content.size() > 2000) return {MessageValidationError::ContentTooLong};
    if (!isDeliveryStateValid(message.delivery)) return {MessageValidationError::InvalidDeliveryState};
    return {MessageValidationError::None};
}

}  // namespace core
}  // namespace smart_heart
