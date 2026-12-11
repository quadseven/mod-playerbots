/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Run from the module root:
// c++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/magmadar_tremor.cpp -o tremor-test && ./tremor-test

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <vector>

#include "Ai/Raid/MC/MagmadarTremor.h"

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

MagmadarTremorRaider Melee(std::uint64_t guid, std::uint8_t subgroup) { return {guid, subgroup, true, true, false}; }

MagmadarTremorRaider Caster(std::uint64_t guid, std::uint8_t subgroup) { return {guid, subgroup, true, false, false}; }

MagmadarTremorRaider Shaman(std::uint64_t guid, std::uint8_t subgroup, bool melee = false)
{
    return {guid, subgroup, true, melee, true};
}

// Two melee parties, two shamans in each, one caster party with a shaman of its own.
std::vector<MagmadarTremorRaider> Raid()
{
    return {
        Melee(10, 0),        Melee(11, 0),  Shaman(31, 0), Shaman(30, 0), Melee(12, 1),
        Shaman(41, 1, true), Shaman(40, 1), Caster(13, 2), Shaman(50, 2),
    };
}

void OneShamanPerMeleeParty()
{
    auto const plan = MagmadarTremorPlan::Assign(Raid());
    Check(plan.size() == 2, "exactly the two melee parties get a shaman");
    Check(plan.count(0) && plan.at(0) == 30, "party 1 gets its lowest GUID shaman");
    Check(plan.count(1) && plan.at(1) == 40, "party 2 gets its lowest GUID shaman");
    Check(!plan.count(2), "a party without melee gets no Tremor shaman");

    std::set<std::uint64_t> shamans;
    for (auto const& [subgroup, shaman] : plan)
        shamans.insert(shaman);
    Check(shamans.size() == plan.size(), "no shaman is assigned twice");

    Check(MagmadarTremorPlan::IsAssigned(Raid(), 30), "the chosen shaman knows it is assigned");
    Check(!MagmadarTremorPlan::IsAssigned(Raid(), 31), "the second shaman of a party is left free");
    Check(!MagmadarTremorPlan::IsAssigned(Raid(), 50), "the caster party's shaman is left free");
    Check(!MagmadarTremorPlan::IsAssigned(Raid(), 10), "a melee member is never assigned");
}

void RosterOrderDoesNotMatter()
{
    std::vector<MagmadarTremorRaider> raid = Raid();
    std::vector<MagmadarTremorRaider> reversed(raid.rbegin(), raid.rend());
    Check(MagmadarTremorPlan::Assign(raid) == MagmadarTremorPlan::Assign(reversed),
          "every bot computes the same plan whatever order it walks the roster in");
}

void NoShamanCrossesParties()
{
    // Party 1 has melee and no shaman; party 3 has two shamans and no melee.
    std::vector<MagmadarTremorRaider> raid = {Melee(10, 0), Caster(13, 2), Shaman(50, 2), Shaman(51, 2)};
    Check(MagmadarTremorPlan::Assign(raid).empty(), "a totem cannot reach another party, so no shaman is lent");
}

void ShamanMeleeCountsForItsOwnParty()
{
    // An enhancement shaman is melee: its own party needs cover, and it can give it.
    std::vector<MagmadarTremorRaider> raid = {Shaman(60, 3, true)};
    auto const plan = MagmadarTremorPlan::Assign(raid);
    Check(plan.size() == 1 && plan.at(3) == 60, "a melee shaman covers its own party");
}

void DeadAndIneligibleAreSkipped()
{
    std::vector<MagmadarTremorRaider> raid = Raid();
    raid[3].alive = false;         // shaman 30
    raid[5].canSetTremor = false;  // shaman 41, a real player or a shaman without the spell
    auto const plan = MagmadarTremorPlan::Assign(raid);
    Check(plan.count(0) && plan.at(0) == 31, "a dead shaman hands the party to the next one");
    Check(plan.count(1) && plan.at(1) == 40, "an ineligible shaman is never chosen");

    std::vector<MagmadarTremorRaider> deadMelee = {{10, 0, false, true, false}, Shaman(30, 0)};
    Check(MagmadarTremorPlan::Assign(deadMelee).empty(), "a party whose melee are all dead needs no totem");

    std::vector<MagmadarTremorRaider> deadShaman = {Melee(10, 0), {30, 0, false, false, true}};
    Check(MagmadarTremorPlan::Assign(deadShaman).empty(), "a party with only a dead shaman stays uncovered");
}

void CoverWaitsForTheSummon()
{
    MagmadarTremorWatch watch;
    Check(watch.Cover() == MagmadarTremorCover::None, "nothing is covered before an assignment");
    Check(!watch.Update(true, false), "an assignment alone confirms nothing");
    Check(watch.Cover() == MagmadarTremorCover::Pending, "assigned with no totem seen is pending");

    // The action has asked for the cast, but no totem has appeared yet.
    Check(!watch.Update(true, false), "a cast request with no summon confirms nothing");
    Check(watch.Cover() == MagmadarTremorCover::Pending, "still pending until the totem is seen");

    Check(watch.Update(true, true), "the first sight of the totem confirms the cover");
    Check(watch.Cover() == MagmadarTremorCover::Confirmed, "confirmed once the totem is seen");
    Check(!watch.Update(true, true), "a standing totem is confirmed once, not every check");
}

void LostTotemIsConfirmedAgain()
{
    MagmadarTremorWatch watch;
    watch.Update(true, true);
    Check(!watch.Update(true, false), "a totem that died or was left behind is not cover");
    Check(watch.Cover() == MagmadarTremorCover::Pending, "a lost totem drops back to pending");
    Check(watch.Update(true, true), "the next totem is confirmed again");
}

void UnassignedClearsCover()
{
    MagmadarTremorWatch watch;
    watch.Update(true, true);
    Check(!watch.Update(false, true), "a shaman who is no longer assigned reports nothing");
    Check(watch.Cover() == MagmadarTremorCover::None, "cover clears when Magmadar is gone or the shaman is freed");
    Check(watch.Update(true, true), "a new assignment with the totem up is confirmed afresh");
}
}  // namespace

int main()
{
    OneShamanPerMeleeParty();
    RosterOrderDoesNotMatter();
    NoShamanCrossesParties();
    ShamanMeleeCountsForItsOwnParty();
    DeadAndIneligibleAreSkipped();
    CoverWaitsForTheSummon();
    LostTotemIsConfirmedAgain();
    UnassignedClearsCover();

    if (failures)
    {
        std::fprintf(stderr, "%d of %d checks failed\n", failures, checks);
        return EXIT_FAILURE;
    }
    std::printf("magmadar tremor: %d checks passed\n", checks);
    return EXIT_SUCCESS;
}
