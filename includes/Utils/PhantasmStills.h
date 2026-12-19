#pragma once

#include "../ThirdParty/Phantasm_API.h"

#include <RE/Skyrim.h>
#include <cstdint>

namespace PhantasmStills {
    void Init();
    bool Installed();
    bool Available();

    enum class Sent { Ok, KeyFailed, Off };
    Sent Request(RE::Actor* a_actor, PHANTASM_API::StillFn a_done, void* a_user, std::uint32_t& a_id);
    void Cancel(std::uint32_t a_id);
    void TurnOff(const char* a_why);
}
