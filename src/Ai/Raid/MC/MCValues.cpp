/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "Group.h"
#include "MCHelpers.h"
#include "MCValueContext.h"
#include "MagmadarTremor.h"
#include "Playerbots.h"

using namespace MoltenCoreHelpers;

bool McMagmadarTremorShamanValue::Calculate()
{
    if (bot->getClass() != CLASS_SHAMAN || !bot->IsAlive() || !bot->HasSpell(SPELL_TREMOR_TOTEM))
        return false;

    Group* group = bot->GetGroup();
    if (!group || !group->isRaidGroup())
        return false;

    Creature* magmadar = bot->FindNearestCreature(NPC_MAGMADAR, MAGMADAR_TREMOR_PREP_RANGE);
    if (!magmadar || magmadar->IsFriendlyTo(bot))
        return false;

    // A totem only reaches its own party, so only this bot's party decides whether it holds the totem.
    uint8 const subgroup = bot->GetSubGroup();
    std::vector<MagmadarTremorRaider> party;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!member || ref->getSubGroup() != subgroup || !member->IsInWorld() || member->GetMap() != bot->GetMap())
            continue;

        bool const canSetTremor =
            member->getClass() == CLASS_SHAMAN && GET_PLAYERBOT_AI(member) && member->HasSpell(SPELL_TREMOR_TOTEM);
        party.push_back({member->GetGUID().GetRawValue(), subgroup, member->IsAlive(),
                         PlayerbotAI::IsMelee(member) || PlayerbotAI::IsTank(member), canSetTremor});
    }

    return MagmadarTremorPlan::IsAssigned(party, bot->GetGUID().GetRawValue());
}
