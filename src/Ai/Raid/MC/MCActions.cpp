/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "MCActions.h"
#include "Creature.h"
#include "GarrFiresworn.h"
#include "InstanceScript.h"
#include "Log.h"
#include "MCHelpers.h"
#include "ObjectAccessor.h"
#include "Playerbots.h"
#include "RtiTargetValue.h"
#include "TravelMgr.h"
#include <algorithm>
#include <utility>

static constexpr float LIVING_BOMB_DISTANCE = 20.0f;
static constexpr float INFERNO_DISTANCE = 20.0f;
static constexpr uint32 MOLTEN_CORE_MAP = 409;
// DATA_GARR in AzerothCore's Molten Core instance script.
static constexpr uint32 GARR_ENCOUNTER = 3;

// dedicated tank positions; prevents assist tanks from positioning Core Ragers on steep walls on pull
static const Position GOLEMAGG_TANK_POSITION{795.7308, -994.8848, -207.18661};
static const Position CORE_RAGER_TANK_POSITION{846.6453, -1019.0639, -198.9819};

// Midpoint of the two tank camps (56y apart): healers standing here reach both
static const Position GOLEMAGG_HEALER_POSITION{821.2f, -1007.0f, -203.0f};
static constexpr float HEALER_POSITION_TOLERANCE = 8.0f;

static constexpr float GOLEMAGGS_TRUST_DISTANCE = 30.0f;
static constexpr float CORE_RAGER_STEP_DISTANCE = 5.0f;

using namespace MoltenCoreHelpers;

static bool IsMagmaAt(Player* bot, float x, float y, float z)
{
    LiquidData const liquid = bot->GetMap()->GetLiquidData(bot->GetPhaseMask(), x, y, z, bot->GetCollisionHeight(), {});
    return (liquid.Flags & MAP_LIQUID_TYPE_MAGMA) &&
           (liquid.Status & (LIQUID_MAP_WATER_WALK | LIQUID_MAP_IN_WATER | LIQUID_MAP_UNDER_WATER));
}

bool McMoveFromGroupAction::Execute(Event /*event*/)
{
    return MoveFromGroup(LIVING_BOMB_DISTANCE);
}

bool McMoveFromBaronGeddonAction::Execute(Event /*event*/)
{
    if (Unit* boss = AI_VALUE2(Unit*, "find target", "baron geddon"))
    {
        float distToTravel = INFERNO_DISTANCE - bot->GetDistance2d(boss);
        if (distToTravel > 0)
        {
            // Stop channeling spell first
            bot->AttackStop();
            bot->CastStop();

            return MoveAway(boss, distToTravel);
        }
    }
    return false;
}

bool McShazzrahMoveAwayAction::Execute(Event /*event*/)
{
    if (Unit* boss = AI_VALUE2(Unit*, "find target", "shazzrah"))
    {
        float distToTravel = ARCANE_EXPLOSION_DISTANCE - bot->GetDistance2d(boss);
        if (distToTravel > 0)
            return MoveAway(boss, distToTravel);
    }
    return false;
}

bool McMoveFromLavaAction::Execute(Event /*event*/)
{
    // Escape to the nearest raid member on dry ground: raids fight on the
    // rock shelves, so a dry teammate marks the closest safe floor.
    Unit* dryTarget = nullptr;
    float bestDist = 100.0f;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->GetSource();
            if (!member || member == bot || !member->IsAlive() || member->GetMapId() != bot->GetMapId())
                continue;

            if (member->GetLiquidData().Flags & MAP_LIQUID_TYPE_MAGMA)
                continue;

            float dist = bot->GetDistance(member);
            if (dist < bestDist)
            {
                bestDist = dist;
                dryTarget = member;
            }
        }
    }

    // No dry raid member in range: stay put and let the in-lava trigger fire
    // again — any other destination (the current target included) can path
    // straight back into the pool.
    if (!dryTarget)
        return false;

    bot->CastStop();

    if (!MoveTo(dryTarget->GetMapId(), dryTarget->GetPositionX(), dryTarget->GetPositionY(),
                dryTarget->GetPositionZ(), false, false, false, true, MovementPriority::MOVEMENT_FORCED))
        return false;

    // Hold the AI so rotation/facing actions can't cancel the escape spline
    // mid-lava. Capped at 2s on purpose: the in-lava trigger refires and
    // re-issues the escape while the bot is still swimming.
    constexpr uint32 MAX_ESCAPE_HOLD_MS = 2000;
    constexpr float MIN_ESCAPE_SPEED = 0.1f;

    float const speed = bot->GetSpeed(MOVE_RUN);
    if (speed > MIN_ESCAPE_SPEED)
        botAI->SetNextCheckDelay(
            std::min(MAX_ESCAPE_HOLD_MS, uint32(IN_MILLISECONDS * bot->GetDistance(dryTarget) / speed)));

    return true;
}

