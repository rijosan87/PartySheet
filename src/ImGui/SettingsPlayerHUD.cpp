#include "../../includes/ImGui/RendererSections.h"
#include "../../includes/Settings.h"
#include "../../includes/ImGui/PlayerHUD.h"
#include "../../includes/ImGui/FollowerHUD.h"
#include "../../includes/BackgroundManager.h"
#include "../../includes/LivePortraitsBridge.h"
#include "../../includes/ImGui/PlayerHUDEquipment.h"
#include "../../includes/ImGui/PlayerHUDResistances.h"
#include "../../includes/ImGui/PlayerHUDResources.h"
#include "../../includes/ImGui/PlayerHUDEffects.h"
#include "../../includes/ImGui/PlayerHUDSurvival.h"
#include "../../includes/ImGui/PlayerHUDSupplies.h"
#include "../../includes/ImGui/PlayerHUDEnvironment.h"
#include "../../includes/ImGui/PlayerHUDDisease.h"
#include "../../includes/ImGui/WidgetPinnedItems.h"
#include "../../includes/ImGui/WidgetCollectibles.h"
#include "../../includes/ImGui/WidgetStableMount.h"
#include "../../includes/Utils/ColorUtils.h"
#include "../../includes/Utils/SettingsWidgets.h"
#include "../../includes/Utils/HUDDraw.h"
#include "../../includes/Utils/StaticPortrait.h"
#include "../../includes/HUDVisibility.h"
#include "../../includes/PNGIIBridge.h"
#include "../../includes/PlayerHUDResistancesPresets.h"
#include "../../includes/PlayerHUDSurvivalPresets.h"
#include "../../includes/PlayerHUDDiseasePresets.h"
#include "../../includes/PlayerHUDEquipmentPresets.h"
#include "../../includes/PlayerHUDBarPresets.h"

#include <imgui.h>
#include <algorithm>
#include <cfloat>
#include <vector>

namespace ImGuiRenderer {
    void RenderBackgroundPicker(const char* popupId, int& currentIndex, BackgroundManager::Type type);
}

namespace ImGuiRenderer::SettingsUI {

    static void DrawPositionSlider(const char* id, std::int32_t& value, int minimum, int maximum, const char* format) {
        const float buttonSize = ImGui::GetFrameHeight();
        const float gap = ImGui::GetStyle().ItemSpacing.x;
        ImGui::SetNextItemWidth((std::max)(1.0f, ImGui::GetContentRegionAvail().x - 2.0f * (buttonSize + gap)));
        ImGui::SliderInt(id, &value, minimum, maximum, format);
        ImGui::PushID(id);
        ImGui::SameLine();
        if (ImGui::Button("-", ImVec2(buttonSize, buttonSize)))
            value = std::clamp(value > minimum ? value - 1 : minimum, minimum, maximum);
        ImGui::SameLine();
        if (ImGui::Button("+", ImVec2(buttonSize, buttonSize)))
            value = std::clamp(value < maximum ? value + 1 : maximum, minimum, maximum);
        ImGui::PopID();
    }
    using SettingsWidgets::PartHeader;

