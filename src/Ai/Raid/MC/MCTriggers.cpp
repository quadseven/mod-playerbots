/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "MCTriggers.h"
#include "MCActions.h"
#include "MCHelpers.h"
#include "MotionMaster.h"
#include "RagnarosKnockback.h"
#include "RagnarosSpacing.h"
#include "RagnarosSubmerge.h"
#include "SharedDefines.h"
#include "SpellAuras.h"

using namespace MoltenCoreHelpers;

static bool IsInMagma(Player* bot)
{
    LiquidData const& liquid = bot->GetLiquidData();
    return (liquid.Flags & MAP_LIQUID_TYPE_MAGMA) &&
           (liquid.Status & (LIQUID_MAP_WATER_WALK | LIQUID_MAP_IN_WATER | LIQUID_MAP_UNDER_WATER));
}

bool McLivingBombDebuffTrigger::IsActive()
{
    // No check for Baron Geddon, because bots may have the bomb even after Geddon died.
    return bot->HasAura(SPELL_LIVING_BOMB);
}

bool McBaronGeddonInfernoTrigger::IsActive()
{
    if (Unit* boss = AI_VALUE2(Unit*, "find target", "baron geddon"))
        return boss->HasAura(SPELL_INFERNO);
    return false;
}

bool McMagmadarTremorTotemTrigger::IsActive()
{
    if (bot->getClass() != CLASS_SHAMAN)
        return false;

    // Both values are cached; the assignment is rechecked once a second.
    bool const assigned = AI_VALUE(bool, "mc magmadar tremor shaman");
    bool const summoned = assigned && AI_VALUE2(bool, "has totem", "tremor totem");
    if (_watch.Update(assigned, summoned))
        LOG_INFO("playerbots", "[MC] magmadar tremor: {} has a Tremor Totem down for party {}", bot->GetName(),
                 bot->GetSubGroup() + 1);

    return assigned && !summoned;
}

bool McShazzrahRangedTrigger::IsActive()
{
    // Only fire inside Arcane Explosion range. The move-away action no-ops
    // beyond it, so an unconditional trigger makes every already-safe ranged
    // bot attempt a failing move each tick.
    if (!PlayerbotAI::IsRanged(bot))
        return false;

    Unit* boss = AI_VALUE2(Unit*, "find target", "shazzrah");
    return boss && bot->GetDistance2d(boss) < ARCANE_EXPLOSION_DISTANCE;
}

bool McInLavaTrigger::IsActive() { return IsInMagma(bot); }

bool McRagnarosTankReturnTrigger::IsActive()
{
    if (!PlayerbotAI::IsTank(bot))
        return false;

    // Submerged, Ragnaros cannot be attacked and the Sons of Flame are the fight.
    Unit* boss = AI_VALUE2(Unit*, "find target", "ragnaros");
    if (!boss || !boss->IsAlive() || boss->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE))
        return false;

    // The knockback flight and a charge both run in the controlled motion slot. Casting during either would cut it.
    bool const controlledMotion = bot->GetMotionMaster()->GetMotionSlotType(MOTION_SLOT_CONTROLLED) != NULL_MOTION_TYPE;
    return RagnarosTankCloser::NeedsCloser(boss->IsWithinMeleeRange(bot), controlledMotion, IsInMagma(bot),
                                           bot->GetDistance(boss));
}

bool McRagnarosTankTakeOverTrigger::IsActive()
{
    if (!PlayerbotAI::IsTank(bot))
        return false;

    Unit* boss = AI_VALUE2(Unit*, "find target", "ragnaros");
    if (!boss || !boss->IsAlive() || boss->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE))
        return false;

    Unit* victim = boss->GetVictim();
    return RagnarosTankTaunt::ShouldTakeOver(victim != nullptr, victim == bot, boss->IsWithinMeleeRange(bot),
                                             victim && boss->IsWithinMeleeRange(victim));
}

bool McRagnarosRangedSpacingTrigger::IsActive()
{
    // Cheap role check before the boss lookup and the group scan.
    if (!PlayerbotAI::IsRanged(bot) || PlayerbotAI::IsTank(bot))
        return false;

    // A knockback flight is not the time to pick a spot; the lava escape handles a landing in the lava.
    if (bot->GetMotionMaster()->GetMotionSlotType(MOTION_SLOT_CONTROLLED) != NULL_MOTION_TYPE || IsInMagma(bot))
        return false;

    Unit* boss = AI_VALUE2(Unit*, "find target", "ragnaros");
    RagnarosRangedSpacing::Limits limits{};
    std::vector<RagnarosPoint> others;
    if (!McRagnarosRangedSpacingAction::ReadSpacing(bot, boss, limits, others))
        return false;

    return RagnarosRangedSpacing::NeedsMove({bot->GetPositionX(), bot->GetPositionY()}, limits, others);
}

