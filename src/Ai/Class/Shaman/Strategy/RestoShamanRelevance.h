/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOT_RESTOSHAMANRELEVANCE_H
#define _PLAYERBOT_RESTOSHAMANRELEVANCE_H

// The order of a Restoration shaman's heals for a party member at critical health, and of the walk to a member out
// of range. They stand where the other healers have theirs: above the combat movers (30), which won the turn while
// these heals stood at 23 to 25, and below the walk to an unreachable member.
namespace RestoShamanRelevance
{
inline constexpr float CRITICAL_RIPTIDE = 36.0f;
inline constexpr float CRITICAL_HEALING_WAVE = 35.0f;
inline constexpr float CRITICAL_LESSER_HEALING_WAVE = 34.0f;
inline constexpr float REACH_PARTY_MEMBER = 40.0f;
}  // namespace RestoShamanRelevance

#endif
