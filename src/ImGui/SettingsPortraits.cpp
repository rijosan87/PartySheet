#include "../../includes/ImGui/RendererSections.h"
#include "../../includes/LivePortraitsBridge.h"
#include "../../includes/Settings.h"
#include "../../includes/Utils/SettingsWidgets.h"

#include <imgui.h>
#include <string>

namespace ImGuiRenderer::SettingsUI {

    bool PortraitSourcePicker(const char* label, int* source) {
        static const char* sources[] = { "Images", "Snapshot", "Live" };
        const bool liveAvailable = LivePortraitsBridge::Available();
        int shown = (!liveAvailable && *source == 2) ? 1 : *source;
        ImGui::BeginGroup();
        const bool changed = SettingsWidgets::SegmentedPicker(label, &shown, sources, liveAvailable ? 3 : 2);
        ImGui::EndGroup();
        if (changed) *source = shown;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Images: portrait files\nSnapshot: faces captured in game\nLive: animated faces");
        if (*source != 0) {
            ImGui::SliderInt("Snapshot Color Boost", &Settings::GetSingleton()->spSnapshotBoost, 0, 100, "%d%%");
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Applies to new snapshots");
        }
        return changed;
    }

    void PortraitFramingSliders(const char* idSuffix, float* zoom, float* focusU, float* focusV) {
        const std::string id = idSuffix;
        ImGui::SliderFloat(("Portrait Zoom##" + id).c_str(), zoom, 1.0f, 3.0f, "%.2f");
        ImGui::SliderFloat(("Face Left/Right##" + id).c_str(), focusU, 0.0f, 1.0f, "%.2f");
        ImGui::SliderFloat(("Face Up/Down##" + id).c_str(), focusV, 0.0f, 1.0f, "%.2f");
    }
}
