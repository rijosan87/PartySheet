#include "../../includes/Utils/EnemyKind.h"

#include <unordered_map>

namespace EnemyKind {

    namespace {
        constexpr RE::FormID kBossRefTypeID = 0x0130F7;

        std::unordered_map<RE::FormID, bool> s_cache;

        RE::BGSLocationRefType* BossRefType()
        {
            static RE::BGSLocationRefType* type =
                RE::TESDataHandler::GetSingleton()->LookupForm<RE::BGSLocationRefType>(kBossRefTypeID, "Skyrim.esm");
            return type;
        }

        bool ListedAsBoss(const RE::BGSLocation* a_location, RE::FormID a_actor, const RE::BGSLocationRefType* a_bossType)
        {
            if (!a_location) return false;
            for (const auto& ref : a_location->specialRefs)
                if (ref.refData.refID == a_actor && ref.type == a_bossType) return true;
            return false;
        }
    }

    bool IsBoss(RE::Actor* a_actor)
    {
        if (!a_actor) return false;
        const RE::FormID id = a_actor->GetFormID();
        if (const auto it = s_cache.find(id); it != s_cache.end()) return it->second;

        const auto* bossType = BossRefType();
        auto* player = RE::PlayerCharacter::GetSingleton();
        const bool boss = bossType && (ListedAsBoss(a_actor->GetCurrentLocation(), id, bossType) ||
                                       (player && ListedAsBoss(player->GetCurrentLocation(), id, bossType)));
        s_cache[id] = boss;
        if (boss)
            logger::debug("[EnemyKind] {:08X} '{}' is a boss", id, a_actor->GetDisplayFullName());
        return boss;
    }

    void Clear()
    {
        s_cache.clear();
    }
}
