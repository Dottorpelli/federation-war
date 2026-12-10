#include "fw_equipment_extensions_save.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
int checks = 0;
void check(bool value, int line) {
    ++checks;
    if (!value) {
        std::fprintf(stderr, "COMM Win32 save check failed at line %d (Win32 %lu)\n",
            line, static_cast<unsigned long>(GetLastError()));
        std::exit(1);
    }
}
#define CHECK(value) check((value), __LINE__)
void write_file(const std::string& path, const std::string& text) {
    const HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(file != INVALID_HANDLE_VALUE);
    DWORD written = 0;
    CHECK(WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr));
    CHECK(written == text.size());
    CHECK(CloseHandle(file));
    WritePrivateProfileStringA(nullptr, nullptr, nullptr, path.c_str());
}
std::string read_file(const std::string& path) {
    const HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(file != INVALID_HANDLE_VALUE);
    char data[8192]{};
    DWORD read = 0;
    CHECK(ReadFile(file, data, static_cast<DWORD>(sizeof(data)), &read, nullptr));
    CHECK(CloseHandle(file));
    return std::string(data, read);
}
std::string save_text(int comm_word, int owner = 36, int omitted = -1, const char* version = "1") {
    std::string text = "[FWPlatoonV1]\nVersion=1\n[FWEquipmentV1]\nVersion=1\n";
    for (int i = 0; i < fw031::platoon::total_count; ++i)
        text += "Unit" + std::to_string(i) + "=-1,-1\n";
    text += std::string("[FWCommV1]\nVersion=") + version + "\n";
    for (int i = 0; i < fw031::platoon::total_count; ++i) {
        if (i == omitted) continue;
        text += "Unit" + std::to_string(i) + "=" + std::to_string(i == owner ? comm_word : 0) + "\n";
    }
    return text;
}
}

