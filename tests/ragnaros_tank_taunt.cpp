/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Run from the module root:
// c++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/ragnaros_tank_taunt.cpp -o taunt-test && ./taunt-test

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

// Arguments: hasVictim, isVictim, inMeleeRange, victimInMeleeRange.
void TakeOver()
{
    Check(RagnarosTankTaunt::ShouldTakeOver(true, false, true, false),
          "a tank in melee takes Ragnaros from a victim who was thrown out");
    Check(!RagnarosTankTaunt::ShouldTakeOver(true, false, true, true),
          "no take over while the victim is still in melee range");
    Check(!RagnarosTankTaunt::ShouldTakeOver(true, false, false, false),
          "a tank who is out of melee range too does not take over");
    Check(!RagnarosTankTaunt::ShouldTakeOver(true, true, true, false), "the victim never taunts himself");
    Check(!RagnarosTankTaunt::ShouldTakeOver(false, false, true, false), "no victim, no take over");
}

// Arguments: inMeleeRange, victimIsTank, victimInMeleeRange.
void HoldRangedTaunt()
{
    Check(RagnarosTankTaunt::HoldTaunt(false, true, true),
          "a thrown tank does not taunt Ragnaros away from a tank who holds him in melee");
    Check(!RagnarosTankTaunt::HoldTaunt(true, true, true), "a tank back in melee may taunt back");
    Check(!RagnarosTankTaunt::HoldTaunt(false, false, true), "a taunt off a non-tank in melee still goes out");
    Check(!RagnarosTankTaunt::HoldTaunt(false, true, false),
          "with the victim out of range too, the Blast is coming anyway and the taunt is not held");
}

// The two rules never both apply to one tank, so one tank is never told to taunt and to hold at once.
void RulesDoNotOverlap()
{
    for (int bits = 0; bits < 16; ++bits)
    {
        bool const isVictim = bits & 1;
        bool const inMelee = bits & 2;
        bool const victimInMelee = bits & 4;
        bool const victimIsTank = bits & 8;
        if (isVictim)
            continue;
        Check(!(RagnarosTankTaunt::ShouldTakeOver(true, isVictim, inMelee, victimInMelee) &&
                RagnarosTankTaunt::HoldTaunt(inMelee, victimIsTank, victimInMelee)),
              "take over and hold never apply together");
    }
}
}  // namespace

int main()
{
    TakeOver();
    HoldRangedTaunt();
    RulesDoNotOverlap();

    if (failures)
    {
        std::fprintf(stderr, "%d of %d checks failed\n", failures, checks);
        return EXIT_FAILURE;
    }
    std::printf("ragnaros tank taunt: %d checks passed\n", checks);
    return EXIT_SUCCESS;
}
