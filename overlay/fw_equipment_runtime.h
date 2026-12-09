#pragma once

#include "fw_equipment_layout.h"

namespace fw031::equipment {

// Match the native supply unit: only a consumed Nerve Gas device can be
// replenished here. Each successful attachment pays the original per-item cost.
template <typename Attach, typename Notify>
inline void refill_consumed_gas(void* soldier, float& supply, float cost,
                                Attach attach, Notify notify) {
    for (int device = 0; device < device_count; ++device) {
        if (read_device(soldier, device) != 0xc3 || !device_used(soldier, device) ||
            !(supply >= cost)) continue;
        if (attach(device + weapon_count) == 0) continue;
        supply -= cost;
        set_device_used(soldier, device, false);
        notify();
    }
}

} // namespace fw031::equipment
