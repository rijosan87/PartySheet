#include "../../includes/Utils/InspectCameraLock.h"
#include "../../includes/Utils/TargetFocus.h"
#include "../../includes/ImGui/PartySheetV2Camera.h"
#include "../../includes/ImGui/Renderer.h"
#include "../../includes/Utils/StaticPortrait.h"
#include "../../includes/MenuUtils.h"
#include "../../includes/PlayerStatus.h"
#include "../../includes/Settings.h"
#include "../../includes/TrueDirectionalMovementAPI.h"
#include "../../includes/UIAnimation.h"

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>

namespace InspectCameraLock {

    namespace {
        using Clock = std::chrono::steady_clock;

        constexpr float kPi = 3.14159265f;
        constexpr float kYawSpeed = 8.0f;
        constexpr float kPitchSpeed = 2.0f;
        constexpr float kMaxDt = 0.1f;
        constexpr float kMaxPitch = 1.0f;
        constexpr auto  kSwitchCooldown = std::chrono::milliseconds(250);
        constexpr int   kFlickThreshold = 60;

        std::mutex        s_spotLock;
        RE::ActorHandle   s_spotTarget;
        ImVec2            s_spot;
        bool              s_spotOnScreen = false;

        ImVec2            s_lastSpot;
        bool              s_hasLastSpot = false;
        std::uint32_t     s_lastGeneration = 0;

        std::atomic<bool> s_queued{ false };
        std::atomic<bool> s_turning{ false };
        std::atomic<bool> s_engaged{ false };

        bool s_tdmYaw = false;
        bool s_tdmDirMove = false;
        Clock::time_point s_lastApply{};
        bool s_hidCrosshair = false;
        Clock::time_point s_lastSwitch{};
        int s_lastSwitchSide = 0;

        TDM_API::IVTDM2* Tdm()
        {
            static TDM_API::IVTDM2* api = static_cast<TDM_API::IVTDM2*>(
                TDM_API::RequestPluginAPI(TDM_API::InterfaceVersion::V2));
            return api;
        }

        void HoldTdm(TDM_API::IVTDM2* a_tdm)
        {
            const auto h = SKSE::GetPluginHandle();
            const auto d = a_tdm->RequestDisableDirectionalMovement(h);
            s_tdmDirMove = d == TDM_API::APIResult::OK || d == TDM_API::APIResult::AlreadyGiven;
            constexpr float kInstant = 0.0f;
            const auto y = a_tdm->RequestYawControl(h, kInstant);
            s_tdmYaw = y == TDM_API::APIResult::OK || y == TDM_API::APIResult::AlreadyGiven;
            logger::debug("InspectCameraLock: TDM hold dirMove={} yaw={}", static_cast<int>(d), static_cast<int>(y));
        }

        void ReleaseTdm()
        {
            auto* tdm = Tdm();
            if (!tdm) return;
            const auto h = SKSE::GetPluginHandle();
            if (s_tdmYaw) (void)tdm->ReleaseYawControl(h);
            if (s_tdmDirMove) (void)tdm->ReleaseDisableDirectionalMovement(h);
            s_tdmYaw = s_tdmDirMove = false;
        }

        void StoreSpot(RE::ActorHandle a_target, RE::Actor* a_actor);

        void SetCrosshairShown(bool a_shown)
        {
            auto* ui = RE::UI::GetSingleton();
            auto hud = ui ? ui->GetMenu(RE::HUDMenu::MENU_NAME) : nullptr;
            if (!hud || !hud->uiMovie) return;
            if (!a_shown) {
                RE::GFxValue enabled;
                hud->uiMovie->GetVariable(&enabled, "HUDMovieBaseInstance.bCrosshairEnabled");
                if (!enabled.IsBool() || !enabled.GetBool()) return;
                s_hidCrosshair = true;
            } else {
                if (!s_hidCrosshair) return;
                s_hidCrosshair = false;
            }
            const RE::GFxValue arg{ a_shown };
            hud->uiMovie->Invoke("HUDMovieBaseInstance.SetCrosshairEnabled", nullptr, &arg, 1);
        }

