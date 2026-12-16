#include "../../includes/Utils/ResistVerdicts.h"
#include "../../includes/ImGui/InspectCardKYE.h"

#include <imgui.h>

#include <algorithm>

namespace ResistVerdicts {
    namespace {
        constexpr float kDeadZone = 5.0f;
        constexpr float kHighPercent = 50.0f;
        constexpr float kImmunePercent = 100.0f;

        struct ElementSlot {
            RE::ActorValue av;
            const char*    icon;
            ImU32          tint;
            const char*    labelKey;
            bool           inFight;
        };
        const ElementSlot kElements[] = {
            { RE::ActorValue::kResistFire,    "fire",    IM_COL32(255, 100, 50, 255),  "Resistances.Fire",    true },
            { RE::ActorValue::kResistFrost,   "frost",   IM_COL32(80, 180, 255, 255),  "Resistances.Frost",   true },
            { RE::ActorValue::kResistShock,   "shock",   IM_COL32(255, 230, 80, 255),  "Resistances.Shock",   true },
            { RE::ActorValue::kPoisonResist,  "poison",  IM_COL32(100, 220, 100, 255), "Resistances.Poison",  true },
            { RE::ActorValue::kResistDisease, "disease", IM_COL32(200, 160, 120, 255), "Resistances.Disease", false },
            { RE::ActorValue::kResistMagic,   "magic",   IM_COL32(180, 100, 255, 255), "Resistances.Magic",   true },
        };

        struct KyeSlot {
            const char* label;
            const char* icon;
            ImU32       tint;
        };
        constexpr ImU32 kWeaponTint = IM_COL32(236, 224, 196, 255);
        const KyeSlot kKyeSlots[] = {
            { "Blade", "sword", kWeaponTint },       { "Blunt", "mace", kWeaponTint },
            { "Axe", "axe", kWeaponTint },           { "Bow", "bow", kWeaponTint },
            { "Crossbow", "crossbow", kWeaponTint }, { "Fist", "unarmed", kWeaponTint },
            { "Bash", "shield", kWeaponTint },       { "Sneak", "sneak", kWeaponTint },
            { "Drain", "absorb", IM_COL32(224, 96, 122, 255) },
            { "Illusion", "illusion", IM_COL32(180, 156, 255, 255) },
            { "Sun", "sun", IM_COL32(255, 214, 110, 255) },
        };

        const KyeSlot* FindKyeSlot(const std::string& a_label)
        {
            for (const auto& slot : kKyeSlots)
                if (a_label == slot.label) return &slot;
            return nullptr;
        }

        Strength StrengthOf(float a_percent)
        {
            if (a_percent >= kImmunePercent) return Strength::Immune;
            if (a_percent >= kHighPercent) return Strength::High;
            return Strength::Normal;
        }

        void AddElements(RE::Actor* a_actor, Verdicts& a_out)
        {
            auto* owner = a_actor->AsActorValueOwner();
            for (const auto& slot : kElements) {
                const float percent = owner->GetActorValue(slot.av);
                if (percent > -kDeadZone && percent < kDeadZone) continue;
                Verdict verdict{ slot.icon, slot.tint, slot.labelKey, percent, true, StrengthOf(percent), slot.inFight };
                (percent < 0.0f ? a_out.weak : a_out.resists).push_back(std::move(verdict));
            }
        }

        void AddKye(RE::Actor* a_actor, Verdicts& a_out)
        {
            using Tier = InspectCardKYE::ResistTier;
            for (const auto& entry : InspectCardKYE::GetResists(a_actor)) {
                const KyeSlot* slot = FindKyeSlot(entry.label);
                if (!slot) continue;
                Verdict verdict{ slot->icon, slot->tint, "KnowYourEnemy." + entry.label };
                if (entry.damageTaken >= 0.0f) {
                    verdict.percent = (1.0f - entry.damageTaken) * 100.0f;
                    verdict.hasPercent = true;
                }
                if (entry.tier == Tier::HighlyResistant) verdict.strength = Strength::High;
                (entry.tier == Tier::Weak ? a_out.weak : a_out.resists).push_back(std::move(verdict));
            }
        }

        void SortStrongestFirst(std::vector<Verdict>& a_list, float a_sign)
        {
            std::stable_sort(a_list.begin(), a_list.end(), [a_sign](const Verdict& a, const Verdict& b) {
                if (a.hasPercent != b.hasPercent) return a.hasPercent;
                return a.percent * a_sign > b.percent * a_sign;
            });
        }
    }

    Verdicts Collect(RE::Actor* a_actor, bool a_withKye)
    {
        Verdicts verdicts;
        if (!a_actor) return verdicts;
        AddElements(a_actor, verdicts);
        if (a_withKye) AddKye(a_actor, verdicts);
        SortStrongestFirst(verdicts.weak, -1.0f);
        SortStrongestFirst(verdicts.resists, 1.0f);
        return verdicts;
    }

    Verdicts Summary(const Verdicts& a_full, std::size_t a_maxWeak, std::size_t a_maxMajor)
    {
        Verdicts summary;
        for (const auto& verdict : a_full.weak) {
            if (summary.weak.size() >= a_maxWeak) break;
            if (verdict.inFight) summary.weak.push_back(verdict);
        }
        for (const auto& verdict : a_full.resists) {
            if (summary.resists.size() >= a_maxMajor) break;
            if (verdict.inFight && verdict.strength != Strength::Normal) summary.resists.push_back(verdict);
        }
        return summary;
    }
}
