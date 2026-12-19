#include "../../includes/Utils/TargetFocus.h"
#include "../../includes/Utils/InspectCameraLock.h"
#include "../../includes/Utils/TargetPicker.h"
#include "../../includes/Settings.h"
#include "../../includes/TrueDirectionalMovementAPI.h"

#include <SKSE/SKSE.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <vector>

namespace TargetFocus {

    namespace {
        using Clock = std::chrono::steady_clock;

        constexpr auto  kSightGrace = std::chrono::seconds(3);
        constexpr float kAimDefaultRange = 3000.0f;
        constexpr float kAimMaxAngle = 20.0f;
        constexpr auto  kAimRepick = std::chrono::milliseconds(100);

        std::mutex s_focusLock;
        Focus      s_focus;

        std::atomic<bool> s_queued{ false };

        RE::ActorHandle   s_lock;
        bool              s_sightLost = false;
        Clock::time_point s_sightLostAt{};
        bool              s_cardOpen = false;
        RE::ActorHandle   s_cardActor;

        RE::ActorHandle   s_aimPick;
        Clock::time_point s_aimPickAt{};

        std::vector<std::function<void(const Focus&, const Focus&)>> s_subscribers;

        TDM_API::IVTDM1* Tdm()
        {
            static auto* api = static_cast<TDM_API::IVTDM1*>(TDM_API::RequestPluginAPI(TDM_API::InterfaceVersion::V1));
            return api;
        }

        RE::ActorHandle TdmLockTarget()
        {
            auto* tdm = Tdm();
            if (!tdm || !tdm->GetTargetLockState()) return {};
            const RE::ActorHandle handle = tdm->GetCurrentTarget();
            const RE::NiPointer<RE::Actor> actor = handle.get();
            return actor && !actor->IsDead() ? handle : RE::ActorHandle{};
        }

        RE::Actor* CrosshairActor()
        {
            auto* cross = RE::CrosshairPickData::GetSingleton();
            const auto ref = cross ? cross->target.get() : RE::NiPointer<RE::TESObjectREFR>{};
            return ref ? ref->As<RE::Actor>() : nullptr;
        }

        bool SightLostTooLong(RE::PlayerCharacter* a_player, RE::Actor* a_actor)
        {
            bool unused = false;
            if (a_player->HasLineOfSight(a_actor, unused)) {
                s_sightLost = false;
                return false;
            }
            const auto now = Clock::now();
            if (!s_sightLost) {
                s_sightLost = true;
                s_sightLostAt = now;
            }
            return now - s_sightLostAt >= kSightGrace;
        }

        bool StillValid(RE::ActorHandle a_handle, Source a_source)
        {
            const RE::NiPointer<RE::Actor> actor = a_handle.get();
            auto* player = RE::PlayerCharacter::GetSingleton();
            const auto* settings = Settings::GetSingleton();
            if (!actor || !player || !settings || actor->IsDead() || !actor->Is3DLoaded()) return false;
            if (actor->IsEssential() && actor->AsActorState()->IsBleedingOut()) return false;
            const int range = a_source == Source::Lock ? settings->icLockRange : settings->icLookAtRange;
            if (player->GetPosition().GetDistance(actor->GetPosition()) > static_cast<float>(range)) return false;
            return a_source != Source::Lock || !SightLostTooLong(player, actor.get());
        }

        void EndLock()
        {
            if (!s_lock) return;
            s_lock = {};
            s_sightLost = false;
            InspectCameraLock::OnUnlocked();
        }

        void Publish(const Focus& a_next)
        {
            Focus old;
            Focus now;
            {
                std::lock_guard lk(s_focusLock);
                if (s_focus.actor == a_next.actor && s_focus.source == a_next.source) return;
                old = s_focus;
                s_focus.generation += s_focus.actor != a_next.actor ? 1 : 0;
                s_focus.actor = a_next.actor;
                s_focus.source = a_next.source;
                now = s_focus;
            }
            for (auto& subscriber : s_subscribers) subscriber(old, now);
        }

