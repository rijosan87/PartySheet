#include "../../includes/ImGui/PlayerHUDEffects.h"
#include "../../includes/ImGui/Renderer.h"
#include "../../includes/Settings.h"
#include "../../includes/ImGui/PlayerHUD.h"
#include "../../includes/ImGui/PlayerHUDEquipment.h"
#include "../../includes/MenuUtils.h"
#include "../../includes/Utils/EffectIconRenderer.h"
#include "../../includes/Utils/HUDDraw.h"
#include "../../includes/Utils/HUDFlow.h"
#include "../../includes/Utils/HudItem.h"
#include "../../includes/TextureManager.h"
#include "../../includes/Utils/ColorUtils.h"
#include "../../includes/HUDVisibility.h"

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include <RE/Skyrim.h>

#include <cmath>

namespace PlayerHUDEffects {

    static bool g_ForcePos       = false;
    static int  g_PrevEffectCount = 0;
    static ImVec2 g_ContentSize(0.0f, 0.0f);

    void ForceReposition() { g_ForcePos = true; }

    void KeepPlaceOnAnchorChange(int oldAnchor)
    {
        auto* settings = Settings::GetSingleton();
        const ImVec2 oldPos(static_cast<float>(settings->phEffectPosX), static_cast<float>(settings->phEffectPosY));
        const ImVec2 topLeft = HUDFlow::TopLeftFromAnchor(oldPos, g_ContentSize, static_cast<HUDFlow::Corner>(oldAnchor));
        const ImVec2 newPos = HUDFlow::AnchorFromTopLeft(topLeft, g_ContentSize, static_cast<HUDFlow::Corner>(settings->phEffectAnchor));
        settings->phEffectPosX = static_cast<int>(std::lround(newPos.x));
        settings->phEffectPosY = static_cast<int>(std::lround(newPos.y));
        g_ForcePos = true;
    }

    // ── Master scale helpers ────────────────────────────────────────────────
    static float MasterScale()
    {
        const auto* settings = Settings::GetSingleton();
        return settings
            ? std::clamp(static_cast<float>(settings->phEffectScale) / 100.0f, 0.5f, 2.0f)
            : 1.0f;
    }

    static float ScalePx(float value)
    {
        return value * MasterScale();
    }

    static int ScalePxInt0(int value)
    {
        if (value <= 0) return 0;
        return (std::max)(1, static_cast<int>(std::lround(ScalePx(static_cast<float>(value)))));
    }

    static int ScalePxSigned(int value)
    {
        return static_cast<int>(std::lround(ScalePx(static_cast<float>(value))));
    }

    static std::function<bool(const EffectAttribution::GroupKey&)> BadgedOnEquipment() {
        const auto* s = Settings::GetSingleton();
        if (!s->peShowEffectBadges || !s->peEffectBadgeHideInList) return {};
        return [](const EffectAttribution::GroupKey& key) {
            return PlayerHUDEquipment::ShowsAsBadge(key) || EffectCategories::ChangesEquipment(key.mgef);
        };
    }

    static std::function<bool(const EffectAttribution::GroupKey&)> ShownElsewhere() {
        const auto* s = Settings::GetSingleton();
        std::vector<EffectAttribution::GroupKey> onBars;
        if (s->phEffectBadgeHideInList) onBars = PlayerHUD::BarBadgeGroups();
        return [onBars, onEquipment = BadgedOnEquipment()](const EffectAttribution::GroupKey& key) {
            return std::find(onBars.begin(), onBars.end(), key) != onBars.end() || (onEquipment && onEquipment(key));
        };
    }

    static float LabelFontSize()
    {
        return ImGui::GetFont()->LegacySize * Settings::GetSingleton()->phEffectLabelScale * MasterScale();
    }

    static ImTextureID EffectIcon(const EffectIconRenderer::EffectDisplayInfo& effect)
    {
        auto* icon = effect.needIcon ? effect.needIcon : TextureManager::GetEffectIcon(effect.iconId);
        return reinterpret_cast<ImTextureID>(icon);
    }

