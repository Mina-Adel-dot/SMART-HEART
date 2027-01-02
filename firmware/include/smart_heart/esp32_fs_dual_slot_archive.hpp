#pragma once

#include "smart_heart/archive_storage.hpp"

#include <FS.h>

#include <cstdint>
#include <vector>

namespace smart_heart {
namespace platform {

// Layout parameters for a two-slot, CRC32-verified archive on an Arduino FS.
struct DualSlotArchiveLayout {
    std::uint8_t magic[4];
    const char* slotA;
    const char* slotB;
    const char* temporary;
};

core::StorageStatus readDualSlotArchive(
    fs::FS& filesystem,
    const DualSlotArchiveLayout& layout,
    std::vector<std::uint8_t>& data);

core::StorageStatus writeDualSlotArchive(
    fs::FS& filesystem,
    const DualSlotArchiveLayout& layout,
    const std::vector<std::uint8_t>& data);

core::StorageStatus clearDualSlotArchive(
    fs::FS& filesystem,
    const DualSlotArchiveLayout& layout);

}  // namespace platform
}  // namespace smart_heart
