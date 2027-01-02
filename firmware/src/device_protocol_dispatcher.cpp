#include "smart_heart/device_protocol_dispatcher.hpp"

#include "smart_heart/message.hpp"

#include <cstdint>
#include <limits>
#include <vector>

namespace smart_heart {
namespace core {
namespace {

const std::size_t kMaximumFrameBytes = 8192;
const std::size_t kMaximumJsonNodes = 160;
const unsigned int kMaximumJsonDepth = 8;

enum class JsonType { Object, Array, String, Number, Boolean, Null };

const std::size_t kInvalidJsonNode = std::numeric_limits<std::size_t>::max();

struct JsonNode {
    JsonType type = JsonType::Null;
    std::string key;
    std::string value;
    bool booleanValue = false;
    std::size_t firstChild = kInvalidJsonNode;
    std::size_t lastChild = kInvalidJsonNode;
    std::size_t nextSibling = kInvalidJsonNode;
    std::size_t childCount = 0;
};

class BoundedJsonParser {
public:
    explicit BoundedJsonParser(const std::string& input)
        : input_(input), offset_(0), failed_(false) {}

    bool parse(std::vector<JsonNode>& nodes, std::size_t& root) {
        nodes_.clear();
        offset_ = 0;
        failed_ = false;
        skipWhitespace();
        root = parseValue("", 0);
        skipWhitespace();
        if (failed_ || root == kInvalidNode || offset_ != input_.size()) return false;
        nodes.swap(nodes_);
        return true;
    }

private:
    static const std::size_t kInvalidNode = std::numeric_limits<std::size_t>::max();

    const std::string& input_;
    std::size_t offset_;
    bool failed_;
    std::vector<JsonNode> nodes_;

    void skipWhitespace() {
        while (offset_ < input_.size() &&
               (input_[offset_] == ' ' || input_[offset_] == '\n' ||
                input_[offset_] == '\r' || input_[offset_] == '\t')) ++offset_;
    }

    std::size_t addNode(const JsonNode& node) {
        if (nodes_.size() >= kMaximumJsonNodes) {
            failed_ = true;
            return kInvalidNode;
        }
        nodes_.push_back(node);
        return nodes_.size() - 1;
    }

    bool consume(char expected) {
        if (offset_ >= input_.size() || input_[offset_] != expected) return false;
        ++offset_;
        return true;
    }

