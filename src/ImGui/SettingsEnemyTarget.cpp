#include "../../includes/ImGui/EnemyTargetSettings.h"
#include "../../includes/ImGui/EnemyTargetFrame.h"
#include "../../includes/ImGui/Renderer.h"
#include "../../includes/ImGui/RendererSections.h"
#include "../../includes/BackgroundManager.h"
#include "../../includes/Utils/ColorUtils.h"
#include "../../includes/Utils/SettingsWidgets.h"

#include <imgui.h>

#include <iterator>

namespace ImGuiRenderer::SettingsUI {

    namespace {
        using SettingsWidgets::PartHeader;
        constexpr const char* kGrowLabels[] = { "Top", "Bottom" };

        void FullSlider(const char* a_id, int* a_value, int a_min, int a_max, const char* a_format)
        {
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::SliderInt(a_id, a_value, a_min, a_max, a_format);
        }

        void GeneralPart(EnemyTargetSettings::Values& a_values, const ImVec2& a_displaySize)
        {
            PartHeader part{"General", "ETGeneral", true};
            if (!part.open) return;
            FullSlider("##etPosX", &a_values.position.posX, 0, static_cast<int>(a_displaySize.x), "Pos X %d");
            FullSlider("##etPosY", &a_values.position.posY, 0, static_cast<int>(a_displaySize.y), "Pos Y %d");
            ImGui::TextDisabled("Or drag the band in Settings during a fight.");

            ImGui::Spacing();
            ImGui::TextDisabled("Show");
            const SettingsWidgets::CheckItem items[] = {
                { "All Enemies##et",         &a_values.showOthers, "Off shows only the boss or the enemy leading the fight." },
                { "Effects##et",            &a_values.showEffects },
                { "Focus Marker##et",        &a_values.showFocusMarker, "The Inspect gem over the enemy the HUD has in focus." },
                { "Health Numbers##et",      &a_values.showHealthText },
                { "Magicka and Stamina##et", &a_values.showResources },
                { "Portrait##et",            &a_values.showPortrait },
                { "Weak and Resist##et",     &a_values.showResists },
            };
            SettingsWidgets::CheckboxGrid(items, static_cast<int>(std::size(items)));
            ImGui::Spacing();
        }

        void LayoutPart(EnemyTargetSettings::Values& a_values)
        {
            PartHeader part{"Layout", "ETLayout", true};
            if (!part.open) return;
            int pick = a_values.position.growUp ? 1 : 0;
            if (SettingsWidgets::SegmentedPicker("Anchor##et", &pick, kGrowLabels, 2) && (pick == 1) != a_values.position.growUp) {
                a_values.position.growUp = pick == 1;
                EnemyTargetFrame::KeepPlaceOnAnchorChange();
            }
            FullSlider("##etScale", &a_values.scale, 50, 200, "Scale %d%%");
            ImGui::Spacing();
        }

        void HealthBarPart(EnemyTargetSettings::Values& a_values)
        {
            PartHeader part{"Health Bar", "ETHealthBar", true};
            if (!part.open) return;
            bool textured = a_values.barStyle >= 0;
            if (ImGui::Checkbox("Textured##etBar", &textured)) a_values.barStyle = textured ? 0 : -1;
            if (textured) {
                ImGui::SameLine();
                RenderBackgroundPicker("etBarStyle", a_values.barStyle, BackgroundManager::Type::BarStyle);
            }
            static constexpr ImGuiColorEditFlags kArgb = ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview;
            ImVec4 color = ColorUtils::ArgbToVec4(a_values.healthColor);
            if (ImGui::ColorEdit4("Health##etBar", reinterpret_cast<float*>(&color), kArgb))
                a_values.healthColor = ColorUtils::Vec4ToArgb(color);
            ImGui::Spacing();
        }

        void EffectsPart(EnemyTargetSettings::Values& a_values)
        {
            PartHeader part{"Effects", "ETEffects", a_values.showEffects};
            if (!part.open) return;
            FullSlider("##etMaxEffects", &a_values.maxEffects, 1, 8, "Max Effects %d");
            ImGui::Spacing();
            }

        void SideEnemiesPart(EnemyTargetSettings::Values& a_values)
        {
            PartHeader part{"Side Enemies", "ETOthers", a_values.showOthers};
            if (!part.open) return;
            FullSlider("##etTilesPerSide", &a_values.tilesPerSide, 1, 12, "Enemies Per Side %d");
            FullSlider("##etTileGap", &a_values.tileGap, 0, 40, "Spacing %d px");
            ImGui::Spacing();
        }
    }

    void RenderEnemyHUDSection()
    {
        ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(46, 18, 18, 255));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(64, 26, 26, 255));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(84, 36, 36, 255));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
        const bool open = ImGui::CollapsingHeader("Enemy HUD");
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar();
        if (!open) return;

        ImGui::Indent(10);
        ImGui::Separator();
        ImGui::Spacing();

        auto& values = EnemyTargetSettings::Get();
        ImGui::Checkbox("Enable Enemy HUD##et", &values.enabled);
        if (values.enabled) {
        ImGui::Spacing();
            GeneralPart(values, ImGui::GetIO().DisplaySize);
            LayoutPart(values);
            HealthBarPart(values);
            EffectsPart(values);
            SideEnemiesPart(values);
        }
        ImGui::Spacing();

        ImGui::Unindent(10);
    }
}
