#include "../../includes/ImGui/InspectHint.h"
#include "../../includes/ImGui/InspectCard.h"
#include "../../includes/ImGui/EnemyTargetData.h"
#include "../../includes/ImGui/EnemyTargetSettings.h"
#include "../../includes/ImGui/Renderer.h"
#include "../../includes/Utils/EnemyScan.h"
#include "../../includes/Utils/HudItem.h"
#include "../../includes/Utils/HUDDraw.h"
#include "../../includes/InputHandler.h"
#include "../../includes/LocalizationManager.h"
#include "../../includes/MenuUtils.h"
#include "../../includes/PartySheetStateAPIInternal.h"
#include "../../includes/PlayerStatus.h"
#include "../../includes/Settings.h"
#include "../../includes/TextureManager.h"
#include "../../includes/UIAnimation.h"

#include <SKSE/SKSE.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>

RE::Actor* GetLockedTargetFromTrueHUD(RE::ActorHandle a_current, bool a_forceFresh);

namespace InspectHint {

    namespace {
        using Clock = std::chrono::steady_clock;

        constexpr auto  kPickInterval = std::chrono::milliseconds(100);
        constexpr float kDwellSeconds = 0.5f;
        constexpr float kFadeInSeconds = 0.25f;
        constexpr float kFadeOutSeconds = 0.2f;
        constexpr float kAboveHead = 18.0f;

        std::atomic<bool> s_taskQueued{ false };
        Clock::time_point s_lastPick{};

        std::mutex      s_lock;
        RE::ActorHandle s_target;
        ImVec2          s_headSpot;
        bool            s_headOnScreen = false;

        RE::ActorHandle s_marked;
        ImVec2          s_markSpot;
        bool            s_markOnScreen = false;
        std::uint32_t   s_markColor = 0;

        RE::ActorHandle s_shown;
        ImVec2          s_shownSpot;
        bool            s_hasShownSpot = false;
        ImVec2          s_lastMarkSpot;
        bool            s_hasMarkSpot = false;
        std::uint32_t   s_lastMarkColor = 0;

        constexpr float kMarkFadeIn = 0.25f;
        constexpr float kMarkFadeOut = 0.2f;

        bool PlayerCanInspect(const Settings& a_settings, RE::PlayerCharacter* a_player)
        {
            if (a_settings.requireAlteration != 1) return true;
            auto* values = a_player->AsActorValueOwner();
            if (values->GetActorValue(RE::ActorValue::kAlteration) < static_cast<float>(a_settings.requiredAlterationLevel)) return false;
            return values->GetActorValue(RE::ActorValue::kMagicka) > 0.0f;
        }

        bool HintAllowed(const Settings& a_settings, RE::PlayerCharacter* a_player)
        {
            if (!a_settings.icShowInspectHint || a_settings.inspectCardHotkey < 1) return false;
            if (InspectCard::IsVisible() || MenuUtils::IsBlockingMenuOpen()) return false;
            if (PartySheetAPI::IsHotkeySuppressedInternal(PartySheetAPI::Panel::InspectCard)) return false;
            if (PlayerStatus::GetTransformState() != PlayerStatus::TransformState::None) return false;
            if (!a_settings.icHintInCombat && a_player->IsInCombat()) return false;
            return PlayerCanInspect(a_settings, a_player);
        }

        bool ProjectToScreen(const RE::NiPoint3& a_world, ImVec2& a_spot)
        {
            auto* camera = RE::Main::WorldRootCamera();
            if (!camera) return false;
            float x = 0.0f, y = 0.0f, depth = 0.0f;
            if (!RE::NiCamera::WorldPtToScreenPt3(camera->GetRuntimeData().worldToCam, camera->GetRuntimeData2().port,
                                                  a_world, x, y, depth, 1e-5f))
                return false;
            if (depth <= 0.0f) return false;
            a_spot = ImVec2(x, y);
            return true;
        }

        RE::NiPoint3 HeadPoint(RE::Actor* a_actor)
        {
            RE::NiPoint3 point = a_actor->GetPosition();
            if (a_actor->Is3DLoaded()) {
                if (auto* root = a_actor->Get3D()) point = root->world.translate;
            }
            point.z += a_actor->GetHeight() + kAboveHead;
            return point;
        }
    }

    bool ProjectHeadSpot(RE::Actor* a_actor, ImVec2& a_spot)
    {
        return a_actor && ProjectToScreen(HeadPoint(a_actor), a_spot);
    }

    namespace {

