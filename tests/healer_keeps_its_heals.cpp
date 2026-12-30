/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Run with a C++17 compiler: c++ -std=c++17 -Isrc tests/healer_keeps_its_heals.cpp -o heal-test && ./heal-test

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "Ai/Class/Shaman/Strategy/RestoShamanRelevance.h"
#include "Bot/Factory/HealerStrategy.h"

namespace
{
int failures = 0;

void Check(bool ok, char const* what)
{
    if (ok)
        return;
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
}

std::string Read(char const* path)
{
    std::ifstream in(path);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
}  // namespace

int main()
{
    using HealerStrategy::MustRestoreHeal;
    constexpr int PRIEST = 5;
    constexpr int DRUID = 11;

    Check(MustRestoreHeal(HealerStrategy::SHAMAN, true, false), "a Restoration shaman on a damage list gets it back");
    Check(MustRestoreHeal(HealerStrategy::PALADIN, true, false), "a Holy paladin on a damage list gets it back");
    Check(!MustRestoreHeal(HealerStrategy::SHAMAN, true, true), "a shaman that heals is left alone");
    Check(!MustRestoreHeal(HealerStrategy::SHAMAN, false, false), "an Elemental shaman is left alone");
    Check(!MustRestoreHeal(PRIEST, true, false), "a lone priest keeps holy dps, which heals");
    Check(!MustRestoreHeal(DRUID, true, false), "a druid is left alone");

    // The stock combat movers stand at 30 and the walk away from an enemy at 39.
    constexpr float MOVERS = 30.0f;
    Check(RestoShamanRelevance::CRITICAL_LESSER_HEALING_WAVE > MOVERS, "every critical heal is above the movers");
    Check(RestoShamanRelevance::CRITICAL_HEALING_WAVE > RestoShamanRelevance::CRITICAL_LESSER_HEALING_WAVE,
          "Healing Wave before Lesser Healing Wave");
    Check(RestoShamanRelevance::CRITICAL_RIPTIDE > RestoShamanRelevance::CRITICAL_HEALING_WAVE, "Riptide first");
    Check(RestoShamanRelevance::REACH_PARTY_MEMBER > RestoShamanRelevance::CRITICAL_RIPTIDE,
          "the walk to a member out of range is above the heals");

    // The game code cannot run here, so its use of the rules above is read from the source. Run from the repo root.
    std::string const factory = Read("src/Bot/Factory/AiFactory.cpp");
    Check(!factory.empty(), "AiFactory.cpp is read; run this from the repository root");
    Check(factory.find("addStrategiesNoInit(\"ele\", \"caster aoe\"") == std::string::npos,
          "a lone Restoration shaman is not given ele");
    Check(factory.find("addStrategiesNoInit(\"ret\", \"baoe\"") == std::string::npos,
          "a lone Holy paladin is not given ret");
    Check(Read("src/Bot/PlayerbotMgr.cpp").find("HealerStrategy::MustRestoreHeal(") != std::string::npos,
          "the login asks the rule after the saved list is loaded");
    Check(Read("src/Ai/Class/Shaman/Strategy/RestoShamanStrategy.cpp").find("RestoShamanRelevance::CRITICAL_RIPTIDE") !=
              std::string::npos,
          "the strategy uses the order above");

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
