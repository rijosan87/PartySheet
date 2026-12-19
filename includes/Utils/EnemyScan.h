#pragma once

#include <RE/Skyrim.h>

#include <cstdint>
#include <string>
#include <vector>

namespace EnemyScan {

    struct Enemy {
        RE::ActorHandle handle;
        RE::FormID      formID = 0;
        std::string     name;
        std::uint16_t   level = 0;
        float           distance = 0.0f;
        bool            engaged = false;
        bool            joined = false;
        bool            inCombat = false;
        bool            searching = false;
        bool            boss = false;
        RE::FormID      combatTarget = 0;
    };

    bool IsDown(RE::Actor* a_actor);

    bool ReadEnemy(RE::Actor* a_actor, RE::PlayerCharacter* a_player, Enemy& out);

    std::vector<Enemy> Collect(RE::PlayerCharacter* a_player, float a_radius, std::size_t a_max);
}
