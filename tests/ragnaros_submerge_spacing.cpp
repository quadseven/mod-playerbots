/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Run from the module root:
// c++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/ragnaros_submerge_spacing.cpp -o submerge-test && ./submerge-test

#include <cstdio>
#include <cstdlib>
#include <vector>

#include "Ai/Raid/MC/RagnarosSubmerge.h"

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

RagnarosPoint Offset(RagnarosPoint p, float dx, float dy) { return {p.x + dx, p.y + dy}; }

void Roles()
{
    Check(RagnarosSubmergeSpacing::FallsBackToRamp(false, true), "a healer falls back to the ramp");
    Check(!RagnarosSubmergeSpacing::FallsBackToRamp(true, true), "a tank never falls back to the ramp");
    Check(!RagnarosSubmergeSpacing::FallsBackToRamp(false, false), "a damage dealer does not fall back to the ramp");

    Check(RagnarosSubmergeSpacing::KeepsOffSons(false, false, true, true), "a ranged mana user keeps off the Sons");
    Check(RagnarosSubmergeSpacing::KeepsOffSons(false, true, false, true), "a healer keeps off the Sons");
    Check(!RagnarosSubmergeSpacing::KeepsOffSons(false, false, false, true),
          "a melee mana user fights the Sons and takes the burn");
    Check(!RagnarosSubmergeSpacing::KeepsOffSons(false, false, true, false),
          "a ranged bot with no mana has nothing to lose to the burn");
    Check(!RagnarosSubmergeSpacing::KeepsOffSons(true, false, false, true), "a tank never keeps off the Sons");
}

void NeedsMove()
{
    std::vector<RagnarosPoint> const none;
    Check(RagnarosSubmergeSpacing::NearestSon(RAGNAROS_RAMP, none) < 0.0f, "no Sons has no nearest Son");

    Check(!RagnarosSubmergeSpacing::NeedsMove(RAGNAROS_RAMP, true, none), "a healer on the ramp stays");
    Check(!RagnarosSubmergeSpacing::NeedsMove(Offset(RAGNAROS_RAMP, 9.0f, 0.0f), true, none),
          "a healer just past the ramp reach is inside the slack and stays");
    Check(RagnarosSubmergeSpacing::NeedsMove(Offset(RAGNAROS_RAMP, -40.0f, 10.0f), true, none),
          "a healer out on the platform falls back");
    Check(!RagnarosSubmergeSpacing::NeedsMove({850.0f, -850.0f}, false, none),
          "a caster with no Son near stays where it is");

    RagnarosPoint const caster{850.0f, -850.0f};
    Check(RagnarosSubmergeSpacing::NeedsMove(caster, false, {Offset(caster, 5.0f, 0.0f)}),
          "a caster 5 yd from a Son moves");
    Check(RagnarosSubmergeSpacing::NeedsMove(caster, false, {Offset(caster, 10.0f, 0.0f)}),
          "a caster 10 yd from a Son moves");
    Check(!RagnarosSubmergeSpacing::NeedsMove(caster, false, {Offset(caster, 11.0f, 0.0f)}),
          "a caster 11 yd from a Son is inside the slack and stays");
    Check(RagnarosSubmergeSpacing::NeedsMove(RAGNAROS_RAMP, true, {Offset(RAGNAROS_RAMP, 3.0f, 0.0f)}),
          "a healer on the ramp still moves off a Son that reaches it");
}

void Candidates()
{
    RagnarosPoint const here{850.0f, -850.0f};
    Check(RagnarosSubmergeSpacing::Candidates(here, false).size() ==
              RAGNAROS_SUBMERGE_STEPS.size() * RAGNAROS_SUBMERGE_DIRECTIONS,
          "a caster gets only the rings around itself");
    std::vector<RagnarosPoint> const healer = RagnarosSubmergeSpacing::Candidates(here, true);
    Check(
        healer.size() == RAGNAROS_SUBMERGE_STEPS.size() * RAGNAROS_SUBMERGE_DIRECTIONS + RAGNAROS_RAMP_RING_POINTS + 1,
        "a healer also gets the ramp and a ring around it");
}

