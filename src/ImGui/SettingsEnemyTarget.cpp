#include "../../includes/ImGui/EnemyTargetSettings.h"
#include "../../includes/ImGui/Renderer.h"
#include "../../includes/ImGui/RendererSections.h"
#include "../../includes/BackgroundManager.h"
#include "../../includes/Utils/ColorUtils.h"
#include "../../includes/Utils/SettingsWidgets.h"

#include <imgui.h>

#include <iterator>

namespace ImGuiRenderer::SettingsUI {

    namespace {
        constexpr const char* kGrowLabels[] = { "Top", "Bottom" };

        void RenderGeneral(EnemyTargetSettings::Values& a_values)
        {
            ImGui::Checkbox("Enable Enemy HUD##et", &a_values.enabled);
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::SliderInt("##etScale", &a_values.scale, 50, 200, "Scale %d%%");
        }

        void RenderHealthBar(EnemyTargetSettings::Values& a_values)
        {
            ImGui::TextDisabled("Health Bar");
            bool textured = a_values.barStyle >= 0;
            if (ImGui::Checkbox("Textured##etBar", &textured)) a_values.barStyle = textured ? 0 : -1;
            if (textured) {
                ImGui::SameLine();
                RenderBackgroundPicker("etBarStyle", a_values.barStyle, BackgroundManager::Type::BarStyle);
            }
            static constexpr ImGuiColorEditFlags kArgb = ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview;
            ImVec4 color = ColorUtils::ArgbToVec4(a_values.healthColor);
            if (ImGui::ColorEdit4("Color##etBar", reinterpret_cast<float*>(&color), kArgb))
                a_values.healthColor = ColorUtils::Vec4ToArgb(color);
        }

        void RenderShow(EnemyTargetSettings::Values& a_values)
        {
            ImGui::TextDisabled("Show");
            const SettingsWidgets::CheckItem items[] = {
                { "Other Enemies##et", &a_values.showOthers, "The rest of the fight in small cards on both sides of the boss or your target." },
                { "Portrait##et", &a_values.showPortrait },
                { "Health Numbers##et", &a_values.showHealthText },
                { "Magicka and Stamina##et", &a_values.showResources },
                { "Weak and Resist##et", &a_values.showResists, "Damage types the enemy is weak to or resists." },
                { "Effects##et", &a_values.showEffects },
            };
            SettingsWidgets::CheckboxGrid(items, static_cast<int>(std::size(items)));
            if (a_values.showEffects) {
                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::SliderInt("##etMaxEffects", &a_values.maxEffects, 1, 8, "Max Effects %d");
            }
        }

        void RenderPosition(EnemyTargetSettings::Values& a_values)
        {
            ImGui::TextDisabled("Position");
            ImGui::TextWrapped("Open Settings during a fight to drag the Enemy HUD. Anchor is the edge it grows from.");
            int pick = a_values.position.growUp ? 1 : 0;
            if (SettingsWidgets::SegmentedPicker("Anchor##et", &pick, kGrowLabels, 2)) a_values.position.growUp = pick == 1;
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
        RenderGeneral(values);
        ImGui::Spacing();
        RenderHealthBar(values);
        ImGui::Spacing();
        RenderShow(values);
        ImGui::Spacing();
        RenderPosition(values);

        ImGui::Unindent(10);
    }
}
