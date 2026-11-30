/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Run from the module root:
// c++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/ragnaros_sons_pickup.cpp -o sons-test && ./sons-test

#include <cstdio>
#include <cstdlib>
#include <set>
#include <vector>

#include "Ai/Raid/MC/RagnarosSons.h"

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

// Eight fresh Sons, each on a non-tank, listed out of key order with growing distance.
std::vector<RagnarosSon> FreshSons()
{
    std::vector<RagnarosSon> sons;
    std::uint64_t const keys[8] = {15, 11, 17, 10, 14, 12, 16, 13};
    for (int i = 0; i < 8; ++i)
        sons.push_back({keys[i], false, false, 5.0f + static_cast<float>(i)});
    return sons;
}

void NoTank()
{
    std::vector<RagnarosSon> const sons = FreshSons();
    Check(RagnarosSonsPickup::Pick(sons, 0, 0) == RagnarosSonsPickup::NONE, "no living tank picks nothing");
    Check(RagnarosSonsPickup::Pick(sons, 2, 2) == RagnarosSonsPickup::NONE,
          "a tank index past the count picks nothing");
    Check(RagnarosSonsPickup::Pick({}, 0, 1) == RagnarosSonsPickup::NONE, "no Sons picks nothing");
}

void SingleTank()
{
    std::vector<RagnarosSon> sons = FreshSons();
    Check(RagnarosSonsPickup::Pick(sons, 0, 1) == 0, "a lone tank takes the nearest Son first");

    // Each Son taken turns to the tank; the lone tank works through all eight.
    std::set<int> taken;
    for (int round = 0; round < 8; ++round)
    {
        int const pick = RagnarosSonsPickup::Pick(sons, 0, 1);
        if (pick == RagnarosSonsPickup::NONE)
            break;
        taken.insert(pick);
        sons[pick].victimIsTank = true;
        sons[pick].victimIsSelf = true;
    }
    Check(taken.size() == 8, "a lone tank picks up all eight Sons");
    Check(RagnarosSonsPickup::Pick(sons, 0, 1) == RagnarosSonsPickup::NONE, "with every Son in hand, nothing is left");
}

void SharesSplitByKey()
{
    std::vector<RagnarosSon> const sons = FreshSons();
    // Key order 10, 11, ... 17: with two tanks, keys 10, 12, 14, 16 go to tank 0 and 11, 13, 15, 17 to tank 1.
    int const first = RagnarosSonsPickup::Pick(sons, 0, 2);
    int const second = RagnarosSonsPickup::Pick(sons, 1, 2);
    Check(first != RagnarosSonsPickup::NONE && sons[first].key % 2 == 0, "the main tank takes an even ranked Son");
    Check(second != RagnarosSonsPickup::NONE && sons[second].key % 2 == 1, "the off-tank takes an odd ranked Son");
    Check(first != second, "two tanks do not go for the same Son");
    Check(sons[first].key == 10, "the main tank takes the nearest of its own share");
    Check(sons[second].key == 15, "the off-tank takes the nearest of its own share");
}

void SharesStable()
{
    // Off-tank picks up a Son of its own share: the main tank's pick does not change.
    std::vector<RagnarosSon> sons = FreshSons();
    int const before = RagnarosSonsPickup::Pick(sons, 0, 2);
    int const offTankPick = RagnarosSonsPickup::Pick(sons, 1, 2);
    sons[offTankPick].victimIsTank = true;
    Check(RagnarosSonsPickup::Pick(sons, 0, 2) == before, "another tank's pickup does not move the main tank's pick");
}

void OwnSonOnAnotherTank()
{
    // A Son of tank 0's share sits on tank 1: tank 0 takes it back, tank 1 leaves it.
    std::vector<RagnarosSon> sons;
    sons.push_back({10, true, false, 6.0f});  // rank 0: tank 0's share, on the other tank
    sons.push_back({11, true, true, 3.0f});   // rank 1: tank 1's share, already on tank 1
    Check(RagnarosSonsPickup::Pick(sons, 0, 2) == 0, "a tank takes its own Son back from another tank");

    std::vector<RagnarosSon> seenByTankOne;
    seenByTankOne.push_back({10, true, true, 6.0f});
    seenByTankOne.push_back({11, true, true, 3.0f});
    Check(RagnarosSonsPickup::Pick(seenByTankOne, 1, 2) == RagnarosSonsPickup::NONE,
          "a tank holding a Son of another share does not hunt for more while every Son is on a tank");
}

void HelpWithLooseSon()
{
    // Tank 0 holds all of its share; a Son of tank 1's share is on a healer.
    std::vector<RagnarosSon> sons;
    sons.push_back({10, true, true, 2.0f});    // rank 0: tank 0, in hand
    sons.push_back({11, false, false, 9.0f});  // rank 1: tank 1, on a healer
    sons.push_back({12, true, true, 2.0f});    // rank 2: tank 0, in hand
    sons.push_back({13, true, false, 4.0f});   // rank 3: tank 1, on tank 1
    Check(RagnarosSonsPickup::Pick(sons, 0, 2) == 1, "a tank with its share in hand takes a Son off a healer");

    sons[1].victimIsTank = true;
    Check(RagnarosSonsPickup::Pick(sons, 0, 2) == RagnarosSonsPickup::NONE,
          "a Son of another share that is on a tank is left alone");
}

void OwnShareFirst()
{
    // Tank 0's own Son is far, another share's loose Son is near: the own Son goes first.
    std::vector<RagnarosSon> sons;
    sons.push_back({10, false, false, 30.0f});  // rank 0: tank 0
    sons.push_back({11, false, false, 2.0f});   // rank 1: tank 1
    Check(RagnarosSonsPickup::Pick(sons, 0, 2) == 0, "a tank takes its own share before helping");
}

void DeathReshuffles()
{
    // Three tanks, then one dies: the Sons are dealt over two.
    std::vector<RagnarosSon> const sons = FreshSons();
    int const threeTanks = RagnarosSonsPickup::Pick(sons, 2, 3);
    Check(threeTanks != RagnarosSonsPickup::NONE && (sons[threeTanks].key - 10) % 3 == 2,
          "the third tank takes a Son of rank 2, 5 or 8");
    int const twoTanks = RagnarosSonsPickup::Pick(sons, 1, 2);
    Check(twoTanks != RagnarosSonsPickup::NONE && (sons[twoTanks].key - 10) % 2 == 1,
          "after a tank dies, the shares are dealt over the living tanks");
}
}  // namespace

int main()
{
    NoTank();
    SingleTank();
    SharesSplitByKey();
    SharesStable();
    OwnSonOnAnotherTank();
    HelpWithLooseSon();
    OwnShareFirst();
    DeathReshuffles();

    if (failures)
    {
        std::fprintf(stderr, "%d of %d checks failed\n", failures, checks);
        return EXIT_FAILURE;
    }
    std::printf("ragnaros sons pickup: %d checks passed\n", checks);
    return EXIT_SUCCESS;
}
