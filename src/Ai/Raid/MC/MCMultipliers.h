/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_MCMULTIPLIERS_H
#define PLAYERBOTS_MCMULTIPLIERS_H

#include "Multiplier.h"
#include "RagnarosEmerge.h"
#include "RagnarosKnockback.h"

class Unit;

// An assigned Magmadar Tremor shaman keeps its Tremor Totem: no other earth totem, Call of the Elements or Totemic
// Recall replaces it while Magmadar is near.
class MagmadarTremorTotemMultiplier : public Multiplier
{
public:
    MagmadarTremorTotemMultiplier(PlayerbotAI* botAI) : Multiplier(botAI, "magmadar tremor totem multiplier") {}
    float GetValue(Action* action) override;
};

class GarrDisableDpsAoeMultiplier : public Multiplier
{
public:
    GarrDisableDpsAoeMultiplier(PlayerbotAI* botAI) : Multiplier(botAI, "garr disable dps aoe multiplier") {}
    float GetValue(Action* action) override;
};

class BaronGeddonAbilityMultiplier : public Multiplier
{
public:
    BaronGeddonAbilityMultiplier(PlayerbotAI* botAI) : Multiplier(botAI, "baron geddon ability multiplier") {}
    float GetValue(Action* action) override;
};

class GolemaggMultiplier : public Multiplier
{
public:
    GolemaggMultiplier(PlayerbotAI* botAI) : Multiplier(botAI, "golemagg multiplier") {}
    float GetValue(Action* action) override;
};

// After Wrath or Hand of Ragnaros, melee damage dealers wait out of range until a tank is back on the boss. When he
// emerges with his threat list reset, damage dealers hold their damage until a tank has held him for a few seconds.
class RagnarosKnockbackMultiplier : public Multiplier
{
public:
    RagnarosKnockbackMultiplier(PlayerbotAI* botAI) : Multiplier(botAI, "ragnaros knockback multiplier") {}
    float GetValue(Action* action) override;

private:
    void TrackTankReturn(Unit* boss);
    bool HoldsTaunt(Unit* boss, Action* action);
    bool HoldsEmergeDamage(Unit* boss, Action* action);

    MoltenCoreHelpers::RagnarosMeleeHold _hold;
    MoltenCoreHelpers::RagnarosTankReturn _tankReturn;
    MoltenCoreHelpers::RagnarosEmergeHold _emerge;
};

#endif