bool McRagnarosSonsPickupTrigger::IsActive()
{
    // The share and the pickup are worked out in the action's isUseful().
    return PlayerbotAI::IsTank(bot) && AI_VALUE2(Unit*, "find target", "son of flame");
}

bool McRagnarosSubmergeSpacingTrigger::IsActive()
{
    // Cheap role check before the boss lookup and the scans.
    if (!RagnarosSubmergeSpacing::KeepsOffSons(PlayerbotAI::IsTank(bot), PlayerbotAI::IsHeal(bot),
                                               PlayerbotAI::IsRanged(bot), bot->getPowerType() == POWER_MANA))
        return false;

    // A knockback flight is not the time to pick a spot; the lava escape handles a landing in the lava.
    if (bot->GetMotionMaster()->GetMotionSlotType(MOTION_SLOT_CONTROLLED) != NULL_MOTION_TYPE || IsInMagma(bot))
        return false;

    Unit* boss = AI_VALUE2(Unit*, "find target", "ragnaros");
    bool toRamp = false;
    std::vector<RagnarosPoint> sons;
    std::vector<RagnarosPoint> others;
    if (!McRagnarosSubmergeSpacingAction::ReadSubmerge(botAI, bot, boss, toRamp, sons, others))
        return false;

    return RagnarosSubmergeSpacing::NeedsMove({bot->GetPositionX(), bot->GetPositionY()}, toRamp, sons);
}

bool McRagnarosWallSpotTrigger::IsActive()
{
    if (!PlayerbotAI::IsMainTank(bot))
        return false;

    Unit* boss = AI_VALUE2(Unit*, "find target", "ragnaros");
    if (!boss || !boss->IsAlive() || boss->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE))
        return false;

    // Only a tank who holds him walks to the wall, and never mid-flight or in lava. Whether a spot exists is worked
    // out once in the action's isUseful().
    if (bot->GetMotionMaster()->GetMotionSlotType(MOTION_SLOT_CONTROLLED) != NULL_MOTION_TYPE || IsInMagma(bot))
        return false;
    return boss->GetVictim() == bot && boss->IsWithinMeleeRange(bot);
}

bool McGarrAssistTankTrigger::IsActive()
{
    return FindGarrForAssistTank(bot) != nullptr;
}

bool McGolemaggMagmaSplashTrigger::IsActive()
{
    if (PlayerbotAI::IsTank(bot))
        return false;

    Unit* boss = AI_VALUE2(Unit*, "find target", "golemagg the incinerator");
    if (!boss)
        return false;

    // Below 10% the fight is a burn race (Earthquake pulses, Core Ragers
    // converge): stack management stops mattering, melee return to dps.
    if (boss->GetHealthPct() <= 10.0f)
        return false;

    Aura* splash = bot->GetAura(SPELL_MAGMA_SPLASH);
    if (!splash || splash->GetStackAmount() < MAGMA_SPLASH_BACK_OFF_STACKS)
        return false;

    // Only fire while still inside swing range; once the bot has backed off,
    // the multiplier keeps it from re-engaging until the stack expires.
    return bot->GetDistance2d(boss) < MAGMA_SPLASH_BACK_OFF_DISTANCE;
}

bool McGolemaggMarkBossTrigger::IsActive()
{
    // any tank may mark the boss
    return PlayerbotAI::IsTank(bot) && AI_VALUE2(Unit*, "find target", "golemagg the incinerator");
}

bool McGolemaggIsMainTankTrigger::IsActive()
{
    return PlayerbotAI::IsMainTank(bot) && AI_VALUE2(Unit*, "find target", "golemagg the incinerator");
}

bool McGolemaggIsAssistTankTrigger::IsActive()
{
    return PlayerbotAI::IsAssistTank(bot) && AI_VALUE2(Unit*, "find target", "golemagg the incinerator");
}

bool McGolemaggIsHealerTrigger::IsActive()
{
    return PlayerbotAI::IsHeal(bot) && AI_VALUE2(Unit*, "find target", "golemagg the incinerator");
}

bool McCoreHoundMarkTrigger::IsActive()
{
    return PlayerbotAI::IsMainTank(bot) && AI_VALUE2(Unit*, "find target", "core hound");
}
