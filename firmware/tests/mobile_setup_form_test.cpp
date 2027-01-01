#include "smart_heart/mobile_setup_form.hpp"

#include <cassert>
#include <string>

using namespace smart_heart::core;

namespace {
const std::string kValid =
    "wifiSsid=Home+WiFi&wifiPassword=correct-horse-battery&setupCode=ABCD-EF01-2345-6789-ABCD";
}

int main() {
    MobileSetupRequest request;
    request.wifiSsid = "stale";
    request.wifiPassword = "stale-secret";
    request.setupCode = "stale-code";

    assert(decodeMobileSetupForm(kValid, request) == MobileSetupFormError::None);
    assert(request.wifiSsid == "Home WiFi");
    assert(request.wifiPassword == "correct-horse-battery");
    assert(request.setupCode == "ABCD-EF01-2345-6789-ABCD");

    const std::string encoded =
        "wifiSsid=Home%26Guest&wifiPassword=correct%3Dhorse%2Bstable&setupCode=abcd-ef01-2345-6789-abcd";
    assert(decodeMobileSetupForm(encoded, request) == MobileSetupFormError::None);
    assert(request.wifiSsid == "Home&Guest");
    assert(request.wifiPassword == "correct=horse+stable");

    assert(decodeMobileSetupForm(kValid + "&extra=x", request) == MobileSetupFormError::UnknownField);
    assert(request.wifiPassword.empty());
    assert(decodeMobileSetupForm(kValid + "&wifiSsid=Other", request) == MobileSetupFormError::DuplicateField);
    assert(request.setupCode.empty());
    assert(decodeMobileSetupForm("wifiSsid=Home&wifiPassword=correct-horse-battery", request)
        == MobileSetupFormError::MissingField);
    assert(decodeMobileSetupForm("wifiSsid=Home%2&wifiPassword=correct-horse-battery&setupCode=ABCD-EF01-2345-6789-ABCD", request)
        == MobileSetupFormError::MalformedEncoding);
    assert(decodeMobileSetupForm("wifiSsid=Home%00WiFi&wifiPassword=correct-horse-battery&setupCode=ABCD-EF01-2345-6789-ABCD", request)
        == MobileSetupFormError::MalformedEncoding);
    assert(decodeMobileSetupForm(kValid + "&", request) == MobileSetupFormError::MalformedEncoding);
    assert(decodeMobileSetupForm(kValid, request, 32) == MobileSetupFormError::BodyTooLarge);
    assert(request.wifiSsid.empty());
    assert(request.wifiPassword.empty());
    assert(request.setupCode.empty());

    assert(decodeMobileSetupForm(
        "wifiSsid=Home&wifiPassword=short&setupCode=ABCD-EF01-2345-6789-ABCD", request)
        == MobileSetupFormError::InvalidRequest);
    assert(request.wifiPassword.empty());

    return 0;
}
