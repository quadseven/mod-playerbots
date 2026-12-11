/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "MCMultipliers.h"
#include "AttackAction.h"
#include "ChooseTargetActions.h"
#include "DKActions.h"
#include "DruidActions.h"
#include "DruidBearActions.h"
#include "GenericSpellActions.h"
#include "HunterActions.h"
#include "Log.h"
#include "MCActions.h"
#include "MCHelpers.h"
#include "MovementActions.h"
#include "PaladinActions.h"
#include "Playerbots.h"
#include "ReachTargetActions.h"
#include "ShamanActions.h"
#include "SpellAuras.h"
#include "Timer.h"
#include "WarriorActions.h"

using namespace MoltenCoreHelpers;

static bool IsDpsBotWithAoeAction(Player* bot, Action* action)
{
    if (PlayerbotAI::IsDps(bot))
    {
        if (dynamic_cast<DpsAoeAction*>(action) || dynamic_cast<CastConsecrationAction*>(action) ||
            dynamic_cast<CastStarfallAction*>(action) || dynamic_cast<CastWhirlwindAction*>(action) ||
            dynamic_cast<CastMagmaTotemAction*>(action) || dynamic_cast<CastExplosiveTrapAction*>(action) ||
            dynamic_cast<CastDeathAndDecayAction*>(action))
            return true;

        if (auto castSpellAction = dynamic_cast<CastSpellAction*>(action))
        {
            if (castSpellAction->getThreatType() == Action::ActionThreatType::Aoe)
                return true;
        }
    }
    return false;
}

float MagmadarTremorTotemMultiplier::GetValue(Action* action)
{
    if (bot->getClass() != CLASS_SHAMAN)
        return 1.0f;

    // The earth totem strategies recast their own totem over any other earth totem, and Call of the Elements and
    // Totemic Recall would replace or remove it too.
    bool const competing = dynamic_cast<CastStrengthOfEarthTotemAction*>(action) ||
                           dynamic_cast<CastStoneskinTotemAction*>(action) ||
                           dynamic_cast<CastEarthbindTotemAction*>(action) ||
                           dynamic_cast<CastCallOfTheElementsAction*>(action) ||
                           dynamic_cast<CastTotemicRecallAction*>(action);
    if (!competing)
        return 1.0f;

    return AI_VALUE(bool, "mc magmadar tremor shaman") ? 0.0f : 1.0f;
}

float GarrDisableDpsAoeMultiplier::GetValue(Action* action)
{
    if (AI_VALUE2(Unit*, "find target", "garr"))
    {
        if (IsDpsBotWithAoeAction(bot, action))
            return 0.0f;
    }
    return 1.0f;
}

static bool IsAllowedGeddonMovementAction(Action* action)
{
    if (dynamic_cast<MovementAction*>(action) &&
                !dynamic_cast<McMoveFromGroupAction*>(action) &&
                !dynamic_cast<McMoveFromBaronGeddonAction*>(action))
        return false;

    if (dynamic_cast<CastReachTargetSpellAction*>(action))
        return false;

    return true;
}

float BaronGeddonAbilityMultiplier::GetValue(Action* action)
{
    if (Unit* boss = AI_VALUE2(Unit*, "find target", "baron geddon"))
    {
        if (boss->HasAura(SPELL_INFERNO))
        {
            if (!IsAllowedGeddonMovementAction(action))
                return 0.0f;
        }
    }

    // No check for Baron Geddon, because bots may have the bomb even after Geddon died.
    if (bot->HasAura(SPELL_LIVING_BOMB))
    {
        if (!IsAllowedGeddonMovementAction(action))
            return 0.0f;
    }

    return 1.0f;
}

static bool IsSingleLivingTankInGroup(Player* bot)
{
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* itr = group->GetFirstMember(); itr != nullptr; itr = itr->next())
        {
            Player* member = itr->GetSource();
            if (!member || !member->IsAlive() || member == bot)
                continue;
            if (PlayerbotAI::IsTank(member))
                return false;
        }
    }
    return true;
}

