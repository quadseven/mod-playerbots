/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_ROAMERGRINDGUARD_H
#define PLAYERBOTS_ROAMERGRINDGUARD_H

#include <cstdint>

// Where a member may grind. A roaming elite - one above normal rank that leaves its spawn, walking
// a waypoint path or wandering - walks into a member wherever that member stands in its zone, and
// the member's own AI fights it without a group. The overseer refuses such a zone's route to a
// party below a full group and walks a lone member out; the grind pos cache must not hand the
// member a cell inside the roamer's walking ground in the first place. These pieces hold no core
// types so they can be tested on their own.
namespace TravelHelpers
{
// How far a member stands from one spot of a roamer's walk, spawn point or waypoint, before the
// cell the member grinds on counts as inside the walking ground. Well above the distance an elite
// aggros at while the member is busy fighting a normal mob of its own.
constexpr float ROAMER_CELL_YARDS = 100.0f;

// A spawn that wanders this far from its spot leaves it and walks into members. The same read the
// overseer's danger query makes.
constexpr float ROAMER_WANDER_YARDS = 15.0f;

// A roamer this far above the member's level is beyond the member to fight alone. The same margin
// the overseer's lone-roamer refusal uses.
constexpr std::int32_t ROAMER_LEVEL_MARGIN = 2;

class RoamerGrindGuard
{
public:
    // A spawn roams when it walks a waypoint path or wanders ROAMER_WANDER_YARDS or more.
    static bool Roams(bool walksWaypoints, float wanderYards)
    {
        return walksWaypoints || wanderYards >= ROAMER_WANDER_YARDS;
    }

    // The ground one spot of a roamer's walk reaches. A waypoint node of the path carries no wander
    // of its own; a spawn point adds the spawn's own wander reach.
    static float ReachYards(float wanderYards) { return ROAMER_CELL_YARDS + wanderYards; }

    // Whether a roamer of `roamerLevel` blocks a member of `level`: from level - ROAMER_LEVEL_MARGIN
    // up, as the overseer's lone-roamer refusal keeps the zone from the member.
    static bool Endangers(std::int32_t roamerLevel, std::int32_t level)
    {
        return roamerLevel >= level - ROAMER_LEVEL_MARGIN;
    }
};
}  // namespace TravelHelpers

#endif
