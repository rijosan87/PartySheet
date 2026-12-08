#include "../../includes/ImGui/EnemyTargetData.h"
#include "../../includes/ImGui/InspectCardKYE.h"
#include "../../includes/Utils/CombatTarget.h"
#include "../../includes/Utils/EnemyList.h"
#include "../../includes/Utils/EffectIconRenderer.h"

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

        std::atomic<bool> s_refreshQueued{ false };
        std::mutex        s_lock;
        Snapshot          s_target;
        Snapshot          s_lead;
        RE::FormID        s_leadID = 0;
        std::vector<Pawn> s_pawns;
        std::vector<RE::FormID> s_fallen;
        bool              s_wasAwake = false;
        Clock::time_point s_lastRefresh{};

        struct SlowCache {
            RE::FormID          formID = 0;
            Clock::time_point   last{};
            std::string         typeName;
            std::string         traitLine;
            std::vector<Resist> resists;
        };
        SlowCache s_slowTarget;
        SlowCache s_slowLead;

        struct ResistAV {
            RE::ActorValue av;
            const char*    icon;
        };
        constexpr ResistAV kResistAVs[] = {
            { RE::ActorValue::kResistFire, "fire" },
            { RE::ActorValue::kResistFrost, "frost" },
            { RE::ActorValue::kResistShock, "shock" },
            { RE::ActorValue::kPoisonResist, "poison" },
            { RE::ActorValue::kResistMagic, "magic" },
        };

        struct KyeIcon {
            const char* label;
            const char* icon;
        };
        constexpr KyeIcon kKyeIcons[] = {
            { "Blade", "sword" }, { "Blunt", "mace" }, { "Axe", "axe" }, { "Bow", "bow" },
            { "Crossbow", "crossbow" }, { "Fist", "unarmed" }, { "Bash", "shield" }, { "Sneak", "sneak" },
            { "Drain", "absorb" }, { "Illusion", "illusion" }, { "Sun", "sun" },
        };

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

        Resist ResistFromValue(const char* a_icon, float a_percent)
        {
            Resist resist{ a_icon, {}, ResistTier::None };
            const int rounded = static_cast<int>(std::lround(a_percent));
            if (rounded == 0) return resist;
            resist.plate = std::to_string(rounded) + "%";
            resist.tier = rounded < 0 ? ResistTier::Weak : (rounded >= 100 ? ResistTier::Immune : ResistTier::Resist);
            return resist;
        }

        const char* KyeIconFor(const std::string& a_label)
        {
            for (const auto& entry : kKyeIcons)
                if (a_label == entry.label) return entry.icon;
            return nullptr;
        }

        std::vector<Resist> ReadResists(RE::Actor* a_actor)
        {
            std::vector<Resist> resists;
            auto* owner = a_actor->AsActorValueOwner();
            for (const auto& entry : kResistAVs)
                resists.push_back(ResistFromValue(entry.icon, owner->GetActorValue(entry.av)));

            for (const auto& kye : InspectCardKYE::GetResists(a_actor)) {
                const char* icon = KyeIconFor(kye.label);
                if (!icon) continue;
                switch (kye.tier) {
                case InspectCardKYE::ResistTier::Weak:            resists.push_back({ icon, "Weak", ResistTier::Weak }); break;
                case InspectCardKYE::ResistTier::Resistant:       resists.push_back({ icon, "Res", ResistTier::Resist }); break;
                case InspectCardKYE::ResistTier::HighlyResistant: resists.push_back({ icon, "High", ResistTier::Immune }); break;
                }
            }
            return resists;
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
                cache.resists = ReadResists(a_actor);
            }
            snapshot.typeName = cache.typeName;
            snapshot.traitLine = cache.traitLine;
            snapshot.resists = cache.resists;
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

        Lead FindLead()
        {
            const auto enemies = EnemyList::Get();
            for (const auto& enemy : enemies) {
                if (!enemy.boss) continue;
                s_leadID = enemy.formID;
                return { enemy.handle, true };
            }
            for (const auto& enemy : enemies)
                if (enemy.formID == s_leadID && enemy.inCombat) return { enemy.handle, false };

            const EnemyScan::Enemy* strongest = nullptr;
            for (const auto& enemy : enemies)
                if (enemy.inCombat && !enemy.boss && (!strongest || enemy.level > strongest->level)) strongest = &enemy;
            if (!strongest) return {};
            s_leadID = strongest->formID;
            return { strongest->handle, false };
        }

        std::vector<Pawn> ReadPawns(RE::FormID a_aimed)
        {
            std::vector<Pawn> pawns;
            for (const auto& enemy : EnemyList::Get()) {
                if (pawns.size() >= kMaxPawns) break;
                const RE::NiPointer<RE::Actor> actor = enemy.handle.get();
                if (!actor) continue;
                Pawn pawn;
                pawn.handle = enemy.handle;
                pawn.formID = enemy.formID;
                pawn.name = enemy.name;
                pawn.level = enemy.level;
                pawn.health = actor->IsDead() ? 0.0f : ReadVital(actor.get(), RE::ActorValue::kHealth).Fraction();
                pawn.aimed = enemy.formID == a_aimed;
                pawns.push_back(std::move(pawn));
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
                if (actor && actor->IsDead()) fallen.push_back(pawn.formID);
            }
            return fallen;
        }

        void AddFallen(const std::vector<RE::FormID>& a_fallen)
        {
            for (const RE::FormID formID : a_fallen)
                if (std::ranges::find(s_fallen, formID) == s_fallen.end()) s_fallen.push_back(formID);
        }

        void Refresh()
        {
            s_refreshQueued = false;
            Snapshot target = Read(CombatTarget::Get().actor, s_slowTarget);
            const Lead lead = FindLead();
            Snapshot leadSnapshot = Read(lead.handle, s_slowLead);
            leadSnapshot.boss = lead.boss;
            std::vector<Pawn> pawns = ReadPawns(target.formID);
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
            s_pawns.clear();
        }
    }

    void Tick()
    {
        if (!EnemyList::IsAwake()) {
            if (!s_wasAwake) return;
            s_wasAwake = false;
            if (auto* tasks = SKSE::GetTaskInterface()) tasks->AddTask([]() { FinalRefresh(); });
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
        std::lock_guard lk(s_lock);
        s_fallen.clear();
        s_target = {};
        s_lead = {};
        s_pawns.clear();
    }
}
