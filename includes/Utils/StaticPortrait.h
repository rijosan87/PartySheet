#pragma once

#include <RE/Skyrim.h>
#include <d3d11.h>
#include <string>

namespace StaticPortrait {
    void Tick();
    void OnFrame(ID3D11DeviceContext* a_context);
    void InstallPreUICapture();
    ID3D11ShaderResourceView* Find(RE::Actor* a_actor);
    std::string KeyOf(RE::Actor* a_actor);
    bool IsRetakePending(const std::string& a_key);
    void Retake(RE::Actor* a_actor);
    void RetakePlayerNow();
    void RequestInspectShot(RE::Actor* a_actor);
    void PrioritizeShot(RE::Actor* a_actor);
    void OnLoad();
}
