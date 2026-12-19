#include "smart_heart/archive_storage.hpp"

#include <cassert>
#include <cstdint>
#include <vector>

using namespace smart_heart::core;

namespace {

class MemoryArchiveStorage : public IArchiveStorage {
public:
    MemoryArchiveStorage() : hasData_(false), failNextWrite_(false) {}

    StorageStatus read(std::vector<std::uint8_t>& data) override {
        if (!hasData_) {
            return StorageStatus::NotFound;
        }
        data = storedData_;
        return StorageStatus::Ok;
    }

    StorageStatus write(const std::vector<std::uint8_t>& data) override {
        if (failNextWrite_) {
            failNextWrite_ = false;
            return StorageStatus::IoError;
        }
        storedData_ = data;
        hasData_ = true;
        return StorageStatus::Ok;
    }

    StorageStatus clear() override {
        storedData_.clear();
        hasData_ = false;
        return StorageStatus::Ok;
    }

    void failNextWrite() {
        failNextWrite_ = true;
    }

private:
    bool hasData_;
    bool failNextWrite_;
    std::vector<std::uint8_t> storedData_;
};

}  // namespace

int main() {
    MemoryArchiveStorage storage;
    std::vector<std::uint8_t> loaded;

    assert(storage.read(loaded) == StorageStatus::NotFound);

    const std::vector<std::uint8_t> first = {0x53, 0x48, 0x41, 0x52, 0x01};
    assert(storage.write(first) == StorageStatus::Ok);
    assert(storage.read(loaded) == StorageStatus::Ok);
    assert(loaded == first);

    const std::vector<std::uint8_t> second = {0x10, 0x20, 0x30};
    assert(storage.write(second) == StorageStatus::Ok);
    assert(storage.read(loaded) == StorageStatus::Ok);
    assert(loaded == second);

    storage.failNextWrite();
    assert(storage.write(first) == StorageStatus::IoError);
    assert(storage.read(loaded) == StorageStatus::Ok);
    assert(loaded == second);

    assert(storage.clear() == StorageStatus::Ok);
    assert(storage.read(loaded) == StorageStatus::NotFound);
    assert(storage.clear() == StorageStatus::Ok);

    return 0;
}
