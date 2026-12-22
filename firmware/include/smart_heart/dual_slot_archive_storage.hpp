#pragma once

#include "smart_heart/archive_file_system.hpp"
#include "smart_heart/archive_storage.hpp"

namespace smart_heart {
namespace core {

// Portable two-slot archive storage. The filesystem must already be mounted.
// A failed write preserves the previously selected valid slot.
class DualSlotArchiveStorage : public IArchiveStorage {
public:
    explicit DualSlotArchiveStorage(IArchiveFileSystem& filesystem);

    StorageStatus read(std::vector<std::uint8_t>& data) override;
    StorageStatus write(const std::vector<std::uint8_t>& data) override;
    StorageStatus clear() override;

private:
    IArchiveFileSystem& filesystem_;
};

}  // namespace core
}  // namespace smart_heart
