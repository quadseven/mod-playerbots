/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Run from the module root:
// c++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/ragnaros_ranged_spacing.cpp -o spacing-test && ./spacing-test

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "Ai/Raid/MC/RagnarosSpacing.h"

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

// Ragnaros is summoned at this spot and rooted there; his combat reach is 20 yards.
constexpr RagnarosPoint BOSS{838.3082f, -831.4665f};
constexpr float BOSS_REACH = 20.0f;

RagnarosPoint FromBoss(float distance, float degrees)
{
    float const radians = degrees * 3.14159265f / 180.0f;
    return {BOSS.x + distance * std::cos(radians), BOSS.y + distance * std::sin(radians)};
}

RagnarosRangedSpacing::Limits Ranged() { return RagnarosRangedSpacing::MakeLimits(BOSS, BOSS_REACH, false, {}); }

// Between the vents of 21886 and 21907, away from every vent.
RagnarosPoint const CLEAR_SPOT = FromBoss(38.0f, -34.0f);
RagnarosPoint const VENT_21900{843.509f, -798.313f};

void Vents()
{
    Check(RAGNAROS_LAVA_BURST_VENTS.size() == 8, "eight vents, one per summon spell the script picks from");
    bool hasUnusedVent = false;
    for (RagnarosPoint const& vent : RAGNAROS_LAVA_BURST_VENTS)
        hasUnusedVent = hasUnusedVent || RagnarosDistance(vent, {811.001f, -822.282f}) < 0.1f;
    Check(!hasUnusedVent, "the 21904 spot, which the script never picks, is not a vent");
    Check(RagnarosRangedSpacing::NearestVent(VENT_21900) < 0.01f, "a vent is zero yards from itself");
}

void Limits()
{
    RagnarosRangedSpacing::Limits const limits = Ranged();
    Check(limits.minFromBoss == 30.0f && limits.maxFromBoss == 46.0f, "the band is 10 to 26 yards past his edge");

    std::vector<RagnarosPoint> const none;
    Check(!RagnarosRangedSpacing::NeedsMove(CLEAR_SPOT, limits, none), "a clear spot in the band stays put");
    Check(RagnarosRangedSpacing::NeedsMove(VENT_21900, limits, none), "a bot on a vent moves");
    Check(RagnarosRangedSpacing::NeedsMove(FromBoss(25.0f, -34.0f), limits, none),
          "a ranged bot near his melee range moves out");
    Check(!RagnarosRangedSpacing::NeedsMove(FromBoss(29.0f, -34.0f), limits, none),
          "just inside the band edge, within the slack, stays put");
    Check(RagnarosRangedSpacing::NeedsMove(FromBoss(50.0f, -34.0f), limits, none), "a bot past spell range moves in");
}

void Crowding()
{
    RagnarosRangedSpacing::Limits const limits = Ranged();
    std::vector<RagnarosPoint> const close{{CLEAR_SPOT.x + 5.0f, CLEAR_SPOT.y}};
    std::vector<RagnarosPoint> const near{{CLEAR_SPOT.x + 7.0f, CLEAR_SPOT.y}};
    Check(RagnarosRangedSpacing::NeedsMove(CLEAR_SPOT, limits, close), "a raider five yards away spreads the bot");
    Check(!RagnarosRangedSpacing::NeedsMove(CLEAR_SPOT, limits, near), "a raider seven yards away is inside the slack");
}

void Healer()
{
    RagnarosPoint const tank = FromBoss(21.0f, -34.0f);
    RagnarosRangedSpacing::Limits const healer = RagnarosRangedSpacing::MakeLimits(BOSS, BOSS_REACH, true, tank);
    std::vector<RagnarosPoint> const none;
    Check(!RagnarosRangedSpacing::NeedsMove(CLEAR_SPOT, healer, none), "a healer near the tank stays put");

    // In the band and clear of vents, but on the far side of the boss from the tank.
    RagnarosPoint const farSide = FromBoss(38.0f, 146.0f);
    Check(!RagnarosRangedSpacing::NeedsMove(farSide, Ranged(), none), "the far side spot is fine for ranged damage");
    Check(RagnarosRangedSpacing::NeedsMove(farSide, healer, none), "a healer out of heal reach of the tank moves");

    std::vector<RagnarosPoint> const candidates = RagnarosRangedSpacing::Candidates(farSide, healer);
    std::vector<std::size_t> const order = RagnarosRangedSpacing::Rank(farSide, candidates, healer, none);
    Check(!order.empty(), "a healer far from the tank finds a spot");
    Check(order.empty() || RagnarosDistance(candidates[order.front()], tank) <= RAGNAROS_HEALER_TANK_REACH,
          "the healer's new spot is in heal reach of the tank");
}

