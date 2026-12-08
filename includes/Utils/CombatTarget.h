#pragma once

#include <RE/Skyrim.h>

namespace CombatTarget {

    enum class Source { None, Aim, Crosshair, Linger, LastHit, Nearest };

    struct Target {
        RE::ActorHandle actor;
        Source          source = Source::None;
    };

    void Tick();

    Target Get();

    void NoteHit(RE::ActorHandle a_actor);

    void Clear();
}