        void Stop()
        {
            ReleaseTdm();
            s_turning = false;
            SetCrosshairShown(true);
            StoreSpot({}, nullptr);
            s_lastApply = {};
            s_engaged = false;
        }

        float WrapPi(float a_angle)
        {
            while (a_angle > kPi) a_angle -= 2.0f * kPi;
            while (a_angle < -kPi) a_angle += 2.0f * kPi;
            return a_angle;
        }

        const char* SuspendReason(RE::PlayerCharacter* a_player, RE::PlayerCamera* a_camera)
        {
            if (MenuUtils::IsBlockingMenuOpen()) return "blocking menu";
            if (PartySheetV2Camera::IsActive()) return "Party Sheet V2 camera";
            if (!a_camera || !(a_camera->IsInFirstPerson() || a_camera->IsInThirdPerson())) return "camera not first or third person";
            if (a_player->IsOnMount()) return "mounted";
            if (a_player->IsInKillMove()) return "killmove";
            auto* state = a_player->AsActorState();
            if (state && state->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal) return "sitting";
            if (state && state->IsBleedingOut()) return "bleedout";
            if (PlayerStatus::GetTransformState() != PlayerStatus::TransformState::None) return "beast form";
            return nullptr;
        }

        RE::NiPoint3 TorsoPoint(RE::Actor* a_actor)
        {
            auto* race = a_actor->GetRace();
            auto* root = a_actor->Get3D2();
            auto* parts = race ? race->bodyPartData : nullptr;
            auto* torso = parts ? parts->parts[RE::BGSBodyPartDefs::LIMB_ENUM::kTorso] : nullptr;
            if (root && torso) {
                if (auto* node = root->GetObjectByName(torso->targetName)) return node->world.translate;
            }
            return a_actor->GetLookingAtLocation();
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

        void StoreSpot(RE::ActorHandle a_target, RE::Actor* a_actor)
        {
            ImVec2 spot;
            const bool onScreen = a_actor && ProjectToScreen(TorsoPoint(a_actor), spot);
            std::lock_guard lk(s_spotLock);
            s_spotTarget = a_target;
            s_spotOnScreen = onScreen;
            if (onScreen) s_spot = spot;
        }

        float StepAngle(float a_current, float a_target, float a_dt, float a_speed)
        {
            return a_current + WrapPi(a_target - a_current) * std::clamp(a_dt * a_speed, 0.0f, 1.0f);
        }

        void Turn(RE::PlayerCharacter* a_player, RE::PlayerCamera* a_camera, RE::Actor* a_target,
                  TDM_API::IVTDM2* a_tdm, float a_dt)
        {
            const RE::NiPoint3 torso = TorsoPoint(a_player);
            const RE::NiPoint3 aim = TorsoPoint(a_target);
            const float dx = aim.x - torso.x;
            const float dy = aim.y - torso.y;
            const float flat = std::sqrt(dx * dx + dy * dy);
            float bearing = std::atan2(dx, dy);

            RE::NiPoint3 eye = torso;
            const bool thirdPerson = a_camera->IsInThirdPerson() && a_camera->cameraRoot;
            if (thirdPerson) eye = a_camera->cameraRoot->world.translate;
            const float ex = aim.x - eye.x;
            const float ey = aim.y - eye.y;
            const float pitch = std::clamp(-std::atan2(aim.z - eye.z, std::sqrt(ex * ex + ey * ey)), -kMaxPitch, kMaxPitch);

            if (thirdPerson && flat > 1.0f) {
                const float heading = a_player->GetAngleZ();
                const float sideways = (eye.x - torso.x) * std::cos(heading) - (eye.y - torso.y) * std::sin(heading);
                bearing -= std::asin(std::clamp(sideways / flat, -0.9f, 0.9f));
            }

            const float heading = a_player->GetAngleZ();
            const float yaw = StepAngle(heading, bearing, a_dt, kYawSpeed);
            if (a_tdm && s_tdmYaw) (void)a_tdm->SetPlayerYaw(SKSE::GetPluginHandle(), yaw);
            else a_player->SetHeading(yaw);
            a_player->SetLooking(StepAngle(a_player->data.angle.x, pitch, a_dt, kPitchSpeed));

            if (a_camera->IsInThirdPerson()) {
                auto* tps = skyrim_cast<RE::ThirdPersonState*>(a_camera->currentState.get());
                if (tps && tps->freeRotationEnabled) tps->freeRotation.x = StepAngle(tps->freeRotation.x, 0.0f, a_dt, kYawSpeed);
            }
        }

        void Apply()
        {
            s_queued = false;
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* camera = RE::PlayerCamera::GetSingleton();
            const TargetFocus::Focus focus = TargetFocus::Get();
            RE::NiPointer<RE::Actor> target;
            if (focus.source == TargetFocus::Source::Lock) target = focus.actor.get();
            if (!player || !target) {
                Stop();
                return;
            }
            s_engaged = true;
            const auto* settings = Settings::GetSingleton();
            StoreSpot(focus.actor, target.get());
            SetCrosshairShown(!(settings && settings->icLockHideCrosshair));

            if (SuspendReason(player, camera)) {
                ReleaseTdm();
                s_turning = false;
                s_lastApply = {};
                return;
            }
            auto* tdm = Tdm();
            if (tdm && !s_tdmYaw && !s_tdmDirMove) HoldTdm(tdm);

            const auto now = Clock::now();
            const float dt = s_lastApply == Clock::time_point{} ? 0.0f : std::clamp(RE::GetSecondsSinceLastFrame(), 0.0f, kMaxDt);
            s_lastApply = now;
            s_turning = true;
            Turn(player, camera, target.get(), tdm, dt);
        }
    }
    namespace {
        void DrawReticle(ImDrawList* a_dl, ImVec2 a_center, float a_radius, float a_angle, float a_alpha, float a_scale)
        {
            const ImU32 gold = IM_COL32(226, 196, 132, static_cast<int>(235 * a_alpha));
            const ImU32 shadow = IM_COL32(0, 0, 0, static_cast<int>(150 * a_alpha));
            const float tipGap = 5.0f * a_scale;
            const float length = 8.0f * a_scale;
            const float halfWidth = 4.5f * a_scale;
            for (int i = 0; i < 4; ++i) {
                const float angle = a_angle + kPi * 0.5f * static_cast<float>(i) + kPi * 0.25f;
                const ImVec2 dir(std::cos(angle), std::sin(angle));
                const ImVec2 side(-dir.y, dir.x);
                const float tipAt = a_radius - length + tipGap;
                const ImVec2 tip(a_center.x + dir.x * tipAt, a_center.y + dir.y * tipAt);
                const ImVec2 back(a_center.x + dir.x * (tipAt + length), a_center.y + dir.y * (tipAt + length));
                const ImVec2 left(back.x + side.x * halfWidth, back.y + side.y * halfWidth);
                const ImVec2 right(back.x - side.x * halfWidth, back.y - side.y * halfWidth);
                const ImVec2 drop(1.0f * a_scale, 1.5f * a_scale);
                a_dl->AddTriangleFilled(ImVec2(tip.x + drop.x, tip.y + drop.y), ImVec2(left.x + drop.x, left.y + drop.y),
                                        ImVec2(right.x + drop.x, right.y + drop.y), shadow);
                a_dl->AddTriangleFilled(tip, left, right, gold);
            }
            const float d = 2.5f * a_scale;
            a_dl->AddQuadFilled(ImVec2(a_center.x, a_center.y - d - 1.0f), ImVec2(a_center.x + d + 1.0f, a_center.y),
                                ImVec2(a_center.x, a_center.y + d + 1.0f), ImVec2(a_center.x - d - 1.0f, a_center.y), shadow);
            a_dl->AddQuadFilled(ImVec2(a_center.x, a_center.y - d), ImVec2(a_center.x + d, a_center.y),
                                ImVec2(a_center.x, a_center.y + d), ImVec2(a_center.x - d, a_center.y), gold);
        }

    }

