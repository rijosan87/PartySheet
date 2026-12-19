#pragma once

#include <cstdint>

namespace InspectCameraLock {
    void InstallFrameHook();
    void Tick();
    void OnLoad();
    void OnUnlocked();
    void Render();
    bool OnMouseMove(std::int32_t a_x, std::int32_t a_y);
    bool SwitchTarget(int a_side);
    bool IsTurning();
}