float GolemaggMultiplier::GetValue(Action* action)
{
    if (Unit* golemagg = AI_VALUE2(Unit*, "find target", "golemagg the incinerator"))
    {
        // Below 10% (soft enrage: Earthquake + converging Core Ragers) the
        // fight is a burn race, everyone dps, no splash management.
        bool burnPhase = golemagg->GetHealthPct() <= 10.0f;
        if (PlayerbotAI::IsTank(bot) && IsSingleLivingTankInGroup(bot))
        {
            // Only one tank => Pick up Golemagg and the two Core Ragers
            if (dynamic_cast<McGolemaggMainTankAttackGolemaggAction*>(action) ||
                dynamic_cast<McGolemaggAssistTankAttackCoreRagerAction*>(action))
                return 0.0f;
        }
        if (PlayerbotAI::IsAssistTank(bot))
        {
            // The first two assist tanks manage the Core Ragers. The remaining assist tanks attack the boss.
            if (dynamic_cast<TankAssistAction*>(action))
                return 0.0f;
        }
        if (IsDpsBotWithAoeAction(bot, action))
            return 0.0f;

        // Golemagg's Magma Splash stacks an uncapped 30s dot on anyone striking
        // him in melee. This blocks the default "melee when out of mana / in dead zone" fallback
        // that walks casters and hunters onto the boss.
        if (!burnPhase && PlayerbotAI::IsRanged(bot) && dynamic_cast<MeleeAction*>(action))
            return 0.0f;

        // Backed-off melee stay out until their whole Magma Splash stack expires (30s after the last application).
        Aura* splash = bot->GetAura(SPELL_MAGMA_SPLASH);
        bool backedOff = splash && splash->GetStackAmount() >= MAGMA_SPLASH_BACK_OFF_STACKS;
        bool engagesBoss = !dynamic_cast<McGolemaggBackOffAction*>(action) &&
                           (dynamic_cast<AttackAction*>(action) || dynamic_cast<MeleeAction*>(action) ||
                            dynamic_cast<CastReachTargetSpellAction*>(action));
        if (!burnPhase && !PlayerbotAI::IsTank(bot) && backedOff && engagesBoss)
            return 0.0f;
    }
    return 1.0f;
}

// Ragnaros' threat system prefers anyone in melee range, so this is the tank's swing to keep.
static bool TankHoldsRagnarosInMelee(Unit* boss)
{
    Unit* victim = boss->GetVictim();
    if (!victim)
        return false;

    Player* player = victim->ToPlayer();
    return player && PlayerbotAI::IsTank(player) && boss->IsWithinMeleeRange(player);
}

static bool IsMeleeDps(Player* player) { return PlayerbotAI::IsDps(player) && PlayerbotAI::IsMelee(player); }

static uint32 CountMeleeDpsOutOfRange(Player* bot, Unit* boss)
{
    uint32 count = 0;
    Group* group = bot->GetGroup();
    if (!group)
        return count;

    for (GroupReference* itr = group->GetFirstMember(); itr != nullptr; itr = itr->next())
    {
        Player* member = itr->GetSource();
        if (!member || member == bot || !member->IsAlive() || !member->IsInMap(bot))
            continue;
        if (IsMeleeDps(member) && !boss->IsWithinMeleeRange(member))
            ++count;
    }
    return count;
}

static bool IsSingleTargetTaunt(Action* action)
{
    return dynamic_cast<CastTauntAction*>(action) || dynamic_cast<CastGrowlAction*>(action) ||
           dynamic_cast<CastHandOfReckoningAction*>(action) || dynamic_cast<CastDarkCommandAction*>(action);
}

