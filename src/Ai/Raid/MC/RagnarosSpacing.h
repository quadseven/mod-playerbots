/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_RAGNAROSSPACING_H
#define PLAYERBOTS_RAGNAROSSPACING_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

// Where ranged and healers stand at Ragnaros. Lava Burst erupts from fixed vents: every 10 seconds the boss picks
// three of eight summon spells, each of which places the trap at one fixed spot and sets it off at once, so a bot can
// only dodge it by not standing there in the first place. The vents sit 30 to 44 yards from the boss, which is where
// ranged stand, and nothing in the bot AI knows them. These pieces hold no core types so they can be tested on their
// own.
namespace MoltenCoreHelpers
{
struct RagnarosPoint
{
    float x;
    float y;
};

inline float RagnarosDistance(RagnarosPoint a, RagnarosPoint b) { return std::hypot(a.x - b.x, a.y - b.y); }

// Positions of the eight Lava Burst summon spells the boss script picks from (spell_target_position, map 409). The
// ninth summon spell, 21904, is not in the script's list and never fires.
constexpr std::array<RagnarosPoint, 8> RAGNAROS_LAVA_BURST_VENTS{{
    {871.54f, -839.115f},   // 21886
    {843.509f, -798.313f},  // 21900
    {827.276f, -874.028f},  // 21901
    {864.573f, -806.463f},  // 21902
    {819.757f, -807.176f},  // 21903
    {892.633f, -790.41f},   // 21905
    {906.695f, -828.611f},  // 21906
    {862.862f, -866.955f},  // 21907
}};

// The eruption's radius lives in the client spell data, not in the server tables, so this is a margin to settle on
// the testdeck rather than a measured value.
constexpr float RAGNAROS_LAVA_BURST_CLEARANCE = 10.0f;

// Ranged and healers keep this far apart, so one eruption, or the knockback of Might of Ragnaros around a mana user,
// reaches as few of them as the room allows.
constexpr float RAGNAROS_RANGED_SPREAD = 8.0f;

// Distances from Ragnaros' edge (his combat reach). His melee range ends a few yards past the edge, and both Wrath and
// Hand of Ragnaros throw whoever stands in it. Spell range is measured edge to edge, so the outer bound keeps 30 yard
// spells in range with room to spare.
constexpr float RAGNAROS_RANGED_MIN_GAP = 10.0f;
constexpr float RAGNAROS_RANGED_MAX_GAP = 26.0f;

// A healer stays this close to Ragnaros' victim, centre to centre, so a 40 yard heal reaches the tank.
constexpr float RAGNAROS_HEALER_TANK_REACH = 35.0f;

// A spot that is only just outside a limit is left alone, and a new spot has to clear every limit by this much, so a
// bot does not step back and forth across a line.
constexpr float RAGNAROS_SPACING_SLACK = 1.5f;

// Candidate spots: rings around the bot first, so short steps are tried before long ones, then a ring through the
// middle of the band around the boss for a bot who is far off.
constexpr std::array<float, 3> RAGNAROS_SPACING_STEPS{{4.0f, 8.0f, 12.0f}};
constexpr std::size_t RAGNAROS_SPACING_DIRECTIONS = 12;
constexpr std::size_t RAGNAROS_SPACING_BAND_POINTS = 24;

// The spacing check runs once a second: the vents fire every 10 seconds and the check scans the group.
constexpr std::int32_t RAGNAROS_SPACING_CHECK_MS = 1000;

class RagnarosRangedSpacing
{
public:
    // minFromBoss and maxFromBoss are centre distances, from RAGNAROS_RANGED_MIN_GAP and RAGNAROS_RANGED_MAX_GAP plus
    // the boss's combat reach. hasAnchor is set for a healer, with anchor at Ragnaros' victim.
    struct Limits
    {
        RagnarosPoint boss;
        float minFromBoss;
        float maxFromBoss;
        bool hasAnchor;
        RagnarosPoint anchor;
    };

    static Limits MakeLimits(RagnarosPoint boss, float bossCombatReach, bool hasAnchor, RagnarosPoint anchor)
    {
        return {boss, bossCombatReach + RAGNAROS_RANGED_MIN_GAP, bossCombatReach + RAGNAROS_RANGED_MAX_GAP, hasAnchor,
                anchor};
    }