        void Update()
        {
            s_taskQueued = false;
            auto* settings = Settings::GetSingleton();
            auto* player = RE::PlayerCharacter::GetSingleton();

            RE::ActorHandle target;
            {
                std::lock_guard lk(s_lock);
                target = s_target;
            }

            const auto now = Clock::now();
            if (now - s_lastPick >= kPickInterval) {
                s_lastPick = now;
                const RE::ActorHandle current = target;
                target = {};
                if (settings && player && HintAllowed(*settings, player)) {
                    RE::Actor* actor = GetLockedTargetFromTrueHUD(current, false);
                    EnemyScan::Enemy unused;
                    if (actor && (settings->icHintNonHostile ? !actor->IsDead() : EnemyScan::ReadEnemy(actor, player, unused)))
                        target = actor->GetHandle();
                }
            }

            ImVec2 spot;
            bool onScreen = false;
            if (const auto actor = target.get()) {
                onScreen = ProjectHeadSpot(actor.get(), spot);
            } else {
                target = {};
            }

            RE::ActorHandle marked;
            ImVec2 markSpot;
            bool markOnScreen = false;
            std::uint32_t markColor = 0;
            RE::Actor* markActor = nullptr;
            RE::NiPointer<RE::Actor> focusHold;
            if (InspectCard::IsVisible()) {
                if (settings && settings->icShowInspectingMarker) markActor = InspectCard::GetTargetActor();
            } else if (const auto& enemyHud = EnemyTargetSettings::Get(); enemyHud.enabled && enemyHud.showFocusMarker) {
                focusHold = EnemyTargetData::GetTarget().handle.get();
                markActor = focusHold.get();
                if (markActor && markActor->GetHandle() == target) markActor = nullptr;
                }
            if (markActor && !markActor->IsDead()) {
                marked = markActor->GetHandle();
                markOnScreen = ProjectHeadSpot(markActor, markSpot);
                markColor = InspectCard::MarkerColor(markActor);
            }

            std::lock_guard lk(s_lock);
            s_target = target;
            s_headSpot = spot;
            s_headOnScreen = onScreen;
            s_marked = marked;
            s_markSpot = markSpot;
            s_markOnScreen = markOnScreen;
            s_markColor = markColor;
        }

        void DrawGem(ImDrawList* a_dl, ImVec2 a_headScreen, float a_alpha, std::uint32_t a_color, float a_scale)
        {
            auto* gem = TextureManager::GetPartyIcon("inspectgem");
            if (!gem) return;
            const float size = 28.0f * a_scale;
            const float bob = UIAnimation::Pulse(2.4f, -2.0f, 2.0f) * a_scale;
            const ImVec2 min(a_headScreen.x - size * 0.5f, a_headScreen.y - size + bob);
            const std::uint32_t tint = HudItem::FadeArgb(a_color, a_alpha);
            a_dl->AddImage(reinterpret_cast<ImTextureID>(gem), min, ImVec2(min.x + size, min.y + size),
                           ImVec2(0, 0), ImVec2(1, 1), HudItem::ArgbToPacked(tint));
        }

        ImTextureID ModifierGlyph(int a_modifier)
        {
            if (a_modifier >= 4 && a_modifier <= 9) a_modifier = 1 + (a_modifier - 4) / 2;
            const char* name = a_modifier == 1 ? "alt" : a_modifier == 2 ? "ctrl" : a_modifier == 3 ? "shift" : nullptr;
            return name ? reinterpret_cast<ImTextureID>(TextureManager::GetPartyIcon(name)) : 0;
        }

