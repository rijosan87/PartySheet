#pragma once

#include <RE/Skyrim.h>

#include <vector>

namespace TargetPicker {

    struct Options {
        float maxDistance = 3000.0f;
        float maxAngleDegrees = 20.0f;
        bool  hostileOnly = false;
        RE::ActorHandle current;
        float           currentExtraDegrees = 10.0f;
        float           currentScoreFactor = 0.5f;
    };

    struct Pick {
        RE::ActorHandle actor;
        bool            fromCrosshair = false;
        float           angleDegrees = 0.0f;
        float           distance = 0.0f;
    };

    bool IsValidTarget(RE::Actor* a_actor, RE::PlayerCharacter* a_player, const Options& a_options);

    Pick PickBest(const std::vector<RE::ActorHandle>& a_candidates, const Options& a_options);
}