    bool SwitchTarget(int a_side)
    {
        const TargetFocus::Focus focus = TargetFocus::Get();
        if (focus.source != TargetFocus::Source::Lock || a_side == 0) return false;
        const auto now = Clock::now();
        if (a_side == s_lastSwitchSide && now - s_lastSwitch < kSwitchCooldown) return false;
        s_lastSwitch = now;
        s_lastSwitchSide = a_side;

        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* lists = RE::ProcessLists::GetSingleton();
        const auto* settings = Settings::GetSingleton();
        const RE::NiPointer<RE::Actor> current = focus.actor.get();
        ImVec2 from;
        if (!player || !lists || !settings || !current) return false;
        if (!ProjectToScreen(TorsoPoint(current.get()), from)) {
            logger::debug("[TargetLock] flick side={} skipped, current lock {} is off screen", a_side, current->GetDisplayFullName());
            return false;
        }

        const float range = static_cast<float>(settings->icLockRange);
        const bool hostileOnly = !settings->icLockNonHostile;
        int candidates = 0;
        logger::debug("[TargetLock] flick side={} from {} at ({:.2f}, {:.2f}), range {:.0f}, hostileOnly={}",
                      a_side, current->GetDisplayFullName(), from.x, from.y, range, hostileOnly);
        const ImVec2 want(static_cast<float>(a_side), 0.0f);
        RE::NiPointer<RE::Actor> best;
        float bestScore = 1e30f;
        for (auto& handle : lists->highActorHandles) {
            const RE::NiPointer<RE::Actor> actor = handle.get();
            if (!actor || actor.get() == player) continue;
            const float distance = player->GetPosition().GetDistance(actor->GetPosition());
            if (distance > range * 2.0f) continue;
            const char* skip = actor == current ? "current lock" : TargetFocus::LockBlockReason(actor.get());
            ImVec2 spot;
            float dx = 0.0f, dy = 0.0f, score = 0.0f;
            if (!skip && !ProjectToScreen(TorsoPoint(actor.get()), spot)) skip = "behind camera";
            if (!skip && (spot.x < 0.0f || spot.x > 1.0f || spot.y < 0.0f || spot.y > 1.0f)) skip = "off screen";
            if (!skip) {
                dx = spot.x - from.x;
                dy = spot.y - from.y;
                if (dx * static_cast<float>(a_side) <= 0.0f) skip = "wrong side";
            }
            if (!skip) {
                ++candidates;
                const float dist = std::sqrt(dx * dx + dy * dy);
                score = dist * (2.0f - (dx * want.x + dy * want.y) / dist);
            }
            logger::debug("[TargetLock]   {} {:08X} dist {:.0f} hostile={} -> {}", actor->GetDisplayFullName(), actor->GetFormID(),
                          distance, actor->IsHostileToActor(player), skip ? skip : "candidate");
            if (!skip && score < bestScore) {
                bestScore = score;
                best = actor;
            }
        }
        logger::debug("[TargetLock] flick side={} hostileOnly={} candidates={} picked={}", a_side, hostileOnly, candidates,
                      best ? best->GetDisplayFullName() : "none");
        if (!best) return false;

        if (!TargetFocus::Lock(best->GetHandle())) return false;
        TargetFocus::UpdateNow(false);
        StaticPortrait::RequestInspectShot(best.get());
        StoreSpot(best->GetHandle(), best.get());
        return true;
    }

