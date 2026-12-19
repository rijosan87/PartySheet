#pragma once

#include <RE/Skyrim.h>

#include <cstdint>
#include <functional>

namespace TargetFocus {
    enum class Source { None, Aim, Card, Lock, TdmLock };

    struct Focus {
        RE::ActorHandle actor;
        Source          source = Source::None;
        std::uint32_t   generation = 0;
    };

    void  Tick();
    void  UpdateNow(bool a_forceFresh);
    Focus Get();

    bool Lock(RE::ActorHandle a_actor);
    void Unlock();
    void OpenCard();
    void CloseCard();

    const char* LockBlockReason(RE::Actor* a_actor);
    bool        CanLock(RE::Actor* a_actor);
    RE::Actor*  AimPick(RE::ActorHandle a_current, bool a_forceFresh);

    void OnChange(std::function<void(const Focus& a_old, const Focus& a_now)> a_callback);
    void OnLoad();

    inline bool IsLocked(const Focus& a_focus) { return a_focus.source == Source::Lock || a_focus.source == Source::TdmLock; }
}
