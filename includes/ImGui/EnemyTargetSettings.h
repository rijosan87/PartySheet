#pragma once

#include <cstdint>

namespace EnemyTargetSettings {

    inline constexpr float kScanRange = 3000.0f;

    struct BandPosition {
        std::int32_t posX = 960;
        std::int32_t posY = 0;
        bool         growUp = false;
    };

    inline constexpr std::int32_t kHealthWash = 0;
    inline constexpr std::int32_t kHealthBar = 1;

    struct Values {
        bool          enabled = true;
        bool          showOthers = true;

        std::int32_t  scale = 100;
        std::int32_t  barStyle = 4;
        std::uint32_t healthColor = 0xFFB8322A;
        bool          showHealthText = true;
        std::int32_t  healthDisplay = kHealthWash;
        std::int32_t  tilesPerSide = 3;
        std::int32_t  tileGap = 8;

        bool          showPortrait = true;
        int           portraitSource = 1;
        float         portraitZoom = 1.0f;
        float         portraitFocusU = 0.5f;
        float         portraitFocusV = 0.5f;
        bool          showResources = true;
        bool          showResists = true;
        bool          showEffects = true;
        bool          showFocusMarker = true;
        bool          showDirection = true;
        std::int32_t  maxEffects = 5;

        std::int32_t  inspectLinger = 8;
        bool          inspectNonHostile = false;

        BandPosition  position{};
    };

    Values& Get();

    void Load();
    void Save();
}
