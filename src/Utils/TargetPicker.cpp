#include "../../includes/Utils/TargetPicker.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <numbers>

namespace TargetPicker {

    namespace {
        constexpr float kRadiansToDegrees = 180.0f / std::numbers::pi_v<float>;

        constexpr float kBodyRadius = 60.0f;

        struct Aim {
            RE::NiPoint3 origin;
            RE::NiPoint3 direction;
        };

        bool ReadAim(RE::PlayerCharacter* a_player, Aim& out)
        {
            auto* camera = RE::PlayerCamera::GetSingleton();
            if (camera && camera->cameraRoot && !camera->IsInFirstPerson()) {
                const auto& world = camera->cameraRoot->world;
                out.origin = world.translate;
                out.direction = { world.rotate.entry[0][1], world.rotate.entry[1][1], 0.0f };
            } else {
                const float yaw = a_player->GetAngleZ();
                out.origin = a_player->GetPosition();
                out.direction = { std::sin(yaw), std::cos(yaw), 0.0f };
            }
            return out.direction.Unitize() > 0.0f;
        }

        RE::Actor* CrosshairActor()
        {
            auto* pick = RE::CrosshairPickData::GetSingleton();
            const auto ref = pick ? pick->target.get() : RE::NiPointer<RE::TESObjectREFR>{};
            return ref ? ref->As<RE::Actor>() : nullptr;
        }
    }

    bool IsValidTarget(RE::Actor* a_actor, RE::PlayerCharacter* a_player, const Options& a_options)
    {
        if (!a_actor || !a_player || a_actor == a_player) return false;
        if (a_actor->GetFormType() != RE::FormType::ActorCharacter) return false;
        if (!a_actor->Is3DLoaded() || a_actor->IsDead() || a_actor->IsDisabled()) return false;

        RE::NiPointer<RE::Actor> mount;
        if (a_player->GetMount(mount) && mount.get() == a_actor) return false;

        if (a_actor->IsEssential() && a_actor->AsActorState()->IsBleedingOut()) return false;
        if (a_actor->GetPosition().GetDistance(a_player->GetPosition()) > a_options.maxDistance) return false;
        if (a_actor->AsActorValueOwner()->GetActorValue(RE::ActorValue::kInvisibility) > 0.0f) return false;
        if (a_options.hostileOnly && !a_actor->IsHostileToActor(a_player)) return false;

        bool unusedResult = false;
        return a_player->HasLineOfSight(a_actor, unusedResult);
    }

    Pick PickBest(const std::vector<RE::ActorHandle>& a_candidates, const Options& a_options)
    {
        Pick best;
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) return best;

        Aim aim;
        if (!ReadAim(player, aim)) return best;
        const float minDot = std::cos(a_options.maxAngleDegrees / kRadiansToDegrees);
        const float minDotCurrent = std::cos((a_options.maxAngleDegrees + a_options.currentExtraDegrees) / kRadiansToDegrees);

        auto measure = [&](RE::Actor* a_actor, float& a_score, Pick& a_pick) {
            const bool isCurrent = a_actor->GetHandle() == a_options.current;
            RE::NiPoint3 toActor = a_actor->GetPosition() - aim.origin;
            toActor.z = 0.0f;
            const float distance = toActor.Unitize();
            const float dot = distance > 0.0f ? aim.direction.Dot(toActor) : 1.0f;
            const float bodyDot = distance > kBodyRadius ? std::cos(std::atan(kBodyRadius / distance)) : -1.0f;
            if (dot < (std::min)(isCurrent ? minDotCurrent : minDot, bodyDot)) return false;
            a_score = distance * (1.0f - dot) * (isCurrent ? a_options.currentScoreFactor : 1.0f);
            a_pick.actor = a_actor->GetHandle();
            a_pick.distance = distance;
            a_pick.angleDegrees = std::acos(std::clamp(dot, -1.0f, 1.0f)) * kRadiansToDegrees;
            return true;
        };

        auto* crosshair = CrosshairActor();
        const bool crosshairIsCandidate = crosshair &&
            std::ranges::find(a_candidates, crosshair->GetHandle()) != a_candidates.end();
        if (crosshairIsCandidate && IsValidTarget(crosshair, player, a_options)) {
            float score = 0.0f;
            Pick pick;
            if (measure(crosshair, score, pick)) {
                pick.fromCrosshair = true;
                return pick;
            }
        }

        float bestScore = FLT_MAX;
        for (const auto& handle : a_candidates) {
            const RE::NiPointer<RE::Actor> actor = handle.get();
            if (!actor || !IsValidTarget(actor.get(), player, a_options)) continue;
            float score = 0.0f;
            Pick pick;
            if (measure(actor.get(), score, pick) && score < bestScore) {
                bestScore = score;
                best = pick;
            }
        }
        return best;
    }
}