    static int hexValue(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    bool readHex4(std::uint32_t& value) {
        if (input_.size() - offset_ < 4) return false;
        value = 0;
        for (int i = 0; i < 4; ++i) {
            const int digit = hexValue(input_[offset_++]);
            if (digit < 0) return false;
            value = (value << 4) | static_cast<std::uint32_t>(digit);
        }
        return true;
    }

    static void appendUtf8(std::uint32_t cp, std::string& output) {
        if (cp <= 0x7F) {
            output.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            output.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            output.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            output.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            output.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            output.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            output.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            output.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            output.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            output.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parseString(std::string& output) {
        if (!consume('"')) return false;
        output.clear();
        while (offset_ < input_.size()) {
            const unsigned char c = static_cast<unsigned char>(input_[offset_++]);
            if (c == '"') return true;
            if (c < 0x20) return false;
            if (c != '\\') {
                output.push_back(static_cast<char>(c));
                continue;
            }
            if (offset_ >= input_.size()) return false;
            const char escaped = input_[offset_++];
            switch (escaped) {
                case '"': output.push_back('"'); break;
                case '\\': output.push_back('\\'); break;
                case '/': output.push_back('/'); break;
                case 'b': output.push_back('\b'); break;
                case 'f': output.push_back('\f'); break;
                case 'n': output.push_back('\n'); break;
                case 'r': output.push_back('\r'); break;
                case 't': output.push_back('\t'); break;
                case 'u': {
                    std::uint32_t cp = 0;
                    if (!readHex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (input_.size() - offset_ < 6 ||
                            input_[offset_] != '\\' || input_[offset_ + 1] != 'u') return false;
                        offset_ += 2;
                        std::uint32_t low = 0;
                        if (!readHex4(low) || low < 0xDC00 || low > 0xDFFF) return false;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        return false;
                    }
                    appendUtf8(cp, output);
                    break;
                }
                default: return false;
            }
        }
        return false;
    }

    std::size_t parseValue(const std::string& key, unsigned int depth) {
        if (depth > kMaximumJsonDepth || offset_ >= input_.size()) {
            failed_ = true;
            return kInvalidNode;
        }
        skipWhitespace();
        if (offset_ >= input_.size()) {
            failed_ = true;
            return kInvalidNode;
        }

        JsonNode node;
        node.key = key;
        const char first = input_[offset_];
        if (first == '{' || first == '[') {
            node.type = first == '{' ? JsonType::Object : JsonType::Array;
            const std::size_t index = addNode(node);
            if (index == kInvalidNode) return index;
            ++offset_;
            skipWhitespace();
            const char closing = first == '{' ? '}' : ']';
            if (consume(closing)) return index;
            while (!failed_) {
                std::string childKey;
                if (first == '{') {
                    if (offset_ >= input_.size() || !parseString(childKey)) {
                        failed_ = true;
                        break;
                    }
                    skipWhitespace();
                    if (!consume(':')) {
                        failed_ = true;
                        break;
                    }
                }
                const std::size_t child = parseValue(childKey, depth + 1);
                if (child == kInvalidNode) break;
                if (first == '{') {
                    for (std::size_t previous = nodes_[index].firstChild;
                         previous != kInvalidJsonNode;
                         previous = nodes_[previous].nextSibling) {
                        if (nodes_[previous].key == childKey) {
                            failed_ = true;
                            break;
                        }
                    }
                }
                if (failed_) break;
                if (nodes_[index].firstChild == kInvalidJsonNode) {
                    nodes_[index].firstChild = child;
                } else {
                    nodes_[nodes_[index].lastChild].nextSibling = child;
                }
                nodes_[index].lastChild = child;
                ++nodes_[index].childCount;
                skipWhitespace();
                if (consume(closing)) return index;
                if (!consume(',')) {
                    failed_ = true;
                    break;
                }
                skipWhitespace();
            }
            failed_ = true;
            return kInvalidNode;
        }

        if (first == '"') {
            node.type = JsonType::String;
            if (!parseString(node.value)) {
                failed_ = true;
                return kInvalidNode;
            }
            return addNode(node);
        }
        if (input_.compare(offset_, 4, "true") == 0) {
            offset_ += 4;
            node.type = JsonType::Boolean;
            node.booleanValue = true;
            return addNode(node);
        }
        if (input_.compare(offset_, 5, "false") == 0) {
            offset_ += 5;
            node.type = JsonType::Boolean;
            return addNode(node);
        }
        if (input_.compare(offset_, 4, "null") == 0) {
            offset_ += 4;
            node.type = JsonType::Null;
            return addNode(node);
        }

        const std::size_t start = offset_;
        if (input_[offset_] == '-') ++offset_;
        if (offset_ >= input_.size() || input_[offset_] < '0' || input_[offset_] > '9') {
            failed_ = true;
            return kInvalidNode;
        }
        if (input_[offset_] == '0') {
            ++offset_;
            if (offset_ < input_.size() && input_[offset_] >= '0' && input_[offset_] <= '9') {
                failed_ = true;
                return kInvalidNode;
            }
        } else {
            while (offset_ < input_.size() && input_[offset_] >= '0' && input_[offset_] <= '9') ++offset_;
        }
        if (offset_ < input_.size() &&
            (input_[offset_] == '.' || input_[offset_] == 'e' || input_[offset_] == 'E')) {
            failed_ = true;
            return kInvalidNode;
        }
        node.type = JsonType::Number;
        node.value = input_.substr(start, offset_ - start);
        return addNode(node);
    }
};

const JsonNode* member(const std::vector<JsonNode>& nodes, std::size_t object,
                       const char* key) {
    if (object >= nodes.size() || nodes[object].type != JsonType::Object) return nullptr;
    for (std::size_t child = nodes[object].firstChild;
         child != kInvalidJsonNode; child = nodes[child].nextSibling) {
        if (nodes[child].key == key) return &nodes[child];
    }
    return nullptr;
}

bool stringMember(const std::vector<JsonNode>& nodes, std::size_t object,
                  const char* key, std::string& output, bool required = true) {
    const JsonNode* value = member(nodes, object, key);
    if (!value) return !required;
    if (value->type != JsonType::String) return false;
    output = value->value;
    return true;
}

bool integerMember(const std::vector<JsonNode>& nodes, std::size_t object,
                   const char* key, std::uint32_t& output) {
    const JsonNode* value = member(nodes, object, key);
    if (!value || value->type != JsonType::Number || value->value.empty()) return false;
    std::uint32_t parsed = 0;
    const std::uint32_t maximum = std::numeric_limits<std::uint32_t>::max();
    for (char c : value->value) {
        if (c < '0' || c > '9') return false;
        const std::uint32_t digit = static_cast<std::uint32_t>(c - '0');
        // Check before multiplication so arbitrarily long JSON integers cannot
        // wrap an intermediate accumulator and be accepted as a small value.
        if (parsed > (maximum - digit) / 10U) return false;
        parsed = parsed * 10U + digit;
    }
    output = parsed;
    return true;
}

bool boolMember(const std::vector<JsonNode>& nodes, std::size_t object,
                const char* key, bool& output) {
    const JsonNode* value = member(nodes, object, key);
    if (!value || value->type != JsonType::Boolean) return false;
    output = value->booleanValue;
    return true;
}

bool hasExactMembers(const std::vector<JsonNode>& nodes, std::size_t object,
                     const char* const* keys, std::size_t count) {
    if (object >= nodes.size() || nodes[object].type != JsonType::Object ||
        nodes[object].childCount != count) return false;
    for (std::size_t i = 0; i < count; ++i) {
        if (member(nodes, object, keys[i]) == nullptr) return false;
    }
    return true;
}

bool parseClockMinutes(const std::string& value, std::uint16_t& minutes) {
    if (value.size() != 5 || value[2] != ':' ||
        value[0] < '0' || value[0] > '2' ||
        value[1] < '0' || value[1] > '9' ||
        value[3] < '0' || value[3] > '5' ||
        value[4] < '0' || value[4] > '9') return false;
    const unsigned hour =
        static_cast<unsigned>(value[0] - '0') * 10U +
        static_cast<unsigned>(value[1] - '0');
    const unsigned minute =
        static_cast<unsigned>(value[3] - '0') * 10U +
        static_cast<unsigned>(value[4] - '0');
    if (hour > 23U) return false;
    minutes = static_cast<std::uint16_t>(hour * 60U + minute);
    return true;
}

bool parseDeviceConfiguration(
    const std::vector<JsonNode>& nodes,
    std::size_t configIndex,
    DeviceConfiguration& output) {
    const char* const rootKeys[] = {"lighting", "ambient", "privacy"};
    if (!hasExactMembers(nodes, configIndex, rootKeys, 3)) return false;

    const JsonNode* lightingNode = member(nodes, configIndex, "lighting");
    const JsonNode* ambientNode = member(nodes, configIndex, "ambient");
    const JsonNode* privacyNode = member(nodes, configIndex, "privacy");
    if (!lightingNode || !ambientNode || !privacyNode) return false;
    const std::size_t lighting = static_cast<std::size_t>(lightingNode - nodes.data());
    const std::size_t ambient = static_cast<std::size_t>(ambientNode - nodes.data());
    const std::size_t privacy = static_cast<std::size_t>(privacyNode - nodes.data());

    const char* const lightingKeys[] = {
        "mode", "preset", "color", "brightness", "effect", "periodMs"
    };
    if (!hasExactMembers(nodes, lighting, lightingKeys, 6)) return false;

    std::string mode, preset, effect;
    std::uint32_t brightness = 0, periodMs = 0;
    if (!stringMember(nodes, lighting, "mode", mode) ||
        !stringMember(nodes, lighting, "preset", preset) ||
        !stringMember(nodes, lighting, "effect", effect) ||
        !integerMember(nodes, lighting, "brightness", brightness) ||
        !integerMember(nodes, lighting, "periodMs", periodMs)) return false;

    if (mode == "preset") output.colorMode = DeviceColorMode::Preset;
    else if (mode == "custom") output.colorMode = DeviceColorMode::Custom;
    else return false;

    if (preset == "ruby_red") output.preset = DeviceColorPreset::RubyRed;
    else if (preset == "rose") output.preset = DeviceColorPreset::Rose;
    else if (preset == "violet") output.preset = DeviceColorPreset::Violet;
    else if (preset == "warm_white") output.preset = DeviceColorPreset::WarmWhite;
    else return false;

    if (effect == "steady") output.effect = DeviceLightingEffect::Steady;
    else if (effect == "breathing") output.effect = DeviceLightingEffect::Breathing;
    else if (effect == "pulse") output.effect = DeviceLightingEffect::Pulse;
    else return false;

    if (brightness > 100 || periodMs < 500 || periodMs > 10000) return false;
    output.brightness = static_cast<std::uint8_t>(brightness);
    output.periodMs = periodMs;

    const JsonNode* colorNode = member(nodes, lighting, "color");
    if (!colorNode) return false;
    const std::size_t color = static_cast<std::size_t>(colorNode - nodes.data());
    const char* const colorKeys[] = {"red", "green", "blue"};
    if (!hasExactMembers(nodes, color, colorKeys, 3)) return false;
    std::uint32_t red = 0, green = 0, blue = 0;
    if (!integerMember(nodes, color, "red", red) ||
        !integerMember(nodes, color, "green", green) ||
        !integerMember(nodes, color, "blue", blue) ||
        red > 255 || green > 255 || blue > 255) return false;
    output.red = static_cast<std::uint8_t>(red);
    output.green = static_cast<std::uint8_t>(green);
    output.blue = static_cast<std::uint8_t>(blue);

    const char* const ambientKeys[] = {"enabled", "quietHours"};
    if (!hasExactMembers(nodes, ambient, ambientKeys, 2) ||
        !boolMember(nodes, ambient, "enabled", output.ambientEnabled)) return false;
    const JsonNode* quietNode = member(nodes, ambient, "quietHours");
    if (!quietNode) return false;
    const std::size_t quiet = static_cast<std::size_t>(quietNode - nodes.data());
    const char* const quietKeys[] = {"enabled", "start", "end"};
    if (!hasExactMembers(nodes, quiet, quietKeys, 3) ||
        !boolMember(nodes, quiet, "enabled", output.quietHoursEnabled)) return false;
    std::string start, end;
    if (!stringMember(nodes, quiet, "start", start) ||
        !stringMember(nodes, quiet, "end", end) ||
        !parseClockMinutes(start, output.quietHoursStartMinute) ||
        !parseClockMinutes(end, output.quietHoursEndMinute)) return false;

    const char* const privacyKeys[] = {"pinEnabled", "hideSecretMessagePreviews"};
    if (!hasExactMembers(nodes, privacy, privacyKeys, 2) ||
        !boolMember(nodes, privacy, "pinEnabled", output.privacyPinEnabled) ||
        !boolMember(nodes, privacy, "hideSecretMessagePreviews",
                    output.hideSecretMessagePreviews)) return false;

    return isValidDeviceConfiguration(output);
}

bool isValidSha256(const std::string& value) {
    if (value.size() != 64) return false;
    for (char c : value) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
              (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

bool encodeMediaAck(
    const DeviceMediaCommand& command,
    const std::string& status,
    const std::string& receivedAt,
    std::string& output) {
    if (!isValidDeviceId(command.deviceId) ||
        !isValidUuid(command.eventId) ||
        !isValidUuid(command.mediaId) ||
        !isValidSha256(command.sha256) ||
        !isValidIso8601Timestamp(receivedAt) ||
        (status != "displayed" && status != "failed")) return false;

    output = "{\"type\":\"media.ack\",\"payload\":{"
             "\"schemaVersion\":1,\"eventId\":\"" + command.eventId +
             "\",\"deviceId\":\"" + command.deviceId +
             "\",\"mediaId\":\"" + command.mediaId +
             "\",\"sha256\":\"" + command.sha256 +
             "\",\"status\":\"" + status +
             "\",\"receivedAt\":\"" + receivedAt + "\"";
    if (status == "failed") output += ",\"errorCode\":\"media_transfer_failed\"";
    output += "}}";
    return true;
}

bool encodeConfigurationAck(
    const std::string& deviceId,
    std::uint32_t version,
    const std::string& status,
    const std::string& receivedAt,
    const std::string& errorCode,
    std::string& output) {
    if (!isValidDeviceId(deviceId) || version == 0 ||
        !isValidIso8601Timestamp(receivedAt) ||
        (status != "applied" && status != "rejected")) return false;
    output = "{\"type\":\"config.ack\",\"payload\":{"
             "\"schemaVersion\":1,\"deviceId\":\"" + deviceId +
             "\",\"version\":" + std::to_string(version) +
             ",\"status\":\"" + status +
             "\",\"receivedAt\":\"" + receivedAt + "\"";
    if (!errorCode.empty()) output += ",\"errorCode\":\"" + errorCode + "\"";
    output += "}}";
    return true;
}

}  // namespace

DeviceProtocolDispatcher::DeviceProtocolDispatcher(
    const std::string& deviceId,
    IncomingMessageHandler& incomingMessages,
    QuickActionOutbox& quickActions,
    DeviceConfigurationManager* configurationManager,
    IDeviceMediaCommandHandler* mediaCommandHandler)
    : deviceId_(deviceId),
      incomingMessages_(incomingMessages),
      quickActions_(quickActions),
      configurationManager_(configurationManager),
      mediaCommandHandler_(mediaCommandHandler) {}

DeviceFrameStatus DeviceProtocolDispatcher::handleFrame(
    const std::string& frame,
    const std::string& receivedAt) {
    if (frame.empty() || frame.size() > kMaximumFrameBytes) return DeviceFrameStatus::InvalidFrame;

    std::vector<JsonNode> nodes;
    std::size_t root = 0;
    BoundedJsonParser parser(frame);
    if (!parser.parse(nodes, root)) return DeviceFrameStatus::InvalidJson;
    if (nodes[root].type != JsonType::Object) return DeviceFrameStatus::InvalidFrame;

    std::string type;
    if (!stringMember(nodes, root, "type", type)) return DeviceFrameStatus::InvalidFrame;
    const JsonNode* payload = member(nodes, root, "payload");
    if (!payload || payload->type != JsonType::Object) return DeviceFrameStatus::InvalidFrame;
    const std::size_t payloadIndex = static_cast<std::size_t>(payload - nodes.data());

    if (type == "command.media") {
        const char* const rootKeys[] = {"type", "payload"};
        const char* const payloadKeys[] = {
            "schemaVersion", "eventId", "deviceId", "mediaId",
            "mimeType", "sizeBytes", "sha256", "createdAt", "downloadPath"
        };
        DeviceMediaCommand command;
        std::uint32_t schemaVersion = 0;
        if (!hasExactMembers(nodes, root, rootKeys, 2) ||
            !hasExactMembers(nodes, payloadIndex, payloadKeys, 9) ||
            !integerMember(nodes, payloadIndex, "schemaVersion", schemaVersion) ||
            schemaVersion != 1 ||
            !stringMember(nodes, payloadIndex, "eventId", command.eventId) ||
            !stringMember(nodes, payloadIndex, "deviceId", command.deviceId) ||
            !stringMember(nodes, payloadIndex, "mediaId", command.mediaId) ||
            !stringMember(nodes, payloadIndex, "mimeType", command.mimeType) ||
            !integerMember(nodes, payloadIndex, "sizeBytes", command.sizeBytes) ||
            !stringMember(nodes, payloadIndex, "sha256", command.sha256) ||
            !stringMember(nodes, payloadIndex, "createdAt", command.createdAt) ||
            !stringMember(nodes, payloadIndex, "downloadPath", command.downloadPath)) {
            return DeviceFrameStatus::InvalidFrame;
        }

        if (command.deviceId != deviceId_) return DeviceFrameStatus::WrongDevice;
        if (command.eventId != command.mediaId ||
            !isValidUuid(command.eventId) || !isValidUuid(command.mediaId) ||
            command.mimeType != "image/jpeg" ||
            command.sizeBytes < 4U || command.sizeBytes > 10U * 1024U * 1024U ||
            !isValidSha256(command.sha256) ||
            !isValidIso8601Timestamp(command.createdAt) ||
            !isValidIso8601Timestamp(receivedAt) ||
            command.downloadPath != "/api/devices/" + deviceId_ +
                "/media/" + command.mediaId + "/content") {
            return DeviceFrameStatus::InvalidFrame;
        }

        // Keep the command pending for Cloud replay until a secure runtime
        // handler is installed and can authenticate, verify, and display it.
        if (mediaCommandHandler_ == nullptr) return DeviceFrameStatus::MediaDeferred;
        const MediaCommandResult result = mediaCommandHandler_->handle(command, receivedAt);
        if (result == MediaCommandResult::Deferred) return DeviceFrameStatus::MediaDeferred;

        std::string ack;
        const bool displayed = result == MediaCommandResult::Displayed;
        if (!encodeMediaAck(command, displayed ? "displayed" : "failed", receivedAt, ack)) {
            return DeviceFrameStatus::InvalidTimestamp;
        }
        if (!quickActions_.sendFrame(ack)) return DeviceFrameStatus::MediaAckPending;
        return displayed ? DeviceFrameStatus::MediaDisplayed : DeviceFrameStatus::MediaFailed;
    }

    if (type == "command.message") {
        Message message;
        std::uint32_t schemaVersion = 0;
        if (!integerMember(nodes, payloadIndex, "schemaVersion", schemaVersion) ||
            schemaVersion != 1 ||
            !stringMember(nodes, payloadIndex, "eventId", message.eventId) ||
            !stringMember(nodes, payloadIndex, "deviceId", message.deviceId) ||
            !stringMember(nodes, payloadIndex, "messageId", message.messageId) ||
            !stringMember(nodes, payloadIndex, "createdAt", message.createdAt) ||
            !stringMember(nodes, payloadIndex, "content", message.content)) {
            return DeviceFrameStatus::InvalidFrame;
        }
        if (!stringMember(nodes, payloadIndex, "sender", message.sender, false)) {
            return DeviceFrameStatus::InvalidFrame;
        }
        std::string delivery;
        if (!stringMember(nodes, payloadIndex, "delivery", delivery)) {
            return DeviceFrameStatus::InvalidFrame;
        }
        if (delivery == "pending") message.delivery = DeliveryState::Pending;
        else if (delivery == "delivered") message.delivery = DeliveryState::Delivered;
        else if (delivery == "read") message.delivery = DeliveryState::Read;
        else return DeviceFrameStatus::InvalidFrame;

        if (message.deviceId != deviceId_) return DeviceFrameStatus::WrongDevice;
        if (!isValidIso8601Timestamp(receivedAt)) return DeviceFrameStatus::InvalidTimestamp;
        const IncomingMessageStatus status = incomingMessages_.handle(message, receivedAt);
        if (status == IncomingMessageStatus::Accepted) return DeviceFrameStatus::MessageAccepted;
        if (status == IncomingMessageStatus::AckTransportFailure) {
            return DeviceFrameStatus::MessagePersistedAckPending;
        }
        return DeviceFrameStatus::MessageRejected;
    }

    if (type == "command.config") {
        if (configurationManager_ == nullptr) return DeviceFrameStatus::UnsupportedFrame;
        std::uint32_t schemaVersion = 0, version = 0;
        std::string updatedAt;
        const char* const payloadKeys[] = {"schemaVersion", "version", "updatedAt", "config"};
        const JsonNode* configNode = member(nodes, payloadIndex, "config");
        if (!hasExactMembers(nodes, payloadIndex, payloadKeys, 4) ||
            !integerMember(nodes, payloadIndex, "schemaVersion", schemaVersion) ||
            schemaVersion != 1 ||
            !integerMember(nodes, payloadIndex, "version", version) || version == 0 ||
            !stringMember(nodes, payloadIndex, "updatedAt", updatedAt) ||
            !isValidIso8601Timestamp(updatedAt) || configNode == nullptr) {
            return DeviceFrameStatus::InvalidFrame;
        }
        const std::size_t configIndex = static_cast<std::size_t>(configNode - nodes.data());
        DeviceConfiguration configuration;
        if (!parseDeviceConfiguration(nodes, configIndex, configuration)) {
            std::string rejectedAck;
            if (!encodeConfigurationAck(
                    deviceId_, version, "rejected", receivedAt,
                    "invalid_configuration", rejectedAck)) {
                return DeviceFrameStatus::InvalidTimestamp;
            }
            return quickActions_.sendFrame(rejectedAck)
                ? DeviceFrameStatus::ConfigurationRejected
                : DeviceFrameStatus::ConfigurationAckPending;
        }
        const DeviceConfigurationApplyStatus applied =
            configurationManager_->apply(version, configuration);
        if (applied == DeviceConfigurationApplyStatus::StaleVersion) {
            return DeviceFrameStatus::StaleConfiguration;
        }

        const bool accepted =
            applied == DeviceConfigurationApplyStatus::Applied ||
            applied == DeviceConfigurationApplyStatus::Duplicate;
        const std::string errorCode = accepted ? "" :
            (applied == DeviceConfigurationApplyStatus::StorageFailure
                ? "storage_failure" : "configuration_rejected");
        std::string ack;
        if (!encodeConfigurationAck(
                deviceId_, version, accepted ? "applied" : "rejected",
                receivedAt, errorCode, ack)) {
            return DeviceFrameStatus::InvalidTimestamp;
        }
        if (!quickActions_.sendFrame(ack)) {
            return DeviceFrameStatus::ConfigurationAckPending;
        }
        if (accepted) {
            return applied == DeviceConfigurationApplyStatus::Duplicate
                ? DeviceFrameStatus::DuplicateConfiguration
                : DeviceFrameStatus::ConfigurationApplied;
        }
        return DeviceFrameStatus::ConfigurationRejected;
    }

    if (type == "device.quick_action.accepted") {
        const char* const rootKeys[] = {"type", "payload"};
        const char* const payloadKeys[] = {
            "schemaVersion", "eventId", "messageId", "acceptedAt", "duplicate"
        };
        if (!hasExactMembers(nodes, root, rootKeys, 2) ||
            !hasExactMembers(nodes, payloadIndex, payloadKeys, 5)) {
            return DeviceFrameStatus::InvalidFrame;
        }
        std::uint32_t schemaVersion = 0;
        std::string eventId, messageId, acceptedAt;
        bool duplicate = false;
        if (!integerMember(nodes, payloadIndex, "schemaVersion", schemaVersion) ||
            schemaVersion != 1 ||
            !stringMember(nodes, payloadIndex, "eventId", eventId) ||
            !stringMember(nodes, payloadIndex, "messageId", messageId) ||
            !stringMember(nodes, payloadIndex, "acceptedAt", acceptedAt) ||
            !boolMember(nodes, payloadIndex, "duplicate", duplicate) ||
            !isValidUuid(eventId) || !isValidUuid(messageId) ||
            !isValidIso8601Timestamp(acceptedAt)) {
            return DeviceFrameStatus::InvalidFrame;
        }
        const QuickActionQueueStatus status = quickActions_.acknowledgeAccepted(eventId);
        if (status == QuickActionQueueStatus::Ok) return DeviceFrameStatus::QuickActionAccepted;
        if (status == QuickActionQueueStatus::Duplicate) {
            return DeviceFrameStatus::DuplicateQuickActionAcceptance;
        }
        return DeviceFrameStatus::QueueUpdateFailed;
    }

    if (type == "error") return DeviceFrameStatus::RemoteError;
    return DeviceFrameStatus::UnsupportedFrame;
}

}  // namespace core
}  // namespace smart_heart
