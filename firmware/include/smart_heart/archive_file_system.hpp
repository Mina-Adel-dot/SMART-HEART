#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace smart_heart {
namespace core {

enum class ArchiveFileStatus {
    Ok,
    NotFound,
    IoError
};

// Minimal filesystem contract used by the portable dual-slot archive engine.
// Implementations must report write success only after data has been flushed
// and the file has been closed successfully.
class IArchiveFileSystem {
public:
    virtual ~IArchiveFileSystem() {}

    virtual ArchiveFileStatus readFile(
        const std::string& path,
        std::vector<std::uint8_t>& data) = 0;

    virtual ArchiveFileStatus writeFile(
        const std::string& path,
        const std::vector<std::uint8_t>& data) = 0;

    virtual ArchiveFileStatus removeFile(
        const std::string& path) = 0;

    virtual ArchiveFileStatus renameFile(
        const std::string& from,
        const std::string& to) = 0;
};

}  // namespace core
}  // namespace smart_heart