void CasterStepsOffSon()
{
    RagnarosPoint const caster{850.0f, -850.0f};
    std::vector<RagnarosPoint> const sons{Offset(caster, 3.0f, 0.0f)};
    std::vector<RagnarosPoint> const candidates = RagnarosSubmergeSpacing::Candidates(caster, false);
    std::vector<std::size_t> const order = RagnarosSubmergeSpacing::Rank(caster, candidates, false, sons, {});
    Check(!order.empty(), "a caster next to a Son has somewhere to go");

    bool allClear = true;
    for (std::size_t i : order)
        allClear = allClear && RagnarosSubmergeSpacing::NearestSon(candidates[i], sons) >=
                                   RAGNAROS_SON_BURN_CLEARANCE + RAGNAROS_SPACING_SLACK;
    Check(allClear, "every ranked spot clears the Son by the burn clearance and the slack");

    if (!order.empty())
    {
        RagnarosPoint const best = candidates[order.front()];
        Check(RagnarosDistance(caster, best) <= 16.01f, "the caster takes a short step, not a long walk");
        Check(best.x < caster.x, "the caster steps away from the Son, not past it");
        Check(!RagnarosSubmergeSpacing::NeedsMove(best, false, sons), "the new spot does not need another move");
    }
}

void HealerFallsBack()
{
    RagnarosPoint const healer = Offset(RAGNAROS_RAMP, -50.0f, 20.0f);
    std::vector<RagnarosPoint> const candidates = RagnarosSubmergeSpacing::Candidates(healer, true);
    std::vector<std::size_t> const order = RagnarosSubmergeSpacing::Rank(healer, candidates, true, {}, {});
    Check(!order.empty(), "a far healer has a spot on the ramp");

    bool allOnRamp = true;
    for (std::size_t i : order)
        allOnRamp = allOnRamp && RagnarosDistance(candidates[i], RAGNAROS_RAMP) <= RAGNAROS_RAMP_REACH;
    Check(allOnRamp, "a far healer is only offered spots on the ramp");

    if (!order.empty())
    {
        RagnarosPoint const best = candidates[order.front()];
        Check(!RagnarosSubmergeSpacing::NeedsMove(best, true, {}), "the ramp spot does not need another move");
        Check(RagnarosDistance(healer, best) < RagnarosDistance(healer, RAGNAROS_RAMP),
              "the healer takes the near side of the ramp");
    }

    // With another raider already on the near side of the ramp, the healer takes the far side.
    std::vector<RagnarosPoint> const others{Offset(RAGNAROS_RAMP, -5.0f, 2.0f)};
    std::vector<std::size_t> const spread = RagnarosSubmergeSpacing::Rank(healer, candidates, true, {}, others);
    Check(!spread.empty() && RagnarosDistance(candidates[spread.front()], others.front()) >= RAGNAROS_RANGED_SPREAD,
          "a healer takes the side of the ramp clear of the raider already there");
}

void SonOnTheRamp()
{
    RagnarosPoint const healer = Offset(RAGNAROS_RAMP, -50.0f, 20.0f);
    std::vector<RagnarosPoint> const sons{RAGNAROS_RAMP};
    std::vector<RagnarosPoint> const candidates = RagnarosSubmergeSpacing::Candidates(healer, true);
    std::vector<std::size_t> const order = RagnarosSubmergeSpacing::Rank(healer, candidates, true, sons, {});
    Check(!order.empty(), "with a Son on the ramp a healer still has somewhere to stand");
    Check(!order.empty() && RagnarosDistance(candidates[order.front()], RAGNAROS_RAMP) >
                                RAGNAROS_SON_BURN_CLEARANCE + RAGNAROS_SPACING_SLACK - 0.01f,
          "with a Son on the ramp the healer keeps off it instead of walking into the burn");
}
}  // namespace

int main()
{
    Roles();
    NeedsMove();
    Candidates();
    CasterStepsOffSon();
    HealerFallsBack();
    SonOnTheRamp();

    if (failures)
    {
        std::fprintf(stderr, "ragnaros submerge spacing: %d of %d checks failed\n", failures, checks);
        return EXIT_FAILURE;
    }
    std::printf("ragnaros submerge spacing: %d checks passed\n", checks);
    return EXIT_SUCCESS;
}