        void DrawHint(ImDrawList* a_dl, ImVec2 a_headScreen, float a_alpha, const Settings& a_settings)
        {
            const float scale = a_settings.inspectCardScale;
            const std::string word = LocalizationManager::Get("InspectCard.HintInspect");

            HudItem::Style style;
            style.fontSize = ImGui::GetFontSize() * scale;
            style.discSize = 26.0f * scale;
            style.discBorderColor = 0xA6D6C496;
            style.discBorderWidth = 1.5f * scale;
            style.padX = 6.0f * scale;
            style.padY = 3.0f * scale;
            style.normalColor = 0xFFE9E2D0;
            style.showCount = false;
            style.alpha = a_alpha;

            HudItem::Content item;
            item.label = word.c_str();

            const ImTextureID glyph = ModifierGlyph(a_settings.inspectCardModifier);
            const float glyphSize = 16.0f * scale;
            const float glyphGap = glyph ? glyphSize + 3.0f * scale : 0.0f;

            const ImVec2 size = HudItem::Measure(item, style);
            const float totalWidth = glyphGap + size.x;
            const ImVec2 topLeft(a_headScreen.x - totalWidth * 0.5f + glyphGap, a_headScreen.y - size.y);
            HudItem::Draw(a_dl, topLeft, size, item, style);

            const ImVec2 discCenter = HudItem::PlateCenter(topLeft, size, style);
            HUDDraw::TextFx fx = style.textFx;
            fx.font = ImGui::GetFont();
            const char* keyName = ImGuiRenderer::DIKToKeyName(a_settings.inspectCardHotkey);
            fx.fontSize = style.fontSize * (std::strlen(keyName) > 2 ? 0.6f : 0.9f);
            const ImVec2 keySize = fx.font->CalcTextSizeA(fx.fontSize, FLT_MAX, 0.0f, keyName);
            HUDDraw::DrawTextStyled(a_dl, ImVec2(discCenter.x - keySize.x * 0.5f, discCenter.y - keySize.y * 0.5f),
                                    HudItem::ArgbToPacked(HudItem::FadeArgb(0xFFEFE6CF, a_alpha)), keyName, fx);

            if (glyph) {
                const float radius = style.discSize * 0.5f;
                HUDDraw::DrawIconStyled(a_dl, ImVec2(discCenter.x - radius - glyphGap, discCenter.y - glyphSize * 0.5f),
                                        glyphSize, glyph, HudItem::FadeArgb(0xFFD8CCB0, a_alpha), style.iconFx);
            }
        }
    }

    void Tick()
    {
        if (s_taskQueued) return;
        bool hasTarget = false;
        {
            std::lock_guard lk(s_lock);
            hasTarget = static_cast<bool>(s_target) || static_cast<bool>(s_marked) || InspectCard::IsVisible();
        }
        if (!hasTarget && Clock::now() - s_lastPick < kPickInterval) return;
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) return;
        s_taskQueued = true;
        tasks->AddTask([]() { Update(); });
    }

    void Render()
    {
        auto* settings = Settings::GetSingleton();
        if (!settings) return;

        RE::ActorHandle target;
        ImVec2 spot;
        bool onScreen = false;
        RE::ActorHandle marked;
        ImVec2 markSpot;
        bool markOnScreen = false;
        std::uint32_t markColor = 0;
        {
            std::lock_guard lk(s_lock);
            target = s_target;
            spot = s_headSpot;
            onScreen = s_headOnScreen;
            marked = s_marked;
            markSpot = s_markSpot;
            markOnScreen = s_markOnScreen;
            markColor = s_markColor;
        }

        if (marked) {
            s_lastMarkSpot = markSpot;
            s_hasMarkSpot = markOnScreen;
            s_lastMarkColor = markColor;
        }
        const float markAlpha = UIAnimation::SmoothStep(UIAnimation::Step("ic_mark_fade", static_cast<bool>(marked), kMarkFadeIn, kMarkFadeOut));

        if (target && target != s_shown) {
            UIAnimation::Snap("ic_hint_dwell", 0.0f);
            UIAnimation::Snap("ic_hint_fade", 0.0f);
            s_shown = target;
        }
        if (target) {
            s_shownSpot = spot;
            s_hasShownSpot = onScreen;
        }

        const float dwell = UIAnimation::Step("ic_hint_dwell", static_cast<bool>(target), kDwellSeconds, 0.01f);
        const float alpha = UIAnimation::SmoothStep(UIAnimation::Step("ic_hint_fade", target && dwell >= 1.0f, kFadeInSeconds, kFadeOutSeconds));
        const bool drawHint = alpha > 0.01f && s_hasShownSpot;
        const bool drawMark = markAlpha > 0.01f && s_hasMarkSpot;
        if (!drawHint && !target) s_shown = {};
        if (!drawHint && !drawMark) return;
        if (MenuUtils::ShouldBlockOverlay()) return;

        const ImVec2 display = ImGui::GetIO().DisplaySize;
        auto toPixels = [&](ImVec2 a_spot) { return ImVec2(a_spot.x * display.x, (1.0f - a_spot.y) * display.y); };

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        if (drawHint) DrawHint(ImGui::GetForegroundDrawList(), toPixels(s_shownSpot), alpha, *settings);
        if (drawMark) DrawGem(ImGui::GetForegroundDrawList(), toPixels(s_lastMarkSpot), markAlpha, s_lastMarkColor, settings->inspectCardScale);
        ImGui::EndFrame();
        ImGui::Render();
        ImGuiRenderer::RenderToBoundTarget(ImGui::GetDrawData());
    }
}