static Player* GarrVictim(Creature* garr)
{
    Unit* victim = garr->GetVictim();
    return victim ? victim->GetCharmerOrOwnerPlayerOrPlayerItself() : nullptr;
}

namespace MoltenCoreHelpers
{
Creature* FindGarrForAssistTank(Player* bot)
{
    if (bot->GetMapId() != MOLTEN_CORE_MAP || !bot->IsAlive() || !bot->IsInCombat() ||
        !PlayerbotAI::IsAssistTank(bot))
        return nullptr;

    InstanceScript* instance = bot->GetInstanceScript();
    if (!instance || instance->GetBossState(GARR_ENCOUNTER) != IN_PROGRESS)
        return nullptr;

    Creature* garr = ObjectAccessor::GetCreature(*bot, instance->GetGuidData(GARR_ENCOUNTER));
    if (!garr || !garr->IsAlive() || !bot->IsValidAttackTarget(garr))
        return nullptr;

    // AI-REVIEW 2026-11-27 [Codex GPT-6/spec]: Garr engages nearby players across the zone.
    // Tie this action to the raid actually tanking him.
    Player* raider = GarrVictim(garr);
    return raider && raider != bot && bot->IsInSameRaidWith(raider) ? garr : nullptr;
}
}

bool McGarrAssistTankAction::Execute(Event event)
{
    Creature* garr = FindGarrForAssistTank(bot);
    if (!garr)
        return false;

    Group* group = bot->GetGroup();
    if (!group)
        return false;
    ObjectGuid const mainTank = PlayerbotAI::GetMainTankGuid(group);
    std::vector<Player*> tanks;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (member && member->GetGUID() != mainTank && member->IsAlive() && member->IsInMap(garr) &&
            member->InSamePhase(garr) && PlayerbotAI::IsTank(member))
            tanks.push_back(member);
    }
    // Keep the group order used by assist tank indices, with raid assistants first.
    std::stable_partition(tanks.begin(), tanks.end(), [group](Player const* member)
                          { return group->IsAssistant(member->GetGUID()); });

    // Every tank uses the same set of adds registered for this encounter.
    std::list<Creature*> adds;
    for (Creature* add : garr->GetInstanceScript()->GetBossInfo(GARR_ENCOUNTER)->minion)
    {
        if (add->GetEntry() == NPC_FIRESWORN && garr->IsInMap(add) && garr->InSamePhase(add))
            adds.push_back(add);
    }
    Creature* add = SelectGarrFiresworn(adds, std::move(tanks), bot, GarrVictim(garr));
    if (add && !bot->IsValidAttackTarget(add))
        add = nullptr;
    if (!add || add->GetVictim() != bot)
        heldFiresworn = ObjectGuid::Empty;
    if (!add)
        return false;

    if (add->GetVictim() == bot && heldFiresworn != add->GetGUID())
    {
        heldFiresworn = add->GetGUID();
        LOG_INFO("playerbots", "[MC] garr: tank {} holds firesworn {}", bot->GetName(), heldFiresworn.GetCounter());
    }

    if (bot->GetVictim() != add || AI_VALUE(Unit*, "current target") != add)
        return Attack(add);
    return add->GetVictim() != bot && botAI->DoSpecificAction("taunt spell", event, true);
}

bool McGolemaggBackOffAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "golemagg the incinerator");
    if (!boss)
        return false;

    // Out of swing range the stack stops growing and expires 30s after
    // the last application; the multiplier blocks re-engaging until then.
    bot->CastStop();

    float distToTravel = MAGMA_SPLASH_BACK_OFF_DISTANCE - bot->GetDistance2d(boss);
    if (distToTravel <= 0.0f)
        return true;

    return MoveAway(boss, distToTravel);
}

