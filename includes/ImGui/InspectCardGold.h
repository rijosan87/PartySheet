#pragma once

#include <cstdint>

namespace RE { class Actor; }

namespace InspectCardGold {
    struct Gold {
        std::int64_t carried = 0;
        std::int64_t purse = 0;
        bool         hasPurse = false;
        std::int64_t lootMin = 0;
        std::int64_t lootMax = 0;
        bool         hasLoot = false;
    };

    Gold Read(RE::Actor* a_actor);
}
