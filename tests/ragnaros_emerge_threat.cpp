/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Run from the module root:
// c++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/ragnaros_emerge_threat.cpp -o emerge-test && ./emerge-test

#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "Ai/Raid/MC/RagnarosEmerge.h"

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

void OnlyDamageDealersHold()
{
    Check(RagnarosEmergeHold::AppliesTo(false, false), "damage dealers hold on emerge");
    Check(!RagnarosEmergeHold::AppliesTo(true, false), "tanks never hold, they build the threat");
    Check(!RagnarosEmergeHold::AppliesTo(false, true), "healers never hold");
}

void NoHoldBeforeASubmerge()
{
    RagnarosEmergeHold hold;
    Check(!hold.Update(false, false, 1000), "nothing is held at the pull");
    Check(!hold.Update(false, false, 5000), "nothing is held while he stays up");
}

void HoldAfterEmergeUntilTankLead()
{
    RagnarosEmergeHold hold;
    Check(!hold.Update(true, false, 1000), "nothing is held while he is submerged");
    Check(!hold.Update(true, false, 50000), "still submerged");
    Check(hold.Update(false, false, 91000), "damage is held the moment he emerges with no tank on him");
    Check(hold.Update(false, false, 91000), "repeat calls in one tick keep the hold");
    Check(hold.Update(false, false, 92500), "held while no tank holds him in melee");
    Check(hold.Update(false, true, 93000), "a tank just took him: the lead starts");
    Check(hold.Update(false, true, 93000 + RAGNAROS_EMERGE_THREAT_LEAD_MS - 1), "held until the tank has the lead");
    Check(!hold.Update(false, true, 93000 + RAGNAROS_EMERGE_THREAT_LEAD_MS), "damage opens once the tank has the lead");
    Check(!hold.Update(false, false, 97000), "a later loss of the tank is the knockback rules' job, not a new hold");
}

void TankLosingHimRestartsTheLead()
{
    RagnarosEmergeHold hold;
    hold.Update(true, false, 0);
    Check(hold.Update(false, true, 1000), "tank takes him at the emerge");
    Check(hold.Update(false, true, 3000), "lead still running");
    Check(hold.Update(false, false, 3500), "the tank lost him before the lead");
    Check(hold.Update(false, true, 4000), "the tank took him back: the lead starts over");
    Check(hold.Update(false, true, 4000 + RAGNAROS_EMERGE_THREAT_LEAD_MS - 1), "the old lead does not count");
    Check(!hold.Update(false, true, 4000 + RAGNAROS_EMERGE_THREAT_LEAD_MS), "the new lead opens damage");
}

void HoldIsCapped()
{
    RagnarosEmergeHold hold;
    hold.Update(true, false, 0);
    Check(hold.Update(false, false, 100), "hold starts at the emerge");
    Check(hold.Update(false, false, 100 + RAGNAROS_EMERGE_MAX_HOLD_MS - 1), "hold lasts until the cap");
    Check(!hold.Update(false, false, 100 + RAGNAROS_EMERGE_MAX_HOLD_MS), "damage goes out at the cap with no tank");
    Check(!hold.Update(false, true, 100 + RAGNAROS_EMERGE_MAX_HOLD_MS + 500), "an expired hold does not restart");
}

void EachEmergeHoldsAgain()
{
    RagnarosEmergeHold hold;
    hold.Update(true, false, 0);
    hold.Update(false, true, 1000);
    Check(!hold.Update(false, true, 1000 + RAGNAROS_EMERGE_THREAT_LEAD_MS), "first emerge done");
    Check(!hold.Update(true, false, 200000), "second submerge");
    Check(hold.Update(false, false, 290000), "second emerge holds again");
}

void ResetForgetsTheSubmerge()
{
    RagnarosEmergeHold hold;
    hold.Update(true, false, 0);
    hold.Reset();
    Check(!hold.Update(false, false, 1000), "after a wipe the next pull is not an emerge");

    hold.Update(true, false, 2000);
    Check(hold.Update(false, false, 3000), "emerge holds");
    hold.Reset();
    Check(!hold.Update(false, false, 3500), "a reset ends a running hold");
}

void HoldSurvivesClockWrap()
{
    RagnarosEmergeHold hold;
    std::uint32_t const start = 0xFFFFFFFFu - 1000u;
    hold.Update(true, false, start - 10u);
    Check(hold.Update(false, false, start), "hold starts just before the clock wraps");
    Check(hold.Update(false, true, start + 500u), "a tank takes him across the wrap");
    Check(hold.Update(false, true, start + 500u + RAGNAROS_EMERGE_THREAT_LEAD_MS - 1u), "lead runs across the wrap");
    Check(!hold.Update(false, true, start + 500u + RAGNAROS_EMERGE_THREAT_LEAD_MS), "lead ends across the wrap");
}
}  // namespace

int main()
{
    OnlyDamageDealersHold();
    NoHoldBeforeASubmerge();
    HoldAfterEmergeUntilTankLead();
    TankLosingHimRestartsTheLead();
    HoldIsCapped();
    EachEmergeHoldsAgain();
    ResetForgetsTheSubmerge();
    HoldSurvivesClockWrap();

    if (failures)
    {
        std::fprintf(stderr, "%d of %d checks failed\n", failures, checks);
        return EXIT_FAILURE;
    }
    std::printf("ragnaros emerge threat: %d checks passed\n", checks);
    return EXIT_SUCCESS;
}
