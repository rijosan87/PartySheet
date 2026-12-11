#include "../../includes/ImGui/InspectCardGold.h"

#include <RE/Skyrim.h>

#include <algorithm>
#include <unordered_set>

namespace InspectCardGold {

    namespace {
        constexpr RE::FormID kGoldId = 0x0000000F;
        constexpr int        kMaxListDepth = 8;
        constexpr std::int64_t kClamp = 100000000;

        struct Range { std::int64_t min = 0; std::int64_t max = 0; };

        RE::TESBoundObject* GoldForm()
        {
            return RE::TESForm::LookupByID<RE::TESBoundObject>(kGoldId);
        }

        std::int64_t CountGold(RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_gold)
        {
            if (!a_ref || !a_gold) return 0;
            const auto counts = a_ref->GetInventoryCounts([a_gold](RE::TESBoundObject& a_obj) { return &a_obj == a_gold; }, true);
            const auto it = counts.find(a_gold);
            return it != counts.end() ? (std::max)(std::int64_t{ 0 }, static_cast<std::int64_t>(it->second)) : 0;
        }

        bool ReadPurse(RE::Actor* a_actor, RE::TESBoundObject* a_gold, std::int64_t& a_purse)
        {
            RE::TESObjectREFR* chest = nullptr;
            a_actor->VisitFactions([&](RE::TESFaction* a_faction, std::int8_t a_rank) {
                if (!a_faction || a_rank < 0 || !a_faction->IsVendor()) return false;
                chest = a_faction->vendorData.merchantContainer;
                return chest != nullptr;
            });
            if (!chest) return false;
            a_purse = CountGold(chest, a_gold);
            return true;
        }

        Range Scale(Range a_range, std::int64_t a_count)
        {
            return { (std::min)(a_range.min * a_count, kClamp), (std::min)(a_range.max * a_count, kClamp) };
        }

        Range ListRange(RE::TESLevItem* a_list, RE::TESBoundObject* a_gold, std::uint16_t a_level,
                        int a_depth, std::unordered_set<RE::TESLevItem*>& a_visiting)
        {
            if (!a_list || a_depth > kMaxListDepth || !a_visiting.insert(a_list).second) return {};

            const bool allLevels = (a_list->llFlags & RE::TESLeveledList::kCalculateFromAllLevelsLTOrEqPCLevel) != 0;
            std::uint16_t topLevel = 0;
            for (const auto& entry : a_list->entries) {
                if (entry.form && entry.level <= a_level) topLevel = (std::max)(topLevel, entry.level);
            }

            std::vector<Range> picks;
            for (const auto& entry : a_list->entries) {
                if (!entry.form || entry.level > a_level) continue;
                if (!allLevels && entry.level != topLevel) continue;
                const std::int64_t count = (std::max)(std::uint16_t{ 1 }, entry.count);
                Range r;
                if (entry.form == a_gold) {
                    r = { count, count };
                } else if (auto* nested = entry.form->As<RE::TESLevItem>()) {
                    r = Scale(ListRange(nested, a_gold, a_level, a_depth + 1, a_visiting), count);
                }
                picks.push_back(r);
            }
            a_visiting.erase(a_list);
            if (picks.empty()) return {};

            Range result;
            if (a_list->llFlags & RE::TESLeveledList::kUseAll) {
                for (const auto& r : picks) {
                    result.min = (std::min)(result.min + r.min, kClamp);
                    result.max = (std::min)(result.max + r.max, kClamp);
                }
            } else {
                result.min = picks.front().min;
                for (const auto& r : picks) {
                    result.min = (std::min)(result.min, r.min);
                    result.max = (std::max)(result.max, r.max);
                }
            }
            if (a_list->GetChanceNone() > 0) result.min = 0;
            return result;
        }
    }

    Gold Read(RE::Actor* a_actor)
    {
        Gold gold;
        auto* goldForm = GoldForm();
        if (!a_actor || !goldForm) return gold;

        gold.carried = CountGold(a_actor, goldForm);
        gold.hasPurse = ReadPurse(a_actor, goldForm, gold.purse);

        if (auto* base = a_actor->GetActorBase(); base && base->deathItem && !a_actor->IsDead()) {
            std::unordered_set<RE::TESLevItem*> visiting;
            const Range loot = ListRange(base->deathItem, goldForm, a_actor->GetLevel(), 0, visiting);
            gold.lootMin = loot.min;
            gold.lootMax = loot.max;
            gold.hasLoot = loot.max > 0;
        }
        return gold;
    }
}