void RankFromVent()
{
    RagnarosRangedSpacing::Limits const limits = Ranged();
    std::vector<RagnarosPoint> const none;
    std::vector<RagnarosPoint> const candidates = RagnarosRangedSpacing::Candidates(VENT_21900, limits);
    std::vector<std::size_t> const order = RagnarosRangedSpacing::Rank(VENT_21900, candidates, limits, none);
    Check(!order.empty(), "a bot on a vent has somewhere to go");

    bool allSafe = true;
    for (std::size_t index : order)
    {
        RagnarosPoint const p = candidates[index];
        float const fromBoss = RagnarosDistance(p, BOSS);
        allSafe = allSafe && RagnarosRangedSpacing::NearestVent(p) >= RAGNAROS_LAVA_BURST_CLEARANCE &&
                  fromBoss >= limits.minFromBoss && fromBoss <= limits.maxFromBoss;
    }
    Check(allSafe, "every ranked spot is clear of the vents and inside the band");

    if (!order.empty())
    {
        RagnarosPoint const best = candidates[order.front()];
        Check(std::fabs(RagnarosDistance(VENT_21900, best) - 12.0f) < 0.01f,
              "the shortest step that clears the vent is taken");
        Check(!RagnarosRangedSpacing::NeedsMove(best, limits, none), "a bot on its new spot does not move again");
    }
}

void RankPrefersSpace()
{
    RagnarosRangedSpacing::Limits const limits = Ranged();
    std::vector<RagnarosPoint> const others{{CLEAR_SPOT.x + 1.0f, CLEAR_SPOT.y}};
    std::vector<RagnarosPoint> const candidates = RagnarosRangedSpacing::Candidates(CLEAR_SPOT, limits);
    std::vector<std::size_t> const order = RagnarosRangedSpacing::Rank(CLEAR_SPOT, candidates, limits, others);
    Check(!order.empty(), "a crowded bot has somewhere to go");
    if (!order.empty())
    {
        RagnarosPoint const best = candidates[order.front()];
        Check(RagnarosRangedSpacing::Crowding(best, others, RAGNAROS_RANGED_SPREAD) == 0,
              "a spot with room is taken over a shorter crowded one");
        Check(RagnarosDistance(CLEAR_SPOT, best) > 4.5f, "the four yard steps are all still crowded");
        Check(!RagnarosRangedSpacing::NeedsMove(best, limits, others), "the spread bot does not move again");
    }
}

void FarAway()
{
    RagnarosRangedSpacing::Limits const limits = Ranged();
    RagnarosPoint const far = FromBoss(100.0f, -34.0f);
    std::vector<RagnarosPoint> const none;
    std::vector<RagnarosPoint> const candidates = RagnarosRangedSpacing::Candidates(far, limits);
    std::vector<std::size_t> const order = RagnarosRangedSpacing::Rank(far, candidates, limits, none);
    Check(!order.empty(), "a bot far out has a spot in the band");
    if (!order.empty())
    {
        float const fromBoss = RagnarosDistance(candidates[order.front()], BOSS);
        Check(fromBoss >= limits.minFromBoss && fromBoss <= limits.maxFromBoss, "the far bot's spot is in the band");
    }
}

void NoSpot()
{
    RagnarosRangedSpacing::Limits limits = Ranged();
    limits.minFromBoss = 50.0f;
    limits.maxFromBoss = 40.0f;
    std::vector<RagnarosPoint> const none;
    std::vector<RagnarosPoint> const candidates = RagnarosRangedSpacing::Candidates(CLEAR_SPOT, limits);
    Check(RagnarosRangedSpacing::Rank(CLEAR_SPOT, candidates, limits, none).empty(),
          "with no spot that fits, nothing is ranked and the bot stays");
}
}  // namespace

int main()
{
    Vents();
    Limits();
    Crowding();
    Healer();
    RankFromVent();
    RankPrefersSpace();
    FarAway();
    NoSpot();

    if (failures)
    {
        std::fprintf(stderr, "%d of %d checks failed\n", failures, checks);
        return EXIT_FAILURE;
    }
    std::printf("ragnaros ranged spacing: %d checks passed\n", checks);
    return EXIT_SUCCESS;
}
