/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOT_HEALERSTRATEGY_H
#define _PLAYERBOT_HEALERSTRATEGY_H

#include <cstdint>

// When a bot that heals by its talents must be given its healing strategy back.
//
// A shaman's and a paladin's damage strategies ("ele", "ret") exclude their healing one and hold no heal for the
// party. A saved strategy list loaded at login can hold one of them, written while the bot was alone, and it then
// replaces the healing strategy of a bot that logs in inside a group. A priest's "holy dps" still heals the party
// and a druid keeps "resto", so neither is touched.
namespace HealerStrategy
{
constexpr std::uint8_t PALADIN = 2;
constexpr std::uint8_t SHAMAN = 7;

constexpr bool MustRestoreHeal(std::uint8_t playerClass, bool healsByTalents, bool carriesHealStrategy)
{
    return healsByTalents && !carriesHealStrategy && (playerClass == PALADIN || playerClass == SHAMAN);
}
}  // namespace HealerStrategy

#endif
