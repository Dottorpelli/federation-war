#pragma once

#include "fw_equipment_extensions_rules.h"
#include "fw_equipment_save.h"
#include <windows.h>
#include <string>

namespace fw031::equipment_extensions {

inline int version_from_absolute_path(const char* absolute) {
    if (!absolute || !*absolute) return -1;
    char sections[4096]{};
    const DWORD n = GetPrivateProfileSectionNamesA(sections, static_cast<DWORD>(sizeof(sections)), absolute);
    if (n >= sizeof(sections) - 2) return -1;
    bool present = false;
    for (const char* section = sections; *section; section += std::strlen(section) + 1) {
        if (!comm_section_name(section)) continue;
        if (present || !equipment::ascii_equal(section, save_section)) return -1;
        present = true;
    }
    if (!present) return 0;
    char marker[32]{};
    const DWORD count = GetPrivateProfileStringA(save_section, "Version", "", marker,
                                                static_cast<DWORD>(sizeof(marker)), absolute);
    return count == 1 && marker[0] == '1' ? save_version : -1;
}
inline int version_from_path(const char* path) {
    const auto absolute = platoon::save_absolute_path(path);
    return absolute.empty() ? -1 : version_from_absolute_path(absolute.c_str());
}
inline bool read_saved(const char* absolute, SavedComm& out) {
    char rows[4096]{};
    const DWORD n = GetPrivateProfileSectionA(save_section, rows, static_cast<DWORD>(sizeof(rows)), absolute);
    if (n >= sizeof(rows) - 2) return false;
    return parse_saved_section(rows, sizeof(rows), out);
}
// Called after native loading, roster migration, FWEquipmentV1 and career
// metadata. Native device IDs remain untouched by the extension on every path.
inline bool finish_load(void* owner, const char* path) {
    if (!owner) return false;
    const auto absolute = platoon::save_absolute_path(path);
    if (absolute.empty()) return false;
    const int version = version_from_absolute_path(absolute.c_str());
    if (version < 0) return false;
    SavedComm values{};
    if (version != 0) {
        if (platoon::version_from_absolute_path(absolute.c_str()) != platoon::save_version ||
            equipment::version_from_absolute_path(absolute.c_str()) != equipment::save_version ||
            !read_saved(absolute.c_str(), values)) return false;
    }
    return apply_saved(owner, values);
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
        SavedComm values{};
        return platoon::version_from_absolute_path(absolute.c_str()) == platoon::save_version &&
            equipment::version_from_absolute_path(absolute.c_str()) == equipment::save_version &&
            read_saved(absolute.c_str(), values);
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
inline bool prepare_save(void* owner, const char* path) {
    return validate_loadouts(owner) && backup_legacy_save(path) && revalidate(owner);
}
inline std::uint32_t saved_word(const void* owner, const void* soldier) noexcept {
    return equipment::persisted_soldier(soldier) && has_comm(owner, soldier)
        ? equipment::read_word(soldier, equipment::comm_offset) : 0u;
}

} // namespace fw031::equipment_extensions
