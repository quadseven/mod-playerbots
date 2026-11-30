/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_RAGNAROSWALLSPOT_H
#define PLAYERBOTS_RAGNAROSWALLSPOT_H

#include <cmath>
#include <cstddef>
#include <vector>

#include "RagnarosSpacing.h"

// The main tank's wall spot at Ragnaros. Wrath and Hand of Ragnaros throw the tank straight away from him, and the
// server stops a knockback at the first collision along its path. A tank who stands with rock right behind it is
// stopped by the rock and lands still inside his melee range, so no Magma Blast timer starts at all. These pieces hold
// no core types so they can be tested on their own; the caller casts the probe rays against the map.
namespace MoltenCoreHelpers
{
// The tank stands this far past Ragnaros' edge (his combat reach), well inside his melee range.
constexpr float RAGNAROS_WALL_SPOT_INSIDE = 1.0f;

// Spots tried around him, one every 10 degrees.
constexpr std::size_t RAGNAROS_WALL_ANGLES = 36;

// Length of the probe ray behind each spot. It is longer than either knockback throws, so a spot whose probe stops
// inside melee range keeps the tank in melee whatever the throw.
constexpr float RAGNAROS_WALL_PROBE = 30.0f;

// A probe has to stop this far inside melee range to count.
constexpr float RAGNAROS_WALL_MELEE_MARGIN = 0.5f;

// The tank walks to the spot once it is this far off it.
constexpr float RAGNAROS_WALL_TOLERANCE = 2.0f;

// One spot around Ragnaros and where a knockback from it would land.
struct RagnarosWallProbe
{
    RagnarosPoint spot;
    RagnarosPoint landing;
    bool usable;  // the caller found ground at the spot, no lava at either end, and a probe result
};

class RagnarosWallSpot
{
public:
    static constexpr int NONE = -1;

    static RagnarosPoint SpotAt(RagnarosPoint boss, float bossCombatReach, std::size_t index)
    {
        float const angle = Angle(index);
        float const radius = bossCombatReach + RAGNAROS_WALL_SPOT_INSIDE;
        return {boss.x + radius * std::cos(angle), boss.y + radius * std::sin(angle)};
    }

    // The far end of the probe: straight on from the spot, away from Ragnaros, as the knockback flies.
    static RagnarosPoint ProbeEnd(RagnarosPoint boss, RagnarosPoint spot)
    {
        float const dx = spot.x - boss.x;
        float const dy = spot.y - boss.y;
        float const length = std::hypot(dx, dy);
        if (length <= 0.0f)
            return spot;
        return {spot.x + RAGNAROS_WALL_PROBE * dx / length, spot.y + RAGNAROS_WALL_PROBE * dy / length};
    }

    // The usable spot whose knockback lands inside melee range, nearest to the tank. meleeRange is a centre distance
    // from Ragnaros. Returns the index into probes, or NONE when no spot around him has rock close enough behind it.
    static int Pick(std::vector<RagnarosWallProbe> const& probes, RagnarosPoint boss, float meleeRange,
                    RagnarosPoint tank)
    {
        int best = NONE;
        float bestDistance = 0.0f;
        for (std::size_t i = 0; i < probes.size(); ++i)
        {
            RagnarosWallProbe const& probe = probes[i];
            if (!probe.usable || RagnarosDistance(probe.landing, boss) > meleeRange - RAGNAROS_WALL_MELEE_MARGIN)
                continue;

            float const distance = RagnarosDistance(probe.spot, tank);
            if (best == NONE || distance < bestDistance)
            {
                best = static_cast<int>(i);
                bestDistance = distance;
            }
        }
        return best;
    }

    static bool NeedsMove(RagnarosPoint tank, RagnarosPoint spot)
    {
        return RagnarosDistance(tank, spot) > RAGNAROS_WALL_TOLERANCE;
    }

private:
    static float Angle(std::size_t index)
    {
        constexpr float TWO_PI = 6.28318530718f;
        return TWO_PI * static_cast<float>(index % RAGNAROS_WALL_ANGLES) / static_cast<float>(RAGNAROS_WALL_ANGLES);
    }
};
}  // namespace MoltenCoreHelpers

#endif
