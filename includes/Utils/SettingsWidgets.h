#pragma once
#include <imgui.h>
#include <cstdio>
#include <cstring>

namespace SettingsWidgets {

    struct PartHeader {
        bool open = false;
        bool indented = false;
        PartHeader(const char* title, const char* id, bool shown) {
            char label[96];
            snprintf(label, sizeof(label), "%s%s###%s", title, shown ? "" : " (off)", id);
            if (!ImGui::CollapsingHeader(label)) return;
            ImGui::Indent(20);
            indented = true;
            if (!shown) ImGui::TextDisabled("Off, turn on in General");
            open = shown;
        }
        ~PartHeader() { if (indented) ImGui::Unindent(20); }
    };

    inline bool SegmentedPicker(const char* label, int* current, const char* const items[], int count,
                                const char* const tooltips[] = nullptr)
    {
        bool changed = false;
        const ImGuiStyle& style = ImGui::GetStyle();

        const char* end = std::strstr(label, "##");
        if (!end)
            end = label + std::strlen(label);
        if (end != label) {
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, style.Colors[ImGuiCol_TextDisabled]);
            ImGui::TextUnformatted(label, end);
            ImGui::PopStyleColor();
        }

        ImGui::PushID(label);
        const ImVec4 selCol  = style.Colors[ImGuiCol_ButtonActive];
        const ImVec4 offCol  = style.Colors[ImGuiCol_FrameBg];
        const ImVec4 offHov  = style.Colors[ImGuiCol_FrameBgHovered];
        const float  gap     = 2.0f;

        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
        const float rowStartX = ImGui::GetCursorPosX();
        const float rowRight  = ImGui::GetContentRegionAvail().x + rowStartX;

        for (int i = 0; i < count; ++i) {
            const ImVec2 size(ImGui::CalcTextSize(items[i]).x + style.FramePadding.x * 2.0f, 0.0f);
            if (i > 0) {
                ImGui::SameLine();
                if (ImGui::GetCursorPosX() + size.x > rowRight)
                    ImGui::NewLine();
            }

            const bool selected = (*current == i);
            ImGui::PushStyleColor(ImGuiCol_Button,        selected ? selCol : offCol);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, selected ? selCol : offHov);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,  selCol);
            ImGui::PushID(i);
            if (ImGui::Button(items[i], size)) {
                *current = i;
                changed  = true;
            }
            ImGui::PopID();
            ImGui::PopStyleColor(3);

            if (tooltips && tooltips[i] && ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", tooltips[i]);
        }
        ImGui::PopStyleVar();

        ImGui::PopID();
        return changed;
    }

    inline bool FlowLayoutRows(const char* id, int* axis, int* corner, int* maxItems, int* wrapAfter,
                               int maxLimit = 20)
    {
        bool changed = false;
        ImGui::PushID(id);
        const char* layouts[] = { "Vertical", "Horizontal" };
        changed |= SegmentedPicker("Layout##flowLayout", axis, layouts, 2);
        const char* corners[] = { "Top-Left", "Top-Right", "Bottom-Left", "Bottom-Right" };
        changed |= SegmentedPicker("Anchor##flowAnchor", corner, corners, 4);
        changed |= ImGui::SliderInt("Max Items##flowMax", maxItems, 0, maxLimit, *maxItems == 0 ? "All" : "%d");
        changed |= ImGui::SliderInt("Wrap After##flowWrap", wrapAfter, 0, maxLimit, *wrapAfter == 0 ? "Never" : "%d");
        ImGui::PopID();
        return changed;
    }

    inline void DimSwatchIfDisabled()
    {
        const float a = ImGui::GetStyle().Alpha;
        if (a >= 0.999f) return;
        const ImVec2 mn = ImGui::GetItemRectMin();
        const float  sz = ImGui::GetFrameHeight();
        ImVec4 bg = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
        bg.w = 1.0f - a;
        ImGui::GetWindowDrawList()->AddRectFilled(mn, ImVec2(mn.x + sz, mn.y + sz),
            ImGui::ColorConvertFloat4ToU32(bg), ImGui::GetStyle().FrameRounding);

} // namespace SettingsWidgets
    inline bool ColorEdit4(const char* label, float col[4], ImGuiColorEditFlags flags = 0)
    {
        const bool r = ImGui::ColorEdit4(label, col, flags);
        DimSwatchIfDisabled();
        return r;
    }
    inline bool ColorEdit3(const char* label, float col[3], ImGuiColorEditFlags flags = 0)
    {
        const bool r = ImGui::ColorEdit3(label, col, flags);
        DimSwatchIfDisabled();
        return r;
    }

    struct CheckItem {
        const char* label;
        bool*       value;
        const char* tooltip = nullptr;
    };

    inline bool CheckboxGrid(const CheckItem items[], int count)
    {
        const ImGuiStyle& style = ImGui::GetStyle();
        float columnWidth = 0.0f;
        for (int i = 0; i < count; ++i) {
            const float width = ImGui::GetFrameHeight() + style.ItemInnerSpacing.x + ImGui::CalcTextSize(items[i].label, nullptr, true).x;
            if (width > columnWidth) columnWidth = width;

}
        const float gap = style.ItemSpacing.x * 2.0f;
        const float available = ImGui::GetContentRegionAvail().x;
        int columns = static_cast<int>((available + gap) / (columnWidth + gap));
        if (columns < 1) columns = 1;

        bool changed = false;
        for (int i = 0; i < count; ++i) {
            if (i % columns != 0) {
                const float lastWidth = ImGui::GetItemRectSize().x;
                ImGui::SameLine(0.0f, columnWidth - lastWidth + gap);
            }
            changed |= ImGui::Checkbox(items[i].label, items[i].value);
            if (items[i].tooltip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", items[i].tooltip);
        }
        return changed;
    }

}
