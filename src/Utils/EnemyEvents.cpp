#include "../../includes/Utils/EnemyEvents.h"
#include "../../includes/Utils/EnemyList.h"
#include "../../includes/Utils/CombatTarget.h"

namespace EnemyEvents {

    namespace {
        bool IsPlayerSide(RE::TESObjectREFR* a_ref)
        {
            if (!a_ref) return false;
            if (a_ref->IsPlayerRef()) return true;
            auto* actor = a_ref->As<RE::Actor>();
            return actor && actor->IsPlayerTeammate();
        }

        void JoinIfActor(RE::TESObjectREFR* a_ref)
        {
            if (auto* actor = a_ref ? a_ref->As<RE::Actor>() : nullptr; actor && !actor->IsPlayerRef())
                EnemyList::Join(actor->GetHandle());
        }

        class CombatSink : public RE::BSTEventSink<RE::TESCombatEvent> {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESCombatEvent* a_event,
                                                  RE::BSTEventSource<RE::TESCombatEvent>*) override
            {
                if (!a_event || a_event->newState != RE::ACTOR_COMBAT_STATE::kCombat)
                    return RE::BSEventNotifyControl::kContinue;

                auto* actor = a_event->actor.get();
                if (actor && actor->IsPlayerRef()) EnemyList::Wake();
                else if (IsPlayerSide(a_event->targetActor.get())) JoinIfActor(actor);
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        class HitSink : public RE::BSTEventSink<RE::TESHitEvent> {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent* a_event,
                                                  RE::BSTEventSource<RE::TESHitEvent>*) override
            {
                if (!a_event) return RE::BSEventNotifyControl::kContinue;

                auto* cause = a_event->cause.get();
                auto* target = a_event->target.get();
                if (IsPlayerSide(target) && !IsPlayerSide(cause)) JoinIfActor(cause);
                else if (cause && cause->IsPlayerRef()) {
                    JoinIfActor(target);
                    if (auto* victim = target ? target->As<RE::Actor>() : nullptr) CombatTarget::NoteHit(victim->GetHandle());
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void Install()
    {
        static CombatSink combatSink;
        static HitSink    hitSink;
        auto* events = RE::ScriptEventSourceHolder::GetSingleton();
        if (!events) return;
        events->AddEventSink<RE::TESCombatEvent>(&combatSink);
        events->AddEventSink<RE::TESHitEvent>(&hitSink);
        logger::info("EnemyEvents: combat and hit sinks registered");
    }
}
