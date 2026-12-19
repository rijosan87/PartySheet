#pragma once

#include <imgui.h>
#include <algorithm>

namespace PortraitCrop
{
    struct Rect {
        ImVec2 uv0{ 0.0f, 0.0f };
        ImVec2 uv1{ 1.0f, 1.0f };
    };

    inline Rect Make(float a_zoom, float a_focusU, float a_focusV, float a_aspect = 1.0f)
    {
        float halfU = 0.5f, halfV = 0.5f;
        if (a_aspect >= 1.0f) halfV = 0.5f / a_aspect;
        else halfU = 0.5f * a_aspect;
        const float zoom = (std::max)(1.0f, a_zoom);
        halfU /= zoom;
        halfV /= zoom;
        const float u = std::clamp(a_focusU, halfU, 1.0f - halfU);
        const float v = std::clamp(a_focusV, halfV, 1.0f - halfV);
        return { ImVec2(u - halfU, v - halfV), ImVec2(u + halfU, v + halfV) };
    }

    inline ImVec2 Point(const Rect& a_rect, float a_u, float a_v)
    {
        return ImVec2(a_rect.uv0.x + (a_rect.uv1.x - a_rect.uv0.x) * a_u,
                      a_rect.uv0.y + (a_rect.uv1.y - a_rect.uv0.y) * a_v);
    }
}
