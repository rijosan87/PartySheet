#include "../includes/LivePortraitsBridge.h"

#include <chrono>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <Windows.h>

namespace logger = SKSE::log;

namespace LivePortraitsBridge
{
    namespace
    {
        using GetApiLevelFn = std::uint32_t(__stdcall*)();
        using AcquireFn     = std::uint64_t(__stdcall*)(RE::Actor*, std::uint32_t, std::uint32_t);
        using GetSRVFn      = ID3D11ShaderResourceView*(__stdcall*)(std::uint64_t);
        using ReleaseFn     = void(__stdcall*)(std::uint64_t);

        AcquireFn g_acquire = nullptr;
        GetSRVFn  g_getSRV  = nullptr;
        ReleaseFn g_release = nullptr;

        // Portrait size asked of LP (square; LP rounds to 64). Enough for the HUD and the sheet.
        constexpr std::uint32_t kPortraitSize = 256;
        // A portrait nobody drew for this long is released (and asked for again when it shows up).
        constexpr auto kIdleRelease = std::chrono::seconds(10);

        using Clock = std::chrono::steady_clock;
        struct Entry
        {
            std::uint64_t     handle = 0;
            Clock::time_point lastUsed;
        };
        std::mutex                               g_lock;
        std::unordered_map<RE::FormID, Entry>    g_entries;
        Clock::time_point                        g_lastSweep;

        void SweepLocked(Clock::time_point a_now)
        {
            if (a_now - g_lastSweep < std::chrono::seconds(1)) return;
            g_lastSweep = a_now;
            for (auto it = g_entries.begin(); it != g_entries.end();) {
                if (a_now - it->second.lastUsed > kIdleRelease) {
                    g_release(it->second.handle);
                    it = g_entries.erase(it);
                } else {
                    ++it;
                }
            }
        }
    }

    void Init()
    {
        HMODULE dll = GetModuleHandleW(L"LivePortraits.dll");
        if (!dll) {
            logger::info("Live Portraits not installed; live portraits unavailable");
            return;
        }
        auto level   = reinterpret_cast<GetApiLevelFn>(GetProcAddress(dll, "LP_GetApiLevel"));
        auto acquire = reinterpret_cast<AcquireFn>(GetProcAddress(dll, "LP_AcquirePortrait"));
        auto getSRV  = reinterpret_cast<GetSRVFn>(GetProcAddress(dll, "LP_GetPortraitSRV"));
        auto release = reinterpret_cast<ReleaseFn>(GetProcAddress(dll, "LP_ReleasePortrait"));
        if (!level || !acquire || !getSRV || !release || level() < 1) {
            logger::warn("LivePortraits.dll found but its API is missing; live portraits unavailable");
            return;
        }
        g_acquire = acquire;
        g_getSRV  = getSRV;
        g_release = release;
        logger::info("Live Portraits API level {} found", level());
    }

    void Clear()
    {
        if (!Available()) return;
        std::scoped_lock lock(g_lock);
        for (auto& [id, entry] : g_entries) g_release(entry.handle);
        g_entries.clear();
    }

    bool Available()
    {
        return g_acquire != nullptr;
    }

    ID3D11ShaderResourceView* GetPortrait(RE::Actor* a_actor)
    {
        if (!a_actor || !Available()) return nullptr;
        const auto now = Clock::now();
        std::uint64_t handle = 0;
        {
            std::scoped_lock lock(g_lock);
            SweepLocked(now);
            auto& entry = g_entries[a_actor->GetFormID()];
            if (entry.handle == 0) entry.handle = g_acquire(a_actor, kPortraitSize, kPortraitSize);
            entry.lastUsed = now;
            handle = entry.handle;
        }
        // nullptr while LP builds it or while LP is turned off: callers fall back to the image portrait.
        return handle ? g_getSRV(handle) : nullptr;
    }
}
