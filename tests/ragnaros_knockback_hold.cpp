/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Run from the module root:
// c++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/ragnaros_knockback_hold.cpp -o ragnaros-test && ./ragnaros-test

#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "Ai/Raid/MC/RagnarosKnockback.h"

using namespace MoltenCoreHelpers;

namespace
{
int checks = 0;
int failures = 0;

void Check(bool condition, char const* what)
{
    ++checks;
    if (!condition)
    {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

void WaitRule()
{
    Check(RagnarosMeleeMustWait(true, false, false), "knocked-back melee waits while no tank holds the boss");
    Check(!RagnarosMeleeMustWait(true, false, true), "melee go back in once a tank holds the boss in melee");
    Check(!RagnarosMeleeMustWait(true, true, false), "melee already in range are not pulled out");
    Check(!RagnarosMeleeMustWait(false, false, false), "tanks, healers and ranged are never held");
}

void HoldEndsWhenTankReturns()
{
    RagnarosMeleeHold hold;
    Check(hold.Update(true, 1000), "hold starts after the knockback");
    Check(hold.Update(true, 1000), "repeat calls in one tick keep the hold");
    Check(hold.Update(true, 4000), "hold lasts while the tank is still out");
    Check(!hold.Update(false, 4500), "hold ends when the tank is back in range");
    Check(hold.Update(true, 30000), "the next knockback starts a new hold");
}

void HoldIsCapped()
{
    RagnarosMeleeHold hold;
    Check(hold.Update(true, 0), "hold starts");
    Check(hold.Update(true, RAGNAROS_KNOCKBACK_MAX_HOLD_MS - 1), "hold lasts until the cap");
    Check(!hold.Update(true, RAGNAROS_KNOCKBACK_MAX_HOLD_MS), "melee go back in at the cap with no tank");
    Check(!hold.Update(true, RAGNAROS_KNOCKBACK_MAX_HOLD_MS + 5000), "an expired hold does not restart by itself");
    Check(!hold.Update(false, RAGNAROS_KNOCKBACK_MAX_HOLD_MS + 6000), "the wait condition clears");
    Check(hold.Update(true, RAGNAROS_KNOCKBACK_MAX_HOLD_MS + 7000), "a later knockback holds again after expiry");
}

void HoldSurvivesClockWrap()
{
    RagnarosMeleeHold hold;
    std::uint32_t const start = 0xFFFFFFFFu - 1000u;
    Check(hold.Update(true, start), "hold starts just before the clock wraps");
    Check(hold.Update(true, start + 3000u), "hold continues across the wrap");
    Check(!hold.Update(true, start + RAGNAROS_KNOCKBACK_MAX_HOLD_MS), "cap still applies across the wrap");
}

void TankReturnReportsOncePerKnockback()
{
    RagnarosTankReturn tank;
    Check(!tank.Update(false), "walking in at the pull is not a return");
    Check(!tank.Update(true), "first time in range is not a return");
    Check(!tank.Update(true), "staying in range reports nothing");
    Check(!tank.Update(false), "knocked out of range");
    Check(!tank.Update(false), "still out of range");
    Check(tank.Update(true), "back in range is reported");
    Check(!tank.Update(true), "the same return is reported once");
    Check(!tank.Update(false), "second knockback");
    Check(tank.Update(true), "second return is reported");

    tank.Reset();
    Check(!tank.Update(false), "after a reset, out of range is not a knockback");
    Check(!tank.Update(true), "after a reset, the first approach is not a return");
}
}  // namespace

int main()
{
    WaitRule();
    HoldEndsWhenTankReturns();
    HoldIsCapped();
    HoldSurvivesClockWrap();
    TankReturnReportsOncePerKnockback();

    if (failures)
    {
        std::fprintf(stderr, "%d of %d checks failed\n", failures, checks);
        return EXIT_FAILURE;
    }
    std::printf("ragnaros knockback hold: %d checks passed\n", checks);
    return EXIT_SUCCESS;
}
