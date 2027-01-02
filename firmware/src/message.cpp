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

int parseDigits(const std::string& value, std::size_t start, std::size_t count) {
    int parsed = 0;
    for (std::size_t i = start; i < start + count; ++i) {
        parsed = parsed * 10 + (value[i] - '0');
    }
    return parsed;
}

bool countUtf8CodePoints(const std::string& value, std::size_t& count) {
    count = 0;
    for (std::size_t i = 0; i < value.size();) {
        const unsigned char lead = static_cast<unsigned char>(value[i]);
        std::size_t width = 0;
        if (lead <= 0x7F) width = 1;
        else if (lead >= 0xC2 && lead <= 0xDF) width = 2;
        else if (lead >= 0xE0 && lead <= 0xEF) width = 3;
        else if (lead >= 0xF0 && lead <= 0xF4) width = 4;
        else return false;
        if (i + width > value.size()) return false;
        for (std::size_t j = 1; j < width; ++j) {
            const unsigned char continuation = static_cast<unsigned char>(value[i + j]);
            if (continuation < 0x80 || continuation > 0xBF) return false;
        }
        if (width == 3) {
            const unsigned char second = static_cast<unsigned char>(value[i + 1]);
            if ((lead == 0xE0 && second < 0xA0) || (lead == 0xED && second > 0x9F)) return false;
        }
        if (width == 4) {
            const unsigned char second = static_cast<unsigned char>(value[i + 1]);
            if ((lead == 0xF0 && second < 0x90) || (lead == 0xF4 && second > 0x8F)) return false;
        }
        i += width;
        ++count;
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

bool isValidSha256(const std::string& value) {
    if (value.size() != 64) return false;
    for (char c : value) {
        if (!isHex(c)) return false;
    }
    return true;
}

void appendUnsigned(std::string& output, std::uint32_t value) {
    char digits[10];
    std::size_t count = 0;
    do {
        digits[count++] = static_cast<char>('0' + (value % 10U));
        value /= 10U;
    } while (value != 0U);
    while (count > 0) {
        output.push_back(digits[--count]);
    }
}

bool isValidDeviceId(const std::string& value) {
    if (value.empty() || value.size() > 64) return false;
    for (char character : value) {
        const unsigned char c = static_cast<unsigned char>(character);
        const bool asciiAlphaNumeric = (c >= 'A' && c <= 'Z') ||
                                       (c >= 'a' && c <= 'z') ||
                                       (c >= '0' && c <= '9');
        if (!(asciiAlphaNumeric || character == '_' || character == '-')) return false;
    }
    return true;
}

bool isValidIso8601Timestamp(const std::string& value) {
    if (value.size() < 20 || value[4] != '-' || value[7] != '-' ||
        value[10] != 'T' || value[13] != ':' || value[16] != ':') return false;
    if (!isDigits(value, 0, 4) || !isDigits(value, 5, 2) ||
        !isDigits(value, 8, 2) || !isDigits(value, 11, 2) ||
        !isDigits(value, 14, 2) || !isDigits(value, 17, 2)) return false;

    const int year = parseDigits(value, 0, 4);
    const int month = parseDigits(value, 5, 2);
    const int day = parseDigits(value, 8, 2);
    const int hour = parseDigits(value, 11, 2);
    const int minute = parseDigits(value, 14, 2);
    const int second = parseDigits(value, 17, 2);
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
        const int offsetHour = parseDigits(value, suffix + 1, 2);
        const int offsetMinute = parseDigits(value, suffix + 4, 2);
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

    std::size_t senderLength = 0;
    std::size_t contentLength = 0;
    if (!countUtf8CodePoints(message.sender, senderLength) ||
        !countUtf8CodePoints(message.content, contentLength)) {
        return {MessageValidationError::InvalidUtf8};
    }
    if (senderLength > 80) return {MessageValidationError::SenderTooLong};
    if (message.content.empty()) return {MessageValidationError::EmptyContent};
    if (contentLength > 2000) return {MessageValidationError::ContentTooLong};
    if (!isDeliveryStateValid(message.delivery)) return {MessageValidationError::InvalidDeliveryState};
    return {MessageValidationError::None};
}

}  // namespace core
}  // namespace smart_heart