bool McGolemaggMarkBossAction::Execute(Event /*event*/)
{
    if (Unit* boss = AI_VALUE2(Unit*, "find target", "golemagg the incinerator"))
    {
        if (Group* group = bot->GetGroup())
        {
            ObjectGuid currentSkullGuid = group->GetTargetIcon(RtiTargetValue::skullIndex);
            if (currentSkullGuid.IsEmpty() || currentSkullGuid != boss->GetGUID())
            {
                group->SetTargetIcon(RtiTargetValue::skullIndex, bot->GetGUID(), boss->GetGUID());
                return true;
            }
        }
    }
    return false;
}

bool McGolemaggTankAction::MoveUnitToPosition(Unit* target, Position const& tankPosition, float maxDistance,
                                              float stepDistance)
{
    if (bot->GetVictim() != target)
        return Attack(target);
    if (target->GetVictim() == bot)
    {
        float distanceToTankPosition = bot->GetExactDist2d(tankPosition.GetPositionX(), tankPosition.GetPositionY());
        if (distanceToTankPosition > maxDistance)
        {
            float dX = tankPosition.GetPositionX() - bot->GetPositionX();
            float dY = tankPosition.GetPositionY() - bot->GetPositionY();
            float dist = sqrt(dX * dX + dY * dY);
            float moveX = bot->GetPositionX() + (dX / dist) * stepDistance;
            float moveY = bot->GetPositionY() + (dY / dist) * stepDistance;
            return MoveTo(bot->GetMapId(), moveX, moveY, bot->GetPositionZ(), false, false,
                          false, false, MovementPriority::MOVEMENT_COMBAT, true,
                          true);
        }
    }
    else if (botAI->DoSpecificAction("taunt spell", Event(), true))
        return true;
    return false;
}

bool McGolemaggTankAction::FindCoreRagers(Unit*& coreRager1, Unit*& coreRager2) const
{
    coreRager1 = coreRager2 = nullptr;
    for (auto const& target : AI_VALUE(GuidVector, "possible targets no los"))
    {
        Unit* unit = botAI->GetUnit(target);
        if (unit && unit->IsAlive() && unit->GetEntry() == NPC_CORE_RAGER)
        {
            if (coreRager1 == nullptr)
                coreRager1 = unit;
            else if (coreRager2 == nullptr)
            {
                coreRager2 = unit;
                break; // There should be no third Core Rager.
            }
        }
    }
    return coreRager1 != nullptr && coreRager2 != nullptr;
}

bool McGolemaggMainTankAttackGolemaggAction::Execute(Event /*event*/)
{
    // At this point, we know we are not the last living tank in the group.
    if (Unit* boss = AI_VALUE2(Unit*, "find target", "golemagg the incinerator"))
    {
        Unit* coreRager1;
        Unit* coreRager2;
        if (!FindCoreRagers(coreRager1, coreRager2))
            return false; // safety check

        // We only need to move if the Core Ragers still have Golemagg's Trust
        if (coreRager1->HasAura(SPELL_GOLEMAGGS_TRUST) || coreRager2->HasAura(SPELL_GOLEMAGGS_TRUST))
            return MoveUnitToPosition(boss, GOLEMAGG_TANK_POSITION, boss->GetCombatReach());
    }
    return false;
}

bool McGolemaggHealerPositionAction::Execute(Event /*event*/)
{
    if (bot->GetExactDist2d(GOLEMAGG_HEALER_POSITION) <= HEALER_POSITION_TOLERANCE)
        return false;

    return MoveTo(bot->GetMapId(), GOLEMAGG_HEALER_POSITION.GetPositionX(), GOLEMAGG_HEALER_POSITION.GetPositionY(),
                  GOLEMAGG_HEALER_POSITION.GetPositionZ(), false, false, false, false,
                  MovementPriority::MOVEMENT_COMBAT, true, false);
}

