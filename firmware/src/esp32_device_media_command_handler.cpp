#include "smart_heart/esp32_device_media_command_handler.hpp"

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

}  // namespace platform
}  // namespace smart_heart
