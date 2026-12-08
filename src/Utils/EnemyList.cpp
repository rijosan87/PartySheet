#include "../../includes/Utils/EnemyList.h"
#include "../../includes/ImGui/EnemyTargetSettings.h"

#include <SKSE/SKSE.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace EnemyList {

    namespace {
        using Clock = std::chrono::steady_clock;

        constexpr auto        kScanInterval = std::chrono::milliseconds(250);
        constexpr auto        kCombatGrace = std::chrono::seconds(2);
        constexpr std::size_t kMaxEnemies = 32;

        std::atomic<bool>          s_awake{ false };
        std::atomic<bool>          s_scanQueued{ false };
        std::atomic<std::uint32_t> s_version{ 0 };

        std::mutex                     s_lock;
        std::vector<EnemyScan::Enemy>  s_list;
        std::vector<RE::ActorHandle>   s_joined;
        Clock::time_point              s_lastScan{};
        Clock::time_point              s_lastInCombat{};

        float ScanRadius() { return EnemyTargetSettings::kScanRange; }

        void LogChanges(const std::vector<EnemyScan::Enemy>& a_old, const std::vector<EnemyScan::Enemy>& a_new)
        {
            std::unordered_map<RE::FormID, bool> oldEngaged;
            std::unordered_set<RE::FormID> newIds;
            for (const auto& e : a_old) oldEngaged[e.formID] = e.engaged;
            for (const auto& e : a_new) newIds.insert(e.formID);
            for (const auto& e : a_new) {
                const auto old = oldEngaged.find(e.formID);
                if (old == oldEngaged.end())
                    logger::debug("[EnemyList] + {:08X} '{}' lvl {} dist {:.0f} engaged={} joined={} inCombat={} searching={} boss={} target={:08X}",
                                  e.formID, e.name, e.level, e.distance, e.engaged, e.joined, e.inCombat, e.searching, e.boss, e.combatTarget);
                else if (old->second != e.engaged)
                    logger::debug("[EnemyList] ~ {:08X} '{}' engaged={} dist {:.0f} inCombat={} searching={} target={:08X}",
                                  e.formID, e.name, e.engaged, e.distance, e.inCombat, e.searching, e.combatTarget);
            }
            for (const auto& e : a_old)
                if (!newIds.contains(e.formID))
                    logger::debug("[EnemyList] - {:08X} '{}'", e.formID, e.name);
        }

        void Publish(std::vector<EnemyScan::Enemy> a_list)
        {
            std::lock_guard lk(s_lock);
            const bool sameSet = a_list.size() == s_list.size() &&
                std::equal(a_list.begin(), a_list.end(), s_list.begin(),
                           [](const auto& a, const auto& b) { return a.formID == b.formID && a.engaged == b.engaged; });
            if (!sameSet) {
                LogChanges(s_list, a_list);
                s_version.fetch_add(1);
            }
            s_list = std::move(a_list);
        }

        void GoToSleep()
        {
            s_awake = false;
            {
                std::lock_guard lk(s_lock);
                s_joined.clear();
            }
            Publish({});
            logger::debug("[EnemyList] combat over, scan stopped");
        }

        void AddJoined(RE::PlayerCharacter* a_player, std::vector<EnemyScan::Enemy>& a_list)
        {
            std::vector<RE::ActorHandle> joined;
            {
                std::lock_guard lk(s_lock);
                joined = s_joined;
            }

            std::vector<RE::ActorHandle> stillFighting;
            for (const auto& handle : joined) {
                const RE::NiPointer<RE::Actor> actor = handle.get();
                EnemyScan::Enemy enemy;
                if (!actor || !actor->IsInCombat() || !EnemyScan::ReadEnemy(actor.get(), a_player, enemy)) continue;
                stillFighting.push_back(handle);

                auto listed = std::ranges::find(a_list, enemy.formID, &EnemyScan::Enemy::formID);
                if (listed != a_list.end()) listed->joined = true;
                else {
                    enemy.joined = true;
                    a_list.push_back(std::move(enemy));
                }
            }

            std::lock_guard lk(s_lock);
            s_joined = std::move(stillFighting);
        }

        void Scan()
        {
            s_scanQueued = false;
            if (!s_awake) return;
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player) return;

            const auto now = Clock::now();
            bool combatOver = false;
            {
                std::lock_guard lk(s_lock);
                if (player->IsInCombat()) s_lastInCombat = now;
                else combatOver = now - s_lastInCombat > kCombatGrace;
            }
            if (combatOver) {
                GoToSleep();
                return;
            }

            auto list = EnemyScan::Collect(player, ScanRadius(), kMaxEnemies);
            AddJoined(player, list);
            std::ranges::sort(list, {}, &EnemyScan::Enemy::distance);
            if (list.size() > kMaxEnemies) list.resize(kMaxEnemies);
            Publish(std::move(list));
        }
    }

    void Tick()
    {
        if (!s_awake || s_scanQueued) return;
        const auto now = Clock::now();
        {
            std::lock_guard lk(s_lock);
            if (now - s_lastScan < kScanInterval) return;
            s_lastScan = now;
        }
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) return;
        s_scanQueued = true;
        tasks->AddTask([]() { Scan(); });
    }

    std::vector<EnemyScan::Enemy> Get()
    {
        std::lock_guard lk(s_lock);
        return s_list;
    }

    std::uint32_t Version() { return s_version.load(); }

    bool IsAwake() { return s_awake.load(); }

    void Wake()
    {
        if (s_awake.exchange(true)) return;
        std::lock_guard lk(s_lock);
        s_lastInCombat = Clock::now();
        logger::debug("[EnemyList] combat started, scan running");
    }

    void Join(RE::ActorHandle a_actor)
    {
        Wake();
        std::lock_guard lk(s_lock);
        if (std::ranges::find(s_joined, a_actor) == s_joined.end()) s_joined.push_back(a_actor);
    }

    void Clear()
    {
        s_awake = false;
        std::lock_guard lk(s_lock);
        s_joined.clear();
        s_list.clear();
        s_version.fetch_add(1);
    }
}
