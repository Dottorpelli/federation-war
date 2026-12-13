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
    CHECK(ammo::carried(6, 1) == 7 && ammo::carried(24, 2) == 26);
    CHECK(ammo::carried((std::numeric_limits<int>::max)(), 2) == (std::numeric_limits<int>::max)());
    CHECK(ammo::pool_fraction(24, 150, 300, 26, 150, true) == 1.0);
    CHECK(ammo::pool_fraction(24, 150, 299, 26, 150, true) == 3899.0 / 3900.0);
    CHECK(ammo::pool_fraction(11, 150, 300, 26, 150, true) == 0.5);
    CHECK(ammo::pool_fraction(0, 150, 150, 26, 150, false) == 0.0);
    CHECK(ammo::pool_fraction(7, 150, 150, 7, 150, true) == 1.0);
    CHECK(ammo::pool_fraction(0, 150, 0, 0, 150, true) == 0.0);
    float budget = 100.f;
    CHECK(ammo::pay_fraction(budget, 50.f, false, 0.5, 100.f) && budget == 75.f);
    CHECK(ammo::pay_fraction(budget, 50.f, true, 1.0, 100.f) && budget == 50.f);
    CHECK(!ammo::pay_fraction(budget, -1.f, true, 0.1, 100.f) && budget == 50.f);
    CHECK(!ammo::pay_fraction(budget, 150.f, false, 1.0, 100.f) && budget == 50.f);
    CHECK(ammo::pay_fraction(budget, 50.f, false, 1.0, 100.f) && budget == 0.f);
    CHECK(!ammo::pay_fraction(budget, 50.f, false, 1.0 / 150, 100.f) && budget == 0.f);
    const float exact = 50.f + 50.f / 150.f;
    budget = exact - 50.f;
    CHECK(ammo::pay_fraction(budget, 50.f, false, 1.0 / 150, exact) && budget == 0.f);
    budget = (std::numeric_limits<float>::max)();
    CHECK(!ammo::pay_fraction(budget, 50.f, false, 1.0 / 150, budget)); // No representable debit.
    int owner = 0, context = 0, other = 0;
    ammo::SupplyQuery first(&owner, 190, 7, 100.f);
    ammo::SupplyQuery::observe(&owner, 190, 2, &other);
    CHECK(first.controller == nullptr);
    {
        ammo::SupplyQuery nested(&other, 156, 7, 100.f);
        ammo::SupplyQuery::observe(&owner, 190, 7, &context);
        CHECK(first.controller == nullptr && nested.controller == nullptr);
        ammo::SupplyQuery::observe(&other, 156, 7, &other);
        CHECK(nested.controller == &other);
    }
    ammo::SupplyQuery::observe(&owner, 190, 7, &context);
    CHECK(first.controller == &context);
    std::printf("Ammo capacity: %d checks passed\n", checks);
    return 0;
}
