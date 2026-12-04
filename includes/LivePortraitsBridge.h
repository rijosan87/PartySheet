#pragma once

#include <d3d11.h>

// Optional consumer of Live Portraits' C exports (LP_AcquirePortrait / LP_GetPortraitSRV / LP_ReleasePortrait).
// No link-time dependency: resolved with GetModuleHandle / GetProcAddress, so Party Sheet runs the same
// without LivePortraits.dll.
namespace LivePortraitsBridge
{
    // kPostLoad: every DLL is loaded by then.
    void Init();
    // kPreLoadGame / kNewGame: actors change, drop every handle.
    void Clear();
    // LivePortraits.dll is loaded and exports the API.
    bool Available();
    // Render thread. The actor's live portrait, or nullptr (LP missing, off, or still building).
    // Asks LP for a portrait on first use; portraits not asked for in a few seconds are released.
    ID3D11ShaderResourceView* GetPortrait(RE::Actor* a_actor);
}