    static float NearestVent(RagnarosPoint p)
    {
        float nearest = RagnarosDistance(p, RAGNAROS_LAVA_BURST_VENTS[0]);
        for (RagnarosPoint const& vent : RAGNAROS_LAVA_BURST_VENTS)
            nearest = std::min(nearest, RagnarosDistance(p, vent));
        return nearest;
    }

    static std::size_t Crowding(RagnarosPoint p, std::vector<RagnarosPoint> const& others, float spread)
    {
        std::size_t count = 0;
        for (RagnarosPoint const& other : others)
            if (RagnarosDistance(p, other) < spread)
                ++count;
        return count;
    }

    // Seen from a ranged bot or a healer where it stands now. Only a spot past a limit by the slack, or a raider
    // inside the spread less the slack, sends the bot moving.
    static bool NeedsMove(RagnarosPoint current, Limits const& limits, std::vector<RagnarosPoint> const& others)
    {
        return !Fits(current, limits, -RAGNAROS_SPACING_SLACK) ||
               Crowding(current, others, RAGNAROS_RANGED_SPREAD - RAGNAROS_SPACING_SLACK) > 0;
    }

    static std::vector<RagnarosPoint> Candidates(RagnarosPoint current, Limits const& limits)
    {
        std::vector<RagnarosPoint> candidates;
        candidates.reserve(RAGNAROS_SPACING_STEPS.size() * RAGNAROS_SPACING_DIRECTIONS + RAGNAROS_SPACING_BAND_POINTS);
        for (float step : RAGNAROS_SPACING_STEPS)
        {
            for (std::size_t i = 0; i < RAGNAROS_SPACING_DIRECTIONS; ++i)
            {
                float const angle = TWO_PI * static_cast<float>(i) / static_cast<float>(RAGNAROS_SPACING_DIRECTIONS);
                candidates.push_back({current.x + step * std::cos(angle), current.y + step * std::sin(angle)});
            }
        }

        float const middle = (limits.minFromBoss + limits.maxFromBoss) / 2.0f;
        for (std::size_t i = 0; i < RAGNAROS_SPACING_BAND_POINTS; ++i)
        {
            float const angle = TWO_PI * static_cast<float>(i) / static_cast<float>(RAGNAROS_SPACING_BAND_POINTS);
            candidates.push_back({limits.boss.x + middle * std::cos(angle), limits.boss.y + middle * std::sin(angle)});
        }
        return candidates;
    }

    // Indices of the candidates that clear every limit by the slack, best first: fewest raiders inside the spread,
    // then the shortest walk. The caller still checks each for ground, lava, line of sight and a path, in this order.
    static std::vector<std::size_t> Rank(RagnarosPoint current, std::vector<RagnarosPoint> const& candidates,
                                         Limits const& limits, std::vector<RagnarosPoint> const& others)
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
            if (!Fits(candidates[i], limits, RAGNAROS_SPACING_SLACK))
                continue;
            scored.push_back(
                {i, Crowding(candidates[i], others, RAGNAROS_RANGED_SPREAD), RagnarosDistance(current, candidates[i])});
        }

        std::stable_sort(scored.begin(), scored.end(), [](Scored const& a, Scored const& b)
                         { return a.crowding != b.crowding ? a.crowding < b.crowding : a.travel < b.travel; });

        std::vector<std::size_t> order;
        order.reserve(scored.size());
        for (Scored const& s : scored)
            order.push_back(s.index);
        return order;
    }

private:
    static constexpr float TWO_PI = 6.28318530718f;

    // margin > 0 asks a spot to clear each limit by that much; margin < 0 lets it sit that far past one.
    static bool Fits(RagnarosPoint p, Limits const& limits, float margin)
    {
        float const fromBoss = RagnarosDistance(p, limits.boss);
        if (fromBoss < limits.minFromBoss + margin || fromBoss > limits.maxFromBoss - margin)
            return false;
        if (NearestVent(p) < RAGNAROS_LAVA_BURST_CLEARANCE + margin)
            return false;
        return !limits.hasAnchor || RagnarosDistance(p, limits.anchor) <= RAGNAROS_HEALER_TANK_REACH - margin;
    }
};
}  // namespace MoltenCoreHelpers

#endif
