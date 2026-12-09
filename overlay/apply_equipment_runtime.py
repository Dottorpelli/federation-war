"""Extend native reset, transfer and resupply to four equipment slots.

The unit attachment message already accepts a dynamic child list. Keep the
four-word 0x248 query ABI: its caller only needs the original two weapons.
"""
from pathlib import Path
import shutil
from typing import Callable


def apply_equipment_runtime(root: Path, change: Callable[[str, str, str], None]) -> None:
    here = Path(__file__).resolve().parent
    shutil.copyfile(here / "fw_equipment_runtime.h", root / "src/re/game/fw_equipment_runtime.h")
    shutil.copyfile(here / "test_equipment_runtime.cpp", root / "fw_equipment_runtime_tests.cpp")

    path = "src/re/game/text_42.cpp"
    change(path, '#include "re.h"', '#include "re.h"\n#include "fw_equipment_layout.h"')
    change(path, '''    int ids[2] = {-1, -1};
    uint32_t found = 0;
    int* out = ids;''', '''    // ABWEICHUNG: preserve every attached consumable across a native reset.
    int ids[fw031::equipment::device_count] = {-1, -1, -1, -1};
    uint32_t found = 0;
    int* out = ids;''')
    change(path, '''        if ((t == 0xc3 || t == 0xc4) && input_dispatch(at<int>(n, 0xcc), 0x23d, nullptr, nullptr) == 1 && found < 2) {''', '''        if ((t == 0xc3 || t == 0xc4) && input_dispatch(at<int>(n, 0xcc), 0x23d, nullptr, nullptr) == 1 &&
            found < static_cast<uint32_t>(fw031::equipment::device_count)) {''')
    change(path, '''    for (int i = 0; i < 2; ++i)
        if (ids[i] >= 0)
            input_dispatch(at<int>(at<void*>(p, 0), 0xcc), 0x240, reinterpret_cast<void*>(ids[i]), nullptr);''', '''    for (int i = 0; i < fw031::equipment::device_count; ++i)
        if (ids[i] >= 0)
            input_dispatch(at<int>(at<void*>(p, 0), 0xcc), 0x240, reinterpret_cast<void*>(ids[i]), nullptr);''')
    change(path, '''    if (slot) at<uint32_t>(reinterpret_cast<void*>(slot), 0x44) &= 0xfffffe7fu;''', '''    if (slot) fw031::equipment::clear_device_usage(reinterpret_cast<void*>(slot));''')
    change(path, '''        f[1] = -1;
        f[0] = -1;
        uint32_t cnt = 0;
        int* d = f;
        for (void* n = list_first(self() + 0xe8); n; n = list_next(self() + 0xe8, n)) {
            const int t = at<int>(n, 0x1c);
            if ((t == 0xc3 || t == 0xc4) && cnt < 2) {
                *d++ = t;
                ++cnt;
            }
        }
        for (int k = 0; k < 2; ++k)
            if (f[k] >= 0) input_dispatch(at<int>(u, 0xcc), 0x240, as_ptr(f[k]), nullptr);
        const int owner = global_5b7e90_field_94_4f0290();
        const int s2 = slot_by_field40_from_24_4b03e0(owner, at<int>(u, 0x10));
        if (s2) {
            if (f[0] != -1) at<int>(as_ptr(s2), 0x90) = f[0];
            if (f[1] != -1) at<int>(as_ptr(s2), 0x94) = f[1];
        }''', '''        // ABWEICHUNG: a separate four-slot buffer leaves the native event
        // and transform words in f untouched during the transfer.
        int devices[fw031::equipment::device_count] = {-1, -1, -1, -1};
        int count = 0;
        for (void* n = list_first(self() + 0xe8); n; n = list_next(self() + 0xe8, n)) {
            const int type = at<int>(n, 0x1c);
            if ((type == 0xc3 || type == 0xc4) && count < fw031::equipment::device_count)
                devices[count++] = type;
        }
        for (int k = 0; k < fw031::equipment::device_count; ++k)
            if (devices[k] >= 0) input_dispatch(at<int>(u, 0xcc), 0x240, as_ptr(devices[k]), nullptr);
        const int owner = global_5b7e90_field_94_4f0290();
        const int s2 = slot_by_field40_from_24_4b03e0(owner, at<int>(u, 0x10));
        if (s2) {
            for (int k = 0; k < fw031::equipment::device_count; ++k)
                if (devices[k] != -1) fw031::equipment::write_device(as_ptr(s2), k, devices[k]);
        }''')

    path = "src/re/game/text_46.cpp"
    change(path, '#include "re.h"', '#include "re.h"\n#include "fw_equipment_runtime.h"')
    change(path, '''        // FCOMP, TEST AH,1: nur bei p+0x36c >= Kosten (NaN: nein).
        if (at<int>(sl, 0x90) == 0xc3 && (at<uint8_t>(sl, 0x44) & 0x80) && at<float>(p, 0x36c) >= cost &&
            input_dispatch(at<int>(elem(), 0xcc), 0x240, 0xc3, 2) != 0) {
            at<float>(p, 0x36c) = at<float>(p, 0x36c) - cost;
            at<uint32_t>(sl, 0x44) &= 0xffffff7fu;
            dispatch_723_if_marked_4a7270();
            bt_log(reinterpret_cast<const char*>(0x5655a0));
        }
        if (at<int>(sl, 0x94) == 0xc3 && (at<uint32_t>(sl, 0x44) & 0x100u) && at<float>(p, 0x36c) >= cost &&
            input_dispatch(at<int>(elem(), 0xcc), 0x240, 0xc3, 3) != 0) {
            at<float>(p, 0x36c) = at<float>(p, 0x36c) - cost;
            at<uint32_t>(sl, 0x44) &= 0xfffffeffu;
            dispatch_723_if_marked_4a7270();
            bt_log(reinterpret_cast<const char*>(0x5655a0));
        }''', '''        // ABWEICHUNG: native gas price and admission rules, now for four slots.
        fw031::equipment::refill_consumed_gas(sl, at<float>(p, 0x36c), cost,
            [&](int logical_slot) {
                return input_dispatch(at<int>(elem(), 0xcc), 0x240, 0xc3, logical_slot);
            }, [&] {
                dispatch_723_if_marked_4a7270();
                bt_log(reinterpret_cast<const char*>(0x5655a0));
            });''')

    with (root / "CMakeLists.txt").open("a", encoding="utf-8") as out:
        out.write('''
add_executable(fw_equipment_runtime_tests fw_equipment_runtime_tests.cpp)
target_include_directories(fw_equipment_runtime_tests PRIVATE src/re/game)
''')
