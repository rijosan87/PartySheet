#pragma once

#include <RE/Skyrim.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ResistVerdicts {

    enum class Strength : std::uint8_t { Normal, High, Immune };

    struct Verdict {
        const char*   icon = nullptr;
        std::uint32_t tint = 0;
        std::string   labelKey;
        float         percent = 0.0f;
        bool          hasPercent = false;
        Strength      strength = Strength::Normal;
        bool          inFight = true;
    };

    struct Verdicts {
        std::vector<Verdict> weak;
        std::vector<Verdict> resists;
    };

    Verdicts Collect(RE::Actor* a_actor, bool a_withKye);

    Verdicts Summary(const Verdicts& a_full, std::size_t a_maxWeak, std::size_t a_maxMajor);
}
