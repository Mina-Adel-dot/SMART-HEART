#include "smart_heart/dual_slot_archive_storage.hpp"

#include <cassert>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <vector>

using namespace smart_heart::core;

class FakeArchiveFileSystem : public IArchiveFileSystem {
public:
    std::map<std::string, std::vector<std::uint8_t> > files;

    bool available = true;
    bool partialWrite = false;

    std::string readFailurePath;
    std::string partialWritePath;
    std::string corruptWritePath;
    std::string removeFailurePath;
    std::string renameFailurePath;
    std::string readFailureAfterRenamePath;
    bool renameCompleted = false;

    ArchiveFileStatus readFile(
        const std::string& path,
        std::vector<std::uint8_t>& data) override {
        if (!available || path == readFailurePath) {
            return ArchiveFileStatus::IoError;
        }

        if (renameCompleted && path == readFailureAfterRenamePath) {
            renameCompleted = false;
            return ArchiveFileStatus::IoError;
        }

        const auto it = files.find(path);
        if (it == files.end()) {
            return ArchiveFileStatus::NotFound;
        }

        data = it->second;
        return ArchiveFileStatus::Ok;
    }

    ArchiveFileStatus writeFile(
        const std::string& path,
        const std::vector<std::uint8_t>& data) override {
        if (!available) {
            return ArchiveFileStatus::IoError;
        }

        if (partialWrite && path == partialWritePath) {
            files[path] = std::vector<std::uint8_t>(
                data.begin(), data.begin() + data.size() / 2U);
            return ArchiveFileStatus::IoError;
        }

        files[path] = data;

        if (path == corruptWritePath && !files[path].empty()) {
            files[path][0] ^= 0xFFU;
        }

        return ArchiveFileStatus::Ok;
    }

    ArchiveFileStatus removeFile(
        const std::string& path) override {
        if (!available || path == removeFailurePath) {
            return ArchiveFileStatus::IoError;
        }

        const auto it = files.find(path);
        if (it == files.end()) {
            return ArchiveFileStatus::NotFound;
        }

        files.erase(it);
        return ArchiveFileStatus::Ok;
    }

    ArchiveFileStatus renameFile(
        const std::string& from,
        const std::string& to) override {
        if (!available || from == renameFailurePath) {
            return ArchiveFileStatus::IoError;
        }

        const auto it = files.find(from);
        if (it == files.end()) {
            return ArchiveFileStatus::NotFound;
        }

        files[to] = it->second;
        files.erase(it);
        renameCompleted = (to == readFailureAfterRenamePath);
        return ArchiveFileStatus::Ok;
    }
};

static void appendU32(
    std::vector<std::uint8_t>& output,
    std::uint32_t value) {
    output.push_back(static_cast<std::uint8_t>(value));
    output.push_back(static_cast<std::uint8_t>(value >> 8));
    output.push_back(static_cast<std::uint8_t>(value >> 16));
    output.push_back(static_cast<std::uint8_t>(value >> 24));
}

static std::uint32_t crc32(
    const std::uint8_t* data,
    std::size_t size) {
    std::uint32_t crc = 0xFFFFFFFFU;

    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];

        for (unsigned bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }

    return ~crc;
}

static std::vector<std::uint8_t> makeRecord(
    const std::vector<std::uint8_t>& payload,
    std::uint32_t generation) {
    std::vector<std::uint8_t> record;

    record.push_back('S');
    record.push_back('H');
    record.push_back('L');
    record.push_back('S');
    record.push_back(1U);

    appendU32(record, generation);
    appendU32(record, static_cast<std::uint32_t>(payload.size()));

    std::vector<std::uint8_t> integrity(
        record.begin() + 4, record.end());
    integrity.insert(
        integrity.end(), payload.begin(), payload.end());

    appendU32(record, crc32(integrity.data(), integrity.size()));
    record.insert(record.end(), payload.begin(), payload.end());

    return record;
}

static void assertRead(
    DualSlotArchiveStorage& storage,
    const std::vector<std::uint8_t>& expected) {
    std::vector<std::uint8_t> actual;
    assert(storage.read(actual) == StorageStatus::Ok);
    assert(actual == expected);
}

