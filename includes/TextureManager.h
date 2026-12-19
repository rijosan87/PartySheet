#pragma once

#include <d3d11.h>
#include <string>
#include <unordered_map>

namespace TextureManager {
    void Init(ID3D11Device* device);
    
    void Shutdown();
    
    ID3D11ShaderResourceView* GetTexture(const std::string& path);

    ID3D11ShaderResourceView* GetIconAtPixelSize(ID3D11ShaderResourceView* base, int px);

    bool GetTextureSize(ID3D11ShaderResourceView* srv, float& width, float& height);

    enum class PortraitSource : int { Images = 0, Static = 1, Live = 2 };

    ID3D11ShaderResourceView* GetPortrait(RE::Actor* actor, PortraitSource source = PortraitSource::Images);
    inline ID3D11ShaderResourceView* GetPortrait(RE::Actor* actor, int source) {
        return GetPortrait(actor, static_cast<PortraitSource>(source));
    }

    ID3D11ShaderResourceView* GetPlayerPortrait();
    
    ID3D11ShaderResourceView* GetEffectIcon(const std::string& iconId);
    
    ID3D11ShaderResourceView* GetPartyIcon(const std::string& iconName);

    ID3D11ShaderResourceView* GetFrameTexture(const std::string& name);
    
    ID3D11ShaderResourceView* GetItemIcon(RE::TESForm* item, const std::string& slotType);

    ID3D11ShaderResourceView* GetHeldIcon(RE::TESForm* form, const char* hint);

    // Shared by GetItemIcon P5 and the PNGII label map so both classify the same way.
    bool IsWarhammer(RE::TESObjectWEAP* weapon);
    // Name contains "bolt" OR kNonBolt unset. Never IsBolt(): its flag logic is inverted.
    bool IsBoltAmmo(RE::TESAmmo* ammo);

    void PreloadPortraits();
    void PreloadEffectIcons();
    
    struct CacheStats {
        int    totalCached;
        int    successfulLoads;
        int    failedLoads;
        size_t totalVramBytes;
    };
    CacheStats GetCacheStats();
}
