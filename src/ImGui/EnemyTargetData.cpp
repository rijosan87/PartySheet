#include "../../includes/ImGui/EnemyTargetData.h"
#include "../../includes/ImGui/EnemyTargetSettings.h"
#include "../../includes/ImGui/InspectCardKYE.h"
#include "../../includes/Utils/CombatTarget.h"
#include "../../includes/Utils/EnemyList.h"
#include "../../includes/Utils/EffectIconRenderer.h"
#include "../../includes/Utils/TargetFocus.h"
#include "../../includes/Utils/EnemyKnowledge.h"
#include "../../includes/Utils/ResistVerdicts.h"

#include <SKSE/SKSE.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>

namespace EnemyTargetData {

    namespace {
        using Clock = std::chrono::steady_clock;

        constexpr auto kRefresh = std::chrono::milliseconds(50);
        constexpr auto kSlowRefresh = std::chrono::seconds(1);
        constexpr int  kMaxEffects = 8;
        constexpr std::size_t kMaxPawns = 24;
        constexpr auto kFocusHold = std::chrono::seconds(2);

        std::atomic<bool> s_refreshQueued{ false };
        std::mutex        s_lock;
        Snapshot          s_target;
        Snapshot          s_lead;
        RE::FormID        s_leadID = 0;
        std::vector<RE::FormID> s_arrivals;
        RE::ActorHandle   s_lastAimed;
        Clock::time_point s_lastAimedAt{};
        std::vector<Pawn> s_pawns;
        std::vector<RE::FormID> s_fallen;
        bool              s_wasAwake = false;
        Clock::time_point s_lastRefresh{};
        struct Spot {
            RE::ActorHandle   handle;
            Clock::time_point until;
        };
        std::vector<Spot> s_spots;
        std::atomic<bool> s_spotlightOn{ false };

        struct SlowCache {
            RE::FormID          formID = 0;
            Clock::time_point   last{};
            std::string         typeName;
            std::string         traitLine;
            ResistVerdicts::Verdicts resists;
            bool                resistsKnown = true;
        };
        SlowCache s_slowTarget;
        SlowCache s_slowLead;

