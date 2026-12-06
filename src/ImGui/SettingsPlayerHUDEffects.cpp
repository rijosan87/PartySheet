// STATUS: Working
// MCM menu for Player HUD Active Effects configuration.

#include "../../includes/ImGui/RendererSections.h"
#include "../../includes/Settings.h"
#include "../../includes/ImGui/PlayerHUDEffects.h"
#include "../../includes/Utils/ColorUtils.h"
#include "../../includes/PlayerHUDEffectsPresets.h"
#include "../../includes/Utils/SettingsWidgets.h"

#include <imgui.h>

namespace ImGuiRenderer::SettingsUI {

    static constexpr ImGuiColorEditFlags kArgb = ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview;

    static void ColorField(const char* label, std::uint32_t* argb)
    {
        ImVec4 c = ColorUtils::ArgbToVec4(*argb);
        if (ImGui::ColorEdit4(label, reinterpret_cast<float*>(&c), kArgb))
            *argb = ColorUtils::Vec4ToArgb(c);
    }

    static void Group(const char* title)
    {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextDisabled("%s", title);
        ImGui::Spacing();
    }

    static void LayoutGroup(Settings* settings, const ImVec2& displaySize)
    {
        Group("Layout");
        if (ImGui::SliderInt("Pos X##phEffPosX", &settings->phEffectPosX, 0, static_cast<int>(displaySize.x)))
            PlayerHUDEffects::ForceReposition();
        if (ImGui::SliderInt("Pos Y##phEffPosY", &settings->phEffectPosY, 0, static_cast<int>(displaySize.y)))
            PlayerHUDEffects::ForceReposition();

        const char* styleItems[] = { "Icons", "List" };
        if (SettingsWidgets::SegmentedPicker("Style##phEffStyle", &settings->phEffectStyle, styleItems, 2))
            PlayerHUDEffects::ForceReposition();
        const char* layoutItems[] = { "Vertical", "Horizontal" };
        if (settings->phEffectStyle == 0 && SettingsWidgets::SegmentedPicker("Layout##phEffDir", &settings->phEffectColumnDirection, layoutItems, 2))
            PlayerHUDEffects::ForceReposition();
        const char* anchorItems[] = { "Top-Left", "Top-Right", "Bottom-Left", "Bottom-Right" };
        if (SettingsWidgets::SegmentedPicker("Anchor##phEffAnchor", &settings->phEffectAnchor, anchorItems, 4))
            PlayerHUDEffects::ForceReposition();
        ImGui::SliderInt("Max Icons##phEffMax",           &settings->phEffectMaxIcons,     1, 32);
        ImGui::SliderInt("Wrap After##phEffPerCol",       &settings->phEffectMaxPerColumn, 1, 16);
        ImGui::SliderInt("Min Duration (s)##phEffMinDur", &settings->phEffectMinDuration,  0, 60);
        ImGui::SliderInt("Max Duration (minutes)##phEffMaxDur", &settings->phEffectMaxDuration,  0, 600);
        ImGui::Checkbox("Hide Effects Without a Timer##phEffHideUntimed", &settings->phEffectHideUntimed);
    }

    static void IconGroup(Settings* settings, bool listStyle)
    {
        Group("Icons");
        ImGui::SliderInt("Icon Size##phEffIcon", &settings->phEffectIconSize, 16, 128);
            ImGui::SliderInt("Vert Spacing##phEffVSpc",  &settings->phEffectVertSpacing,  0, 64);
            ImGui::SliderInt("Horiz Spacing##phEffHSpc", &settings->phEffectHorizSpacing, 0, 64);

        ImGui::TextDisabled("Icon Depth");
        ImGui::Checkbox("Duotone##phEffDepthDuo", &settings->phEffectDepthDuotone);  ImGui::SameLine();
        ImGui::Checkbox("Shadow##phEffDepthSh",   &settings->phEffectDepthShadow);   ImGui::SameLine();
        ImGui::Checkbox("Glow##phEffDepthGlow",   &settings->phEffectDepthGlow);     ImGui::SameLine();
        ImGui::Checkbox("Gloss##phEffDepthGloss", &settings->phEffectDepthGloss);
        ImGui::Checkbox("Outline##phEffDepthOl",  &settings->phEffectDepthOutline);
        if (settings->phEffectDepthOutline) {
            ImGui::SliderInt("Outline Width##phEffDepthOlW", &settings->phEffectDepthOutlineWidth, 1, 3, "%d px");
            ColorField("Outline Color##phEffDepthOlC", &settings->phEffectDepthOutlineColor);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Alpha channel = outline opacity.");
        }
    }

