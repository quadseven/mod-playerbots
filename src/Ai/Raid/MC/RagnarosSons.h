/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_RAGNAROSSONS_H
#define PLAYERBOTS_RAGNAROSSONS_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

// Sons of Flame pickup. When Ragnaros submerges, eight Sons of Flame spawn around the lava and are put in combat with
// the whole zone, so each runs at whoever it rolls first, healers and casters included. Nothing told the tanks to take
// them. These pieces hold no core types so they can be tested on their own.
namespace MoltenCoreHelpers
{
// What a tank knows about one living Son of Flame.
struct RagnarosSon
{
    std::uint64_t key;  // stable while the Son lives, such as its spawn counter
    bool victimIsTank;  // the Son is hitting a tank, this one or another
    bool victimIsSelf;  // the Son is hitting this tank
    float distance;     // from this tank
};

class RagnarosSonsPickup
{
public:
    static constexpr int NONE = -1;

    // The Sons are dealt out over the living tanks in key order: the Son of rank r belongs to tank r % tankCount, the
    // main tank being tank 0. Shares only change when a Son or a tank dies, so two tanks never trade the same Son back
    // and forth.
    //
    // A tank first takes the nearest of its own Sons that is not on it yet. With all of its own in hand, it takes the
    // nearest Son that is on a non-tank, whoever's share that is, so a Son on a healer never waits for a tank who is
    // far away. Returns the index into sons, or NONE when there is nothing to pick up.
    static int Pick(std::vector<RagnarosSon> const& sons, std::size_t tankIndex, std::size_t tankCount)
    {
        if (tankCount == 0 || tankIndex >= tankCount)
            return NONE;

        std::vector<std::size_t> byKey(sons.size());
        for (std::size_t i = 0; i < sons.size(); ++i)
            byKey[i] = i;
        std::sort(byKey.begin(), byKey.end(),
                  [&sons](std::size_t a, std::size_t b) { return sons[a].key < sons[b].key; });

        int own = NONE;
        for (std::size_t rank = 0; rank < byKey.size(); ++rank)
        {
            std::size_t const i = byKey[rank];
            if (rank % tankCount != tankIndex || sons[i].victimIsSelf)
                continue;
            if (own == NONE || sons[i].distance < sons[own].distance)
                own = static_cast<int>(i);
        }
        if (own != NONE)
            return own;

        int loose = NONE;
        for (std::size_t i = 0; i < sons.size(); ++i)
        {
            if (sons[i].victimIsTank)
                continue;
            if (loose == NONE || sons[i].distance < sons[loose].distance)
                loose = static_cast<int>(i);
        }
        return loose;
    }
};
}  // namespace MoltenCoreHelpers

#endif