    bool OnMouseMove(std::int32_t a_x, std::int32_t a_y)
    {
        const auto* settings = Settings::GetSingleton();
        if (TargetFocus::Get().source != TargetFocus::Source::Lock || !settings || !settings->icLockFlickSwitch) return false;
        if (std::abs(a_x) <= std::abs(a_y) || std::abs(a_x) <= kFlickThreshold) return false;
        const int side = a_x > 0 ? 1 : -1;
        if (side == s_lastSwitchSide && Clock::now() - s_lastSwitch < kSwitchCooldown) return false;
        logger::debug("[TargetLock] mouse flick x={} y={}", a_x, a_y);
        return SwitchTarget(side);
    }

    void Render()
    {
        auto* settings = Settings::GetSingleton();
        if (!settings || !settings->icLockReticle) return;

        RE::ActorHandle target;
        ImVec2 spot;
        bool onScreen = false;
        {
            std::lock_guard lk(s_spotLock);
            target = s_spotTarget;
            spot = s_spot;
            onScreen = s_spotOnScreen;
        }
        if (target) {
            s_lastSpot = spot;
            s_hasLastSpot = onScreen;
            s_lastGeneration = TargetFocus::Get().generation;
        }

        const float fade = UIAnimation::SmoothStep(UIAnimation::Step("tl_reticle_fade", target && onScreen, 0.15f, 0.2f));
        if (fade <= 0.01f || !s_hasLastSpot) return;
        if (MenuUtils::ShouldBlockOverlay()) return;

        const float swap = UIAnimation::EaseOut(UIAnimation::Swap("tl_reticle_swap", s_lastGeneration, 0.25f));
        const float closeIn = std::min(fade, swap);
        const float scale = settings->inspectCardScale;
        const float radius = 22.0f * scale * (1.0f + 0.6f * (1.0f - closeIn));
        const float sway = UIAnimation::Pulse(1.2f, -0.12f, 0.12f);

        const ImVec2 display = ImGui::GetIO().DisplaySize;
        const ImVec2 center(s_lastSpot.x * display.x, (1.0f - s_lastSpot.y) * display.y);

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        DrawReticle(ImGui::GetForegroundDrawList(), center, radius, sway, fade, scale);
        ImGui::EndFrame();
        ImGui::Render();
        ImGuiRenderer::RenderToBoundTarget(ImGui::GetDrawData());
    }