    static void IconBackgroundGroup(Settings* settings, bool listStyle)
    {
        Group("Icon Background");
        ImGui::Checkbox("Show Icon BG##phEffBgEn", &settings->phEffectIconBgEnabled);
        if (ImGui::IsItemHovered() && listStyle)
            ImGui::SetTooltip("Off keeps the default dark disc.");
        if (!settings->phEffectIconBgEnabled) return;
        if (!listStyle) {
            ImGui::SameLine();
            ImGui::Checkbox("Glow##phEffGlow", &settings->phEffectIconGlowEnabled);
        }
        ColorField("BG Color##phEffBgCol",      &settings->phEffectIconBgColor);
        ImGui::SameLine();
        ColorField("Border Color##phEffBdrCol", &settings->phEffectIconBorderColor);
        ImGui::SliderInt("Border Width##phEffBdrW",  &settings->phEffectIconBorderWidth,  0, 6);
        ImGui::SliderInt("Border Radius##phEffBdrR", &settings->phEffectIconBorderRadius, 0, 50);
        if (listStyle) return;
        ImGui::SliderInt("BG Padding##phEffBgPad",   &settings->phEffectIconBgPadding,    0, 16);
        ImGui::SliderFloat("Icon Zoom##phEffZoom",   &settings->phEffectIconZoom,   1.0f, 4.0f, "%.2f");
        ImGui::SliderFloat("Focus U##phEffFU",       &settings->phEffectIconFocusU, 0.0f, 1.0f, "%.2f");
        ImGui::SliderFloat("Focus V##phEffFV",       &settings->phEffectIconFocusV, 0.0f, 1.0f, "%.2f");
    }

    static void TimerGroup(Settings* settings, bool listStyle)
    {
        Group("Timer");
        ImGui::Checkbox("Show Timer##phEffTimer", &settings->phShowEffectTimer);
        if (!settings->phShowEffectTimer) return;
        static const char* timerStyles[] = { "Arc", "Vertical Bar", "Background Fill" };
        if (!listStyle)
            SettingsWidgets::SegmentedPicker("Timer Style##phEffTStyle", &settings->phEffectTimerStyle, timerStyles, 3);
        ImGui::SliderInt("Timer Thickness##phEffTBW", &settings->phEffectTimerBorderWidth, 1, 6);
        ColorField("Buff Timer##phEffBuffCol",     &settings->phEffectBuffColor);
        ImGui::SameLine();
        ColorField("Debuff Timer##phEffDebuffCol", &settings->phEffectDebuffColor);
    }

    static void LabelGroup(Settings* settings, bool listStyle)
    {
        Group("Labels");
        if (!listStyle) ImGui::Checkbox("Show Effect Text##phEffText", &settings->phShowEffectText);
        if (listStyle || settings->phShowEffectText) {
            ColorField("Label Color##phEffLabelCol", &settings->phEffectLabelColor);
            if (listStyle) {
                ImGui::SameLine();
                ColorField("Debuff Border##phEffDebuffBdr", &settings->phEffectDebuffColor);
            }
            ImGui::SliderFloat("Label Scale##phEffLabelScale", &settings->phEffectLabelScale, 0.5f, 2.5f, "%.2f");
        }
    }

