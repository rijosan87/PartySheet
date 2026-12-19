#pragma once

namespace PartySheetV2Camera {
    void RegisterSmoothCam();
    void RequestSmoothCam();
    bool Enter(bool portraitShot = false);
    void Exit();
    bool IsActive();
    RE::ActorHandle ShownSubject();
    bool ShowSubject(RE::Actor* subject);
    void FollowLiveSetting();
    void SetNudgeKey(std::uint32_t scancode, bool down);
    void Nudge(float dt);
    void RetryPending();
}
