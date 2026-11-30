/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_RAGNAROSSUBMERGE_H
#define PLAYERBOTS_RAGNAROSSUBMERGE_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "RagnarosSpacing.h"

// Where healers and ranged mana users stand while Ragnaros is submerged. The eight Sons of Flame are put in combat
// with the whole zone and each runs at whoever it rolls, and every Son burns the mana of anyone close to it. Nothing
// moved the healers back or kept the casters off the Sons. These pieces hold no core types so they can be tested on
// their own.
namespace MoltenCoreHelpers
{
// The ramp: the highest point of the stone path that rings the lair, taken from the Lava Surger patrol in the core's
// waypoint data (about 15 yards above the platform), where the path climbs away from the lava. The Sons spawn on the
// rim of the lava, so this is the dry ground farthest from them. Settle it on the testdeck; the action still checks
// ground, lava and a path before it walks there.
constexpr RagnarosPoint RAGNAROS_RAMP{913.787f, -875.537f};

// A healer counts as on the ramp within this distance of it, so several healers fit without standing on each other.
constexpr float RAGNAROS_RAMP_REACH = 8.0f;

// Encounter guides give the Sons' mana burn about 8 yards around them. Mana users keep this far from every living Son,
// with room to spare, since a Son keeps moving while it chases its victim.
constexpr float RAGNAROS_SON_BURN_CLEARANCE = 12.0f;

// Candidate spots: rings around the bot, short steps first, then the ramp and a small ring around it for a healer
// who is far away.
constexpr std::array<float, 4> RAGNAROS_SUBMERGE_STEPS{{4.0f, 8.0f, 12.0f, 16.0f}};
constexpr std::size_t RAGNAROS_SUBMERGE_DIRECTIONS = 12;
constexpr float RAGNAROS_RAMP_RING = 4.0f;
constexpr std::size_t RAGNAROS_RAMP_RING_POINTS = 8;

// The check scans the Sons, so it runs once a second, like the vent spacing.
constexpr std::int32_t RAGNAROS_SUBMERGE_CHECK_MS = 1000;

class RagnarosSubmergeSpacing
{
public:
    // Healers fall back to the ramp; other ranged mana users only keep off the Sons. Melee who use mana fight the
    // Sons and take the burn, and tanks pick the Sons up.
    static bool FallsBackToRamp(bool isTank, bool isHealer) { return !isTank && isHealer; }

    static bool KeepsOffSons(bool isTank, bool isHealer, bool isRanged, bool usesMana)
    {
        if (isTank || !usesMana)
            return false;
        return isHealer || isRanged;
    }

    static float NearestSon(RagnarosPoint p, std::vector<RagnarosPoint> const& sons)
    {
        float nearest = -1.0f;
        for (RagnarosPoint const& son : sons)
        {
            float const d = RagnarosDistance(p, son);
            if (nearest < 0.0f || d < nearest)
                nearest = d;
        }
        return nearest;
    }

    // Seen from the bot where it stands now. Only a spot past a limit by the slack sends it moving, so it does not
    // step back and forth across a line.
    static bool NeedsMove(RagnarosPoint current, bool toRamp, std::vector<RagnarosPoint> const& sons)
    {
        if (toRamp && RagnarosDistance(current, RAGNAROS_RAMP) > RAGNAROS_RAMP_REACH + RAGNAROS_SPACING_SLACK)
            return true;
        return NearSon(current, sons, RAGNAROS_SON_BURN_CLEARANCE - RAGNAROS_SPACING_SLACK);
    }

    static std::vector<RagnarosPoint> Candidates(RagnarosPoint current, bool toRamp)
    {
        std::vector<RagnarosPoint> candidates;
        candidates.reserve(RAGNAROS_SUBMERGE_STEPS.size() * RAGNAROS_SUBMERGE_DIRECTIONS + RAGNAROS_RAMP_RING_POINTS +
                           1);
        for (float step : RAGNAROS_SUBMERGE_STEPS)
        {
            for (std::size_t i = 0; i < RAGNAROS_SUBMERGE_DIRECTIONS; ++i)
            {
                float const angle = TWO_PI * static_cast<float>(i) / static_cast<float>(RAGNAROS_SUBMERGE_DIRECTIONS);
                candidates.push_back({current.x + step * std::cos(angle), current.y + step * std::sin(angle)});
            }
        }

        if (toRamp)
        {
            candidates.push_back(RAGNAROS_RAMP);
            for (std::size_t i = 0; i < RAGNAROS_RAMP_RING_POINTS; ++i)
            {
                float const angle = TWO_PI * static_cast<float>(i) / static_cast<float>(RAGNAROS_RAMP_RING_POINTS);
                candidates.push_back({RAGNAROS_RAMP.x + RAGNAROS_RAMP_RING * std::cos(angle),
                                      RAGNAROS_RAMP.y + RAGNAROS_RAMP_RING * std::sin(angle)});
            }
        }
        return candidates;
    }

    // Indices of the candidates that clear every Son by the burn clearance and the slack, best first: fewest raiders
    // inside the ranged spread, then the shortest walk. A healer only takes spots on the ramp; if a Son sits on the
    // ramp, it takes any spot clear of the Sons instead. The caller still checks each for ground, lava and a path.
    static std::vector<std::size_t> Rank(RagnarosPoint current, std::vector<RagnarosPoint> const& candidates,
                                         bool toRamp, std::vector<RagnarosPoint> const& sons,
                                         std::vector<RagnarosPoint> const& others)
    {
        if (toRamp)
        {
            std::vector<std::size_t> onRamp = RankWhere(current, candidates, true, sons, others);
            if (!onRamp.empty())
                return onRamp;
        }
        return RankWhere(current, candidates, false, sons, others);
    }

private:
    static constexpr float TWO_PI = 6.28318530718f;

    static bool NearSon(RagnarosPoint p, std::vector<RagnarosPoint> const& sons, float clearance)
    {
        float const nearest = NearestSon(p, sons);
        return nearest >= 0.0f && nearest < clearance;
    }

    static std::vector<std::size_t> RankWhere(RagnarosPoint current, std::vector<RagnarosPoint> const& candidates,
                                              bool onRamp, std::vector<RagnarosPoint> const& sons,
                                              std::vector<RagnarosPoint> const& others)
    {
        struct Scored
        {
            std::size_t index;
            std::size_t crowding;
            float travel;
        };

        std::vector<Scored> scored;
        for (std::size_t i = 0; i < candidates.size(); ++i)
        {
            RagnarosPoint const p = candidates[i];
            if (NearSon(p, sons, RAGNAROS_SON_BURN_CLEARANCE + RAGNAROS_SPACING_SLACK))
                continue;
            if (onRamp && RagnarosDistance(p, RAGNAROS_RAMP) > RAGNAROS_RAMP_REACH - RAGNAROS_SPACING_SLACK)
                continue;
            scored.push_back(
                {i, RagnarosRangedSpacing::Crowding(p, others, RAGNAROS_RANGED_SPREAD), RagnarosDistance(current, p)});
        }

        std::stable_sort(scored.begin(), scored.end(), [](Scored const& a, Scored const& b)
                         { return a.crowding != b.crowding ? a.crowding < b.crowding : a.travel < b.travel; });

        std::vector<std::size_t> order;
        order.reserve(scored.size());
        for (Scored const& s : scored)
            order.push_back(s.index);
        return order;
    }
};
}  // namespace MoltenCoreHelpers

#endif