bool McGolemaggAssistTankAttackCoreRagerAction::Execute(Event event)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "golemagg the incinerator");
    if (!boss)
        return false;

    // Step 0: Filter additional assist tanks. We only need 2.
    bool isFirstAssistTank = PlayerbotAI::IsAssistTankOfIndex(bot, 0, true);
    bool isSecondAssistTank = PlayerbotAI::IsAssistTankOfIndex(bot, 1, true);
    if (!isFirstAssistTank && !isSecondAssistTank)
        return Attack(boss);

    // Step 1: Find both Core Ragers
    Unit* coreRager1;
    Unit* coreRager2;
    if (!FindCoreRagers(coreRager1, coreRager2))
        return false; // safety check

    // Step 2: Assign Core Rager to bot
    Unit* myCoreRager = nullptr;
    Unit* otherCoreRager = nullptr;
    if (isFirstAssistTank)
    {
        myCoreRager = coreRager1;
        otherCoreRager = coreRager2;
    }
    else // isSecondAssistTank is always true here
    {
        myCoreRager = coreRager2;
        otherCoreRager = coreRager1;
    }

    // Step 3: Select the right target
    if (myCoreRager->GetVictim() != bot)
    {
        // Step 3.1: My Core Rager isn't attacking me. Attack until it does.
        if (bot->GetVictim() != myCoreRager)
            return Attack(myCoreRager);
        return botAI->DoSpecificAction("taunt spell", event, true);
    }

    Unit* otherCoreRagerVictim = otherCoreRager->GetVictim();
    if (otherCoreRagerVictim) // Core Rager victim can be NULL
    {
        // Step 3.2: Check if the other Core Rager isn't attacking its assist tank.
        Player* otherCoreRagerPlayerVictim = otherCoreRagerVictim->ToPlayer();
        if (otherCoreRagerPlayerVictim &&
            !PlayerbotAI::IsAssistTankOfIndex(otherCoreRagerPlayerVictim, 0, true) &&
            !PlayerbotAI::IsAssistTankOfIndex(otherCoreRagerPlayerVictim, 1, true))
        {
            // Assume we are the only assist tank or the other assist tank is dead => pick up other Core Rager!
            if (bot->GetVictim() != otherCoreRager)
                return Attack(otherCoreRager);
            return botAI->DoSpecificAction("taunt spell", event, true);
        }
    }

    if (bot->GetVictim() != myCoreRager)
        return Attack(myCoreRager); // Step 3.3: Attack our Core Rager in case we previously switched in 3.2.

    // Step 4: Prevent Golemagg's Trust on Core Ragers
    if (myCoreRager->HasAura(SPELL_GOLEMAGGS_TRUST) ||
        (otherCoreRagerVictim == bot && otherCoreRager->HasAura(SPELL_GOLEMAGGS_TRUST)))
    {
        // Step 4.1: Move Core Ragers to dedicated tank position (only if Golemagg is far enough away from said position)
        float bossDistanceToCoreRagerTankPosition = boss->GetExactDist2d(
            CORE_RAGER_TANK_POSITION.GetPositionX(), CORE_RAGER_TANK_POSITION.GetPositionY());
        if (bossDistanceToCoreRagerTankPosition > GOLEMAGGS_TRUST_DISTANCE)
        {
            float distanceToTankPosition = bot->GetExactDist2d(CORE_RAGER_TANK_POSITION.GetPositionX(),
                                                               CORE_RAGER_TANK_POSITION.GetPositionY());
            if (distanceToTankPosition > CORE_RAGER_STEP_DISTANCE)
                return MoveUnitToPosition(myCoreRager, CORE_RAGER_TANK_POSITION, CORE_RAGER_STEP_DISTANCE);
        }

        // Step 4.2: if boss is too close to tank position, or we are already there, move away from Golemagg to try to out-range Golemagg's Trust
        return MoveAway(boss, CORE_RAGER_STEP_DISTANCE, true);
    }

    return false;
}

Unit* McCoreHoundMarkAction::GetTarget()
{
    Unit* highestHealthHound = nullptr;
    for (auto const& [guid, ref] : bot->GetThreatMgr().GetThreatenedByMeList())
    {
        Unit* unit = ref->GetOwner();
        if (unit && unit->IsAlive() && unit->GetEntry() == NPC_CORE_HOUND)
        {
            if (!highestHealthHound || unit->GetHealth() > highestHealthHound->GetHealth())
                highestHealthHound = unit;
        }
    }

    if (!highestHealthHound)
        return nullptr;

    Group* group = bot->GetGroup();
    ObjectGuid currentSkullGuid = group ? group->GetTargetIcon(RtiTargetValue::skullIndex) : ObjectGuid::Empty;
    if (!currentSkullGuid.IsEmpty() && currentSkullGuid != highestHealthHound->GetGUID())
    {
        // Only switch skull if the new target has meaningfully more health (10% buffer) to prevent rapid re-marking
        if (Unit* currentSkullUnit = botAI->GetUnit(currentSkullGuid))
            if (currentSkullUnit->IsAlive() && highestHealthHound->GetHealth() <= currentSkullUnit->GetHealth() * 1.10f)
                return nullptr;
    }

    if (currentSkullGuid.IsEmpty() || currentSkullGuid != highestHealthHound->GetGUID())
        return highestHealthHound;

    return nullptr;
}