        Vital ReadVital(RE::Actor* a_actor, RE::ActorValue a_av)
        {
            auto* owner = a_actor->AsActorValueOwner();
            Vital vital;
            vital.max = owner->GetBaseActorValue(a_av) +
                        a_actor->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kPermanent, a_av) +
                        a_actor->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary, a_av);
            vital.current = owner->GetActorValue(a_av);
            return vital;
        }

        void ReadTypeLine(RE::Actor* a_actor, const std::string& a_race, std::string& a_type, std::string& a_traits)
        {
            a_type.clear();
            a_traits = a_race;
            for (const auto& badge : InspectCardKYE::GetBadges(a_actor)) {
                if (a_type.empty() && badge.category == InspectCardKYE::BadgeCategory::Archetype) {
                    a_type = badge.text;
                    continue;
                }
                if (badge.text == a_race) continue;
                if (!a_traits.empty()) a_traits += " \xC2\xB7 ";
                a_traits += badge.text;
            }
        }

        std::vector<Effect> ReadEffects(RE::Actor* a_actor)
        {
            std::vector<Effect> effects;
            for (const auto& info : EffectIconRenderer::GetActiveEffectsInfo(a_actor, kMaxEffects))
                effects.push_back({ info.iconId, info.name, info.timeRemaining, info.isHostile });
            std::ranges::stable_sort(effects, [](const Effect& a, const Effect& b) {
                if (a.harmful != b.harmful) return a.harmful;
                return a.timeRemaining > 0.0f && (b.timeRemaining <= 0.0f || a.timeRemaining < b.timeRemaining);
            });
            return effects;
        }

        void ReadSlow(RE::Actor* a_actor, Snapshot& snapshot, SlowCache& cache)
        {
            const auto now = Clock::now();
            if (snapshot.formID != cache.formID || now - cache.last >= kSlowRefresh) {
                cache.formID = snapshot.formID;
                cache.last = now;
                ReadTypeLine(a_actor, snapshot.raceName, cache.typeName, cache.traitLine);
                cache.resists = ResistVerdicts::Collect(a_actor, true);
                cache.resistsKnown = EnemyKnowledge::ResistsKnown(a_actor);
            }
            snapshot.typeName = cache.typeName;
            snapshot.traitLine = cache.traitLine;
            snapshot.resists = cache.resists;
            snapshot.resistsKnown = cache.resistsKnown;
        }

        Snapshot Read(RE::ActorHandle a_handle, SlowCache& cache)
        {
            Snapshot snapshot;
            const RE::NiPointer<RE::Actor> actor = a_handle.get();
            if (!actor) return snapshot;

            snapshot.valid = true;
            snapshot.handle = a_handle;
            snapshot.formID = actor->GetFormID();
            const char* name = actor->GetDisplayFullName();
            snapshot.name = name ? name : "";
            if (auto* race = actor->GetRace(); race && race->GetFullName())
                snapshot.raceName = race->GetFullName();
            snapshot.level = actor->GetLevel();
            snapshot.health = ReadVital(actor.get(), RE::ActorValue::kHealth);
            snapshot.stamina = ReadVital(actor.get(), RE::ActorValue::kStamina);
            snapshot.magicka = ReadVital(actor.get(), RE::ActorValue::kMagicka);
            if (actor->IsDead()) snapshot.health.current = 0.0f;
            ReadSlow(actor.get(), snapshot, cache);
            snapshot.effects = ReadEffects(actor.get());
            return snapshot;
        }

        struct Lead {
            RE::ActorHandle handle;
            bool            boss = false;
        };

        bool IsAimed(CombatTarget::Source a_source)
        {
            using enum CombatTarget::Source;
            return a_source == Aim || a_source == Crosshair || a_source == Linger;
        }

        const EnemyScan::Enemy* FindListed(const std::vector<EnemyScan::Enemy>& a_enemies, RE::ActorHandle a_handle)
        {
            for (const auto& enemy : a_enemies)
                if (enemy.handle == a_handle) return &enemy;
            return nullptr;
        }

        RE::ActorHandle PickFocus(const std::vector<EnemyScan::Enemy>& a_enemies)
        {
            const TargetFocus::Focus focus = TargetFocus::Get();
            const bool pinned = TargetFocus::IsLocked(focus) || focus.source == TargetFocus::Source::Card;
            if (pinned && focus.actor && FindListed(a_enemies, focus.actor)) return focus.actor;
            const auto now = Clock::now();
            const CombatTarget::Target pick = CombatTarget::Get();
            if (IsAimed(pick.source) && FindListed(a_enemies, pick.actor)) {
                s_lastAimed = pick.actor;
                s_lastAimedAt = now;
                return pick.actor;
            }
            if (now - s_lastAimedAt < kFocusHold && FindListed(a_enemies, s_lastAimed)) return s_lastAimed;
            s_lastAimed = {};
            return {};
        }

        bool HasJoined(const EnemyScan::Enemy& a_enemy)
        {
            return a_enemy.boss || a_enemy.inCombat || a_enemy.engaged || a_enemy.joined;
        }

        bool InFight(RE::FormID a_formID) { return std::ranges::find(s_arrivals, a_formID) != s_arrivals.end(); }

        void NoteArrivals(const std::vector<EnemyScan::Enemy>& a_enemies)
        {
            for (const auto& enemy : a_enemies)
                if (HasJoined(enemy) && !InFight(enemy.formID)) s_arrivals.push_back(enemy.formID);
        }

        Lead FindLead(const std::vector<EnemyScan::Enemy>& a_enemies)
        {
            for (const auto& enemy : a_enemies) {
                if (!enemy.boss) continue;
                s_leadID = enemy.formID;
                return { enemy.handle, true };
            }
            for (const auto& enemy : a_enemies)
                if (enemy.formID == s_leadID && enemy.inCombat) return { enemy.handle, false };
            for (const RE::FormID formID : s_arrivals) {
                for (const auto& enemy : a_enemies) {
                    if (enemy.formID != formID || !enemy.inCombat) continue;
                    s_leadID = enemy.formID;
                    return { enemy.handle, false };
        }
            }
            return {};
        }

        Pawn PawnOf(RE::ActorHandle a_handle, RE::Actor* a_actor, std::string a_name, std::uint16_t a_level, bool a_aimed)
        {
            Pawn pawn;
            pawn.handle = a_handle;
            pawn.formID = a_actor->GetFormID();
            pawn.name = std::move(a_name);
            pawn.level = a_level;
            const Vital health = ReadVital(a_actor, RE::ActorValue::kHealth);
            pawn.health = a_actor->IsDead() ? 0.0f : health.Fraction();
            pawn.healthCurrent = a_actor->IsDead() ? 0.0f : (std::max)(health.current, 0.0f);
            pawn.healthMax = health.max;
            pawn.aimed = a_aimed;
            return pawn;
        }

        std::vector<Pawn> ReadPawns(const std::vector<EnemyScan::Enemy>& a_enemies, RE::FormID a_aimed)
        {
            std::vector<Pawn> pawns;
            for (const auto& enemy : a_enemies) {
                if (pawns.size() >= kMaxPawns) break;
                if (!InFight(enemy.formID)) continue;
                const RE::NiPointer<RE::Actor> actor = enemy.handle.get();
                if (!actor) continue;
                pawns.push_back(PawnOf(enemy.handle, actor.get(), enemy.name, enemy.level, enemy.formID == a_aimed));
            }
            return pawns;
        }

        std::vector<RE::FormID> NewlyFallen(const std::vector<Pawn>& a_before, const std::vector<Pawn>& a_now)
        {
            std::vector<RE::FormID> fallen;
            for (const auto& pawn : a_before) {
                const bool listed = std::ranges::any_of(a_now, [&](const Pawn& a_pawn) { return a_pawn.formID == pawn.formID; });
                if (listed) continue;
                const RE::NiPointer<RE::Actor> actor = pawn.handle.get();
                if (actor && EnemyScan::IsDown(actor.get())) fallen.push_back(pawn.formID);
            }
            return fallen;
        }

        void AddFallen(const std::vector<RE::FormID>& a_fallen)
        {
            for (const RE::FormID formID : a_fallen)
                if (std::ranges::find(s_fallen, formID) == s_fallen.end()) s_fallen.push_back(formID);
        }

        void EndSpotlight()
        {
            s_spots.clear();
            s_spotlightOn = false;
        }

        bool CanSpotlight(RE::Actor* a_actor, const EnemyTargetSettings::Values& a_settings)
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player || a_actor == player || EnemyScan::IsDown(a_actor)) return false;
            return a_settings.inspectNonHostile || a_actor->IsHostileToActor(player);
        }

        RE::ActorHandle CardedActor()
        {
            const TargetFocus::Focus focus = TargetFocus::Get();
            return focus.source == TargetFocus::Source::Card ? focus.actor : RE::ActorHandle{};
        }

        bool UpdateSpots()
        {
            const auto& settings = EnemyTargetSettings::Get();
            const auto now = Clock::now();
            const RE::ActorHandle cardedHandle = CardedActor();
            const RE::NiPointer<RE::Actor> carded = cardedHandle.get();
            if (settings.inspectLinger > 0 && carded && CanSpotlight(carded.get(), settings)) {
                const auto until = now + std::chrono::seconds(settings.inspectLinger);
                auto known = std::ranges::find(s_spots, cardedHandle, &Spot::handle);
                if (known != s_spots.end()) known->until = until;
                else if (s_spots.size() < kMaxPawns) s_spots.push_back({ cardedHandle, until });
            }
            std::erase_if(s_spots, [&](const Spot& a_spot) {
                const RE::NiPointer<RE::Actor> actor = a_spot.handle.get();
                return !actor || EnemyScan::IsDown(actor.get()) || now >= a_spot.until;
            });
            s_spotlightOn = !s_spots.empty();
            return s_spotlightOn;
        }

        RE::ActorHandle SpotFocus()
        {
            const TargetFocus::Focus focus = TargetFocus::Get();
            const bool looked = focus.source == TargetFocus::Source::Card || focus.source == TargetFocus::Source::Aim || TargetFocus::IsLocked(focus);
            if (!looked || std::ranges::find(s_spots, focus.actor, &Spot::handle) == s_spots.end()) return {};
            return focus.actor;
        }

        void PublishSpots()
        {
            Snapshot lead = Read(s_spots.front().handle, s_slowLead);
            const RE::ActorHandle focus = SpotFocus();
            Snapshot target = focus ? Read(focus, s_slowTarget) : Snapshot{};
            std::vector<Pawn> pawns;
            for (const auto& spot : s_spots) {
                const RE::NiPointer<RE::Actor> actor = spot.handle.get();
                const char* name = actor->GetDisplayFullName();
                pawns.push_back(PawnOf(spot.handle, actor.get(), name ? name : "", actor->GetLevel(), focus && spot.handle == focus));
            }
            std::lock_guard lk(s_lock);
            s_lead = std::move(lead);
            s_target = std::move(target);
            s_pawns = std::move(pawns);
        }

        void SpotlightRefresh()
        {
            s_refreshQueued = false;
            if (UpdateSpots()) {
                PublishSpots();
                return;
            }
            std::lock_guard lk(s_lock);
            s_lead = {};
            s_target = {};
            s_pawns.clear();
        }

        void Refresh()
        {
            s_refreshQueued = false;
            const auto enemies = EnemyList::Get();
            NoteArrivals(enemies);
            const Lead lead = FindLead(enemies);
            if (!lead.handle && UpdateSpots()) {
                PublishSpots();
                return;
            }
            EndSpotlight();
            const RE::ActorHandle focus = PickFocus(enemies);
            Snapshot target = Read(focus, s_slowTarget);
            Snapshot leadSnapshot = Read(lead.handle, s_slowLead);
            leadSnapshot.boss = lead.boss;
            std::vector<Pawn> pawns = ReadPawns(enemies, target.formID);
            std::lock_guard lk(s_lock);
            AddFallen(NewlyFallen(s_pawns, pawns));
            s_target = std::move(target);
            s_lead = std::move(leadSnapshot);
            s_pawns = std::move(pawns);
        }

        void FinalRefresh()
        {
            std::lock_guard lk(s_lock);
            AddFallen(NewlyFallen(s_pawns, {}));
            s_target = {};
            s_lead = {};
            s_leadID = 0;
            s_lastAimed = {};
            s_arrivals.clear();
            s_pawns.clear();
        }

        void QueueSpotlight()
        {
            const bool carded = TargetFocus::Get().source == TargetFocus::Source::Card;
            if ((!carded && !s_spotlightOn) || s_refreshQueued) return;
            const auto now = Clock::now();
            {
                std::lock_guard lk(s_lock);
                if (now - s_lastRefresh < kRefresh) return;
                s_lastRefresh = now;
            }
            auto* tasks = SKSE::GetTaskInterface();
            if (!tasks) return;
            s_refreshQueued = true;
            tasks->AddTask([]() { SpotlightRefresh(); });
        }
    }

    void Tick()
    {
        if (!EnemyList::IsAwake()) {
            if (s_wasAwake) {
            s_wasAwake = false;
            if (auto* tasks = SKSE::GetTaskInterface()) tasks->AddTask([]() { FinalRefresh(); });
                return;
            }
            QueueSpotlight();
            return;
        }
        if (!s_wasAwake) {
            s_wasAwake = true;
            std::lock_guard lk(s_lock);
            s_fallen.clear();
        }
        if (s_refreshQueued) return;

        const auto now = Clock::now();
        {
            std::lock_guard lk(s_lock);
            if (now - s_lastRefresh < kRefresh) return;
            s_lastRefresh = now;
        }
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) return;
        s_refreshQueued = true;
        tasks->AddTask([]() { Refresh(); });
    }

    Snapshot GetTarget()
    {
        std::lock_guard lk(s_lock);
        return s_target;
    }

    Snapshot GetLead()
    {
        std::lock_guard lk(s_lock);
        return s_lead;
    }

    std::vector<Pawn> GetPawns()
    {
        std::lock_guard lk(s_lock);
        return s_pawns;
    }

    std::vector<RE::FormID> GetFallen()
    {
        std::lock_guard lk(s_lock);
        return s_fallen;
    }

    void Clear()
    {
        EndSpotlight();
        std::lock_guard lk(s_lock);
        s_fallen.clear();
        s_target = {};
        s_lead = {};
        s_pawns.clear();
    }
}
