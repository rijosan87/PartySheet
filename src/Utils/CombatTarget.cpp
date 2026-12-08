#include "../../includes/Utils/CombatTarget.h"
#include "../../includes/Utils/EnemyList.h"
#include "../../includes/Utils/TargetPicker.h"
#include "../../includes/ImGui/EnemyTargetSettings.h"

#include <SKSE/SKSE.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>

namespace CombatTarget {

    namespace {
        using Clock = std::chrono::steady_clock;

        constexpr auto  kPickInterval = std::chrono::milliseconds(100);
        constexpr auto  kLinger = std::chrono::milliseconds(1500);
        constexpr float kMaxAngleDegrees = 20.0f;

        std::atomic<bool> s_pickQueued{ false };

        std::mutex        s_lock;
        Target            s_target;
        RE::ActorHandle   s_lastHit;
        Clock::time_point s_lastPick{};
        Clock::time_point s_lastAimed{};

        const char* SourceName(Source a_source)
        {
            switch (a_source) {
            case Source::Aim:       return "aim";
            case Source::Crosshair: return "crosshair";
            case Source::Linger:    return "linger";
            case Source::LastHit:   return "lastHit";
            case Source::Nearest:   return "nearest";
            default:                return "none";
            }
        }

        void LogTarget(const Target& a_target, const TargetPicker::Pick& a_aimed)
        {
            const RE::NiPointer<RE::Actor> actor = a_target.actor.get();
            if (!actor) {
                logger::debug("[CombatTarget] none");
                return;
            }
            const char* name = actor->GetDisplayFullName();
            if (a_target.source == Source::Aim || a_target.source == Source::Crosshair)
                logger::debug("[CombatTarget] {:08X} '{}' source={} angle {:.0f} dist {:.0f}",
                              actor->GetFormID(), name ? name : "", SourceName(a_target.source), a_aimed.angleDegrees, a_aimed.distance);
            else
                logger::debug("[CombatTarget] {:08X} '{}' source={}", actor->GetFormID(), name ? name : "", SourceName(a_target.source));
        }

        bool IsListed(const std::vector<EnemyScan::Enemy>& a_enemies, RE::ActorHandle a_actor)
        {
            return a_actor && std::ranges::find(a_enemies, a_actor, &EnemyScan::Enemy::handle) != a_enemies.end();
        }

        bool WasAimed(Source a_source)
        {
            return a_source == Source::Aim || a_source == Source::Crosshair || a_source == Source::Linger;
        }

        Target Fallback(const std::vector<EnemyScan::Enemy>& a_enemies, const Target& a_previous,
                        RE::ActorHandle a_lastHit, Clock::time_point a_now, Clock::time_point a_lastAimed)
        {
            if (WasAimed(a_previous.source) && a_now - a_lastAimed < kLinger && IsListed(a_enemies, a_previous.actor))
                return { a_previous.actor, Source::Linger };
            const bool wasFallback = a_previous.source == Source::LastHit || a_previous.source == Source::Nearest;
            if (wasFallback && IsListed(a_enemies, a_previous.actor))
                return a_previous;
            if (IsListed(a_enemies, a_lastHit))
                return { a_lastHit, Source::LastHit };
            for (const auto& enemy : a_enemies)
                if (enemy.engaged) return { enemy.handle, Source::Nearest };
            return {};
        }

        void Pick()
        {
            s_pickQueued = false;
            const auto enemies = EnemyList::Get();

            std::vector<RE::ActorHandle> candidates;
            candidates.reserve(enemies.size());
            for (const auto& enemy : enemies) candidates.push_back(enemy.handle);

            TargetPicker::Options options{ EnemyTargetSettings::kScanRange, kMaxAngleDegrees, false };
            options.current = Get().actor;
            const auto aimed = TargetPicker::PickBest(candidates, options);

            const auto now = Clock::now();
            std::lock_guard lk(s_lock);
            const Target previous = s_target;
            Target next;
            if (aimed.actor) {
                next = { aimed.actor, aimed.fromCrosshair ? Source::Crosshair : Source::Aim };
                s_lastAimed = now;
            } else {
                next = Fallback(enemies, previous, s_lastHit, now, s_lastAimed);
            }

            s_target = next;
            if (next.actor != previous.actor)
                LogTarget(next, aimed);
        }
    }

    void Tick()
    {
        if (!EnemyList::IsAwake()) {
            std::lock_guard lk(s_lock);
            if (s_target.actor) {
                s_target = {};
                s_lastHit = {};
                logger::debug("[CombatTarget] cleared, combat over");
            }
            return;
        }
        if (s_pickQueued) return;

        const auto now = Clock::now();
        {
            std::lock_guard lk(s_lock);
            if (now - s_lastPick < kPickInterval) return;
            s_lastPick = now;
        }
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) return;
        s_pickQueued = true;
        tasks->AddTask([]() { Pick(); });
    }

    Target Get()
    {
        std::lock_guard lk(s_lock);
        return s_target;
    }

    void NoteHit(RE::ActorHandle a_actor)
    {
        std::lock_guard lk(s_lock);
        s_lastHit = a_actor;
    }

    void Clear()
    {
        std::lock_guard lk(s_lock);
        s_target = {};
        s_lastHit = {};
    }
}
