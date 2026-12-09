#include "fw_equipment_save.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
int checks = 0;
void check(bool value, int line) {
    ++checks;
    if (!value) {
        std::fprintf(stderr, "Equipment Win32 save check failed at line %d (Win32 %lu)\n",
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
    const auto size = static_cast<DWORD>(text.size());
    CHECK(WriteFile(file, text.data(), size, &written, nullptr) && written == size);
    CHECK(CloseHandle(file) != 0);
    WritePrivateProfileStringA(nullptr, nullptr, nullptr, path.c_str());
}
std::string read_file(const std::string& path) {
    const HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(file != INVALID_HANDLE_VALUE);
    char data[8192]{};
    DWORD read = 0;
    CHECK(ReadFile(file, data, static_cast<DWORD>(sizeof(data)), &read, nullptr) != 0);
    CHECK(CloseHandle(file) != 0);
    return std::string(data, read);
}
void set_slot(std::uint8_t* owner, int index, void* soldier) {
    static_assert(sizeof(void*) == 4, "Native save integration requires Win32 pointers");
    const auto address = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(soldier));
    std::memcpy(owner + fw031::platoon::slot_offset(index), &address, 4);
}
std::string save_text(const fw031::equipment::SavedLoadouts& values, int omitted = -1,
                      const char* version = "1", bool platoon = true) {
    std::string text = platoon ? "[FWPlatoonV1]\nVersion=1\n" : "[PLATOON]\nUnit0=Legacy\n";
    text += std::string("[FWEquipmentV1]\nVersion=") + version + "\n";
    for (int i = 0; i < fw031::platoon::total_count; ++i) {
        if (i == omitted) continue;
        const auto& value = values[static_cast<std::size_t>(i)];
        text += "Unit" + std::to_string(i) + "=" + std::to_string(value.third) + "," +
                std::to_string(value.fourth) + "\n";
    }
    return text;
}
}

