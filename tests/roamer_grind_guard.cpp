/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Run from the module root:
// c++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/roamer_grind_guard.cpp -o /tmp/roamer-test && /tmp/roamer-test

#include <cstdint>
#include <cstdio>

#include "Mgr/Travel/RoamerGrindGuard.h"

using namespace TravelHelpers;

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

// A level 55 elite walks its waypoint path 14 yards from the cell a level 53 member grinds on: the
// cell is inside its walking ground and no grind pos for that member.
void APathNodeBlocksTheCellBelowTheElite()
{
    Check(RoamerGrindGuard::Roams(true, 0.0f), "a waypoint spawn roams even without a wander");
    Check(RoamerGrindGuard::Endangers(55, 53), "a level 55 roamer is beyond a level 53 member");
    Check(14.0f <= RoamerGrindGuard::ReachYards(0.0f), "a path node 14 yards out is inside the walking ground");
}

// A member well above the roamer keeps the cell: the elite is no danger to it.
void AHigherMemberKeepsTheCell()
{
    Check(!RoamerGrindGuard::Endangers(55, 60), "a level 60 member is not beyond a level 55 roamer");
}

// The margin is exact at 2, as the overseer's lone-roamer refusal keeps the zone: a roamer two
// levels under the member still blocks, one three levels under does not.
void TheMarginIsExactAtTwo()
{
    Check(RoamerGrindGuard::Endangers(51, 53), "a roamer two levels under the member still blocks");
    Check(!RoamerGrindGuard::Endangers(50, 53), "a roamer three levels under the member does not block");
}

// A spawn that never wanders reaches its own ground only: a cell 110 yards out stays open.
void AStationarySpawnOnlyReachesItsOwnGround()
{
    Check(110.0f > RoamerGrindGuard::ReachYards(0.0f), "110 yards from a stationary elite is outside its ground");
}

// A spawn with a wander of 30 yards reaches 100 yards plus that wander: the same 110-yard cell is
// inside its walking ground.
void AWanderingSpawnReachesFarther()
{
    Check(110.0f <= RoamerGrindGuard::ReachYards(30.0f), "110 yards is inside a spawn with a wander of 30");
}

// The roam read: a wander under the read is no roamer; at the read it is one.
void AShortWanderIsNotARoamer()
{
    Check(!RoamerGrindGuard::Roams(false, 10.0f), "a wander under the roam read is no roamer");
    Check(RoamerGrindGuard::Roams(false, ROAMER_WANDER_YARDS), "a wander at the roam read is a roamer");
}
}  // namespace

int main()
{
    APathNodeBlocksTheCellBelowTheElite();
    AHigherMemberKeepsTheCell();
    TheMarginIsExactAtTwo();
    AStationarySpawnOnlyReachesItsOwnGround();
    AWanderingSpawnReachesFarther();
    AShortWanderIsNotARoamer();

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
