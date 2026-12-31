/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_MCVALUECONTEXT_H
#define PLAYERBOTS_MCVALUECONTEXT_H

#include "NamedObjectContext.h"
#include "Value.h"

// True while Magmadar is near and this bot is the shaman that keeps its party's Tremor Totem down. It walks the bot's
// party once a second, so the trigger and the multiplier that read it stay O(1).
class McMagmadarTremorShamanValue : public BoolCalculatedValue
{
public:
    McMagmadarTremorShamanValue(PlayerbotAI* botAI) : BoolCalculatedValue(botAI, "mc magmadar tremor shaman", 1000) {}

protected:
    bool Calculate() override;
};

class RaidMcValueContext : public NamedObjectContext<UntypedValue>
{
public:
    RaidMcValueContext() { creators["mc magmadar tremor shaman"] = &RaidMcValueContext::magmadar_tremor_shaman; }

private:
    static UntypedValue* magmadar_tremor_shaman(PlayerbotAI* botAI) { return new McMagmadarTremorShamanValue(botAI); }
};

#endif
