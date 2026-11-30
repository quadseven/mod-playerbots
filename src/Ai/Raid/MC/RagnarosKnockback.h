/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_RAGNAROSKNOCKBACK_H
#define PLAYERBOTS_RAGNAROSKNOCKBACK_H

#include <cstdint>

// Knockback return order for Ragnaros. Wrath of Ragnaros and Hand of Ragnaros throw the tank and the melee out of
// range together. The boss swings at whoever is first back in melee range, so a melee damage dealer who runs back
// before a tank takes the next hit. These pieces hold no core types so they can be tested on their own.
namespace MoltenCoreHelpers
{
// Upper bound on one hold. If no tank has Ragnaros in melee by then (every tank dead or stuck), melee go back in.
constexpr std::uint32_t RAGNAROS_KNOCKBACK_MAX_HOLD_MS = 10000;

// A melee damage dealer outside melee range waits while no tank is Ragnaros' victim inside melee range.
inline bool RagnarosMeleeMustWait(bool isMeleeDps, bool inMeleeRange, bool tankHoldsInMelee)
{
    return isMeleeDps && !inMeleeRange && !tankHoldsInMelee;
}

// One bot's hold episode. Update may be called many times per tick with the same input.
class RagnarosMeleeHold
{
public:
    // Returns true while the bot must stay out. The hold ends when the wait condition clears or after
    // RAGNAROS_KNOCKBACK_MAX_HOLD_MS, and a new hold can only start once the condition has cleared.
    bool Update(bool mustWait, std::uint32_t nowMs)
    {
        if (!mustWait)
        {
            _active = false;
            _expired = false;
            return false;
        }

        if (_expired)
            return false;

        if (!_active)
        {
            _active = true;
            _startMs = nowMs;
        }

        // Unsigned subtraction keeps the elapsed time right across a clock wrap.
        if (static_cast<std::uint32_t>(nowMs - _startMs) >= RAGNAROS_KNOCKBACK_MAX_HOLD_MS)
        {
            _active = false;
            _expired = true;
            return false;
        }

        return true;
    }

private:
    bool _active = false;
    bool _expired = false;
    std::uint32_t _startMs = 0;
};

// Seen from the tank: reports once each time the tank gets back into melee range after a knockback. The first
// approach at the pull is not a return, so nothing is reported until the tank has been in range once.
class RagnarosTankReturn
{
public:
    bool Update(bool inMeleeRange)
    {
        if (!inMeleeRange)
        {
            if (_seenInRange)
                _knockedOut = true;
            return false;
        }

        _seenInRange = true;
        if (!_knockedOut)
            return false;

        _knockedOut = false;
        return true;
    }

    void Reset()
    {
        _seenInRange = false;
        _knockedOut = false;
    }

private:
    bool _seenInRange = false;
    bool _knockedOut = false;
};
}  // namespace MoltenCoreHelpers

#endif
