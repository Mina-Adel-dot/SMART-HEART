#include "smart_heart/esp32_device_media_command_handler.hpp"

#include <algorithm>
#include <cctype>

namespace smart_heart {
namespace platform {

Esp32DeviceMediaCommandHandler::Esp32DeviceMediaCommandHandler(
    const core::DeviceConnectionConfig& config,
    fs::FS& filesystem,
    Esp32CydDisplaySurface& display)
    : config_(config), filesystem_(filesystem), display_(display) {}

core::MediaCommandResult Esp32DeviceMediaCommandHandler::handle(
    const core::DeviceMediaCommand& command,
    const std::string&) {
    if (!config_.isValid() || command.deviceId != config_.deviceId) {
        return core::MediaCommandResult::Failed;
    }

    const MediaTransferStatus status = transfer_.downloadAndDisplay(
        config_,
        command.deviceId,
        command.mediaId,
        command.sizeBytes,
        command.sha256,
        command.downloadPath,
        filesystem_,
        display_);

    switch (status) {
        case MediaTransferStatus::Displayed:
            showingMedia_ = true;
            galleryLoaded_ = false;
            return core::MediaCommandResult::Displayed;
        case MediaTransferStatus::SecureTransportUnavailable:
        case MediaTransferStatus::StorageFailure:
            // No ACK: Cloud retains the durable command for a later retry.
            return core::MediaCommandResult::Deferred;
        case MediaTransferStatus::InvalidCommand:
        case MediaTransferStatus::HttpRejected:
        case MediaTransferStatus::ContentLengthMismatch:
        case MediaTransferStatus::IntegrityFailure:
        case MediaTransferStatus::DecodeFailure:
        default:
            return core::MediaCommandResult::Failed;
    }
}

bool Esp32DeviceMediaCommandHandler::isShowingMedia() const {
    return showingMedia_;
}

void Esp32DeviceMediaCommandHandler::dismissMedia() {
    showingMedia_ = false;
}

bool Esp32DeviceMediaCommandHandler::refreshGallery() {
    galleryPaths_.clear();
    File directory = filesystem_.open("/smart-heart/media");
    if (!directory || !directory.isDirectory()) {
        if (directory) directory.close();
        galleryLoaded_ = true;
        return false;
    }

    File entry = directory.openNextFile();
    while (entry) {
        if (!entry.isDirectory()) {
            const char* rawName = entry.name();
            std::string path = rawName == nullptr ? std::string() : std::string(rawName);
            if (!path.empty() && path[0] != '/') {
                path = "/smart-heart/media/" + path;
            }
            if (path.size() >= 4) {
                std::string suffix = path.substr(path.size() - 4);
                std::transform(suffix.begin(), suffix.end(), suffix.begin(),
                    [](unsigned char value) { return static_cast<char>(std::tolower(value)); });
                if (suffix == ".jpg" && galleryPaths_.size() < 64) {
                    galleryPaths_.push_back(path);
                }
            }
        }
        entry.close();
        entry = directory.openNextFile();
    }
    directory.close();
    std::sort(galleryPaths_.begin(), galleryPaths_.end());
    galleryLoaded_ = true;
    if (galleryIndex_ >= galleryPaths_.size()) galleryIndex_ = 0;
    return !galleryPaths_.empty();
}

std::size_t Esp32DeviceMediaCommandHandler::galleryCount() {
    if (!galleryLoaded_) refreshGallery();
    return galleryPaths_.size();
}

std::size_t Esp32DeviceMediaCommandHandler::galleryIndex() const {
    return galleryIndex_;
}

bool Esp32DeviceMediaCommandHandler::showGalleryItem(std::size_t index) {
    if (showingMedia_) return false;
    if (!galleryLoaded_ && !refreshGallery()) return false;
    if (index >= galleryPaths_.size()) return false;
    if (!display_.drawJpegFromFilesystem(filesystem_, galleryPaths_[index].c_str())) {
        return false;
    }
    galleryIndex_ = index;
    showingMedia_ = true;
    return true;
}

}  // namespace platform
}  // namespace smart_heart
