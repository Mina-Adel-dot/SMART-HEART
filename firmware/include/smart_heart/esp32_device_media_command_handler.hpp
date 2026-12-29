#pragma once

#include "smart_heart/device_protocol_dispatcher.hpp"
#include "smart_heart/esp32_media_transfer.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace smart_heart {
namespace platform {

// Bridges the validated protocol command to bounded HTTPS + SHA-256 storage.
// The caller must supply credentials loaded from the protected store and an
// already-mounted filesystem; this class never starts Wi-Fi or mounts/formats SD.
class Esp32DeviceMediaCommandHandler final : public core::IDeviceMediaCommandHandler {
public:
    Esp32DeviceMediaCommandHandler(
        const core::DeviceConnectionConfig& config,
        fs::FS& filesystem,
        Esp32CydDisplaySurface& display);

    core::MediaCommandResult handle(
        const core::DeviceMediaCommand& command,
        const std::string& receivedAt) override;

    bool isShowingMedia() const;
    void dismissMedia();
    bool showGalleryItem(std::size_t index);
    std::size_t galleryCount();
    std::size_t galleryIndex() const;

private:
    const core::DeviceConnectionConfig& config_;
    fs::FS& filesystem_;
    Esp32CydDisplaySurface& display_;
    Esp32MediaTransfer transfer_;
    bool showingMedia_ = false;
    bool galleryLoaded_ = false;
    std::size_t galleryIndex_ = 0;
    std::vector<std::string> galleryPaths_;

    bool refreshGallery();
};

}  // namespace platform
}  // namespace smart_heart