    [[maybe_unused]] static void PushInnerHeader() {
        ImGui::PushStyleColor(ImGuiCol_Header,        IM_COL32(28, 42, 64, 255));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(38, 58, 86, 255));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive,  IM_COL32(50, 76, 110, 255));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    }

    [[maybe_unused]] static void PopInnerHeader() {
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar();
    }

    static const char* kPlayerHUDLabels[] = {
        "Player Stats", "Equipment", "Resistances",
        "Resources",    "Needs",     "Supplies",
        "Environment",  "Disease",   "Active Effects",
    };

    static const ImVec4 kGroupHues[] = {
        ImVec4(50, 170, 100, 0), ImVec4(79, 163, 160, 0), ImVec4(217, 138, 61, 0), ImVec4(154, 127, 200, 0),
    };
    static const int kPlayerHUDGroup[] = { 0, 0, 0, 1, 2, 2, 2, 3, 3 };

    static ImU32 GroupTint(int sel, float brightness, float towardNavy) {
        const ImVec4& h = kGroupHues[kPlayerHUDGroup[sel]];
        const float navy[] = { 24.0f, 36.0f, 56.0f };
        const float r = h.x * brightness + (navy[0] - h.x * brightness) * towardNavy;
        const float g = h.y * brightness + (navy[1] - h.y * brightness) * towardNavy;
        const float b = h.z * brightness + (navy[2] - h.z * brightness) * towardNavy;
        return IM_COL32(static_cast<int>(r), static_cast<int>(g), static_cast<int>(b), 255);
    }

    static ImU32 GroupAccent(int sel) {
        const ImVec4& h = kGroupHues[kPlayerHUDGroup[sel]];
        return IM_COL32(static_cast<int>(h.x + (255 - h.x) * 0.15f), static_cast<int>(h.y + (255 - h.y) * 0.15f),
                        static_cast<int>(h.z + (255 - h.z) * 0.15f), 255);
    }

    static void DrawPlayerHUDSectionHeading(int sel) {
        if (sel < 0 || sel >= IM_ARRAYSIZE(kPlayerHUDLabels)) return;

        ImDrawList* dl  = ImGui::GetWindowDrawList();
        const ImVec2 p0 = ImGui::GetCursorScreenPos();
        const float  w  = ImGui::GetContentRegionAvail().x;
        const float  padX = 8.0f, padY = 5.0f;
        const float  th = ImGui::GetTextLineHeight() + padY * 2.0f;

        dl->AddRectFilled(p0, ImVec2(p0.x + w, p0.y + th), GroupTint(sel, 0.42f, 0.25f), 3.0f);
        dl->AddRectFilled(p0, ImVec2(p0.x + 3.0f, p0.y + th), GroupAccent(sel), 3.0f);
        dl->AddText(ImVec2(p0.x + padX, p0.y + padY), IM_COL32(220, 232, 248, 255), kPlayerHUDLabels[sel]);

        ImGui::Dummy(ImVec2(w, th));
        ImGui::Spacing();
    }

    static int DrawPlayerHUDGrid(int& sel) {
        const char** kLabels = kPlayerHUDLabels;
        constexpr int kCount = IM_ARRAYSIZE(kPlayerHUDLabels);
        constexpr int kPerRow  = 3;

        const float avail   = ImGui::GetContentRegionAvail().x;
        const float gap     = 6.0f;
        const float cardW   = (avail - gap * (kPerRow - 1)) / kPerRow;
        const float cardH   = 34.0f;

        // Grid labels also occur in other HUD sections; keep their IDs local to the picker.
        ImGui::PushID("PlayerHUDGrid");
        for (int i = 0; i < kCount; ++i) {
            if (i % kPerRow != 0) ImGui::SameLine(0.0f, gap);

            const bool active = (sel == i);
            ImGui::PushStyleColor(ImGuiCol_Button,        active ? GroupTint(i, 0.55f, 0.15f) : GroupTint(i, 0.30f, 0.35f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? GroupTint(i, 0.62f, 0.12f) : GroupTint(i, 0.40f, 0.28f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,  GroupTint(i, 0.65f, 0.10f));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);

            if (ImGui::Button(kLabels[i], ImVec2(cardW, cardH)))
                sel = active ? -1 : i;

            ImGui::PopStyleVar();
            ImGui::PopStyleColor(3);
        }
        ImGui::PopID();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        return sel;
    }

    static void DrawSurvivalSharedStyle(Settings* settings) {
        PartHeader part{"Shared Style", "SURVShared", true};
        if (!part.open) return;
        static constexpr ImGuiColorEditFlags kArgb = ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview;
        ImVec4 c;
        ImGui::TextDisabled("Changes Needs, Supplies and Environment.");
        ImGui::Spacing();

        ImGui::TextDisabled("Text");
        c = ColorUtils::ArgbToVec4(settings->phSurvivalLabelColor);
        if (ImGui::ColorEdit4("Label##phSurvLabel", reinterpret_cast<float*>(&c), kArgb))
            settings->phSurvivalLabelColor = ColorUtils::Vec4ToArgb(c);
        {
            int labelScaleInt = static_cast<int>(settings->phSurvivalLabelScale * 100);
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::SliderInt("##phSurvLabelScale", &labelScaleInt, 40, 200, "Label Scale %d%%, Needs and Environment"))
                settings->phSurvivalLabelScale = static_cast<float>(labelScaleInt) / 100.0f;
        }
        ImGui::TextDisabled("Text Depth");
        const SettingsWidgets::CheckItem textItems[] = {
            { "Duotone##phSurvTxDuo", &settings->phSurvivalTextDuotone },
            { "Outline##phSurvTxOl",  &settings->phSurvivalTextOutline },
            { "Shadow##phSurvTxSh",   &settings->phSurvivalTextShadow },
        };
        SettingsWidgets::CheckboxGrid(textItems, IM_ARRAYSIZE(textItems));
        if (settings->phSurvivalTextOutline) {
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::SliderInt("##phSurvTxOlOp", &settings->phSurvivalTextOutlineOpacity, 0, 255, "Outline Opacity %d");
        }

        ImGui::Spacing();
        ImGui::TextDisabled("Icon Depth");
        const SettingsWidgets::CheckItem iconItems[] = {
            { "Duotone##phSurvIconDuo",  &settings->phSurvivalIconDuotone },
            { "Gloss##phSurvIconGloss",  &settings->phSurvivalIconGloss },
            { "Glow##phSurvIconGlow",    &settings->phSurvivalIconGlow },
            { "Outline##phSurvIconOl",   &settings->phSurvivalIconOutline },
            { "Shadow##phSurvIconSh",    &settings->phSurvivalIconShadow },
        };
        SettingsWidgets::CheckboxGrid(iconItems, IM_ARRAYSIZE(iconItems));
        if (settings->phSurvivalIconOutline) {
            const float swatchW = ImGui::GetFrameHeight();
            float olSliderW = ImGui::GetContentRegionAvail().x - swatchW - ImGui::GetStyle().ItemSpacing.x;
            ImGui::SetNextItemWidth(olSliderW < 80.0f ? 80.0f : olSliderW);
            ImGui::SliderInt("##phSurvIconOlW", &settings->phSurvivalIconOutlineWidth, 1, 3, "Outline Width %d px");
            ImGui::SameLine();
            c = ColorUtils::ArgbToVec4(settings->phSurvivalIconOutlineColor);
            if (ImGui::ColorEdit4("##phSurvIconOlC", reinterpret_cast<float*>(&c), kArgb))
                settings->phSurvivalIconOutlineColor = ColorUtils::Vec4ToArgb(c);
        }

        ImGui::Spacing();
        ImGui::TextDisabled("Alarm");
        c = ColorUtils::ArgbToVec4(settings->phSurvivalAlarmColor);
        if (ImGui::ColorEdit4("Final Stage##phSurvAlarm", reinterpret_cast<float*>(&c), kArgb))
            settings->phSurvivalAlarmColor = ColorUtils::Vec4ToArgb(c);
        ImGui::SameLine();
        ImGui::Checkbox("Alarm Pulse##phSurvAlarmPulse", &settings->phSurvivalAlarmPulse);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Needs and Supplies only.");
        ImGui::Spacing();
    }

    void RenderPlayerHUDSection(Settings* settings, const ImVec2& displaySize) {
        if (!settings) return;

        ImGui::PushStyleColor(ImGuiCol_Header,        IM_COL32(18, 28, 46, 255));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(26, 42, 64, 255));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive,  IM_COL32(36, 58, 84, 255));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
        bool open = ImGui::CollapsingHeader("Player HUD");
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar();
        if (!open) return;

        ImGui::Indent(10);
        ImGui::Spacing();

        if (ImGui::Checkbox("Enable Player HUD", &settings->enablePlayerHud))
            settings->SaveWidgetEnables();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        static int s_phSel = -1;
        DrawPlayerHUDGrid(s_phSel);
        DrawPlayerHUDSectionHeading(s_phSel);

        bool statusOpen = (s_phSel == 0);

        if (statusOpen) {
            ImGui::Indent(10);
            ImGui::Spacing();

            if (ImGui::Checkbox("Enable Player Status##phStatusEnable", &settings->enablePlayerStatusWidget))
                settings->SaveWidgetEnables();

            ImGui::Spacing();
            ImGui::TextDisabled("Preset Styles");
            ImGui::Spacing();
            {
                static int presetIndex = 0;
                static constexpr const char* presetNames[] = {
                    "Animated Portrait", "Custom Bars", "Scaled Bars", "Level Emblem", "No Portrait", "Halo", "Curved Status", "Diamond Frame"
                };
                // Combo reads every advertised label when opened; keep both arrays in sync.
                static_assert(IM_ARRAYSIZE(presetNames) == PlayerHUDBarPresets::kPresets.size());
                static bool loggedPresetCounts = false;
                if (!loggedPresetCounts) {
                    logger::debug("[PlayerHUDPreset] labels={}, presets={}", IM_ARRAYSIZE(presetNames), PlayerHUDBarPresets::kPresets.size());
                    loggedPresetCounts = true;
                }
                if (SettingsWidgets::SegmentedPicker("##phStatusPreset", &presetIndex, presetNames, IM_ARRAYSIZE(presetNames)))
                    PlayerHUDBarPresets::ApplyPreset(*settings, static_cast<std::size_t>(presetIndex));
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            static constexpr ImGuiColorEditFlags kPHArgb = ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview;

            const bool showAnyBar = settings->phShowHealth || settings->phShowMagicka || settings->phShowStamina;
            const bool xpAsBar = (settings->phXPAsBar || (settings->phShowXP && !settings->phShowPortrait));
            const bool showAnnotations = settings->phShowBarText || settings->phShowRegenPip || settings->phShowFortify;

            if (PartHeader part{"General", "PHGeneral", true}; part.open) {
                const char* modeItems[] = { "Always", "Combat Only" };

                if (settings->playerHudMode < 1) settings->playerHudMode = 1;
                int modeIndex = settings->playerHudMode - 1;
                if (SettingsWidgets::SegmentedPicker("HUD Mode##phMode", &modeIndex, modeItems, 2))
                    settings->playerHudMode = modeIndex + 1;

                if (settings->playerHudMode == 2) {
                    ImGui::SliderInt("Fade Delay (s)##phFade", &settings->phFadeDelay, 0, 10);
                }

                if (ImGui::SliderInt("Pos X##phPosX", &settings->phPosX, 0, static_cast<int>(displaySize.x)))
                    PlayerHUD::ForceReposition();
                if (ImGui::SliderInt("Pos Y##phPosY", &settings->phPosY, 0, static_cast<int>(displaySize.y)))
                    PlayerHUD::ForceReposition();

                ImGui::Checkbox("Dynamic Bars##phDynamic", &settings->phDynamicBars);
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("HUD Visibility Trigger.\nFades HP/MP/SP bars when full + idle and you are not battle-ready.");

                if (settings->phDynamicBars) {
                    ImGui::Indent(20);
                    ImGui::Checkbox("Keep Portrait Visible##phPortAlways", &settings->phPortraitAlwaysVisible);
                    ImGui::Unindent(20);
                }

                ImGui::Spacing();
                ImGui::TextDisabled("Portrait");
                const SettingsWidgets::CheckItem portraitItems[] = {
                    { "Halo##phHalo", &settings->phHaloEnable },
                    { "Level Badge##phLvlBadge", &settings->phLevelBadgeOnPortrait },
                    { "Name##phName", &settings->phShowName },
                    { "Portrait##phShowPort", &settings->phShowPortrait },
                };
                SettingsWidgets::CheckboxGrid(portraitItems, IM_ARRAYSIZE(portraitItems));

                ImGui::TextDisabled("Bars");
                const SettingsWidgets::CheckItem barItems[] = {
                    { "Health##phHP", &settings->phShowHealth },
                    { "Magicka##phMP", &settings->phShowMagicka },
                    { "Stamina##phSP", &settings->phShowStamina },
                };
                SettingsWidgets::CheckboxGrid(barItems, IM_ARRAYSIZE(barItems));

                ImGui::TextDisabled("On Bars");
                const SettingsWidgets::CheckItem onBarItems[] = {
                    { "Bar Icons##phBarIcons", &settings->phShowBarIcons,
                      "Show a health/magicka/stamina icon left of each bar.\nWith the Portrait on, raise Column Spacing to make room." },
                    { "Bar Text##phBarText", &settings->phShowBarText },
                    { "Effect Badges##phFxBadges", &settings->phShowEffectBadges,
                      "One badge per source changing the bar's max: gear, potions, blessings, diseases, needs.\nThe same source twice shows once with a count." },
                    { "Regen Pip##phRegenPip", &settings->phShowRegenPip },
                    { "Stat Bonus##phShowFortify", &settings->phShowFortify },
                };
                SettingsWidgets::CheckboxGrid(onBarItems, IM_ARRAYSIZE(onBarItems));

                ImGui::TextDisabled("XP");
                const SettingsWidgets::CheckItem xpItems[] = {
                    { "Level Ribbon##phLevelRibbon", &settings->phLevelRibbon, "Level number at the end of the XP bar." },
                    { "XP Bar##phXPAsBar", &settings->phXPAsBar },
                    { "XP Ring##phXP", &settings->phShowXP,
                      "XP ring and percent badge on the portrait.\nShows as a bar when the Portrait is hidden." },
                };
                SettingsWidgets::CheckboxGrid(xpItems, IM_ARRAYSIZE(xpItems));
                }

            if (PartHeader part{"Portrait", "PHPortrait", settings->phShowPortrait}; part.open) {
                enum class PortraitStyle { Images, Emblem, Live, Static };
                const bool lpAvailable = LivePortraitsBridge::Available();
                PortraitStyle style = settings->phPortraitMode == 1  ? PortraitStyle::Emblem
                                       : (settings->phPortraitLive && lpAvailable) ? PortraitStyle::Live
                                       : settings->phPortraitStatic      ? PortraitStyle::Static
                                                                          : PortraitStyle::Images;
                std::vector<PortraitStyle> shown = { PortraitStyle::Images, PortraitStyle::Emblem };
                std::vector<const char*> labels = { "Images", "Level Emblem" };
                if (lpAvailable) { shown.push_back(PortraitStyle::Live); labels.push_back("Live Portrait"); }
                shown.push_back(PortraitStyle::Static);
                labels.push_back("Snapshot");
                int styleInt = static_cast<int>(std::find(shown.begin(), shown.end(), style) - shown.begin());
                if (SettingsWidgets::SegmentedPicker("Portrait Style##phPortraitStyle", &styleInt, labels.data(), static_cast<int>(labels.size()))) {
                    settings->phPortraitLive = false;
                    settings->phPortraitStatic = false;
                    switch (shown[styleInt]) {
                    case PortraitStyle::Images:
                        settings->phPortraitMode = 0;
                        break;
                    case PortraitStyle::Emblem:
                        settings->phPortraitMode = 1;
                        break;
                    case PortraitStyle::Live:
                        settings->phPortraitMode = 0;
                        settings->phPortraitAnimEnabled = false;
                        settings->phPortraitIndex = 0;
                        settings->phPortraitLive = true;
                        break;
                    case PortraitStyle::Static:
                        settings->phPortraitMode = 0;
                        settings->phPortraitAnimEnabled = false;
                        settings->phPortraitIndex = 0;
                        settings->phPortraitStatic = true;
                        break;
                    }
                    style = shown[styleInt];
                }

                ImGui::Indent(20.0f);
                if (style == PortraitStyle::Images) {
                    const int before = settings->phPortraitIndex;
                    ImGuiRenderer::RenderBackgroundPicker("PHPortraitPicker", settings->phPortraitIndex, BackgroundManager::Type::PlayerPortrait);
                    if (settings->phPortraitIndex != before && settings->phPortraitIndex > 0) settings->phPortraitAnimEnabled = false;
                } else if (style == PortraitStyle::Static) {
                    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.62f, 0.42f, 0.12f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.76f, 0.52f, 0.16f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.86f, 0.60f, 0.20f, 1.0f));
                    if (ImGui::Button("Retake##phPortraitRetake"))
                        StaticPortrait::RetakePlayerNow();
                    ImGui::PopStyleColor(3);
                    ImGui::SliderInt("Snapshot Color Boost##ph", &settings->spSnapshotBoost, 0, 100, "%d%%");
                } else if (style == PortraitStyle::Emblem) {
                    ImVec4 c = ColorUtils::ArgbToVec4(settings->phEmblemFillColor);
                    if (ImGui::ColorEdit4("Emblem Color##phEmblemFillColor", reinterpret_cast<float*>(&c), kPHArgb))
                        settings->phEmblemFillColor = ColorUtils::Vec4ToArgb(c);
                }
                ImGui::Unindent(20.0f);
                if (style != PortraitStyle::Emblem)
                    PortraitFramingSliders("ph", &settings->phPortraitZoom, &settings->phPortraitFocusU, &settings->phPortraitFocusV);

                const char* portraitShapes[] = { "Square", "Circle", "Diamond" };
                SettingsWidgets::SegmentedPicker("Portrait Shape##phPortraitShape", &settings->phPortraitShape, portraitShapes, 3);

                ImGui::Checkbox("Hit Shake##phHitShake", &settings->phPortraitHitShake);
                ImGui::SameLine();
                ImGui::Checkbox("Hit Flash/Pulse##phHitFlash", &settings->phPortraitHitFlash);

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextDisabled("Size / Border");
                ImGui::Spacing();

                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::SliderInt("##phPortraitSize", &settings->phPortraitSize, 32, 256, "Portrait Size %d");
                DrawPositionSlider("##phPortraitOffsetX", settings->phPortraitOffsetX, -3840, 3840, "Portrait X %d px");
                DrawPositionSlider("##phPortraitOffsetY", settings->phPortraitOffsetY, -2160, 2160, "Portrait Y %d px");
                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::SliderInt("##phColSpacing", &settings->phPortraitColumnSpacing, 0, 120, "Column Spacing %d px");
                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::SliderInt("##phBorderW", &settings->phPortraitBorderWidth, 0, 10, "Border / XP Ring Width %d");
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Thickness of the portrait border. When XP is shown, this same\nborder becomes the XP progress ring around the portrait.");
                if (settings->phPortraitBorderWidth > 0) {
                    ImVec4 c = ColorUtils::ArgbToVec4(settings->phPortraitBorderColor);
                    if (ImGui::ColorEdit4("Border##phBorderCol", reinterpret_cast<float*>(&c), kPHArgb))
                        settings->phPortraitBorderColor = ColorUtils::Vec4ToArgb(c);
                    bool radiusEligible = (settings->phPortraitShape == 0);
                    if (!radiusEligible) ImGui::BeginDisabled();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    int radiusInt = static_cast<int>(settings->phPortraitBorderRadius * 100);
                    if (ImGui::SliderInt("##phBorderR", &radiusInt, 0, 100, "Border Radius %d%%"))
                        settings->phPortraitBorderRadius = static_cast<float>(radiusInt) / 100.0f;
                    if (!radiusEligible) ImGui::EndDisabled();
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextDisabled("Frame");
                ImGui::Spacing();
                ImGui::Checkbox("Portrait Frame##phFrameEnable", &settings->phPortraitFrameEnabled);
                if (settings->phPortraitFrameEnabled) {
                    ImGui::SameLine();
                    ImGuiRenderer::RenderBackgroundPicker("PHFramePicker", settings->phPortraitFrameIndex, BackgroundManager::Type::PortraitFrame);
                    ImGui::SameLine();

                ImGui::SetNextItemWidth(-FLT_MIN);
                    int frameScaleInt = static_cast<int>(settings->phPortraitFrameScale * 100);
                    if (ImGui::SliderInt("##phFrameScale", &frameScaleInt, 50, 200, "Frame Scale %d%%"))
                        settings->phPortraitFrameScale = static_cast<float>(frameScaleInt) / 100.0f;
                    DrawPositionSlider("##phFrameOffsetX", settings->phPortraitFrameOffsetX, -500, 500, "Frame X %d px");
                    DrawPositionSlider("##phFrameOffsetY", settings->phPortraitFrameOffsetY, -500, 500, "Frame Y %d px");
                }
            }

            if (PartHeader part{"Halo", "PHHalo", settings->phHaloEnable}; part.open) {
                ImGui::SliderInt("Health Share##phHaloHealthShare", &settings->phHaloHealthShare, 50, 90, "%d%%");
                ImGui::SliderInt("Thickness##phHaloThickness", &settings->phHaloThickness, 0, 12,
                                 settings->phHaloThickness == 0 ? "Auto" : "%d px");
                ImGui::SliderInt("Segment Gap##phHaloGap", &settings->phHaloGap, 0, 10, "%d deg");
                ImGui::SliderInt("Ring Offset##phHaloOffset", &settings->phHaloOffset, 0, 12, "%d px");
            }

            bool overrideStyle = settings->phHealthBarStyleIndex > 0 ||
                                 settings->phMagickaBarStyleIndex > 0 ||
                                 settings->phStaminaBarStyleIndex > 0;
            if (PartHeader part{"Bars", "PHBars", showAnyBar}; part.open) {
                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::SliderInt("##phBarW", &settings->phBarWidth, 60, 600, "Bar Width %d");
                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::SliderInt("##phBarSpacing", &settings->phBarSpacing, -12, 20, "Bar Spacing %d px");
                ImGui::Checkbox("Scale Bar Width to Stat##phScaledW", &settings->phScaledBarWidth);
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Bar width scales with each stat's max value.\nThe largest stat gets the full Bar Width; others shrink proportionally.\nMinimum width is 170px, capped by Bar Width, so text and regen pip stay readable.");

                auto DrawIndividualWidth = [&](const char* label, const char* id, std::int32_t& width) {
                    ImGui::BeginDisabled(settings->phScaledBarWidth);
                    int displayWidth = width > 0 ? std::clamp(width, 100, 600) : 99;
                    char format[64];
                    snprintf(format, sizeof(format), width == 0 ? "%s Shared" : "%s %%d px", label);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt(id, &displayWidth, 99, 600, format))
                        width = displayWidth <= 99 ? 0 : std::clamp(displayWidth, 100, 600);
                    ImGui::EndDisabled();
                };
                struct BarRow {
                    const char* name; bool shown;
                    const char* pickerId; std::int32_t& styleIndex;
                    const char* widthLabel; const char* widthId; std::int32_t& width;
                    const char* heightId; const char* heightFormat; std::int32_t& height;
                    const char* colorId; std::int32_t& color;
                    const char* xId; std::int32_t& offsetX; const char* yId; std::int32_t& offsetY;
                };
                BarRow rows[] = {
                    { "Health", settings->phShowHealth, "PHHealthBarStylePicker", settings->phHealthBarStyleIndex,
                      "Health Width", "##phHealthBarWidth", settings->phHealthBarWidth,
                      "##phBarH", "Health Bar Height %d", settings->phBarHeight, "##phHCol", settings->phHealthColor,
                      "##phHpOffX", settings->phHpOffsetX, "##phHpOffY", settings->phHpOffsetY },
                    { "Magicka", settings->phShowMagicka, "PHMagickaBarStylePicker", settings->phMagickaBarStyleIndex,
                      "Magicka Width", "##phMagickaBarWidth", settings->phMagickaBarWidth,
                      "##phBarHMp", "Magicka Bar Height %d", settings->phMagickaBarHeight, "##phMCol", settings->phMagickaColor,
                      "##phMpOffX", settings->phMpOffsetX, "##phMpOffY", settings->phMpOffsetY },
                    { "Stamina", settings->phShowStamina, "PHStaminaBarStylePicker", settings->phStaminaBarStyleIndex,
                      "Stamina Width", "##phStaminaBarWidth", settings->phStaminaBarWidth,
                      "##phBarHSp", "Stamina Bar Height %d", settings->phStaminaBarHeight, "##phSCol", settings->phStaminaColor,
                      "##phSpOffX", settings->phSpOffsetX, "##phSpOffY", settings->phSpOffsetY },
                };
                for (auto& row : rows) {
                    if (!row.shown) continue;
                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::TextDisabled("%s", row.name);
                    ImGui::Spacing();
                    if (settings->phBarStyleEnabled && overrideStyle) {
                        int selection = row.styleIndex > 0 ? row.styleIndex : std::max(1, settings->phBarStyleIndex);
                        const int previous = selection;
                        ImGuiRenderer::RenderBackgroundPicker(row.pickerId, selection, BackgroundManager::Type::BarStyle);
                        if (selection != previous) row.styleIndex = selection;
                    }
                    DrawIndividualWidth(row.widthLabel, row.widthId, row.width);
                    ImVec4 c = ColorUtils::ArgbToVec4(row.color);
                    ImGui::SetNextItemWidth(-40.0f);
                    ImGui::SliderInt(row.heightId, &row.height, 4, 600, row.heightFormat);
                    ImGui::SameLine();
                    if (ImGui::ColorEdit4(row.colorId, reinterpret_cast<float*>(&c), kPHArgb))
                        row.color = ColorUtils::Vec4ToArgb(c);
                    DrawPositionSlider(row.xId, row.offsetX, -3840, 3840, "Bar X %d px");
                    DrawPositionSlider(row.yId, row.offsetY, -2160, 2160, "Bar Y %d px");
                }

                ImGui::Spacing();
                if (ImGui::SmallButton("Reset Bar Positions##phResetOffsets")) {
                    settings->phHpOffsetX = settings->phHpOffsetY = 0;
                    settings->phMpOffsetX = settings->phMpOffsetY = 0;
                    settings->phSpOffsetX = settings->phSpOffsetY = 0;
                    settings->phXPBarOffsetX = settings->phXPBarOffsetY = 0;
                }
            }

            if (PartHeader part{"Bar Look", "PHBarLook", showAnyBar}; part.open) {
                ImGui::Checkbox("Custom Bar Style##phBarStyleEnable", &settings->phBarStyleEnabled);
                if (settings->phBarStyleEnabled) {
                    ImGui::SameLine();
                    ImGuiRenderer::RenderBackgroundPicker("PHBarStylePicker", settings->phBarStyleIndex, BackgroundManager::Type::BarStyle);
                    ImGui::Indent(20);
                    if (ImGui::Checkbox("Override##phIndividualBarStyles", &overrideStyle)) {
                        const int selection = overrideStyle ? std::max(1, settings->phBarStyleIndex) : 0;
                        settings->phHealthBarStyleIndex = selection;
                        settings->phMagickaBarStyleIndex = selection;
                        settings->phStaminaBarStyleIndex = selection;
                    }
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("Pick a style per bar, the pickers show in the Bars header.");
                    ImGui::Unindent(20);
                }

                if (!settings->phBarStyleEnabled) {
                    static const char* visualStyles[]   = { "Flat", "Gradient", "Glass", "Segmented" };
                    static const char* rightEndStyles[] = { "Normal", "Slant Forward", "Slant Back", "Arrow", "Diamond" };
                    static const char* leftEndStyles[]  = { "Normal", "Slant Forward", "Slant Back", "Arrow", "Diamond" };
                    ImGui::Spacing();
                    ImGui::Text("Build Your Own Bar");
                    ImGui::Spacing();

                    SettingsWidgets::SegmentedPicker("Fill Style##phVisualStyle", &settings->phBarVisualStyle, visualStyles, 4);
                    if (settings->phBarVisualStyle == 3) {
                        ImGui::SliderInt("Points per Segment##phBarSegPts", &settings->phBarSegmentPoints, 25, 500);
                        if (ImGui::IsItemHovered())
                            ImGui::SetTooltip("Stat points per segment cell; segment count = max stat / this value");
                        ImGui::SliderInt("Segment Gap##phBarSegGap", &settings->phBarSegmentGap, 0, 10);
                    }
                    ImGui::SliderFloat("Radius##phBars", &settings->phBarCornerRadius, 0.0f, 15.0f, "%.1f");

                    ImGui::Spacing();
                    ImGui::TextDisabled("Depth & Light");
                    ImGui::Checkbox("Track##phBars", &settings->phBarTrack);
                    ImGui::SameLine();
                    ImGui::Checkbox("Depth##phBars", &settings->phBarDepthShading);
                    ImGui::SameLine();
                    ImGui::Checkbox("Edge Light##phBars", &settings->phBarEdgeLight);
                    ImGui::SameLine();
                    ImGui::Checkbox("Tip##phBars", &settings->phBarTip);
                    ImGui::SameLine();
                    ImGui::Checkbox("Glow Effect##phBars", &settings->phBarGlow);

                    ImGui::Spacing();
                    ImGui::TextDisabled("Borders");
                    ImGui::SliderInt("Outer Width##phBarOB", &settings->phBarOuterBorderWidth, 0, 6);
                    {
                        ImVec4 c = ColorUtils::ArgbToVec4(settings->phBarOuterBorderColor);
                        if (ImGui::ColorEdit4("Outer Color##phBarOBC", reinterpret_cast<float*>(&c), kPHArgb))
                            settings->phBarOuterBorderColor = ColorUtils::Vec4ToArgb(c);
                    }
                    ImGui::SliderInt("Inner Width##phBarIB", &settings->phBarInnerBorderWidth, 0, 6);
                    {
                        ImVec4 c = ColorUtils::ArgbToVec4(settings->phBarInnerBorderColor);
                        if (ImGui::ColorEdit4("Inner Color##phBarIBC", reinterpret_cast<float*>(&c), kPHArgb))
                            settings->phBarInnerBorderColor = ColorUtils::Vec4ToArgb(c);
                    }

                    SettingsWidgets::SegmentedPicker("Right End##phBars", &settings->phBarEndStyle, rightEndStyles, 5);
                    SettingsWidgets::SegmentedPicker("Left End##phBars", &settings->phBarEndStyleLeft, leftEndStyles, 5);
                }

                ImGui::Spacing();
                ImGui::TextDisabled("Motion");
                if (!settings->phBarStyleEnabled) {
                    ImGui::Checkbox("Smooth Drain##phBars", &settings->phBarSmoothDrain);
                    ImGui::SameLine();
                }
                ImGui::Checkbox("Damage Ghost##phGhost", &settings->phDamageGhost);
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("When you take damage, a pale segment lingers at the pre-hit HP value,\nthen drains down to the new value (vanilla-style hit feedback).");
                ImGui::SameLine();
                {
                    ImVec4 c = ColorUtils::ArgbToVec4(settings->phBarPulseColor);
                    if (ImGui::ColorEdit4("Empty Flash##phBarPulseCol", reinterpret_cast<float*>(&c), kPHArgb))
                        settings->phBarPulseColor = ColorUtils::Vec4ToArgb(c);
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("Warning flash color when Magicka/Stamina hits empty.\nAlpha = flash strength, 0 = disable the flash.");
                }
            }

            const bool xpRingShown = settings->phShowXP && settings->phShowPortrait;
            const char* xpTitle = xpRingShown && xpAsBar ? "XP Ring and Bar" : xpRingShown ? "XP Ring" : xpAsBar ? "XP Bar" : "XP";
            if (PartHeader part{xpTitle, "PHXP", xpRingShown || xpAsBar}; part.open) {
                ImVec4 c = ColorUtils::ArgbToVec4(settings->phXPColor);
                if (ImGui::ColorEdit4("XP Color##phXCol", reinterpret_cast<float*>(&c), kPHArgb))
                    settings->phXPColor = ColorUtils::Vec4ToArgb(c);
                if (xpAsBar) {
                    if (settings->phLevelRibbon) {
                        ImGui::SameLine();
                        ImVec4 rc = ColorUtils::ArgbToVec4(settings->phLevelRibbonColor);
                        if (ImGui::ColorEdit4("Level Ribbon Color##phLevelRibbonColor", reinterpret_cast<float*>(&rc), kPHArgb))
                            settings->phLevelRibbonColor = ColorUtils::Vec4ToArgb(rc);
                    }
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phXPBarWidth", &settings->phXPBarWidth, 0, 1000, "XP Bar Width %d px");
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("0 = match the stat bar width");
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phBarHXP", &settings->phXPBarHeight, 4, 50, "XP Bar Height %d");
                    DrawPositionSlider("##phXPBarOffX", settings->phXPBarOffsetX, -3840, 3840, "XP Bar X %d px");
                    DrawPositionSlider("##phXPBarOffY", settings->phXPBarOffsetY, -2160, 2160, "XP Bar Y %d px");
                }
                if (xpRingShown) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phXPRingWidth", &settings->phPortraitBorderWidth, 0, 10, "Ring Width %d (also Border)");
                    if (settings->phPortraitBorderWidth == 0)
                        ImGui::TextDisabled("Ring hidden, raise Ring Width to show it.");
                }
            }

            const bool showLevelBadge = settings->phLevelBadgeOnPortrait;
            const bool showXPBadge = settings->phShowXP && settings->phShowPortrait;
            if (PartHeader part{"Level and XP Badges", "PHBadges", showLevelBadge || showXPBadge}; part.open) {
                    {
                        ImVec4 c = ColorUtils::ArgbToVec4(settings->phBadgeBgColor);
                        if (ImGui::ColorEdit4("Background##phBadgeBg", reinterpret_cast<float*>(&c), kPHArgb))
                            settings->phBadgeBgColor = ColorUtils::Vec4ToArgb(c);
                    }
                ImGui::SameLine();
                    {
                        ImVec4 c = ColorUtils::ArgbToVec4(settings->phBadgeFontColor);
                        if (ImGui::ColorEdit4("Text##phBadgeText", reinterpret_cast<float*>(&c), kPHArgb))
                            settings->phBadgeFontColor = ColorUtils::Vec4ToArgb(c);
                    }
                ImGui::SameLine();
                    {
                        ImVec4 c = ColorUtils::ArgbToVec4(settings->phBadgeBorderColor);
                        if (ImGui::ColorEdit4("Border##phBadgeBorder", reinterpret_cast<float*>(&c), kPHArgb))
                            settings->phBadgeBorderColor = ColorUtils::Vec4ToArgb(c);
                    }
                    int badgeFontScaleInt = static_cast<int>(settings->phBadgeFontScale * 100);
                    if (ImGui::SliderInt("Font Scale##phBadgeScale", &badgeFontScaleInt, 50, 200, "%d%%"))
                        settings->phBadgeFontScale = static_cast<float>(badgeFontScaleInt) / 100.0f;
                    ImGui::SliderFloat("Border Radius##phBadgeRadius", &settings->phBadgeRadius, -1.0f, 32.0f,
                        settings->phBadgeRadius < 0.0f ? "Auto" : "%.1f px");
                    ImGui::SliderFloat("Padding X##phBadgePaddingX", &settings->phBadgePaddingX, 0.0f, 20.0f, "%.1f px");
                    ImGui::SliderFloat("Padding Y##phBadgePaddingY", &settings->phBadgePaddingY, 0.0f, 20.0f, "%.1f px");
                if (showLevelBadge) {
                    ImGui::Spacing();
                    ImGui::TextDisabled("Level");
                    ImGui::SliderInt("Offset X##phLevelBadgeOffsetX", &settings->phLevelBadgeOffsetX, -100, 100, "%d px");
                    ImGui::SliderInt("Offset Y##phLevelBadgeOffsetY", &settings->phLevelBadgeOffsetY, -100, 100, "%d px");
                }
                if (showXPBadge) {
                    ImGui::Spacing();
                    ImGui::TextDisabled("XP");
                    ImGui::SliderInt("Offset X##phXPBadgeOffsetX", &settings->phXPBadgeOffsetX, -100, 100, "%d px");
                    ImGui::SliderInt("Offset Y##phXPBadgeOffsetY", &settings->phXPBadgeOffsetY, -100, 100, "%d px");
                }
            }

            if (PartHeader part{"Name", "PHName", settings->phShowName}; part.open) {
                        ImVec4 c = ColorUtils::ArgbToVec4(settings->phNameColor);
                        if (ImGui::ColorEdit4("Name##phNameCol", reinterpret_cast<float*>(&c), kPHArgb))
                            settings->phNameColor = ColorUtils::Vec4ToArgb(c);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    int nameScaleInt = static_cast<int>(settings->phNameFontScale * 100);
                    if (ImGui::SliderInt("##phNameScale", &nameScaleInt, 50, 200, "Name Font Scale %d%%"))
                        settings->phNameFontScale = static_cast<float>(nameScaleInt) / 100.0f;
                }

            if (PartHeader part{"Text and Readouts", "PHText", showAnnotations || settings->phShowBarIcons}; part.open) {
                if (settings->phShowBarText) {
                    ImVec4 c = ColorUtils::ArgbToVec4(settings->phBarTextColor);
                    if (ImGui::ColorEdit4("Bar Text##phBarTextCol", reinterpret_cast<float*>(&c), kPHArgb))
                        settings->phBarTextColor = ColorUtils::Vec4ToArgb(c);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    int barTextScaleInt = static_cast<int>(settings->phBarTextFontScale * 100);
                    if (ImGui::SliderInt("##phBarTextScale", &barTextScaleInt, 50, 200, "Bar Text Font Scale %d%%"))
                        settings->phBarTextFontScale = static_cast<float>(barTextScaleInt) / 100.0f;
                }
                if (settings->phShowBarText || settings->phShowBarIcons) {
                    char offLabel[48];
                    snprintf(offLabel, sizeof(offLabel), "Bar Text Y Offset %.1f px", settings->phBarTextOffsetY * 0.1f);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phBarTextOffsetY", &settings->phBarTextOffsetY, -100, 100, offLabel);
                }
                if (settings->phShowRegenPip) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    int regenFontScaleInt = static_cast<int>(settings->phRegenFontScale * 100);
                    if (ImGui::SliderInt("##phRegenFontScale", &regenFontScaleInt, 50, 200, "Regen Font Scale %d%%"))
                        settings->phRegenFontScale = static_cast<float>(regenFontScaleInt) / 100.0f;
                    ImGui::Checkbox("Tint Regen Pip##phTintRegenPip", &settings->phTintRegenPip);
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("Green when an effect raises regen, red when one slows it. Red wins.");
                }
                if (settings->phShowFortify) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    int fortifyFontScaleInt = static_cast<int>(settings->phFortifyFontScale * 100);
                    if (ImGui::SliderInt("##phFortifyFontScale", &fortifyFontScaleInt, 50, 200, "Stat Bonus Font Scale %d%%"))
                        settings->phFortifyFontScale = static_cast<float>(fortifyFontScaleInt) / 100.0f;
                    ImGui::Checkbox("Fortify on Right##phFortifyRight", &settings->phFortifyRight);
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("Draw the Fortify bonus at the bar's right edge instead of to the left.\nWith Scale Bar Width to Stat, each number follows its own bar's edge.");
                }

                if (showAnnotations || xpAsBar) {
                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::TextDisabled("Annotation Positions");
                    ImGui::Spacing();
                    if (showAnnotations && settings->phShowHealth) {
                        DrawPositionSlider("##phHpAnnotationOffsetX", settings->phHpAnnotationOffsetX, -3840, 3840, "Health X %d px");
                        DrawPositionSlider("##phHpAnnotationOffsetY", settings->phHpAnnotationOffsetY, -2160, 2160, "Health Y %d px");
                    }
                    if (showAnnotations && settings->phShowMagicka) {
                        DrawPositionSlider("##phMpAnnotationOffsetX", settings->phMpAnnotationOffsetX, -3840, 3840, "Magicka X %d px");
                        DrawPositionSlider("##phMpAnnotationOffsetY", settings->phMpAnnotationOffsetY, -2160, 2160, "Magicka Y %d px");
                    }
                    if (showAnnotations && settings->phShowStamina) {
                        DrawPositionSlider("##phSpAnnotationOffsetX", settings->phSpAnnotationOffsetX, -3840, 3840, "Stamina X %d px");
                        DrawPositionSlider("##phSpAnnotationOffsetY", settings->phSpAnnotationOffsetY, -2160, 2160, "Stamina Y %d px");
                    }
                    if (xpAsBar) {
                        DrawPositionSlider("##phXPAnnotationOffsetX", settings->phXPAnnotationOffsetX, -3840, 3840, "XP X %d px");
                        DrawPositionSlider("##phXPAnnotationOffsetY", settings->phXPAnnotationOffsetY, -2160, 2160, "XP Y %d px");
                    }
                    if (ImGui::SmallButton("Reset Annotation Positions##phResetAnnotationOffsets")) {
                        settings->phHpAnnotationOffsetX = settings->phHpAnnotationOffsetY = 0;
                        settings->phMpAnnotationOffsetX = settings->phMpAnnotationOffsetY = 0;
                        settings->phSpAnnotationOffsetX = settings->phSpAnnotationOffsetY = 0;
                        settings->phXPAnnotationOffsetX = settings->phXPAnnotationOffsetY = 0;
                    }
                }
            }

            if (PartHeader part{"Effect Badges", "PHFxBadges", settings->phShowEffectBadges}; part.open) {
                static const char* phFxStyleItems[] = { "Off", "Classic", "Plain", "Glass", "Steel", "Gem" };
                static_assert(std::size(phFxStyleItems) == HUDDraw::BadgePreset_Count);
                SettingsWidgets::SegmentedPicker("Badge Style##phFxStyle", &settings->phEffectBadgeStyle, phFxStyleItems, HUDDraw::BadgePreset_Count);
                static const char* phFxPlaceItems[] = { "Beside Stat Bonus", "Inside Bar End" };
                SettingsWidgets::SegmentedPicker("Badge Placement##phFxPlace", &settings->phEffectBadgePlace, phFxPlaceItems, 2);
                ImGui::SliderInt("##phFxSize", &settings->phEffectBadgeSize, 60, 200, "Badge Size %d%%");
                ImGui::SliderInt("##phFxMax", &settings->phEffectBadgeMax, 1, 8, "Max Badges %d");
                ImGui::Checkbox("Hide Bar Effects in Active Effects##phFxHideList", &settings->phEffectBadgeHideInList);
            }

            ImGui::Unindent(10);
        }

        bool equipOpen = (s_phSel == 1);

        if (equipOpen) {
            ImGui::Indent(10);
            ImGui::Spacing();

            ImGui::Checkbox("Enable Widget##peEnable", &settings->enablePlayerEquipWidget);
            ImGui::Checkbox("Use HUD Visibility Trigger##peHVTrigger", &settings->hvTriggerPlayerEquip);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("When enabled, the widget fades in when you draw/sheathe a weapon (R key)\nor enter combat, then fades out after the HUD Visibility delay.");

            if (settings->enablePlayerEquipWidget) {
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextDisabled("Preset Styles");
                ImGui::Spacing();
                {
                    static int presetIndex = 0;
                    static constexpr const char* presetNames[] = {
                        "Default", "Diamond", "Crest", "Ladder"
                    };
                    static_assert(IM_ARRAYSIZE(presetNames) == PlayerHUDEquipmentPresets::kPresets.size());
                    if (SettingsWidgets::SegmentedPicker("##pePreset", &presetIndex, presetNames, IM_ARRAYSIZE(presetNames)))
                        PlayerHUDEquipmentPresets::ApplyPreset(*settings, static_cast<std::size_t>(presetIndex));
                }

                static constexpr ImGuiColorEditFlags kArgb = ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview;
                ImVec4 c;

                ImGui::Spacing();

                if (PartHeader part{"General", "PEGeneral", true}; part.open) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##pePosX", &settings->pePosX, 0, static_cast<int>(displaySize.x), "Pos X %d"))
                        PlayerHUDEquipment::ForceReposition();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##pePosY", &settings->pePosY, 0, static_cast<int>(displaySize.y), "Pos Y %d"))
                        PlayerHUDEquipment::ForceReposition();
                ImGui::Spacing();
                    ImGui::TextDisabled("Slot");
                    const SettingsWidgets::CheckItem slotItems[] = {
                        { "Aura##peShowAura", &settings->peShowAura },
                        { "Names##peNames",   &settings->peShowNames },
                    };
                    SettingsWidgets::CheckboxGrid(slotItems, IM_ARRAYSIZE(slotItems));

                    ImGui::TextDisabled("Readouts");
                    const SettingsWidgets::CheckItem readoutItems[] = {
                        { "Ammo Count##peAmmo",  &settings->peShowAmmoCount },
                        { "Damage##peDmg",       &settings->peShowDamage },
                        { "Durability##peDura",  &settings->peShowDurability,
                          "Show wear pips on weapons (requires EquipmentDurabilitySystem-NG)." },
                        { "Slot Badge##peBadge", &settings->peShowSlotBadge },
                    };
                    SettingsWidgets::CheckboxGrid(readoutItems, IM_ARRAYSIZE(readoutItems));
                    static const char* chargeStyleItems[] = { "Number Badge", "Vertical Bar", "Off" };
                    SettingsWidgets::SegmentedPicker("Enchant Charge Display##peChargeStyle", &settings->peChargeStyle, chargeStyleItems, 3);

                    ImGui::TextDisabled("Effects");
                    const SettingsWidgets::CheckItem effectItems[] = {
                        { "Effect Badges##peFxBadges", &settings->peShowEffectBadges },
                    };
                    SettingsWidgets::CheckboxGrid(effectItems, IM_ARRAYSIZE(effectItems));
                    ImGui::Spacing();
                }

                if (PartHeader part{"Layout", "PELayout", true}; part.open) {
                    const char* layoutItems[] = { "Row", "Column", "Grid", "Cluster", "Cross", "Stack" };
                    SettingsWidgets::SegmentedPicker("##peLayout", &settings->peLayout, layoutItems, 6);
                    if (settings->peLayout == 3) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##peClA1", &settings->peClusterAngle1, 0, 359, "2nd Slot Angle %d deg");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##peClA2", &settings->peClusterAngle2, 0, 359, "3rd Slot Angle %d deg");
                    } else if (settings->peLayout == 5) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##peStOv", &settings->peStackOverlap, 0, 80, "Stack Overlap %d%%");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##peStSx", &settings->peStackShiftX, -60, 60, "Stack Shift X %d px");
                    }
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##peSpacing", &settings->peSlotSpacing, 0, 100, "Slot Spacing %d");

                    ImGui::Spacing();
                    ImGui::TextDisabled(settings->peLayout == 3 ? "Slot Order (Slot 1 is the centre)" : "Slot Order");
                    const char* slotNames[] = { "Right Hand", "Left Hand", "Shout/Power" };
                    int* order[3] = { &settings->peSlotOrder0, &settings->peSlotOrder1, &settings->peSlotOrder2 };
                    for (int i = 0; i < 3; ++i) {
                        int prev = *order[i];
                        char label[16]; snprintf(label, sizeof(label), "Slot %d##peOrder%d", i + 1, i);
                        ImGui::SetNextItemWidth(160.0f);
                        if (ImGui::Combo(label, order[i], slotNames, 3) && *order[i] != prev) {
                            for (int j = 0; j < 3; ++j) {
                                if (j != i && *order[j] == *order[i]) {
                                    *order[j] = prev;
                                    break;
                                }
                            }
                        }
                    }
                    ImGui::Spacing();
                    ImGui::TextDisabled("Size");
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##peIcon", &settings->peIconSize, 24, 128, "Icon Size %d");
                    if (settings->peLayout == 2) {
                        ImGui::TextDisabled("Per-slot size ignored in Grid layout");
                    } else {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderFloat("##peScaleR", &settings->peSlotScale0, 0.3f, 2.5f, "R Hand Size x%.2f");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderFloat("##peScaleL", &settings->peSlotScale1, 0.3f, 2.5f, "L Hand Size x%.2f");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderFloat("##peScaleZ", &settings->peSlotScale2, 0.3f, 2.5f, "Shout Size x%.2f");
                    }

                    ImGui::Spacing();
                    ImGui::TextDisabled("Fine Nudge (on top of the layout)");
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##peSlotOffsetX1", &settings->peSlotOffsetX1, -400, 400, "2nd Slot X %d px");
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##peSlotOffsetY1", &settings->peSlotOffsetY1, -400, 400, "2nd Slot Y %d px");
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##peSlotOffsetX2", &settings->peSlotOffsetX2, -400, 400, "3rd Slot X %d px");
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##peSlotOffsetY2", &settings->peSlotOffsetY2, -400, 400, "3rd Slot Y %d px");
                    if (ImGui::Button("Reset Nudges##peNudgeReset")) {
                        settings->peSlotOffsetX1 = settings->peSlotOffsetY1 = 0;
                        settings->peSlotOffsetX2 = settings->peSlotOffsetY2 = 0;
                    }
                    ImGui::Spacing();
                }

                if (PartHeader part{"Slot Look", "PESlotLook", true}; part.open) {
                    {
                        static const char* plateItems[] = { "Off", "Color", "Image" };
                        int plate = settings->peUseIconBgTexture ? 2 : (settings->peIconBgEnabled ? 1 : 0);
                        if (SettingsWidgets::SegmentedPicker("Slot Background##pePlate", &plate, plateItems, 3)) {
                            settings->peIconBgEnabled    = plate == 1;
                            settings->peUseIconBgTexture = plate == 2;
                        }
                    }
                    if (settings->peIconBgEnabled) {
                        c = ColorUtils::ArgbToVec4(settings->peIconBgColor);
                        if (ImGui::ColorEdit4("Background Color##peIBgCol", reinterpret_cast<float*>(&c), kArgb))
                            settings->peIconBgColor = ColorUtils::Vec4ToArgb(c);
                        if (!settings->peUseIconBgTexture) {
                            const char* bgStyles[] = { "Solid", "Fade" };
                            SettingsWidgets::SegmentedPicker("Background Style##peIconBgStyle", &settings->peIconBgStyle, bgStyles, IM_ARRAYSIZE(bgStyles));
                            if (settings->peIconBgStyle == 1) {
                                const char* fadeModes[] = { "Fade Right", "Fade Left", "Fade Down", "Fade Up",
                                                            "Center Out", "Edge Origin", "Diagonal TL", "Diagonal BL" };
                                ImGui::SetNextItemWidth(-FLT_MIN);
                                ImGui::Combo("##peIconBgFadeMode", &settings->peIconBgFadeMode, fadeModes, IM_ARRAYSIZE(fadeModes));
                                ImGui::SetNextItemWidth(-FLT_MIN);
                                ImGui::SliderInt("##peIconBgFadeAnchor", &settings->peIconBgFadeAnchor, 0, 60, "Solid Anchor %d%%");
                                ImGui::SetNextItemWidth(-FLT_MIN);
                                ImGui::SliderInt("##peIconBgFadeLength", &settings->peIconBgFadeLength, 10, 100, "Fade Length %d%%");
                            }
                        }
                    }
                    if (settings->peUseIconBgTexture) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGuiRenderer::RenderBackgroundPicker("PEIconBgPicker", settings->peIconBgIndex,
                                                             BackgroundManager::Type::Inspectcard);
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderFloat("##peIBgTexOpacity", &settings->peIconBgTexOpacity, 0.0f, 1.0f, "Slot BG Opacity %.2f");
                    }
                    if (settings->peIconBgEnabled || settings->peUseIconBgTexture) {
                        static const char* shapeItems[] = { "Rectangle", "Circle", "Diamond" };
                        SettingsWidgets::SegmentedPicker("Backplate Shape##peIBgShape", &settings->peIconBgShape, shapeItems, 3);

                        static const char* slotShapeItems[] = { "Same", "Rectangle", "Circle", "Diamond" };
                        const struct { const char* label; int* value; } slotShapes[] = {
                            { "Right Hand Shape##peShape0", &settings->peSlotShape0 },
                            { "Left Hand Shape##peShape1",  &settings->peSlotShape1 },
                            { "Shout Shape##peShape2",      &settings->peSlotShape2 },
                        };
                        for (const auto& row : slotShapes) {
                            int pick = std::clamp(*row.value, -1, 2) + 1;
                            if (SettingsWidgets::SegmentedPicker(row.label, &pick, slotShapeItems, 4))
                                *row.value = pick - 1;
                        }
                    }

                    ImGui::Spacing();
                    ImGui::TextDisabled("Border");
                    c = ColorUtils::ArgbToVec4(settings->peIconBorderColor);
                    if (ImGui::ColorEdit4("Border##peIBC", reinterpret_cast<float*>(&c), kArgb))
                        settings->peIconBorderColor = ColorUtils::Vec4ToArgb(c);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##peIBW", &settings->peIconBorderWidth, 0, 6, "Border Width %d");
                    if (settings->peIconBgShape == 0 || settings->peSlotShape0 == 0 || settings->peSlotShape1 == 0 || settings->peSlotShape2 == 0) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##peIBR", &settings->peIconBorderRadius, 0, 50, "Border Radius %d");
                    }

                    ImGui::Spacing();
                }

                if (PartHeader part{"Icon", "PEIcon", true}; part.open) {
                    static const char* styleItems[] = { "Item Art", "PNG Icon Injector" };
                    if (SettingsWidgets::SegmentedPicker("Icon Source##peIconStyle", &settings->peIconStyle, styleItems, 2))
                        PlayerHUDEquipment::MarkSlotsDirty();
                    if (!PNGIIBridge::Available()) {
                        ImGui::TextDisabled("PNG Icon Injector not installed, using item art");
                    }
                    if (settings->peIconStyle == 1) {
                        c = ColorUtils::ArgbToVec4(settings->peGlyphColor);
                        if (ImGui::ColorEdit4("Glyph Color##peGlyphColor", reinterpret_cast<float*>(&c), kArgb))
                            settings->peGlyphColor = ColorUtils::Vec4ToArgb(c);
                        ImGui::SameLine();
                        ImGui::Checkbox("Tint by Element##peGlyphTint", &settings->peGlyphTintByElement);
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderFloat("##peGlyphScale", &settings->peGlyphScale, 0.40f, 1.00f, "Glyph Size %.2f");
                    }
                    if (settings->peIconStyle == 0 || !PNGIIBridge::Available()) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##peBgPad", &settings->peIconBgPadding, 0, 32, "Icon Padding %d");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderFloat("##peZoom", &settings->peIconZoom, 1.0f, 3.0f, "Icon Zoom %.2f");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderFloat("##peFU", &settings->peIconFocusU, 0.0f, 1.0f, "Focus U %.2f");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderFloat("##peFV", &settings->peIconFocusV, 0.0f, 1.0f, "Focus V %.2f");
                    }

                    ImGui::SetNextItemWidth(-FLT_MIN);
                    {
                        float deg = settings->peWeaponRotation * 57.2958f;
                        if (ImGui::SliderFloat("##peWR", &deg, -90.0f, 90.0f, "Weapon Tilt %.0f deg"))
                            settings->peWeaponRotation = deg / 57.2958f;
                    }

                    ImGui::Spacing();
                    ImGui::TextDisabled("Icon FX (spells + PNG Icon Injector)");
                    ImGui::Checkbox("Duotone##peSpellDuo", &settings->peSpellIconDuotone);
                    ImGui::SameLine();
                    ImGui::Checkbox("Shadow##peSpellSh", &settings->peSpellIconShadow);
                    ImGui::SameLine();
                    ImGui::Checkbox("Outline##peSpellOl", &settings->peSpellIconOutline);
                    if (settings->peSpellIconOutline) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##peSpellOlW", &settings->peSpellIconOutlineWidth, 1, 3, "Outline Width %d px");
                }
                    ImGui::Spacing();
                }

                if (PartHeader part{"Aura", "PEAura", settings->peShowAura}; part.open) {
                    c = ColorUtils::ArgbToVec4(settings->peAuraPoisonColor);
                    if (SettingsWidgets::ColorEdit4("Poison##peAuraPoison", reinterpret_cast<float*>(&c), kArgb))
                        settings->peAuraPoisonColor = ColorUtils::Vec4ToArgb(c);
                    ImGui::SameLine();
                    c = ColorUtils::ArgbToVec4(settings->peAuraFireColor);
                    if (SettingsWidgets::ColorEdit4("Fire##peAuraFire", reinterpret_cast<float*>(&c), kArgb))
                        settings->peAuraFireColor = ColorUtils::Vec4ToArgb(c);
                    ImGui::SameLine();
                    c = ColorUtils::ArgbToVec4(settings->peAuraFrostColor);
                    if (SettingsWidgets::ColorEdit4("Frost##peAuraFrost", reinterpret_cast<float*>(&c), kArgb))
                        settings->peAuraFrostColor = ColorUtils::Vec4ToArgb(c);
                    c = ColorUtils::ArgbToVec4(settings->peAuraShockColor);
                    if (SettingsWidgets::ColorEdit4("Shock##peAuraShock", reinterpret_cast<float*>(&c), kArgb))
                        settings->peAuraShockColor = ColorUtils::Vec4ToArgb(c);
                    ImGui::SameLine();
                    c = ColorUtils::ArgbToVec4(settings->peAuraOtherColor);
                    if (SettingsWidgets::ColorEdit4("Enchanted (Other)##peAuraOther", reinterpret_cast<float*>(&c), kArgb))
                        settings->peAuraOtherColor = ColorUtils::Vec4ToArgb(c);
                    ImGui::Spacing();
                }

                if (PartHeader part{"Name", "PEName", settings->peShowNames}; part.open) {
                    c = ColorUtils::ArgbToVec4(settings->peNameColor);
                    if (ImGui::ColorEdit4("Name##peNameCol", reinterpret_cast<float*>(&c), kArgb))
                        settings->peNameColor = ColorUtils::Vec4ToArgb(c);
                    ImGui::SameLine();
                    c = ColorUtils::ArgbToVec4(settings->peNameBgColor);
                    if (ImGui::ColorEdit4("Name BG##peNameBg", reinterpret_cast<float*>(&c), kArgb))
                        settings->peNameBgColor = ColorUtils::Vec4ToArgb(c);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderFloat("##peNameFontScale", &settings->peNameFontScale, 0.5f, 2.0f, "Name Font Scale %.2f");
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##peNameMaxChars", &settings->peNameMaxChars, 0, 60,
                        settings->peNameMaxChars == 0 ? "Name Max Chars: No limit" : "Name Max Chars %d");
                    const bool ringLayout = settings->peLayout == 3 || settings->peLayout == 4;
                    if (ringLayout) {
                        static const char* ringPlaceItems[] = { "Below", "Above", "Outer Side" };
                        int ringPick = (std::min)(settings->peNamePlacement, 2);
                        if (SettingsWidgets::SegmentedPicker("Name Placement##peNamePlaceRing", &ringPick, ringPlaceItems, 3))
                            settings->peNamePlacement = ringPick == 2 ? (settings->peNamePlacement >= 2 ? settings->peNamePlacement : 2) : ringPick;
                        if (settings->peNamePlacement >= 2) {
                            static const char* sideItems[] = { "Left", "Right" };
                            SettingsWidgets::SegmentedPicker(settings->peLayout == 3 ? "Centre Slot Name Side##peCenterSide" : "Top Slot Name Side##peCenterSide",
                                                             &settings->peCenterNameSide, sideItems, 2);
                            static const char* outerItems[] = { "Beside", "Above/Below" };
                            int outerPick = settings->peSatelliteNamesBelow ? 1 : 0;
                            if (SettingsWidgets::SegmentedPicker("Outer Slot Name Side##peSatNamesBelow", &outerPick, outerItems, 2))
                                settings->peSatelliteNamesBelow = outerPick == 1;
                    }
                    } else {
                        static const char* placeItems[] = { "Below", "Above", "Left", "Right" };
                        SettingsWidgets::SegmentedPicker("Name Placement##peNamePlace", &settings->peNamePlacement, placeItems, 4);
                    }
                    {
                        SettingsWidgets::SegmentedPicker("Strip##peStripStyle", &settings->peStripStyle,
                                                         HUDDraw::kStripStyleNames, HUDDraw::StripStyle_Count);
                        if (settings->peStripStyle > 0) {
                            ImGui::SetNextItemWidth(-FLT_MIN);
                            ImGui::SliderInt("##peStripWidth", &settings->peStripWidth, 0, 400,
                                settings->peStripWidth == 0 ? "Strip Width: Fit Text" : "Strip Width %d px");
                            ImGui::SetItemTooltip("0 fits the text. Set a width to make every row the same length.");
                            c = ColorUtils::ArgbToVec4(settings->peStripTint);
                            if (ImGui::ColorEdit4("Strip Colour##peStripTint", reinterpret_cast<float*>(&c), kArgb))
                                settings->peStripTint = ColorUtils::Vec4ToArgb(c);
                        }
                    }
                    static const char* alignItems[] = { "Left", "Center", "Right" };
                    SettingsWidgets::SegmentedPicker("Name Alignment##peNameAlign", &settings->peNameAlignment, alignItems, 3);
                        ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##peNameGap", &settings->peNameGap, -20, 60, "Name Gap %d px");
                    if (settings->peNamePlacement >= 2) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##peNameSideW", &settings->peNameSideWidth, 40, 240, "Side Name Width %d px");
                    }
                    ImGui::Spacing();
                }

                const bool durabilityOn = settings->peShowDurability && PlayerHUDEquipment::DurabilityAvailable();
                const bool anyReadout = settings->peShowSlotBadge || settings->peShowAmmoCount || settings->peShowDamage ||
                                        durabilityOn || settings->peChargeStyle != 2;
                if (PartHeader part{"Badges and Readouts", "PEReadouts", anyReadout}; part.open) {
                    if (settings->peShowSlotBadge) {
                    static const char* badgeItems[] = { "Corner", "Top", "Bottom", "Left", "Right" };
                    static const int badgeValue[] = { 0, 1, 2, 4, 5 };
                    int badgePick = 0;
                    for (int i = 0; i < 5; ++i) if (badgeValue[i] == settings->peBadgeAnchor) badgePick = i;
                    if (settings->peBadgeAnchor == 3) badgePick = 3;
                        if (SettingsWidgets::SegmentedPicker("Slot Badge Position##peBadgeAnchor", &badgePick, badgeItems, 5))
                        settings->peBadgeAnchor = badgeValue[badgePick];
                    }
                    c = ColorUtils::ArgbToVec4(settings->peBadgeBgColor);
                    if (ImGui::ColorEdit4("Badge BG##peBadgeBg", reinterpret_cast<float*>(&c), kArgb))
                        settings->peBadgeBgColor = ColorUtils::Vec4ToArgb(c);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderFloat("##peBadgeFontScale", &settings->peBadgeFontScale, 0.5f, 2.0f, "Badge Font Scale %.2f");
                    if (settings->peShowSlotBadge) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##peBadgeOffsetX", &settings->peBadgeOffsetX, -20, 40, "Slot Badge H Offset %d");
                    ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##peBadgeOffsetY", &settings->peBadgeOffsetY, -20, 40, "Slot Badge V Offset %d");
                    }
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##peReadoutOffsetX", &settings->peReadoutOffsetX, -20, 40, "Readout H Inset %d");
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##peReadoutOffsetY", &settings->peReadoutOffsetY, -20, 40, "Readout V Inset %d");

                    if (settings->peChargeStyle == 1 || durabilityOn) {
                        ImGui::Spacing();
                        ImGui::TextDisabled("Charge / Durability");
                }
                    if (settings->peChargeStyle == 1) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##peChargeBarWidth", &settings->peChargeBarWidth, 4, 40, "Charge Bar Width %d px");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                            int hpct = (int)(settings->peChargeBarHeight * 100.0f + 0.5f);
                            if (ImGui::SliderInt("##peChargeBarHeight", &hpct, 5, 100, "Charge Bar Height %d%%"))
                                settings->peChargeBarHeight = hpct / 100.0f;
                    }
                    if (durabilityOn) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        int dpct = (int)(settings->peDurabilityScale * 100.0f + 0.5f);
                        if (ImGui::SliderInt("##peDuraScale", &dpct, 30, 200, "Durability Pip Scale %d%%"))
                            settings->peDurabilityScale = dpct / 100.0f;
                    }

                    ImGui::Spacing();
                }

                if (PartHeader part{"Effect Badges", "PEEffectBadges", settings->peShowEffectBadges}; part.open) {
                        static const char* styleItems[] = { "Off", "Classic", "Plain", "Glass", "Steel", "Gem" };
                        static_assert(std::size(styleItems) == HUDDraw::BadgePreset_Count);
                        SettingsWidgets::SegmentedPicker("Badge Style##peFxStyle", &settings->peEffectBadgeStyle, styleItems, HUDDraw::BadgePreset_Count);
                        static const char* placeItems[] = { "Above Slot", "Above Label" };
                        SettingsWidgets::SegmentedPicker("Badge Placement##peFxPlace", &settings->peEffectBadgePlace, placeItems, 2);
                        ImGui::SliderInt("##peFxSize", &settings->peEffectBadgeSize, 15, 50, "Badge Size %d%%");
                        ImGui::SliderInt("##peFxMax", &settings->peEffectBadgeMax, 1, 6, "Max Badges %d");
                        ImGui::Checkbox("Hide Equipment Effects in Active Effects##peFxHideList", &settings->peEffectBadgeHideInList);
                    ImGui::Spacing();
                }
            }

            ImGui::Spacing();
            ImGui::Unindent(10);
        }

        bool resistOpen = (s_phSel == 2);

        if (resistOpen) {
            ImGui::Indent(10);
            ImGui::Spacing();

            ImGui::Checkbox("Enable Widget##prEnable", &settings->enablePlayerResistWidget);
            ImGui::Checkbox("Use HUD Visibility Trigger##prHVTrigger", &settings->hvTriggerPlayerResist);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("When enabled, the widget fades in when combat starts or armor is equipped,\nthen fades out after the HUD Visibility delay.");

            ImGui::Indent(20);
            ImGui::Checkbox("Show in Combat Only##hvShowResistCombatOnly", &settings->hvShowResistCombatOnly);
            ImGui::Unindent(20);

            if (settings->enablePlayerResistWidget) {
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextDisabled("Preset Styles");
                ImGui::Spacing();
                {
                    static int presetIndex = 0;
                    static constexpr const char* presetNames[] = {
                        "Default", "Compact", "Vivid", "Minimal", "Halo", "Bare"
                    };
                    if (SettingsWidgets::SegmentedPicker("##prPreset", &presetIndex, presetNames, IM_ARRAYSIZE(presetNames)))
                        PlayerHUDResistancesPresets::ApplyPreset(*settings, static_cast<std::size_t>(presetIndex));
                }

                static constexpr ImGuiColorEditFlags kArgb = ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview;
                ImVec4 c;
                const bool prClassic   = settings->prStyle == 0;
                const bool prQuickList = settings->prStyle == 1;
                const bool prPennant   = settings->prStyle == 2;
                const bool prRadial    = prClassic && settings->prLayout == 2;

                ImGui::Spacing();

                if (PartHeader part{"General", "PRGeneral", true}; part.open) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##prPosX", &settings->prPosX, 0, static_cast<int>(displaySize.x), "Pos X %d"))
                        PlayerHUDResistances::ForceReposition();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##prPosY", &settings->prPosY, 0, static_cast<int>(displaySize.y), "Pos Y %d"))
                        PlayerHUDResistances::ForceReposition();
                ImGui::Spacing();
                    ImGui::TextDisabled("Entries");
                    const SettingsWidgets::CheckItem entryItems[] = {
                        { "Move Speed##prShowSpeed", &settings->prShowSpeed,
                          "Append a Move Speed entry (SpeedMult %, 100 = normal)\nto this strip, alongside Armor and the resists." },
                    };
                    SettingsWidgets::CheckboxGrid(entryItems, IM_ARRAYSIZE(entryItems));

                    ImGui::TextDisabled("Readouts");
                    if (prQuickList) {
                        const SettingsWidgets::CheckItem readoutItems[] = {
                            { "Names##prShowNames",  &settings->prShowNames },
                            { "Values##prShowValue", &settings->prShowValue },
                        };
                        SettingsWidgets::CheckboxGrid(readoutItems, IM_ARRAYSIZE(readoutItems));
                    } else {
                        const SettingsWidgets::CheckItem readoutItems[] = {
                            { "Values##prShowValue", &settings->prShowValue },
                        };
                        SettingsWidgets::CheckboxGrid(readoutItems, IM_ARRAYSIZE(readoutItems));
                    }

                    if (prClassic) {
                        ImGui::TextDisabled("Look");
                        static constexpr const char* kIconFillTip =
                            "The icon itself becomes the meter: a faint ghost icon\nfills bottom-up with the resist value (like the Survival widget).\nWorks in all layouts.";
                        if (prRadial) {
                            const SettingsWidgets::CheckItem lookItems[] = {
                                { "Background##prBgTint",         &settings->prBgTintEnabled },
                                { "Icon Fill##prIconFill",        &settings->prIconFill, kIconFillTip },
                                { "Value Rings##prRadialShowRing", &settings->prRadialShowRing },
                            };
                            SettingsWidgets::CheckboxGrid(lookItems, IM_ARRAYSIZE(lookItems));
                        } else {
                            const SettingsWidgets::CheckItem lookItems[] = {
                                { "Background##prBgTint",  &settings->prBgTintEnabled },
                                { "Icon Fill##prIconFill", &settings->prIconFill, kIconFillTip },
                            };
                            SettingsWidgets::CheckboxGrid(lookItems, IM_ARRAYSIZE(lookItems));
                        }
                    }
                    ImGui::Spacing();
                }

                if (PartHeader part{"Layout", "PRLayout", true}; part.open) {

                const char* prStyleItems[] = { "Classic", "Quick List", "Pennant" };
                SettingsWidgets::SegmentedPicker("Style##prStyle", &settings->prStyle, prStyleItems, 3);
                if (prPennant) {
                    const char* prClothItems[] = { "Auto", "Down", "Up", "Left", "Right" };
                    SettingsWidgets::SegmentedPicker("Cloth Direction##prCloth", &settings->prClothDir, prClothItems, 5);
                }

                const char* prLayoutItems[] = { "Vertical", "Horizontal", "Radial" };
                int prShownLayout = prClassic ? settings->prLayout : (std::min)(static_cast<int>(settings->prLayout), 1);
                if (SettingsWidgets::SegmentedPicker("Layout##prLayout", &prShownLayout, prLayoutItems, prClassic ? 3 : 2))
                    settings->prLayout = prShownLayout;

                const char* prAnchorItems[] = { "Top-Left", "Top-Right", "Bottom-Left", "Bottom-Right" };
                const int prOldAnchor = settings->prAnchor;
                if (SettingsWidgets::SegmentedPicker("Anchor##prAnchor", &settings->prAnchor, prAnchorItems, 4))
                    PlayerHUDResistances::KeepPlaceOnAnchorChange(prOldAnchor);

                if (prRadial) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##prRadialRadius", &settings->prRadialRadius, 30, 200, "Radius %d px");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##prRadialStartAngle", &settings->prRadialStartAngle, -180, 180, "Start Angle %d\xc2\xb0");
                    } else {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##prWrap", &settings->prWrapAfter, 0, 8, settings->prWrapAfter == 0 ? "Wrap After: Never" : "Wrap After %d");
                }
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##prSpacing", &settings->prSpacing, 0, 40, "Spacing %d px");

                ImGui::Spacing();
                }

                if (prClassic && !prRadial) {
                    if (PartHeader part{"Ribbon", "PRRibbon", true}; part.open) {
                        c = ColorUtils::ArgbToVec4(settings->prRibbonColor);
                        if (ImGui::ColorEdit4("Ribbon Color##prRibbon", reinterpret_cast<float*>(&c), kArgb))
                            settings->prRibbonColor = ColorUtils::Vec4ToArgb(c);
                            const char* bgStyles[] = { "Solid", "Fade" };
                        SettingsWidgets::SegmentedPicker("Ribbon Style##prRibbonBgStyle", &settings->prRibbonBgStyle, bgStyles, IM_ARRAYSIZE(bgStyles));
                            if (settings->prRibbonBgStyle == 1) {
                                const char* fadeModes[] = { "Fade Right", "Fade Left", "Fade Down", "Fade Up",
                                                            "Center Out", "Edge Origin", "Diagonal TL", "Diagonal BL" };
                            ImGui::SetNextItemWidth(-FLT_MIN);
                            ImGui::Combo("##prRibbonFadeMode", &settings->prRibbonFadeMode, fadeModes, IM_ARRAYSIZE(fadeModes));
                            ImGui::SetNextItemWidth(-FLT_MIN);
                            ImGui::SliderInt("##prRibbonFadeAnchor", &settings->prRibbonFadeAnchor, 0, 60, "Solid Anchor %d%%");
                            ImGui::SetNextItemWidth(-FLT_MIN);
                            ImGui::SliderInt("##prRibbonFadeLength", &settings->prRibbonFadeLength, 10, 100, "Fade Length %d%%");
                        }
                        ImGui::Spacing();
                                }
                            }

                const bool bgShown = !prClassic || settings->prBgTintEnabled;
                if (PartHeader part{"Background", "PRBackground", bgShown}; part.open) {
                    if (!prClassic) {
                            c = ColorUtils::ArgbToVec4(settings->prDiscColor);
                            if (ImGui::ColorEdit4("BG##prDisc", reinterpret_cast<float*>(&c), kArgb)) settings->prDiscColor = ColorUtils::Vec4ToArgb(c);
                        ImGui::SameLine(0.0f, 16.0f);
                            c = ColorUtils::ArgbToVec4(settings->prDiscBorderColor);
                            if (ImGui::ColorEdit4("Border##prDiscBorder", reinterpret_cast<float*>(&c), kArgb)) settings->prDiscBorderColor = ColorUtils::Vec4ToArgb(c);
                            if (!prPennant) {
                            ImGui::SameLine(0.0f, 16.0f);
                                c = ColorUtils::ArgbToVec4(settings->prStripColor);
                                if (ImGui::ColorEdit4("Strip##prStrip", reinterpret_cast<float*>(&c), kArgb)) settings->prStripColor = ColorUtils::Vec4ToArgb(c);
                            }
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##prDiscBorderW", &settings->prDiscBorderWidth, 0, 6, "Border Width %d px");
                        if (!prPennant) {
                            ImGui::SetNextItemWidth(-FLT_MIN);
                            ImGui::SliderInt("##prDiscRadius", &settings->prDiscRadius, 0, 50, "Corner Radius %d%%");
                        }
                    } else if (settings->prBgTintEnabled) {
                        const char* prBgStyleItems[] = { "Flat Tint", "Layered Chip" };
                        SettingsWidgets::SegmentedPicker("Background Style##prBgStyle", &settings->prBgStyle, prBgStyleItems, 2);

                        if (settings->prBgStyle == 0) {
                            ImGui::SetNextItemWidth(-FLT_MIN);
                            ImGui::SliderInt("##prBgTintOpacity", &settings->prBgTintOpacity, 0, 255, "Tint Opacity %d");
                        } else {
                            c = ColorUtils::ArgbToVec4(settings->prChipTopColor);
                            if (ImGui::ColorEdit4("Chip Top##prChipTop", reinterpret_cast<float*>(&c), kArgb))
                                settings->prChipTopColor = ColorUtils::Vec4ToArgb(c);
                            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Gradient top color. Its alpha sets the whole chip fill opacity.");
                            ImGui::SameLine(0.0f, 16.0f);
                            c = ColorUtils::ArgbToVec4(settings->prChipBottomColor);
                            if (ImGui::ColorEdit4("Chip Bottom##prChipBottom", reinterpret_cast<float*>(&c), kArgb))
                                settings->prChipBottomColor = ColorUtils::Vec4ToArgb(c);
                            c = ColorUtils::ArgbToVec4(settings->prChipOuterBorderColor);
                            if (ImGui::ColorEdit4("Outer Border##prChipOuterB", reinterpret_cast<float*>(&c), kArgb))
                                settings->prChipOuterBorderColor = ColorUtils::Vec4ToArgb(c);
                            ImGui::SameLine(0.0f, 16.0f);
                            c = ColorUtils::ArgbToVec4(settings->prChipInnerBorderColor);
                            if (ImGui::ColorEdit4("Inner Border##prChipInnerB", reinterpret_cast<float*>(&c), kArgb))
                                settings->prChipInnerBorderColor = ColorUtils::Vec4ToArgb(c);

                            const SettingsWidgets::CheckItem chipItems[] = {
                                { "Color Accent Strip##prChipAcc", &settings->prChipAccent,
                                  "Thin strip along the chip bottom in the resist's color.\nBuff/debuff states still show their strip when this is off." },
                                { "Drop Shadow##prChipShadow",     &settings->prChipShadow },
                                { "Grain Texture##prChipGrain",    &settings->prChipGrain,
                                  "Grunge overlay on the chip fill (Frames\\ChipGrain.png).\nMakes the flat gradient read as a surface." },
                                { "Neutral Value Text##prChipTxt", &settings->prChipNeutralText },
                                { "Top Highlight##prChipHl",       &settings->prChipHighlight },
                            };
                            SettingsWidgets::CheckboxGrid(chipItems, IM_ARRAYSIZE(chipItems));
                            if (settings->prChipGrain) {
                                ImGui::SetNextItemWidth(-FLT_MIN);
                                ImGui::SliderInt("##prChipGrainOp", &settings->prChipGrainOpacity, 0, 255, "Grain Opacity %d");
                            }
                        }
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##prCornerRadius", &settings->prCornerRadius, 0, 12, "Corner Radius %d");
                    }
                    ImGui::Spacing();
                }

                if (PartHeader part{"Icon", "PRIcon", true}; part.open) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##prIconSz", &settings->prIconSize, 12, 128, "Icon Size %d");

                    ImGui::TextDisabled("Icon Depth");
                    const SettingsWidgets::CheckItem depthItems[] = {
                        { "Duotone##prIconDuo",  &settings->prIconDuotone },
                        { "Gloss##prIconGloss",  &settings->prIconGloss },
                        { "Glow##prIconGlow",    &settings->prIconGlow },
                        { "Outline##prIconOl",   &settings->prIconOutline },
                        { "Shadow##prIconSh",    &settings->prIconShadow },
                    };
                    SettingsWidgets::CheckboxGrid(depthItems, IM_ARRAYSIZE(depthItems));
                    if (settings->prIconOutline) {
                        const float swatchW = ImGui::GetFrameHeight();
                        float olSliderW = ImGui::GetContentRegionAvail().x - swatchW - ImGui::GetStyle().ItemSpacing.x;
                        ImGui::SetNextItemWidth(olSliderW < 80.0f ? 80.0f : olSliderW);
                        ImGui::SliderInt("##prIconOlW", &settings->prIconOutlineWidth, 1, 3, "Outline Width %d px");
                        ImGui::SameLine();
                        c = ColorUtils::ArgbToVec4(settings->prIconOutlineColor);
                        if (ImGui::ColorEdit4("##prIconOlC", reinterpret_cast<float*>(&c), kArgb))
                            settings->prIconOutlineColor = ColorUtils::Vec4ToArgb(c);
                    }
                    ImGui::Spacing();
                }

                const bool textShown = settings->prShowValue || (prQuickList && settings->prShowNames);
                if (PartHeader part{"Text", "PRText", textShown}; part.open) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    float prFs = settings->prFontScale;
                    if (ImGui::SliderFloat("##prFontScale", &prFs, 0.5f, 2.0f, "Font Scale %.2f"))
                        settings->prFontScale = prFs;

                    ImGui::TextDisabled("Text Depth");
                    const SettingsWidgets::CheckItem textItems[] = {
                        { "Duotone##prTxtDuo", &settings->prTextDuotone },
                        { "Outline##prTxtOl",  &settings->prTextOutline },
                        { "Shadow##prTxtSh",   &settings->prTextShadow },
                    };
                    SettingsWidgets::CheckboxGrid(textItems, IM_ARRAYSIZE(textItems));
                    if (settings->prTextOutline) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##prTxtOlA", &settings->prTextOutlineOpacity, 0, 255, "Outline Opacity %d");
                    }

                    if (settings->prShowValue && !prPennant) {
                        ImGui::TextDisabled("Value Position");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##prValueOffsetX", &settings->prValueOffsetX, -100, 100, "Value X %d px");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##prValueOffsetY", &settings->prValueOffsetY, -100, 100, "Value Y %d px");
                        if (ImGui::Button("Reset Value Offset##prValueOffsetReset")) {
                            settings->prValueOffsetX = 0;
                            settings->prValueOffsetY = 0;
                        }
                    }
                    ImGui::Spacing();
                }

                if (PartHeader part{"Colors", "PRColors", true}; part.open) {
                    struct ResistColor { const char* label; std::uint32_t* argb; };
                    const ResistColor resistColors[] = {
                        { "Armor##prArmor",     &settings->prArmorColor },
                        { "Phys Res##prPhys",   &settings->prDmgResistColor },
                        { "Fire##prFire",       &settings->prFireColor },
                        { "Frost##prFrost",     &settings->prFrostColor },
                        { "Shock##prShock",     &settings->prShockColor },
                        { "Magic##prMagic",     &settings->prMagicColor },
                        { "Poison##prPoison",   &settings->prPoisonColor },
                        { "Disease##prDisease", &settings->prDiseaseColor },
                        { "Speed##prSpeed",     &settings->prSpeedColor },
                    };
                    const int colorCount = settings->prShowSpeed ? IM_ARRAYSIZE(resistColors) : IM_ARRAYSIZE(resistColors) - 1;
                    for (int i = 0; i < colorCount; ++i) {
                        if (i % 4 != 0) ImGui::SameLine(0.0f, 16.0f);
                        c = ColorUtils::ArgbToVec4(*resistColors[i].argb);
                        if (ImGui::ColorEdit4(resistColors[i].label, reinterpret_cast<float*>(&c), kArgb))
                            *resistColors[i].argb = ColorUtils::Vec4ToArgb(c);
                    }
                    ImGui::Spacing();
                }
            }

            ImGui::Spacing();
            ImGui::Unindent(10);
        }

        bool resourcesOpen = (s_phSel == 3);

        if (resourcesOpen) {
            ImGui::Indent(10);
            ImGui::Spacing();

            ImGui::Checkbox("Enable Widget##presEnable", &settings->enablePlayerResourcesWidget);
            ImGui::Checkbox("Use HUD Visibility Trigger##presHVTrigger", &settings->hvTriggerPlayerResources);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("When enabled, the widget fades in when gold or carry weight changes,\nthen fades out after the HUD Visibility delay.");

            if (settings->enablePlayerResourcesWidget) {
                static constexpr ImGuiColorEditFlags kArgb = ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview;
                static const char* kBgStyles[] = { "Solid", "Fade" };
                static const char* kFadeModes[] = { "Fade Right", "Fade Left", "Fade Down", "Fade Up",
                                                    "Center Out", "Edge Origin", "Diagonal TL", "Diagonal BL" };
                ImVec4 c;
                ImGui::Spacing();

                if (PartHeader part{"General", "PRESGeneral", true}; part.open) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##presPosX", &settings->presPosX, 0, static_cast<int>(displaySize.x), "Pos X %d"))
                    PlayerHUDResources::ForceReposition();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##presPosY", &settings->presPosY, 0, static_cast<int>(displaySize.y), "Pos Y %d"))
                    PlayerHUDResources::ForceReposition();

                ImGui::Spacing();
                    ImGui::TextDisabled("Items");
                    const SettingsWidgets::CheckItem itemToggles[] = {
                        { "Carry Weight##presCW",          &settings->presShowCarryWeight },
                        { "Gold##presGold",                &settings->presShowGold },
                        { "Time##presTime",                &settings->presShowTime },
                        { "Weather/Location##presWeather", &settings->presShowWeather },
                    };
                    SettingsWidgets::CheckboxGrid(itemToggles, IM_ARRAYSIZE(itemToggles));

                    if (settings->presShowTime || settings->presShowWeather) {
                        ImGui::TextDisabled("Options");
                        if (settings->presShowTime)
                            ImGui::Checkbox("24-Hour Clock##pres24Hour", &settings->pres24HourTime);
                        if (settings->presShowTime && settings->presShowWeather)
                            ImGui::SameLine(0.0f, 16.0f);
                        if (settings->presShowWeather) {
                            ImGui::Checkbox("Separate Weather Window##presLocSep", &settings->presLocSeparate);
                            if (ImGui::IsItemHovered())
                                ImGui::SetTooltip("Draw Weather / Location in its own draggable window\ninstead of inline with the other resources.");
                }
                }

                ImGui::Spacing();
                }

                if (PartHeader part{"Layout", "PRESLayout", true}; part.open) {
                    const char* presLayoutItems[] = { "Vertical", "Horizontal" };
                    SettingsWidgets::SegmentedPicker("##presLayout", &settings->presLayout, presLayoutItems, 2);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##presSpacing", &settings->presSpacing, 0, 40, "Spacing %d px");
                ImGui::Spacing();
                        }

                if (PartHeader part{"Background", "PRESBackground", true}; part.open) {
                    c = ColorUtils::ArgbToVec4(settings->presBgColor);
                    if (ImGui::ColorEdit4("Background##presBgCol", reinterpret_cast<float*>(&c), kArgb))
                        settings->presBgColor = ColorUtils::Vec4ToArgb(c);
                    SettingsWidgets::SegmentedPicker("Background Style##presBgStyle", &settings->presBgStyle, kBgStyles, IM_ARRAYSIZE(kBgStyles));
                    if (settings->presBgStyle == 1) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::Combo("##presFadeMode", &settings->presFadeMode, kFadeModes, IM_ARRAYSIZE(kFadeModes));
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##presFadeAnchor", &settings->presFadeAnchor, 0, 60, "Solid Anchor %d%%");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##presFadeLength", &settings->presFadeLength, 10, 100, "Fade Length %d%%");
                        }
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##presBgPad", &settings->presBgPadding, 0, 24, "Padding %d px");
                    ImGui::Spacing();
                        }

                if (PartHeader part{"Icon", "PRESIcon", true}; part.open) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##presIconSize", &settings->presIconSize, 0, 128, settings->presIconSize == 0 ? "Icon Size Auto" : "Icon Size %d");

                    struct IconColor { const char* label; std::uint32_t* argb; bool shown; };
                    const IconColor iconColors[] = {
                        { "Carry##presCarryCol",     &settings->presCarryColor,   settings->presShowCarryWeight },
                        { "Gold##presGoldCol",       &settings->presGoldColor,    settings->presShowGold },
                        { "Time##presTimeCol",       &settings->presTimeColor,    settings->presShowTime },
                        { "Weather##presWeatherCol", &settings->presWeatherColor, settings->presShowWeather },
                    };
                    bool first = true;
                    for (const auto& ic : iconColors) {
                        if (!ic.shown) continue;
                        if (!first) ImGui::SameLine(0.0f, 16.0f);
                        first = false;
                        c = ColorUtils::ArgbToVec4(*ic.argb);
                        if (ImGui::ColorEdit4(ic.label, reinterpret_cast<float*>(&c), kArgb))
                            *ic.argb = ColorUtils::Vec4ToArgb(c);
                    }
                    ImGui::Spacing();
                }

                if (PartHeader part{"Text", "PRESText", true}; part.open) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                        float presFs = settings->presFontScale;
                        if (ImGui::SliderFloat("##presFontScale", &presFs, 0.5f, 2.0f, "Font Scale %.2f"))
                            settings->presFontScale = presFs;
                    c = ColorUtils::ArgbToVec4(settings->presTextColor);
                    if (ImGui::ColorEdit4("Text Color##presTextCol", reinterpret_cast<float*>(&c), kArgb))
                        settings->presTextColor = ColorUtils::Vec4ToArgb(c);
                    if (settings->presShowWeather) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##presLocMax", &settings->presLocMaxChars, 0, 60,
                            settings->presLocMaxChars == 0 ? "Location Name: No Limit" : "Location Name Max %d chars");
                }

                ImGui::Spacing();
                }

                const bool locWindowShown = settings->presShowWeather && settings->presLocSeparate;
                if (PartHeader part{"Weather Window", "PRESWeatherWindow", locWindowShown}; part.open) {

                ImGui::Checkbox("Use HUD Visibility Trigger##hvTriggerPlayerLocation", &settings->hvTriggerPlayerLocation);
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("When enabled, the Weather / Location window fades in on a\nweather or location change, then fades out on its own timer\n(independent of the Resources widget).");
                    ImGui::SameLine(0.0f, 16.0f);
                    if (ImGui::Checkbox("Right Align##presLocAlignR", &settings->presLocAlignRight))
                        PlayerHUDResources::ForceReposition();

                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##presLocPosX", &settings->presLocPosX, 0, static_cast<int>(displaySize.x), "Pos X %d"))
                        PlayerHUDResources::ForceReposition();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##presLocPosY", &settings->presLocPosY, 0, static_cast<int>(displaySize.y), "Pos Y %d"))
                        PlayerHUDResources::ForceReposition();

                    ImGui::TextDisabled("Background");
                    c = ColorUtils::ArgbToVec4(settings->presLocBgColor);
                    if (ImGui::ColorEdit4("Background##presLocBgCol", reinterpret_cast<float*>(&c), kArgb))
                            settings->presLocBgColor = ColorUtils::Vec4ToArgb(c);
                    SettingsWidgets::SegmentedPicker("##presLocBgStyle", &settings->presLocBgStyle, kBgStyles, IM_ARRAYSIZE(kBgStyles));
                    if (settings->presLocBgStyle == 1) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::Combo("##presLocFadeMode", &settings->presLocFadeMode, kFadeModes, IM_ARRAYSIZE(kFadeModes));
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##presLocFadeAnchor", &settings->presLocFadeAnchor, 0, 60, "Solid Anchor %d%%");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##presLocFadeLength", &settings->presLocFadeLength, 10, 100, "Fade Length %d%%");
                    }
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##presLocBgPad", &settings->presLocBgPadding, 0, 24, "Padding %d px");

                    ImGui::TextDisabled("Icon Backdrop");
                    ImGui::Checkbox("Diamond##presLocIconDiamond", &settings->presLocIconDiamond);
                    if (settings->presLocIconDiamond) {
                        ImGui::SameLine(0.0f, 16.0f);
                        c = ColorUtils::ArgbToVec4(settings->presLocIconDiamondColor);
                        if (ImGui::ColorEdit4("Fill##presLocIconDiamondColor", reinterpret_cast<float*>(&c), kArgb))
                            settings->presLocIconDiamondColor = ColorUtils::Vec4ToArgb(c);
                        ImGui::SameLine(0.0f, 16.0f);
                        c = ColorUtils::ArgbToVec4(settings->presLocIconDiamondBorderColor);
                        if (ImGui::ColorEdit4("Border##presLocIconDiamondBorderColor", reinterpret_cast<float*>(&c), kArgb))
                            settings->presLocIconDiamondBorderColor = ColorUtils::Vec4ToArgb(c);
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##presLocIconDiamondBorderWidth", &settings->presLocIconDiamondBorderWidth, 0, 6, "Border Width %d px");
                        }
                    ImGui::Spacing();
                    }
            }

            ImGui::Spacing();
            ImGui::Unindent(10);
        }

        if (s_phSel == 4) {
            ImGui::Indent(10);
            ImGui::Spacing();

            ImGui::Checkbox("Enable Widget##phSurvivalEnable", &settings->enablePlayerSurvivalWidget);

            ImGui::Checkbox("Stacking Warning##phSurvStackWarn", &settings->phSurvivalStackWarning);
            if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Warns you if two survival mods clash.");

            if (settings->enablePlayerSurvivalWidget) {
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextDisabled("Preset Styles");
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Presets also change Shared Style, so Supplies and Environment change too.");
                ImGui::Spacing();
                {
                    static int presetIndex = 0;
                    static constexpr const char* presetNames[] = {
                        "Default", "Compact", "Vivid", "Minimal", "Arc"
                    };
                    static_assert(IM_ARRAYSIZE(presetNames) == PlayerHUDSurvivalPresets::kPresets.size());
                    if (SettingsWidgets::SegmentedPicker("##phSurvPreset", &presetIndex, presetNames, IM_ARRAYSIZE(presetNames)))
                        PlayerHUDSurvivalPresets::ApplyPreset(*settings, static_cast<std::size_t>(presetIndex));
                }

                static constexpr ImGuiColorEditFlags kArgb = ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview;
                constexpr int kIndicatorNone = 2;
                constexpr int kIndicatorPips = 0;
                constexpr int kIndicatorArc  = 3;
                ImVec4 c;

                ImGui::Spacing();

                if (PartHeader part{"General", "SURVGeneral", true}; part.open) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##phSurvivalPosX", &settings->phSurvivalPosX, 0, static_cast<int>(displaySize.x), "Pos X %d"))
                        PlayerHUDSurvival::ForceReposition();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##phSurvivalPosY", &settings->phSurvivalPosY, 0, static_cast<int>(displaySize.y), "Pos Y %d"))
                        PlayerHUDSurvival::ForceReposition();
                ImGui::Spacing();
                    ImGui::TextDisabled("Show");
                    const SettingsWidgets::CheckItem showItems[] = {
                        { "Icon Fill##phSurvFill",           &settings->phSurvivalIconFill },
                        { "Label##phSurvShowLabel",          &settings->phSurvivalShowLabel },
                        { "Percentage##phSurvPercentage",    &settings->phSurvivalShowPercentage },
                        { "Stage##phSurvShowStage",          &settings->phSurvivalShowStage },
                    };
                    SettingsWidgets::CheckboxGrid(showItems, IM_ARRAYSIZE(showItems));

                    static constexpr const char* indicatorNames[] = { "None", "Pips", "Progress Bar", "Arc" };
                    static constexpr int indicatorValues[] = { kIndicatorNone, kIndicatorPips, 1, kIndicatorArc };
                    int indicatorPick = 0;
                    for (int i = 0; i < IM_ARRAYSIZE(indicatorValues); ++i)
                        if (indicatorValues[i] == settings->phSurvivalIndicatorStyle) indicatorPick = i;
                    if (SettingsWidgets::SegmentedPicker("Indicator##phSurvIndStyle", &indicatorPick, indicatorNames, IM_ARRAYSIZE(indicatorNames)))
                        settings->phSurvivalIndicatorStyle = indicatorValues[indicatorPick];

                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phSurvivalHideBelowStage", &settings->phSurvivalHideBelowStage, 0, 5, "Auto-Hide Below Stage %d");
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("Hide cards below the selected stage.\n0 keeps all cards visible.");
                    ImGui::Spacing();
                }

                if (PartHeader part{"Layout", "SURVLayout", true}; part.open) {
                    static constexpr const char* styleNames[] = { "Standard", "Compact" };
                    SettingsWidgets::SegmentedPicker("Style##phSurvStyle", &settings->phSurvivalStyle, styleNames, IM_ARRAYSIZE(styleNames));
                    static constexpr const char* directionNames[] = { "Horizontal", "Vertical" };
                    SettingsWidgets::SegmentedPicker("Direction##phSurvDir", &settings->phSurvivalDirection, directionNames, IM_ARRAYSIZE(directionNames));
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phSurvivalCardW", &settings->phSurvivalCardWidth, 40, 300, "Card Width %d px");
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phSurvivalCardSpacing", &settings->phSurvivalCardSpacing, 0, 60, "Card Spacing %d px");
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phSurvPaddingX", &settings->phSurvivalInnerPaddingX,
                                     -1, 40, settings->phSurvivalInnerPaddingX < 0 ? "Padding X Default" : "Padding X %d px");
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phSurvPaddingY", &settings->phSurvivalInnerPaddingY,
                                     -1, 40, settings->phSurvivalInnerPaddingY < 0 ? "Padding Y Default" : "Padding Y %d px");
                    ImGui::Spacing();
                }

                if (PartHeader part{"Background", "SURVBackground", true}; part.open) {
                    const SettingsWidgets::CheckItem bgItems[] = {
                        { "Border##phSurvBorder",       &settings->phSurvivalShowBorder },
                        { "Duotone##phSurvBgDuotone",   &settings->phSurvivalBgDuotone },
                        { "Texture##phSurvBgTexture",   &settings->phSurvivalBgTexture },
                    };
                    SettingsWidgets::CheckboxGrid(bgItems, IM_ARRAYSIZE(bgItems));
                    c = ColorUtils::ArgbToVec4(settings->phSurvivalBgColor);
                    if (ImGui::ColorEdit4("Card BG##phSurvBg", reinterpret_cast<float*>(&c), kArgb))
                        settings->phSurvivalBgColor = ColorUtils::Vec4ToArgb(c);
                    if (settings->phSurvivalShowBorder) {
                ImGui::SameLine();
                        c = ColorUtils::ArgbToVec4(settings->phSurvivalBorderColor);
                        if (SettingsWidgets::ColorEdit4("Border Color##phSurvBorderColor", reinterpret_cast<float*>(&c), kArgb))
                            settings->phSurvivalBorderColor = ColorUtils::Vec4ToArgb(c);
                }
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phSurvivalBgRadius", &settings->phSurvivalBgCornerRadius, 0, 40, "Corner Radius %d px");
                    if (settings->phSurvivalShowBorder) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderFloat("##phSurvBorderWidth", &settings->phSurvivalBorderWidth, 0.5f, 6.0f, "Border Width %.1f px");
                }

                ImGui::Spacing();
                }

                if (PartHeader part{"Icon", "SURVIcon", true}; part.open) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phSurvivalIconSz", &settings->phSurvivalIconSize, 8, 96, "Icon Size %d px");
                    ImGui::TextDisabled("Icon Depth is in Shared Style.");

                ImGui::Spacing();
                }

                if (PartHeader part{"Indicator", "SURVIndicator", settings->phSurvivalIndicatorStyle != kIndicatorNone}; part.open) {
                    if (settings->phSurvivalIndicatorStyle == kIndicatorPips) {
                        static constexpr const char* pipNames[] = { "Circle", "Diamond" };
                        SettingsWidgets::SegmentedPicker("Pip Design##phSurvPip", &settings->phSurvivalPipShape, pipNames, IM_ARRAYSIZE(pipNames));
                    }
                    if (settings->phSurvivalIndicatorStyle == kIndicatorArc) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##phSurvArcSweep", &settings->phSurvivalArcSweep, 1, 360, "Sweep %d deg");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##phSurvArcRotation", &settings->phSurvivalArcRotation, 0, 360, "Rotation %d deg");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderFloat("##phSurvArcRadius", &settings->phSurvivalArcRadius, 4.0f, 80.0f, "Radius %.1f px");
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderFloat("##phSurvArcThickness", &settings->phSurvivalArcThickness, 0.5f, 12.0f, "Thickness %.1f px");
                    }
                    ImGui::TextDisabled("Indicator Depth");
                    const SettingsWidgets::CheckItem depthItems[] = {
                        { "Duotone##phSurvIndDuotone",     &settings->phSurvivalIndicatorDuotone },
                        { "Glow##phSurvIndGlow",           &settings->phSurvivalIndicatorGlow },
                        { "Highlight##phSurvIndHighlight", &settings->phSurvivalIndicatorHighlight },
                        { "Shadow##phSurvIndShadow",       &settings->phSurvivalIndicatorShadow },
                    };
                    SettingsWidgets::CheckboxGrid(depthItems, IM_ARRAYSIZE(depthItems));
                    ImGui::Spacing();
                }

                const bool textShown = settings->phSurvivalShowStage || settings->phSurvivalShowPercentage;
                if (PartHeader part{"Text", "SURVText", textShown}; part.open) {
                    if (settings->phSurvivalShowStage) {
                        int stageScaleInt = static_cast<int>(settings->phSurvivalStageScale * 100);
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        if (ImGui::SliderInt("##phSurvStageScale", &stageScaleInt, 40, 200, "Stage Scale %d%%"))
                            settings->phSurvivalStageScale = static_cast<float>(stageScaleInt) / 100.0f;
                    }
                    if (settings->phSurvivalShowPercentage) {
                        int percentageScaleInt = static_cast<int>(settings->phSurvivalPercentageScale * 100);
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        if (ImGui::SliderInt("##phSurvPercentageScale", &percentageScaleInt, 30, 200, "Percentage Scale %d%%"))
                            settings->phSurvivalPercentageScale = static_cast<float>(percentageScaleInt) / 100.0f;
                    }
                    ImGui::TextDisabled("Label color, scale and Text Depth are in Shared Style.");
                    ImGui::Spacing();
                }

                if (PartHeader part{"Colors", "SURVColors", true}; part.open) {
                    struct NeedColor { const char* label; std::uint32_t* argb; const char* tooltip; };
                    const NeedColor needColors[] = {
                        { "Cold##phSurvCold",       &settings->phSurvivalColdColor,    "Also used by Environment." },
                        { "Fatigue##phSurvFatigue", &settings->phSurvivalFatigueColor, nullptr },
                        { "Hunger##phSurvHunger",   &settings->phSurvivalHungerColor,  nullptr },
                        { "Thirst##phSurvThirst",   &settings->phSurvivalThirstColor,  nullptr },
                    };
                    for (int i = 0; i < IM_ARRAYSIZE(needColors); ++i) {
                        if (i != 0) ImGui::SameLine();
                        c = ColorUtils::ArgbToVec4(*needColors[i].argb);
                        if (ImGui::ColorEdit4(needColors[i].label, reinterpret_cast<float*>(&c), kArgb))
                            *needColors[i].argb = ColorUtils::Vec4ToArgb(c);
                        if (needColors[i].tooltip && ImGui::IsItemHovered())
                            ImGui::SetTooltip("%s", needColors[i].tooltip);
                    }
                    ImGui::Spacing();
                }

                if (PartHeader part{"Fine Adjustments", "SURVFine", true}; part.open) {
                    static int selectedElement = 0;
                    const bool available[] = { true, settings->phSurvivalShowLabel,
                                               settings->phSurvivalShowStage, settings->phSurvivalIndicatorStyle != kIndicatorNone,
                                               settings->phSurvivalShowPercentage };
                    if (!available[selectedElement]) selectedElement = 0;
                    const char* elementNames[] = { "Icon", "Label", "Stage", "Indicator", "Percentage" };
                    std::int32_t* offsetX[] = { &settings->phSurvivalIconOffsetX, &settings->phSurvivalLabelOffsetX,
                                               &settings->phSurvivalStageOffsetX, &settings->phSurvivalIndicatorOffsetX,
                                               &settings->phSurvivalPercentageOffsetX };
                    std::int32_t* offsetY[] = { &settings->phSurvivalIconOffsetY, &settings->phSurvivalLabelOffsetY,
                                               &settings->phSurvivalStageOffsetY, &settings->phSurvivalIndicatorOffsetY,
                                               &settings->phSurvivalPercentageOffsetY };
                    for (int i = 0; i < IM_ARRAYSIZE(elementNames); ++i) {
                        if (i > 0 && i != 4) ImGui::SameLine();
                        ImGui::PushID(i);
                        ImGui::BeginDisabled(!available[i]);
                        ImGui::RadioButton(elementNames[i], &selectedElement, i);
                        ImGui::EndDisabled();
                        ImGui::PopID();
                    }
                    DrawPositionSlider("##phSurvElementX", *offsetX[selectedElement], -300, 300, "X %d px");
                    DrawPositionSlider("##phSurvElementY", *offsetY[selectedElement], -300, 300, "Y %d px");
                    if (ImGui::Button("Reset Selected##phSurvPlacement")) {
                        *offsetX[selectedElement] = 0;
                        *offsetY[selectedElement] = 0;
                    }
                    if (settings->phSurvivalIconFill)
                        ImGui::TextDisabled("Icon Fill follows the icon offsets.");
                    ImGui::Spacing();
                }

                DrawSurvivalSharedStyle(settings);
            }
            ImGui::Unindent(10);
        }

        if (s_phSel == 5) {
            ImGui::Indent(10);
            ImGui::Spacing();

            ImGui::Checkbox("Enable Widget##phSuppliesEnable", &settings->phSuppliesEnable);
            ImGui::Checkbox("Use HUD Visibility Trigger##phSupHVTrigger", &settings->hvTriggerPlayerSupplies);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("When enabled, the widget fades in when a supply count changes,\nstays while a needed supply is at zero, then fades out after the HUD Visibility delay.");

            if (settings->phSuppliesEnable) {
                static constexpr ImGuiColorEditFlags kArgb = ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview;
                constexpr int kPennantStyle = 1;
                const bool suppliesPennant = settings->phSuppliesStyle == kPennantStyle;
                ImVec4 c;
                ImGui::Spacing();

                if (PartHeader part{"General", "SUPGeneral", true}; part.open) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##phSuppliesPosX", &settings->phSuppliesPosX, 0, static_cast<int>(displaySize.x), "Pos X %d"))
                        PlayerHUDSupplies::ForceReposition();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##phSuppliesPosY", &settings->phSuppliesPosY, 0, static_cast<int>(displaySize.y), "Pos Y %d"))
                        PlayerHUDSupplies::ForceReposition();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##phSuppliesScale", &settings->phSuppliesScale, 50, 200, "Scale %d%%"))
                        PlayerHUDSupplies::ForceReposition();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phSuppliesEmpty", &settings->phSuppliesEmptyOpacity, 0, 100, "Empty Opacity %d%%");
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("Supplies you have none of. 0 hides them.");

                    ImGui::Spacing();
                    ImGui::TextDisabled("Show");
                    if (ImGui::Checkbox("Change Messages##phSuppliesMsg", &settings->phSuppliesShowMessages))
                        PlayerHUDSupplies::ForceReposition();
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("+2 Food");
                    if (!suppliesPennant) {
                        ImGui::SameLine(0.0f, 16.0f);
                        if (ImGui::Checkbox("Names##phSuppliesNames", &settings->phSuppliesShowNames))
                            PlayerHUDSupplies::ForceReposition();
                    }
                    if (settings->phSuppliesShowMessages) {
                        static const char* const popupSpots[] = { "At Item", "List End" };
                        SettingsWidgets::SegmentedPicker("Message Popup##phSupPopup", &settings->phSuppliesPopup, popupSpots, 2);
                }
                ImGui::Spacing();
                    }

                if (PartHeader part{"Layout", "SUPLayout", true}; part.open) {
                    static const char* const supplyStyles[] = { "Quick List", "Pennant" };
                    if (SettingsWidgets::SegmentedPicker("Style##phSupStyle", &settings->phSuppliesStyle, supplyStyles, 2))
                        PlayerHUDSupplies::ForceReposition();
                    if (suppliesPennant) {
                        static const char* const clothDirs[] = { "Auto", "Down", "Up", "Left", "Right" };
                        if (SettingsWidgets::SegmentedPicker("Cloth Direction##phSupCloth", &settings->phSuppliesClothDir, clothDirs, 5))
                            PlayerHUDSupplies::ForceReposition();
                    }
                    const int oldAnchor = settings->phSuppliesAnchor;
                    if (SettingsWidgets::FlowLayoutRows("phSuppliesFlow", &settings->phSuppliesLayout, &settings->phSuppliesAnchor,
                                                        &settings->phSuppliesMaxItems, &settings->phSuppliesWrapAfter, 5))
                        PlayerHUDSupplies::ForceReposition();
                    if (settings->phSuppliesAnchor != oldAnchor)
                        PlayerHUDSupplies::KeepPlaceOnAnchorChange(oldAnchor);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##phSuppliesSpacing", &settings->phSuppliesSpacing, 0, 60, "Spacing %d px"))
                        PlayerHUDSupplies::ForceReposition();
                    ImGui::Spacing();
                }

                if (PartHeader part{"Background", "SUPBackground", true}; part.open) {
                    struct BackColor { const char* label; std::uint32_t* argb; };
                    const BackColor backColors[] = {
                        { "BG##phSupBack",     &settings->phSuppliesBgColor },
                        { "Border##phSupBack", &settings->phSuppliesBorderColor },
                        { "Strip##phSupBack",  &settings->phSuppliesStripColor },
                    };
                    for (int i = 0; i < IM_ARRAYSIZE(backColors); ++i) {
                        if (i != 0) ImGui::SameLine();
                        c = ColorUtils::ArgbToVec4(*backColors[i].argb);
                        if (ImGui::ColorEdit4(backColors[i].label, reinterpret_cast<float*>(&c), kArgb))
                            *backColors[i].argb = ColorUtils::Vec4ToArgb(c);
                    }
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phSupBorderW", &settings->phSuppliesBorderWidth, 0, 6, "Border Width %d px");
                    if (!suppliesPennant) {
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        ImGui::SliderInt("##phSupRadius", &settings->phSuppliesCornerRadius, 0, 50, "Corner Radius %d%%");
                    }
                    ImGui::Spacing();
                }

                const bool supTextShown = (!suppliesPennant && settings->phSuppliesShowNames) || settings->phSuppliesShowMessages;
                if (PartHeader part{"Text", "SUPText", supTextShown}; part.open) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##phSuppliesNameScale", &settings->phSuppliesNameScale, 40, 200, "Name Scale %d%%"))
                        PlayerHUDSupplies::ForceReposition();
                    ImGui::Spacing();
                }

                if (PartHeader part{"Colors", "SUPColors", true}; part.open) {
                        struct SupplyColor { const char* label; std::uint32_t* argb; };
                        const SupplyColor supplyColors[] = {
                        { "Dirty Water##phSupCol", &settings->phSuppliesDirtyWaterColor },
                        { "Drinks##phSupCol",      &settings->phSuppliesDrinksColor },
                        { "Firewood##phSupCol",    &settings->phSuppliesFirewoodColor },
                            { "Food##phSupCol",        &settings->phSuppliesFoodColor },
                            { "Tents##phSupCol",       &settings->phSuppliesTentsColor },
                            { "Torches##phSupCol",     &settings->phSuppliesTorchesColor },
                        { "Waterskin##phSupCol",   &settings->phSuppliesWaterskinColor },
                        };
                        for (int i = 0; i < IM_ARRAYSIZE(supplyColors); ++i) {
                            constexpr int kColorsPerRow = 4;
                            if (i % kColorsPerRow != 0) ImGui::SameLine();
                        c = ColorUtils::ArgbToVec4(*supplyColors[i].argb);
                        if (ImGui::ColorEdit4(supplyColors[i].label, reinterpret_cast<float*>(&c), kArgb))
                                *supplyColors[i].argb = ColorUtils::Vec4ToArgb(c);
                        }
                    ImGui::Spacing();
                    }

                DrawSurvivalSharedStyle(settings);
            }
            ImGui::Unindent(10);
        }

        if (s_phSel == 6) {
            ImGui::Indent(10);
                        ImGui::Spacing();

            ImGui::Checkbox("Enable Widget##phEnvEnable", &settings->phEnvEnable);
                    if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Only shows while a survival mod is active.");
                if (settings->phEnvEnable) {
                    static constexpr ImGuiColorEditFlags kArgb = ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview;
                    ImVec4 c;
                ImGui::Spacing();

                if (PartHeader part{"General", "ENVGeneral", true}; part.open) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##phEnvPosX", &settings->phEnvPosX, 0, static_cast<int>(displaySize.x), "Pos X %d"))
                        PlayerHUDEnvironment::ForceReposition();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##phEnvPosY", &settings->phEnvPosY, 0, static_cast<int>(displaySize.y), "Pos Y %d"))
                        PlayerHUDEnvironment::ForceReposition();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##phEnvScale", &settings->phEnvScale, 50, 200, "Scale %d%%"))
                        PlayerHUDEnvironment::ForceReposition();

                    ImGui::Spacing();
                    ImGui::TextDisabled("Hide While Shown");
                    const SettingsWidgets::CheckItem hideItems[] = {
                        { "Cold Need##phEnvHideCold", &settings->phEnvHideColdNeed,
                          "Cold shows here, so Needs drops its Cold or Exposure card." },
                        { "Resources Weather##phEnvHideWeather", &settings->phEnvHideResourcesWeather,
                          "Weather shows here, so the Resources widget hides it. Place names stay." },
                    };
                    SettingsWidgets::CheckboxGrid(hideItems, IM_ARRAYSIZE(hideItems));
                    ImGui::Spacing();
                }

                if (PartHeader part{"Colors", "ENVColors", true}; part.open) {
                    c = ColorUtils::ArgbToVec4(settings->phSurvivalColdColor);
                    if (ImGui::ColorEdit4("Cold##phEnvCold", reinterpret_cast<float*>(&c), kArgb))
                        settings->phSurvivalColdColor = ColorUtils::Vec4ToArgb(c);
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("Also changes Cold in Needs.");
                    ImGui::SameLine();
                    c = ColorUtils::ArgbToVec4(settings->phSurvivalFireColor);
                    if (ImGui::ColorEdit4("Fire##phEnvFire", reinterpret_cast<float*>(&c), kArgb))
                        settings->phSurvivalFireColor = ColorUtils::Vec4ToArgb(c);
                    ImGui::Spacing();
                }

                DrawSurvivalSharedStyle(settings);
            }

            ImGui::Unindent(10);
        }

        if (s_phSel == 7) {
            ImGui::Indent(10);
            ImGui::Spacing();

            ImGui::Checkbox("Enable Widget##phDiseaseEnable", &settings->enablePlayerDiseaseWidget);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Shows contracted diseases (Rockjoint, Ataxia, etc.). Empty when healthy.\nSeverity (Severe / Crippling) shows when Survival Mode is active.");
            ImGui::Checkbox("Hide in Combat##phDiseaseHideInCombat", &settings->phDiseaseHideInCombat);

            if (settings->enablePlayerDiseaseWidget) {
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextDisabled("Preset Styles");
                ImGui::Spacing();
                {
                    static int presetIndex = 0;
                    static constexpr const char* presetNames[] = {
                        "Default", "Compact", "Minimal", "Grouped"
                    };
                    if (SettingsWidgets::SegmentedPicker("##phDiseasePreset", &presetIndex, presetNames, IM_ARRAYSIZE(presetNames)))
                        PlayerHUDDiseasePresets::ApplyPreset(*settings, static_cast<std::size_t>(presetIndex));
                }

                static constexpr ImGuiColorEditFlags kArgb = ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview;
                ImVec4 c;

                ImGui::Spacing();

                if (PartHeader part{"General", "DISGeneral", true}; part.open) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##phDiseasePosX", &settings->phDiseasePosX, 0, static_cast<int>(displaySize.x), "Pos X %d"))
                        PlayerHUDDisease::ForceReposition();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##phDiseasePosY", &settings->phDiseasePosY, 0, static_cast<int>(displaySize.y), "Pos Y %d"))
                        PlayerHUDDisease::ForceReposition();
                ImGui::Spacing();
                    ImGui::TextDisabled("Show");
                    static constexpr const char* kStagedOnly = "Needs a staged disease backend.";
                    const SettingsWidgets::CheckItem showItems[] = {
                        { "Alarm Pulse##phDiseaseShowBorder", &settings->phDiseaseShowBorder,
                          "Pulse at the highest disease stage.\nUses the card above 1% BG opacity, otherwise the icon.\nGrouped glows behind the pips instead." },
                        { "Magnitude##phDiseaseShowMagnitude", &settings->phDiseaseShowMagnitude },
                        { "Name##phDiseaseShowLabel",          &settings->phDiseaseShowLabel },
                        { "Pips##phDiseaseShowPips",           &settings->phDiseaseShowPips, kStagedOnly },
                        { "Severity##phDiseaseShowStage",      &settings->phDiseaseShowStage, kStagedOnly },
                    };
                    SettingsWidgets::CheckboxGrid(showItems, IM_ARRAYSIZE(showItems));

                    ImGui::TextDisabled("Behavior");
                    const SettingsWidgets::CheckItem behaviorItems[] = {
                        { "Grouped##phDiseaseGrouped", &settings->phDiseaseGrouped,
                          "One card with a total count. Shows the most recently changed disease,\nor the worst one after loading or a cure." },
                        { "Idle Collapse##phDiseaseIdleCollapse", &settings->phDiseaseIdleCollapse,
                          "Hides names and severity after five seconds without changes.\nGrouped: keeps the badge. Individual: keeps small icons." },
                    };
                    SettingsWidgets::CheckboxGrid(behaviorItems, IM_ARRAYSIZE(behaviorItems));
                    ImGui::Spacing();
                }

                if (PartHeader part{"Layout", "DISLayout", true}; part.open) {

                static const char* kStyles[] = { "Standard", "Compact" };
                SettingsWidgets::SegmentedPicker("Card Style##phDiseaseStyle", &settings->phDiseaseStyle, kStyles, 2);
                static const char* kDirs[] = { "Horizontal", "Vertical" };
                SettingsWidgets::SegmentedPicker("Direction##phDiseaseDir", &settings->phDiseaseDirection, kDirs, 2);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phDiseaseCardW", &settings->phDiseaseCardWidth, 40, 300, "Card Width %d px");
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phDiseaseCardSpace", &settings->phDiseaseCardSpacing, 0, 60, "Card Spacing %d px");
                    ImGui::Spacing();
                }

                if (PartHeader part{"Background", "DISBackground", true}; part.open) {
                    c = ColorUtils::ArgbToVec4(settings->phDiseaseBgColor);
                    if (ImGui::ColorEdit4("Card BG##phDiseaseBg", reinterpret_cast<float*>(&c), kArgb))
                        settings->phDiseaseBgColor = ColorUtils::Vec4ToArgb(c);
                    const SettingsWidgets::CheckItem bgItems[] = {
                        { "Border##phDiseaseBgBorder",   &settings->phDiseaseBgBorder },
                        { "Duotone##phDiseaseBgDuotone", &settings->phDiseaseBgDuotone },
                        { "Texture##phDiseaseBgTexture", &settings->phDiseaseBgTexture },
                    };
                    SettingsWidgets::CheckboxGrid(bgItems, IM_ARRAYSIZE(bgItems));
                    if (settings->phDiseaseBgBorder) {
                        c = ColorUtils::ArgbToVec4(settings->phDiseaseBgBorderColor);
                        if (ImGui::ColorEdit4("Border Color##phDiseaseBgBorderC", reinterpret_cast<float*>(&c), kArgb))
                            settings->phDiseaseBgBorderColor = ColorUtils::Vec4ToArgb(c);
                    }
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phDiseaseBgRadius", &settings->phDiseaseBgCornerRadius, 0, 40, "Corner Radius %d px");
                    ImGui::Spacing();
                }

                if (PartHeader part{"Icon", "DISIcon", true}; part.open) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phDiseaseIconSz", &settings->phDiseaseIconSize, 8, 96, "Icon Size %d px");
                    c = ColorUtils::ArgbToVec4(settings->phDiseaseIconBgColor);
                    if (ImGui::ColorEdit4("Icon BG##phDiseaseIconBg", reinterpret_cast<float*>(&c), kArgb))
                        settings->phDiseaseIconBgColor = ColorUtils::Vec4ToArgb(c);

                    ImGui::TextDisabled("Icon Depth");
                    const SettingsWidgets::CheckItem depthItems[] = {
                        { "Border##phDiseaseIconBorder", &settings->phDiseaseIconBorder,
                          "Box lines and severity ring around the Icon BG.\nTurn off with a transparent Icon BG for a bare icon." },
                        { "Duotone##phDiseaseIconDuo",   &settings->phDiseaseIconDuotone },
                        { "Gloss##phDiseaseIconGloss",   &settings->phDiseaseIconGloss },
                        { "Glow##phDiseaseIconGlow",     &settings->phDiseaseIconGlow },
                        { "Outline##phDiseaseIconOl",    &settings->phDiseaseIconOutline },
                        { "Shadow##phDiseaseIconSh",     &settings->phDiseaseIconShadow },
                    };
                    SettingsWidgets::CheckboxGrid(depthItems, IM_ARRAYSIZE(depthItems));
                    if (settings->phDiseaseIconOutline) {
                        const float swatchW = ImGui::GetFrameHeight();
                        float olSliderW = ImGui::GetContentRegionAvail().x - swatchW - ImGui::GetStyle().ItemSpacing.x;
                        ImGui::SetNextItemWidth(olSliderW < 80.0f ? 80.0f : olSliderW);
                        ImGui::SliderInt("##phDiseaseIconOlW", &settings->phDiseaseIconOutlineWidth, 1, 3, "Outline Width %d px");
                        ImGui::SameLine();
                        c = ColorUtils::ArgbToVec4(settings->phDiseaseIconOutlineColor);
                        if (ImGui::ColorEdit4("##phDiseaseIconOlC", reinterpret_cast<float*>(&c), kArgb))
                            settings->phDiseaseIconOutlineColor = ColorUtils::Vec4ToArgb(c);
                    }
                    ImGui::Spacing();
                }

                const bool textShown = settings->phDiseaseShowLabel || settings->phDiseaseShowStage || settings->phDiseaseShowMagnitude;
                if (PartHeader part{"Text", "DISText", textShown}; part.open) {
                    c = ColorUtils::ArgbToVec4(settings->phDiseaseLabelColor);
                    if (ImGui::ColorEdit4("Text##phDiseaseLabelColor", reinterpret_cast<float*>(&c), kArgb))
                        settings->phDiseaseLabelColor = ColorUtils::Vec4ToArgb(c);
                    if (settings->phDiseaseShowLabel) {
                        int s = static_cast<int>(settings->phDiseaseLabelScale * 100);
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        if (ImGui::SliderInt("##phDiseaseLabelScale", &s, 40, 200, "Name Scale %d%%"))
                            settings->phDiseaseLabelScale = static_cast<float>(s) / 100.0f;
                    }
                    if (settings->phDiseaseShowStage || settings->phDiseaseShowMagnitude) {
                        int s = static_cast<int>(settings->phDiseaseStageScale * 100);
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        if (ImGui::SliderInt("##phDiseaseStageScale", &s, 40, 200, "Severity Scale %d%%"))
                            settings->phDiseaseStageScale = static_cast<float>(s) / 100.0f;
                    }
                ImGui::TextDisabled("Text Depth");
                    const SettingsWidgets::CheckItem textItems[] = {
                        { "Duotone##phDiseaseTxDuo", &settings->phDiseaseTextDuotone },
                        { "Outline##phDiseaseTxOl",  &settings->phDiseaseTextOutline },
                        { "Shadow##phDiseaseTxSh",   &settings->phDiseaseTextShadow },
                    };
                    SettingsWidgets::CheckboxGrid(textItems, IM_ARRAYSIZE(textItems));
                if (settings->phDiseaseTextOutline) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::SliderInt("##phDiseaseTxOlOp", &settings->phDiseaseTextOutlineOpacity, 0, 255, "Outline Opacity %d");
                }

                ImGui::Spacing();
                }

                if (PartHeader part{"Colors", "DISColors", true}; part.open) {
                    c = ColorUtils::ArgbToVec4(settings->phDiseaseColor);
                    if (ImGui::ColorEdit4("Disease##phDiseaseColor", reinterpret_cast<float*>(&c), kArgb))
                        settings->phDiseaseColor = ColorUtils::Vec4ToArgb(c);
                    ImGui::SameLine();
                    c = ColorUtils::ArgbToVec4(settings->phDiseaseAlarmColor);
                    if (ImGui::ColorEdit4("Crippling##phDiseaseAlarm", reinterpret_cast<float*>(&c), kArgb))
                        settings->phDiseaseAlarmColor = ColorUtils::Vec4ToArgb(c);

                ImGui::Spacing();
                }
            }

            ImGui::Unindent(10);
        }

        if (s_phSel == 8)
            RenderPlayerHUDEffectsSection(settings, displaySize);

        ImGui::Spacing();
        ImGui::Unindent(10);
    }

    void RenderHUDVisibilitySection(Settings* settings) {
        if (!settings) return;

        ImGui::PushStyleColor(ImGuiCol_Header,        IM_COL32(18, 28, 46, 255));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(26, 42, 64, 255));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive,  IM_COL32(36, 58, 84, 255));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
        bool open = ImGui::CollapsingHeader("HUD Visibility");
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar();
        if (!open) return;

        ImGui::Indent(10);
        ImGui::Spacing();

        ImGui::TextDisabled("Hide widgets during exploration.");
        ImGui::Spacing();

        if (ImGui::Checkbox("Hide Vanilla HP/MP/SP Bars##hvHideVanilla", &settings->hvHideVanillaBars))
            HUDVisibility::ApplyVanillaBarVisibility();
        ImGui::SameLine();
        ImGui::TextDisabled("(?)");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Hides Skyrim's built-in health, magicka, stamina bars,\narrow count, and enchantment charge meters.");

        ImGui::Spacing();
        ImGui::Checkbox("Enable HUD Visibility System##hvEnabled", &settings->hvEnabled);

        if (settings->hvEnabled) {
            ImGui::Spacing();

            int delayInt = static_cast<int>(settings->hvFadeOutDelay);
            if (ImGui::SliderInt("Fade-Out Delay (sec)##hvDelay", &delayInt, 1, 60))
                settings->hvFadeOutDelay = static_cast<float>(delayInt);

            ImGui::SliderFloat("Fade Duration (sec)##hvFadeDur", &settings->hvFadeDuration, 0.1f, 3.0f, "%.1f");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("How long the fade-out itself takes once the delay expires.\nAlso used by the Player HUD status widget's combat-mode hide.");
        }

        ImGui::Spacing();
        ImGui::Unindent(10);
    }

    void RenderScalingSection(Settings* settings) {
        if (!settings) return;

        ImGui::PushStyleColor(ImGuiCol_Header,        IM_COL32(18, 28, 46, 255));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(26, 42, 64, 255));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive,  IM_COL32(36, 58, 84, 255));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
        bool open = ImGui::CollapsingHeader("Scaling");
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar();
        if (!open) return;

        ImGui::Indent(10);
        ImGui::Spacing();

        ImGui::TextDisabled("Whole-widget master scaling controls.");
        ImGui::Spacing();

        // 1. HUD Settings Applying this while the slider is active moves the control under the
        static int pendingMenuScale = settings->menuScale;
        ImGui::SliderInt("HUD Settings UI##ScalingMenuScale", &pendingMenuScale, 50, 200, "%d%%");
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            settings->menuScale = pendingMenuScale;
        }

        // 2. Follower HUD
        int hudScale = settings->hudScale;
        if (ImGui::SliderInt("Follower HUD##ScalingHudScale", &hudScale, 50, 200, "%d%%")) {
            settings->hudScale = hudScale;
            FollowerHUD::ForceReposition();
        }

        // 3. Character Sheet
        int csScale = static_cast<int>(settings->csScale * 100);
        if (ImGui::SliderInt("Character Sheet##ScalingCSScale", &csScale, 50, 200, "%d%%")) {
            settings->csScale = static_cast<float>(csScale) / 100.0f;
        }

        int csMenuScale = static_cast<int>(settings->csMenuScale * 100);
        if (ImGui::SliderInt("Character Sheet Menu##ScalingCSMenuScale", &csMenuScale, 50, 200, "%d%%")) {
            settings->csMenuScale = static_cast<float>(csMenuScale) / 100.0f;
        }

        // 4. Inspect Card
        int icScale = static_cast<int>(settings->inspectCardScale * 100);
        if (ImGui::SliderInt("Inspect Card##ScalingICScale", &icScale, 50, 200, "%d%%")) {
            settings->inspectCardScale = static_cast<float>(icScale) / 100.0f;
        }

        // 5. Party Sheet V2
        int psV2Scale = static_cast<int>(settings->psV2Scale * 100);
        if (ImGui::SliderInt("Party Sheet V2##ScalingPSV2Scale", &psV2Scale, 50, 250, "%d%%")) {
            settings->psV2Scale = static_cast<float>(psV2Scale) / 100.0f;
        }

        // 6. Player HUD Resistances
        int prScale = settings->prScale;
        if (ImGui::SliderInt("Player Resistances##ScalingPRScale", &prScale, 50, 200, "%d%%")) {
            settings->prScale = prScale;
            PlayerHUDResistances::ForceReposition();
        }

        // 7. Player Stats
        int phScale = settings->phScale;
        if (ImGui::SliderInt("Player Stats##ScalingPHScale", &phScale, 50, 200, "%d%%")) {
            settings->phScale = phScale;
            PlayerHUD::ForceReposition();
        }

        // 8. Player Equipment
        int peScale = settings->peScale;
        if (ImGui::SliderInt("Player Equipment##ScalingPEScale", &peScale, 50, 200, "%d%%")) {
            settings->peScale = peScale;
            PlayerHUDEquipment::ForceReposition();
        }

        // 9. Player Survival
        int phSurvivalScale = settings->phSurvivalScale;
        if (ImGui::SliderInt("Survival (Needs, Supplies, Environment)##ScalingSurvivalScale", &phSurvivalScale, 50, 200, "%d%%")) {
            settings->phSurvivalScale = phSurvivalScale;
            PlayerHUDSurvival::ForceReposition();
            PlayerHUDSupplies::ForceReposition();
            PlayerHUDEnvironment::ForceReposition();
        }

        // 10. Player Disease
        int phDiseaseScale = settings->phDiseaseScale;
        if (ImGui::SliderInt("Player Disease##ScalingDiseaseScale", &phDiseaseScale, 50, 200, "%d%%")) {
            settings->phDiseaseScale = phDiseaseScale;
            PlayerHUDDisease::ForceReposition();
        }

        // 11. Player Active Effects
        int phEffectScale = settings->phEffectScale;
        if (ImGui::SliderInt("Player Active Effects##ScalingEffectScale", &phEffectScale, 50, 200, "%d%%")) {
            settings->phEffectScale = phEffectScale;
            PlayerHUDEffects::ForceReposition();
        }

        // 12. Pinned Items
        int ptScale = settings->ptScale;
        if (ImGui::SliderInt("Pinned Items##ScalingPinnedScale", &ptScale, 50, 200, "%d%%")) {
            settings->ptScale = ptScale;
            WidgetPinnedItems::ForceReposition();
        }

        // 13. Collectibles
        int ccScale = settings->ccScale;
        if (ImGui::SliderInt("Collectibles##ScalingCollectiblesScale", &ccScale, 50, 200, "%d%%")) {
            settings->ccScale = ccScale;
            WidgetCollectibles::ForceReposition();
        }

        // 14. Player Resources
        int presScale = settings->presScale;
        if (ImGui::SliderInt("Player Resources##ScalingResourcesScale", &presScale, 50, 200, "%d%%")) {
            settings->presScale = presScale;
            PlayerHUDResources::ForceReposition();
        }

        // 15. Stable Mount
        int smScale = settings->smScale;
        if (ImGui::SliderInt("Stable Mount##ScalingMountScale", &smScale, 50, 200, "%d%%")) {
            settings->smScale = smScale;
            WidgetStableMount::ForceReposition();
        }

        ImGui::Spacing();
        ImGui::Unindent(10);
    }

}
