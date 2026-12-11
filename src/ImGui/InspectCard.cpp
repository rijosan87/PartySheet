#include "../includes/ImGui/InspectCard.h"
#include "../includes/ImGui/InspectCardKYE.h"
#include "../includes/ImGui/InspectCardGold.h"
#include "../includes/ImGui/InspectHint.h"
#include "../includes/UIAnimation.h"
#include "../includes/ImGui/Renderer.h"
#include "../includes/Settings.h"
#include "../includes/PlayerStatus.h"
#include "../includes/TextureManager.h"
#include "../includes/BackgroundManager.h"
#include "../includes/LocalizationManager.h"
#include "../includes/ActorStats.h"
#include "../includes/PerfStats.h"
#include "../includes/Utils/HUDDraw.h"
#include "../includes/FontManager.h"
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <algorithm>
#include <cmath>
#include <array>
#include <cctype>
#include <chrono>
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <atomic>
#include <mutex>

namespace InspectCard {
    static bool g_Visible = false;
    static RE::Actor* g_TargetActor = nullptr;

    constexpr int kPlacementFollow = 1;
    constexpr int kLayoutCompact = 1;
    static std::mutex        g_FollowLock;
    static ImVec2            g_FollowSpot;
    static bool              g_FollowOnScreen = false;
    static std::atomic<bool> g_FollowQueued{ false };
    static bool              g_InHudRender = false;
    static ImVec2            g_LastCardSize(0.0f, 0.0f);

    static std::mutex              g_GoldLock;
    static InspectCardGold::Gold   g_Gold;
    static const RE::Actor*        g_GoldOf = nullptr;
    static std::atomic<bool>       g_GoldQueued{ false };
    static std::chrono::steady_clock::time_point g_GoldReadAt{};
    constexpr auto kGoldRefresh = std::chrono::seconds(2);