        void Resolve(bool a_forceFresh)
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            const auto* settings = Settings::GetSingleton();
            if (!player || !settings) return Publish({});
            if (player->IsDead() || !settings->icTargetLock) EndLock();

            Focus next;
            if (const RE::ActorHandle tdm = TdmLockTarget()) {
                next = { tdm, Source::TdmLock };
            } else if (s_lock) {
                if (StillValid(s_lock, Source::Lock)) next = { s_lock, Source::Lock };
                else EndLock();
            }

            if (next.source != Source::None) {
                if (s_cardOpen) s_cardActor = next.actor;
            } else if (s_cardOpen) {
                RE::Actor* pick = AimPick(s_cardActor, a_forceFresh);
                s_cardActor = pick ? pick->GetHandle() : RE::ActorHandle{};
                next = { s_cardActor, Source::Card };
            } else {
                RE::ActorHandle current;
                {
                    std::lock_guard lk(s_focusLock);
                    if (s_focus.source == Source::Aim) current = s_focus.actor;
                }
                if (RE::Actor* pick = AimPick(current, a_forceFresh)) next = { pick->GetHandle(), Source::Aim };
            }
            Publish(next);
        }
    }

    void Tick()
    {
        if (s_queued.exchange(true)) return;
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([]() {
                s_queued = false;
                Resolve(false);
            });
        } else {
            s_queued = false;
        }
    }

    void UpdateNow(bool a_forceFresh) { Resolve(a_forceFresh); }

    Focus Get()
    {
        std::lock_guard lk(s_focusLock);
        return s_focus;
    }

    bool Lock(RE::ActorHandle a_actor)
    {
        if (!a_actor || TdmLockTarget()) return false;
        s_lock = a_actor;
        s_sightLost = false;
        return true;
    }

    void Unlock() { EndLock(); }

    void OpenCard()
    {
        s_cardOpen = true;
        s_cardActor = {};
    }

    void CloseCard()
    {
        s_cardOpen = false;
        s_cardActor = {};
    }

    const char* LockBlockReason(RE::Actor* a_actor)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        const auto* settings = Settings::GetSingleton();
        if (!a_actor || !player || !settings) return "missing";
        if (a_actor->IsDead()) return "dead";
        if (!a_actor->Is3DLoaded()) return "not loaded";
        if (a_actor->IsPlayerTeammate()) return "follower";
        if (!settings->icLockNonHostile && !a_actor->IsHostileToActor(player)) return "not hostile";
        if (player->GetPosition().GetDistance(a_actor->GetPosition()) > static_cast<float>(settings->icLockRange)) return "too far";
        bool unused = false;
        if (!player->HasLineOfSight(a_actor, unused)) return "no line of sight";
        return nullptr;
    }

    bool CanLock(RE::Actor* a_actor) { return LockBlockReason(a_actor) == nullptr; }

    RE::Actor* AimPick(RE::ActorHandle a_current, bool a_forceFresh)
    {
        if (RE::Actor* cross = CrosshairActor()) return cross;
        const auto now = Clock::now();
        if (a_forceFresh || now - s_aimPickAt >= kAimRepick) {
            s_aimPickAt = now;
            s_aimPick = {};
            if (auto* lists = RE::ProcessLists::GetSingleton()) {
                std::vector<RE::ActorHandle> candidates(lists->highActorHandles.begin(), lists->highActorHandles.end());
                const auto* settings = Settings::GetSingleton();
                TargetPicker::Options options{ settings ? static_cast<float>(settings->icLookAtRange) : kAimDefaultRange,
                                               kAimMaxAngle, false };
                options.current = a_current;
                s_aimPick = TargetPicker::PickBest(candidates, options).actor;
            }
        }
        const RE::NiPointer<RE::Actor> actor = s_aimPick.get();
        return actor.get();
    }

    void OnChange(std::function<void(const Focus&, const Focus&)> a_callback) { s_subscribers.push_back(std::move(a_callback)); }

    void OnLoad()
    {
        EndLock();
        CloseCard();
        s_aimPick = {};
        std::lock_guard lk(s_focusLock);
        s_focus.actor = {};
        s_focus.source = Source::None;
        ++s_focus.generation;
    }
}
