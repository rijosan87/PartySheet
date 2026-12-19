#pragma once

#include <RE/Skyrim.h>

#include "../Utils/ResistVerdicts.h"

#include <cstdint>
#include <string>
#include <vector>

namespace EnemyTargetData {

    struct Vital {
        float current = 0.0f;
        float max = 0.0f;
        float Fraction() const { return max > 0.0f ? (current < 0.0f ? 0.0f : (current > max ? 1.0f : current / max)) : 0.0f; }
    };

    struct Effect {
        std::string iconId;
        std::string name;
        float       timeRemaining = 0.0f;
        bool        harmful = false;
    };

    struct Snapshot {
        bool            valid = false;
        RE::ActorHandle handle;
        RE::FormID      formID = 0;
        std::string     name;
        std::string     raceName;
        std::string     typeName;
        std::string     traitLine;
        std::uint16_t   level = 0;
        Vital           health;
        Vital           stamina;
        Vital           magicka;
        ResistVerdicts::Verdicts resists;
        bool            resistsKnown = true;
        std::vector<Effect> effects;
        bool            boss = false;
    };

    struct Pawn {
        RE::ActorHandle handle;
        RE::FormID      formID = 0;
        std::string     name;
        std::uint16_t   level = 0;
        float           health = 0.0f;
        float           healthCurrent = 0.0f;
        float           healthMax = 0.0f;
        bool            aimed = false;
    };

    void Tick();

    Snapshot GetTarget();

    Snapshot GetLead();

    std::vector<Pawn> GetPawns();

    std::vector<RE::FormID> GetFallen();

    void Clear();
}
