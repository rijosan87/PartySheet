#include "../../includes/ImGui/EnemyTargetSettings.h"
#include "../../includes/SettingsIni.h"

#include <algorithm>

#include <string>

namespace EnemyTargetSettings {

    namespace {
        constexpr auto    kPresetPath = L"Data/SKSE/Plugins/PartySheet.ini";
        constexpr wchar_t kSection[] = L"EnemyHUD";

        int ReadInt(const std::wstring& a_key, int a_default)
        {
            return static_cast<int>(SettingsIni::GetIntW(kSection, a_key.c_str(), a_default, kPresetPath));
        }

        bool ReadBool(const std::wstring& a_key, bool a_default)
        {
            return ReadInt(a_key, a_default ? 1 : 0) != 0;
        }

        std::uint32_t ReadHex(const std::wstring& a_key, std::uint32_t a_default)
        {
            wchar_t fallback[16];
            swprintf_s(fallback, L"%08X", a_default);
            wchar_t buffer[16];
            SettingsIni::GetStringW(kSection, a_key.c_str(), fallback, buffer, 16, kPresetPath);
            return static_cast<std::uint32_t>(wcstoul(buffer, nullptr, 16));
        }

        void WriteInt(const std::wstring& a_key, int a_value)
        {
            SettingsIni::WriteStringW(kSection, a_key.c_str(), std::to_wstring(a_value).c_str(), kPresetPath);
        }

        void WriteBool(const std::wstring& a_key, bool a_value)
        {
            WriteInt(a_key, a_value ? 1 : 0);
        }

        void WriteHex(const std::wstring& a_key, std::uint32_t a_value)
        {
            wchar_t buffer[16];
            swprintf_s(buffer, L"%08X", a_value);
            SettingsIni::WriteStringW(kSection, a_key.c_str(), buffer, kPresetPath);
        }
    }

    Values& Get()
    {
        static Values values;
        return values;
    }

    void Load()
    {
        auto& values = Get();
        values.enabled = ReadBool(L"Enabled", values.enabled);
        values.showOthers = ReadBool(L"ShowOthers", values.showOthers);
        values.scale = ReadInt(L"Scale", values.scale);
        values.barStyle = ReadInt(L"BarStyle", values.barStyle);
        values.healthColor = ReadHex(L"HealthColor", values.healthColor);
        values.showHealthText = ReadBool(L"ShowHealthText", values.showHealthText);
        values.healthDisplay = std::clamp(ReadInt(L"HealthDisplay", values.healthDisplay), kHealthWash, kHealthBar);
        values.tilesPerSide = ReadInt(L"TilesPerSide", values.tilesPerSide);
        values.tileGap = ReadInt(L"TileGap", values.tileGap);
        values.showPortrait = ReadBool(L"ShowPortrait", values.showPortrait);
        values.portraitSource = std::clamp(ReadInt(L"PortraitSource",
            ReadBool(L"LivePortrait", SettingsIni::GetIntW(L"PlayerHUD", L"LivePortraitsParty", 0, kPresetPath) != 0) ? 2 : 1), 0, 2);
        values.portraitZoom = ReadInt(L"PortraitZoom", static_cast<int>(values.portraitZoom * 100)) / 100.0f;
        values.portraitFocusU = ReadInt(L"PortraitFocusU", static_cast<int>(values.portraitFocusU * 100)) / 100.0f;
        values.portraitFocusV = ReadInt(L"PortraitFocusV", static_cast<int>(values.portraitFocusV * 100)) / 100.0f;
        values.showResources = ReadBool(L"ShowResources", values.showResources);
        values.showResists = ReadBool(L"ShowResists", values.showResists);
        values.showFocusMarker = ReadBool(L"ShowFocusMarker", values.showFocusMarker);
        values.showEffects = ReadBool(L"ShowEffects", values.showEffects);
        values.maxEffects = ReadInt(L"MaxEffects", values.maxEffects);
        values.showDirection = ReadBool(L"ShowDirection", values.showDirection);
        values.inspectLinger = std::clamp(ReadInt(L"InspectLinger", values.inspectLinger), 0, 600);
        values.inspectNonHostile = ReadBool(L"InspectNonHostile", values.inspectNonHostile);
        values.position.posX = ReadInt(L"PosX", values.position.posX);
        values.position.posY = ReadInt(L"PosY", values.position.posY);
        values.position.growUp = ReadBool(L"GrowUp", values.position.growUp);
    }

    void Save()
    {
        const auto& values = Get();
        WriteBool(L"Enabled", values.enabled);
        WriteBool(L"ShowOthers", values.showOthers);
        WriteInt(L"Scale", values.scale);
        WriteInt(L"BarStyle", values.barStyle);
        WriteHex(L"HealthColor", values.healthColor);
        WriteBool(L"ShowHealthText", values.showHealthText);
        WriteInt(L"HealthDisplay", values.healthDisplay);
        WriteInt(L"TilesPerSide", values.tilesPerSide);
        WriteInt(L"TileGap", values.tileGap);
        WriteBool(L"ShowPortrait", values.showPortrait);
        WriteInt(L"PortraitSource", values.portraitSource);
        WriteInt(L"PortraitZoom", static_cast<int>(values.portraitZoom * 100));
        WriteInt(L"PortraitFocusU", static_cast<int>(values.portraitFocusU * 100));
        WriteInt(L"PortraitFocusV", static_cast<int>(values.portraitFocusV * 100));
        WriteBool(L"ShowResources", values.showResources);
        WriteBool(L"ShowResists", values.showResists);
        WriteBool(L"ShowFocusMarker", values.showFocusMarker);
        WriteBool(L"ShowEffects", values.showEffects);
        WriteInt(L"MaxEffects", values.maxEffects);
        WriteBool(L"ShowDirection", values.showDirection);
        WriteInt(L"InspectLinger", values.inspectLinger);
        WriteBool(L"InspectNonHostile", values.inspectNonHostile);
        WriteInt(L"PosX", values.position.posX);
        WriteInt(L"PosY", values.position.posY);
        WriteBool(L"GrowUp", values.position.growUp);
    }
}
