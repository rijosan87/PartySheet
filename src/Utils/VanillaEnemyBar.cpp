#include "../../includes/Utils/VanillaEnemyBar.h"

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include <atomic>

namespace VanillaEnemyBar {

    namespace {
        constexpr const char* kClipPath = "_root.HUDMovieBaseInstance.EnemyHealth_mc";

        std::atomic<bool> s_hidden{ false };

        void Apply(bool a_hidden)
        {
            auto* ui = RE::UI::GetSingleton();
            const auto hud = ui ? ui->GetMenu(RE::HUDMenu::MENU_NAME) : nullptr;
            if (!hud || !hud->uiMovie) return;

            RE::GFxValue clip;
            if (!hud->uiMovie->GetVariable(&clip, kClipPath) || !clip.IsDisplayObject()) return;
            RE::GFxValue scale;
            scale.SetNumber(a_hidden ? 0.0 : 100.0);
            clip.SetMember("_xscale", scale);
            clip.SetMember("_yscale", scale);
        }
    }

    void SetHidden(bool a_hidden)
    {
        if (s_hidden.exchange(a_hidden) == a_hidden) return;
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) return;
        tasks->AddUITask([a_hidden]() { Apply(a_hidden); });
    }
}
