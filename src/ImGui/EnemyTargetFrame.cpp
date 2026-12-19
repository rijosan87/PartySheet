#include "../../includes/ImGui/EnemyTargetFrame.h"
#include "../../includes/ImGui/EnemyTargetData.h"
#include "../../includes/ImGui/EnemyTargetSettings.h"
#include "../../includes/ImGui/Renderer.h"
#include "../../includes/BackgroundManager.h"
#include "../../includes/FontManager.h"
#include "../../includes/MenuUtils.h"
#include "../../includes/Settings.h"
#include "../../includes/TextureManager.h"
#include "../../includes/Utils/PortraitCrop.h"
#include "../../includes/UIAnimation.h"
#include "../../includes/Utils/BarRenderer.h"
#include "../../includes/Utils/DirectionArrow.h"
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

        float s_bandHeight = 0.0f;

        struct Flip {
            bool  up = false;
            float top = 0.0f;
            float height = 0.0f;
            float Y(float a_y, float a_h) const { return up ? top + height - a_y - a_h : top + a_y; }
        };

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
                style.countBelow = true;
                style.statusRing = false;
                style.warningColor = style.badColor;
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
                ImVec2 size = HUDFlow::Arrange(sizes, FlowFor(a_context)).size;
                size.y += 8.0f * a_context.scale;
                return size;
            }

            void Draw(ImDrawList* a_drawList, ImVec2 a_topLeft, const std::vector<HudItem::Content>& a_items, const Context& a_context)
            {
                if (a_items.empty()) return;
                HudItem::DrawList(a_drawList, a_topLeft, a_items, StyleFor(a_context), FlowFor(a_context));
            }
        }

        namespace Resists {
            constexpr std::size_t kMaxWeak = 2;
            constexpr std::size_t kMaxMajor = 2;

            std::vector<std::string> s_plates;

            std::string PlateText(const ResistVerdicts::Verdict& a_verdict, bool a_weak)
            {
                if (a_verdict.hasPercent) return std::to_string(std::lround(a_verdict.percent)) + "%";
                return a_weak ? "Weak" : "High";
            }
            std::vector<HudItem::Content> Items(const Context& a_context)
            {
                const auto summary = ResistVerdicts::Summary(a_context.data.resists, kMaxWeak, kMaxMajor);
                s_plates.clear();
                s_plates.reserve(summary.weak.size() + summary.resists.size());
                std::vector<HudItem::Content> items;
                auto add = [&](const ResistVerdicts::Verdict& a_verdict, bool a_weak) {
                    s_plates.push_back(PlateText(a_verdict, a_weak));
                    HudItem::Content item;
                    item.icon = reinterpret_cast<ImTextureID>(TextureManager::GetPartyIcon(a_verdict.icon));
                    item.value = s_plates.back().c_str();
                    if (a_weak) item.status = HudItem::Status::Warning;
                    if (a_verdict.strength == ResistVerdicts::Strength::Immune) item.alpha = 0.55f;
                    items.push_back(item);
                };
                for (const auto& verdict : summary.weak) add(verdict, true);
                for (const auto& verdict : summary.resists) add(verdict, false);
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

            constexpr std::uint32_t kHarmTint = 0xFFE86A5C;
            constexpr std::uint32_t kBuffTint = 0xFF6ADC7E;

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
                    item.status = effect.harmful ? HudItem::Status::Bad : HudItem::Status::Good;
                    item.color = effect.harmful ? kHarmTint : kBuffTint;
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
            if (a_context.settings.showResists && a_context.data.resistsKnown) items = Resists::Items(a_context);
            if (a_context.settings.showEffects) {
                auto effects = Effects::Items(a_context);
                items.insert(items.end(), effects.begin(), effects.end());
            }
            return items;
        }

        enum class Metal { Iron, Lit, Dead, Gold };

        void DrawMetalFrame(ImDrawList* a_drawList, ImVec2 a_min, ImVec2 a_max, Metal a_metal, float a_scale)
        {
            const float band = 2.0f * a_scale;
            ImU32 top = IM_COL32(92, 89, 85, 255), bottom = IM_COL32(28, 27, 25, 255);
            if (a_metal == Metal::Lit) { top = IM_COL32(140, 135, 128, 255); bottom = IM_COL32(46, 44, 41, 255); }
            if (a_metal == Metal::Dead) { top = IM_COL32(74, 72, 70, 255); bottom = IM_COL32(36, 35, 34, 255); }
            if (a_metal == Metal::Gold) { top = IM_COL32(200, 165, 95, 255); bottom = IM_COL32(80, 58, 28, 255); }
            a_drawList->AddRectFilled(ImVec2(a_min.x - band - a_scale, a_min.y - band - a_scale), ImVec2(a_max.x + band + a_scale, a_max.y + band + a_scale), IM_COL32(5, 5, 6, 255));
            a_drawList->AddRectFilledMultiColor(ImVec2(a_min.x - band, a_min.y - band), ImVec2(a_max.x + band, a_max.y + band), top, top, bottom, bottom);
        }

        void DrawInnerEdge(ImDrawList* a_drawList, ImVec2 a_min, ImVec2 a_max, float a_scale)
        {
            a_drawList->AddRectFilledMultiColor(a_min, ImVec2(a_max.x, a_min.y + 8.0f * a_scale), IM_COL32(255, 255, 255, 20), IM_COL32(255, 255, 255, 20),
                                                IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, 0));
            a_drawList->AddRect(a_min, a_max, IM_COL32(0, 0, 0, 190), 0.0f, 0, a_scale);
        }

        void DrawPortrait(ImDrawList* a_drawList, ImVec2 a_min, ImVec2 a_max, ImTextureID a_texture)
        {
            a_drawList->AddRectFilled(a_min, a_max, kDark);
            if (!a_texture) return;
            const float aspect = (a_max.x - a_min.x) / (std::max)(a_max.y - a_min.y, 1.0f);
            const auto& values = EnemyTargetSettings::Get();
            const auto crop = PortraitCrop::Make(values.portraitZoom, values.portraitFocusU, values.portraitFocusV, aspect);
            a_drawList->AddImage(a_texture, a_min, a_max, crop.uv0, crop.uv1);
        }

        void DrawFace(ImDrawList* a_drawList, ImVec2 a_min, float a_size, ImTextureID a_texture, Metal a_metal, float a_scale)
        {
            const ImVec2 max(a_min.x + a_size, a_min.y + a_size);
            DrawMetalFrame(a_drawList, a_min, max, a_metal, a_scale);
            DrawPortrait(a_drawList, a_min, max, a_texture);
            DrawInnerEdge(a_drawList, a_min, max, a_scale);
        }

        void DrawSlainCross(ImDrawList* a_drawList, ImVec2 a_faceMin, ImVec2 a_faceSize, float a_alpha, float a_stamp)
        {
            if (a_alpha <= 0.0f) return;
            auto* cross = TextureManager::GetPartyIcon("slain_cross");
            if (!cross) return;
            const float half = (std::min)(a_faceSize.x, a_faceSize.y) * 0.55f * a_stamp;
            const ImVec2 mid(a_faceMin.x + a_faceSize.x * 0.5f, a_faceMin.y + a_faceSize.y * 0.5f);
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

        void DrawDirection(ImDrawList* a_drawList, ImVec2 a_center, float a_radius, RE::ActorHandle a_handle, float a_scale)
        {
            if (!EnemyTargetSettings::Get().showDirection) return;
            auto* player = RE::PlayerCharacter::GetSingleton();
            const RE::NiPointer<RE::Actor> actor = a_handle.get();
            if (!player || !actor) return;
            const float angle = DirectionArrow::AngleTo(player, actor.get(), DirectionArrow::ViewYaw(player));
            constexpr float kAhead = 0.6f;
            const float alpha = std::abs(angle) < kAhead ? 0.35f : 1.0f;

            HUDDraw::GlowDiscStyle disc;
            disc.layers = 0;
            disc.ringThickness = 1.0f * a_scale;
            disc.fillCol = WithAlpha(kDark, static_cast<int>(242.0f * alpha));
            HUDDraw::DrawGlowDisc(a_drawList, a_center, a_radius, WithAlpha(kGold, static_cast<int>(220.0f * alpha)), disc);
            auto* arrow = TextureManager::GetPartyIcon("Direction");
            DirectionArrow::Draw(a_drawList, a_center, a_radius * 1.5f, angle, reinterpret_cast<ImTextureID>(arrow), WithAlpha(kText, static_cast<int>(255.0f * alpha)));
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

            void DrawShade(ImDrawList* a_drawList, float a_left, const Flip& a_flip, const Layout& a_layout, float a_scale)
            {
                HUDDraw::FadeBgStyle shade;
                shade.color = 0xC806070A;
                shade.solidFrac = 0.45f;
                shade.mode = HUDDraw::FadeBgMode::CenterOut;
                const float pad = 30.0f * a_scale;
                const float y = a_layout.nameY - 4.0f * a_scale;
                const float h = a_layout.height + 4.0f * a_scale - y;
                const float top = a_flip.Y(y, h);
                HUDDraw::DrawFadeBg(a_drawList, ImVec2(a_left - pad, top), ImVec2(a_left + a_layout.width + pad, top + h), shade);
            }

            Flip FlipOf(ImVec2 a_topLeft, const Layout& a_layout, bool a_up) { return { a_up, a_topLeft.y, a_layout.height }; }

            float FaceTop(ImVec2 a_topLeft, const Context& a_context, bool a_up)
            {
                const Layout layout = LayoutOf(a_context, DiscItems(a_context));
                return FlipOf(a_topLeft, layout, a_up).Y(layout.faceY, kFace * a_context.scale);
            }

            float NameTop(ImVec2 a_topLeft, const Context& a_context, bool a_up)
            {
                const Layout layout = LayoutOf(a_context, DiscItems(a_context));
                return FlipOf(a_topLeft, layout, a_up).Y(layout.nameY, TextSize(kNameSize * a_context.scale, "Ag").y);
            }

            void Draw(ImDrawList* a_drawList, ImVec2 a_topLeft, const Context& a_context, bool a_up)
            {
                const float s = a_context.scale;
                const auto discs = DiscItems(a_context);
                const Layout layout = LayoutOf(a_context, discs);
                const Flip flip = FlipOf(a_topLeft, layout, a_up);
                const float cx = a_topLeft.x + layout.width * 0.5f;
                const ImTextureID texture = a_context.settings.showPortrait ? a_context.portrait : ImTextureID{};

                DrawShade(a_drawList, a_topLeft.x, flip, layout, s);

                const float face = kFace * s;
                const ImVec2 faceMin(cx - face * 0.5f, flip.Y(layout.faceY, face));
                if (a_context.boss)
                    HUDDraw::DrawGlowRect(a_drawList, faceMin, ImVec2(faceMin.x + face, faceMin.y + face), WithAlpha(kBossGold, 150), 2.0f * s, 3, 0.0f, false);
                DrawFace(a_drawList, faceMin, face, texture, a_context.defeated ? Metal::Dead : (a_context.boss ? Metal::Gold : Metal::Iron), s);
                if (a_context.boss && !a_context.defeated) DrawCrown(a_drawList, ImVec2(cx, faceMin.y), s);
                if (texture)
                    DrawLevelDisc(a_drawList, ImVec2(cx, faceMin.y + face), kLevelRadius * s, 10.0f * s, a_context.data.level, a_context.boss ? kBossGold : kGold, s);
                else
                    DrawLevelDisc(a_drawList, ImVec2(cx, faceMin.y + face * 0.5f), 0.0f, 30.0f * s, a_context.data.level, kGold, s);
                if (!a_context.defeated) {
                    const float arrowRadius = 9.0f * s;
                    DrawDirection(a_drawList, ImVec2(faceMin.x + 4.0f * s + arrowRadius, faceMin.y + face - 4.0f * s - arrowRadius), arrowRadius, a_context.data.handle, s);
                }

                if (!(a_context.defeated && a_context.boss)) {
                    const char* name = a_context.data.name.c_str();
                    const ImVec2 size = TextSize(kNameSize * s, name);
                    DrawLabel(a_drawList, ImVec2(cx - size.x * 0.5f, flip.Y(layout.nameY, size.y)), a_context.boss ? IM_COL32(242, 215, 154, 255) : kText, kNameSize * s, name);
                }

                if (layout.barY >= 0.0f) {
                    const ImVec2 bar = Health::Measure(a_context);
                    Health::Draw(a_drawList, ImVec2(cx - bar.x * 0.5f, flip.Y(layout.barY, bar.y)), a_context);
                }
                if (layout.resourcesY >= 0.0f) {
                    const ImVec2 lines = Resources::Measure(a_context);
                    Resources::Draw(a_drawList, ImVec2(cx - lines.x * 0.5f, flip.Y(layout.resourcesY, lines.y)), a_context);
                }
                if (layout.typeY >= 0.0f) DrawType(a_drawList, cx, flip.Y(layout.typeY, TextSize(kTypeSize * s, "Ag").y), a_context);
                if (layout.discsY >= 0.0f)
                    IconRow::Draw(a_drawList, ImVec2(cx - layout.discsSize.x * 0.5f, flip.Y(layout.discsY, layout.discsSize.y)), discs, a_context);
            }
        }

        namespace Cell {
            constexpr float kWidth = 60.0f;
            constexpr float kHeight = 76.0f;
            constexpr std::uint64_t kTileBarIdBase = 0xE7A2000000000000ull;
            constexpr float kCountSize = 10.0f;
            constexpr float kNumberSize = 11.0f;
            constexpr float kLevelSize = 12.0f;
            constexpr int kLevelAbove = 5;
            constexpr int kLevelFarAbove = 10;
            constexpr std::uint32_t kLevelWeak = 0xF0585652;
            constexpr std::uint32_t kLevelEven = 0xF07A6A48;
            constexpr std::uint32_t kLevelHard = 0xF0B86A1C;
            constexpr std::uint32_t kLevelDeadly = 0xF0A82418;
            constexpr std::uint32_t kLevelNumber = 0xFFF4ECD8;
            constexpr bool  kNoDuotone = false;
            constexpr ImU32 kWash = IM_COL32(125, 18, 13, 150);
            constexpr ImU32 kWashEdge = IM_COL32(224, 71, 58, 230);

            struct Data {
                RE::ActorHandle handle;
                RE::FormID      formID = 0;
                std::string     name;
                std::uint16_t   level = 0;
                float           health = 0.0f;
                int             count = 1;
                bool            aimed = false;
                float           healthCurrent = 0.0f;
                float           healthMax = 0.0f;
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
                return { a_pawn.handle, a_pawn.formID, a_pawn.name, a_pawn.level, a_pawn.health, 1, a_pawn.aimed, a_pawn.healthCurrent, a_pawn.healthMax };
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
                constexpr int kTopRightCorner = 1;
                HUDDraw::DrawBadge(a_drawList, a_corner, kTopRightCorner, count.c_str(), badge);
            }

            void DrawWash(ImDrawList* a_drawList, ImVec2 a_min, ImVec2 a_max, const Data& a_data, float a_scale)
            {
                const float fraction = std::clamp(HUDDraw::TickBarValue(kTileBarIdBase | a_data.formID, a_data.health), 0.0f, 1.0f);
                if (fraction >= 1.0f) return;
                const float edgeY = a_min.y + (a_max.y - a_min.y) * (1.0f - fraction);
                a_drawList->AddRectFilled(a_min, ImVec2(a_max.x, edgeY), kWash);
                if (fraction > 0.0f) a_drawList->AddRectFilled(ImVec2(a_min.x, edgeY - a_scale), ImVec2(a_max.x, edgeY + a_scale), kWashEdge);
            }

            void DrawNumbers(ImDrawList* a_drawList, ImVec2 a_min, ImVec2 a_max, const Data& a_data, float a_scale)
            {
                if (a_data.healthMax <= 0.0f) return;
                const float strip = 20.0f * a_scale;
                a_drawList->AddRectFilledMultiColor(ImVec2(a_min.x, a_max.y - strip), a_max, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                                                    IM_COL32(0, 0, 0, 215), IM_COL32(0, 0, 0, 215));
                char text[32];
                std::snprintf(text, sizeof(text), "%.0f / %.0f", std::ceil(a_data.healthCurrent), a_data.healthMax);
                const float size = kNumberSize * a_scale;
                const ImVec2 extent = TextSize(size, text);
                DrawLabel(a_drawList, ImVec2((a_min.x + a_max.x - extent.x) * 0.5f, a_max.y - extent.y - 2.0f * a_scale), kText, size, text, kNoDuotone);
            }

            void DrawHealthBar(ImDrawList* a_drawList, ImVec2 a_min, ImVec2 a_max, const Data& a_data, const Context& a_context)
            {
                const float s = a_context.scale;
                const float height = 13.0f * s;
                const float fraction = std::clamp(HUDDraw::TickBarValue(kTileBarIdBase | a_data.formID, a_data.health), 0.0f, 1.0f);

                HUDDraw::BarStyle bar;
                bar.width = a_max.x - a_min.x;
                bar.height = height;
                bar.fraction = fraction;
                bar.ghostFraction = BarRenderer::TickGhost(kTileBarIdBase | a_data.formID, fraction);
                bar.rounding = 0.0f;
                bar.edgeLightSize = 18.0f * s;
                bar.fillColor = a_context.settings.healthColor;
                HUDDraw::DrawBarStyled(a_drawList, ImVec2(a_min.x, a_max.y - height), bar);

                if (!a_context.settings.showHealthText || a_data.healthMax <= 0.0f) return;
                char text[32];
                std::snprintf(text, sizeof(text), "%.0f / %.0f", std::ceil(a_data.healthCurrent), a_data.healthMax);
                const float size = kNumberSize * s;
                const ImVec2 extent = TextSize(size, text);
                DrawLabel(a_drawList, ImVec2((a_min.x + a_max.x - extent.x) * 0.5f, a_max.y - (height + extent.y) * 0.5f), kText, size, text, kNoDuotone);
            }

            std::uint32_t LevelColor(std::uint16_t a_level)
            {
                const auto* player = RE::PlayerCharacter::GetSingleton();
                if (!player) return kLevelEven;
                const int gap = static_cast<int>(a_level) - static_cast<int>(player->GetLevel());
                if (gap >= kLevelFarAbove) return kLevelDeadly;
                if (gap >= kLevelAbove) return kLevelHard;
                if (gap <= -kLevelAbove) return kLevelWeak;
                return kLevelEven;
            }

            void DrawLevelBadge(ImDrawList* a_drawList, ImVec2 a_corner, std::uint16_t a_level, float a_scale)
            {
                if (a_level == 0) return;
                const std::string level = std::to_string(a_level);
                HUDDraw::BadgeStyle badge = HUDDraw::BadgePresetStyle(HUDDraw::BadgePreset_Classic);
                badge.font = Font();
                badge.fontScale = kLevelSize * a_scale / Font()->LegacySize;
                badge.rounding = 2.0f * a_scale;
                badge.padX = 4.0f * a_scale;
                badge.padY = 2.0f * a_scale;
                badge.shadow = false;
                HUDDraw::TintBadge(badge, LevelColor(a_level));
                badge.textColor = kLevelNumber;
                const ImVec2 size = HUDDraw::MeasureBadge(level.c_str(), badge);
                if (size.x < size.y) badge.padX += (size.y - size.x) * 0.5f;
                constexpr int kTopLeftCorner = 0;
                HUDDraw::DrawBadge(a_drawList, a_corner, kTopLeftCorner, level.c_str(), badge);
            }

            void Draw(ImDrawList* a_drawList, ImVec2 a_topLeft, const Data& a_data, ImTextureID a_texture, const Fx& a_fx, const Context& a_context)
            {
                const float s = a_context.scale;
                const ImVec2 cardMin = a_topLeft;
                const ImVec2 cardMax(cardMin.x + kWidth * s, cardMin.y + kHeight * s);
                const ImTextureID texture = a_context.settings.showPortrait ? a_texture : ImTextureID{};

                if (a_fx.joinGlow > 0.0f)
                    HUDDraw::DrawGlowRect(a_drawList, cardMin, cardMax, WithAlpha(kBossGold, static_cast<int>(a_fx.joinGlow * 220.0f)), 2.0f * s, 3, 0.0f, false);
                DrawMetalFrame(a_drawList, cardMin, cardMax, a_fx.defeated ? Metal::Dead : (a_data.aimed ? Metal::Lit : Metal::Iron), s);
                DrawPortrait(a_drawList, cardMin, cardMax, texture);
                const bool wash = a_context.settings.healthDisplay == EnemyTargetSettings::kHealthWash;
                if (!a_fx.defeated && wash) DrawWash(a_drawList, cardMin, cardMax, a_data, s);
                if (a_fx.hit > 0.0f) a_drawList->AddRectFilled(cardMin, cardMax, IM_COL32(255, 225, 200, static_cast<int>(a_fx.hit * 90.0f)));
                if (!a_fx.defeated) {
                    if (!wash) DrawHealthBar(a_drawList, cardMin, cardMax, a_data, a_context);
                    else if (a_context.settings.showHealthText) DrawNumbers(a_drawList, cardMin, cardMax, a_data, s);
                }
                DrawInnerEdge(a_drawList, cardMin, cardMax, s);

                const float inset = 3.0f * s;

                if (texture)
                    DrawLevelBadge(a_drawList, cardMin, a_data.level, s);
                else
                    DrawLevelDisc(a_drawList, ImVec2((cardMin.x + cardMax.x) * 0.5f, (cardMin.y + cardMax.y) * 0.5f - 6.0f * s), 0.0f, 20.0f * s, a_data.level, kGold, s);
                if (a_fx.defeated) return;
                const float arrowRadius = 7.0f * s;
                DrawDirection(a_drawList, ImVec2(cardMin.x + inset + arrowRadius, cardMax.y - 14.0f * s - arrowRadius), arrowRadius, a_data.handle, s);
                DrawCount(a_drawList, ImVec2(cardMax.x - inset, cardMin.y + inset), a_data, a_fx, s);
            }

            constexpr float kFocusName = 13.0f;

            float FocusHeight(const Context& a_focus)
            {
                const float s = a_focus.scale;
                float height = 6.0f * s + TextSize(kFocusName * s, "Ag").y;
                const auto discs = DiscItems(a_focus);
                if (!discs.empty()) height += 5.0f * s + IconRow::Measure(discs, a_focus).y;
                return height;
            }

            void DrawFocus(ImDrawList* a_drawList, float a_centerX, float a_cardTop, float a_cardBottom, const Context& a_focus, bool a_up)
            {
                const float s = a_focus.scale;
                const auto& data = a_focus.data;
                const auto discs = DiscItems(a_focus);
                const ImVec2 discsSize = IconRow::Measure(discs, a_focus);
                const float nameW = TextSize(kFocusName * s, data.name.c_str()).x;
                const float nameH = TextSize(kFocusName * s, "Ag").y;
                const float halfW = (std::max)(nameW, discsSize.x) * 0.5f + 16.0f * s;
                const float height = FocusHeight(a_focus);
                const Flip flip{ a_up, a_up ? a_cardTop - height : a_cardBottom, height };

                HUDDraw::FadeBgStyle shade;
                shade.color = 0xC806070A;
                shade.solidFrac = 0.5f;
                shade.mode = HUDDraw::FadeBgMode::CenterOut;
                HUDDraw::DrawFadeBg(a_drawList, ImVec2(a_centerX - halfW, flip.top), ImVec2(a_centerX + halfW, flip.top + height), shade);

                const float nameY = 4.0f * s;
                DrawLabel(a_drawList, ImVec2(a_centerX - nameW * 0.5f, flip.Y(nameY, nameH)), kText, kFocusName * s, data.name.c_str(), kNoDuotone);
                if (!discs.empty())
                    IconRow::Draw(a_drawList, ImVec2(a_centerX - discsSize.x * 0.5f, flip.Y(nameY + nameH + 5.0f * s, discsSize.y)), discs, a_focus);
            }

            void DrawMore(ImDrawList* a_drawList, ImVec2 a_topLeft, int a_more, float a_scale)
            {
                const float s = a_scale;
                const ImVec2 max(a_topLeft.x + kWidth * s, a_topLeft.y + kHeight * s);
                DrawMetalFrame(a_drawList, a_topLeft, max, Metal::Iron, s);
                a_drawList->AddRectFilled(a_topLeft, max, IM_COL32(8, 9, 12, 235));
                DrawInnerEdge(a_drawList, a_topLeft, max, s);
                const std::string more = "+" + std::to_string(a_more);
                const ImVec2 size = TextSize(20.0f * s, more.c_str());
                DrawLabel(a_drawList, ImVec2(a_topLeft.x + (kWidth * s - size.x) * 0.5f, a_topLeft.y + (kHeight * s - size.y) * 0.5f), kText, 20.0f * s, more.c_str());
            }
        }

        namespace Wings {
            int PerSide() { return std::clamp(EnemyTargetSettings::Get().tilesPerSide, 1, 12); }
            int Slots() { return PerSide() * 2; }
            float Gap() { return static_cast<float>(std::clamp(EnemyTargetSettings::Get().tileGap, 0, 40)); }

            ImVec2 SlotPos(bool a_left, int a_column, float a_halfCenter, float a_top, float a_scale)
            {
                const float s = a_scale;
                const float step = static_cast<float>(a_column) * (Cell::kWidth + Gap()) * s;
                if (a_left) return { -a_halfCenter - (Gap() + Cell::kWidth) * s - step, a_top };
                return { a_halfCenter + Gap() * s + step, a_top };
            }

            float SideWidth(int a_columns, float a_scale)
            {
                if (a_columns == 0) return 0.0f;
                const float cols = static_cast<float>(a_columns);
                return (Gap() + cols * Cell::kWidth + (cols - 1.0f) * Gap() + 10.0f) * a_scale;
            }

            float Height(int a_columns, float a_scale)
            {
                return a_columns == 0 ? 0.0f : Cell::kHeight * a_scale;
            }
        }

        std::unordered_map<RE::FormID, ImTextureID> s_portraits;

        ImTextureID PortraitOf(RE::FormID a_formID, const RE::ActorHandle& a_handle)
        {
            const int source = EnemyTargetSettings::Get().portraitSource;
            if (source != static_cast<int>(TextureManager::PortraitSource::Images)) {
                if (const RE::NiPointer<RE::Actor> actor = a_handle.get())
                    return reinterpret_cast<ImTextureID>(TextureManager::GetPortrait(actor.get(), source));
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
            EnemyTargetData::Snapshot          focus;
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
            if (shown.main.valid && settings.showOthers) {
                shown.pawns = EnemyTargetData::GetPawns();
                shown.focus = EnemyTargetData::GetTarget();
            }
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
                constexpr float kFallenHold = 5.0f;
                constexpr float kFocusRate = 10.0f;
                constexpr float kFocusGrow = 0.2f;
                constexpr float kLeadDim = 0.4f;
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
                float                   focus = 0.0f;
                bool                    swapped = false;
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
            float                    s_leadDim = 0.0f;
            float                    s_centerFocus = 0.0f;

            struct SwapSpot {
                RE::FormID formID = 0;
                bool       left = false;
                int        order = 0;
            };
            SwapSpot s_swap;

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
                if (taken < Wings::PerSide() || !oldest) return;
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

            Track* FindLive(const std::string& a_key)
            {
                for (auto& track : s_tracks)
                    if (track.key == a_key && OnRow(track) && !Fallen(track)) return &track;
                return nullptr;
            }

            void NoteSwap(const EnemyTargetData::Snapshot& a_main)
            {
                s_swap = {};
                if (!a_main.valid || !s_center) return;
                if (const Track* incoming = FindLive(Cell::SingleKey(a_main.formID)))
                    s_swap = { s_center->data.formID, incoming->left, incoming->order };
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
                        NoteSwap(main);
                        RetireCenter();
                    }
                }
                if (!s_center && main.valid) s_center = CenterTrack{ main, a_shown.boss, s_now };
            }

            void UpdateCells(const Shown& a_shown)
            {
                for (auto& track : s_tracks) track.present = false;
                const RE::FormID centerID = s_center ? s_center->data.formID : 0;
                std::vector<Cell::Group> arrivals;
                for (auto& group : Cell::TilesOf(a_shown.pawns, centerID, Wings::Slots())) {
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
                        const bool heldEnough = !Quiet() && Age(track.diedAt) >= Timing::kFallenHold;
                        if (fightOver || heldEnough) {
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
                    if (s_swap.formID != 0 && added.key == Cell::SingleKey(s_swap.formID)) {
                        added.left = s_swap.left;
                        added.order = s_swap.order;
                        added.swapped = true;
                        s_tracks.push_back(std::move(added));
                        continue;
                    }
                    Join(std::move(added));
                }
                s_swap = {};
            }

            void UpdateFocus(const Shown& a_shown)
            {
                const RE::FormID focusID = a_shown.focus.valid ? a_shown.focus.formID : 0;
                const float ease = 1.0f - std::exp(-Timing::kFocusRate * s_step);
                bool onSide = false;
                for (auto& track : s_tracks) {
                    const bool focused = focusID != 0 && OnRow(track) && !Fallen(track) && track.data.formID == focusID;
                    onSide = onSide || focused;
                    track.focus += ((focused ? 1.0f : 0.0f) - track.focus) * ease;
                }
                const bool bossMiddle = s_center && s_center->boss;
                const bool onCenter = focusID != 0 && s_center && !s_center->boss && !Started(s_center->diedAt) &&
                                      s_center->data.formID == focusID;
                s_leadDim += ((onSide && bossMiddle ? 1.0f : 0.0f) - s_leadDim) * ease;
                s_centerFocus += ((onCenter ? 1.0f : 0.0f) - s_centerFocus) * ease;
            }

            int AssignSide(bool a_left, float a_halfCenter, float a_wingTop, float a_scale)
            {
                std::vector<Track*> live;
                for (auto& track : s_tracks)
                    if (!Started(track.leftAt) && track.left == a_left) live.push_back(&track);
                std::ranges::stable_sort(live, {}, &Track::order);

                std::size_t shown = live.size();
                int more = 0;
                if (shown > Wings::PerSide()) {
                    shown = Wings::PerSide() - 1;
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
                UpdateFocus(a_shown);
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
                look.cell.joinGlow = Fallen(a_track) || a_track.swapped ? 0.0f : Fresh(a_track.shownAt, Timing::kJoinGlow);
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

        ImVec2 PlainCenterSize(float a_scale, bool a_focused, const Context& a_popup)
        {
            const float grown = a_scale * (1.0f + Motion::Timing::kFocusGrow * Motion::s_centerFocus);
            float height = Centerpiece::kTop * a_scale + Cell::kHeight * grown;
            if (a_focused) height += Cell::FocusHeight(a_popup);
            return { Cell::kWidth * a_scale, height };
        }

        void DrawPlainCenter(ImDrawList* a_drawList, float a_middle, const Flip& a_band, const Motion::CenterTrack& a_center, bool a_still,
                             float a_scale, float a_focus, const Context* a_popup)
        {
            const Motion::CenterLook look = Motion::LookOf(a_center, a_still, a_scale);
            const float grown = a_scale * (1.0f + Motion::Timing::kFocusGrow * a_focus);
            const float slide = a_band.up ? -look.offset.y : look.offset.y;
            const ImVec2 at(a_middle - Cell::kWidth * grown * 0.5f + look.offset.x, a_band.Y(Centerpiece::kTop * a_scale, Cell::kHeight * grown) + slide);

            const auto& data = a_center.data;
            const bool dead = Motion::Started(a_center.diedAt);
            const Cell::Data tile{ data.handle, data.formID, data.name, data.level, dead ? 0.0f : data.health.Fraction(), 1, a_popup != nullptr,
                                   dead ? 0.0f : data.health.current, data.health.max };
            Cell::Fx fx;
            fx.hit = a_still ? 0.0f : Motion::Fresh(a_center.hitAt, Motion::Timing::kHit);
            fx.defeated = dead;

            const Context tileContext{ kNoData, EnemyTargetSettings::Get(), grown };
            const int layer = HUDDraw::LayerBegin(a_drawList);
            Cell::Draw(a_drawList, at, tile, PortraitOf(data.formID, data.handle), fx, tileContext);
            if (a_popup) Cell::DrawFocus(a_drawList, at.x + Cell::kWidth * grown * 0.5f, at.y, at.y + Cell::kHeight * grown, *a_popup, a_band.up);
            HUDDraw::LayerEnd(a_drawList, layer, look.layer);
            DrawSlainCross(a_drawList, at, ImVec2(Cell::kWidth * grown, Cell::kHeight * grown), look.cross * look.layer.alpha, look.stamp);
        }

        void DrawCenter(ImDrawList* a_drawList, float a_middle, const Flip& a_band, const Motion::CenterTrack& a_center, bool a_still, float a_scale, float a_dim = 0.0f)
        {
            const Context context = ContextOf(a_center, a_scale);
            Motion::CenterLook look = Motion::LookOf(a_center, a_still, a_scale);
            look.layer.alpha *= 1.0f - Motion::Timing::kLeadDim * a_dim;
            look.defeated *= 1.0f - Motion::Timing::kLeadDim * a_dim;
            const ImVec2 size = Centerpiece::Measure(context);
            const float slide = a_band.up ? -look.offset.y : look.offset.y;
            const ImVec2 topLeft(a_middle - size.x * 0.5f + look.offset.x, a_band.Y(0.0f, size.y) + slide);

            const int layer = HUDDraw::LayerBegin(a_drawList);
            Centerpiece::Draw(a_drawList, topLeft, context, a_band.up);
            HUDDraw::LayerEnd(a_drawList, layer, look.layer);

            const float face = Centerpiece::kFace * a_scale;
            const ImVec2 faceMin(topLeft.x + (size.x - face) * 0.5f, Centerpiece::FaceTop(topLeft, context, a_band.up));
            DrawSlainCross(a_drawList, faceMin, ImVec2(face, face), look.cross * look.layer.alpha, look.stamp);
            if (context.defeated && context.boss) {
                const int crown = HUDDraw::LayerBegin(a_drawList);
                Centerpiece::DrawCrown(a_drawList, ImVec2(faceMin.x + face * 0.5f, faceMin.y), a_scale);
                HUDDraw::LayerEnd(a_drawList, crown, HUDDraw::LayerFx{ look.layer.alpha, 0.0f });
            }

            if (look.defeated > 0.0f) {
                const float textSize = Centerpiece::kNameSize * 1.1f * a_scale;
                const char* label = "D E F E A T E D";
                const ImVec2 extent = TextSize(textSize, label);
                const ImVec2 pos(a_middle - extent.x * 0.5f, Centerpiece::NameTop(topLeft, context, a_band.up));
                DrawLabel(a_drawList, pos, WithAlpha(kBossGold, static_cast<int>(255.0f * look.defeated)), textSize, label);
            }
        }

        void DrawBand(bool a_allowDrag, const Shown& a_shown)
        {
            auto& settings = EnemyTargetSettings::Get();
            const float s = std::clamp(static_cast<float>(settings.scale) / 100.0f, 0.5f, 2.0f);

            const EnemyTargetData::Snapshot& target = a_shown.focus;
            const Context focus{ target, settings, s, 0 };
            auto focused = [&](const Motion::Track& a_track) {
                return target.valid && !Motion::Fallen(a_track) && a_track.data.formID == target.formID;
            };
            auto centerFocused = [&](const Motion::CenterTrack& a_center) {
                return target.valid && !a_center.boss && !Motion::Started(a_center.diedAt) && a_center.data.formID == target.formID;
            };
            auto grownBy = [&](const Motion::Track& a_track) { return 1.0f + Motion::Timing::kFocusGrow * a_track.focus; };

            ImVec2 center{};
            float faceHalf = 0.0f;
            auto measure = [&](const Motion::CenterTrack& a_track) {
                const ImVec2 size = a_track.boss ? Centerpiece::Measure(ContextOf(a_track, s)) : PlainCenterSize(s, centerFocused(a_track), focus);
                center.x = (std::max)(center.x, size.x);
                center.y = (std::max)(center.y, size.y);
                const float half = a_track.boss ? (Centerpiece::kFace * 0.5f + 3.0f) * s : size.x * 0.5f;
                faceHalf = (std::max)(faceHalf, half);
            };
            for (const auto& old : Motion::s_outgoing) measure(old);
            if (Motion::s_center) measure(*Motion::s_center);
            if (center.x == 0.0f) center.x = Cell::kWidth * s;
            if (faceHalf == 0.0f) faceHalf = center.x * 0.5f;
            const float tileTop = Centerpiece::kTop * s;
            Motion::AssignSlots(faceHalf, tileTop, s);

            int columns = 0;
            float tilesHeight = 0.0f;
            for (const auto& track : Motion::s_tracks) {
                if (track.column < 0) continue;
                columns = (std::max)(columns, track.column + 1);
                if (focused(track)) tilesHeight = Cell::FocusHeight(focus) + Cell::kHeight * s * Motion::Timing::kFocusGrow;
            }
            if (Motion::s_moreLeft > 0 || Motion::s_moreRight > 0) columns = Wings::PerSide();
            tilesHeight += Wings::Height(columns, s);
            const float side = Wings::SideWidth(columns, s) + (columns > 0 ? Cell::kWidth * s * Motion::Timing::kFocusGrow : 0.0f);
            const ImVec2 total((std::max)(center.x, faceHalf * 2.0f + side * 2.0f), (std::max)(center.y, tileTop + tilesHeight));
            s_bandHeight = total.y;

            const HudPanel::Placement placement{
                &settings.position.posX, &settings.position.posY,
                settings.position.growUp ? HUDFlow::Corner::BottomLeft : HUDFlow::Corner::TopLeft,
                true,
            };
            const auto panel = HudPanel::Begin("##enemyHudBand", placement, total, a_allowDrag);
            if (!panel.open) return;
            const float middle = panel.topLeft.x + total.x * 0.5f;
            const Flip band{ settings.position.growUp, panel.topLeft.y, total.y };

            auto pushFor = [&](bool a_left, int a_column) {
                float push = Motion::s_center && !Motion::s_center->boss ? Cell::kWidth * s * Motion::Timing::kFocusGrow * Motion::s_centerFocus * 0.5f : 0.0f;
                for (const auto& other : Motion::s_tracks)
                    if (other.column >= 0 && other.column < a_column && other.left == a_left) push += Cell::kWidth * s * (grownBy(other) - 1.0f);
                return a_left ? -push : push;
            };
            for (const auto& track : Motion::s_tracks) {
                if (track.column < 0) continue;
                const Motion::Look look = Motion::LookOf(track, a_allowDrag, s);
                const float grown = s * grownBy(track);
                const float growX = track.left ? Cell::kWidth * (grown - s) : 0.0f;
                const ImVec2 at(middle + track.pos.x + pushFor(track.left, track.column) + look.offset.x - growX, band.Y(track.pos.y, Cell::kHeight * grown) + (band.up ? -look.offset.y : look.offset.y));
                const Context tileContext{ kNoData, settings, grown };
                const int layer = HUDDraw::LayerBegin(panel.drawList);
                Cell::Draw(panel.drawList, at, track.data, PortraitOf(track.data.formID, track.data.handle), look.cell, tileContext);
                if (focused(track)) Cell::DrawFocus(panel.drawList, at.x + Cell::kWidth * grown * 0.5f, at.y, at.y + Cell::kHeight * grown, focus, band.up);
                HUDDraw::LayerEnd(panel.drawList, layer, look.layer);
                DrawSlainCross(panel.drawList, at, ImVec2(Cell::kWidth * grown, Cell::kHeight * grown), look.cross * look.layer.alpha, look.stamp);
            }
            auto drawMore = [&](bool a_left, int a_more) {
                if (a_more <= 0) return;
                const ImVec2 slot = Wings::SlotPos(a_left, Wings::PerSide() - 1, faceHalf, tileTop, s);
                Cell::DrawMore(panel.drawList, ImVec2(middle + slot.x + pushFor(a_left, Wings::PerSide() - 1), band.Y(slot.y, Cell::kHeight * s)), a_more, s);
            };
            drawMore(true, Motion::s_moreLeft);
            drawMore(false, Motion::s_moreRight);

            for (const auto& old : Motion::s_outgoing) {
                if (old.boss) DrawCenter(panel.drawList, middle, band, old, a_allowDrag, s);
                else DrawPlainCenter(panel.drawList, middle, band, old, a_allowDrag, s, 0.0f, nullptr);
            }
            if (Motion::s_center) {
                const auto& current = *Motion::s_center;
                if (current.boss) DrawCenter(panel.drawList, middle, band, current, a_allowDrag, s, Motion::s_leadDim);
                else DrawPlainCenter(panel.drawList, middle, band, current, a_allowDrag, s, Motion::s_centerFocus, centerFocused(current) ? &focus : nullptr);
            }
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
        DrawBand(false, shown);
        ImGui::EndFrame();
        ImGui::Render();
        ImGuiRenderer::RenderToBoundTarget(ImGui::GetDrawData());
    }

    void RenderPreview()
    {
        const Shown shown = ReadShown();
        Motion::Update(shown);
        if (Motion::Visible()) DrawBand(true, shown);
    }

    void KeepPlaceOnAnchorChange()
    {
        auto& position = EnemyTargetSettings::Get().position;
        const auto height = static_cast<std::int32_t>(std::lround(s_bandHeight));
        position.posY += position.growUp ? height : -height;
    }
}
