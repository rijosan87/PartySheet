#include "../../includes/Utils/EnemyScan.h"
#include "../../includes/Utils/EnemyKind.h"

namespace EnemyScan {

    namespace {
        constexpr float kCellSize = 4096.0f;

        bool IsFightingPlayerSide(RE::Actor* a_actor, RE::PlayerCharacter* a_player)
        {
            if (!a_actor->IsInCombat()) return false;
            const RE::NiPointer<RE::Actor> target = a_actor->GetActorRuntimeData().currentCombatTarget.get();
            return target && (target.get() == a_player || target->IsPlayerTeammate());
        }

        bool IsEnemy(RE::Actor* a_actor, RE::PlayerCharacter* a_player, bool a_engaged)
        {
            if (a_actor->IsPlayerTeammate()) return false;
            if (a_actor->HasKeywordString("ActorTypeAnimal") && !a_actor->IsInCombat()) return false;
            return a_engaged || a_actor->IsHostileToActor(a_player);
        }

        RE::BSContainer::ForEachResult AddIfEnemy(RE::TESObjectREFR* a_ref, RE::PlayerCharacter* a_player,
                                                  float a_radiusSq, std::size_t a_max, std::vector<Enemy>& out)
        {
            if (out.size() >= a_max) return RE::BSContainer::ForEachResult::kStop;
            if (!a_ref || a_ref->GetPosition().GetSquaredDistance(a_player->GetPosition()) > a_radiusSq)
                return RE::BSContainer::ForEachResult::kContinue;

            Enemy enemy;
            if (ReadEnemy(a_ref->As<RE::Actor>(), a_player, enemy)) out.push_back(std::move(enemy));
            return RE::BSContainer::ForEachResult::kContinue;
        }
    }

    bool IsDown(RE::Actor* a_actor)
    {
        return a_actor->IsDead(true) || a_actor->AsActorValueOwner()->GetActorValue(RE::ActorValue::kHealth) <= 0.0f;
    }

    bool ReadEnemy(RE::Actor* a_actor, RE::PlayerCharacter* a_player, Enemy& out)
    {
        if (!a_actor || !a_player || a_actor == a_player) return false;
        if (!a_actor->Is3DLoaded() || IsDown(a_actor) || a_actor->IsDisabled()) return false;

        const bool engaged = IsFightingPlayerSide(a_actor, a_player);
        if (!IsEnemy(a_actor, a_player, engaged)) return false;

        const char* name = a_actor->GetDisplayFullName();
        out.handle = a_actor->GetHandle();
        out.formID = a_actor->GetFormID();
        out.name = name ? name : "";
        out.level = a_actor->GetLevel();
        out.distance = a_actor->GetPosition().GetDistance(a_player->GetPosition());
        out.engaged = engaged;

        const auto& runtime = a_actor->GetActorRuntimeData();
        const RE::NiPointer<RE::Actor> target = runtime.currentCombatTarget.get();
        out.inCombat = a_actor->IsInCombat();
        out.searching = runtime.boolBits.any(RE::Actor::BOOL_BITS::kSearchingInCombat);
        out.combatTarget = target ? target->GetFormID() : 0;
        out.boss = EnemyKind::IsBoss(a_actor);
        return true;
    }

    std::vector<Enemy> Collect(RE::PlayerCharacter* a_player, float a_radius, std::size_t a_max)
    {
        std::vector<Enemy> out;
        if (!a_player) return out;
        const float radiusSq = a_radius * a_radius;
        auto addIfEnemy = [&](RE::TESObjectREFR* a_ref) { return AddIfEnemy(a_ref, a_player, radiusSq, a_max, out); };

        auto* cell = a_player->GetParentCell();
        if (cell && cell->IsInteriorCell()) {
            cell->ForEachReference(addIfEnemy);
            return out;
        }

        auto* tes = RE::TES::GetSingleton();
        auto* grid = tes ? tes->gridCells : nullptr;
        if (!grid || grid->length == 0) return out;

        const auto center = a_player->GetPosition();
        const float xMin = center.x - a_radius, xMax = center.x + a_radius;
        const float yMin = center.y - a_radius, yMax = center.y + a_radius;
        for (std::uint32_t x = 0; x < grid->length; ++x) {
            for (std::uint32_t y = 0; y < grid->length; ++y) {
                auto* gridCell = grid->GetCell(x, y);
                if (!gridCell || !gridCell->IsAttached()) continue;
                const auto* coords = gridCell->GetCoordinates();
                if (!coords) continue;
                if (coords->worldX >= xMax || coords->worldX + kCellSize <= xMin ||
                    coords->worldY >= yMax || coords->worldY + kCellSize <= yMin) continue;
                gridCell->ForEachReferenceInRange(center, a_radius, addIfEnemy);
            }
        }
        return out;
    }
}
