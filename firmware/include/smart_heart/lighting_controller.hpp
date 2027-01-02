#pragma once

#include "smart_heart/lighting.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace smart_heart {
namespace core {

constexpr std::uint32_t kIncomingMessageCueDurationMs = 1800;

// Coordinates lighting effects and subtle non-disruptive message arrival cues
// over time without depending on hardware APIs.
class LightingController {
public:
    explicit LightingController(const LightingConfig& config = LightingConfig());

    // Replace the active configuration and restart its effect phase at nowMs.
    // Preserves any active message cue unless the new policy disables ambient output.
    void setConfig(const LightingConfig& config, std::uint32_t nowMs);

    // Enable or suppress subtle incoming-message cues (e.g. during quiet hours).
    void setNotificationAllowed(bool allowed, std::uint32_t nowMs);
    bool notificationAllowed() const;

    // Trigger a brief, gentle lighting cue for a newly persisted owner message.
    // Deduplicates by eventId and returns true only when a new cue starts.
    bool notifyIncomingMessage(const std::string& eventId, std::uint32_t nowMs);
    bool isMessageCueActive() const;

    // Advance the active effect using a monotonic millisecond clock.
    // Unsigned subtraction keeps elapsed-time calculation safe across millis() rollover.
    void update(std::uint32_t nowMs);

    const LightingConfig& config() const;
    const LightingFrame& frame() const;
    RgbColor pwmColor() const;

private:
    static constexpr std::size_t kSeenEventCapacity = 16;

    bool rememberEventId(const std::string& eventId);
    bool cuePolicyAllowsOutput() const;

    LightingConfig config_;
    std::uint32_t effectStartedAtMs_;
    LightingFrame frame_;
    bool notificationAllowed_;
    bool cueActive_;
    std::uint32_t cueStartedAtMs_;
    char seenEventIds_[kSeenEventCapacity][37];
    std::size_t seenCount_;
    std::size_t seenWriteIndex_;
};

}  // namespace core
}  // namespace smart_heart
