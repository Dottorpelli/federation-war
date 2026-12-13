#pragma once
#include <limits>

namespace {
// Run the actual supply routine with the capacity fixture's native grant and
// debit path. Unexpected sound/visual transitions fail in the fixture too.
void verify_supply_radius() {
    auto visit = [](float footprint, float dx, float dy, float dz, bool admitted,
                    int flags = 0x10000, int party = 1, int key = 10) {
        reset();
        add_weapon(190);
        deploy(190);
        at(ammo_reserves[7].data(), 0x68) = 0;
        const int before = ammo_grants;
        void* const drop = ammo_supply_body.data();
        void* const unit = ammo_body.data();
        at<float>(drop, 0xa4) = footprint;
        at<float>(drop, 0x20) = -20.f;
        at<float>(drop, 0x24) = 11.f;
        at<float>(drop, 0x28) = 4.f;
        at<float>(unit, 0x20) = dx - 20.f;
        at<float>(unit, 0x24) = dy + 11.f;
        at<float>(unit, 0x28) = dz + 4.f;
        at(unit, 0x18) = flags;
        at(unit, 0x14) = party;
        at(unit, 0x10) = key;
        at(ammo_supply.data(), 0x37c) = admitted ? 1 : 0;
        at<float>(ammo_supply.data(), 0x36c) = 50.f;
        for (int tick = 0; tick < 2; ++tick) {
            CHECK(unit_refill_in_range_46d0d0(ammo_supply.data()) == (admitted ? 1 : 0));
            CHECK(reserve(7) == (admitted ? 1 : 0));
            CHECK(ammo_grants == before + (admitted ? 1 : 0));
            CHECK(at<float>(ammo_supply.data(), 0x36c) == (admitted ? 0.f : 50.f));
            CHECK(at<float>(drop, 0xa4) == footprint);
        }
    };
    // Footprint 0.5 + native 4.5: 5 becomes 10. Include slopes, exact
    // tangency, out-of-range candidates, and a different footprint.
    visit(.5f, 0.f, 0.f, 0.f, true);
    visit(.5f, -5.f, 0.f, 0.f, true);
    visit(.5f, 6.f, -7.f, 3.f, true);
    visit(.5f, 0.f, 9.99f, 0.f, true);
    visit(.5f, 6.f, 8.f, 0.f, false);
    visit(.5f, 6.f, -7.f, 4.f, false);
    visit(.5f, 0.f, 0.f, 10.01f, false);
    visit(2.f, -12.9f, 0.f, 0.f, true);
    visit(2.f, 13.f, 0.f, 0.f, false);
    visit(.5f, (std::numeric_limits<float>::quiet_NaN)(), 0.f, 0.f, false);
    visit(.5f, 8.f, 0.f, 0.f, false, 0);
    visit(.5f, 8.f, 0.f, 0.f, false, 0x10040);
    visit(.5f, 8.f, 0.f, 0.f, false, 0x10000, 2);
    visit(.5f, 8.f, 0.f, 0.f, false, 0x10000, 1, 20);
}
} // namespace