static void testFirstWriteAndFormat() {
    FakeArchiveFileSystem fs;
    DualSlotArchiveStorage storage(fs);

    const std::vector<std::uint8_t> payload = {1U, 2U, 3U};

    std::vector<std::uint8_t> emptyOutput;
    assert(storage.read(emptyOutput) == StorageStatus::NotFound);

    assert(storage.write(payload) == StorageStatus::Ok);
    assertRead(storage, payload);

    const auto it = fs.files.find("/archive.a");
    assert(it != fs.files.end());
    assert(it->second.size() >= 17U);
    assert(it->second[0] == 'S');
    assert(it->second[1] == 'H');
    assert(it->second[2] == 'L');
    assert(it->second[3] == 'S');
}

static void testReplacement() {
    FakeArchiveFileSystem fs;
    DualSlotArchiveStorage storage(fs);

    const std::vector<std::uint8_t> first = {10U, 20U};
    const std::vector<std::uint8_t> second = {30U, 40U, 50U};

    assert(storage.write(first) == StorageStatus::Ok);
    assert(storage.write(second) == StorageStatus::Ok);
    assertRead(storage, second);

    assert(fs.files.find("/archive.a") != fs.files.end());
    assert(fs.files.find("/archive.b") != fs.files.end());
}

static void testInactiveSlotRemoveFailurePreservesArchive() {
    FakeArchiveFileSystem fs;
    DualSlotArchiveStorage storage(fs);

    const std::vector<std::uint8_t> first = {10U, 20U};
    const std::vector<std::uint8_t> second = {30U, 40U, 50U};
    const std::vector<std::uint8_t> third = {60U, 70U, 80U};

    assert(storage.write(first) == StorageStatus::Ok);
    assert(storage.write(second) == StorageStatus::Ok);

    // The first archive is now in the inactive slot.
    fs.removeFailurePath = "/archive.a";

    assert(storage.write(third) == StorageStatus::IoError);

    // The previously committed archive must remain readable.
    assertRead(storage, second);

    // The failed removal must not delete the old slot.
    assert(fs.files.find("/archive.a") != fs.files.end());
    assert(fs.files.find("/archive.b") != fs.files.end());
}
static void testFinalVerificationReadFailure() {
    FakeArchiveFileSystem fs;
    DualSlotArchiveStorage storage(fs);

    const std::vector<std::uint8_t> first = {10U, 20U};
    const std::vector<std::uint8_t> second = {30U, 40U};
    const std::vector<std::uint8_t> third = {50U, 60U};

    assert(storage.write(first) == StorageStatus::Ok);
    assert(storage.write(second) == StorageStatus::Ok);

    // The next write targets archive A.
    // Its final verification read will fail after rename succeeds.
    fs.readFailureAfterRenamePath = "/archive.a";

    assert(storage.write(third) == StorageStatus::IoError);

    // The new archive was renamed successfully.
    assert(fs.files.find("/archive.a") != fs.files.end());
    assert(fs.files.find("/archive.b") != fs.files.end());

    // A subsequent read should recover the newest valid generation.
    assertRead(storage, third);
}
static void testPartialWritePreservesCommittedArchive() {
    FakeArchiveFileSystem fs;
    DualSlotArchiveStorage storage(fs);

    const std::vector<std::uint8_t> original = {1U, 2U, 3U};
    const std::vector<std::uint8_t> replacement = {9U, 8U, 7U};

    assert(storage.write(original) == StorageStatus::Ok);

    fs.partialWrite = true;
    fs.partialWritePath = "/archive.tmp";

    assert(storage.write(replacement) == StorageStatus::IoError);
    assertRead(storage, original);
}

static void testCorruptTemporaryWritePreservesArchive() {
    FakeArchiveFileSystem fs;
    DualSlotArchiveStorage storage(fs);

    const std::vector<std::uint8_t> original = {4U, 5U};
    const std::vector<std::uint8_t> replacement = {6U, 7U};

    assert(storage.write(original) == StorageStatus::Ok);

    fs.corruptWritePath = "/archive.tmp";

    assert(storage.write(replacement) == StorageStatus::IoError);
    assertRead(storage, original);
}

static void testRenameFailurePreservesArchive() {
    FakeArchiveFileSystem fs;
    DualSlotArchiveStorage storage(fs);

    const std::vector<std::uint8_t> original = {11U};
    const std::vector<std::uint8_t> replacement = {22U};

    assert(storage.write(original) == StorageStatus::Ok);

    fs.renameFailurePath = "/archive.tmp";

    assert(storage.write(replacement) == StorageStatus::IoError);
    assertRead(storage, original);
}

