/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Run from the module root:
// c++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/ragnaros_tank_return.cpp -o tank-test && ./tank-test

#include <cstdio>
#include <cstdlib>
#include <cstring>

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

bool SameName(char const* name, char const* expected) { return name && expected && std::strcmp(name, expected) == 0; }

void WhenToClose()
{
    Check(RagnarosTankCloser::NeedsCloser(false, false, false, 15.0f), "a landed tank 15 yd out closes the gap");
    Check(!RagnarosTankCloser::NeedsCloser(true, false, false, 15.0f), "a tank in melee range does not charge");
    Check(!RagnarosTankCloser::NeedsCloser(false, true, false, 15.0f),
          "no closer while the knockback flight or a charge is still moving the tank");
    Check(!RagnarosTankCloser::NeedsCloser(false, false, true, 15.0f), "a tank in lava keeps the lava walk-out");
    Check(RagnarosTankCloser::NeedsCloser(false, false, false, RAGNAROS_CLOSER_MIN_RANGE),
          "the closer works at its minimum range");
    Check(!RagnarosTankCloser::NeedsCloser(false, false, false, RAGNAROS_CLOSER_MIN_RANGE - 0.5f),
          "too close to charge, the tank runs back");
    Check(RagnarosTankCloser::NeedsCloser(false, false, false, RAGNAROS_CLOSER_MAX_RANGE),
          "the closer works at its maximum range");
    Check(!RagnarosTankCloser::NeedsCloser(false, false, false, RAGNAROS_CLOSER_MAX_RANGE + 0.5f),
          "beyond the closer's range, the tank runs back");
}

void WarriorStance()
{
    Check(RagnarosTankCloser::WarriorCloserUsable(true, true, false), "Warbringer allows the closer in any stance");
    Check(RagnarosTankCloser::WarriorCloserUsable(true, false, true), "the closer works in its own stance");
    Check(!RagnarosTankCloser::WarriorCloserUsable(true, false, false),
          "without Warbringer, the wrong stance blocks the closer");
    Check(!RagnarosTankCloser::WarriorCloserUsable(false, true, true), "a closer on cooldown is not used");
}

void WhichCloser()
{
    Check(RagnarosTankCloser::Pick(true, false, true) == RagnarosCloser::Charge, "Charge goes before Intercept");
    Check(RagnarosTankCloser::Pick(false, false, true) == RagnarosCloser::Intercept,
          "Intercept covers Charge's cooldown");
    Check(RagnarosTankCloser::Pick(false, true, false) == RagnarosCloser::FeralCharge, "a bear uses Feral Charge");
    Check(RagnarosTankCloser::Pick(false, false, false) == RagnarosCloser::None, "with no closer ready, nothing");
}

void SpellNames()
{
    Check(SameName(RagnarosTankCloser::SpellName(RagnarosCloser::Charge), "charge"), "Charge spell name");
    Check(SameName(RagnarosTankCloser::SpellName(RagnarosCloser::Intercept), "intercept"), "Intercept spell name");
    Check(SameName(RagnarosTankCloser::SpellName(RagnarosCloser::FeralCharge), "feral charge - bear"),
          "Feral Charge spell name is the bear form one");
    Check(RagnarosTankCloser::SpellName(RagnarosCloser::None) == nullptr, "no spell when there is no closer");
}
}  // namespace

int main()
{
    WhenToClose();
    WarriorStance();
    WhichCloser();
    SpellNames();

    if (failures)
    {
        std::fprintf(stderr, "%d of %d checks failed\n", failures, checks);
        return EXIT_FAILURE;
    }
    std::printf("ragnaros tank return: %d checks passed\n", checks);
    return EXIT_SUCCESS;
}