    static void TimeTextGroup(Settings* settings, bool listStyle)
    {
        Group("Time Text");
        ImGui::Checkbox("Show Time Text##phEffTimeText", &settings->phShowEffectTimeText);
        if (!settings->phShowEffectTimeText) return;
        ColorField("Time Text Color##phEffTimeCol", &settings->phEffectTimeTextColor);
        ImGui::SliderFloat("Time Text Scale##phEffTimeScale", &settings->phEffectTimeTextScale, 0.4f, 2.0f, "%.2f");
        if (ImGui::IsItemHovered() && listStyle)
            ImGui::SetTooltip("In List this is relative to Label Scale.");
    }

    static void MagnitudeGroup(Settings* settings, bool listStyle)
    {
        Group("Magnitude");
        ImGui::Checkbox("Show Magnitude##phEffMag", &settings->phShowEffectMagnitude);
        if (!settings->phShowEffectMagnitude) return;
        ImGui::SliderFloat("Magnitude Scale##phEffMagScale", &settings->phEffectMagnitudeScale, 0.4f, 2.0f, "%.2f");
        ImGui::SliderInt("Magnitude Offset X##phMagOffX", &settings->phEffectMagnitudeOffsetX, -80, 40);
        ImGui::SliderInt("Magnitude Offset Y##phMagOffY", &settings->phEffectMagnitudeOffsetY, -80, 40);
    }

    static void SourceBadgeGroup(Settings* settings)
    {
        Group("Source Badge");
        ImGui::Checkbox("Show Source Badge##phEffSrcBadge", &settings->phEffectShowSourceBadge);
        if (!settings->phEffectShowSourceBadge) return;
        ColorField("Badge Tint##phSrcTint", &settings->phEffectSourceBadgeTint);
        int scaleInt = static_cast<int>(settings->phEffectSourceBadgeScale * 100);
        if (ImGui::SliderInt("Badge Size##phSrcScale", &scaleInt, 10, 80, "%d%%"))
            settings->phEffectSourceBadgeScale = scaleInt / 100.0f;
        ImGui::SliderInt("Badge Offset X##phSrcOffX", &settings->phEffectSourceBadgeOffsetX, -30, 60);
        ImGui::SliderInt("Badge Offset Y##phSrcOffY", &settings->phEffectSourceBadgeOffsetY, -60, 30);
    }
    void RenderPlayerHUDEffectsSection(Settings* settings, const ImVec2& displaySize) {
        if (!settings) return;
        ImGui::Indent(10);
        ImGui::Spacing();
        ImGui::Checkbox("Enable Widget##phEffEnable", &settings->enablePlayerEffectWidget);
        ImGui::Checkbox("Use HUD Visibility Trigger##phEffHVTrigger", &settings->hvTriggerPlayerEffects);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("When enabled, the widget fades in when a new effect is applied,\nthen fades out after the HUD Visibility delay.");
        if (settings->enablePlayerEffectWidget) {
            Group("Preset Styles");
            {
                static int presetIndex = 0;
                static constexpr const char* presetNames[] = {
                    "Default", "Compact", "Floating Icons", "Timeline", "Minimal"
                };
                if (SettingsWidgets::SegmentedPicker("##phEffPreset", &presetIndex, presetNames, IM_ARRAYSIZE(presetNames)))
                    PlayerHUDEffectsPresets::ApplyPreset(*settings, static_cast<std::size_t>(presetIndex));
            }

            const bool listStyle = settings->phEffectStyle == 1;
            LayoutGroup(settings, displaySize);
            IconGroup(settings, listStyle);
            LabelGroup(settings, listStyle);
            TimeTextGroup(settings, listStyle);
            MagnitudeGroup(settings, listStyle);
            IconBackgroundGroup(settings, listStyle);
            TimerGroup(settings, listStyle);
            SourceBadgeGroup(settings);
        }
        ImGui::Spacing();
        ImGui::Unindent(10);
    }
}