int main() {
    using namespace fw031::equipment;
    char directory[MAX_PATH]{}, temporary[MAX_PATH]{};
    CHECK(GetTempPathA(MAX_PATH, directory) > 0);
    CHECK(GetTempFileNameA(directory, "fwe", 0, temporary) != 0);
    const std::string path = temporary;
    const std::string backup = path + backup_suffix;

    write_file(path, "[PLATOON]\nUnit54=Original medic\n");
    CHECK(version_from_path(path.c_str()) == 0);
    CHECK(backup_legacy_save(path.c_str()));
    CHECK(read_file(path) == read_file(backup));
    write_file(path, "[FWPlatoonV1]\nVersion=1\n[PLATOON]\nUnit63=Fourth specialist\n");
    CHECK(backup_legacy_save(path.c_str()));
    CHECK(read_file(backup).find("Original medic") != std::string::npos);

    alignas(4) std::array<std::uint8_t, fw031::platoon::allocation_size> owner{};
    alignas(4) std::array<std::array<std::uint8_t, allocation_size>, 4> soldiers{};
    const std::array<int, 4> indices{{0, 36, 60, 63}};
    for (std::size_t i = 0; i < soldiers.size(); ++i) {
        auto* soldier = soldiers[i].data();
        soldier[0] = 'A';
        write_word(soldier, 0xb8, 0xcafe0000u + static_cast<std::uint32_t>(i));
        write_word(soldier, 0x98, 0xface0000u + static_cast<std::uint32_t>(i));
        write_device(soldier, 0, 20);
        write_device(soldier, 1, 21);
        write_device(soldier, 2, 22);
        write_device(soldier, 3, 23);
        write_word(soldier, consumed_offset, 3);
        set_slot(owner.data(), indices[i], soldier);
    }
    std::vector<std::uint8_t> catalog(static_cast<std::size_t>(catalog_count * catalog_stride), 0);
    const std::uint32_t flags = 0x20;
    for (int i : {20, 21, 22, 23, 213})
        std::memcpy(catalog.data() + i * catalog_stride + catalog_flags_offset, &flags, 4);

    CHECK(finish_load(owner.data(), path.c_str(), catalog.data()));
    for (std::size_t i = 0; i < soldiers.size(); ++i) {
        CHECK(read_device(soldiers[i].data(), 2) == -1 && read_device(soldiers[i].data(), 3) == -1);
        CHECK(read_device(soldiers[i].data(), 0) == 20 && read_device(soldiers[i].data(), 1) == 21);
        CHECK(read_word(soldiers[i].data(), consumed_offset) == 0);
        CHECK(read_word(soldiers[i].data(), 0xb8) == 0xcafe0000u + i);
        CHECK(read_word(soldiers[i].data(), 0x98) == 0xface0000u + i);
    }

    SavedLoadouts values{};
    values[0] = {22, 23};
    values[36] = {23, -1};
    values[60] = {213, 22};
    values[63] = {-1, 213};
    write_file(path, save_text(values));
    CHECK(version_from_path(path.c_str()) == save_version);
    CHECK(backup_legacy_save(path.c_str()));
    for (auto& soldier : soldiers) write_word(soldier.data(), consumed_offset, 3);
    CHECK(finish_load(owner.data(), path.c_str(), catalog.data()));
    for (std::size_t i = 0; i < soldiers.size(); ++i) {
        const auto& value = values[static_cast<std::size_t>(indices[i])];
        CHECK(read_device(soldiers[i].data(), 2) == value.third);
        CHECK(read_device(soldiers[i].data(), 3) == value.fourth);
        CHECK(read_device(soldiers[i].data(), 0) == 20 && read_device(soldiers[i].data(), 1) == 21);
        CHECK(read_word(soldiers[i].data(), 0xb8) == 0xcafe0000u + i);
        CHECK(read_word(soldiers[i].data(), 0x98) == 0xface0000u + i);
        CHECK(read_word(soldiers[i].data(), consumed_offset) == 0);
    }
    CHECK(validate_save_loadouts(owner.data(), catalog.data()));
    CHECK(read_file(backup).find("Original medic") != std::string::npos);
    const auto before_bad = soldiers;

    for (const char* version : {"2", "-1", "", "x", "1x", "01", "9999999999999999999999999999999999999999"}) {
        write_file(path, save_text(values, -1, version));
        CHECK(version_from_path(path.c_str()) == -1);
        CHECK(!finish_load(owner.data(), path.c_str(), catalog.data()));
        CHECK(!backup_legacy_save(path.c_str()));
        CHECK(soldiers == before_bad);
    }
    for (const char* incomplete : {"[FWEquipmentV1]\n", "[FWEquipmentV1]\nOther=1\n"}) {
        write_file(path, incomplete);
        CHECK(version_from_path(path.c_str()) == -1);
        CHECK(!finish_load(owner.data(), path.c_str(), catalog.data()));
        CHECK(!backup_legacy_save(path.c_str()));
        CHECK(soldiers == before_bad);
    }
    write_file(path, "[FWEquipmentV2]\nVersion=2\n");
    CHECK(version_from_path(path.c_str()) == -1);
    CHECK(!finish_load(owner.data(), path.c_str(), catalog.data()));
    CHECK(!backup_legacy_save(path.c_str()));
    for (int omitted : {0, 36, 60, 63}) {
        write_file(path, save_text(values, omitted));
        CHECK(!finish_load(owner.data(), path.c_str(), catalog.data()));
        CHECK(!backup_legacy_save(path.c_str()));
        CHECK(soldiers == before_bad);
    }
    write_file(path, save_text(values, -1, "1", false));
    CHECK(!finish_load(owner.data(), path.c_str(), catalog.data()));
    CHECK(!backup_legacy_save(path.c_str()));
    CHECK(soldiers == before_bad);
    for (int bad_id : {-2, 7, 214}) {
        auto bad_values = values;
        bad_values[60].third = bad_id;
        write_file(path, save_text(bad_values));
        CHECK(!finish_load(owner.data(), path.c_str(), catalog.data()));
        CHECK(soldiers == before_bad);
    }
    auto orphan = values;
    orphan[1] = {22, 23};
    write_file(path, save_text(orphan));
    CHECK(!finish_load(owner.data(), path.c_str(), catalog.data()));
    CHECK(soldiers == before_bad);
    write_file(path, save_text(values) + "Unknown=1\n");
    CHECK(!finish_load(owner.data(), path.c_str(), catalog.data()));
    CHECK(!backup_legacy_save(path.c_str()));
    CHECK(soldiers == before_bad);

    write_device(soldiers[3].data(), 3, 7);
    CHECK(!validate_save_loadouts(owner.data(), catalog.data()));
    write_device(soldiers[3].data(), 3, 213);
    CHECK(validate_save_loadouts(owner.data(), catalog.data()));
    CHECK(!validate_save_loadouts(nullptr, catalog.data()));
    CHECK(!finish_load(nullptr, path.c_str(), catalog.data()));
    CHECK(!backup_legacy_save(nullptr) && !backup_legacy_save(""));

    CHECK(DeleteFileA(path.c_str()) != 0);
    CHECK(backup_legacy_save(path.c_str()));
    CHECK(DeleteFileA(backup.c_str()) != 0);
    write_file(path, "[FWPlatoonV1]\nVersion=1\n[PLATOON]\nUnit0=Preserve this save\n");
    CHECK(CreateDirectoryA(backup.c_str(), nullptr) != 0);
    CHECK(!backup_legacy_save(path.c_str()));
    CHECK(read_file(path).find("Preserve this save") != std::string::npos);
    CHECK(RemoveDirectoryA(backup.c_str()) != 0);
    CHECK(DeleteFileA(path.c_str()) != 0);
    std::printf("Equipment Win32 save: %d checks passed\n", checks);
}
