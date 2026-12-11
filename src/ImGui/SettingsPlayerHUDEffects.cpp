// STATUS: Working
// MCM menu for Player HUD Active Effects configuration.

#include "../../includes/ImGui/RendererSections.h"
#include "../../includes/Settings.h"
#include "../../includes/ImGui/PlayerHUDEffects.h"
#include "../../includes/Utils/ColorUtils.h"
#include "../../includes/PlayerHUDEffectsPresets.h"
#include "../../includes/Utils/SettingsWidgets.h"

#include <imgui.h>

#include <cmath>

namespace ImGuiRenderer::SettingsUI {

    using SettingsWidgets::PartHeader;

    static constexpr ImGuiColorEditFlags kArgb = ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview;

    static void ColorField(const char* label, std::uint32_t* argb)
    {
        ImVec4 c = ColorUtils::ArgbToVec4(*argb);
        if (ImGui::ColorEdit4(label, reinterpret_cast<float*>(&c), kArgb))
            *argb = ColorUtils::Vec4ToArgb(c);
    }

    static void PercentSlider(const char* id, float* value, int minPercent, int maxPercent, const char* format)
    {
        int percent = static_cast<int>(std::lround(*value * 100.0f));
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::SliderInt(id, &percent, minPercent, maxPercent, format))
            *value = static_cast<float>(percent) / 100.0f;
    }

    static void FullSlider(const char* id, int* value, int minValue, int maxValue, const char* format)
    {
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::SliderInt(id, value, minValue, maxValue, format);
    }

    static void GeneralPart(Settings* settings, const ImVec2& displaySize, bool listStyle)
    {
        PartHeader part{"General", "EFFGeneral", true};
        if (!part.open) return;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::SliderInt("##phEffPosX", &settings->phEffectPosX, 0, static_cast<int>(displaySize.x), "Pos X %d"))
            PlayerHUDEffects::ForceReposition();
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::SliderInt("##phEffPosY", &settings->phEffectPosY, 0, static_cast<int>(displaySize.y), "Pos Y %d"))
            PlayerHUDEffects::ForceReposition();
        ImGui::Spacing();
        ImGui::TextDisabled("Show");
        const char* iconBgTip = listStyle ? "Off keeps the default dark disc." : nullptr;
        const SettingsWidgets::CheckItem gridItems[] = {
            { "Icon BG##phEffBgEn",           &settings->phEffectIconBgEnabled, iconBgTip },
            { "Magnitude##phEffMag",          &settings->phShowEffectMagnitude },
            { "Source Badge##phEffSrcBadge",  &settings->phEffectShowSourceBadge },
            { "Text List##phEffText",         &settings->phShowEffectText, "Names, magnitude and time as a text list beside the icons." },
            { "Time Text##phEffTimeText",     &settings->phShowEffectTimeText },
            { "Timer##phEffTimer",            &settings->phShowEffectTimer },
        };
        const SettingsWidgets::CheckItem listItems[] = {
            { "Icon BG##phEffBgEn",           &settings->phEffectIconBgEnabled, iconBgTip },
            { "Magnitude##phEffMag",          &settings->phShowEffectMagnitude },
            { "Source Badge##phEffSrcBadge",  &settings->phEffectShowSourceBadge },
            { "Time Text##phEffTimeText",     &settings->phShowEffectTimeText },
            { "Timer##phEffTimer",            &settings->phShowEffectTimer },
        };
        if (listStyle)
            SettingsWidgets::CheckboxGrid(listItems, IM_ARRAYSIZE(listItems));
        else
            SettingsWidgets::CheckboxGrid(gridItems, IM_ARRAYSIZE(gridItems));

        ImGui::Spacing();
        ImGui::TextDisabled("Filter");
        ImGui::Checkbox("Hide Effects Without a Timer##phEffHideUntimed", &settings->phEffectHideUntimed);
        FullSlider("##phEffMinDur", &settings->phEffectMinDuration, 0, 60,
                   settings->phEffectMinDuration == 0 ? "Min Duration Off" : "Min Duration %d s");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Skips effects shorter than this.");
        FullSlider("##phEffMaxDur", &settings->phEffectMaxDuration, 0, 600,
                   settings->phEffectMaxDuration == 0 ? "Max Duration Off" : "Max Duration %d min");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Skips effects longer than this.");
        ImGui::Spacing();
    }

    static void LayoutPart(Settings* settings, bool listStyle)
    {
        PartHeader part{"Layout", "EFFLayout", true};
        if (!part.open) return;

        const char* styleItems[] = { "Icons", "List" };
        if (SettingsWidgets::SegmentedPicker("Style##phEffStyle", &settings->phEffectStyle, styleItems, 2))
            PlayerHUDEffects::ForceReposition();
        const char* layoutItems[] = { "Vertical", "Horizontal" };
        if (!listStyle && SettingsWidgets::SegmentedPicker("Layout##phEffDir", &settings->phEffectColumnDirection, layoutItems, 2))
            PlayerHUDEffects::ForceReposition();
        const int oldAnchor = settings->phEffectAnchor;
        const char* anchorItems[] = { "Top-Left", "Top-Right", "Bottom-Left", "Bottom-Right" };
        if (SettingsWidgets::SegmentedPicker("Anchor##phEffAnchor", &settings->phEffectAnchor, anchorItems, 4) &&
            settings->phEffectAnchor != oldAnchor)
            PlayerHUDEffects::KeepPlaceOnAnchorChange(oldAnchor);
        FullSlider("##phEffMax",    &settings->phEffectMaxIcons,     1, 32, "Max Icons %d");
        FullSlider("##phEffPerCol", &settings->phEffectMaxPerColumn, 1, 16, "Wrap After %d");
        FullSlider("##phEffVSpc",   &settings->phEffectVertSpacing,  0, 64, "Vert Spacing %d px");
        FullSlider("##phEffHSpc",   &settings->phEffectHorizSpacing, 0, 64, "Horiz Spacing %d px");
        ImGui::Spacing();
    }

    static void IconBackgroundPart(Settings* settings, bool listStyle)
    {
        PartHeader part{"Icon Background", "EFFIconBg", settings->phEffectIconBgEnabled};
        if (!part.open) return;
        ColorField("BG Color##phEffBgCol", &settings->phEffectIconBgColor);
        ImGui::SameLine();
        ColorField("Border Color##phEffBdrCol", &settings->phEffectIconBorderColor);
        if (!listStyle) {
            ImGui::SameLine();
            ImGui::Checkbox("Glow##phEffGlow", &settings->phEffectIconGlowEnabled);
        }
        FullSlider("##phEffBdrW", &settings->phEffectIconBorderWidth,  0, 6,  "Border Width %d px");
        FullSlider("##phEffBdrR", &settings->phEffectIconBorderRadius, 0, 50, "Border Radius %d%%");
        if (!listStyle) {
            FullSlider("##phEffBgPad", &settings->phEffectIconBgPadding, 0, 16, "BG Padding %d px");
            PercentSlider("##phEffZoom", &settings->phEffectIconZoom,   100, 400, "Icon Zoom %d%%");
            PercentSlider("##phEffFU",   &settings->phEffectIconFocusU, 0,   100, "Focus X %d%%");
            PercentSlider("##phEffFV",   &settings->phEffectIconFocusV, 0,   100, "Focus Y %d%%");
        }
        ImGui::Spacing();
    }

    static void IconPart(Settings* settings)
    {
        PartHeader part{"Icon", "EFFIcon", true};
        if (!part.open) return;
        FullSlider("##phEffIcon", &settings->phEffectIconSize, 16, 128, "Icon Size %d px");
        ImGui::TextDisabled("Icon Depth");
        const SettingsWidgets::CheckItem depthItems[] = {
            { "Duotone##phEffDepthDuo",  &settings->phEffectDepthDuotone },
            { "Gloss##phEffDepthGloss",  &settings->phEffectDepthGloss },
            { "Glow##phEffDepthGlow",    &settings->phEffectDepthGlow },
            { "Outline##phEffDepthOl",   &settings->phEffectDepthOutline },
            { "Shadow##phEffDepthSh",    &settings->phEffectDepthShadow },
        };
        SettingsWidgets::CheckboxGrid(depthItems, IM_ARRAYSIZE(depthItems));
        if (settings->phEffectDepthOutline) {
            const float swatchW = ImGui::GetFrameHeight();
            float olSliderW = ImGui::GetContentRegionAvail().x - swatchW - ImGui::GetStyle().ItemSpacing.x;
            ImGui::SetNextItemWidth(olSliderW < 80.0f ? 80.0f : olSliderW);
            ImGui::SliderInt("##phEffDepthOlW", &settings->phEffectDepthOutlineWidth, 1, 3, "Outline Width %d px");
        ImGui::SameLine();
            ColorField("##phEffDepthOlC", &settings->phEffectDepthOutlineColor);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Alpha sets the outline opacity.");
    }
        ImGui::Spacing();
    }

    static void TimerPart(Settings* settings, bool listStyle)
    {
        PartHeader part{"Timer", "EFFTimer", settings->phShowEffectTimer};
        if (!part.open) return;
        static const char* timerStyles[] = { "Arc", "Vertical Bar", "Background Fill" };
        if (!listStyle)
            SettingsWidgets::SegmentedPicker("Timer Style##phEffTStyle", &settings->phEffectTimerStyle, timerStyles, 3);
        FullSlider("##phEffTBW", &settings->phEffectTimerBorderWidth, 1, 6, "Thickness %d px");
        ColorField("Buff##phEffBuffCol", &settings->phEffectBuffColor);
        ImGui::SameLine();
        ColorField("Debuff##phEffDebuffCol", &settings->phEffectDebuffColor);
        if (ImGui::IsItemHovered() && listStyle)
            ImGui::SetTooltip("Also the border on debuff rows.");
        ImGui::Spacing();
    }

    static void SourceBadgePart(Settings* settings)
    {
        PartHeader part{"Source Badge", "EFFSrcBadge", settings->phEffectShowSourceBadge};
        if (!part.open) return;
        ColorField("Badge Tint##phSrcTint", &settings->phEffectSourceBadgeTint);
        PercentSlider("##phSrcScale", &settings->phEffectSourceBadgeScale, 10, 80, "Badge Size %d%%");
        FullSlider("##phSrcOffX", &settings->phEffectSourceBadgeOffsetX, -30, 60, "Offset X %d px");
        FullSlider("##phSrcOffY", &settings->phEffectSourceBadgeOffsetY, -60, 30, "Offset Y %d px");
        ImGui::Spacing();
            }

    static void MagnitudePart(Settings* settings)
    {
        PartHeader part{"Magnitude", "EFFMagnitude", settings->phShowEffectMagnitude};
        if (!part.open) return;
        PercentSlider("##phEffMagScale", &settings->phEffectMagnitudeScale, 40, 200, "Magnitude Scale %d%%");
        FullSlider("##phMagOffX", &settings->phEffectMagnitudeOffsetX, -80, 40, "Offset X %d px");
        FullSlider("##phMagOffY", &settings->phEffectMagnitudeOffsetY, -80, 40, "Offset Y %d px");
        ImGui::Spacing();
        }

    static void TimeTextPart(Settings* settings, bool listStyle)
    {
        PartHeader part{"Time Text", "EFFTimeText", settings->phShowEffectTimeText};
        if (!part.open) return;
        ColorField("Time Text Color##phEffTimeCol", &settings->phEffectTimeTextColor);
        PercentSlider("##phEffTimeScale", &settings->phEffectTimeTextScale, 40, 200, "Time Text Scale %d%%");
        if (ImGui::IsItemHovered() && listStyle)
            ImGui::SetTooltip("In List this is relative to Name Scale.");
        ImGui::Spacing();
    }

    static void NamesPart(Settings* settings, bool listStyle)
    {
        PartHeader part{"Names", "EFFNames", listStyle || settings->phShowEffectText};
        if (!part.open) return;
        ColorField("Name Color##phEffLabelCol", &settings->phEffectLabelColor);
        PercentSlider("##phEffLabelScale", &settings->phEffectLabelScale, 50, 250, "Name Scale %d%%");
        ImGui::Spacing();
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
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextDisabled("Preset Styles");
            ImGui::Spacing();
            {
                static int presetIndex = 0;
                static constexpr const char* presetNames[] = {
                    "Default", "Compact", "Floating Icons", "Timeline", "Minimal"
                };
                if (SettingsWidgets::SegmentedPicker("##phEffPreset", &presetIndex, presetNames, IM_ARRAYSIZE(presetNames))) {
                    PlayerHUDEffectsPresets::ApplyPreset(*settings, static_cast<std::size_t>(presetIndex));
                    PlayerHUDEffects::ForceReposition();
            }
            }
            ImGui::Spacing();

            const bool listStyle = settings->phEffectStyle == 1;
            GeneralPart(settings, displaySize, listStyle);
            LayoutPart(settings, listStyle);
            IconBackgroundPart(settings, listStyle);
            IconPart(settings);
            TimerPart(settings, listStyle);
            SourceBadgePart(settings);
            MagnitudePart(settings);
            TimeTextPart(settings, listStyle);
            NamesPart(settings, listStyle);
        }
        ImGui::Spacing();
        ImGui::Unindent(10);
    }
}
