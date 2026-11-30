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

// The tank's own return after a knockback. Ragnaros scans for melee every 500 ms and casts Magma Blast on his victim
// 4 seconds after it leaves melee range, so a gap closer that lands within about a second keeps most knockbacks from
// ever drawing a Blast. Charge, Intercept and Feral Charge share the same range window.
enum class RagnarosCloser : std::uint8_t
{
    None,
    Charge,
    FeralCharge,
    Intercept,
};

// Range window of the three closers, measured between the two units' combat reach as the core's range check does.
constexpr float RAGNAROS_CLOSER_MIN_RANGE = 8.0f;
constexpr float RAGNAROS_CLOSER_MAX_RANGE = 25.0f;

class RagnarosTankCloser
{
public:
    // Seen from a tank: out of melee range, landed and not already moving under a charge or a knockback, on dry
    // ground and inside the closer window. A tank in lava keeps the lava walk-out, and a tank too close to charge
    // runs back the usual way.
    static bool NeedsCloser(bool inMeleeRange, bool controlledMotion, bool inLava, float distance)
    {
        if (inMeleeRange || controlledMotion || inLava)
            return false;
        return distance >= RAGNAROS_CLOSER_MIN_RANGE && distance <= RAGNAROS_CLOSER_MAX_RANGE;
    }

    // Charge and Intercept need Battle and Berserker Stance unless the warrior has Warbringer, which allows both in
    // combat and in any stance. The bots' cast check lets a closer through in the wrong stance, so the stance is
    // checked here.
    static bool WarriorCloserUsable(bool spellReady, bool hasWarbringer, bool inRequiredStance)
    {
        return spellReady && (hasWarbringer || inRequiredStance);
    }

    // Charge has the shortest cooldown, so it goes first. Intercept is the warrior's second closer while Charge is on
    // cooldown. A druid's Feral Charge needs Bear Form, which the caller checks.
    static RagnarosCloser Pick(bool chargeUsable, bool feralChargeUsable, bool interceptUsable)
    {
        if (chargeUsable)
            return RagnarosCloser::Charge;
        if (feralChargeUsable)
            return RagnarosCloser::FeralCharge;
        if (interceptUsable)
            return RagnarosCloser::Intercept;
        return RagnarosCloser::None;
    }

    // Spell names as the bots' spell lookup knows them.
    static char const* SpellName(RagnarosCloser closer)
    {
        switch (closer)
        {
            case RagnarosCloser::Charge:
                return "charge";
            case RagnarosCloser::FeralCharge:
                return "feral charge - bear";
            case RagnarosCloser::Intercept:
                return "intercept";
            case RagnarosCloser::None:
                break;
        }
        return nullptr;
    }
};

// Taunts around a knockback. Ragnaros keeps an out of range victim until another target passes 110% of its threat
// in melee or 130% anywhere, so after a knockback the boss stays on the thrown tank and the Magma Blast timer runs. A
// taunt is taken first in that comparison and fixes the boss on the taunter wherever the taunter stands.
class RagnarosTankTaunt
{
public:
    // A tank in melee range takes Ragnaros from a victim outside it, before Magma Blast lands on that victim.
    static bool ShouldTakeOver(bool hasVictim, bool isVictim, bool inMeleeRange, bool victimInMeleeRange)
    {
        return hasVictim && !isVictim && inMeleeRange && !victimInMeleeRange;
    }

    // A tank outside melee range does not taunt Ragnaros away from a tank who holds him in melee, because the taunt
    // would fix him on a target he cannot hit and start the Magma Blast timer. A taunt off a non-tank still goes out,
    // since a Blast on a tank is better than his melee on anyone else.
    static bool HoldTaunt(bool inMeleeRange, bool victimIsTank, bool victimInMeleeRange)
    {
        return !inMeleeRange && victimIsTank && victimInMeleeRange;
    }
};
}  // namespace MoltenCoreHelpers

#endif
