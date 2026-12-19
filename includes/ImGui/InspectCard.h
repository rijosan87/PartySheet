#pragma once

// STATUS: Working
// ImGui card for target character details.

#include <RE/Skyrim.h>

#include "../Utils/EnemyKnowledge.h"

namespace InspectCard {
    void Init();
    void Toggle();
    void Show(RE::Actor* actor);
    void Hide();
    bool IsVisible();
    void Render();
    void Tick();
    void RenderContent();

    RE::Actor* GetTargetActor();
    void SetTargetActor(RE::Actor* actor);

    std::uint32_t MarkerColor(RE::Actor* actor);

    EnemyKnowledge::Stage CurrentRevealStage();
}