static void testCorruptInactiveSlotRecovery() {
    FakeArchiveFileSystem fs;

    const std::vector<std::uint8_t> original = {1U, 3U, 5U};
    fs.files["/archive.a"] = makeRecord(original, 4U);
    fs.files["/archive.b"] = {0U, 1U, 2U, 3U};

    DualSlotArchiveStorage storage(fs);

    assertRead(storage, original);

    const std::vector<std::uint8_t> replacement = {2U, 4U, 6U};
    assert(storage.write(replacement) == StorageStatus::Ok);
    assertRead(storage, replacement);
}

static void testBothCorruptSlotsFailClosed() {
    FakeArchiveFileSystem fs;
    fs.files["/archive.a"] = {1U, 2U, 3U};
    fs.files["/archive.b"] = {4U, 5U, 6U};

    DualSlotArchiveStorage storage(fs);
    std::vector<std::uint8_t> output;

    assert(storage.read(output) == StorageStatus::IoError);
    assert(storage.write({7U, 8U}) == StorageStatus::IoError);
}

static void testReadFailureFailsClosed() {
    FakeArchiveFileSystem fs;
    fs.files["/archive.a"] = makeRecord({1U}, 1U);

    DualSlotArchiveStorage storage(fs);
    fs.readFailurePath = "/archive.b";

    std::vector<std::uint8_t> output;
    assert(storage.read(output) == StorageStatus::IoError);
    assert(storage.write({2U}) == StorageStatus::IoError);
}

static void testEqualGenerationConflictFailsClosed() {
    FakeArchiveFileSystem fs;

    fs.files["/archive.a"] = makeRecord({1U}, 5U);
    fs.files["/archive.b"] = makeRecord({2U}, 5U);

    DualSlotArchiveStorage storage(fs);
    std::vector<std::uint8_t> output;

    assert(storage.read(output) == StorageStatus::IoError);
    assert(storage.write({3U}) == StorageStatus::IoError);
}

static void testGenerationOverflow() {
    FakeArchiveFileSystem fs;

    fs.files["/archive.a"] = makeRecord(
        {1U},
        std::numeric_limits<std::uint32_t>::max());

    DualSlotArchiveStorage storage(fs);

    assert(storage.write({2U}) == StorageStatus::IoError);

    std::vector<std::uint8_t> output;
    assert(storage.read(output) == StorageStatus::Ok);
    assert(output == std::vector<std::uint8_t>{1U});
}

static void testMaximumPayloadAndOversize() {
    FakeArchiveFileSystem fs;
    DualSlotArchiveStorage storage(fs);

    const std::vector<std::uint8_t> maximum(64U * 1024U, 0x5AU);
    assert(storage.write(maximum) == StorageStatus::Ok);
    assertRead(storage, maximum);

    const std::vector<std::uint8_t> oversized(64U * 1024U + 1U, 0x5AU);
    assert(storage.write(oversized) == StorageStatus::IoError);
    assertRead(storage, maximum);
}

static void testMissingCardFailsClosed() {
    FakeArchiveFileSystem fs;
    DualSlotArchiveStorage storage(fs);

    fs.available = false;

    std::vector<std::uint8_t> output;
    assert(storage.read(output) == StorageStatus::IoError);
    assert(storage.write({1U}) == StorageStatus::IoError);
    assert(storage.clear() == StorageStatus::IoError);
}

static void testTemporaryFileIsNotCommitted() {
    FakeArchiveFileSystem fs;
    fs.files["/archive.tmp"] = makeRecord({1U, 2U}, 99U);

    DualSlotArchiveStorage storage(fs);
    std::vector<std::uint8_t> output;

    assert(storage.read(output) == StorageStatus::NotFound);
}

static void testClear() {
    FakeArchiveFileSystem fs;
    DualSlotArchiveStorage storage(fs);

    assert(storage.write({1U, 2U}) == StorageStatus::Ok);
    assert(storage.clear() == StorageStatus::Ok);

    std::vector<std::uint8_t> output;
    assert(storage.read(output) == StorageStatus::NotFound);
}

int main() {
    testFirstWriteAndFormat();
    testReplacement();
    testInactiveSlotRemoveFailurePreservesArchive();
    testFinalVerificationReadFailure();
    testPartialWritePreservesCommittedArchive();
    testCorruptTemporaryWritePreservesArchive();
    testRenameFailurePreservesArchive();
    testCorruptInactiveSlotRecovery();
    testBothCorruptSlotsFailClosed();
    testReadFailureFailsClosed();
    testEqualGenerationConflictFailsClosed();
    testGenerationOverflow();
    testMaximumPayloadAndOversize();
    testMissingCardFailsClosed();
    testTemporaryFileIsNotCommitted();
    testClear();

    return 0;
}


