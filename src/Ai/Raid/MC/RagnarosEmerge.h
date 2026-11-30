/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_RAGNAROSEMERGE_H
#define PLAYERBOTS_RAGNAROSEMERGE_H

#include <cstdint>

// Threat when Ragnaros emerges. He resets his threat list as he submerges, so when he comes back up every raider stands
// at zero threat. He attacks a random raider and then swings at whoever passes that raider's threat first, preferring
// anyone in melee range. A damage dealer who opens on him at once takes him off the tank before the tank has built any
// threat. These pieces hold no core types so they can be tested on their own.
namespace MoltenCoreHelpers
{
// How long a tank must hold Ragnaros in melee after he emerges before damage dealers open on him. Settle it on the
// testdeck.
constexpr std::uint32_t RAGNAROS_EMERGE_THREAT_LEAD_MS = 3000;

// Upper bound on one emerge hold. If no tank has held him for the lead by then (every tank dead or stuck), damage goes
// out anyway, since the next submerge comes 180 seconds after the emerge whether he is hurt or not.
constexpr std::uint32_t RAGNAROS_EMERGE_MAX_HOLD_MS = 10000;

// Seen from one damage dealer. Update may be called many times per tick with the same input.
class RagnarosEmergeHold
{
public:
    // Only damage dealers hold. The tanks are the ones building the threat, and the healers keep them alive; a heal's
    // threat is split over every enemy in combat with the healer, so it seldom takes him off a tank.
    static bool AppliesTo(bool isTank, bool isHealer) { return !isTank && !isHealer; }

    // submerged: Ragnaros is in combat and cannot be attacked. tankHoldsInMelee: a tank is his victim inside melee
    // range. Returns true while the bot must hold its damage on him. A hold starts the first time he is seen up after
    // being seen submerged, so the pull and a bot that only sees him after the emerge start none. It ends once a tank
    // has held him in melee for RAGNAROS_EMERGE_THREAT_LEAD_MS without a break, or after RAGNAROS_EMERGE_MAX_HOLD_MS.
    bool Update(bool submerged, bool tankHoldsInMelee, std::uint32_t nowMs)
    {
        if (submerged)
        {
            _sawSubmerged = true;
            _active = false;
            return false;
        }

        if (_sawSubmerged)
        {
            _sawSubmerged = false;
            _active = true;
            _emergeMs = nowMs;
            _tankHeld = false;
        }

        if (!_active)
            return false;

        // Unsigned subtraction keeps the elapsed time right across a clock wrap.
        if (static_cast<std::uint32_t>(nowMs - _emergeMs) >= RAGNAROS_EMERGE_MAX_HOLD_MS)
        {
            _active = false;
            return false;
        }

        if (!tankHoldsInMelee)
        {
            // The lead counts from the last time a tank took him, so a tank who loses him starts over.
            _tankHeld = false;
            return true;
        }

        if (!_tankHeld)
        {
            _tankHeld = true;
            _tankSinceMs = nowMs;
        }

        if (static_cast<std::uint32_t>(nowMs - _tankSinceMs) >= RAGNAROS_EMERGE_THREAT_LEAD_MS)
        {
            _active = false;
            return false;
        }

        return true;
    }

    // Before the pull, after a wipe and once he is dead there is no emerge to wait for.
    void Reset()
    {
        _sawSubmerged = false;
        _active = false;
        _tankHeld = false;
    }

private:
    bool _sawSubmerged = false;
    bool _active = false;
    bool _tankHeld = false;
    std::uint32_t _emergeMs = 0;
    std::uint32_t _tankSinceMs = 0;
};
}  // namespace MoltenCoreHelpers

#endif