bool McCoreHoundMarkAction::Execute(Event /*event*/)
{
    Unit* target = GetTarget();
    if (!target)
        return false;

    bot->GetGroup()->SetTargetIcon(RtiTargetValue::skullIndex, bot->GetGUID(), target->GetGUID());
    return true;
}

RagnarosCloser McRagnarosTankReturnAction::PickCloser(Unit* boss)
{
    ShapeshiftForm const form = bot->GetShapeshiftForm();
    switch (bot->getClass())
    {
        case CLASS_WARRIOR:
        {
            bool const hasWarbringer = bot->HasSpell(SPELL_WARBRINGER);
            bool const charge = RagnarosTankCloser::WarriorCloserUsable(botAI->CanCastSpell("charge", boss),
                                                                        hasWarbringer, form == FORM_BATTLESTANCE);
            bool const intercept = RagnarosTankCloser::WarriorCloserUsable(botAI->CanCastSpell("intercept", boss),
                                                                           hasWarbringer, form == FORM_BERSERKERSTANCE);
            return RagnarosTankCloser::Pick(charge, false, intercept);
        }
        case CLASS_DRUID:
        {
            bool const bear = form == FORM_BEAR || form == FORM_DIREBEAR;
            return RagnarosTankCloser::Pick(false, bear && botAI->CanCastSpell("feral charge - bear", boss), false);
        }
        default:
            // A paladin or death knight tank has no closer here and runs back.
            return RagnarosCloser::None;
    }
}

bool McRagnarosTankReturnAction::isUseful()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "ragnaros");
    return boss && PickCloser(boss) != RagnarosCloser::None;
}

bool McRagnarosTankReturnAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "ragnaros");
    if (!boss)
        return false;

    char const* spell = RagnarosTankCloser::SpellName(PickCloser(boss));
    float const distance = bot->GetDistance(boss);
    if (!spell || !botAI->CastSpell(spell, boss))
        return false;

    LOG_INFO("playerbots", "[MC] ragnaros knockback: tank {} returns by {} from {:.1f} yd", bot->GetName(), spell,
             distance);
    return true;
}

char const* McRagnarosTankTakeOverAction::TauntSpell(Unit* boss)
{
    // Single target taunts only. Each has its own form or stance, which the cast check alone lets through.
    ShapeshiftForm const form = bot->GetShapeshiftForm();
    char const* spell = nullptr;
    switch (bot->getClass())
    {
        case CLASS_WARRIOR:
            spell = form == FORM_DEFENSIVESTANCE ? "taunt" : nullptr;
            break;
        case CLASS_DRUID:
            spell = (form == FORM_BEAR || form == FORM_DIREBEAR) ? "growl" : nullptr;
            break;
        case CLASS_PALADIN:
            spell = "hand of reckoning";
            break;
        case CLASS_DEATH_KNIGHT:
            spell = "dark command";
            break;
        default:
            break;
    }
    return (spell && botAI->CanCastSpell(spell, boss)) ? spell : nullptr;
}

bool McRagnarosTankTakeOverAction::isUseful()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "ragnaros");
    return boss && TauntSpell(boss);
}

bool McRagnarosTankTakeOverAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "ragnaros");
    if (!boss)
        return false;

    Unit* victim = boss->GetVictim();
    char const* spell = TauntSpell(boss);
    if (!victim || !spell || !botAI->CastSpell(spell, boss))
        return false;

    LOG_INFO("playerbots", "[MC] ragnaros knockback: tank {} takes over with {} while {} is out of melee range",
             bot->GetName(), spell, victim->GetName());
    return true;
}

bool McRagnarosRangedSpacingAction::ReadSpacing(Player* bot, Unit* boss, RagnarosRangedSpacing::Limits& limits,
                                                std::vector<RagnarosPoint>& others)
{
    // Tanks and melee stay on the boss: Magma Blast only fires while nobody is in his melee range.
    if (!PlayerbotAI::IsRanged(bot) || PlayerbotAI::IsTank(bot))
        return false;

    // Submerged, Ragnaros cannot be attacked and the Sons of Flame are the fight.
    if (!boss || !boss->IsAlive() || boss->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE))
        return false;

    // A healer keeps the tank in heal reach. The victim is whoever Ragnaros is hitting.
    Unit* victim = PlayerbotAI::IsHeal(bot) ? boss->GetVictim() : nullptr;
    bool const hasAnchor = victim && victim != bot && victim->IsPlayer();
    RagnarosPoint const anchor =
        hasAnchor ? RagnarosPoint{victim->GetPositionX(), victim->GetPositionY()} : RagnarosPoint{0.0f, 0.0f};
    limits = RagnarosRangedSpacing::MakeLimits({boss->GetPositionX(), boss->GetPositionY()}, boss->GetCombatReach(),
                                               hasAnchor, anchor);

    others.clear();
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->GetSource();
            if (!member || member == bot || !member->IsAlive() || !member->IsInMap(bot))
                continue;
            others.push_back({member->GetPositionX(), member->GetPositionY()});
        }
    }
    return true;
}

bool McRagnarosRangedSpacingAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "ragnaros");
    RagnarosRangedSpacing::Limits limits{};
    std::vector<RagnarosPoint> others;
    if (!ReadSpacing(bot, boss, limits, others))
        return false;

    RagnarosPoint const current{bot->GetPositionX(), bot->GetPositionY()};
    std::vector<RagnarosPoint> const candidates = RagnarosRangedSpacing::Candidates(current, limits);
    std::vector<std::size_t> const order = RagnarosRangedSpacing::Rank(current, candidates, limits, others);

    // A path search per spot is the costly part, so only the best few are tried.
    constexpr std::size_t MAX_SPOTS_TRIED = 6;
    WorldPosition botPosition(bot);
    std::size_t tried = 0;
    for (std::size_t index : order)
    {
        if (tried++ >= MAX_SPOTS_TRIED)
            break;

        RagnarosPoint const spot = candidates[index];
        float const z = bot->GetMapHeight(spot.x, spot.y, bot->GetPositionZ());
        if (z == INVALID_HEIGHT || z == VMAP_INVALID_HEIGHT_VALUE)
            continue;

        // The platform is ringed by lava; a spot in it is never a place to stand.
        if (IsMagmaAt(bot, spot.x, spot.y, z))
            continue;

        if (!boss->IsWithinLOS(spot.x, spot.y, z + bot->GetCollisionHeight()))
            continue;

        WorldPosition const point(bot->GetMapId(), spot.x, spot.y, z);
        if (!botPosition.canPathTo(point, bot))
            continue;

        LOG_DEBUG("playerbots", "[MC] ragnaros spacing: {} moves {:.1f} yd, nearest vent {:.1f} yd", bot->GetName(),
                  RagnarosDistance(current, spot), RagnarosRangedSpacing::NearestVent(spot));
        return MoveTo(bot->GetMapId(), spot.x, spot.y, z, false, false, false, false, MovementPriority::MOVEMENT_COMBAT,
                      true, false);
    }
    return false;
}

bool McRagnarosSubmergeSpacingAction::ReadSubmerge(PlayerbotAI* botAI, Player* bot, Unit* boss, bool& toRamp,
                                                   std::vector<RagnarosPoint>& sons, std::vector<RagnarosPoint>& others)
{
    bool const isTank = PlayerbotAI::IsTank(bot);
    bool const isHealer = PlayerbotAI::IsHeal(bot);
    if (!RagnarosSubmergeSpacing::KeepsOffSons(isTank, isHealer, PlayerbotAI::IsRanged(bot),
                                               bot->getPowerType() == POWER_MANA))
        return false;

    // Submerged: alive, in combat and not attackable. Before the pull he is not in combat, and once he is up the vent
    // spacing places the ranged.
    if (!boss || !boss->IsAlive() || !boss->IsInCombat() || !boss->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE))
        return false;

    toRamp = RagnarosSubmergeSpacing::FallsBackToRamp(isTank, isHealer);

    sons.clear();
    for (ObjectGuid const guid : botAI->GetAiObjectContext()->GetValue<GuidVector>("possible targets no los")->Get())
    {
        Unit* unit = botAI->GetUnit(guid);
        if (unit && unit->IsAlive() && unit->GetEntry() == NPC_SON_OF_FLAME)
            sons.push_back({unit->GetPositionX(), unit->GetPositionY()});
    }

    others.clear();
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->GetSource();
            if (!member || member == bot || !member->IsAlive() || !member->IsInMap(bot))
                continue;
            others.push_back({member->GetPositionX(), member->GetPositionY()});
        }
    }
    return true;
}