int main() {
    namespace eq = fw031::equipment;
    namespace comm = fw031::equipment_extensions;
    static_assert(sizeof(void*) == 4, "Native save integration requires Win32 pointers");
    char directory[MAX_PATH]{}, temporary[MAX_PATH]{};
    CHECK(GetTempPathA(MAX_PATH, directory) > 0);
    CHECK(GetTempFileNameA(directory, "fwc", 0, temporary) != 0);
    const std::string path = temporary, backup = path + comm::backup_suffix;
    std::array<std::uint8_t, fw031::platoon::allocation_size> owner{};
    std::array<std::array<std::uint8_t, eq::allocation_size>, 2> soldiers{};
    for (int i = 0; i < 2; ++i) {
        auto* soldier = soldiers[static_cast<std::size_t>(i)].data();
        soldier[0] = static_cast<std::uint8_t>('A' + i);
        eq::clear_loadout(soldier);
        eq::write_word(soldier, 0x54, 4);
        const auto word = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(soldier));
        std::memcpy(owner.data() + fw031::platoon::slot_offset(36 + i), &word, 4);
    }
    void* const commander = soldiers[0].data();
    write_file(path, "[PLATOON]\nUnit0=Original save\n");
    CHECK(comm::version_from_path(path.c_str()) == 0);
    CHECK(comm::set_comm(owner.data(), commander, 2));
    CHECK(comm::finish_load(owner.data(), path.c_str()));
    CHECK(comm::comm_slot(commander) == -1);
    CHECK(comm::backup_legacy_save(path.c_str()));
    CHECK(read_file(path) == read_file(backup));

    for (int slot = 0; slot < eq::device_count; ++slot) {
        write_file(path, save_text(slot + 1));
        CHECK(comm::version_from_path(path.c_str()) == 1);
        CHECK(comm::finish_load(owner.data(), path.c_str()));
        CHECK(comm::is_comm_slot(commander, slot));
        CHECK(eq::read_device(commander, slot) == -1);
        CHECK(comm::saved_word(owner.data(), commander) == static_cast<unsigned>(slot + 1));
        CHECK(comm::prepare_save(owner.data(), path.c_str()));
    }
    CHECK(read_file(backup).find("Original save") != std::string::npos);
    const auto before_bad = soldiers;
    for (const char* version : {"2", "", "01", "1x", "999999999999999999999"}) {
        write_file(path, save_text(1, 36, -1, version));
        CHECK(comm::version_from_path(path.c_str()) == -1);
        CHECK(!comm::finish_load(owner.data(), path.c_str()));
        CHECK(!comm::backup_legacy_save(path.c_str()));
        CHECK(soldiers == before_bad);
    }
    for (int omitted : {0, 36, 63}) {
        write_file(path, save_text(1, 36, omitted));
        CHECK(!comm::finish_load(owner.data(), path.c_str()));
        CHECK(!comm::backup_legacy_save(path.c_str()));
        CHECK(soldiers == before_bad);
    }
    for (int invalid : {-1, 5, 214}) {
        write_file(path, save_text(invalid));
        CHECK(!comm::finish_load(owner.data(), path.c_str()));
        CHECK(soldiers == before_bad);
    }
    for (int wrong_owner : {0, 37, 63}) {
        write_file(path, save_text(1, wrong_owner));
        CHECK(!comm::finish_load(owner.data(), path.c_str()));
        CHECK(soldiers == before_bad);
    }
    write_file(path, save_text(1) + "Unknown=1\n");
    CHECK(!comm::finish_load(owner.data(), path.c_str()));
    CHECK(!comm::backup_legacy_save(path.c_str()));
    CHECK(soldiers == before_bad);
    write_file(path, "[FWCommV2]\nVersion=2\n");
    CHECK(comm::version_from_path(path.c_str()) == -1);
    CHECK(!comm::finish_load(owner.data(), path.c_str()));
    CHECK(!comm::backup_legacy_save(path.c_str()));
    CHECK(soldiers == before_bad);
    write_file(path, save_text(1));
    eq::write_device(commander, 0, 208);
    const auto conflict = soldiers;
    CHECK(!comm::finish_load(owner.data(), path.c_str()));
    CHECK(soldiers == conflict && eq::read_device(commander, 0) == 208);
    eq::write_device(commander, 0, -1);
    eq::write_word(commander, 0x54, 3);
    const auto junior = soldiers;
    CHECK(!comm::finish_load(owner.data(), path.c_str()) && soldiers == junior);
    eq::write_word(commander, 0x54, 4);
    eq::write_word(commander, 0x44, 2);
    const auto dead = soldiers;
    CHECK(!comm::finish_load(owner.data(), path.c_str()) && soldiers == dead);
    eq::write_word(commander, 0x44, 0);
    CHECK(comm::finish_load(owner.data(), path.c_str()));
    CHECK(comm::is_comm_slot(commander, 0));
    write_file(path, "[FWPlatoonV1]\nVersion=1\n");
    CHECK(comm::finish_load(owner.data(), path.c_str()));
    CHECK(comm::comm_slot(commander) == -1);
    CHECK(!comm::finish_load(nullptr, path.c_str()));
    CHECK(!comm::backup_legacy_save(nullptr) && !comm::backup_legacy_save(""));
    CHECK(DeleteFileA(path.c_str()));
    CHECK(comm::backup_legacy_save(path.c_str()));
    CHECK(DeleteFileA(backup.c_str()));
    write_file(path, "[PLATOON]\nUnit0=Preserve original\n");
    CHECK(CreateDirectoryA(backup.c_str(), nullptr));
    CHECK(!comm::backup_legacy_save(path.c_str()));
    CHECK(read_file(path).find("Preserve original") != std::string::npos);
    CHECK(RemoveDirectoryA(backup.c_str()));
    CHECK(DeleteFileA(path.c_str()));
    std::printf("COMM Win32 save: %d checks passed\n", checks);
}
