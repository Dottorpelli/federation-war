#pragma once

#include "fw_platoon_layout.h"
#include <windows.h>
#include <cstdlib>
#include <string>

namespace fw031::platoon {

inline std::string save_absolute_path(const char* path) {
    if (!path || !*path) return {};
    char absolute[4096]{};
    const DWORD n = GetFullPathNameA(path, static_cast<DWORD>(sizeof(absolute)), absolute, nullptr);
    return n > 0 && n < sizeof(absolute) ? std::string(absolute) : std::string();
}

// 0 is the native 57-slot format, 1 is this extension, -1 is unsupported.
// A malformed marker must never be treated as an old save and rearranged.
inline int version_from_absolute_path(const char* absolute) {
    if (!absolute || !*absolute) return -1;
    char sections[4096]{};
    const DWORD section_size = GetPrivateProfileSectionNamesA(
        sections, static_cast<DWORD>(sizeof(sections)), absolute);
    if (section_size >= sizeof(sections) - 2) return -1;
    bool present = false;
    for (const char* section = sections; *section; section += std::strlen(section) + 1)
        if (lstrcmpiA(section, "FWPlatoonV1") == 0) present = true;
    if (!present) return 0;
    char marker[32]{};
    const DWORD n = GetPrivateProfileStringA("FWPlatoonV1", "Version", "", marker,
                                           static_cast<DWORD>(sizeof(marker)), absolute);
    if (n == 0) return -1;
    if (n >= sizeof(marker) - 1) return -1;
    char* end = nullptr;
    const long version = std::strtol(marker, &end, 10);
    return end != marker && *end == '\0' && version == save_version ? save_version : -1;
}

inline int version_from_path(const char* path) {
    const auto absolute = save_absolute_path(path);
    return absolute.empty() ? -1 : version_from_absolute_path(absolute.c_str());
}

inline std::uint32_t slot_word(const void* platoon, int slot) noexcept {
    std::uint32_t value = 0;
    if (platoon && valid_slot(slot))
        std::memcpy(&value, static_cast<const std::uint8_t*>(platoon) + slot_offset(slot), 4);
    return value;
}

// Called only for a newly constructed or freshly loaded platoon. In-mission
// field +0x40 is a live unit ID, so migration is deliberately not a draw hook.
inline void import_legacy_template(void* platoon) noexcept {
    migrate_legacy_slots(platoon);
    for (int i = 0; i < 3; ++i) {
        const int slot = specialist_first + i;
        const auto address = static_cast<std::uintptr_t>(slot_word(platoon, slot));
        if (address)
            std::memcpy(reinterpret_cast<std::uint8_t*>(address) + 0x40, &slot, 4);
    }
}

inline bool finish_load(void* platoon, const char* path) {
    if (!platoon) return false;
    const int version = version_from_path(path);
    if (version == save_version) return true;
    if (version != 0) return false;
    // Old files cannot contain additional owners. Reject a mixed/unversioned
    // extension instead of overwriting or leaking any already loaded soldier.
    for (int i = legacy_total_count; i < total_count; ++i)
        if (slot_word(platoon, i) != 0) return false;
    import_legacy_template(platoon);
    return true;
}

inline bool backup_legacy_save(const char* path) {
    const auto absolute = save_absolute_path(path);
    if (absolute.empty()) return false;
    const DWORD attributes = GetFileAttributesA(absolute.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) return false;
    const int version = version_from_absolute_path(absolute.c_str());
    if (version == save_version) return true;
    if (version != 0) return false;
    const auto backup = absolute + ".pre-platoon28.bak";
    // TRUE preserves the first checkpoint across all future saves.
    if (CopyFileA(absolute.c_str(), backup.c_str(), TRUE)) return true;
    const DWORD error = GetLastError();
    if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) return false;
    const DWORD backup_attributes = GetFileAttributesA(backup.c_str());
    return backup_attributes != INVALID_FILE_ATTRIBUTES &&
           (backup_attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

} // namespace fw031::platoon
