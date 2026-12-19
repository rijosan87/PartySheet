#pragma once

#include <RE/Skyrim.h>
#include <imgui.h>

#include <cmath>
#include <numbers>

namespace DirectionArrow {

    inline RE::NiPoint3 LivePosition(RE::TESObjectREFR* a_ref)
    {
        if (a_ref->Is3DLoaded())
            if (auto* node = a_ref->Get3D()) return node->world.translate;
        return a_ref->GetPosition();
    }

    inline float ViewYaw(RE::PlayerCharacter* a_player)
    {
        auto* camera = RE::PlayerCamera::GetSingleton();
        if (camera && camera->cameraRoot && !camera->IsInFirstPerson()) {
            const auto& rotate = camera->cameraRoot->world.rotate;
            return std::atan2(rotate.entry[0][1], rotate.entry[1][1]);
        }
        return a_player->GetAngleZ();
    }

    inline float AngleTo(RE::PlayerCharacter* a_player, RE::TESObjectREFR* a_target, float a_facing)
    {
        const RE::NiPoint3 to = LivePosition(a_target) - LivePosition(a_player);
        float angle = std::atan2(to.x, to.y) - a_facing;
        constexpr float pi = std::numbers::pi_v<float>;
        while (angle > pi) angle -= 2.0f * pi;
        while (angle < -pi) angle += 2.0f * pi;
        return angle;
    }

    inline void Draw(ImDrawList* a_drawList, ImVec2 a_center, float a_size, float a_angle, ImTextureID a_texture, ImU32 a_tint)
    {
        const float cosA = std::cos(a_angle);
        const float sinA = std::sin(a_angle);
        const float h = a_size * 0.5f;
        auto turn = [&](float a_x, float a_y) { return ImVec2(a_center.x + a_x * cosA - a_y * sinA, a_center.y + a_x * sinA + a_y * cosA); };
        if (a_texture) {
            a_drawList->AddImageQuad(a_texture, turn(-h, -h), turn(h, -h), turn(h, h), turn(-h, h),
                                     ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1), a_tint);
            return;
        }
        a_drawList->AddTriangleFilled(turn(0.0f, -h), turn(-h * 0.75f, h * 0.6f), turn(h * 0.75f, h * 0.6f), a_tint);
    }
}
