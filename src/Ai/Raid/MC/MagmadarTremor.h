/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_MAGMADARTREMOR_H
#define PLAYERBOTS_MAGMADARTREMOR_H

#include <cstdint>
#include <map>
#include <vector>

// Tremor Totem for Magmadar. He casts Panic, a fear on the raiders around him, 9.5 seconds into the fight and every
// 31 to 38 seconds after, and a feared tank lets him loose on the raid. A shaman's totem only reaches the shaman's own
// party, so each party with melee in it (tanks included) needs one of its own shamans to keep a Tremor Totem down.
// These pieces hold no core types so they can be tested on their own.
namespace MoltenCoreHelpers
{
// How close Magmadar must be before an assigned shaman sets the totem. Wide enough that the totem goes down while the
// raid gathers for the pull, not when Panic has already landed.
constexpr float MAGMADAR_TREMOR_PREP_RANGE = 60.0f;

// One raid member as the planner sees it.
struct MagmadarTremorRaider
{
    std::uint64_t guid;
    std::uint8_t subgroup;
    bool alive;
    // Melee damage dealer or tank: the members who stand inside Panic's reach.
    bool melee;
    // A bot shaman who knows Tremor Totem. Real players are never assigned; they set their own totems.
    bool canSetTremor;
};

class MagmadarTremorPlan
{
public:
    // Returns, for each party with a living melee member, the living eligible shaman of that same party with the lowest
    // GUID. A party with no such shaman gets no entry: no other party's shaman can cover it. Each shaman is in one
    // party, so no shaman is ever assigned twice.
    static std::map<std::uint8_t, std::uint64_t> Assign(std::vector<MagmadarTremorRaider> const& raiders)
    {
        std::map<std::uint8_t, bool> meleeParties;
        for (MagmadarTremorRaider const& raider : raiders)
        {
            if (raider.alive && raider.melee)
                meleeParties[raider.subgroup] = true;
        }

        std::map<std::uint8_t, std::uint64_t> assigned;
        for (MagmadarTremorRaider const& raider : raiders)
        {
            if (!raider.alive || !raider.canSetTremor || !meleeParties.count(raider.subgroup))
                continue;

            auto const found = assigned.find(raider.subgroup);
            if (found == assigned.end() || raider.guid < found->second)
                assigned[raider.subgroup] = raider.guid;
        }

        return assigned;
    }

    // True when the shaman with this GUID holds its party's Tremor Totem.
    static bool IsAssigned(std::vector<MagmadarTremorRaider> const& raiders, std::uint64_t guid)
    {
        for (auto const& [subgroup, shaman] : Assign(raiders))
        {
            if (shaman == guid)
                return true;
        }

        return false;
    }
};

// What one assigned shaman knows about its party's cover.
enum class MagmadarTremorCover : std::uint8_t
{
    // Not assigned, or Magmadar is not near.
    None,
    // Assigned, and no Tremor Totem of this shaman has been seen yet. A cast that was only requested stays here.
    Pending,
    // The shaman's Tremor Totem has been seen in the world.
    Confirmed,
};

// Seen from one shaman, once per trigger check. Cover is reported only from an observed summon, never from a cast
// request, since a cast can fail, be interrupted or land out of range.
class MagmadarTremorWatch
{
public:
    // Returns true exactly when the cover becomes Confirmed, so the caller logs it once per totem.
    bool Update(bool assigned, bool summonObserved)
    {
        MagmadarTremorCover const next = !assigned        ? MagmadarTremorCover::None
                                         : summonObserved ? MagmadarTremorCover::Confirmed
                                                          : MagmadarTremorCover::Pending;
        bool const confirmedNow = next == MagmadarTremorCover::Confirmed && _cover != MagmadarTremorCover::Confirmed;
        _cover = next;
        return confirmedNow;
    }

    MagmadarTremorCover Cover() const { return _cover; }

private:
    MagmadarTremorCover _cover = MagmadarTremorCover::None;
};
}  // namespace MoltenCoreHelpers

#endif
