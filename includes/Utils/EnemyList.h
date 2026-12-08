#pragma once

#include "EnemyScan.h"

#include <cstdint>
#include <vector>

namespace EnemyList {

    void Tick();

    std::vector<EnemyScan::Enemy> Get();

    std::uint32_t Version();

    bool IsAwake();

    void Wake();
    void Join(RE::ActorHandle a_actor);

    void Clear();
}
