#pragma once

#include <cstdint>
#include <string>

namespace smart_heart {
namespace core {

// Runtime-only connection material. The device credential must be provisioned
// out of band; never place it in source control or diagnostic output.
struct DeviceConnectionConfig {
    std::string host;
    std::uint16_t port = 443;
    std::string deviceId;
    std::string deviceToken;
    std::string rootCaPem;

    bool isValid() const;
    std::string websocketPath() const;
};

}  // namespace core
}  // namespace smart_heart
