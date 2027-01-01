#pragma once

#include "smart_heart/mobile_setup_request.hpp"

#include <cstddef>
#include <string>

namespace smart_heart {
namespace core {

enum class MobileSetupFormError {
    None,
    BodyTooLarge,
    MalformedEncoding,
    UnknownField,
    DuplicateField,
    MissingField,
    InvalidRequest
};

// Parses application/x-www-form-urlencoded data. The accepted body is limited
// to 512 bytes and must contain exactly wifiSsid, wifiPassword, and setupCode.
// On every error, output is cleared. Callers must enforce the content type,
// request timeout, origin/CSRF policy, and local-channel security separately.
MobileSetupFormError decodeMobileSetupForm(
    const std::string& body,
    MobileSetupRequest& output,
    std::size_t maxBodyBytes = 512);

}  // namespace core
}  // namespace smart_heart
