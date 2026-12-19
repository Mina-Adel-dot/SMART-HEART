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

struct JsonNode {
    JsonType type = JsonType::Null;
    std::string key;
    std::string value;
    bool booleanValue = false;
    std::vector<std::size_t> children;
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
                    for (std::size_t previous : nodes_[index].children) {
                        if (nodes_[previous].key == childKey) {
                            failed_ = true;
                            break;
                        }
                    }
                }
                if (failed_) break;
                nodes_[index].children.push_back(child);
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
    for (std::size_t child : nodes[object].children) {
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
    std::uint64_t parsed = 0;
    for (char c : value->value) {
        if (c < '0' || c > '9') return false;
        parsed = parsed * 10 + static_cast<unsigned int>(c - '0');
        if (parsed > std::numeric_limits<std::uint32_t>::max()) return false;
    }
    output = static_cast<std::uint32_t>(parsed);
    return true;
}

bool boolMember(const std::vector<JsonNode>& nodes, std::size_t object,
                const char* key, bool& output) {
    const JsonNode* value = member(nodes, object, key);
    if (!value || value->type != JsonType::Boolean) return false;
    output = value->booleanValue;
    return true;
}

}  // namespace

DeviceProtocolDispatcher::DeviceProtocolDispatcher(
    const std::string& deviceId,
    IncomingMessageHandler& incomingMessages,
    QuickActionOutbox& quickActions)
    : deviceId_(deviceId),
      incomingMessages_(incomingMessages),
      quickActions_(quickActions) {}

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

    if (type == "device.quick_action.accepted") {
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
