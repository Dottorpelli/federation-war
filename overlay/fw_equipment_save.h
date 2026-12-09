#pragma once

#include "fw_equipment_core.h"
#include "fw_platoon_save.h"
#include <windows.h>
#include <string>

namespace fw031::equipment {

inline constexpr const char* save_section = "FWEquipmentV1";
inline constexpr const char* backup_suffix = ".pre-equipment4.bak";

// 0 means no equipment extension. Unknown, incomplete or duplicated version
// sections are never silently imported as legacy two-device saves.
inline int version_from_absolute_path(const char* absolute) {
    if (!absolute || !*absolute) return -1;
    char sections[4096]{};
    const DWORD n = GetPrivateProfileSectionNamesA(sections, static_cast<DWORD>(sizeof(sections)), absolute);
    if (n >= sizeof(sections) - 2) return -1;
    bool present = false;
    for (const char* section = sections; *section; section += std::strlen(section) + 1) {
        if (!equipment_section_name(section)) continue;
        if (present || !ascii_equal(section, save_section)) return -1;
        present = true;
    }
    if (!present) return 0;
    char marker[32]{};
    const DWORD read = GetPrivateProfileStringA(save_section, "Version", "", marker,
                                               static_cast<DWORD>(sizeof(marker)), absolute);
    return read == 1 && marker[0] == '1' ? save_version : -1;
}
inline int version_from_path(const char* path) {
    const auto absolute = platoon::save_absolute_path(path);
    return absolute.empty() ? -1 : version_from_absolute_path(absolute.c_str());
}
inline bool read_saved_loadouts(const char* absolute, SavedLoadouts& out) {
    char rows[8192]{};
    const DWORD n = GetPrivateProfileSectionA(save_section, rows, static_cast<DWORD>(sizeof(rows)), absolute);
    if (n >= sizeof(rows) - 2) return false;
    return parse_saved_section(rows, sizeof(rows), out);
}

inline void* soldier_at(void* owner, int index) noexcept {
    const auto address = static_cast<std::uintptr_t>(platoon::slot_word(owner, index));
    return reinterpret_cast<void*>(address);
}
inline const void* soldier_at(const void* owner, int index) noexcept {
    const auto address = static_cast<std::uintptr_t>(platoon::slot_word(owner, index));
    return reinterpret_cast<const void*>(address);
}

inline bool validate_save_loadouts(const void* owner, const void* catalog) noexcept {
    if (!owner) return false;
    for (int i = 0; i < platoon::total_count; ++i) {
        const void* soldier = soldier_at(owner, i);
        if (persisted_soldier(soldier) && !valid_extra(extra_loadout(soldier), catalog)) return false;
    }
    return true;
}

// Run after platoon::finish_load, so legacy specialist slots have already
// migrated. No raw unit record is enlarged in the file; the native serializer
// keeps its original 29 fields, career metadata and checksum responsibilities.
inline bool finish_load(void* owner, const char* path, const void* catalog) {
    if (!owner) return false;
    const auto absolute = platoon::save_absolute_path(path);
    if (absolute.empty()) return false;
    const int version = version_from_absolute_path(absolute.c_str());
    if (version < 0) return false;
    if (version == 0) {
        for (int i = 0; i < platoon::total_count; ++i) initialize_extra(soldier_at(owner, i));
        return true;
    }
    if (platoon::version_from_absolute_path(absolute.c_str()) != platoon::save_version) return false;
    SavedLoadouts loaded{};
    if (!read_saved_loadouts(absolute.c_str(), loaded)) return false;
    for (int i = 0; i < platoon::total_count; ++i) {
        const auto& value = loaded[static_cast<std::size_t>(i)];
        const void* soldier = soldier_at(owner, i);
        if (!valid_extra(value, catalog) || (!persisted_soldier(soldier) && !empty_extra(value))) return false;
    }
    for (int i = 0; i < platoon::total_count; ++i) {
        void* soldier = soldier_at(owner, i);
        if (soldier) apply_extra(soldier, loaded[static_cast<std::size_t>(i)], catalog);
    }
    return true;
}

inline bool backup_legacy_save(const char* path) {
    const auto absolute = platoon::save_absolute_path(path);
    if (absolute.empty()) return false;
    const DWORD attributes = GetFileAttributesA(absolute.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) return false;
    const int version = version_from_absolute_path(absolute.c_str());
    if (version == save_version) {
        SavedLoadouts loaded{};
        return platoon::version_from_absolute_path(absolute.c_str()) == platoon::save_version &&
               read_saved_loadouts(absolute.c_str(), loaded);
    }
    if (version != 0) return false;
    const auto backup = absolute + backup_suffix;
    if (CopyFileA(absolute.c_str(), backup.c_str(), TRUE)) return true;
    const DWORD error = GetLastError();
    if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) return false;
    const DWORD backup_attributes = GetFileAttributesA(backup.c_str());
    return backup_attributes != INVALID_FILE_ATTRIBUTES &&
           (backup_attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

} // namespace fw031::equipment
