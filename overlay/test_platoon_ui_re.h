#pragma once
#include <cstdint>
#ifndef _MSC_VER
#define __cdecl
#endif
// Test-only original-function resolver. The production header is included
// unchanged; no game image or fixed virtual addresses are mapped by this test.
namespace fw_platoon_ui_test { std::uintptr_t resolve(std::uint32_t address); }
namespace re {
template<class F> inline F* orig(std::uint32_t address) {
    return reinterpret_cast<F*>(fw_platoon_ui_test::resolve(address));
}
template<class T> inline T& global(std::uint32_t) { static T value{}; return value; }
}
