/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Run from the module root:
// c++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/ragnaros_wall_spot.cpp -o wall-test && ./wall-test

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "Ai/Raid/MC/RagnarosWallSpot.h"

using namespace MoltenCoreHelpers;

namespace
{
int checks = 0;
int failures = 0;

void Check(bool condition, char const* what)
{
    ++checks;
    if (!condition)
    {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

constexpr RagnarosPoint BOSS{838.3082f, -831.4665f};
constexpr float BOSS_REACH = 20.0f;
// His melee range against a player, centre to centre: both combat reaches plus 4/3 yards.
constexpr float MELEE_RANGE = BOSS_REACH + 1.5f + 4.0f / 3.0f;

float DegreesOf(RagnarosPoint p)
{
    float const degrees = std::atan2(p.y - BOSS.y, p.x - BOSS.x) * 180.0f / 3.14159265f;
    return degrees < 0.0f ? degrees + 360.0f : degrees;
}

// A toy map: an arc of rock at wallRadius between two bearings, open floor everywhere else. A ray stops on the rock.
std::vector<RagnarosWallProbe> ProbeAll(float wallRadius, float fromDegrees, float toDegrees)
{
    std::vector<RagnarosWallProbe> probes;
    for (std::size_t i = 0; i < RAGNAROS_WALL_ANGLES; ++i)
    {
        RagnarosPoint const spot = RagnarosWallSpot::SpotAt(BOSS, BOSS_REACH, i);
        RagnarosPoint landing = RagnarosWallSpot::ProbeEnd(BOSS, spot);
        float const degrees = DegreesOf(spot);
        if (degrees >= fromDegrees - 0.01f && degrees <= toDegrees + 0.01f)
        {
            float const scale = wallRadius / RagnarosDistance(spot, BOSS);
            landing = {BOSS.x + (spot.x - BOSS.x) * scale, BOSS.y + (spot.y - BOSS.y) * scale};
        }
        probes.push_back({spot, landing, true});
    }
    return probes;
}

RagnarosPoint AtBearing(float distance, float degrees)
{
    float const radians = degrees * 3.14159265f / 180.0f;
    return {BOSS.x + distance * std::cos(radians), BOSS.y + distance * std::sin(radians)};
}

void Geometry()
{
    RagnarosPoint const spot = RagnarosWallSpot::SpotAt(BOSS, BOSS_REACH, 9);
    Check(std::fabs(RagnarosDistance(spot, BOSS) - (BOSS_REACH + RAGNAROS_WALL_SPOT_INSIDE)) < 0.01f,
          "a spot stands one yard past his edge");
    Check(RagnarosDistance(spot, BOSS) < MELEE_RANGE, "a spot is inside his melee range");
    Check(std::fabs(DegreesOf(spot) - 90.0f) < 0.01f, "spot 9 of 36 is a quarter turn round");

    RagnarosPoint const end = RagnarosWallSpot::ProbeEnd(BOSS, spot);
    Check(std::fabs(RagnarosDistance(end, spot) - RAGNAROS_WALL_PROBE) < 0.01f, "the probe is the full length");
    Check(std::fabs(RagnarosDistance(end, BOSS) - RagnarosDistance(spot, BOSS) - RAGNAROS_WALL_PROBE) < 0.01f,
          "the probe runs straight away from him");
    RagnarosPoint const same = RagnarosWallSpot::ProbeEnd(BOSS, BOSS);
    Check(same.x == BOSS.x && same.y == BOSS.y, "a spot on top of him has no direction and probes nothing");
}

void PicksWall()
{
    // Rock 22 yards out between 80 and 100 degrees, inside his melee range.
    std::vector<RagnarosWallProbe> const probes = ProbeAll(22.0f, 80.0f, 100.0f);
    int const fromEast = RagnarosWallSpot::Pick(probes, BOSS, MELEE_RANGE, AtBearing(22.0f, 0.0f));
    Check(fromEast != RagnarosWallSpot::NONE, "a wall in melee range gives a spot");
    Check(fromEast != RagnarosWallSpot::NONE && std::fabs(DegreesOf(probes[fromEast].spot) - 80.0f) < 0.01f,
          "the tank takes the wall spot nearest to it");
    int const fromWest = RagnarosWallSpot::Pick(probes, BOSS, MELEE_RANGE, AtBearing(22.0f, 180.0f));
    Check(fromWest != RagnarosWallSpot::NONE && std::fabs(DegreesOf(probes[fromWest].spot) - 100.0f) < 0.01f,
          "from the other side the tank takes the other end of the wall");
}

void WallTooFar()
{
    // Rock 24 yards out: a thrown tank lands outside melee range, so it is no wall spot.
    std::vector<RagnarosWallProbe> const probes = ProbeAll(24.0f, 80.0f, 100.0f);
    Check(RagnarosWallSpot::Pick(probes, BOSS, MELEE_RANGE, AtBearing(22.0f, 90.0f)) == RagnarosWallSpot::NONE,
          "rock outside melee range is not a wall spot");

    std::vector<RagnarosWallProbe> const open = ProbeAll(0.0f, 400.0f, 400.0f);
    Check(RagnarosWallSpot::Pick(open, BOSS, MELEE_RANGE, AtBearing(22.0f, 90.0f)) == RagnarosWallSpot::NONE,
          "open floor all round gives no spot");

    // Within the margin of the melee edge: too close to call.
    std::vector<RagnarosWallProbe> const edge = ProbeAll(MELEE_RANGE - 0.25f, 80.0f, 100.0f);
    Check(RagnarosWallSpot::Pick(edge, BOSS, MELEE_RANGE, AtBearing(22.0f, 90.0f)) == RagnarosWallSpot::NONE,
          "a landing inside the margin of the melee edge does not count");
}

void UnusableSkipped()
{
    std::vector<RagnarosWallProbe> probes = ProbeAll(22.0f, 80.0f, 100.0f);
    for (RagnarosWallProbe& probe : probes)
        if (DegreesOf(probe.spot) < 95.0f)
            probe.usable = false;
    int const pick = RagnarosWallSpot::Pick(probes, BOSS, MELEE_RANGE, AtBearing(22.0f, 0.0f));
    Check(pick != RagnarosWallSpot::NONE && std::fabs(DegreesOf(probes[pick].spot) - 100.0f) < 0.01f,
          "a spot in lava or without ground is skipped for the next good one");
}

void Moves()
{
    RagnarosPoint const spot = AtBearing(21.0f, 90.0f);
    Check(!RagnarosWallSpot::NeedsMove(AtBearing(21.0f, 94.0f), spot), "a tank a yard and a half off stays");
    Check(RagnarosWallSpot::NeedsMove(AtBearing(21.0f, 110.0f), spot), "a tank seven yards off walks to the wall");
}
}  // namespace

int main()
{
    Geometry();
    PicksWall();
    WallTooFar();
    UnusableSkipped();
    Moves();

    if (failures)
    {
        std::fprintf(stderr, "%d of %d checks failed\n", failures, checks);
        return EXIT_FAILURE;
    }
    std::printf("ragnaros wall spot: %d checks passed\n", checks);
    return EXIT_SUCCESS;
}
