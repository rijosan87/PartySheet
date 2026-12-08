#include "../../includes/Utils/HudPanel.h"

#include <imgui_internal.h>

#include <cmath>

namespace HudPanel {

    namespace {
        ImVec2 TopLeftFor(const Placement& a_placement, ImVec2 a_size)
        {
            ImVec2 anchor(static_cast<float>(*a_placement.posX), static_cast<float>(*a_placement.posY));
            if (a_placement.centerX) {
                anchor.x -= a_size.x * 0.5f;
                return HUDFlow::TopLeftFromAnchor(anchor, a_size, HUDFlow::IsTop(a_placement.corner) ? HUDFlow::Corner::TopLeft : HUDFlow::Corner::BottomLeft);
            }
            return HUDFlow::TopLeftFromAnchor(anchor, a_size, a_placement.corner);
        }

        void SaveAnchor(const Placement& a_placement, ImVec2 a_topLeft, ImVec2 a_size)
        {
            ImVec2 anchor;
            if (a_placement.centerX) {
                const auto corner = HUDFlow::IsTop(a_placement.corner) ? HUDFlow::Corner::TopLeft : HUDFlow::Corner::BottomLeft;
                anchor = HUDFlow::AnchorFromTopLeft(a_topLeft, a_size, corner);
                anchor.x += a_size.x * 0.5f;
            } else {
                anchor = HUDFlow::AnchorFromTopLeft(a_topLeft, a_size, a_placement.corner);
            }
            *a_placement.posX = static_cast<std::int32_t>(std::lround(anchor.x));
            *a_placement.posY = static_cast<std::int32_t>(std::lround(anchor.y));
        }
    }

    Frame Begin(const char* a_id, const Placement& a_placement, ImVec2 a_contentSize, bool a_allowDrag)
    {
        Frame frame;
        if (!a_placement.posX || !a_placement.posY) return frame;

        ImGuiWindow* existing = ImGui::FindWindowByName(a_id);
        const bool dragging = a_allowDrag && existing && GImGui->MovingWindow == existing;
        if (!dragging)
            ImGui::SetNextWindowPos(TopLeftFor(a_placement, a_contentSize), ImGuiCond_Always);

        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
        ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar |
                                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoBackground |
                                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
        if (!a_allowDrag) flags |= ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs;
        ImGui::Begin(a_id, nullptr, flags);

        frame.open = true;
        frame.drawList = ImGui::GetWindowDrawList();
        frame.topLeft = ImGui::GetWindowPos();
        if (dragging)
            SaveAnchor(a_placement, frame.topLeft, a_contentSize);

        frame.drawList->PushClipRect(ImVec2(0.0f, 0.0f), ImGui::GetIO().DisplaySize, false);
        ImGui::Dummy(a_contentSize);
        return frame;
    }

    void End()
    {
        ImGui::GetWindowDrawList()->PopClipRect();
        ImGui::End();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
    }
}