    static std::string FormatTime(float seconds)
    {
        const int total = static_cast<int>(seconds);
        char text[16];
        snprintf(text, sizeof(text), "%d:%02d", total / 60, total % 60);
        return text;
    }

    static void DrawEffectText(ImDrawList* dl, const std::vector<EffectIconRenderer::EffectDisplayInfo>& effects,
                               ImVec2 gridTopLeft, ImVec2 gridSize, HUDFlow::Corner corner)
    {
        ImFont* font = ImGui::GetFont();
        const float size = LabelFontSize();
        const float lineH = size + ScalePx(6.0f);
        const bool right = !HUDFlow::IsLeft(corner);
        const bool down = HUDFlow::IsTop(corner);
        float y = down ? gridTopLeft.y + gridSize.y + ScalePx(6.0f) : gridTopLeft.y - ScalePx(6.0f) - lineH;
        const ImU32 textColor = ImGui::ColorConvertFloat4ToU32(ColorUtils::ArgbToVec4(Settings::GetSingleton()->phEffectLabelColor));
        HUDDraw::TextFx fx;
        fx.font = font;
        fx.fontSize = size;

        for (const auto& effect : effects) {
            char line[160];
            const int sec = static_cast<int>(effect.timeRemaining);
            if (effect.duration <= 0.0f)
                snprintf(line, sizeof(line), "%s", effect.name.c_str());
            else if (effect.magnitude >= 1.0f)
                snprintf(line, sizeof(line), "%s +%.0f (%ds)", effect.name.c_str(), effect.magnitude, sec);
            else
                snprintf(line, sizeof(line), "%s (%ds)", effect.name.c_str(), sec);

            const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, line).x;
            const float x = right ? gridTopLeft.x + gridSize.x - w : gridTopLeft.x;
            HUDDraw::DrawTextStyled(dl, ImVec2(x, y), textColor, line, fx);
            y += down ? lineH : -lineH;
        }
    }

    static void DrawDiscTimer(ImDrawList* dl, ImVec2 center, float discSize,
                              const EffectIconRenderer::EffectDisplayInfo& effect)
    {
        if (effect.duration <= 0.0f) return;
        const auto* settings = Settings::GetSingleton();
        const bool negative = effect.isHostile || EffectCategories::IsNegativeArchetype(effect.archetype);
        HUDDraw::TimerArcStyle arc;
        arc.thickness = ScalePx(static_cast<float>(settings->phEffectTimerBorderWidth));
        arc.radius = discSize * 0.5f + arc.thickness * 0.5f + 1.0f;
        arc.fraction = std::clamp(effect.timeRemaining / effect.duration, 0.0f, 1.0f);
        arc.fillColor = negative ? settings->phEffectDebuffColor : settings->phEffectBuffColor;
        HUDDraw::DrawTimerArc(dl, center, arc);
    }

    static void DrawDiscSourceBadge(ImDrawList* dl, ImVec2 center, float discSize,
                                    const EffectIconRenderer::EffectDisplayInfo& effect, bool growLeft)
    {
        if (effect.sourceIconId.empty()) return;
        auto* icon = TextureManager::GetEffectIcon(effect.sourceIconId);
        if (!icon) return;
        const auto* settings = Settings::GetSingleton();
        const float size = (std::max)(discSize * settings->phEffectSourceBadgeScale, 10.0f);
        const float radius = discSize * 0.5f;
        const float offsetX = ScalePx(static_cast<float>(settings->phEffectSourceBadgeOffsetX));
        const float x = growLeft ? center.x - radius - offsetX : center.x + radius - size + offsetX;
        const float y = center.y + radius - size + ScalePx(static_cast<float>(settings->phEffectSourceBadgeOffsetY));
        const ImVec2 mid(x + size * 0.5f, y + size * 0.5f);
        dl->AddCircleFilled(mid, size * 0.62f, IM_COL32(12, 12, 12, 235));
        dl->AddCircle(mid, size * 0.62f, IM_COL32(0, 0, 0, 255), 0, 1.0f);
        HUDDraw::IconFx fx{};
        fx.duotone = true;
        fx.shadow = true;
        HUDDraw::DrawIconStyled(dl, ImVec2(x, y), size, reinterpret_cast<ImTextureID>(icon), settings->phEffectSourceBadgeTint, fx);
    }

    static void RenderList(const std::vector<EffectIconRenderer::EffectDisplayInfo>& effects, bool allowDrag)
    {
        auto* settings = Settings::GetSingleton();

        std::vector<std::string> names, times, values;
        names.reserve(effects.size() + 1);
        times.reserve(effects.size() + 1);
        values.reserve(effects.size() + 1);
        std::vector<HudItem::Content> items;
        for (const auto& effect : effects) {
            names.push_back(effect.name);
            times.push_back(effect.duration > 0.0f ? FormatTime(effect.timeRemaining) : "");
            char value[16] = "";
            if (settings->phShowEffectMagnitude) EffectIconRenderer::FormatMagnitude(effect, value, sizeof(value));
            values.push_back(value);

            HudItem::Content item;
            item.icon = EffectIcon(effect);
            item.label = names.back().c_str();
            item.description = times.back().c_str();
            item.value = values.back().c_str();
            const bool negative = effect.isHostile || EffectCategories::IsNegativeArchetype(effect.archetype);
            if (negative) item.status = HudItem::Status::Bad;
            items.push_back(item);
        }
        const bool emptyPreview = items.empty();
        if (emptyPreview) {
            if (!allowDrag) return;
            HudItem::Content sample;
            sample.label = "Active Effect";
            items.push_back(sample);
        }

        const float scale = MasterScale();
        HudItem::Style style;
        style.font = ImGui::GetFont();
        style.fontSize = LabelFontSize();
        style.descriptionScale = settings->phEffectTimeTextScale;
        style.countScale = 0.85f * settings->phEffectMagnitudeScale / 0.8f;
        style.countOffset = ImVec2(ScalePx(static_cast<float>(settings->phEffectMagnitudeOffsetX)),
                                   ScalePx(static_cast<float>(settings->phEffectMagnitudeOffsetY)));
        if (settings->phEffectIconBgEnabled) {
            style.discColor = settings->phEffectIconBgColor;
            style.discBorderColor = settings->phEffectIconBorderColor;
            style.discBorderWidth = ScalePxInt0(settings->phEffectIconBorderWidth);
            style.discRounding = static_cast<float>(settings->phEffectIconBorderRadius) / 100.0f;
        }
        style.showDescription = settings->phShowEffectTimeText;
        style.iconSize = static_cast<float>(settings->phEffectIconSize) * 0.6f * scale;
        style.discSize = style.iconSize * (46.0f / 30.0f);
        style.stripMinWidth = style.discSize * 3.0f;
        style.padX = 10.0f * scale;
        style.padY = 3.0f * scale;
        style.pulseBad = false;
        style.normalColor = settings->phEffectLabelColor;
        style.statusTintsLabel = false;
        style.badColor = settings->phEffectDebuffColor;
        style.descriptionColor = settings->phEffectTimeTextColor;
        style.countBadge = HUDDraw::BadgePresetStyle(HUDDraw::BadgePreset_Plain);
        HUDDraw::TintBadge(style.countBadge, 0xE7444341);
        style.iconFx.duotone = settings->phEffectDepthDuotone;
        style.iconFx.shadow = settings->phEffectDepthShadow;
        style.iconFx.outline = settings->phEffectDepthOutline;
        style.iconFx.glow = settings->phEffectDepthGlow;
        style.iconFx.gloss = settings->phEffectDepthGloss;
        style.iconFx.outlineWidth = ScalePxInt0(settings->phEffectDepthOutlineWidth);
        style.iconFx.outlineColor = settings->phEffectDepthOutlineColor;

        HUDFlow::Options flow;
        flow.corner = static_cast<HUDFlow::Corner>(std::clamp(settings->phEffectAnchor, 0, 3));
        flow.axis = HUDFlow::Axis::Vertical;
        flow.wrapCount = settings->phEffectMaxPerColumn;
        flow.gapX = ScalePx(static_cast<float>(settings->phEffectHorizSpacing));
        flow.gapY = ScalePx(static_cast<float>(settings->phEffectVertSpacing));

        std::vector<ImVec2> sizes;
        for (const auto& item : items) sizes.push_back(HudItem::Measure(item, style));
        const ImVec2 contentSize = HUDFlow::Arrange(sizes, flow).size;
        g_ContentSize = contentSize;
        const ImVec2 anchor(static_cast<float>(settings->phEffectPosX), static_cast<float>(settings->phEffectPosY));

        static ImVec2 lastSize(-1.0f, -1.0f);
        if (contentSize.x != lastSize.x || contentSize.y != lastSize.y) {
            lastSize = contentSize;
            g_ForcePos = true;
        }
        const ImVec2 targetPos = HUDFlow::TopLeftFromAnchor(anchor, contentSize, flow.corner);
        const bool forcedThisFrame = g_ForcePos;
        if (!allowDrag || g_ForcePos) {
            ImGui::SetNextWindowPos(targetPos, ImGuiCond_Always);
            g_ForcePos = false;
        } else {
            ImGui::SetNextWindowPos(targetPos, ImGuiCond_FirstUseEver);
        }

        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
        ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysAutoResize |
                                 ImGuiWindowFlags_NoBackground;
        if (!allowDrag) flags |= ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs;
        ImGui::Begin("##playerHUDeffectsList", nullptr, flags);

        const ImVec2 windowPos = ImGui::GetWindowPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(ImVec2(0.0f, 0.0f), ImGui::GetIO().DisplaySize, false);
        constexpr int kRingLayer = 0;
        constexpr int kRowLayer = 1;
        ImDrawListSplitter layers;
        layers.Split(dl, 2);
        layers.SetCurrentChannel(dl, kRowLayer);
        HudItem::ListResult list;
        if (!emptyPreview)
            list = HudItem::DrawList(dl, HUDFlow::AnchorFromTopLeft(windowPos, contentSize, flow.corner), items, style, flow);
        layers.SetCurrentChannel(dl, kRingLayer);
        if (settings->phShowEffectTimer) {
            for (std::size_t i = 0; i < list.discCenters.size() && i < effects.size(); ++i)
                DrawDiscTimer(dl, list.discCenters[i], style.discSize, effects[i]);
        }
        layers.Merge(dl);
        const bool growLeft = HUDFlow::AwayFromAnchor(flow.corner).x < 0.0f;
        if (settings->phEffectShowSourceBadge) {
            for (std::size_t i = 0; i < list.discCenters.size() && i < effects.size(); ++i)
                DrawDiscSourceBadge(dl, list.discCenters[i], style.discSize, effects[i], growLeft);
        }
        dl->PopClipRect();
        ImGui::Dummy(contentSize);

        if (allowDrag && !forcedThisFrame) {
            if (std::fabs(windowPos.x - targetPos.x) > 1.5f || std::fabs(windowPos.y - targetPos.y) > 1.5f) {
                const ImVec2 newAnchor = HUDFlow::AnchorFromTopLeft(windowPos, contentSize, flow.corner);
                settings->phEffectPosX = static_cast<int>(std::lround(newAnchor.x));
                settings->phEffectPosY = static_cast<int>(std::lround(newAnchor.y));
            }
        }

        ImGui::End();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
    }

    static void RenderWindow(bool allowDrag) {
        auto* settings = Settings::GetSingleton();
        if (!settings->enablePlayerHud || !settings->enablePlayerEffectWidget) return;

        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !player->Is3DLoaded()) return;
        if (MenuUtils::ShouldBlockOverlay()) return;

        auto effects = EffectIconRenderer::GetActiveEffectsInfo(
            player, settings->phEffectMaxIcons,
            settings->phEffectMinDuration, settings->phEffectMaxDuration, settings->hudHideManagedSummonEffects,
            ShownElsewhere(), settings->phEffectHideUntimed);
        if (effects.empty() && !allowDrag) return;

        int effectCount = static_cast<int>(effects.size());
        if (effectCount > g_PrevEffectCount)
            HUDVisibility::Trigger(HUDVisibility::WidgetID::PlayerEffects);
        g_PrevEffectCount = effectCount;

        if (settings->phEffectStyle == 1) {
            RenderList(effects, allowDrag);
            return;
        }

        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Border,   ImVec4(0, 0, 0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,   ImVec2(0, 0));

        // ── Shared metrics ──
        float iconSize         = ScalePx(static_cast<float>(settings->phEffectIconSize));
        float timerBorderWidth = ScalePx(static_cast<float>(settings->phEffectTimerBorderWidth));
        float totalIconW       = iconSize + timerBorderWidth * 2.0f;
        float hSpacing         = ScalePx(static_cast<float>(settings->phEffectHorizSpacing));
        float vSpacing         = ScalePx(static_cast<float>(settings->phEffectVertSpacing));
        int   wrapCount        = settings->phEffectMaxPerColumn;
        bool  vertical         = settings->phEffectColumnDirection == 0;

        float glowBleed   = settings->phEffectIconBgEnabled
                            ? (settings->phEffectIconGlowEnabled ? ScalePx(8.0f) : ScalePx(4.0f)) : 0.0f;
        float arcBleed    = settings->phShowEffectTimer
                            ? (timerBorderWidth * 1.6f + ScalePx(3.0f)) : 0.0f;
        float vbarBleed   = (settings->phShowEffectTimer && settings->phEffectTimerStyle == 1)
                            ? ((std::max)(timerBorderWidth + 2.0f, 5.0f) + 10.0f) : 0.0f;
        float borderBleed = (std::max)({ glowBleed, arcBleed, vbarBleed }) + ScalePx(2.0f);

        HUDFlow::Options flow;
        flow.corner    = static_cast<HUDFlow::Corner>(std::clamp(settings->phEffectAnchor, 0, 3));
        flow.axis      = vertical ? HUDFlow::Axis::Vertical : HUDFlow::Axis::Horizontal;
        flow.wrapCount = wrapCount;
        flow.gapX      = hSpacing;
        flow.gapY      = vSpacing;
        const int nEff = static_cast<int>(effects.size());
        const HUDFlow::Result grid = HUDFlow::ArrangeGrid((std::max)(nEff, 1), ImVec2(totalIconW, iconSize), flow);
        const float gridW = grid.size.x;
        const float gridH = grid.size.y;

        float extraH = settings->phShowEffectTimeText
                       ? ImGui::GetFont()->LegacySize * settings->phEffectTimeTextScale + 8.0f : 0.0f;
        g_ContentSize = ImVec2(gridW, gridH + extraH);

        {
            static float s_LastW = -1.0f, s_LastH = -1.0f;
            if (gridW != s_LastW || gridH + extraH != s_LastH) {
                s_LastW = gridW;
                s_LastH = gridH + extraH;
                g_ForcePos = true;
            }
        }
        ImVec2 targetPos;
        const bool forcedThisFrame = g_ForcePos;
        {
            const ImVec2 contentTopLeft = HUDFlow::TopLeftFromAnchor(
                ImVec2(static_cast<float>(settings->phEffectPosX), static_cast<float>(settings->phEffectPosY)),
                ImVec2(gridW, gridH + extraH), flow.corner);
            targetPos = ImVec2(contentTopLeft.x - borderBleed, contentTopLeft.y - borderBleed);
            if (!allowDrag || g_ForcePos) {
                ImGui::SetNextWindowPos(targetPos, ImGuiCond_Always);
                g_ForcePos = false;
            } else {
                ImGui::SetNextWindowPos(targetPos, ImGuiCond_FirstUseEver);
            }
        }

        ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar      |
                                 ImGuiWindowFlags_NoResize         |
                                 ImGuiWindowFlags_NoScrollbar      |
                                 ImGuiWindowFlags_AlwaysAutoResize |
                                 ImGuiWindowFlags_NoBackground;
        if (!allowDrag) flags |= ImGuiWindowFlags_NoMove;

        ImGui::Begin("##playerHUDeffects", nullptr, flags);

        EffectIconRenderer::DrawOptions opt;
        opt.iconSize        = iconSize;
        opt.borderThickness = timerBorderWidth;
        opt.showTimer       = settings->phShowEffectTimer;
        opt.timerStyle      = settings->phEffectTimerStyle;
        opt.showMagnitude   = settings->phShowEffectMagnitude;
        opt.magnitudeScale  = settings->phEffectMagnitudeScale;
        opt.bgPadding       = ScalePx(static_cast<float>(settings->phEffectIconBgPadding));
        opt.zoom            = settings->phEffectIconZoom;
        opt.focusU          = settings->phEffectIconFocusU;
        opt.focusV          = settings->phEffectIconFocusV;
        opt.showTimeText    = settings->phShowEffectTimeText;
        opt.timeTextScale   = settings->phEffectTimeTextScale;
        opt.showSourceBadge    = settings->phEffectShowSourceBadge;
        opt.sourceBadgeScale   = settings->phEffectSourceBadgeScale;
        opt.sourceBadgeTint    = ImGui::ColorConvertFloat4ToU32(ColorUtils::ArgbToVec4(settings->phEffectSourceBadgeTint));
        opt.sourceBadgeOffsetX = ScalePxSigned(settings->phEffectSourceBadgeOffsetX);
        opt.sourceBadgeOffsetY = ScalePxSigned(settings->phEffectSourceBadgeOffsetY);
        opt.magnitudeOffsetX   = ScalePxSigned(settings->phEffectMagnitudeOffsetX);
        opt.magnitudeOffsetY   = ScalePxSigned(settings->phEffectMagnitudeOffsetY);
        opt.timeTextColor   = ImGui::ColorConvertFloat4ToU32(ColorUtils::ArgbToVec4(settings->phEffectTimeTextColor));
        opt.buffColor       = ImGui::ColorConvertFloat4ToU32(ColorUtils::ArgbToVec4(settings->phEffectBuffColor));
        opt.debuffColor     = ImGui::ColorConvertFloat4ToU32(ColorUtils::ArgbToVec4(settings->phEffectDebuffColor));
        opt.bgFillRadius    = opt.iconSize * settings->phEffectIconBorderRadius * 0.01f;
        opt.iconFx.duotone      = settings->phEffectDepthDuotone;
        opt.iconFx.shadow       = settings->phEffectDepthShadow;
        opt.iconFx.outline      = settings->phEffectDepthOutline;
        opt.iconFx.glow         = settings->phEffectDepthGlow;
        opt.iconFx.gloss        = settings->phEffectDepthGloss;
        opt.iconFx.outlineWidth = ScalePxInt0(settings->phEffectDepthOutlineWidth);
        opt.iconFx.outlineColor = settings->phEffectDepthOutlineColor;

        ImDrawList* dl     = ImGui::GetForegroundDrawList();
        ImVec2      winPos = ImGui::GetCursorScreenPos();
        ImVec2 iconOrigin  = ImVec2(winPos.x + borderBleed, winPos.y + borderBleed);

        int iconIndex = 0;
        for (const auto& effect : effects) {
            const ImVec2& slot = grid.offsets[iconIndex];
            ImVec2 iconPos(iconOrigin.x + slot.x, iconOrigin.y + slot.y);

            if (settings->phEffectIconBgEnabled) {
                const std::uint32_t bg = settings->phEffectIconBgColor;
                const std::uint8_t  bR = (bg >> 16) & 0xFF, bG = (bg >> 8) & 0xFF, bB = bg & 0xFF;
                auto lift = [](std::uint8_t c) { return static_cast<std::uint32_t>((std::min)(255.0f, c * 1.18f + 14.0f)); };
                auto deep = [](std::uint8_t c) { return static_cast<std::uint32_t>(c * 0.50f); };
                float radius = opt.iconSize * settings->phEffectIconBorderRadius * 0.01f;

                HUDDraw::ChipStyle chip;
                chip.rounding    = radius;
                chip.topColor    = (bg & 0xFF000000u) | (lift(bR) << 16) | (lift(bG) << 8) | lift(bB);
                chip.bottomColor = 0xFF000000u | (deep(bR) << 16) | (deep(bG) << 8) | deep(bB);
                chip.glowColor   = settings->phEffectIconGlowEnabled
                                   ? (0x78000000u | (static_cast<std::uint32_t>(bR) << 16)
                                                  | (static_cast<std::uint32_t>(bG) << 8) | bB) : 0;
                chip.grainAlpha  = 0;
                HUDDraw::DrawChip(dl, iconPos,
                                  ImVec2(iconPos.x + opt.iconSize, iconPos.y + opt.iconSize), chip);

                if (settings->phEffectIconBorderWidth > 0) {
                    dl->AddRect(iconPos,
                        ImVec2(iconPos.x + opt.iconSize, iconPos.y + opt.iconSize),
                        ImGui::ColorConvertFloat4ToU32(ColorUtils::ArgbToVec4(settings->phEffectIconBorderColor)),
                        radius, 0, (std::max)(1.0f, ScalePx(static_cast<float>(settings->phEffectIconBorderWidth))));
                }
            }

            if (EffectIconRenderer::DrawEffectIcon(effect, iconPos, dl, opt))
                ++iconIndex;
        }

        float totalW = gridW + 2.0f * borderBleed;
        float totalH = gridH + 2.0f * borderBleed + extraH;
        if (totalW < opt.iconSize) totalW = opt.iconSize;
        if (totalH < opt.iconSize) totalH = opt.iconSize;
        ImGui::Dummy(ImVec2(totalW, totalH));

        if (settings->phShowEffectText)
            DrawEffectText(dl, effects, iconOrigin, ImVec2(gridW, gridH + extraH), flow.corner);

        if (allowDrag && !forcedThisFrame) {
            ImVec2 pos  = ImGui::GetWindowPos();
            ImVec2 size = ImGui::GetWindowSize();
            const float dx = pos.x - targetPos.x;
            const float dy = pos.y - targetPos.y;
            if (std::fabs(dx) > 1.5f || std::fabs(dy) > 1.5f) {
                const ImVec2 anchor = HUDFlow::AnchorFromTopLeft(
                    ImVec2(pos.x + borderBleed, pos.y + borderBleed),
                    ImVec2(size.x - 2.0f * borderBleed, size.y - 2.0f * borderBleed), flow.corner);
                settings->phEffectPosX = static_cast<int>(std::lround(anchor.x));
                settings->phEffectPosY = static_cast<int>(std::lround(anchor.y));
            }
        }

        ImGui::End();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
    }

    void RenderHUD() {
        auto* settings = Settings::GetSingleton();
        if (!settings->enablePlayerHud || !settings->enablePlayerEffectWidget) return;

        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !player->Is3DLoaded() || MenuUtils::ShouldBlockOverlay()) return;
        if (!HUDVisibility::IsVisible(HUDVisibility::WidgetID::PlayerEffects)) return;

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, HUDVisibility::GetAlpha(HUDVisibility::WidgetID::PlayerEffects));
        RenderWindow(false);
        ImGui::PopStyleVar();
        ImGui::EndFrame();
        ImGui::Render();
        HUDVisibility::ApplyAlphaToDrawData(HUDVisibility::GetAlpha(HUDVisibility::WidgetID::PlayerEffects));
        ImGuiRenderer::RenderToBoundTarget(ImGui::GetDrawData());
    }

    void RenderPreview() { RenderWindow(true); }

}
