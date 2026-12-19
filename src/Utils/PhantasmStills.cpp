#include "../../includes/Utils/PhantasmStills.h"
#include "../../includes/Settings.h"

#include <SKSE/SKSE.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <format>
#include <string>
#include <Windows.h>

namespace logger = SKSE::log;

namespace PhantasmStills {

    namespace {
        const PHANTASM_API::Interface1* s_api = nullptr;
        PHANTASM_API::ClientId s_client = 0;
        std::atomic_bool s_off{ false };
        constexpr std::uint32_t kStillPx = 1024;
        constexpr std::uint32_t kZoomHintVersion = 10100;
        constexpr float kTallActorHeight = 300.0f;
        constexpr const char* kCreatureZoom = "0.7";
        constexpr const char* kLightingNames[] = { "studio", "daylight", "hearth", "torchlight", "moonlight" };

        std::string BuildHints(RE::Actor* a_actor, const Settings& a_settings)
        {
            const int lighting = std::clamp(a_settings.spPhantasmLighting, 0, static_cast<int>(std::size(kLightingNames)) - 1);
            std::string hints = std::format("lighting={};turn={};weapons={}", kLightingNames[lighting],
                a_settings.spPhantasmTurn, a_settings.spPhantasmWeapons ? "on" : "off");
            if (s_api->pluginVersion < kZoomHintVersion) return hints;
            if (a_actor->GetHeight() > kTallActorHeight) hints += ";zoom=0.5";
            else if (!a_actor->HasKeywordString("ActorTypeNPC")) hints += std::format(";zoom={}", kCreatureZoom);
            return hints;
        }

        bool Covers(std::size_t a_offset)
        {
            return s_api && a_offset + sizeof(void*) <= s_api->size;
        }

        void IgnoreEvent(const PHANTASM_API::Event*, void*) {}
    }

    void Init()
    {
        HMODULE dll = GetModuleHandleW(L"Phantasm.dll");
        auto get = dll ? reinterpret_cast<PHANTASM_API::RequestPluginAPIFn>(GetProcAddress(dll, "RequestPluginAPI")) : nullptr;
        s_api = get ? static_cast<const PHANTASM_API::Interface1*>(get(PHANTASM_API::kInterface1)) : nullptr;
        if (!Covers(offsetof(PHANTASM_API::Interface1, RequestStillHinted)) ||
            !Covers(offsetof(PHANTASM_API::Interface1, CancelStill))) {
            s_api = nullptr;
            logger::info("Phantasm not installed or too old, portraits use the screen copy");
            return;
        }
        if (s_api->RegisterClient("partysheet", IgnoreEvent, nullptr, &s_client) != PHANTASM_API::Result::Ok) {
            s_api = nullptr;
            s_client = 0;
            logger::warn("Phantasm client registration failed, portraits use the screen copy");
            return;
        }
        logger::info("Phantasm {} found, portraits are rendered off screen", s_api->pluginVersion);
    }

    bool Installed()
    {
        return s_api && s_client && !s_off;
    }

    bool Available()
    {
        auto* settings = Settings::GetSingleton();
        return s_api && s_client && !s_off && settings && settings->spUsePhantasm;
    }

    Sent Request(RE::Actor* a_actor, PHANTASM_API::StillFn a_done, void* a_user, std::uint32_t& a_id)
    {
        if (!a_actor || !Available()) return Sent::Off;
        const std::string hints = BuildHints(a_actor, *Settings::GetSingleton());
        using Result = PHANTASM_API::Result;
        const Result result = s_api->RequestStillHinted(s_client, a_actor->GetFormID(), kStillPx, kStillPx,
                                                        PHANTASM_API::Framing::Portrait, hints.c_str(), a_done, a_user, &a_id);
        if (result == Result::Ok) return Sent::Ok;
        if (result == Result::UnknownClient) {
            TurnOff("client lost");
            return Sent::Off;
        }
        logger::warn("Phantasm refused a still for {:08X}, result {}", a_actor->GetFormID(), static_cast<int>(result));
        return Sent::KeyFailed;
    }

    void Cancel(std::uint32_t a_id)
    {
        if (s_api && s_client && a_id) s_api->CancelStill(s_client, a_id);
    }

    void TurnOff(const char* a_why)
    {
        if (!s_off.exchange(true)) logger::warn("Phantasm off for this session, {}", a_why);
    }
}