    static void QueueGoldRead()
    {
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks || !g_TargetActor) return;
        {
            std::lock_guard lk(g_GoldLock);
            const bool fresh = std::chrono::steady_clock::now() - g_GoldReadAt < kGoldRefresh;
            if (g_TargetActor == g_GoldOf && fresh) return;
        }
        if (g_GoldQueued.exchange(true)) return;
        tasks->AddTask([]() {
            g_GoldQueued = false;
            RE::Actor* actor = g_TargetActor;
            if (!g_Visible || !actor || !actor->Is3DLoaded()) return;
            const InspectCardGold::Gold gold = InspectCardGold::Read(actor);
            std::lock_guard lk(g_GoldLock);
            g_Gold = gold;
            g_GoldOf = actor;
            g_GoldReadAt = std::chrono::steady_clock::now();
        });
    }

    static bool CachedGold(const RE::Actor* a_actor, InspectCardGold::Gold& a_gold)
    {
        std::lock_guard lk(g_GoldLock);
        if (!a_actor || g_GoldOf != a_actor) return false;
        a_gold = g_Gold;
        return true;
    }

    void Tick()
    {
        auto* settings = Settings::GetSingleton();
        if (!g_Visible || !settings) return;
        if (settings->icShowGold && settings->icCardLayout == kLayoutCompact) QueueGoldRead();
        if (settings->icPlacement != kPlacementFollow) return;
        if (g_FollowQueued.exchange(true)) return;
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) {
            g_FollowQueued = false;
            return;
        }
        tasks->AddTask([]() {
            g_FollowQueued = false;
            ImVec2 spot;
            const bool onScreen = g_TargetActor && g_TargetActor->Is3DLoaded() && InspectHint::ProjectHeadSpot(g_TargetActor, spot);
            std::lock_guard lk(g_FollowLock);
            g_FollowSpot = spot;
            g_FollowOnScreen = onScreen;
        });
    }

    static bool FollowTopLeft(const Settings& a_settings, ImVec2 a_display, ImVec2& a_topLeft)
    {
        ImVec2 spot;
        {
            std::lock_guard lk(g_FollowLock);
            if (!g_FollowOnScreen) return false;
            spot = g_FollowSpot;
        }
        if (g_LastCardSize.x <= 0.0f) return false;
        const ImVec2 head(spot.x * a_display.x, (1.0f - spot.y) * a_display.y);
        const ImVec2 card = g_LastCardSize;
        const float gap = static_cast<float>(a_settings.icFollowGap);
        constexpr float kEdge = 12.0f;
        const bool rightSide = head.x < a_display.x * 0.5f;
        float x = rightSide ? head.x + gap : head.x - gap - card.x;
        float y = head.y - card.y * 0.3f;
        x = std::clamp(x, kEdge, (std::max)(kEdge, a_display.x - card.x - kEdge));
        y = std::clamp(y, kEdge, (std::max)(kEdge, a_display.y - card.y - kEdge));
        a_topLeft = ImVec2(x, y);
        return true;
    }

    static void DrawBarValueRight(const char* text) {
        ImVec2 barMin = ImGui::GetItemRectMin();
        ImVec2 barMax = ImGui::GetItemRectMax();
        ImVec2 textSize = ImGui::CalcTextSize(text);
        float padX = 6.0f;
        float tx = barMax.x - textSize.x - padX;
        float ty = barMin.y + ((barMax.y - barMin.y) - textSize.y) * 0.5f;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddText(ImVec2(tx + 1.0f, ty + 1.0f), IM_COL32(0, 0, 0, 200), text);
        dl->AddText(ImVec2(tx, ty), IM_COL32(255, 255, 255, 255), text);
    }

    static void DrawBarLabelLeft(const char* label, const char* valueText, float iconRight, float scale) {
        ImVec2 barMin = ImGui::GetItemRectMin();
        ImVec2 barMax = ImGui::GetItemRectMax();
        float tx = iconRight + 8.0f * scale;
        float labelW = ImGui::CalcTextSize(label).x;
        float valueLeft = barMax.x - ImGui::CalcTextSize(valueText).x - 6.0f;
        if (tx + labelW + 8.0f * scale > valueLeft) return;
        float ty = barMin.y + ((barMax.y - barMin.y) - ImGui::GetTextLineHeight()) * 0.5f;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddText(ImVec2(tx + 1.0f, ty + 1.0f), IM_COL32(0, 0, 0, 200), label);
        dl->AddText(ImVec2(tx, ty), IM_COL32(255, 255, 255, 255), label);
    }

    static void DrawSectionRule(float width) {
        ImGui::Spacing();
        ImVec2 p = ImGui::GetCursorScreenPos();
        HUDDraw::DrawFadeRule(ImGui::GetWindowDrawList(), p.x, p.x + width, p.y, IM_COL32(255, 255, 255, 70));
        ImGui::Dummy(ImVec2(width, 1.0f));
        ImGui::Spacing();
    }

    enum class Verdict { Weak, Resists, Normal };

    struct VerdictIcon {
        const char* icon;
        ImU32 color;
        const char* nameKey;
        std::string name{};
        float percent = 0.0f;
        bool hasPercent = false;
        bool high = false;
    };

    static Verdict VerdictFromPercent(float percent) {
        if (percent <= -5.0f) return Verdict::Weak;
        if (percent < 5.0f) return Verdict::Normal;
        return Verdict::Resists;
    }

    struct KyeVerdictSlot { const char* label; VerdictIcon icon; };
    static constexpr ImU32 kWeaponTint = IM_COL32(236, 224, 196, 255);
    static const KyeVerdictSlot kKyeVerdictSlots[] = {
        { "Blade",    { "sword",    kWeaponTint, nullptr } },
        { "Blunt",    { "mace",     kWeaponTint, nullptr } },
        { "Axe",      { "axe",      kWeaponTint, nullptr } },
        { "Bow",      { "bow",      kWeaponTint, nullptr } },
        { "Crossbow", { "crossbow", kWeaponTint, nullptr } },
        { "Fist",     { "unarmed",  kWeaponTint, nullptr } },
        { "Bash",     { "shield",   kWeaponTint, "KnowYourEnemy.Bash" } },
        { "Sneak",    { "sneak",    kWeaponTint, "KnowYourEnemy.Sneak" } },
        { "Drain",    { "absorb",   IM_COL32(224, 96, 122, 255),  "KnowYourEnemy.Drain" } },
        { "Illusion", { "illusion", IM_COL32(180, 156, 255, 255), "KnowYourEnemy.Illusion" } },
        { "Sun",      { "sun",      IM_COL32(255, 214, 110, 255), "KnowYourEnemy.Sun" } },
    };

    struct VerdictRows {
        std::vector<VerdictIcon> weak;
        std::vector<VerdictIcon> resists;
    };

    static VerdictRows CollectVerdicts(RE::Actor* actor, const ActorStats& stats, bool withKye) {
        VerdictRows rows;
        auto add = [&](Verdict v, const VerdictIcon& icon) {
            if (v == Verdict::Weak) rows.weak.push_back(icon);
            if (v == Verdict::Resists) rows.resists.push_back(icon);
        };
        auto addElement = [&](float percent, const char* icon, ImU32 color, const char* nameKey, const char* labelKey) {
            add(VerdictFromPercent(percent), { icon, color, nameKey, LocalizationManager::Get(labelKey), percent, true, percent >= 50.0f });
        };
        addElement(stats.resistFire,    "fire",    IM_COL32(255, 100, 50, 255),  nullptr, "Resistances.Fire");
        addElement(stats.resistFrost,   "frost",   IM_COL32(80, 180, 255, 255),  nullptr, "Resistances.Frost");
        addElement(stats.resistShock,   "shock",   IM_COL32(255, 230, 80, 255),  nullptr, "Resistances.Shock");
        addElement(stats.resistPoison,  "poison",  IM_COL32(100, 220, 100, 255), nullptr, "Resistances.Poison");
        addElement(stats.resistDisease, "disease", IM_COL32(200, 160, 120, 255), nullptr, "Resistances.Disease");
        addElement(stats.resistMagic,   "magic",   IM_COL32(180, 100, 255, 255), "Resistances.Magic", "Resistances.Magic");

        if (withKye) {
            using Tier = InspectCardKYE::ResistTier;
            for (const auto& entry : InspectCardKYE::GetResists(actor)) {
                for (const auto& slot : kKyeVerdictSlots) {
                    if (entry.label != slot.label) continue;
                    VerdictIcon icon = slot.icon;
                    icon.name = LocalizationManager::Get("KnowYourEnemy." + entry.label);
                    icon.high = entry.tier == Tier::HighlyResistant;
                    if (entry.damageTaken >= 0.0f) {
                        icon.percent = (1.0f - entry.damageTaken) * 100.0f;
                        icon.hasPercent = true;
                    }
                    add(entry.tier == Tier::Weak ? Verdict::Weak : Verdict::Resists, icon);
                }
            }
        }

        auto byStrength = [](float sign) {
            return [sign](const VerdictIcon& a, const VerdictIcon& b) {
                if (a.hasPercent != b.hasPercent) return a.hasPercent;
                return a.percent * sign > b.percent * sign;
            };
        };
        std::stable_sort(rows.weak.begin(), rows.weak.end(), byStrength(-1.0f));
        std::stable_sort(rows.resists.begin(), rows.resists.end(), byStrength(1.0f));
        return rows;
    }

    static void DrawUnknownResists(float scale, float iconSize) {
        static const char* const kElements[] = { "fire", "frost", "shock", "poison", "disease", "magic" };
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const float step = iconSize * 1.5f;
        float x = start.x;
        for (const char* name : kElements) {
            if (auto* tex = TextureManager::GetPartyIcon(name))
                dl->AddImage((ImTextureID)tex, ImVec2(x, start.y), ImVec2(x + iconSize, start.y + iconSize),
                             ImVec2(0, 0), ImVec2(1, 1), IM_COL32(207, 200, 184, 50));
            x += step;
        }
        dl->AddText(ImVec2(x, start.y + (iconSize - ImGui::GetFontSize()) * 0.5f), IM_COL32(217, 199, 154, 220), "?");
        ImGui::Dummy(ImVec2(x - start.x, iconSize + 6.0f * scale));
    }

    static void DrawCombatStatCards(float width, float scale, float bodyScale,
                                    bool revealed, float damage, float armor) {
        struct StatCard { const char* iconName; const char* labelKey; float value; };
        const StatCard cards[2] = {
            {"weapon", "Stats.Damage", damage},
            {"armor",  "Stats.Armor",  armor},
        };

        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImFont* font = ImGui::GetFont();
        float labelSize = font->LegacySize * scale * bodyScale * 0.85f;
        float valueSize = font->LegacySize * scale * bodyScale * 1.6f;
        float blockH = labelSize + valueSize;
        float cardIcon = blockH;
        float pad = 8.0f * scale;
        float gap = 8.0f * scale;
        float cardW = (width - gap) * 0.5f;
        float cardH = cardIcon + pad * 2.0f;
        ImVec2 origin = ImGui::GetCursorScreenPos();

        for (int i = 0; i < 2; ++i) {
            const auto& card = cards[i];
            ImVec2 cMin(origin.x + i * (cardW + gap), origin.y);

            ImVec2 iconMin(cMin.x + pad, cMin.y + pad);
            if (auto icon = TextureManager::GetPartyIcon(card.iconName))
                dl->AddImage((ImTextureID)icon, iconMin, ImVec2(iconMin.x + cardIcon, iconMin.y + cardIcon),
                             ImVec2(0, 0), ImVec2(1, 1), revealed ? IM_COL32_WHITE : IM_COL32(128, 128, 128, 255));

            std::string label = LocalizationManager::Get(card.labelKey);
            for (auto& c : label) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            char valueText[32];
            if (revealed) snprintf(valueText, sizeof(valueText), "%.0f", (std::max)(card.value, 0.0f));
            else snprintf(valueText, sizeof(valueText), "???");

            float textX = iconMin.x + cardIcon + pad;
            float textY = iconMin.y;
            dl->AddText(font, labelSize, ImVec2(textX, textY), IM_COL32(200, 200, 200, 200), label.c_str());
            ImU32 valueCol = revealed ? IM_COL32(240, 240, 240, 255) : IM_COL32(128, 128, 128, 255);
            dl->AddText(font, valueSize, ImVec2(textX + 1.0f, textY + labelSize + 1.0f), IM_COL32(0, 0, 0, 180), valueText);
            dl->AddText(font, valueSize, ImVec2(textX, textY + labelSize), valueCol, valueText);
        }
        ImGui::Dummy(ImVec2(width, cardH));
    }
    
    static std::chrono::steady_clock::time_point s_LastDrainTime;
    
    void Init() {
        g_Visible = false;
        g_TargetActor = nullptr;
    }
    
    void Toggle() {
        if (g_Visible) {
            Hide();
        } else if (g_TargetActor) {
            Show(g_TargetActor);
        }
    }
    
    void Show(RE::Actor* actor) {
        if (!actor) return;
        g_TargetActor = actor;
        g_Visible = true;
        
        s_LastDrainTime = std::chrono::steady_clock::now();
        
        logger::debug("InspectCard opened for: {}", actor->GetName());
    }
    
    void Hide() {
        g_Visible = false;
        
        logger::debug("InspectCard closed");
    }
    
    bool IsVisible() {
        return g_Visible;
    }
    
    RE::Actor* GetTargetActor() {
        return g_TargetActor;
    }
    
    void SetTargetActor(RE::Actor* actor) {
        g_TargetActor = actor;
    }
    
    static ImVec4 hexToImVec4(uint32_t hex, float alpha = 1.0f) {
        float r = ((hex >> 16) & 0xFF) / 255.0f;
        float g = ((hex >> 8) & 0xFF) / 255.0f;
        float b = (hex & 0xFF) / 255.0f;
        return ImVec4(r, g, b, alpha);
    }
    
    static void KyeBadgeColors(InspectCardKYE::BadgeCategory cat, ImU32& bg, ImU32& txt) {
        using C = InspectCardKYE::BadgeCategory;
        txt = IM_COL32(235, 235, 235, 255);
        switch (cat) {
            case C::Archetype:    bg = IM_COL32(78, 70, 60, 220);  break;
            case C::Trait:        bg = IM_COL32(40, 95, 110, 220); break;
            case C::Intelligence: bg = IM_COL32(120, 90, 30, 220); break;
            case C::Armor:        bg = IM_COL32(70, 66, 58, 220);  break;
            case C::Special:      bg = IM_COL32(150, 105, 25, 230);
                                  txt = IM_COL32(255, 245, 220, 255); break;
            default:              bg = IM_COL32(60, 60, 60, 220);  break;
        }
    }

    static void DrawBadgePills(const std::vector<InspectCardKYE::Badge>& badges, float scale, float wrapWidth) {
        if (badges.empty()) return;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImFont* font = ImGui::GetFont();
        float fontSize = ImGui::GetFontSize();
        const float padX = 7.0f * scale;
        const float padY = 3.0f * scale;
        const float gap  = 5.0f * scale;
        const float rounding = 4.0f * scale;
        ImVec2 startPos = ImGui::GetCursorScreenPos();
        float availMax = startPos.x + wrapWidth;
        float x = startPos.x;
        float y = startPos.y;
        float rowH = fontSize + padY * 2.0f;
        float lineBottom = y + rowH;
        float maxRight = startPos.x;

        for (const auto& b : badges) {
            std::string label = LocalizationManager::Get("KnowYourEnemy." + b.text);
            ImVec2 ts = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, label.c_str());
            float pillW = ts.x + padX * 2.0f;
            if (x > startPos.x && x + pillW > availMax) {
                x = startPos.x;
                y += rowH + gap;
                lineBottom = y + rowH;
            }
            ImU32 bg, txt;
            KyeBadgeColors(b.category, bg, txt);
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + pillW, y + rowH), bg, rounding);
            dl->AddText(font, fontSize, ImVec2(x + padX, y + padY), txt, label.c_str());
            x += pillW + gap;
            if (x - gap > maxRight) maxRight = x - gap;
        }
        ImGui::Dummy(ImVec2(maxRight - startPos.x, lineBottom - startPos.y));
    }

    static float GetPlayerAlteration() {
        auto settings = Settings::GetSingleton();
        if (settings->requireAlteration == 0) {
            return 100.0f;
        }
        
        if (auto player = RE::PlayerCharacter::GetSingleton()) {
            if (auto avo = player->AsActorValueOwner()) {
                return avo->GetActorValue(RE::ActorValue::kAlteration);
            }
        }
        return 0.0f;
    }
    
    // Progressive reveal thresholds based on player Alteration skill
    static constexpr float TIER_BASIC = 0.0f;
    static constexpr float TIER_STATS = 15.0f;
    static constexpr float TIER_TRAITS = 25.0f;
    static constexpr float TIER_RESISTS = 35.0f;
    static constexpr float TIER_SOCIAL = 50.0f;
    static constexpr float TIER_GOLD = 60.0f;

    struct CardFrame {
        RE::Actor* actor;
        Settings* settings;
        RE::ActorValueOwner* avo;
        const ActorStats& stats;
        float scale;
        float playerAlt;
        float contentWidth;
        bool textureBackground;
    };

    static void DrainMagickaWhileOpen(const Settings& settings) {
        if (settings.requireAlteration != 1) return;
            auto now = std::chrono::steady_clock::now();
            auto elapsed = std::chrono::duration<float>(now - s_LastDrainTime).count();
            s_LastDrainTime = now;
            
            if (auto player = RE::PlayerCharacter::GetSingleton()) {
                if (auto pAvo = player->AsActorValueOwner()) {
                float drainAmount = settings.magickaDrainPerSecond * elapsed;
                    float currentMagicka = pAvo->GetActorValue(RE::ActorValue::kMagicka);
                    if (currentMagicka > 0) {
                        pAvo->DamageActorValue(RE::ActorValue::kMagicka, drainAmount);
                    }
                }
            }
        }

    static void PlaceCardWindow(const Settings& settings) {
        auto displaySize = ImGui::GetIO().DisplaySize;
        float posX = settings.inspectCardPosX < 0 ? displaySize.x * 0.5f : static_cast<float>(settings.inspectCardPosX);
        float posY = settings.inspectCardPosY < 0 ? displaySize.y * 0.5f : static_cast<float>(settings.inspectCardPosY);
        ImVec2 pivot = (settings.inspectCardPosX < 0 && settings.inspectCardPosY < 0)
                       ? ImVec2(0.5f, 0.5f) : ImVec2(0.0f, 0.0f);
        if (g_InHudRender && settings.icPlacement == kPlacementFollow) {
            ImVec2 target(posX - pivot.x * g_LastCardSize.x, posY - pivot.y * g_LastCardSize.y);
            FollowTopLeft(settings, displaySize, target);
            constexpr float kGlideSpeed = 7.0f;
            const ImVec2 eased(UIAnimation::Follow("ic_follow_x", target.x, kGlideSpeed, kGlideSpeed),
                               UIAnimation::Follow("ic_follow_y", target.y, kGlideSpeed, kGlideSpeed));
            ImGui::SetNextWindowPos(ImVec2(std::round(eased.x), std::round(eased.y)), ImGuiCond_Always);
        } else {
            ImGui::SetNextWindowPos(ImVec2(posX, posY), ImGuiCond_Always, pivot);
        }
        }

    static ID3D11ShaderResourceView* BeginCardWindow(const Settings& settings, float scale) {
        
        ID3D11ShaderResourceView* bgTexture = nullptr;
        if (settings.icUseCustomBackground) {
            bgTexture = BackgroundManager::GetBackground(BackgroundManager::Type::Inspectcard, settings.icBackgroundIndex);
        }
        
        if (bgTexture) {
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
        } else {
            ImGui::PushStyleColor(ImGuiCol_WindowBg, hexToImVec4(settings.inspectCardBgColor, settings.inspectCardBgOpacity));
        }
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, bgTexture ? 0.0f : static_cast<float>(settings.icBgRounding) * scale);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(17 * scale, 12 * scale));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
        
        ImGui::Begin("##InspectCard", nullptr, 
                     ImGuiWindowFlags_NoTitleBar | 
                     ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoScrollbar |
                     ImGuiWindowFlags_AlwaysAutoResize);
        g_LastCardSize = ImGui::GetWindowSize();
        return bgTexture;
    }

    static void EndCardWindow() {
        ImGui::End();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
    }

    static void DrawCardBackground(ID3D11ShaderResourceView* bgTexture) {
        if (!bgTexture) return;
            ImVec2 winPos = ImGui::GetWindowPos();
            ImVec2 winSize = ImGui::GetWindowSize();
            auto drawList = ImGui::GetWindowDrawList();
            drawList->PushClipRect(winPos, ImVec2(winPos.x + winSize.x, winPos.y + winSize.y));
        drawList->AddImage(reinterpret_cast<ImTextureID>(bgTexture), winPos, ImVec2(winPos.x + winSize.x, winPos.y + winSize.y));
            drawList->PopClipRect();
        }

    static void DrawName(const CardFrame& c) {
        const char* rawName = c.actor->GetName();
        std::string nameStr = (rawName && strlen(rawName) > 0) ? rawName : LocalizationManager::Get("Unknown");

        const bool serif = c.settings->icCardLayout == kLayoutCompact;
        ImGui::SetWindowFontScale(c.settings->inspectCardFontScale * c.scale);
        ImGui::PushFont(serif ? FontManager::GetSingleton()->GetDisplayFont() : nullptr,
                        ImGuiRenderer::GetHeadingFontSize() * (serif ? 1.15f : 1.0f));
        ImGui::TextColored(hexToImVec4(c.settings->inspectCardNameColor), "%s", nameStr.c_str());
        ImGui::PopFont();
        ImGui::SetWindowFontScale(c.scale * c.settings->icBodyFontScale);
            }

    static std::string LevelText(RE::Actor* actor) {
        const char* raceName = nullptr;
        if (auto race = actor->GetRace()) raceName = race->GetFullName();
        char text[128];
        if (raceName) snprintf(text, sizeof(text), LocalizationManager::Get("LevelFull").c_str(), actor->GetLevel(), raceName);
        else snprintf(text, sizeof(text), LocalizationManager::Get("LevelShort").c_str(), actor->GetLevel());
        return text;
        }

    static void DrawLevelLine(const CardFrame& c) {
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "%s", LevelText(c.actor).c_str());
    }

    enum class RelationTone { Neutral, Friendly, Hostile };
    struct Relation { const char* key; RelationTone tone; };

    static Relation GetRelation(RE::Actor* actor) {
        constexpr Relation kAcquaintance{ "Acquaintance", RelationTone::Neutral };
            auto player = RE::PlayerCharacter::GetSingleton();
        if (player && actor->IsHostileToActor(player)) return { "Foe", RelationTone::Hostile };

        auto actorBase = actor->GetActorBase();
                auto playerBase = player ? player->GetActorBase() : nullptr;
        if (!actorBase || !playerBase) return kAcquaintance;
                    auto rel = RE::BGSRelationship::GetRelationship(actorBase, playerBase);
        if (!rel) rel = RE::BGSRelationship::GetRelationship(playerBase, actorBase);
        if (!rel) return kAcquaintance;
                        using Level = RE::BGSRelationship::RELATIONSHIP_LEVEL;
                        switch (rel->level.get()) {
            case Level::kLover:       return { "Lover",       RelationTone::Friendly };
            case Level::kAlly:        return { "Ally",        RelationTone::Friendly };
            case Level::kConfidant:   return { "Confidant",   RelationTone::Friendly };
            case Level::kFriend:      return { "Friend",      RelationTone::Friendly };
            case Level::kRival:       return { "Rival",       RelationTone::Hostile };
            case Level::kFoe:         return { "Foe",         RelationTone::Hostile };
            case Level::kEnemy:       return { "Enemy",       RelationTone::Hostile };
            case Level::kArchnemesis: return { "Archnemesis", RelationTone::Hostile };
            default:                  return kAcquaintance;
                        }
                    }

    static Relation StripRelation(RE::Actor* actor, float playerAlt) {
        if (playerAlt < TIER_SOCIAL) return { nullptr, RelationTone::Neutral };
        return actor->IsPlayerTeammate() ? Relation{ "Ally", RelationTone::Friendly } : GetRelation(actor);
                }

    static std::uint32_t ToneColor(RelationTone tone) {
        if (tone == RelationTone::Friendly) return 0xE83C8C46;
        if (tone == RelationTone::Hostile) return 0xE8A8322D;
        return 0xD86E695F;
            }

    std::uint32_t MarkerColor(RE::Actor* actor) {
        const RelationTone tone = actor ? StripRelation(actor, GetPlayerAlteration()).tone : RelationTone::Neutral;
        if (tone == RelationTone::Friendly) return 0xFF8EDC96;
        if (tone == RelationTone::Hostile) return 0xFFF07468;
        return 0xFFE9E2D0;
    }

    static void DrawRelationLine(const CardFrame& c) {
        if (c.playerAlt >= TIER_SOCIAL) {
            ImGui::TextColored(ImVec4(0.6f, 0.8f, 0.6f, 1.0f), "%s", LocalizationManager::Get(GetRelation(c.actor).key).c_str());
        } else {
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "???");
        }
    }

    static void DrawBadges(const CardFrame& c) {
        if (!c.settings->icShowCreatureTypeBadges || c.playerAlt < TIER_TRAITS) return;
        ImGui::SetWindowFontScale(c.scale * c.settings->icBodyFontScale);
        auto badges = InspectCardKYE::GetBadges(c.actor);
            if (!badges.empty()) {
                ImGui::Spacing();
            DrawBadgePills(badges, c.scale, c.contentWidth);
            }
        }

    static void DrawStatBar(const CardFrame& c, const char* iconName, const char* labelKey, const RichStat& stat,
                            uint32_t color, float barWidth, float barHeight, float iconSize) {
        char text[32];
        snprintf(text, sizeof(text), "%.0f / %.0f", stat.current, stat.GetMax());
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, hexToImVec4(color));
        ImGui::ProgressBar(stat.GetPercent(), ImVec2(barWidth, barHeight), "");
        DrawBarValueRight(text);
        DrawBarLabelLeft(LocalizationManager::Get(labelKey).c_str(), text, ImGui::GetItemRectMin().x + 5.0f * c.scale + iconSize, c.scale);
            ImGui::PopStyleColor();
                ImVec2 barMin = ImGui::GetItemRectMin();
                ImVec2 barMax = ImGui::GetItemRectMax();
        if (auto icon = TextureManager::GetPartyIcon(iconName)) {
            ImVec2 iconPos(barMin.x + 5.0f * c.scale, barMin.y + (barHeight - iconSize) * 0.5f);
            ImGui::GetWindowDrawList()->AddImage((ImTextureID)icon, iconPos, ImVec2(iconPos.x + iconSize, iconPos.y + iconSize));
            }

        const uint32_t border = c.settings->inspectCardBarBorderColor;
        if (c.settings->inspectCardBarBorderWidth > 0) {
            ImU32 borderColor = IM_COL32((border >> 16) & 0xFF, (border >> 8) & 0xFF, border & 0xFF, 255);
            ImGui::GetWindowDrawList()->AddRect(barMin, barMax, borderColor, 0.0f, 0, static_cast<float>(c.settings->inspectCardBarBorderWidth));
                }
            }

    static void DrawStatBars(const CardFrame& c) {
        ImGui::SetWindowFontScale(c.scale);
        DrawSectionRule(c.contentWidth);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
        ImGui::SetWindowFontScale(c.scale * c.settings->icBodyFontScale);
        if (c.avo && c.playerAlt >= TIER_STATS) {
            float iconSize = static_cast<float>(c.settings->inspectCardIconSize) * c.scale;
            float barWidth = (static_cast<float>(c.settings->inspectCardBarWidth) + iconSize + ImGui::GetStyle().ItemSpacing.x * c.scale) * c.scale;
            float barHeight = static_cast<float>(c.settings->inspectCardBarHeight) * c.scale;

            DrawStatBar(c, "health", "Stats.Health", c.stats.health, c.settings->inspectCardHealthColor, barWidth, barHeight, iconSize);
            if (c.stats.stamina.GetMax() > 0)
                DrawStatBar(c, "stamina", "Stats.Stamina", c.stats.stamina, c.settings->inspectCardStaminaColor, barWidth, barHeight, iconSize);
            if (c.stats.magicka.GetMax() > 0)
                DrawStatBar(c, "magicka", "Stats.Magicka", c.stats.magicka, c.settings->inspectCardMagickaColor, barWidth, barHeight, iconSize);
        } else if (c.avo) {
            const ImVec4 hidden(0.5f, 0.5f, 0.5f, 1.0f);
            ImGui::TextColored(hidden, "%s: ???", LocalizationManager::Get("Stats.Health").c_str());
            ImGui::TextColored(hidden, "%s: ???", LocalizationManager::Get("Stats.Stamina").c_str());
            ImGui::TextColored(hidden, "%s: ???", LocalizationManager::Get("Stats.Magicka").c_str());

        }
        ImGui::PopStyleVar();
        ImGui::SetWindowFontScale(c.scale);
                }

    static void DrawCombatStats(const CardFrame& c) {
        if (!c.avo) return;
        DrawSectionRule(c.contentWidth);
        ImGui::SetWindowFontScale(c.scale * c.settings->icBodyFontScale);
        float damage = c.stats.totalDamage > 0.0f ? c.stats.totalDamage : c.stats.unarmedDamage;
        DrawCombatStatCards(c.contentWidth, c.scale, c.settings->icBodyFontScale, c.playerAlt >= TIER_STATS, damage, c.stats.armorRating);
    }

    static void DrawResistGrid(const CardFrame& c, bool revealed) {
        const float scale = c.scale;
        const float resistIconSize = static_cast<float>(c.settings->inspectCardResistIconSize) * scale;
            auto drawList = ImGui::GetWindowDrawList();
        const ImU32 hiddenColor = IM_COL32(128, 128, 128, 255);

        struct ResistData { const char* iconName; const char* labelKey; float value; ImU32 color; };
        const ResistData resistData[] = {
            {"fire",    "Resistances.Fire",    c.stats.resistFire,    IM_COL32(255, 100, 50, 255)},
            {"frost",   "Resistances.Frost",   c.stats.resistFrost,   IM_COL32(80, 180, 255, 255)},
            {"magic",   "Resistances.Magic",   c.stats.resistMagic,   IM_COL32(180, 100, 255, 255)},
            {"shock",   "Resistances.Shock",   c.stats.resistShock,   IM_COL32(255, 230, 80, 255)},
            {"disease", "Resistances.Disease", c.stats.resistDisease, IM_COL32(160, 140, 120, 255)},
            {"poison",  "Resistances.Poison",  c.stats.resistPoison,  IM_COL32(100, 220, 100, 255)},
            };
            
            ImVec2 cursorPos = ImGui::GetCursorScreenPos();
            float startX = cursorPos.x + resistIconSize * 0.25f;
            float startY = cursorPos.y + resistIconSize * 0.2f;
        float barWidth = static_cast<float>(c.settings->inspectCardBarWidth) * scale;
            float colGap = barWidth * 0.55f;
            float rowGap = resistIconSize * 1.4f + 8.0f * scale;

        ImFont* font = ImGui::GetFont();
        float fontSize = font->LegacySize * scale * c.settings->icBodyFontScale;
        float circleRadius = resistIconSize * 0.7f;
        float gap = resistIconSize * 0.2f + 10.0f * scale;
            
            for (int i = 0; i < 6; i++) {
            const auto& r = resistData[i];
            float x = startX + (i % 2) * colGap;
            float y = startY + (i / 2) * rowGap;
                ImVec2 center(x + resistIconSize / 2.0f, y + resistIconSize / 2.0f);

                HUDDraw::GlowDiscStyle disc;
            disc.ringThickness = 2.0f * scale;
            ImU32 ringColor = hiddenColor;
            if (revealed) {
                disc.layers   = 2;
                disc.glowStep = 2.0f * scale;
                ringColor = IM_COL32(r.color & 0xFF, (r.color >> 8) & 0xFF, (r.color >> 16) & 0xFF, 200);
            } else {
                disc.layers        = 0;
            }
            HUDDraw::DrawGlowDisc(drawList, center, circleRadius, ringColor, disc);
            if (auto icon = TextureManager::GetPartyIcon(r.iconName))
                drawList->AddImage((ImTextureID)icon, ImVec2(x, y), ImVec2(x + resistIconSize, y + resistIconSize));

            char valText[32];
            if (revealed) snprintf(valText, sizeof(valText), "%.0f%%", r.value);
            else snprintf(valText, sizeof(valText), "???");

                float textX = x + resistIconSize + gap;
                float textY = center.y - fontSize;
            drawList->AddText(font, fontSize, ImVec2(textX, textY), revealed ? r.color : hiddenColor,
                              LocalizationManager::Get(r.labelKey).c_str());
            drawList->AddText(font, fontSize, ImVec2(textX, textY + fontSize),
                              revealed ? IM_COL32(220, 220, 220, 255) : hiddenColor, valText);
            }
            
            ImGui::Dummy(ImVec2(colGap * 2, rowGap * 3));
        }

    static void DrawResistances(const CardFrame& c) {
        DrawSectionRule(c.contentWidth);
        ImGui::SetWindowFontScale(c.scale);
        DrawResistGrid(c, c.avo && c.playerAlt >= TIER_RESISTS);
    }

    static void DrawKyeBreakdown(const CardFrame& c) {
        if (!c.settings->icShowKYEResists || c.playerAlt < TIER_RESISTS || !InspectCardKYE::IsKYE2Loaded())
            return;
        const float scale = c.scale;
        const float cardContentWidth = c.contentWidth;
        auto entries = InspectCardKYE::GetResists(c.actor);

            DrawSectionRule(cardContentWidth);
        ImGui::SetWindowFontScale(scale * c.settings->icBodyFontScale);

            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImFont* font = ImGui::GetFont();
            float fontSize = ImGui::GetFontSize();
            float rowH = fontSize + 8.0f * scale;
            float iconSz = fontSize;
            float iconGap = 8.0f * scale;
            float colGap = 16.0f * scale;
            ImU32 sepCol = IM_COL32(255, 255, 255, 30);
            ImU32 headCol = IM_COL32(220, 220, 220, 200);

            {
                ImVec2 p = ImGui::GetCursorScreenPos();
                if (auto icon = TextureManager::GetPartyIcon("sword"))
                    dl->AddImage((ImTextureID)icon, ImVec2(p.x, p.y), ImVec2(p.x + iconSz, p.y + iconSz));
                dl->AddText(font, fontSize, ImVec2(p.x + iconSz + iconGap, p.y), headCol, LocalizationManager::Get("KnowYourEnemy.Header").c_str());
                ImGui::Dummy(ImVec2(cardContentWidth, rowH));
                ImVec2 lp = ImGui::GetCursorScreenPos();
                HUDDraw::DrawFadeRule(dl, lp.x, lp.x + cardContentWidth, lp.y, sepCol);
                ImGui::Spacing();
            }

            using Tier = InspectCardKYE::ResistTier;
            auto joinTier = [&](Tier t) {
                std::string s;
                for (const auto& e : entries) {
                    if (e.tier != t) continue;
                    if (!s.empty()) s += ", ";
                    s += LocalizationManager::Get("KnowYourEnemy." + e.label);
                }
                if (!s.empty()) s += ".";
                return s;
            };

            std::string lblWeak   = LocalizationManager::Get("KnowYourEnemy.WeakTo");
            std::string lblRes    = LocalizationManager::Get("KnowYourEnemy.ResistantTo");
            std::string lblHighRes = LocalizationManager::Get("KnowYourEnemy.HighlyResistantTo");

            struct Row { const char* icon; const char* label; ImVec4 col; std::string value; };
            Row rows[] = {
                {"weapon",    lblWeak.c_str(),    ImVec4(1.0f, 0.45f, 0.40f, 1.0f), joinTier(Tier::Weak)},
                {"resistant", lblRes.c_str(),     ImVec4(0.55f, 0.80f, 1.0f, 1.0f), joinTier(Tier::Resistant)},
                {"block",     lblHighRes.c_str(), ImVec4(0.50f, 0.90f, 0.65f, 1.0f), joinTier(Tier::HighlyResistant)},
            };

            float labelColW = 0.0f;
            for (auto& r : rows) {
                float w = iconSz + iconGap + font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, r.label).x;
                if (w > labelColW) labelColW = w;
            }
            float valueColX = labelColW + colGap;
            float valueWrap = cardContentWidth - valueColX;
            if (valueWrap < fontSize) valueWrap = fontSize;

            bool anyRow = false;
            for (auto& r : rows) {
                if (r.value.empty()) continue;
                anyRow = true;

                ImVec2 rowStart = ImGui::GetCursorScreenPos();

                float iconY = rowStart.y + (rowH - iconSz) * 0.5f;
                if (auto icon = TextureManager::GetPartyIcon(r.icon))
                    dl->AddImage((ImTextureID)icon, ImVec2(rowStart.x, iconY), ImVec2(rowStart.x + iconSz, iconY + iconSz));
                float labelY = rowStart.y + (rowH - fontSize) * 0.5f;
                dl->AddText(font, fontSize, ImVec2(rowStart.x + iconSz + iconGap, labelY),
                            ImGui::ColorConvertFloat4ToU32(r.col), r.label);

                ImGui::SetCursorScreenPos(ImVec2(rowStart.x + valueColX, labelY));
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + valueWrap);
                ImGui::TextUnformatted(r.value.c_str());
                ImGui::PopTextWrapPos();

                float usedBottom = ImGui::GetItemRectMax().y + (rowH - fontSize) * 0.5f;
                float rowBottom = (rowStart.y + rowH > usedBottom) ? rowStart.y + rowH : usedBottom;
                ImGui::SetCursorScreenPos(ImVec2(rowStart.x, rowBottom));

                HUDDraw::DrawFadeRule(dl, rowStart.x, rowStart.x + cardContentWidth, rowBottom, sepCol);
                ImGui::Spacing();
            }

            if (!anyRow) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7f, 0.7f, 0.7f, 1.0f));
            ImGui::TextUnformatted(LocalizationManager::Get("KnowYourEnemy.NoNotableResistances").c_str());
                ImGui::PopStyleColor();
            }

            ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));

            ImGui::SetWindowFontScale(scale);
        }

    static std::string Upper(std::string text) {
        for (auto& ch : text) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        return text;
    }

    static void DrawShadowText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 color, const char* text) {
        dl->AddText(font, size, ImVec2(pos.x + 1.0f, pos.y + 1.0f), IM_COL32(0, 0, 0, 200), text);
        dl->AddText(font, size, pos, color, text);
    }

    static void DrawRelationStrip(const CardFrame& c) {
        ImGui::SetWindowFontScale(c.scale * c.settings->icBodyFontScale);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImFont* font = ImGui::GetFont();
        const float fontSize = ImGui::GetFontSize();
        const float iconSz = fontSize * 1.35f;
        const float h = iconSz + 8.0f * c.scale;
        const float w = c.contentWidth;
        const ImVec2 content = ImGui::GetCursorScreenPos();
        const ImVec2 win = ImGui::GetWindowPos();
        const ImVec2 pad = ImGui::GetStyle().WindowPadding;
        const bool flush = !c.textureBackground;
        const ImVec2 bandMin = flush ? win : content;
        const ImVec2 bandMax = flush ? ImVec2(win.x + w + pad.x * 2.0f, win.y + h) : ImVec2(content.x + w, content.y + h);
        const ImVec2 p(content.x, bandMin.y);
        const float labelX = flush ? p.x : p.x + 8.0f * c.scale;

        const Relation rel = StripRelation(c.actor, c.playerAlt);
        const std::uint32_t band = ToneColor(rel.tone);

        dl->PushClipRect(bandMin, bandMax, false);
        const float corner = ImGui::GetStyle().WindowRounding;
        if (corner > 0.0f) {
            const ImU32 solid = IM_COL32((band >> 16) & 0xFF, (band >> 8) & 0xFF, band & 0xFF, band >> 24);
            dl->AddRectFilled(bandMin, ImVec2(bandMin.x + corner + 1.0f, bandMax.y), solid, corner, ImDrawFlags_RoundCornersTopLeft);
        }
        HUDDraw::DrawStrip(dl, ImVec2(bandMin.x + corner, bandMin.y), bandMax, HUDDraw::StripStyle_Fade, band, true);

        const std::string label = rel.key ? Upper(LocalizationManager::Get(rel.key)) : std::string("???");
        const float textY = p.y + (h - fontSize) * 0.5f;
        const float iconY = p.y + (h - iconSz) * 0.5f;
        DrawShadowText(dl, font, fontSize, ImVec2(labelX, textY), IM_COL32(255, 255, 255, 255), label.c_str());

        if (c.avo) {
            const bool revealed = c.playerAlt >= TIER_STATS;
            const float damage = c.stats.totalDamage > 0.0f ? c.stats.totalDamage : c.stats.unarmedDamage;
            struct Stat { const char* icon; float value; };
            const Stat stats[2] = { { "armor", c.stats.armorRating }, { "weapon", damage } };
            const ImU32 tint = revealed ? IM_COL32(235, 235, 235, 255) : IM_COL32(128, 128, 128, 255);
            float x = p.x + w - 6.0f * c.scale;
            for (const auto& stat : stats) {
                char text[16];
                if (revealed) snprintf(text, sizeof(text), "%.0f", (std::max)(stat.value, 0.0f));
                else snprintf(text, sizeof(text), "?");
                x -= font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text).x;
                DrawShadowText(dl, font, fontSize, ImVec2(x, textY), tint, text);
                x -= iconSz + 3.0f * c.scale;
                if (auto icon = TextureManager::GetPartyIcon(stat.icon))
                    dl->AddImage((ImTextureID)icon, ImVec2(x, iconY), ImVec2(x + iconSz, iconY + iconSz), ImVec2(0, 0), ImVec2(1, 1), tint);
                x -= 12.0f * c.scale;
            }
        }
        dl->PopClipRect();

        ImGui::SetCursorScreenPos(ImVec2(content.x, bandMax.y + 4.0f * c.scale));
        ImGui::Dummy(ImVec2(w, 0.0f));
    }

    static void DrawLevelAndTraits(const CardFrame& c) {
        std::string line = LevelText(c.actor);
        if (c.settings->icShowCreatureTypeBadges && c.playerAlt >= TIER_TRAITS) {
            for (const auto& badge : InspectCardKYE::GetBadges(c.actor))
                line += "  \xC2\xB7  " + LocalizationManager::Get("KnowYourEnemy." + badge.text);
        }
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7f, 0.7f, 0.7f, 1.0f));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + c.contentWidth);
        ImGui::TextUnformatted(line.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }

    static void DrawSlimBars(const CardFrame& c) {
        ImGui::Spacing();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImFont* font = ImGui::GetFont();
        const float s = c.scale;
        const float w = c.contentWidth;
        const float hpH = 14.0f * s;
        const float thinH = 4.0f * s;
        const float rowGap = 3.0f * s;
        const float colGap = 6.0f * s;
        const bool known = c.avo && c.playerAlt >= TIER_STATS;
        const ImVec2 p = ImGui::GetCursorScreenPos();

        auto bar = [&](ImVec2 a, ImVec2 b, const RichStat& stat, std::uint32_t rgb) {
            dl->AddRectFilled(a, b, IM_COL32(0, 0, 0, 150));
            const float pct = stat.GetPercent();
            if (known && pct > 0.0f)
                dl->AddRectFilled(a, ImVec2(a.x + (b.x - a.x) * pct, b.y), ImGui::ColorConvertFloat4ToU32(hexToImVec4(rgb)));
        };

        bar(p, ImVec2(p.x + w, p.y + hpH), c.stats.health, c.settings->inspectCardHealthColor);
        char hpText[32];
        if (known) snprintf(hpText, sizeof(hpText), "%.0f / %.0f", c.stats.health.current, c.stats.health.GetMax());
        else snprintf(hpText, sizeof(hpText), "???");
        const float textSize = hpH - 2.0f * s;
        const float textW = font->CalcTextSizeA(textSize, FLT_MAX, 0.0f, hpText).x;
        DrawShadowText(dl, font, textSize, ImVec2(p.x + w - textW - 4.0f * s, p.y + (hpH - textSize) * 0.5f),
                       IM_COL32(255, 255, 255, 255), hpText);

        struct Pool { const RichStat* stat; std::uint32_t rgb; };
        std::vector<Pool> pools;
        if (!known || c.stats.stamina.GetMax() > 0) pools.push_back({ &c.stats.stamina, static_cast<std::uint32_t>(c.settings->inspectCardStaminaColor) });
        if (!known || c.stats.magicka.GetMax() > 0) pools.push_back({ &c.stats.magicka, static_cast<std::uint32_t>(c.settings->inspectCardMagickaColor) });
        if (pools.empty()) {
            ImGui::Dummy(ImVec2(w, hpH));
            return;
        }
        float total = 0.0f;
        for (const auto& pool : pools) total += known ? pool.stat->GetMax() : 1.0f;
        const float y = p.y + hpH + rowGap;
        const float barSpace = w - colGap * (pools.size() - 1);
        float x = p.x;
        for (const auto& pool : pools) {
            const float share = (known ? pool.stat->GetMax() : 1.0f) / total;
            const float barW = barSpace * share;
            bar(ImVec2(x, y), ImVec2(x + barW, y + thinH), *pool.stat, pool.rgb);
            x += barW + colGap;
        }
        ImGui::Dummy(ImVec2(w, hpH + rowGap + thinH));
    }

    static float DrawWeakColumn(ImVec2 origin, float width, const std::vector<VerdictIcon>& icons, float scale, float iconSize) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImFont* font = ImGui::GetFont();
        const float fontSize = ImGui::GetFontSize();
        const float pctSize = fontSize * 0.85f;
        float y = origin.y;
        const float rowGap = 4.0f * scale;
        for (const auto& icon : icons) {
            const float textH = fontSize + (icon.hasPercent ? pctSize : 0.0f);
            const float rowH = (std::max)(iconSize, textH) + 6.0f * scale;
            HUDDraw::DrawStrip(dl, ImVec2(origin.x, y), ImVec2(origin.x + width, y + rowH), HUDDraw::StripStyle_Fade, 0x90A0302A, true);

            const float iconX = origin.x + 4.0f * scale;
            const float iconY = y + (rowH - iconSize) * 0.5f;
            if (auto* tex = TextureManager::GetPartyIcon(icon.icon))
                dl->AddImage((ImTextureID)tex, ImVec2(iconX, iconY), ImVec2(iconX + iconSize, iconY + iconSize), ImVec2(0, 0), ImVec2(1, 1), icon.color);

            const float textX = iconX + iconSize + 6.0f * scale;
            const float textY = y + (rowH - textH) * 0.5f;
            DrawShadowText(dl, font, fontSize, ImVec2(textX, textY), IM_COL32(235, 235, 235, 255), icon.name.c_str());
            if (icon.hasPercent) {
                char pct[16];
                snprintf(pct, sizeof(pct), "%.0f%%", icon.percent);
                DrawShadowText(dl, font, pctSize, ImVec2(textX, textY + fontSize), IM_COL32(255, 125, 105, 255), pct);
            }
            y += rowH + rowGap;
        }
        return y - rowGap - origin.y;
    }

    static float DrawResistBand(ImVec2 origin, float width, const std::vector<VerdictIcon>& icons,
                                float scale, float iconSize) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImFont* font = ImGui::GetFont();
        const float fontSize = ImGui::GetFontSize();
        const float subSize = fontSize * 0.72f;
        const float pad = 4.0f * scale;
        const float gapX = (std::max)(7.0f * scale, iconSize * 0.3f);
        const float gapY = (std::max)(6.0f * scale, iconSize * 0.35f);
        const float innerW = width - pad * 2.0f;

        struct Cell { std::string pct; std::string name; float w; int lines; int row; };
        std::vector<Cell> cells;
        for (const auto& icon : icons) {
            Cell cell{};
            if (icon.hasPercent) cell.pct = std::to_string(static_cast<int>(std::lround(icon.percent))) + "%";
            cell.name = icon.name;
            cell.w = (std::max)({ iconSize, font->CalcTextSizeA(subSize, FLT_MAX, 0.0f, cell.pct.c_str()).x,
                                  font->CalcTextSizeA(subSize, FLT_MAX, 0.0f, cell.name.c_str()).x });
            cell.lines = static_cast<int>(!cell.pct.empty()) + static_cast<int>(!cell.name.empty());
            cells.push_back(std::move(cell));
        }

        std::vector<float> rowX;
        std::vector<int> rowLines{ 0 };
        float x = 0.0f;
        for (auto& cell : cells) {
            if (x > 0.0f && x + cell.w > innerW) {
                x = 0.0f;
                rowLines.push_back(0);
            }
            cell.row = static_cast<int>(rowLines.size()) - 1;
            rowLines.back() = (std::max)(rowLines.back(), cell.lines);
            rowX.push_back(x);
            x += cell.w + gapX;
        }
        auto rowHeight = [&](int lines) { return iconSize + (lines > 0 ? 1.0f * scale + lines * subSize : 0.0f); };
        std::vector<float> rowTop;
        float y = origin.y + pad;
        for (int lines : rowLines) {
            rowTop.push_back(y);
            y += rowHeight(lines) + gapY;
        }
        const float height = y - gapY + pad - origin.y;

        for (size_t i = 0; i < cells.size(); ++i) {
            const auto& cell = cells[i];
            const float cellX = origin.x + pad + rowX[i];
            const float cellY = rowTop[cell.row];
            const float iconX = cellX + (cell.w - iconSize) * 0.5f;
            if (auto* tex = TextureManager::GetPartyIcon(icons[i].icon))
                dl->AddImage((ImTextureID)tex, ImVec2(iconX, cellY), ImVec2(iconX + iconSize, cellY + iconSize), ImVec2(0, 0), ImVec2(1, 1), icons[i].color);
            float textY = cellY + iconSize + 1.0f * scale;
            for (const std::string* line : { &cell.pct, &cell.name }) {
                if (line->empty()) continue;
                const float lineW = font->CalcTextSizeA(subSize, FLT_MAX, 0.0f, line->c_str()).x;
                const ImU32 pctCol = icons[i].high ? IM_COL32(240, 205, 110, 255) : IM_COL32(220, 225, 230, 255);
                const ImU32 col = line == &cell.pct ? pctCol : IM_COL32(170, 170, 170, 230);
                DrawShadowText(dl, font, subSize, ImVec2(cellX + (cell.w - lineW) * 0.5f, textY), col, line->c_str());
                textY += subSize;
            }
        }
        return height;
    }

    static ImU32 PackArgb(std::uint32_t argb) {
        return IM_COL32((argb >> 16) & 0xFF, (argb >> 8) & 0xFF, argb & 0xFF, argb >> 24);
    }

    static void DrawPanelFrame(ImDrawList* dl, ImVec2 min, ImVec2 max, float headerH, std::uint32_t tint,
                               const char* iconName, const std::string& title, ImU32 titleColor, float s) {
        const float rounding = 3.0f * s;
        dl->AddRectFilled(min, max, IM_COL32(8, 8, 10, 120), rounding);
        const ImU32 header = PackArgb(tint);
        const ImU32 headerFade = PackArgb((tint & 0x00FFFFFF) | 0x30000000);
        dl->AddRectFilledMultiColor(ImVec2(min.x + 1.0f, min.y + 1.0f), ImVec2(max.x - 1.0f, min.y + headerH), header, headerFade, headerFade, header);
        dl->AddLine(ImVec2(min.x + 1.0f, min.y + headerH), ImVec2(max.x - 1.0f, min.y + headerH), PackArgb((tint & 0x00FFFFFF) | 0x90000000));
        dl->AddRect(min, max, PackArgb((tint & 0x00FFFFFF) | 0x70000000), rounding, 0, 1.0f);

        ImFont* font = ImGui::GetFont();
        const float fontSize = ImGui::GetFontSize();
        const float iconSz = fontSize * 0.95f;
        const float textX = min.x + 6.0f * s + iconSz + 5.0f * s;
        const float iconY = min.y + (headerH - iconSz) * 0.5f;
        if (auto* tex = TextureManager::GetPartyIcon(iconName))
            dl->AddImage((ImTextureID)tex, ImVec2(min.x + 6.0f * s, iconY), ImVec2(min.x + 6.0f * s + iconSz, iconY + iconSz),
                         ImVec2(0, 0), ImVec2(1, 1), titleColor);
        DrawShadowText(dl, font, fontSize, ImVec2(textX, min.y + (headerH - fontSize) * 0.5f), titleColor, Upper(title).c_str());
    }

    static float EmptyMarkHeight(float s) {
        return ImGui::GetFontSize() + 2.0f * (10.0f * s + 4.0f * s);
    }

    static void DrawEmptyMark(ImDrawList* dl, ImVec2 bodyMin, ImVec2 bodyMax, ImU32 barColor, float s) {
        ImFont* font = ImGui::GetFont();
        const float fontSize = ImGui::GetFontSize();
        const std::string none = Upper(LocalizationManager::Get("KnowYourEnemy.Nothing"));
        const float textW = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, none.c_str()).x;
        const float barLen = 10.0f * s;
        const float gap = 4.0f * s;
        const float cx = (bodyMin.x + bodyMax.x) * 0.5f;
        const float textY = (bodyMin.y + bodyMax.y - fontSize) * 0.5f;
        const ImU32 clear = barColor & ~IM_COL32_A_MASK;
        const float half = 0.75f * s;
        dl->AddRectFilledMultiColor(ImVec2(cx - half, textY - gap - barLen), ImVec2(cx + half, textY - gap), clear, clear, barColor, barColor);
        dl->AddRectFilledMultiColor(ImVec2(cx - half, textY + fontSize + gap), ImVec2(cx + half, textY + fontSize + gap + barLen), barColor, barColor, clear, clear);
        DrawShadowText(dl, font, fontSize, ImVec2(cx - textW * 0.5f, textY), IM_COL32(200, 195, 180, 230), none.c_str());
    }

    static void DrawResistSplit(const CardFrame& c) {
        ImGui::Dummy(ImVec2(0.0f, 4.0f * c.scale));
        ImGui::SetWindowFontScale(c.scale * c.settings->icBodyFontScale);
        const float s = c.scale;
        const float iconSize = static_cast<float>(c.settings->inspectCardResistIconSize) * s * 0.75f;
        if (!c.avo || c.playerAlt < TIER_RESISTS) {
            DrawUnknownResists(s, iconSize);
            ImGui::SetWindowFontScale(s);
            return;
        }

        const bool withKye = c.settings->icShowKYEResists && InspectCardKYE::IsKYE2Loaded();
        const VerdictRows rows = CollectVerdicts(c.actor, c.stats, withKye);

        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float fontSize = ImGui::GetFontSize();
        const float colGap = 8.0f * s;
        const float pad = 6.0f * s;
        const float headerH = fontSize + 8.0f * s;
        const float leftW = (c.contentWidth - colGap) * 0.42f;
        const float rightW = c.contentWidth - leftW - colGap;
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float rightX = origin.x + leftW + colGap;
        const float bodyY = origin.y + headerH + pad;

        const ImU32 weakColor = IM_COL32(255, 160, 130, 255);
        const ImU32 resistColor = IM_COL32(165, 205, 255, 255);

        dl->ChannelsSplit(2);
        dl->ChannelsSetCurrent(1);
        const float leftH = rows.weak.empty()
            ? EmptyMarkHeight(s)
            : DrawWeakColumn(ImVec2(origin.x + pad, bodyY), leftW - pad * 2.0f, rows.weak, s, iconSize);
        const float rightH = rows.resists.empty()
            ? EmptyMarkHeight(s)
            : DrawResistBand(ImVec2(rightX + pad - 4.0f * s, bodyY - 4.0f * s), rightW - pad * 2.0f + 8.0f * s, rows.resists,
                             s, iconSize) - 8.0f * s;

        const float bottom = bodyY + (std::max)(leftH, rightH) + pad;
        const float bodyTop = origin.y + headerH;
        if (rows.weak.empty())
            DrawEmptyMark(dl, ImVec2(origin.x, bodyTop), ImVec2(origin.x + leftW, bottom), (weakColor & ~IM_COL32_A_MASK) | IM_COL32(0, 0, 0, 150), s);
        if (rows.resists.empty())
            DrawEmptyMark(dl, ImVec2(rightX, bodyTop), ImVec2(rightX + rightW, bottom), (resistColor & ~IM_COL32_A_MASK) | IM_COL32(0, 0, 0, 150), s);
        dl->ChannelsSetCurrent(0);
        DrawPanelFrame(dl, origin, ImVec2(origin.x + leftW, bottom), headerH, 0xC0702A22, "icweak",
                       LocalizationManager::Get("KnowYourEnemy.WeakTo"), weakColor, s);
        DrawPanelFrame(dl, ImVec2(rightX, origin.y), ImVec2(rightX + rightW, bottom), headerH, 0xC02A4A70, "icresist",
                       LocalizationManager::Get("KnowYourEnemy.Resists"), resistColor, s);
        dl->ChannelsMerge();

        ImGui::Dummy(ImVec2(c.contentWidth, bottom - origin.y + 4.0f * s));
        ImGui::SetWindowFontScale(s);
    }

    static void DrawGoldFooter(const CardFrame& c) {
        InspectCardGold::Gold gold;
        if (!c.settings->icShowGold || c.playerAlt < TIER_GOLD || !CachedGold(c.actor, gold)) return;

        ImGui::SetWindowFontScale(c.scale * c.settings->icBodyFontScale);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImFont* font = ImGui::GetFont();
        const float fontSize = ImGui::GetFontSize();
        const float iconSz = fontSize * 1.2f;
        const float h = iconSz + 8.0f * c.scale;
        const float w = c.contentWidth;
        ImGui::Dummy(ImVec2(0.0f, 2.0f * c.scale));
        const ImVec2 content = ImGui::GetCursorScreenPos();
        const ImVec2 win = ImGui::GetWindowPos();
        const ImVec2 pad = ImGui::GetStyle().WindowPadding;
        const bool flush = !c.textureBackground;
        const ImVec2 bandMin = flush ? ImVec2(win.x, content.y) : content;
        const ImVec2 bandMax = flush ? ImVec2(win.x + w + pad.x * 2.0f, content.y + h + pad.y) : ImVec2(content.x + w, content.y + h);
        const float textX = flush ? content.x : content.x + 8.0f * c.scale;
        const float midY = (bandMin.y + bandMax.y) * 0.5f;
        const std::uint32_t band = 0xD86A5426;

        dl->PushClipRect(bandMin, bandMax, false);
        const float corner = ImGui::GetStyle().WindowRounding;
        if (flush && corner > 0.0f) {
            dl->AddRectFilled(bandMin, ImVec2(bandMin.x + corner + 1.0f, bandMax.y), PackArgb(band), corner, ImDrawFlags_RoundCornersBottomLeft);
        }
        const float fadeFrom = flush ? bandMin.x + corner : bandMin.x;
        HUDDraw::DrawStrip(dl, ImVec2(fadeFrom, bandMin.y), bandMax, HUDDraw::StripStyle_Fade, band, true);

        float x = textX;
        if (auto* coin = TextureManager::GetPartyIcon("gold"))
            dl->AddImage((ImTextureID)coin, ImVec2(x, midY - iconSz * 0.5f), ImVec2(x + iconSz, midY + iconSz * 0.5f));
        x += iconSz + 4.0f * c.scale;

        auto drawPart = [&](const std::string& text, ImU32 color) {
            DrawShadowText(dl, font, fontSize, ImVec2(x, midY - fontSize * 0.5f), color, text.c_str());
            x += font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.c_str()).x;
        };
        const ImU32 goldText = IM_COL32(245, 215, 130, 255);
        const ImU32 dimText = IM_COL32(200, 185, 150, 230);
        drawPart(std::to_string(gold.carried), goldText);
        if (gold.hasPurse) {
            drawPart("  \xC2\xB7  " + LocalizationManager::Get("InspectCard.Purse") + " ", dimText);
            drawPart(std::to_string(gold.purse), goldText);
        }
        if (gold.hasLoot) {
            drawPart("  \xC2\xB7  " + LocalizationManager::Get("InspectCard.Loot") + " ", dimText);
            drawPart(std::to_string(gold.lootMin) + " - " + std::to_string(gold.lootMax), goldText);
        }
        dl->PopClipRect();

        ImGui::Dummy(ImVec2(w, h));
        ImGui::SetWindowFontScale(c.scale);
    }

    void RenderContent() {
        if (!g_Visible || !g_TargetActor) return;
        if (!g_TargetActor->Is3DLoaded()) return;

        auto settings = Settings::GetSingleton();
        const float scale = settings->inspectCardScale;
        auto targetStats = GetActorStats(g_TargetActor);  if (PerfStats::g_Enabled) ++PerfStats::g_Current.icStatQueries;

        constexpr float kCompactIconRoom = 16.0f;
        const float iconRoom = settings->icCardLayout == kLayoutCompact ? kCompactIconRoom : static_cast<float>(settings->inspectCardIconSize);
        const float contentWidth = (static_cast<float>(settings->inspectCardBarWidth) +
            iconRoom * scale +
            ImGui::GetStyle().ItemSpacing.x * scale) * scale;

        DrainMagickaWhileOpen(*settings);
        PlaceCardWindow(*settings);
        ID3D11ShaderResourceView* bgTexture = BeginCardWindow(*settings, scale);
        DrawCardBackground(bgTexture);
        const CardFrame card{ g_TargetActor, settings, g_TargetActor->AsActorValueOwner(), targetStats,
                              scale, GetPlayerAlteration(), contentWidth, bgTexture != nullptr };

        if (settings->icCardLayout == kLayoutCompact) {
            DrawRelationStrip(card);
            DrawName(card);
            DrawLevelAndTraits(card);
            DrawSlimBars(card);
            DrawResistSplit(card);
            DrawGoldFooter(card);
        } else {
            DrawName(card);
            DrawLevelLine(card);
            DrawRelationLine(card);
            DrawBadges(card);
            DrawStatBars(card);
            DrawCombatStats(card);
            DrawResistances(card);
            DrawKyeBreakdown(card);
        }

        EndCardWindow();
    }
    
    void Render() {
        if (!g_Visible || !g_TargetActor) return;

        if (!g_TargetActor->Is3DLoaded()) {
            Hide();
            return;
        }

        if (PlayerStatus::GetTransformState() != PlayerStatus::TransformState::None) {
            Hide();
            return;
        }
        
        PerfStats::BeginICFrame();
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();

        auto& io = ImGui::GetIO();
        io.MouseDrawCursor = false;

        ImGui::NewFrame();

        g_InHudRender = true;

        RenderContent();
        g_InHudRender = false;

        ImGui::EndFrame();
        PerfStats::EndICFrame();
        ImGui::Render();
        ImGuiRenderer::RenderToBoundTarget(ImGui::GetDrawData());
    }
}
