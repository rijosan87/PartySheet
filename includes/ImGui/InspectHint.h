#pragma once

namespace RE { class Actor; }
struct ImVec2;

namespace InspectHint {
    bool ProjectHeadSpot(RE::Actor* a_actor, ImVec2& a_spot);

    void Tick();
    void Render();
}
