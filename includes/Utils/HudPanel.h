#pragma once

#include "HUDFlow.h"

#include <imgui.h>

#include <cstdint>

namespace HudPanel {

    struct Placement {
        std::int32_t*  posX = nullptr;
        std::int32_t*  posY = nullptr;
        HUDFlow::Corner corner = HUDFlow::Corner::TopLeft;
        bool            centerX = false;
    };

    struct Frame {
        bool        open = false;
        ImDrawList* drawList = nullptr;
        ImVec2      topLeft{};
    };

    Frame Begin(const char* a_id, const Placement& a_placement, ImVec2 a_contentSize, bool a_allowDrag);

    void End();
}
