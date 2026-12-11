#pragma once

// STATUS: Working
// Player HUD Active Effects widget.

namespace PlayerHUDEffects {
    void RenderHUD();
    void RenderPreview();
    void ForceReposition();
    void KeepPlaceOnAnchorChange(int oldAnchor);
}