bool McRagnarosSubmergeSpacingAction::Execute(Event /*event*/)
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "ragnaros");
    bool toRamp = false;
    std::vector<RagnarosPoint> sons;
    std::vector<RagnarosPoint> others;
    if (!ReadSubmerge(botAI, bot, boss, toRamp, sons, others))
        return false;

    RagnarosPoint const current{bot->GetPositionX(), bot->GetPositionY()};
    std::vector<RagnarosPoint> const candidates = RagnarosSubmergeSpacing::Candidates(current, toRamp);
    std::vector<std::size_t> const order = RagnarosSubmergeSpacing::Rank(current, candidates, toRamp, sons, others);

    // A path search per spot is the costly part, so only the best few are tried.
    constexpr std::size_t MAX_SPOTS_TRIED = 6;
    WorldPosition botPosition(bot);
    std::size_t tried = 0;
    for (std::size_t index : order)
    {
        if (tried++ >= MAX_SPOTS_TRIED)
            break;

        RagnarosPoint const spot = candidates[index];
        float const z = bot->GetMapHeight(spot.x, spot.y, bot->GetPositionZ());
        if (z == INVALID_HEIGHT || z == VMAP_INVALID_HEIGHT_VALUE)
            continue;

        if (IsMagmaAt(bot, spot.x, spot.y, z))
            continue;

        WorldPosition const point(bot->GetMapId(), spot.x, spot.y, z);
        if (!botPosition.canPathTo(point, bot))
            continue;

        LOG_DEBUG("playerbots",
                  "[MC] ragnaros submerge: {} moves {:.1f} yd, {:.1f} yd from the ramp, nearest Son {:.1f} yd",
                  bot->GetName(), RagnarosDistance(current, spot), RagnarosDistance(spot, RAGNAROS_RAMP),
                  RagnarosSubmergeSpacing::NearestSon(spot, sons));
        return MoveTo(bot->GetMapId(), spot.x, spot.y, z, false, false, false, false, MovementPriority::MOVEMENT_COMBAT,
                      true, false);
    }
    return false;
}

// The bot's place among the living tanks, the main tank first and then the others in group order, so every tank
// deals the Sons out the same way.
static bool LivingTankOrder(Player* bot, std::size_t& index, std::size_t& count, bool& mainTankAlive)
{
    Group* group = bot->GetGroup();
    if (!group || !bot->IsAlive() || !PlayerbotAI::IsTank(bot))
        return false;

    ObjectGuid const mainTankGuid = PlayerbotAI::GetMainTankGuid(group);
    count = 0;
    mainTankAlive = false;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!member || !member->IsAlive() || !PlayerbotAI::IsTank(member))
            continue;
        ++count;
        mainTankAlive = mainTankAlive || member->GetGUID() == mainTankGuid;
    }

    if (mainTankAlive && bot->GetGUID() == mainTankGuid)
    {
        index = 0;
        return true;
    }

    index = mainTankAlive ? 1 : 0;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!member || !member->IsAlive() || !PlayerbotAI::IsTank(member) || member->GetGUID() == mainTankGuid)
            continue;
        if (member == bot)
            return true;
        ++index;
    }
    return false;
}

Unit* McRagnarosSonsPickupAction::PickSon()
{
    std::size_t tankIndex = 0;
    std::size_t tankCount = 0;
    bool mainTankAlive = false;
    if (!LivingTankOrder(bot, tankIndex, tankCount, mainTankAlive))
        return nullptr;

    // Sons can outlive the submerge. Once Ragnaros is back up, the main tank stays on him and the other tanks deal
    // the Sons out among themselves.
    Unit* boss = AI_VALUE2(Unit*, "find target", "ragnaros");
    if (mainTankAlive && boss && boss->IsAlive() && !boss->HasUnitFlag(UNIT_FLAG_NON_ATTACKABLE))
    {
        if (tankIndex == 0)
            return nullptr;
        --tankIndex;
        --tankCount;
    }

    std::vector<RagnarosSon> sons;
    std::vector<Unit*> units;
    for (ObjectGuid const guid : AI_VALUE(GuidVector, "possible targets no los"))
    {
        Unit* unit = botAI->GetUnit(guid);
        if (!unit || !unit->IsAlive() || unit->GetEntry() != NPC_SON_OF_FLAME)
            continue;

        Unit* victim = unit->GetVictim();
        Player* victimPlayer = victim ? victim->ToPlayer() : nullptr;
        sons.push_back({guid.GetCounter(), victimPlayer && PlayerbotAI::IsTank(victimPlayer), victim == bot,
                        bot->GetDistance(unit)});
        units.push_back(unit);
    }

    int const pick = RagnarosSonsPickup::Pick(sons, tankIndex, tankCount);
    return pick == RagnarosSonsPickup::NONE ? nullptr : units[pick];
}

