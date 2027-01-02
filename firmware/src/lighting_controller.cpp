#include "smart_heart/lighting_controller.hpp"

#include <cmath>
#include <cstring>

namespace smart_heart {
namespace core {
namespace {

constexpr RgbColor kSubtleCueTint = {255, 176, 186};

std::uint8_t blendChannel(std::uint8_t base, std::uint8_t target, double weight) {
    const double blended = static_cast<double>(base) +
        (static_cast<double>(target) - static_cast<double>(base)) * weight;
    if (blended <= 0.0) return 0;
    if (blended >= 255.0) return 255;
    return static_cast<std::uint8_t>(std::lround(blended));
}

}  // namespace

LightingController::LightingController(const LightingConfig& config)
    : config_(config),
      effectStartedAtMs_(0),
      frame_(evaluateLighting(config_, 0)),
      notificationAllowed_(true),
      cueActive_(false),
      cueStartedAtMs_(0),
      seenEventIds_{},
      seenCount_(0),
      seenWriteIndex_(0) {}

void LightingController::setConfig(const LightingConfig& config, std::uint32_t nowMs) {
    config_ = config;
    effectStartedAtMs_ = nowMs;
    if (!cuePolicyAllowsOutput()) {
        cueActive_ = false;
    }
    update(nowMs);
}

void LightingController::setNotificationAllowed(bool allowed, std::uint32_t nowMs) {
    notificationAllowed_ = allowed;
    if (!cuePolicyAllowsOutput()) {
        cueActive_ = false;
    }
    update(nowMs);
}

bool LightingController::notificationAllowed() const {
    return notificationAllowed_;
}

bool LightingController::cuePolicyAllowsOutput() const {
    return notificationAllowed_ &&
           config_.effect != LightingEffect::Off &&
           config_.brightnessPercent > 0;
}

bool LightingController::rememberEventId(const std::string& eventId) {
    if (eventId.empty() || eventId.size() > 36) return false;
    for (std::size_t i = 0; i < seenCount_; ++i) {
        if (std::strcmp(seenEventIds_[i], eventId.c_str()) == 0) {
            return false;
        }
    }
    std::memcpy(seenEventIds_[seenWriteIndex_], eventId.c_str(), eventId.size() + 1);
    seenWriteIndex_ = (seenWriteIndex_ + 1) % kSeenEventCapacity;
    if (seenCount_ < kSeenEventCapacity) {
        ++seenCount_;
    }
    return true;
}

bool LightingController::notifyIncomingMessage(
    const std::string& eventId, std::uint32_t nowMs) {
    // Remember eventId even when quiet hours or policy suppress the cue so a
    // replay or later policy change cannot retroactively trigger a stale flash.
    if (!rememberEventId(eventId) || !cuePolicyAllowsOutput()) {
        return false;
    }
    cueActive_ = true;
    cueStartedAtMs_ = nowMs;
    update(nowMs);
    return true;
}

bool LightingController::isMessageCueActive() const {
    return cueActive_;
}

void LightingController::update(std::uint32_t nowMs) {
    const std::uint32_t elapsedMs = nowMs - effectStartedAtMs_;
    LightingFrame nextFrame = evaluateLighting(config_, elapsedMs);

    if (cueActive_) {
        const std::uint32_t cueElapsedMs = nowMs - cueStartedAtMs_;
        if (cueElapsedMs >= kIncomingMessageCueDurationMs || !cuePolicyAllowsOutput()) {
            cueActive_ = false;
        } else {
            const double phase = static_cast<double>(cueElapsedMs) /
                                 static_cast<double>(kIncomingMessageCueDurationMs);
            const double bell = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * phase);
            const double colorBlend = 0.35 * bell;
            nextFrame.color = {
                blendChannel(nextFrame.color.red, kSubtleCueTint.red, colorBlend),
                blendChannel(nextFrame.color.green, kSubtleCueTint.green, colorBlend),
                blendChannel(nextFrame.color.blue, kSubtleCueTint.blue, colorBlend)
            };

            const float maxBrightness =
                static_cast<float>(config_.brightnessPercent > 100 ? 100 : config_.brightnessPercent) / 100.0f;
            const float cueFloor = static_cast<float>(0.45 * bell) * maxBrightness;
            const float lifted = nextFrame.brightness +
                static_cast<float>(0.25 * bell) * (maxBrightness - nextFrame.brightness);
            nextFrame.brightness = lifted > cueFloor ? lifted : cueFloor;
        }
    }

    frame_ = nextFrame;
}

const LightingConfig& LightingController::config() const {
    return config_;
}

const LightingFrame& LightingController::frame() const {
    return frame_;
}

RgbColor LightingController::pwmColor() const {
    return toPwmColor(frame_);
}

}  // namespace core
}  // namespace smart_heart
