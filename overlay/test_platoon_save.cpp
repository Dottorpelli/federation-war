#include "fw_platoon_save.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
int checks = 0;
void check(bool value, int line) {
    ++checks;
    if (!value) {
        std::fprintf(stderr, "Platoon Win32 save check failed at line %d (Win32 %lu)\n",
                     line, static_cast<unsigned long>(GetLastError()));
        std::exit(1);
    }
}
#define CHECK(value) check((value), __LINE__)
void write_file(const std::string& path, const char* text) {
    const HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(file != INVALID_HANDLE_VALUE);
    DWORD written = 0;
    const auto size = static_cast<DWORD>(std::strlen(text));
    CHECK(WriteFile(file, text, size, &written, nullptr) && written == size);
    CHECK(CloseHandle(file) != 0);
    WritePrivateProfileStringA(nullptr, nullptr, nullptr, path.c_str());
}
std::string read_file(const std::string& path) {
    const HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(file != INVALID_HANDLE_VALUE);
    char data[4096]{};
    DWORD read = 0;
    CHECK(ReadFile(file, data, static_cast<DWORD>(sizeof(data)), &read, nullptr) != 0);
    CHECK(CloseHandle(file) != 0);
    return std::string(data, read);
}
void set_slot(std::uint8_t* platoon, int slot, void* unit) {
    static_assert(sizeof(void*) == 4, "Native save integration is Win32");
    const auto value = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(unit));
    std::memcpy(platoon + fw031::platoon::slot_offset(slot), &value, 4);
}
}

int main() {
    using namespace fw031::platoon;
    char directory[MAX_PATH]{}, temporary[MAX_PATH]{};
    CHECK(GetTempPathA(MAX_PATH, directory) > 0);
    CHECK(GetTempFileNameA(directory, "fwp", 0, temporary) != 0);
    const std::string path = temporary;
    const std::string backup = path + ".pre-platoon28.bak";
    write_file(path, "[PLATOON]\nUnit54=Original medic\n");
    CHECK(version_from_path(path.c_str()) == 0);
    CHECK(backup_legacy_save(path.c_str()));
    CHECK(read_file(path) == read_file(backup));
    write_file(path, "[PLATOON]\nUnit54=Changed medic\n");
    CHECK(backup_legacy_save(path.c_str()));
    CHECK(read_file(backup).find("Original medic") != std::string::npos);

    alignas(4) std::array<std::uint8_t, allocation_size> platoon{};
    alignas(4) std::array<std::array<std::uint8_t, 0xbc>, 3> units{};
    for (int i = 0; i < 3; ++i) {
        set_slot(platoon.data(), 54 + i, units[static_cast<std::size_t>(i)].data());
        const int old_id = 54 + i;
        std::memcpy(units[static_cast<std::size_t>(i)].data() + 0x40, &old_id, 4);
    }
    CHECK(finish_load(platoon.data(), path.c_str()));
    for (int i = 0; i < 3; ++i) {
        CHECK(slot_word(platoon.data(), 54 + i) == 0);
        CHECK(slot_word(platoon.data(), 60 + i) ==
              reinterpret_cast<std::uintptr_t>(units[static_cast<std::size_t>(i)].data()));
        int id = 0;
        std::memcpy(&id, units[static_cast<std::size_t>(i)].data() + 0x40, 4);
        CHECK(id == 60 + i);
    }
    CHECK(!finish_load(platoon.data(), path.c_str())); // Mixed legacy/extended ownership.

    write_file(path, "[FWPlatoonV1]\nVersion=1\n[PLATOON]\nUnit63=Fourth specialist\n");
    CHECK(version_from_path(path.c_str()) == 1);
    const auto before = platoon;
    CHECK(finish_load(platoon.data(), path.c_str()));
    CHECK(platoon == before);
    CHECK(backup_legacy_save(path.c_str()));
    CHECK(read_file(backup).find("Original medic") != std::string::npos);
    for (const char* section : {"[FWPlatoonV1]\n", "[FWPlatoonV1]\nOther=1\n",
                                "[fwplatoonv1]\nVersion=\n"}) {
        write_file(path, section);
        CHECK(version_from_path(path.c_str()) == -1);
        CHECK(!finish_load(platoon.data(), path.c_str()));
        CHECK(platoon == before);
        CHECK(!backup_legacy_save(path.c_str()));
    }
    for (const char* marker : {"Version=2", "Version=-1", "Version=x", "Version=1x", "Version=",
                               "Version=123456789012345678901234567890123456789"}) {
        write_file(path, (std::string("[FWPlatoonV1]\n") + marker + "\n").c_str());
        CHECK(version_from_path(path.c_str()) == -1);
        CHECK(!finish_load(platoon.data(), path.c_str()));
        CHECK(platoon == before);
        CHECK(!backup_legacy_save(path.c_str()));
    }
    CHECK(!finish_load(nullptr, path.c_str()));
    CHECK(!backup_legacy_save(nullptr));
    CHECK(!backup_legacy_save(""));
    CHECK(DeleteFileA(path.c_str()) != 0);
    CHECK(backup_legacy_save(path.c_str())); // Fresh save has nothing to back up.
    CHECK(DeleteFileA(backup.c_str()) != 0);

    // A non-overwritable checkpoint must stop the save before the source opens.
    write_file(path, "[PLATOON]\nUnit0=Keep me\n");
    CHECK(CreateDirectoryA(backup.c_str(), nullptr) != 0);
    CHECK(!backup_legacy_save(path.c_str()));
    CHECK(read_file(path).find("Keep me") != std::string::npos);
    CHECK(RemoveDirectoryA(backup.c_str()) != 0);
    CHECK(DeleteFileA(path.c_str()) != 0);
    std::printf("Platoon Win32 save: %d checks passed\n", checks);
}
