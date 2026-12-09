#include "fw_ammo_capacity.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>

namespace {
int checks = 0;
void check(bool good, int line) {
    ++checks;
    if (!good) {
        std::fprintf(stderr, "Ammo capacity check failed at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(value) check((value), __LINE__)
}

int main() {
    namespace ammo = fw031::ammo_capacity;
    constexpr unsigned weapon = 0xea012209u;
    constexpr unsigned magazine = 0xe00100c0u;
    struct Example { int before; int after; };
    for (const auto example : {Example{1, 1}, Example{2, 3}, Example{4, 5},
                               Example{5, 7}, Example{8, 10}, Example{10, 13},
                               Example{15, 20}, Example{20, 26}})
        CHECK(ammo::carrying_allowance(example.before, weapon, magazine, 150.0f) == example.after);
    CHECK(ammo::carrying_allowance(0, weapon, magazine, 150.0f) == 0);
    CHECK(ammo::carrying_allowance(-1, weapon, magazine, 150.0f) == -1);
    CHECK(ammo::carrying_allowance((std::numeric_limits<int>::min)(), weapon, magazine, 150.0f) ==
          (std::numeric_limits<int>::min)());
    CHECK(ammo::carrying_allowance((std::numeric_limits<int>::max)(), weapon, magazine, 150.0f) ==
          ammo::maximum_per_weapon);
    CHECK(ammo::carrying_allowance(ammo::maximum_per_weapon, weapon, magazine, 150.0f) ==
          ammo::maximum_per_weapon);
    CHECK(ammo::maximum_per_weapon * 2 <= (std::numeric_limits<int>::max)());
    // Enemy attacks, equipment charges, ammunition rows and unlimited weapons
    // retain their native values even if a mod supplies unusual clip fields.
    CHECK(ammo::carrying_allowance(5, 0x80022208u, magazine, 150.0f) == 5);
    CHECK(ammo::carrying_allowance(5, weapon | 0x20u, magazine, 150.0f) == 5);
    CHECK(ammo::carrying_allowance(5, 0x80010021u, magazine, 150.0f) == 5);
    CHECK(ammo::carrying_allowance(5, magazine, magazine, 150.0f) == 5);
    CHECK(ammo::carrying_allowance(5, weapon, 0u, 150.0f) == 5);
    for (float rounds : {0.0f, -1.0f, (std::numeric_limits<float>::infinity)(),
                         (std::numeric_limits<float>::quiet_NaN)()})
        CHECK(ammo::carrying_allowance(5, weapon, magazine, rounds) == 5);
    CHECK(ammo::valid_type(0) && ammo::valid_type(213));
    CHECK(!ammo::valid_type(-1) && !ammo::valid_type(214));
    std::printf("Ammo capacity: %d checks passed\n", checks);
    return 0;
}