bool McRagnarosSonsPickupAction::isUseful() { return PickSon() != nullptr; }

bool McRagnarosSonsPickupAction::Execute(Event event)
{
    Unit* son = PickSon();
    if (!son)
        return false;

    if (bot->GetVictim() != son)
    {
        Unit* victim = son->GetVictim();
        LOG_INFO("playerbots", "[MC] ragnaros sons: tank {} picks up a Son of Flame from {}", bot->GetName(),
                 victim ? victim->GetName() : "nobody");
        return Attack(son);
    }

    // Already on it: a taunt takes it off whoever it is hitting.
    return botAI->DoSpecificAction("taunt spell", event, true);
}

bool McRagnarosWallSpotAction::FindSpot(Unit* boss)
{
    if (_bossGuid == boss->GetGUID())
        return _found;

    _bossGuid = boss->GetGUID();
    _found = false;

    // Each probe runs the same collision check the server runs on a knockback: from the spot, straight away from
    // Ragnaros, stopping at the first thing in the way.
    RagnarosPoint const bossPoint{boss->GetPositionX(), boss->GetPositionY()};
    std::vector<RagnarosWallProbe> probes;
    std::vector<float> heights;
    for (std::size_t i = 0; i < RAGNAROS_WALL_ANGLES; ++i)
    {
        RagnarosPoint const spot = RagnarosWallSpot::SpotAt(bossPoint, boss->GetCombatReach(), i);
        RagnarosWallProbe probe{spot, spot, false};
        float const z = bot->GetMapHeight(spot.x, spot.y, boss->GetPositionZ());
        if (z != INVALID_HEIGHT && z != VMAP_INVALID_HEIGHT_VALUE && !IsMagmaAt(bot, spot.x, spot.y, z))
        {
            RagnarosPoint const end = RagnarosWallSpot::ProbeEnd(bossPoint, spot);
            float landingX = end.x;
            float landingY = end.y;
            float landingZ = z;
            if (bot->GetMap()->CheckCollisionAndGetValidCoords(bot, spot.x, spot.y, z, landingX, landingY, landingZ,
                                                               false) &&
                !IsMagmaAt(bot, landingX, landingY, landingZ))
            {
                probe.landing = {landingX, landingY};
                probe.usable = true;
            }
        }
        probes.push_back(probe);
        heights.push_back(z);
    }

    // A path search per spot is the costly part, so only the best few are tried.
    constexpr std::size_t MAX_SPOTS_TRIED = 4;
    float const meleeRange = boss->GetMeleeRange(bot);
    RagnarosPoint const tank{bot->GetPositionX(), bot->GetPositionY()};
    WorldPosition botPosition(bot);
    for (std::size_t tried = 0; tried < MAX_SPOTS_TRIED; ++tried)
    {
        int const pick = RagnarosWallSpot::Pick(probes, bossPoint, meleeRange, tank);
        if (pick == RagnarosWallSpot::NONE)
            break;

        RagnarosWallProbe& probe = probes[pick];
        if (!botPosition.canPathTo(WorldPosition(bot->GetMapId(), probe.spot.x, probe.spot.y, heights[pick]), bot))
        {
            probe.usable = false;
            continue;
        }

        _found = true;
        _spotX = probe.spot.x;
        _spotY = probe.spot.y;
        _spotZ = heights[pick];
        LOG_INFO("playerbots", "[MC] ragnaros wall spot: tank {} takes the wall, a knockback lands {:.1f} yd from him",
                 bot->GetName(), RagnarosDistance(probe.landing, bossPoint));
        return true;
    }

    LOG_INFO("playerbots", "[MC] ragnaros wall spot: no wall spot around him, tank {} holds where it stands",
             bot->GetName());
    return false;
}

bool McRagnarosWallSpotAction::isUseful()
{
    Unit* boss = AI_VALUE2(Unit*, "find target", "ragnaros");
    return boss && FindSpot(boss) &&
           RagnarosWallSpot::NeedsMove({bot->GetPositionX(), bot->GetPositionY()}, {_spotX, _spotY});
}

bool McRagnarosWallSpotAction::Execute(Event /*event*/)
{
    return MoveTo(bot->GetMapId(), _spotX, _spotY, _spotZ, false, false, false, false,
                  MovementPriority::MOVEMENT_COMBAT, true, false);
}
