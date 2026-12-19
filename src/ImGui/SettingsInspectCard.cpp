#include "../../includes/ImGui/RendererSections.h"

#include "../../includes/Settings.h"
#include "../../includes/BackgroundManager.h"
#include "../../includes/Utils/ColorUtils.h"
#include "../../includes/Utils/SettingsWidgets.h"
#include <imgui.h>

#include <cmath>

namespace ImGuiRenderer {
    void RenderBackgroundPicker(const char* popupId, int& currentIndex, BackgroundManager::Type type);
}

namespace ImGuiRenderer::SettingsUI {

    using SettingsWidgets::PartHeader;

    static void RgbField(const char* label, std::int32_t* rgb)
    {
        ImVec4 c = ColorUtils::RgbToVec4(static_cast<std::uint32_t>(*rgb));
        if (ImGui::ColorEdit3(label, &c.x, ImGuiColorEditFlags_NoInputs))
            *rgb = static_cast<std::int32_t>(ColorUtils::Vec4ToRgb(c));
    }

    static void PercentSlider(const char* id, float* value, int minPercent, int maxPercent, const char* format)
    {
        int percent = static_cast<int>(std::lround(*value * 100.0f));
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::SliderInt(id, &percent, minPercent, maxPercent, format))
            *value = static_cast<float>(percent) / 100.0f;
    }

    static void InspectingPart(Settings* settings)
    {
        PartHeader part{"Inspecting", "ICInspecting", true};
        if (!part.open) return;

        bool requireAlteration = settings->requireAlteration != 0;
        if (ImGui::Checkbox("Require Alteration##ICReqAlt", &requireAlteration))
            settings->requireAlteration = requireAlteration ? 1 : 0;
        if (requireAlteration) {
            ImGui::Indent(20);
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::SliderFloat("##ICMagickaDrain", &settings->magickaDrainPerSecond, 0.0f, 10.0f,
                               settings->magickaDrainPerSecond <= 0.0f ? "Magicka Drain Off" : "Magicka Drain %.1f per second");
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("Alteration 15 shows base stats, 25 traits, 35 resistances and Know Your Enemy, 50 the relationship, 60 gold.");
            ImGui::PopTextWrapPos();
            ImGui::Unindent(20);
        }

        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::SliderInt("##ICLookAtRange", &settings->icLookAtRange, 2000, 10000, "Look-at Range %d units");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("How far past the crosshair the Inspect key finds an actor.");

        ImGui::Spacing();
        ImGui::Checkbox("Inspect Prompt##ICShowHint", &settings->icShowInspectHint);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Shows the Inspect key over whoever you look at.");
        if (settings->icShowInspectHint) {
            const SettingsWidgets::CheckItem hintItems[] = {
                { "In Combat Too##ICHintInCombat",     &settings->icHintInCombat },
                { "Non-Hostile Too##ICHintNonHostile", &settings->icHintNonHostile },
            };
            ImGui::Indent(20);
            SettingsWidgets::CheckboxGrid(hintItems, IM_ARRAYSIZE(hintItems));
            ImGui::Unindent(20);
        }
        ImGui::Checkbox("Inspecting Marker##ICShowMarker", &settings->icShowInspectingMarker);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("A gem over the head of whoever the card shows, tinted by your relation to them.");
        ImGui::Spacing();
    }

    static void TargetLockPart(Settings* settings)
    {
        PartHeader part{"Target Lock", "ICTargetLock", true};
        if (!part.open) return;
        ImGui::Checkbox("Enable##ICTargetLock", &settings->icTargetLock);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("The Target Lock key turns you and the camera to the enemy in view. Off makes the key do nothing.\nTDM's own lock takes over while it is on.");
        if (!settings->icTargetLock) {
            ImGui::Spacing();
            return;
        }
        const SettingsWidgets::CheckItem lockItems[] = {
            { "Non-Hostile Too##ICLockNonHostile", &settings->icLockNonHostile },
            { "Lock Reticle##ICLockReticle",       &settings->icLockReticle },
            { "Hide Crosshair##ICLockCrosshair",   &settings->icLockHideCrosshair },
            { "Flick to Switch##ICLockFlick",      &settings->icLockFlickSwitch, "A quick mouse flick moves the lock to the next enemy on that side." },
        };
        SettingsWidgets::CheckboxGrid(lockItems, IM_ARRAYSIZE(lockItems));
            ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::SliderInt("##ICLockRange", &settings->icLockRange, 1000, 5000, "Lock Range %d units");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("How far away you can lock on, how far before the lock drops, and how far a flick reaches.");
        ImGui::Spacing();
        }

    static void CardPart(Settings* settings, const ImVec2& displaySize)
    {
        PartHeader part{"Card", "ICGeneral", true};
        if (!part.open) return;
        static const char* const kLayouts[] = { "Default", "Compact" };
        SettingsWidgets::SegmentedPicker("Card Layout##ICCardLayout", &settings->icCardLayout, kLayouts, 2);
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::SliderInt("##ICPosX", &settings->inspectCardPosX, -1, static_cast<int>(displaySize.x),
                         settings->inspectCardPosX < 0 ? "Pos X Center" : "Pos X %d");
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::SliderInt("##ICPosY", &settings->inspectCardPosY, -1, static_cast<int>(displaySize.y),
                         settings->inspectCardPosY < 0 ? "Pos Y Center" : "Pos Y %d");

        ImGui::Spacing();
        ImGui::TextDisabled("Show");
        const SettingsWidgets::CheckItem showItems[] = {
            { "Creature Badges##IC", &settings->icShowCreatureTypeBadges,
              "Type and trait badges like Animal, Undead, Skeleton at Alteration 25+.\nWorks without KYE2 using vanilla actor keywords." },
            { "KYE Resistances##IC", &settings->icShowKYEResists,
              "Weak and Resistant breakdown for weapon and magic types at Alteration 35+.\nHidden if Know Your Enemy 2 is not installed." },
            { "Gold##IC", &settings->icShowGold,
              "Footer with carried gold, a merchant's shop purse and the gold an enemy can drop, at Alteration 60+." },
        };
        const int showCount = settings->icCardLayout == 1 ? IM_ARRAYSIZE(showItems) : IM_ARRAYSIZE(showItems) - 1;
        SettingsWidgets::CheckboxGrid(showItems, showCount);
        ImGui::Spacing();
    }

    static void BackgroundPart(Settings* settings)
    {
        PartHeader part{"Background", "ICBackground", true};
        if (!part.open) return;
        ImGui::Checkbox("Custom BG##IC", &settings->icUseCustomBackground);
        if (settings->icUseCustomBackground) {
            ImGui::SameLine();
            RenderBackgroundPicker("ICPickerPopup", settings->icBackgroundIndex, BackgroundManager::Type::Inspectcard);
        } else {
            RgbField("Color##ICBgColor", &settings->inspectCardBgColor);
            PercentSlider("##ICBgOpacity", &settings->inspectCardBgOpacity, 0, 100, "Opacity %d%%");
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::SliderInt("##ICBgRounding", &settings->icBgRounding, 0, 20,
                             settings->icBgRounding == 0 ? "Corner Radius Square" : "Corner Radius %d px");
        }
        ImGui::Spacing();
    }

    static void TextPart(Settings* settings)
    {
        PartHeader part{"Name and Text", "ICText", true};
        if (!part.open) return;
        ImVec4 c = ColorUtils::RgbToVec4(settings->inspectCardNameColor);
        if (ImGui::ColorEdit3("Name Color##ICNameColor", &c.x, ImGuiColorEditFlags_NoInputs))
            settings->inspectCardNameColor = ColorUtils::Vec4ToRgb(c);
        PercentSlider("##ICNameScale", &settings->inspectCardFontScale, 50, 200, "Name Scale %d%%");
        PercentSlider("##ICBodyScale", &settings->icBodyFontScale, 50, 200, "Body Scale %d%%");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Level and race, relationship, bar text, armor rating, resistances.");
        ImGui::Spacing();
    }

    static void BarsPart(Settings* settings)
    {
        PartHeader part{"Bars", "ICBars", true};
        if (!part.open) return;
        RgbField("Health##ICHealth", &settings->inspectCardHealthColor);
        ImGui::SameLine();
        RgbField("Magicka##ICMagicka", &settings->inspectCardMagickaColor);
        ImGui::SameLine();
        RgbField("Stamina##ICStamina", &settings->inspectCardStaminaColor);
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::SliderInt("##ICBarWidth", &settings->inspectCardBarWidth, 150, 400, "Bar Width %d px");
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::SliderInt("##ICBarHeight", &settings->inspectCardBarHeight, 8, 30, "Bar Height %d px");
        if (settings->inspectCardBarBorderWidth > 0) {
            const float swatchW = ImGui::GetFrameHeight();
            float sliderW = ImGui::GetContentRegionAvail().x - swatchW - ImGui::GetStyle().ItemSpacing.x;
            ImGui::SetNextItemWidth(sliderW < 80.0f ? 80.0f : sliderW);
        } else {
            ImGui::SetNextItemWidth(-FLT_MIN);
        }
        ImGui::SliderInt("##ICBorderWidth", &settings->inspectCardBarBorderWidth, 0, 3,
                         settings->inspectCardBarBorderWidth == 0 ? "Border Off" : "Border Width %d px");
        if (settings->inspectCardBarBorderWidth > 0) {
            ImGui::SameLine();
            ImVec4 c = ColorUtils::RgbToVec4(settings->inspectCardBarBorderColor);
            if (ImGui::ColorEdit3("##ICBorderColor", &c.x, ImGuiColorEditFlags_NoInputs))
                settings->inspectCardBarBorderColor = ColorUtils::Vec4ToRgb(c);
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::SliderInt("##ICStatIconSize", &settings->inspectCardIconSize, 12, 64, "Stat Icon %d px");
        ImGui::Spacing();
    }

    static void ResistancesPart(Settings* settings)
    {
        PartHeader part{"Resistances", "ICResists", true};
        if (!part.open) return;
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::SliderInt("##ICResistIconSize", &settings->inspectCardResistIconSize, 12, 64, "Resist Icon %d px");
        ImGui::Spacing();
    }

    void RenderInspectCardSection(Settings* settings, const ImVec2& displaySize)
    {
        if (!settings) {
            return;
        }

        ImGui::PushStyleColor(ImGuiCol_Header,        IM_COL32(26, 45, 64, 255));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(36, 60, 84, 255));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive,  IM_COL32(46, 75, 104, 255));
        bool icOpen = ImGui::CollapsingHeader("Inspect Card HUD");
        ImGui::PopStyleColor(3);
        if (!icOpen) return;

        ImGui::Indent(10);

        ImGui::Spacing();

        ImGui::Checkbox("Enable Inspect Card##IC", &settings->icEnabled);
        ImGui::Spacing();

        if (settings->icEnabled) InspectingPart(settings);
        TargetLockPart(settings);
        if (settings->icEnabled) {
            CardPart(settings, displaySize);
        BackgroundPart(settings);
        TextPart(settings);
        BarsPart(settings);
        ResistancesPart(settings);
        }

        ImGui::Unindent(10);
    }

}