// A tank out of melee range keeps its taunt off Ragnaros while another tank holds him in melee.
bool RagnarosKnockbackMultiplier::HoldsTaunt(Unit* boss, Action* action)
{
    if (!IsSingleTargetTaunt(action) || AI_VALUE(Unit*, "current target") != boss)
        return false;

    Unit* victim = boss->GetVictim();
    Player* victimPlayer = victim ? victim->ToPlayer() : nullptr;
    return RagnarosTankTaunt::HoldTaunt(boss->IsWithinMeleeRange(bot),
                                        victimPlayer && victimPlayer != bot && PlayerbotAI::IsTank(victimPlayer),
                                        victim && boss->IsWithinMeleeRange(victim));
}

static bool IsEngageAction(Action* action)
{
    return dynamic_cast<AttackAction*>(action) || dynamic_cast<ReachMeleeAction*>(action) ||
           dynamic_cast<CastReachTargetSpellAction*>(action) || dynamic_cast<SetBehindTargetAction*>(action);
}

void RagnarosKnockbackMultiplier::TrackTankReturn(Unit* boss)
{
    // Logged once per return, and the group scan only runs then.
    if (!_tankReturn.Update(boss->IsWithinMeleeRange(bot)) || boss->GetVictim() != bot)
        return;

    LOG_INFO("playerbots", "[MC] ragnaros knockback: {} melee held until tank {} back in range",
             CountMeleeDpsOutOfRange(bot, boss), bot->GetName());
}

// Damage on Ragnaros: going in on him, or a spell aimed at the current target while that is him. Heals, buffs and
// anything on an add go on.
static bool IsDamageOnBoss(Action* action)
{
    if (IsEngageAction(action))
        return true;
    return dynamic_cast<CastSpellAction*>(action) && !dynamic_cast<CastHealingSpellAction*>(action) &&
           action->GetTargetName() == "current target";
}

bool RagnarosKnockbackMultiplier::HoldsEmergeDamage(Unit* boss, Action* action)
{
    if (!RagnarosEmergeHold::AppliesTo(PlayerbotAI::IsTank(bot), PlayerbotAI::IsHeal(bot)))
        return false;

    // Submerged: in combat and not attackable. Before the pull he is not in combat, and after a wipe or once he is
    // dead there is nothing to wait for.
    if (!boss || !boss->IsAlive() || !boss->IsInCombat())
    {
        _emerge.Reset();
        return false;
    }

    bool const submerged = boss->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE);
    if (!_emerge.Update(submerged, !submerged && TankHoldsRagnarosInMelee(boss), getMSTime()) ||
        !IsDamageOnBoss(action))
        return false;

    Unit* target = AI_VALUE(Unit*, "current target");
    return !target || target == boss;
}

float RagnarosKnockbackMultiplier::GetValue(Action* action)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "ragnaros");

    // He comes up with his threat list reset, so damage waits for a tank to build a lead.
    if (HoldsEmergeDamage(boss, action))
        return 0.0f;

    // While submerged Ragnaros cannot be attacked and the Sons of Flame are the fight. His threat list is reset on
    // emerge, so tracking starts over then.
    if (!boss || !boss->IsAlive() || boss->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE))
    {
        _hold.Update(false, 0);
        _tankReturn.Reset();
        return 1.0f;
    }

    if (PlayerbotAI::IsTank(bot))
    {
        TrackTankReturn(boss);
        return HoldsTaunt(boss, action) ? 0.0f : 1.0f;
    }

    bool const mustWait =
        RagnarosMeleeMustWait(IsMeleeDps(bot), boss->IsWithinMeleeRange(bot), TankHoldsRagnarosInMelee(boss));
    if (!_hold.Update(mustWait, getMSTime()) || !IsEngageAction(action))
        return 1.0f;

    // Only going back in on Ragnaros is held; adds stay fair game.
    Unit* target = AI_VALUE(Unit*, "current target");
    return (!target || target == boss) ? 0.0f : 1.0f;
}
