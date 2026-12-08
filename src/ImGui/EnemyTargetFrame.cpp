#include "../../includes/ImGui/EnemyTargetFrame.h"
#include "../../includes/ImGui/EnemyTargetData.h"
#include "../../includes/ImGui/EnemyTargetSettings.h"
#include "../../includes/ImGui/Renderer.h"
#include "../../includes/BackgroundManager.h"
#include "../../includes/FontManager.h"
#include "../../includes/LivePortraitsBridge.h"
#include "../../includes/MenuUtils.h"
#include "../../includes/Settings.h"
#include "../../includes/TextureManager.h"
#include "../../includes/UIAnimation.h"
#include "../../includes/Utils/BarRenderer.h"
#include "../../includes/Utils/HUDDraw.h"
#include "../../includes/Utils/HudItem.h"
#include "../../includes/Utils/HudPanel.h"
#include "../../includes/Utils/VanillaEnemyBar.h"

#include <RE/Skyrim.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace EnemyTargetFrame {

    namespace {
        constexpr std::uint64_t kBarIdBase = 0xE7A0000000000000ull;
        constexpr float         kCenterBarWidth = 240.0f;

        constexpr ImU32 kGold = IM_COL32(199, 163, 106, 255);
        constexpr ImU32 kBossGold = IM_COL32(232, 190, 110, 255);
        constexpr ImU32 kText = IM_COL32(243, 234, 216, 255);
        constexpr ImU32 kTypeGrey = IM_COL32(169, 163, 154, 255);
        constexpr ImU32 kDark = IM_COL32(8, 9, 12, 242);

        struct Context {
            const EnemyTargetData::Snapshot&   data;
            const EnemyTargetSettings::Values& settings;
            float                              scale = 1.0f;
            ImTextureID                        portrait = 0;
            float                              barWidth = 0.0f;
            std::uint64_t                      barId = 0;
            bool                               boss = false;
            bool                               defeated = false;
        };

        ImFont* Font() { return FontManager::GetSingleton()->GetBaseFont() ? FontManager::GetSingleton()->GetBaseFont() : ImGui::GetFont(); }

        ImVec2 TextSize(float a_size, const char* a_text) { return Font()->CalcTextSizeA(a_size, FLT_MAX, 0.0f, a_text); }

        ImU32 WithAlpha(ImU32 a_color, int a_alpha) { return (a_color & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a_alpha) << IM_COL32_A_SHIFT); }

        std::uint32_t ToArgb(ImU32 a_color)
        {
            const std::uint32_t r = (a_color >> IM_COL32_R_SHIFT) & 0xFF, g = (a_color >> IM_COL32_G_SHIFT) & 0xFF;
            const std::uint32_t b = (a_color >> IM_COL32_B_SHIFT) & 0xFF, a = (a_color >> IM_COL32_A_SHIFT) & 0xFF;
            return (a << 24) | (r << 16) | (g << 8) | b;
        }

        ImU32 LerpColor(ImU32 a_from, ImU32 a_to, float a_t)
        {
            const ImVec4 from = ImGui::ColorConvertU32ToFloat4(a_from);
            const ImVec4 to = ImGui::ColorConvertU32ToFloat4(a_to);
            return ImGui::ColorConvertFloat4ToU32(ImVec4(from.x + (to.x - from.x) * a_t, from.y + (to.y - from.y) * a_t,
                                                         from.z + (to.z - from.z) * a_t, from.w + (to.w - from.w) * a_t));
        }

        void DrawLabel(ImDrawList* a_drawList, ImVec2 a_pos, ImU32 a_color, float a_size, const char* a_text, bool a_duotone = true)
        {
            HUDDraw::TextFx fx;
            fx.font = Font();
            fx.fontSize = a_size;
            fx.duotone = a_duotone;
            HUDDraw::DrawTextStyled(a_drawList, a_pos, a_color, a_text, fx);
        }

        void FillDiamond(ImDrawList* a_drawList, ImVec2 a_center, float a_half, ImU32 a_color)
        {
            a_drawList->AddQuadFilled(ImVec2(a_center.x, a_center.y - a_half), ImVec2(a_center.x + a_half, a_center.y),
                                      ImVec2(a_center.x, a_center.y + a_half), ImVec2(a_center.x - a_half, a_center.y), a_color);
        }

        void FadeRuleLeft(ImDrawList* a_drawList, float a_x0, float a_x1, float a_y, ImU32 a_color, float a_thickness)
        {
            const ImU32 clear = a_color & ~IM_COL32_A_MASK;
            a_drawList->AddRectFilledMultiColor(ImVec2(a_x0, a_y), ImVec2(a_x1, a_y + a_thickness), clear, a_color, a_color, clear);
        }

        namespace Health {
            constexpr float kTextSize = 11.0f;
            constexpr float kBarHeight = 14.0f;

            ImVec2 Measure(const Context& a_context)
            {
                const float s = a_context.scale;
                return { a_context.barWidth * s, kBarHeight * s };
            }

            void Draw(ImDrawList* a_drawList, ImVec2 a_topLeft, const Context& a_context)
            {
                const ImVec2 size = Measure(a_context);
                const float fraction = HUDDraw::TickBarValue(a_context.barId, a_context.data.health.Fraction());
                const float ghost = BarRenderer::TickGhost(a_context.barId, fraction);

                char text[32] = {};
                if (a_context.settings.showHealthText)
                    std::snprintf(text, sizeof(text), "%.0f / %.0f", std::ceil(a_context.data.health.current), a_context.data.health.max);

                ImFont* font = FontManager::GetSingleton()->GetBaseFont();

                const int style = a_context.settings.barStyle;
                if (style >= 0) {
                    BarRenderer::Style bar;
                    bar.width = size.x;
                    bar.height = size.y;
                    bar.fillFraction = fraction;
                    bar.ghostFraction = ghost;
                    bar.ghostColor = IM_COL32(200, 150, 110, 150);
                    bar.fillColor = HudItem::ArgbToPacked(a_context.settings.healthColor);
                    bar.bgTex = BackgroundManager::GetBackground(BackgroundManager::Type::BarStyle, style);
                    bar.fillTex = BackgroundManager::GetBarFillTexture(style);
                    bar.text = a_context.settings.showHealthText ? text : nullptr;
                    bar.textFont = font;
                    bar.textFontScale = font ? (kTextSize * a_context.scale) / font->LegacySize : 1.0f;
                    if (BarRenderer::Draw(a_drawList, a_topLeft, bar)) return;
                }

                HUDDraw::BarStyle bar;
                bar.width = size.x;
                bar.height = size.y;
                bar.fraction = fraction;
                bar.ghostFraction = ghost;
                bar.fillColor = a_context.settings.healthColor;
                HUDDraw::DrawBarStyled(a_drawList, a_topLeft, bar);
                if (!a_context.settings.showHealthText || !font) return;

                const float textSize = kTextSize * a_context.scale;
                const ImVec2 textExtent = font->CalcTextSizeA(textSize, FLT_MAX, 0.0f, text);
                HUDDraw::TextFx fx;
                fx.font = font;
                fx.fontSize = textSize;
                HUDDraw::DrawTextStyled(a_drawList,
                                        ImVec2(a_topLeft.x + (size.x - textExtent.x) * 0.5f, a_topLeft.y + (size.y - textExtent.y) * 0.5f),
                                        IM_COL32(240, 232, 216, 255), text, fx);
            }
        }

        namespace Resources {
            constexpr float kWidthShare = 380.0f / 440.0f;
            constexpr float kHeight = 4.0f;
            constexpr float kGap = 10.0f;

            constexpr std::uint32_t kStaminaLeft = 0xFF4F8A3C;
            constexpr std::uint32_t kStaminaRight = 0xFF8FCF6A;
            constexpr std::uint32_t kMagickaLeft = 0xFF2F5FA8;
            constexpr std::uint32_t kMagickaRight = 0xFF6FA4F0;

            void DrawLine(ImDrawList* a_drawList, ImVec2 a_pos, float a_width, float a_height, float a_fraction,
                          std::uint32_t a_left, std::uint32_t a_right)
            {
                HUDDraw::BarStyle line;
                line.width = a_width;
                line.height = a_height;
                line.fraction = a_fraction;
                line.rounding = a_height * 0.5f;
                line.fillColor = a_left;
                line.fillColor2 = a_right;
                line.highlight = false;
                line.tip = false;
                line.edgeLight = false;
                line.trackTop = 0xA6000000;
                line.trackBottom = 0xA6000000;
                line.trackDepth = false;
                HUDDraw::DrawBarStyled(a_drawList, a_pos, line);
            }

            ImVec2 Measure(const Context& a_context)
            {
                const float s = a_context.scale;
                return { a_context.barWidth * kWidthShare * s, kHeight * s };
            }

            void Draw(ImDrawList* a_drawList, ImVec2 a_topLeft, const Context& a_context)
            {
                const float s = a_context.scale;
                const ImVec2 size = Measure(a_context);
                const bool hasMagicka = a_context.data.magicka.max > 0.0f;
                const float lineW = hasMagicka ? (size.x - kGap * s) * 0.5f : size.x;

                DrawLine(a_drawList, a_topLeft, lineW, size.y, a_context.data.stamina.Fraction(), kStaminaLeft, kStaminaRight);
                if (hasMagicka)
                    DrawLine(a_drawList, ImVec2(a_topLeft.x + lineW + kGap * s, a_topLeft.y), lineW, size.y,
                             a_context.data.magicka.Fraction(), kMagickaLeft, kMagickaRight);
            }
        }

        namespace IconRow {
            constexpr float kIcon = 20.0f;
            constexpr float kGap = 10.0f;

            HudItem::Style StyleFor(const Context& a_context)
            {
                const float s = a_context.scale;
                HudItem::Style style;
                style.font = Font();
                style.fontSize = 13.0f * s;
                style.iconSize = kIcon * s;
                style.discSize = style.iconSize * (46.0f / 30.0f);
                style.pulseBad = false;
                style.countBadge = HUDDraw::BadgePresetStyle(HUDDraw::BadgePreset_Plain);
                HUDDraw::TintBadge(style.countBadge, 0xE7444341);
                return style;
            }

            HUDFlow::Options FlowFor(const Context& a_context)
            {
                HUDFlow::Options flow;
                flow.axis = HUDFlow::Axis::Horizontal;
                flow.gapX = kGap * a_context.scale;
                return flow;
            }

            ImVec2 Measure(const std::vector<HudItem::Content>& a_items, const Context& a_context)
            {
                if (a_items.empty()) return { 0.0f, 0.0f };
                const HudItem::Style style = StyleFor(a_context);
                std::vector<ImVec2> sizes;
                for (const auto& item : a_items) sizes.push_back(HudItem::Measure(item, style));
                return HUDFlow::Arrange(sizes, FlowFor(a_context)).size;
            }

            void Draw(ImDrawList* a_drawList, ImVec2 a_topLeft, const std::vector<HudItem::Content>& a_items, const Context& a_context)
            {
                if (a_items.empty()) return;
                HudItem::DrawList(a_drawList, a_topLeft, a_items, StyleFor(a_context), FlowFor(a_context));
            }
        }

        namespace Resists {
            std::vector<HudItem::Content> Items(const Context& a_context)
            {
                using EnemyTargetData::ResistTier;
                std::vector<HudItem::Content> items;
                for (const auto& resist : a_context.data.resists) {
                    if (resist.tier == ResistTier::None) continue;
                    HudItem::Content item;
                    item.icon = reinterpret_cast<ImTextureID>(TextureManager::GetPartyIcon(resist.icon));
                    item.value = resist.plate.c_str();
                    if (resist.tier == ResistTier::Weak) item.status = HudItem::Status::Bad;
                    if (resist.tier == ResistTier::Immune) item.alpha = 0.55f;
                    items.push_back(item);
                }
                return items;
            }

            ImVec2 Measure(const Context& a_context) { return IconRow::Measure(Items(a_context), a_context); }
            void   Draw(ImDrawList* a_drawList, ImVec2 a_topLeft, const Context& a_context) { IconRow::Draw(a_drawList, a_topLeft, Items(a_context), a_context); }
        }

        namespace Effects {
            std::string TimerText(float a_seconds)
            {
                const int whole = static_cast<int>(std::ceil(a_seconds));
                return whole >= 60 ? std::to_string(whole / 60) + "m" : std::to_string(whole) + "s";
            }

            std::vector<std::string> s_timers;

            std::vector<HudItem::Content> Items(const Context& a_context)
            {
                const int count = (std::min)(static_cast<int>(a_context.data.effects.size()), (std::max)(0, a_context.settings.maxEffects));
                s_timers.clear();
                s_timers.reserve(count);
                std::vector<HudItem::Content> items;
                for (int i = 0; i < count; ++i) {
                    const auto& effect = a_context.data.effects[i];
                    auto* icon = TextureManager::GetEffectIcon(effect.iconId);
                    if (!icon) icon = TextureManager::GetEffectIcon("default");
                    s_timers.push_back(effect.timeRemaining > 0.0f ? TimerText(effect.timeRemaining) : "");
                    HudItem::Content item;
                    item.icon = reinterpret_cast<ImTextureID>(icon);
                    item.value = s_timers.back().c_str();
                    if (effect.harmful) item.status = HudItem::Status::Bad;
                    items.push_back(item);
                }
                return items;
            }

            ImVec2 Measure(const Context& a_context) { return IconRow::Measure(Items(a_context), a_context); }
            void   Draw(ImDrawList* a_drawList, ImVec2 a_topLeft, const Context& a_context) { IconRow::Draw(a_drawList, a_topLeft, Items(a_context), a_context); }
        }

        std::vector<HudItem::Content> DiscItems(const Context& a_context)
        {
            std::vector<HudItem::Content> items;
            if (a_context.defeated) return items;
            if (a_context.settings.showResists) items = Resists::Items(a_context);
            if (a_context.settings.showEffects) {
                auto effects = Effects::Items(a_context);
                items.insert(items.end(), effects.begin(), effects.end());
            }
            return items;
        }

        void DrawFace(ImDrawList* a_drawList, ImVec2 a_min, float a_size, ImTextureID a_texture, ImU32 a_edge, float a_edgeWidth, float a_scale)
        {
            const float s = a_scale;
            const ImVec2 max(a_min.x + a_size, a_min.y + a_size);
            a_drawList->AddRectFilled(ImVec2(a_min.x - 2.0f * s, a_min.y - 2.0f * s), ImVec2(max.x + 2.0f * s, max.y + 2.0f * s), kDark);
            if (a_texture) a_drawList->AddImage(a_texture, a_min, max);
            a_drawList->AddRect(a_min, max, a_edge, 0.0f, 0, a_edgeWidth);
            for (const ImVec2 corner : { a_min, ImVec2(max.x, a_min.y), max, ImVec2(a_min.x, max.y) })
                FillDiamond(a_drawList, corner, 3.0f * s, kGold);
        }

        void DrawSlainCross(ImDrawList* a_drawList, ImVec2 a_faceMin, float a_faceSize, float a_alpha, float a_stamp)
        {
            if (a_alpha <= 0.0f) return;
            auto* cross = TextureManager::GetPartyIcon("slain_cross");
            if (!cross) return;
            const float half = a_faceSize * 0.55f * a_stamp;
            const ImVec2 mid(a_faceMin.x + a_faceSize * 0.5f, a_faceMin.y + a_faceSize * 0.5f);
            a_drawList->AddImage(reinterpret_cast<ImTextureID>(cross), ImVec2(mid.x - half, mid.y - half), ImVec2(mid.x + half, mid.y + half),
                                 ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, static_cast<int>(255.0f * std::clamp(a_alpha, 0.0f, 1.0f))));
        }

        void DrawLevelDisc(ImDrawList* a_drawList, ImVec2 a_center, float a_radius, float a_textSize, std::uint16_t a_level, ImU32 a_ring, float a_scale)
        {
            if (a_level == 0) return;
            if (a_radius > 0.0f) {
                HUDDraw::GlowDiscStyle disc;
                disc.layers = 0;
                disc.ringThickness = 1.0f * a_scale;
                disc.fillCol = kDark;
                HUDDraw::DrawGlowDisc(a_drawList, a_center, a_radius, a_ring, disc);
            }
            const std::string level = std::to_string(a_level);
            const ImVec2 size = TextSize(a_textSize, level.c_str());
            DrawLabel(a_drawList, ImVec2(a_center.x - size.x * 0.5f, a_center.y - size.y * 0.5f), kText, a_textSize, level.c_str());
        }

        namespace Centerpiece {
            constexpr float kTop = 10.0f;
            constexpr float kFace = 92.0f;
            constexpr float kMinWidth = 240.0f;
            constexpr float kCrownW = 24.0f;
            constexpr float kCrownH = 19.0f;
            constexpr float kLevelRadius = 10.0f;
            constexpr float kNameSize = 17.0f;
            constexpr float kTypeSize = 11.0f;

            struct TypeLine {
                std::string lead;
                std::string rest;
            };

            TypeLine TypeLineOf(const Context& a_context)
            {
                const auto& data = a_context.data;
                const std::string dot = " \xC2\xB7 ";
                const std::string traits = data.traitLine.empty() ? data.raceName : data.traitLine;
                TypeLine line;
                line.lead = "Boss";
                std::string rest = data.typeName;
                if (!traits.empty()) rest += (rest.empty() ? "" : dot) + traits;
                if (!rest.empty()) line.rest = dot + rest;
                return line;
            }

            struct Layout {
                float  width = 0.0f;
                float  height = 0.0f;
                float  faceY = 0.0f;
                float  nameY = 0.0f;
                float  barY = -1.0f;
                float  resourcesY = -1.0f;
                float  typeY = -1.0f;
                float  discsY = -1.0f;
                ImVec2 discsSize{};
            };

            Layout LayoutOf(const Context& a_context, const std::vector<HudItem::Content>& a_discs)
            {
                const float s = a_context.scale;
                Layout layout;
                layout.faceY = kTop * s;
                layout.nameY = layout.faceY + kFace * s + (kLevelRadius + 4.0f) * s;
                float y = layout.nameY + TextSize(kNameSize * s, "Ag").y;
                if (!a_context.defeated) {
                    layout.barY = y + 3.0f * s;
                    y = layout.barY + Health::Measure(a_context).y;
                }
                if (a_context.settings.showResources && !a_context.defeated) {
                    layout.resourcesY = y + 4.0f * s;
                    y = layout.resourcesY + Resources::Measure(a_context).y;
                }
                if (a_context.boss) {
                    layout.typeY = y + 3.0f * s;
                    y = layout.typeY + TextSize(kTypeSize * s, "Ag").y;
                }
                float width = (std::max)(kMinWidth * s, Health::Measure(a_context).x);
                width = (std::max)(width, TextSize(kNameSize * s, a_context.data.name.c_str()).x);
                if (!a_discs.empty()) {
                    layout.discsSize = IconRow::Measure(a_discs, a_context);
                    layout.discsY = y + 5.0f * s;
                    y = layout.discsY + layout.discsSize.y;
                    width = (std::max)(width, layout.discsSize.x);
                }
                layout.width = width;
                layout.height = y;
                return layout;
            }

            ImVec2 Measure(const Context& a_context)
            {
                const auto layout = LayoutOf(a_context, DiscItems(a_context));
                return { layout.width, layout.height };
            }

            float NameY(const Context& a_context)
            {
                return LayoutOf(a_context, DiscItems(a_context)).nameY;
            }

            void DrawCrown(ImDrawList* a_drawList, ImVec2 a_center, float a_scale)
            {
                auto* crown = TextureManager::GetPartyIcon("crown");
                if (!crown) return;
                const float s = a_scale;
                const ImVec2 min(a_center.x - kCrownW * 0.5f * s, a_center.y - kCrownH * 0.5f * s);
                const ImVec2 max(a_center.x + kCrownW * 0.5f * s, a_center.y + kCrownH * 0.5f * s);
                const ImTextureID id = reinterpret_cast<ImTextureID>(crown);
                a_drawList->AddImage(id, ImVec2(min.x, min.y + s), ImVec2(max.x, max.y + s), ImVec2(0, 0), ImVec2(1, 1), IM_COL32(0, 0, 0, 200));
                a_drawList->AddImage(id, min, max, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(240, 200, 120, 255));
            }

            void DrawType(ImDrawList* a_drawList, float a_centerX, float a_y, const Context& a_context)
            {
                const float size = kTypeSize * a_context.scale;
                const TypeLine line = TypeLineOf(a_context);
                const float leadW = TextSize(size, line.lead.c_str()).x;
                const float x = a_centerX - (leadW + TextSize(size, line.rest.c_str()).x) * 0.5f;
                DrawLabel(a_drawList, ImVec2(x, a_y), kBossGold, size, line.lead.c_str(), false);
                DrawLabel(a_drawList, ImVec2(x + leadW, a_y), kTypeGrey, size, line.rest.c_str(), false);
            }

            void DrawShade(ImDrawList* a_drawList, ImVec2 a_topLeft, const Layout& a_layout, float a_scale)
            {
                HUDDraw::FadeBgStyle shade;
                shade.color = 0xC806070A;
                shade.solidFrac = 0.45f;
                shade.mode = HUDDraw::FadeBgMode::CenterOut;
                const float pad = 30.0f * a_scale;
                const float top = a_topLeft.y + a_layout.nameY - 4.0f * a_scale;
                HUDDraw::DrawFadeBg(a_drawList, ImVec2(a_topLeft.x - pad, top), ImVec2(a_topLeft.x + a_layout.width + pad, a_topLeft.y + a_layout.height + 4.0f * a_scale), shade);
            }

            void Draw(ImDrawList* a_drawList, ImVec2 a_topLeft, const Context& a_context)
            {
                const float s = a_context.scale;
                const auto discs = DiscItems(a_context);
                const Layout layout = LayoutOf(a_context, discs);
                const float cx = a_topLeft.x + layout.width * 0.5f;
                const ImTextureID texture = a_context.settings.showPortrait ? a_context.portrait : ImTextureID{};

                DrawShade(a_drawList, a_topLeft, layout, s);

                const float face = kFace * s;
                const ImVec2 faceMin(cx - face * 0.5f, a_topLeft.y + layout.faceY);
                if (a_context.boss)
                    HUDDraw::DrawGlowRect(a_drawList, faceMin, ImVec2(faceMin.x + face, faceMin.y + face), WithAlpha(kBossGold, 150), 2.0f * s, 3, 0.0f, false);
                DrawFace(a_drawList, faceMin, face, texture, a_context.boss ? kBossGold : WithAlpha(kGold, 220), (a_context.boss ? 2.0f : 1.0f) * s, s);
                if (a_context.boss && !a_context.defeated) DrawCrown(a_drawList, ImVec2(cx, faceMin.y), s);
                if (texture)
                    DrawLevelDisc(a_drawList, ImVec2(cx, faceMin.y + face), kLevelRadius * s, 10.0f * s, a_context.data.level, a_context.boss ? kBossGold : kGold, s);
                else
                    DrawLevelDisc(a_drawList, ImVec2(cx, faceMin.y + face * 0.5f), 0.0f, 30.0f * s, a_context.data.level, kGold, s);

                if (!(a_context.defeated && a_context.boss)) {
                    const char* name = a_context.data.name.c_str();
                    const ImVec2 size = TextSize(kNameSize * s, name);
                    DrawLabel(a_drawList, ImVec2(cx - size.x * 0.5f, a_topLeft.y + layout.nameY), a_context.boss ? IM_COL32(242, 215, 154, 255) : kText, kNameSize * s, name);
                }

                if (layout.barY >= 0.0f) {
                    const ImVec2 bar = Health::Measure(a_context);
                    Health::Draw(a_drawList, ImVec2(cx - bar.x * 0.5f, a_topLeft.y + layout.barY), a_context);
                }
                if (layout.resourcesY >= 0.0f) {
                    const ImVec2 lines = Resources::Measure(a_context);
                    Resources::Draw(a_drawList, ImVec2(cx - lines.x * 0.5f, a_topLeft.y + layout.resourcesY), a_context);
                }
                if (layout.typeY >= 0.0f) DrawType(a_drawList, cx, a_topLeft.y + layout.typeY, a_context);
                if (layout.discsY >= 0.0f)
                    IconRow::Draw(a_drawList, ImVec2(cx - layout.discsSize.x * 0.5f, a_topLeft.y + layout.discsY), discs, a_context);
            }
        }

        namespace Cell {
            constexpr float kFace = 58.0f;
            constexpr float kWidth = kFace;
            constexpr float kGapX = 12.0f;
            constexpr float kBarGap = 8.0f;
            constexpr float kBarHeight = 4.0f;
            constexpr float kHeight = kFace + kBarGap + kBarHeight;
            constexpr float kLevelRadius = 8.0f;
            constexpr float kCountSize = 11.0f;

            struct Data {
                RE::ActorHandle handle;
                RE::FormID      formID = 0;
                std::string     name;
                std::uint16_t   level = 0;
                float           health = 0.0f;
                int             count = 1;
                bool            aimed = false;
            };

            struct Fx {
                float joinGlow = 0.0f;
                float hit = 0.0f;
                float countPop = 0.0f;
                int   countDir = 0;
                bool  defeated = false;
            };

            struct Group {
                std::string             key;
                Data                    data;
                std::vector<RE::FormID> members;
            };

            Data DataOf(const EnemyTargetData::Pawn& a_pawn)
            {
                return { a_pawn.handle, a_pawn.formID, a_pawn.name, a_pawn.level, a_pawn.health, 1, a_pawn.aimed };
            }

            std::string SingleKey(RE::FormID a_formID) { return "#" + std::to_string(a_formID); }

            Group MergedOf(const std::vector<const EnemyTargetData::Pawn*>& a_pawns)
            {
                Group group{ a_pawns.front()->name, DataOf(*a_pawns.front()), {} };
                for (const auto* pawn : a_pawns) {
                    group.members.push_back(pawn->formID);
                    if (pawn->aimed) group.data = DataOf(*pawn);
                }
                group.data.count = static_cast<int>(a_pawns.size());
                return group;
            }

            std::vector<Group> TilesOf(const std::vector<EnemyTargetData::Pawn>& a_pawns, RE::FormID a_center, int a_room)
            {
                std::vector<std::vector<const EnemyTargetData::Pawn*>> byName;
                int tiles = 0;
                for (const auto& pawn : a_pawns) {
                    if (pawn.formID == a_center) continue;
                    auto same = std::ranges::find_if(byName, [&](const auto& a_list) { return a_list.front()->name == pawn.name; });
                    if (same == byName.end()) byName.push_back({ &pawn });
                    else same->push_back(&pawn);
                    ++tiles;
                }

                std::vector<bool> merged(byName.size(), false);
                while (tiles > a_room) {
                    int biggest = -1;
                    for (int i = 0; i < static_cast<int>(byName.size()); ++i)
                        if (!merged[i] && byName[i].size() > 1 && (biggest < 0 || byName[i].size() > byName[biggest].size())) biggest = i;
                    if (biggest < 0) break;
                    merged[biggest] = true;
                    tiles -= static_cast<int>(byName[biggest].size()) - 1;
                }

                std::vector<Group> groups;
                for (std::size_t i = 0; i < byName.size(); ++i) {
                    if (merged[i]) {
                        groups.push_back(MergedOf(byName[i]));
                        continue;
                    }
                    for (const auto* pawn : byName[i]) groups.push_back({ SingleKey(pawn->formID), DataOf(*pawn), { pawn->formID } });
                }
                return groups;
            }

            void DrawCount(ImDrawList* a_drawList, ImVec2 a_corner, const Data& a_data, const Fx& a_fx, float a_scale)
            {
                if (a_data.count <= 1 && a_fx.countPop <= 0.0f) return;
                const std::string count = "\xC3\x97" + std::to_string((std::max)(a_data.count, 1));
                HUDDraw::BadgeStyle badge = HUDDraw::BadgePresetStyle(HUDDraw::BadgePreset_Classic);
                badge.font = Font();
                badge.fontScale = kCountSize * a_scale * (1.0f + 0.35f * a_fx.countPop) / Font()->LegacySize;
                badge.padX = 4.0f * a_scale;
                badge.padY = 1.5f * a_scale;
                const ImU32 pop = a_fx.countDir < 0 ? IM_COL32(224, 80, 64, 255) : IM_COL32(255, 241, 200, 255);
                badge.textColor = ToArgb(a_fx.countPop > 0.0f ? LerpColor(kBossGold, pop, a_fx.countPop) : kBossGold);
                const ImVec2 size = HUDDraw::MeasureBadge(count.c_str(), badge);
                HUDDraw::DrawBadge(a_drawList, ImVec2(a_corner.x + size.x * 0.4f, a_corner.y - size.y * 0.4f), 1, count.c_str(), badge);
            }

            void Draw(ImDrawList* a_drawList, ImVec2 a_topLeft, const Data& a_data, ImTextureID a_texture, const Fx& a_fx, const Context& a_context)
            {
                const float s = a_context.scale;
                const float face = kFace * s;
                const ImVec2 faceMin = a_topLeft;
                const ImVec2 faceMax(faceMin.x + face, faceMin.y + face);
                const ImTextureID texture = a_context.settings.showPortrait ? a_texture : ImTextureID{};

                if (a_fx.joinGlow > 0.0f)
                    HUDDraw::DrawGlowRect(a_drawList, faceMin, faceMax, WithAlpha(kBossGold, static_cast<int>(a_fx.joinGlow * 220.0f)), 2.0f * s, 3, 0.0f, false);
                if (a_data.aimed)
                    a_drawList->AddRect(ImVec2(faceMin.x - 3.0f * s, faceMin.y - 3.0f * s), ImVec2(faceMax.x + 3.0f * s, faceMax.y + 3.0f * s), WithAlpha(kText, 110), 0.0f, 0, 2.0f * s);
                DrawFace(a_drawList, faceMin, face, texture, a_data.aimed ? kText : WithAlpha(kGold, 200), 1.0f * s, s);

                if (texture)
                    DrawLevelDisc(a_drawList, ImVec2(faceMin.x, faceMax.y), kLevelRadius * s, 8.0f * s, a_data.level, kGold, s);
                else
                    DrawLevelDisc(a_drawList, ImVec2(faceMin.x + face * 0.5f, faceMin.y + face * 0.5f), 0.0f, 20.0f * s, a_data.level, kGold, s);
                if (a_fx.defeated) return;
                DrawCount(a_drawList, ImVec2(faceMax.x, faceMin.y), a_data, a_fx, s);

                HUDDraw::BarStyle bar;
                bar.width = face;
                bar.height = kBarHeight * s;
                bar.fraction = a_data.health;
                bar.rounding = 1.0f * s;
                bar.fillColor = a_context.settings.healthColor;
                bar.tip = false;
                bar.edgeLight = false;
                bar.highlight = false;
                const ImVec2 barPos(faceMin.x, faceMax.y + kBarGap * s);
                HUDDraw::DrawBarStyled(a_drawList, barPos, bar);
                if (a_fx.hit > 0.0f)
                    a_drawList->AddRectFilled(barPos, ImVec2(barPos.x + bar.width, barPos.y + bar.height), IM_COL32(255, 225, 200, static_cast<int>(a_fx.hit * 170.0f)));
            }

            constexpr float kFocusName = 13.0f;
            constexpr float kFocusText = 11.0f;

            float FocusHeight(const Context& a_focus)
            {
                const float s = a_focus.scale;
                float height = 6.0f * s + TextSize(kFocusName * s, "Ag").y;
                if (a_focus.settings.showHealthText) height += TextSize(kFocusText * s, "0").y;
                const auto discs = DiscItems(a_focus);
                if (!discs.empty()) height += 4.0f * s + IconRow::Measure(discs, a_focus).y;
                return height;
            }

            void DrawFocus(ImDrawList* a_drawList, float a_centerX, float a_top, const Context& a_focus)
            {
                const float s = a_focus.scale;
                const auto& data = a_focus.data;
                const auto discs = DiscItems(a_focus);
                const ImVec2 discsSize = IconRow::Measure(discs, a_focus);
                const float nameW = TextSize(kFocusName * s, data.name.c_str()).x;
                const float halfW = (std::max)(nameW, discsSize.x) * 0.5f + 16.0f * s;

                HUDDraw::FadeBgStyle shade;
                shade.color = 0xC806070A;
                shade.solidFrac = 0.5f;
                shade.mode = HUDDraw::FadeBgMode::CenterOut;
                HUDDraw::DrawFadeBg(a_drawList, ImVec2(a_centerX - halfW, a_top), ImVec2(a_centerX + halfW, a_top + FocusHeight(a_focus)), shade);

                float y = a_top + 4.0f * s;
                DrawLabel(a_drawList, ImVec2(a_centerX - nameW * 0.5f, y), kText, kFocusName * s, data.name.c_str());
                y += TextSize(kFocusName * s, "Ag").y;
                if (a_focus.settings.showHealthText) {
                    char text[32] = {};
                    std::snprintf(text, sizeof(text), "%.0f / %.0f", std::ceil(data.health.current), data.health.max);
                    const ImVec2 size = TextSize(kFocusText * s, text);
                    DrawLabel(a_drawList, ImVec2(a_centerX - size.x * 0.5f, y), kTypeGrey, kFocusText * s, text, false);
                    y += size.y;
                }
                if (!discs.empty()) IconRow::Draw(a_drawList, ImVec2(a_centerX - discsSize.x * 0.5f, y + 4.0f * s), discs, a_focus);
            }

            void DrawMore(ImDrawList* a_drawList, ImVec2 a_topLeft, int a_more, float a_scale)
            {
                const float s = a_scale;
                const float face = kFace * s;
                const ImVec2 max(a_topLeft.x + face, a_topLeft.y + face);
                a_drawList->AddRectFilled(a_topLeft, max, IM_COL32(8, 9, 12, 215));
                a_drawList->AddRect(a_topLeft, max, WithAlpha(kGold, 120), 0.0f, 0, 1.0f * s);
                const std::string more = "+" + std::to_string(a_more);
                const ImVec2 size = TextSize(20.0f * s, more.c_str());
                DrawLabel(a_drawList, ImVec2(a_topLeft.x + (face - size.x) * 0.5f, a_topLeft.y + (face - size.y) * 0.5f), kText, 20.0f * s, more.c_str());
            }
        }

        namespace Wings {
            constexpr int   kPerSide = 3;
            constexpr int   kSlots = kPerSide * 2;
            constexpr float kGapToCenter = 16.0f;

            ImVec2 SlotPos(bool a_left, int a_column, float a_halfCenter, float a_top, float a_scale)
            {
                const float s = a_scale;
                const float step = static_cast<float>(a_column) * (Cell::kWidth + Cell::kGapX) * s;
                if (a_left) return { -a_halfCenter - (kGapToCenter + Cell::kWidth) * s - step, a_top };
                return { a_halfCenter + kGapToCenter * s + step, a_top };
            }

            float SideWidth(int a_columns, float a_scale)
            {
                if (a_columns == 0) return 0.0f;
                const float cols = static_cast<float>(a_columns);
                return (kGapToCenter + cols * Cell::kWidth + (cols - 1.0f) * Cell::kGapX + 10.0f) * a_scale;
            }

            float Height(int a_columns, float a_scale)
            {
                return a_columns == 0 ? 0.0f : Cell::kHeight * a_scale;
            }
        }

        std::unordered_map<RE::FormID, ImTextureID> s_portraits;

        ImTextureID PortraitOf(RE::FormID a_formID, const RE::ActorHandle& a_handle)
        {
            const bool live = Settings::GetSingleton()->livePortraitsParty && LivePortraitsBridge::Available();
            if (live) {
                if (const RE::NiPointer<RE::Actor> actor = a_handle.get())
                    return reinterpret_cast<ImTextureID>(TextureManager::GetPortrait(actor.get()));
            }
            if (auto found = s_portraits.find(a_formID); found != s_portraits.end()) return found->second;
            ImTextureID texture = 0;
            if (const RE::NiPointer<RE::Actor> actor = a_handle.get())
                texture = reinterpret_cast<ImTextureID>(TextureManager::GetPortrait(actor.get()));
            s_portraits[a_formID] = texture;
            return texture;
        }

        struct Shown {
            EnemyTargetData::Snapshot          main;
            bool                               boss = false;
            std::vector<EnemyTargetData::Pawn> pawns;
            std::vector<RE::FormID>            fallen;
        };

        Shown ReadShown()
        {
            Shown shown;
            const auto& settings = EnemyTargetSettings::Get();
            if (!settings.enabled) return shown;
            shown.main = EnemyTargetData::GetLead();
            shown.boss = shown.main.valid && shown.main.boss;
            if (shown.main.valid && settings.showOthers) shown.pawns = EnemyTargetData::GetPawns();
            shown.fallen = EnemyTargetData::GetFallen();
            return shown;
        }

        namespace Motion {
            namespace Timing {
                constexpr float kEnter = 0.35f;
                constexpr float kEnterSlide = 24.0f;
                constexpr float kJoinGlow = 1.4f;
                constexpr float kHit = 0.3f;
                constexpr float kShake = 3.0f;
                constexpr float kCount = 0.45f;
                constexpr float kDying = 1.0f;
                constexpr float kDim = 0.3f;
                constexpr float kStamp = 0.25f;
                constexpr float kStampSize = 0.4f;
                constexpr float kLeave = 0.4f;
                constexpr float kLinger = 3.0f;
                constexpr float kOutro = 1.2f;
                constexpr float kSlideRate = 12.0f;
                constexpr float kDeadDim = 0.8f;
                constexpr float kHitThreshold = 0.004f;
            }

            constexpr float kNever = -1000.0f;

            struct Track {
                std::string             key;
                Cell::Data              data;
                std::vector<RE::FormID> members;
                int                     order = 0;
                bool                    left = false;
                bool                    present = false;
                float                   shownAt = kNever;
                float                   hitAt = kNever;
                float                   countAt = kNever;
                int                     countDir = 0;
                float                   diedAt = kNever;
                float                   leftAt = kNever;
                float                   fade = Timing::kLeave;
                int                     column = -1;
                ImVec2                  pos{};
            };

            struct CenterTrack {
                EnemyTargetData::Snapshot data;
                bool                      boss = false;
                float                     shownAt = kNever;
                float                     hitAt = kNever;
                float                     diedAt = kNever;
                float                     leftAt = kNever;
                float                     fade = Timing::kLeave;
            };

            UIAnimation::KeyClock    s_clock;
            float                    s_now = 0.0f;
            float                    s_step = 0.0f;
            std::vector<Track>       s_tracks;
            std::optional<CenterTrack> s_center;
            std::vector<CenterTrack> s_outgoing;
            int                      s_joined = 0;
            float                    s_quietSince = kNever;
            int                      s_moreLeft = 0;
            int                      s_moreRight = 0;

            bool Started(float a_at) { return a_at > kNever; }
            float Age(float a_at) { return s_now - a_at; }
            float Fresh(float a_at, float a_length) { return Started(a_at) ? std::clamp(1.0f - Age(a_at) / a_length, 0.0f, 1.0f) : 0.0f; }
            float Done(float a_at, float a_length) { return Started(a_at) ? std::clamp(Age(a_at) / a_length, 0.0f, 1.0f) : 0.0f; }
            bool IsFallen(const Shown& a_shown, RE::FormID a_formID) { return std::ranges::find(a_shown.fallen, a_formID) != a_shown.fallen.end(); }

            void Tick()
            {
                bool reseed = false;
                s_step = s_clock.Tick(reseed);
                s_now += s_step;
            }

            bool Fallen(const Track& a_track) { return Started(a_track.diedAt); }
            bool OnRow(const Track& a_track) { return !Started(a_track.leftAt); }

            void MakeRoom(bool a_left)
            {
                int taken = 0;
                Track* oldest = nullptr;
                for (auto& track : s_tracks) {
                    if (!OnRow(track) || track.left != a_left) continue;
                    ++taken;
                    if (Fallen(track) && (!oldest || track.order < oldest->order)) oldest = &track;
                }
                if (taken < Wings::kPerSide || !oldest) return;
                oldest->leftAt = s_now;
            }

            Track& Join(Track a_track)
            {
                int left = 0;
                int right = 0;
                for (const auto& track : s_tracks)
                    if (OnRow(track) && !Fallen(track)) (track.left ? left : right) += 1;
                a_track.left = left < right;
                a_track.order = s_joined++;
                MakeRoom(a_track.left);
                return s_tracks.emplace_back(std::move(a_track));
            }

            void AddFallenTile(const CenterTrack& a_center)
            {
                Track tile;
                tile.key = "#slain" + std::to_string(a_center.data.formID);
                tile.data = { a_center.data.handle, a_center.data.formID, a_center.data.name, a_center.data.level, 0.0f, 1, false };
                tile.diedAt = s_now - 1.0f;
                Join(std::move(tile));
            }

            bool Quiet() { return Started(s_quietSince); }
            bool Lingering() { return Quiet() && Age(s_quietSince) < Timing::kLinger; }
            float LeaveFade() { return Quiet() ? Timing::kOutro : Timing::kLeave; }

            void RetireCenter()
            {
                s_center->leftAt = s_now;
                s_center->fade = LeaveFade();
                s_outgoing.push_back(std::move(*s_center));
                s_center.reset();
            }

            void UpdateCenter(const Shown& a_shown)
            {
                const auto& main = a_shown.main;
                if (s_center) {
                    auto& center = *s_center;
                    const bool same = main.valid && main.formID == center.data.formID;
                    const bool died = IsFallen(a_shown, center.data.formID) || (same && main.health.current <= 0.0f);
                    if (same && !died && !Started(center.diedAt)) {
                        if (main.health.current < center.data.health.current - 0.5f) center.hitAt = s_now;
                        center.data = main;
                        center.boss = a_shown.boss;
                    } else if (died || Started(center.diedAt)) {
                        if (!Started(center.diedAt)) {
                            center.diedAt = s_now;
                            center.data.health.current = 0.0f;
                        }
                        const bool newBoss = a_shown.boss && main.valid && !same;
                        const bool keep = center.boss ? (!Quiet() && !newBoss) || Lingering()
                                                      : Age(center.diedAt) < Timing::kDying || Lingering();
                        if (!keep) {
                            if (!Quiet()) AddFallenTile(center);
                            RetireCenter();
                        }
                    } else if (!Lingering()) {
                        RetireCenter();
                    }
                }
                if (!s_center && main.valid) s_center = CenterTrack{ main, a_shown.boss, s_now };
            }

            Track* FindLive(const std::string& a_key)
            {
                for (auto& track : s_tracks)
                    if (track.key == a_key && OnRow(track) && !Fallen(track)) return &track;
                return nullptr;
            }

            void UpdateCells(const Shown& a_shown)
            {
                for (auto& track : s_tracks) track.present = false;
                const RE::FormID centerID = s_center ? s_center->data.formID : 0;
                std::vector<Cell::Group> arrivals;
                for (auto& group : Cell::TilesOf(a_shown.pawns, centerID, Wings::kSlots)) {
                    Track* track = FindLive(group.key);
                    if (!track) {
                        arrivals.push_back(std::move(group));
                        continue;
                    }
                    if (group.data.count != track->data.count) {
                        track->countAt = s_now;
                        track->countDir = group.data.count > track->data.count ? 1 : -1;
                    }
                    if (group.data.formID == track->data.formID && group.data.health < track->data.health - Timing::kHitThreshold)
                        track->hitAt = s_now;
                    track->data = group.data;
                    track->members = group.members;
                    track->present = true;
                }

                const bool fightOver = !s_center && a_shown.pawns.empty() && !Lingering();
                for (auto& track : s_tracks) {
                    if (!OnRow(track) || track.present) continue;
                    if (Fallen(track)) {
                        if (fightOver) {
                            track.leftAt = s_now;
                            track.fade = LeaveFade();
                        }
                        continue;
                    }
                    const bool fell = track.data.health <= 0.0f ||
                                      std::ranges::any_of(track.members, [&](RE::FormID a_id) { return IsFallen(a_shown, a_id); });
                    if (fell) {
                        track.diedAt = s_now;
                        track.data.health = 0.0f;
                        continue;
                    }
                    if (Lingering()) continue;
                    track.leftAt = s_now;
                    track.fade = LeaveFade();
                }

                for (auto& group : arrivals) {
                    Track added;
                    added.key = std::move(group.key);
                    added.data = group.data;
                    added.members = std::move(group.members);
                    added.present = true;
                    Join(std::move(added));
                }
            }

            int AssignSide(bool a_left, float a_halfCenter, float a_wingTop, float a_scale)
            {
                std::vector<Track*> live;
                for (auto& track : s_tracks)
                    if (!Started(track.leftAt) && track.left == a_left) live.push_back(&track);
                std::ranges::stable_sort(live, {}, &Track::order);

                std::size_t shown = live.size();
                int more = 0;
                if (shown > Wings::kPerSide) {
                    shown = Wings::kPerSide - 1;
                    more = static_cast<int>(live.size() - shown);
                }
                const float ease = 1.0f - std::exp(-Timing::kSlideRate * s_step);
                for (std::size_t i = 0; i < live.size(); ++i) {
                    Track& track = *live[i];
                    if (i >= shown) {
                        track.column = -1;
                        continue;
                    }
                    const int column = static_cast<int>(i);
                    const ImVec2 target = Wings::SlotPos(a_left, column, a_halfCenter, a_wingTop, a_scale);
                    if (track.column < 0) {
                        track.pos = target;
                        track.shownAt = s_now;
                    } else {
                        track.pos.x += (target.x - track.pos.x) * ease;
                        track.pos.y += (target.y - track.pos.y) * ease;
                    }
                    track.column = column;
                }
                return more;
            }

            void AssignSlots(float a_halfCenter, float a_wingTop, float a_scale)
            {
                s_moreLeft = AssignSide(true, a_halfCenter, a_wingTop, a_scale);
                s_moreRight = AssignSide(false, a_halfCenter, a_wingTop, a_scale);
            }

            void DropFinished()
            {
                std::erase_if(s_tracks, [](const Track& a_track) { return Started(a_track.leftAt) && Age(a_track.leftAt) >= a_track.fade; });
                std::erase_if(s_outgoing, [](const CenterTrack& a_center) { return Age(a_center.leftAt) >= a_center.fade; });
            }

            bool Visible() { return s_center || !s_outgoing.empty() || !s_tracks.empty(); }

            void ResetWhenEmpty()
            {
                if (Visible()) return;
                s_joined = 0;
                s_portraits.clear();
            }

            void UpdateQuiet(const Shown& a_shown)
            {
                if (a_shown.main.valid) s_quietSince = kNever;
                else if (!Quiet()) s_quietSince = s_now;
            }

            void Update(const Shown& a_shown)
            {
                Tick();
                UpdateQuiet(a_shown);
                UpdateCenter(a_shown);
                UpdateCells(a_shown);
                DropFinished();
                ResetWhenEmpty();
            }

            struct Look {
                HUDDraw::LayerFx layer;
                ImVec2           offset{};
                Cell::Fx         cell;
                float            cross = 0.0f;
                float            stamp = 1.0f;
            };

            void LookDead(float a_diedAt, bool a_still, HUDDraw::LayerFx& a_layer, float& a_cross, float& a_stamp)
            {
                if (!Started(a_diedAt)) return;
                const float landed = a_still ? 1.0f : UIAnimation::EaseOut(Done(a_diedAt, Timing::kStamp));
                a_layer.dim = (a_still ? 1.0f : Done(a_diedAt, Timing::kDim)) * Timing::kDeadDim;
                a_cross = landed;
                a_stamp = 1.0f + Timing::kStampSize * (1.0f - landed);
            }

            Look LookOf(const Track& a_track, bool a_still, float a_scale)
            {
                Look look;
                look.cell.defeated = Fallen(a_track);
                LookDead(a_track.diedAt, a_still, look.layer, look.cross, look.stamp);
                if (a_still) return look;

                const float enter = UIAnimation::EaseOut(Done(a_track.shownAt, Timing::kEnter));
                look.layer.alpha = enter * (1.0f - Done(a_track.leftAt, a_track.fade));
                look.offset.y = -(1.0f - enter) * Timing::kEnterSlide * a_scale;

                const float hit = Fresh(a_track.hitAt, Timing::kHit);
                look.offset.x += std::sin(Age(a_track.hitAt) * 60.0f) * Timing::kShake * hit * a_scale;
                look.cell.hit = hit;
                look.cell.joinGlow = Fallen(a_track) ? 0.0f : Fresh(a_track.shownAt, Timing::kJoinGlow);
                look.cell.countPop = Fresh(a_track.countAt, Timing::kCount);
                look.cell.countDir = a_track.countDir;
                return look;
            }

            struct CenterLook {
                HUDDraw::LayerFx layer;
                ImVec2           offset{};
                float            defeated = 0.0f;
                float            cross = 0.0f;
                float            stamp = 1.0f;
            };

            CenterLook LookOf(const CenterTrack& a_center, bool a_still, float a_scale)
            {
                CenterLook look;
                LookDead(a_center.diedAt, a_still, look.layer, look.cross, look.stamp);
                if (a_center.boss && Started(a_center.diedAt)) look.defeated = a_still ? 1.0f : Done(a_center.diedAt, Timing::kDim);
                if (a_still) return look;
                const float enter = UIAnimation::EaseOut(Done(a_center.shownAt, Timing::kEnter));
                look.layer.alpha = enter * (1.0f - Done(a_center.leftAt, a_center.fade));
                look.offset.y = -(1.0f - enter) * 8.0f * a_scale;
                const float hit = Fresh(a_center.hitAt, Timing::kHit);
                look.offset.x = std::sin(Age(a_center.hitAt) * 60.0f) * 2.0f * hit * a_scale;
                look.defeated *= look.layer.alpha;
                return look;
            }
        }

        const EnemyTargetData::Snapshot kNoData{};

        Context ContextOf(const Motion::CenterTrack& a_center, float a_scale)
        {
            return Context{
                a_center.data,
                EnemyTargetSettings::Get(),
                a_scale,
                PortraitOf(a_center.data.formID, a_center.data.handle),
                kCenterBarWidth,
                kBarIdBase | a_center.data.formID,
                a_center.boss,
                Motion::Started(a_center.diedAt),
            };
        }

        void DrawCenter(ImDrawList* a_drawList, float a_middle, float a_top, const Motion::CenterTrack& a_center, bool a_still, float a_scale)
        {
            const Context context = ContextOf(a_center, a_scale);
            const Motion::CenterLook look = Motion::LookOf(a_center, a_still, a_scale);
            const ImVec2 size = Centerpiece::Measure(context);
            const ImVec2 topLeft(a_middle - size.x * 0.5f + look.offset.x, a_top + look.offset.y);

            const int layer = HUDDraw::LayerBegin(a_drawList);
            Centerpiece::Draw(a_drawList, topLeft, context);
            HUDDraw::LayerEnd(a_drawList, layer, look.layer);

            const float face = Centerpiece::kFace * a_scale;
            const ImVec2 faceMin(topLeft.x + (size.x - face) * 0.5f, topLeft.y + Centerpiece::kTop * a_scale);
            DrawSlainCross(a_drawList, faceMin, face, look.cross * look.layer.alpha, look.stamp);
            if (context.defeated && context.boss) {
                const int crown = HUDDraw::LayerBegin(a_drawList);
                Centerpiece::DrawCrown(a_drawList, ImVec2(faceMin.x + face * 0.5f, faceMin.y), a_scale);
                HUDDraw::LayerEnd(a_drawList, crown, HUDDraw::LayerFx{ look.layer.alpha, 0.0f });
            }

            if (look.defeated > 0.0f) {
                const float textSize = Centerpiece::kNameSize * 1.1f * a_scale;
                const char* label = "D E F E A T E D";
                const ImVec2 extent = TextSize(textSize, label);
                const ImVec2 pos(a_middle - extent.x * 0.5f, topLeft.y + Centerpiece::NameY(context));
                DrawLabel(a_drawList, pos, WithAlpha(kBossGold, static_cast<int>(255.0f * look.defeated)), textSize, label);
            }
        }

        void DrawBand(bool a_allowDrag)
        {
            auto& settings = EnemyTargetSettings::Get();
            const float s = std::clamp(static_cast<float>(settings.scale) / 100.0f, 0.5f, 2.0f);

            ImVec2 center{};
            auto measure = [&](const Motion::CenterTrack& a_track) {
                const ImVec2 size = Centerpiece::Measure(ContextOf(a_track, s));
                center.x = (std::max)(center.x, size.x);
                center.y = (std::max)(center.y, size.y);
            };
            for (const auto& old : Motion::s_outgoing) measure(old);
            if (Motion::s_center) measure(*Motion::s_center);
            if (center.x == 0.0f) center.x = Centerpiece::kMinWidth * s;
            const float tileTop = Centerpiece::kTop * s;
            Motion::AssignSlots(center.x * 0.5f, tileTop, s);

            const EnemyTargetData::Snapshot target = EnemyTargetData::GetTarget();
            const Context focus{ target, settings, s };
            auto focused = [&](const Motion::Track& a_track) {
                return target.valid && !Motion::Fallen(a_track) && a_track.data.formID == target.formID;
            };

            int columns = 0;
            float tilesHeight = 0.0f;
            for (const auto& track : Motion::s_tracks) {
                if (track.column < 0) continue;
                columns = (std::max)(columns, track.column + 1);
                if (focused(track)) tilesHeight = Cell::FocusHeight(focus);
            }
            if (Motion::s_moreLeft > 0 || Motion::s_moreRight > 0) columns = Wings::kPerSide;
            tilesHeight += Wings::Height(columns, s);
            const float side = Wings::SideWidth(columns, s);
            const ImVec2 total(center.x + side * 2.0f, (std::max)(center.y, tileTop + tilesHeight));

            const HudPanel::Placement placement{
                &settings.position.posX, &settings.position.posY,
                settings.position.growUp ? HUDFlow::Corner::BottomLeft : HUDFlow::Corner::TopLeft,
                true,
            };
            const auto panel = HudPanel::Begin("##enemyHudBand", placement, total, a_allowDrag);
            if (!panel.open) return;
            const float middle = panel.topLeft.x + total.x * 0.5f;
            const float top = panel.topLeft.y;

            const Context tileContext{ kNoData, settings, s };
            for (const auto& track : Motion::s_tracks) {
                if (track.column < 0) continue;
                const Motion::Look look = Motion::LookOf(track, a_allowDrag, s);
                const ImVec2 at(middle + track.pos.x + look.offset.x, top + track.pos.y + look.offset.y);
                const int layer = HUDDraw::LayerBegin(panel.drawList);
                Cell::Draw(panel.drawList, at, track.data, PortraitOf(track.data.formID, track.data.handle), look.cell, tileContext);
                if (focused(track)) Cell::DrawFocus(panel.drawList, at.x + Cell::kFace * s * 0.5f, at.y + Cell::kHeight * s, focus);
                HUDDraw::LayerEnd(panel.drawList, layer, look.layer);
                DrawSlainCross(panel.drawList, at, Cell::kFace * s, look.cross * look.layer.alpha, look.stamp);
            }
            auto drawMore = [&](bool a_left, int a_more) {
                if (a_more <= 0) return;
                const ImVec2 slot = Wings::SlotPos(a_left, Wings::kPerSide - 1, center.x * 0.5f, tileTop, s);
                Cell::DrawMore(panel.drawList, ImVec2(middle + slot.x, top + slot.y), a_more, s);
            };
            drawMore(true, Motion::s_moreLeft);
            drawMore(false, Motion::s_moreRight);

            for (const auto& old : Motion::s_outgoing) DrawCenter(panel.drawList, middle, top, old, a_allowDrag, s);
            if (Motion::s_center) DrawCenter(panel.drawList, middle, top, *Motion::s_center, a_allowDrag, s);
            HudPanel::End();
        }
    }

    void RenderHUD()
    {
        if (MenuUtils::ShouldBlockOverlay()) return;
        const Shown shown = ReadShown();
        Motion::Update(shown);
        VanillaEnemyBar::SetHidden(shown.main.valid || Motion::Visible());
        if (!Motion::Visible()) return;

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        DrawBand(false);
        ImGui::EndFrame();
        ImGui::Render();
        ImGuiRenderer::RenderToBoundTarget(ImGui::GetDrawData());
    }

    void RenderPreview()
    {
        Motion::Update(ReadShown());
        if (Motion::Visible()) DrawBand(true);
    }
}