    namespace {
        bool ApplyWanted() { return s_engaged || TargetFocus::Get().source == TargetFocus::Source::Lock; }

        struct MainUpdate {
            static void thunk()
            {
                func();
                if (ApplyWanted()) Apply();
            }
            static inline REL::Relocation<decltype(thunk)> func;
        };
        bool s_frameHook = false;
    }

    void InstallFrameHook()
    {
        const REL::Relocation<std::uintptr_t> site{ REL::RelocationID(35565, 36564), REL::Relocate(0x748, 0xC26) };
        constexpr std::uint8_t kCallOpcode = 0xE8;
        if (*reinterpret_cast<const std::uint8_t*>(site.address()) != kCallOpcode) {
            logger::warn("InspectCameraLock: main update site is not a call, the turn stays on the task queue");
            return;
        }
        MainUpdate::func = SKSE::GetTrampoline().write_call<5>(site.address(), MainUpdate::thunk);
        s_frameHook = true;
        logger::info("InspectCameraLock: main update hook installed");
    }

    void Tick()
    {
        if (s_frameHook || !ApplyWanted() || s_queued.exchange(true)) return;
        if (auto* tasks = SKSE::GetTaskInterface()) tasks->AddTask([]() { Apply(); });
        else s_queued = false;
    }

    bool IsTurning() { return s_turning && TargetFocus::Get().source == TargetFocus::Source::Lock; }

    void OnLoad() { Stop(); }

    void OnUnlocked() { Stop(); }
}
