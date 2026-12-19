#include "../../includes/Utils/StaticPortrait.h"
#include "../../includes/ImGui/EnemyTargetSettings.h"
#include "../../includes/ImGui/FollowerHUD.h"
#include "../../includes/HorseRegistry.h"
#include "../../includes/ImGui/PartySheetV2.h"
#include "../../includes/ImGui/PartySheetV2Camera.h"
#include "../../includes/Utils/EnemyList.h"
#include "../../includes/Utils/PhantasmStills.h"
#include "../../includes/MenuUtils.h"
#include "../../includes/PlayerStatus.h"
#include "../../includes/Settings.h"

#include <SKSE/SKSE.h>
#include <DirectXTex.h>
#include <imgui.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <numbers>
#include <cctype>
#include <cstddef>
#include <cstring>
#include <string_view>
#include <filesystem>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <Windows.h>

namespace logger = SKSE::log;

namespace StaticPortrait {

    namespace {
        using Clock = std::chrono::steady_clock;

        constexpr auto  kTickInterval   = std::chrono::milliseconds(250);
        constexpr float kMaxFacingDeg   = 40.0f;
        constexpr float kMaxTalkFacingDeg = 70.0f;
        constexpr float kMaxDistance    = 1500.0f;
        constexpr float kMinCropPx      = 160.0f;
        constexpr float kSteadyFraction = 0.08f;
        constexpr float kHeadUp         = 4.0f;
        constexpr float kHeadSpan       = 14.0f;
        constexpr float kHeadSideScale  = 3.0f;
        constexpr float kBodyCenter     = 0.6f;
        constexpr float kBodySideScale  = 1.1f;
        constexpr float kCreatureHeadScale = 0.55f;
        constexpr float kCreatureHeadMaxHeight = 120.0f;
        constexpr float kMargin         = 1.10f;
        constexpr float kCompassZone    = 0.10f;
        constexpr float kBarsZone       = 0.15f;
        constexpr int   kOutputPx       = 512;
        constexpr std::size_t kCacheCap = 48;
        constexpr float kJpegQuality    = 0.92f;
        constexpr float kGradeContrast   = 0.08f;
        constexpr float kGradeSaturation = 0.18f;
        constexpr float kGradeMidLift    = 0.12f;

        constexpr const char* kAutoFolder = "Data\\Interface\\PartySheet\\Portraits\\Auto\\";

        struct Request {
            std::string   key;
            D3D11_BOX     box{};
            bool          save = false;
            std::uint32_t generation = 0;
        };
        struct Entry {
            ID3D11ShaderResourceView* srv = nullptr;
            std::uint64_t lastUsed = 0;
        };

        std::mutex s_requestLock;
        std::optional<Request> s_request;

        std::mutex s_cacheLock;
        std::unordered_map<std::string, Entry> s_cache;
        std::unordered_set<std::string> s_retake;
        std::atomic<std::uint64_t> s_useClock{ 0 };

        std::unordered_map<std::string, ImVec2> s_lastCenter;
        std::unordered_map<std::string, bool> s_onDisk;
        bool s_seedOnly = true;
        bool s_preUIHooked = false;
        std::string s_talkShotKey;
        Clock::time_point s_lastTick{};

        ID3D11Texture2D* s_staging = nullptr;
        Request s_stagingFor;

        constexpr auto kShotTimeout = std::chrono::seconds(4);
        bool s_shotActive = false;
        std::string s_shotKey;
        Clock::time_point s_shotStart{};

        std::atomic_bool s_taskQueued{ false };
        std::atomic_bool s_disabled{ false };
        std::atomic<std::uint32_t> s_backW{ 0 }, s_backH{ 0 };
        std::atomic<DXGI_FORMAT> s_backFormat{ DXGI_FORMAT_UNKNOWN };
        std::atomic<std::uint32_t> s_generation{ 0 };

        std::wstring Widen(const std::string& a_utf8)
        {
            if (a_utf8.empty()) return {};
            const int len = MultiByteToWideChar(CP_UTF8, 0, a_utf8.c_str(), -1, nullptr, 0);
            if (len <= 0) return {};
            std::wstring wide(static_cast<std::size_t>(len - 1), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, a_utf8.c_str(), -1, wide.data(), len);
            return wide;
        }

        std::filesystem::path AutoPath(const std::string& a_key, const char* a_ext)
        {
            return std::filesystem::path(Widen(std::string(kAutoFolder) + a_key + a_ext));
        }

        bool IsAscii(const std::string& a_text)
        {
            for (const unsigned char c : a_text)
                if (c >= 0x80) return false;
            return true;
        }

        std::string SafeFileName(std::string a_text)
        {
            for (auto& c : a_text) {
                if (std::strchr("<>:\"/\\|?*", c) || static_cast<unsigned char>(c) < 0x20) c = '_';
            }
            return a_text;
        }

        std::uint32_t Fnv1a(const std::string& a_text)
        {
            std::uint32_t hash = 2166136261u;
            for (const unsigned char c : a_text) {
                hash ^= c;
                hash *= 16777619u;
            }
            return hash;
        }

        bool IsRefKey(const std::string& a_key) { return a_key.starts_with("ref-"); }

        bool HasAutoFile(const std::string& a_key)
        {
            if (IsRefKey(a_key)) return false;
            if (auto it = s_onDisk.find(a_key); it != s_onDisk.end()) return it->second;
            std::error_code ec;
            const bool found = std::filesystem::exists(AutoPath(a_key, ".png"), ec) ||
                               std::filesystem::exists(AutoPath(a_key, ".jpg"), ec);
            s_onDisk[a_key] = found;
            return found;
        }

        bool HasCapture(const std::string& a_key)
        {
            std::lock_guard lk(s_cacheLock);
            return s_cache.contains(a_key);
        }

        bool Project(const RE::NiPoint3& a_world, float a_w, float a_h, ImVec2& a_px)
        {
            auto* camera = RE::Main::WorldRootCamera();
            if (!camera) return false;
            float x = 0.0f, y = 0.0f, depth = 0.0f;
            if (!RE::NiCamera::WorldPtToScreenPt3(camera->GetRuntimeData().worldToCam, camera->GetRuntimeData2().port,
                                                  a_world, x, y, depth, 1e-5f))
                return false;
            if (depth <= 0.0f) return false;
            a_px = ImVec2(x * a_w, (1.0f - y) * a_h);
            return true;
        }

        float PixelDistance(const ImVec2& a, const ImVec2& b)
        {
            return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
        }

        bool ContainsNoCase(std::string_view a_text, std::string_view a_part)
        {
            return std::search(a_text.begin(), a_text.end(), a_part.begin(), a_part.end(),
                               [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); })
                   != a_text.end();
        }

        RE::NiAVObject* FindCreatureHead(RE::NiAVObject* a_object, int a_depth = 0)
        {
            if (!a_object || a_depth > 64) return nullptr;
            const std::string_view name = a_object->name.c_str();
            const bool headName = ContainsNoCase(name, "head") || ContainsNoCase(name, "scull") || ContainsNoCase(name, "skull");
            if (headName && !ContainsNoCase(name, "track") && !ContainsNoCase(name, "look") &&
                !ContainsNoCase(name, "magic"))
                return a_object;
            auto* node = a_object->AsNode();
            if (!node) return nullptr;
            for (auto& child : node->GetChildren()) {
                if (auto* found = FindCreatureHead(child.get(), a_depth + 1)) return found;
            }
            return nullptr;
        }

        bool CropFor(RE::Actor* a_actor, float a_w, float a_h, RE::NiPoint3& a_focus, ImVec2& a_center, float& a_side)
        {
            auto* root = a_actor->Get3D();
            if (!root) return false;
            static const RE::BSFixedString kHeadNode("NPC Head [Head]");
            if (auto* head = root->GetObjectByName(kHeadNode)) {
                a_focus = head->world.translate;
                a_focus.z += kHeadUp;
                ImVec2 top, bottom;
                RE::NiPoint3 above = head->world.translate;
                above.z += kHeadSpan;
                if (!Project(a_focus, a_w, a_h, a_center)) return false;
                if (!Project(head->world.translate, a_w, a_h, bottom) || !Project(above, a_w, a_h, top)) return false;
                a_side = kHeadSideScale * PixelDistance(top, bottom);
            } else if (auto* creatureHead = FindCreatureHead(root); creatureHead && a_actor->GetHeight() > 0.0f) {
                a_focus = creatureHead->world.translate;
                RE::NiPoint3 above = a_focus;
                above.z += (std::min)(a_actor->GetHeight(), kCreatureHeadMaxHeight);
                ImVec2 top;
                if (!Project(a_focus, a_w, a_h, a_center) || !Project(above, a_w, a_h, top)) return false;
                a_side = kCreatureHeadScale * PixelDistance(top, a_center);
                const float minBeforeMargin = kMinCropPx / kMargin;
                if (a_side >= minBeforeMargin * 0.5f) a_side = (std::max)(a_side, minBeforeMargin);
            } else {
                const float height = a_actor->GetHeight();
                if (height <= 0.0f) return false;
                const RE::NiPoint3 base = root->world.translate;
                a_focus = base;
                a_focus.z += kBodyCenter * height;
                RE::NiPoint3 crown = base;
                crown.z += height;
                ImVec2 feet, top;
                if (!Project(a_focus, a_w, a_h, a_center)) return false;
                if (!Project(base, a_w, a_h, feet) || !Project(crown, a_w, a_h, top)) return false;
                a_side = kBodySideScale * PixelDistance(top, feet);
            }
            a_side *= kMargin;
            return true;
        }

        constexpr int kSourceImages = 0;

        bool FollowersWantStatic(const Settings& a_settings)
        {
            return a_settings.hudPortraitSource != kSourceImages || a_settings.psPortraitSource != kSourceImages ||
                   a_settings.smPortraitSource != kSourceImages;
        }

        bool EnemiesWantStatic(const Settings&)
        {
            return EnemyTargetSettings::Get().portraitSource != kSourceImages;
        }

        bool AnyoneWantsStatic(const Settings& a_settings)
        {
            return a_settings.phPortraitStatic || FollowersWantStatic(a_settings) ||
                   EnemiesWantStatic(a_settings);
        }

        bool IsShowable(RE::Actor* a_actor)
        {
            if (!a_actor->Is3DLoaded() || a_actor->IsDead() || a_actor->IsDisabled()) return false;
            auto* avo = a_actor->AsActorValueOwner();
            return !avo || avo->GetActorValue(RE::ActorValue::kInvisibility) <= 0.0f;
        }

        constexpr float kBodyRadius   = 45.0f;
        constexpr float kPlayerRadius = 40.0f;

        float DistanceToSight(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to, const RE::NiPoint3& a_point, float& a_along)
        {
            const RE::NiPoint3 sight = a_to - a_from;
            const float lengthSq = sight.SqrLength();
            a_along = lengthSq > 0.0f ? (a_point - a_from).Dot(sight) / lengthSq : 0.0f;
            const RE::NiPoint3 closest = a_from + sight * std::clamp(a_along, 0.0f, 1.0f);
            return closest.GetDistance(a_point);
        }

        bool BodyInTheWay(RE::Actor* a_target, const RE::NiPoint3& a_camera, const RE::NiPoint3& a_focus,
                          RE::Actor* a_other, float a_radius)
        {
            if (!a_other || a_other == a_target || !a_other->Is3DLoaded()) return false;
            const RE::NiPoint3 feet = a_other->GetPosition();
            const float height = a_other->GetHeight();
            for (const float share : { 0.35f, 0.65f, 0.9f }) {
                RE::NiPoint3 point = feet;
                point.z += height * share;
                float along = 0.0f;
                if (DistanceToSight(a_camera, a_focus, point, along) < a_radius && along > 0.0f && along < 0.95f)
                    return true;
            }
            return false;
        }

        struct CropRect {
            float left, top, right, bottom;
        };

        bool PlayerCoversCrop(const RE::NiPoint3& a_camera, const RE::NiPoint3& a_focus, const CropRect& a_crop,
                              float a_w, float a_h)
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player || !player->Is3DLoaded()) return false;
            const float focusDistance = a_camera.GetDistance(a_focus);
            const RE::NiPoint3 feet = player->GetPosition();
            const float height = player->GetHeight();
            for (const float share : { 0.35f, 0.65f, 0.9f }) {
                RE::NiPoint3 point = feet;
                point.z += height * share;
                if (a_camera.GetDistance(point) >= focusDistance) continue;
                RE::NiPoint3 side(-(point.y - a_camera.y), point.x - a_camera.x, 0.0f);
                const float sideLength = side.Length();
                if (sideLength <= 0.0f) continue;
                RE::NiPoint3 edge = point + side * (kPlayerRadius / sideLength);
                ImVec2 center, rim;
                if (!Project(point, a_w, a_h, center) || !Project(edge, a_w, a_h, rim)) continue;
                const float radius = PixelDistance(center, rim);
                const float nearX = std::clamp(center.x, a_crop.left, a_crop.right);
                const float nearY = std::clamp(center.y, a_crop.top, a_crop.bottom);
                if (PixelDistance(center, ImVec2(nearX, nearY)) < radius) return true;
            }
            return false;
        }

        bool HandsUp(RE::PlayerCharacter* a_player)
        {
            if (a_player->IsAttacking() || a_player->IsBlocking()) return true;
            for (const auto source : { RE::MagicSystem::CastingSource::kLeftHand, RE::MagicSystem::CastingSource::kRightHand }) {
                auto* caster = a_player->GetMagicCaster(source);
                if (caster && caster->state.get() != RE::MagicCaster::State::kNone) return true;
            }
            return false;
        }

        bool AnyoneInTheWay(RE::Actor* a_target, const RE::NiPoint3& a_camera, const RE::NiPoint3& a_focus)
        {
            for (auto* ally : FollowerHUD::GetCachedAllies()) {
                if (BodyInTheWay(a_target, a_camera, a_focus, ally, kBodyRadius)) return true;
            }
            for (const auto& enemy : EnemyList::Get()) {
                if (BodyInTheWay(a_target, a_camera, a_focus, enemy.handle.get().get(), kBodyRadius)) return true;
            }
            return false;
        }

        float CameraOffPlayerSideDeg(const RE::NiPoint3& a_focus, const RE::NiPoint3& a_camera)
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player) return 0.0f;
            const RE::NiPoint3 playerPos = player->GetPosition();
            const float camX = a_camera.x - a_focus.x, camY = a_camera.y - a_focus.y;
            const float plX = playerPos.x - a_focus.x, plY = playerPos.y - a_focus.y;
            const float lengths = std::sqrt((camX * camX + camY * camY) * (plX * plX + plY * plY));
            if (lengths <= 0.0f) return 0.0f;
            const float cosine = std::clamp((camX * plX + camY * plY) / lengths, -1.0f, 1.0f);
            return std::acos(cosine) * 180.0f / std::numbers::pi_v<float>;
        }

        const char* FailedGate(RE::Actor* a_actor, bool a_framed, bool a_byV2Camera, bool a_inspected, const RE::NiPoint3& a_focus,
                               const ImVec2& a_center, float a_side, float a_w, float a_h)
        {
            auto* camera = RE::Main::WorldRootCamera();
            if (!camera) return "no camera";
            const RE::NiPoint3 cameraPos = camera->world.translate;
            const bool isSpeaker = a_framed && !a_byV2Camera;
            const float facing = isSpeaker ? CameraOffPlayerSideDeg(a_focus, cameraPos)
                                           : a_actor->GetHeadingAngle(cameraPos, true);
            const float distance = cameraPos.GetDistance(a_focus);
            const float half = a_side * 0.5f;
            const float left = a_center.x - half, top = a_center.y - half;
            const float right = a_center.x + half, bottom = a_center.y + half;
            const float maxFacing = (a_framed || a_inspected) ? kMaxTalkFacingDeg : kMaxFacingDeg;
            if (!a_byV2Camera && facing > maxFacing) return "facing away";
            if (!a_inspected && distance > kMaxDistance) return "too far";

            if (a_side < kMinCropPx) return "too small";
            if (a_side > a_w || a_side > a_h) return "too big";
            if (left < 0.0f || top < 0.0f || right > a_w || bottom > a_h) return "off screen";

            if (a_framed) return nullptr;

            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player) return "no player";
            if (a_actor != player) {
                bool unusedResult = false;
                if (!player->HasLineOfSight(a_actor, unusedResult)) return "no line of sight";
                auto* playerCamera = RE::PlayerCamera::GetSingleton();
                const bool thirdPerson = playerCamera && !playerCamera->IsInFirstPerson();
                if (thirdPerson && PlayerCoversCrop(cameraPos, a_focus, { left, top, right, bottom }, a_w, a_h))
                    return "player in the way";
                if (!thirdPerson && HandsUp(player)) return "hands up in first person";
                if (AnyoneInTheWay(a_actor, cameraPos, a_focus)) return "someone in the way";
                const float cx = a_w * 0.5f, cy = a_h * 0.5f;
                if (!s_preUIHooked && cx >= left && cx <= right && cy >= top && cy <= bottom) return "under the crosshair";
            }
            if (!s_preUIHooked && (top < a_h * kCompassZone || bottom > a_h * (1.0f - kBarsZone))) return "in a HUD zone";
            return MenuUtils::IsBlockingMenuOpen() ? "menu open" : nullptr;
        }

        constexpr float kMaxShiftFraction = 0.25f;
        constexpr float kMinShrinkFraction = 0.6f;

        ImVec2 ShiftInside(ImVec2 a_center, float& a_side, float a_w, float a_h)
        {
            if (a_side > a_w || a_side > a_h) return a_center;
            const float half = a_side * 0.5f;
            const ImVec2 inside(std::clamp(a_center.x, half, a_w - half), std::clamp(a_center.y, half, a_h - half));
            const float maxShift = a_side * kMaxShiftFraction;
            if (std::abs(inside.x - a_center.x) <= maxShift && std::abs(inside.y - a_center.y) <= maxShift) return inside;

            const bool faceOnScreen = a_center.x >= 0.0f && a_center.x <= a_w && a_center.y >= 0.0f && a_center.y <= a_h;
            if (!faceOnScreen) return a_center;
            const float room = 2.0f * (std::min)({ a_center.x, a_w - a_center.x, a_center.y, a_h - a_center.y });
            if (room >= a_side * kMinShrinkFraction && room >= kMinCropPx) a_side = room;
            return a_center;
        }

        struct Candidate {
            RE::ActorPtr actor;
            bool framed = false;
            bool byV2Camera = false;
            bool isSpeaker = false;
            bool inspected = false;
        };

        constexpr auto kInspectShotWindow = std::chrono::seconds(10);
        struct InspectShot {
            RE::ActorHandle   handle;
            Clock::time_point until{};
            bool              queued = false;
            bool              fresh = false;
        };
        InspectShot s_inspect;

        constexpr auto        kCalmScanInterval = std::chrono::seconds(1);
        constexpr std::size_t kCalmMax = 8;
        std::vector<RE::ActorHandle> s_calmEnemies;
        Clock::time_point s_lastCalmScan{};

        const std::vector<RE::ActorHandle>& CalmEnemies(RE::PlayerCharacter* a_player)
        {
            const auto now = Clock::now();
            if (now - s_lastCalmScan < kCalmScanInterval) return s_calmEnemies;
            s_lastCalmScan = now;
            s_calmEnemies.clear();
            for (const auto& enemy : EnemyScan::Collect(a_player, kMaxDistance, kCalmMax))
                s_calmEnemies.push_back(enemy.handle);
            return s_calmEnemies;
        }

        std::vector<Candidate> CollectCandidates(const Settings& a_settings, RE::PlayerCharacter* a_player)
        {
            std::vector<Candidate> list;
            const bool playerOk = a_settings.phPortraitStatic &&
                                  PlayerStatus::GetTransformState() == PlayerStatus::TransformState::None;
            if (PartySheetV2Camera::IsActive()) {
                if (auto subject = PartySheetV2Camera::ShownSubject().get()) {
                    const bool isPlayer = subject.get() == a_player;
                    if (!isPlayer || playerOk) list.push_back({ subject, true, true });
                }
            } else if (auto* camera = RE::PlayerCamera::GetSingleton();
                       playerOk && camera && (!camera->IsInFirstPerson() || PhantasmStills::Available())) {
                list.push_back({ RE::ActorPtr(a_player), false });
            }
            if (auto* topics = RE::MenuTopicManager::GetSingleton(); topics && topics->menuOpen) {
                if (auto ref = topics->speaker.get()) {
                    if (auto* speaker = ref->As<RE::Actor>(); speaker && speaker != a_player)
                        list.push_back({ RE::ActorPtr(speaker), true, false, true });
                }
            }
            if (!s_inspect.queued && Clock::now() < s_inspect.until) {
                if (auto actor = s_inspect.handle.get(); actor && actor.get() != a_player)
                    list.push_back({ actor, false, false, false, true });
            }
            if (EnemiesWantStatic(a_settings)) {
                const auto& fighting = EnemyList::Get();
                for (const auto& enemy : fighting) {
                    if (auto actor = enemy.handle.get()) list.push_back({ actor, false });
                }
                if (fighting.empty()) {
                    for (const auto& handle : CalmEnemies(a_player)) {
                        if (auto actor = handle.get()) list.push_back({ actor, false });
                    }
                }
            }
            if (PhantasmStills::Available() && FollowersWantStatic(a_settings)) {
                for (auto* ally : FollowerHUD::GetCachedAllies()) {
                    if (ally) list.push_back({ RE::ActorPtr(ally), false });
                }
            }
            if (a_settings.smPortraitSource != kSourceImages) {
                for (const auto& record : PartyHorses::HorseRegistry::GetSingleton()->GetAll()) {
                    if (!record.actorPtr || !record.is3DLoaded) continue;
                    if (auto horse = record.actorPtr->GetHandle().get()) list.push_back({ horse, false });
                }
            }
            return list;
        }

        constexpr float kHurtHealthShare = 0.10f;

        bool BadlyHurt(RE::Actor* a_actor)
        {
            auto* values = a_actor->AsActorValueOwner();
            const float maxHealth = values->GetBaseActorValue(RE::ActorValue::kHealth) +
                                    a_actor->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kPermanent, RE::ActorValue::kHealth) +
                                    a_actor->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary, RE::ActorValue::kHealth);
            if (maxHealth <= 0.0f) return false;
            return values->GetActorValue(RE::ActorValue::kHealth) / maxHealth < kHurtHealthShare;
        }

        constexpr auto kPhantasmWatchdog = std::chrono::seconds(15);
        constexpr auto kPhantasmRetry = std::chrono::seconds(10);
        constexpr auto kPhantasmGoneRetry = std::chrono::seconds(30);
        constexpr auto kClassicPoseRetry = std::chrono::seconds(60);
        constexpr int  kPhantasmMaxTries = 3;
        constexpr auto kPhantasmLanding = std::chrono::seconds(5);

        struct PhantasmJob {
            std::uint32_t     id = 0;
            std::string       key;
            std::uint32_t     generation = 0;
            bool              save = false;
            Clock::time_point sent{};
        };
        struct PhantasmBackoff {
            int               tries = 0;
            Clock::time_point retryAt{};
            bool              screenOnly = false;
            Clock::time_point classicRetryAt{};
            bool              classicRetried = false;
            Clock::time_point landedAt{};
        };
        std::mutex s_phantasmLock;
        std::optional<PhantasmJob> s_phantasmJob;
        std::unordered_map<std::string, PhantasmBackoff> s_phantasmBackoff;

        void OnPhantasmStill(const PHANTASM_API::Still* a_still, void* a_user);

        bool PhantasmScreenOnly(const std::string& a_key)
        {
            std::lock_guard lk(s_phantasmLock);
            auto it = s_phantasmBackoff.find(a_key);
            return it != s_phantasmBackoff.end() && it->second.screenOnly;
        }

        void PhantasmWatchdog()
        {
            std::uint32_t stuck = 0;
            {
                std::lock_guard lk(s_phantasmLock);
                if (!s_phantasmJob || Clock::now() - s_phantasmJob->sent < kPhantasmWatchdog) return;
                stuck = s_phantasmJob->id;
                auto& backoff = s_phantasmBackoff[s_phantasmJob->key];
                backoff.retryAt = Clock::now() + kPhantasmRetry;
                if (++backoff.tries >= kPhantasmMaxTries) backoff.screenOnly = true;
                s_phantasmJob.reset();
            }
            PhantasmStills::Cancel(stuck);
        }

        enum class Route { kSent, kWaiting, kScreen };

        Route TryPhantasm(RE::Actor* a_actor, const std::string& a_key, bool a_forced, bool a_save)
        {
            const auto now = Clock::now();
            std::lock_guard lk(s_phantasmLock);
            auto& backoff = s_phantasmBackoff[a_key];
            const bool classicDue = !backoff.classicRetried && backoff.classicRetryAt != Clock::time_point{} &&
                                    now >= backoff.classicRetryAt;
            if (!a_forced && !classicDue && (HasCapture(a_key) || HasAutoFile(a_key))) return Route::kWaiting;
            if (s_phantasmJob || now < backoff.retryAt || now - backoff.landedAt < kPhantasmLanding) return Route::kWaiting;
            std::uint32_t id = 0;
            const auto sent = PhantasmStills::Request(a_actor, OnPhantasmStill, nullptr, id);
            if (sent == PhantasmStills::Sent::KeyFailed) {
                backoff.screenOnly = true;
                return Route::kScreen;
            }
            if (classicDue && sent == PhantasmStills::Sent::Ok) backoff.classicRetried = true;
            if (sent == PhantasmStills::Sent::Off) return Route::kScreen;
            s_phantasmJob = PhantasmJob{ id, a_key, s_generation.load(), a_save, now };
            return Route::kSent;
        }

        void Update()
        {
            s_taskQueued = false;
            auto* settings = Settings::GetSingleton();
            auto* player = RE::PlayerCharacter::GetSingleton();
            const float w = static_cast<float>(s_backW.load());
            const float h = static_cast<float>(s_backH.load());
            if (!settings || !AnyoneWantsStatic(*settings) || !player || s_disabled || w <= 0.0f || h <= 0.0f) return;

            {
                std::lock_guard lk(s_requestLock);
                if (s_request) return;
            }

            const bool seedOnly = s_seedOnly;
            s_seedOnly = false;
            if (auto* topics = RE::MenuTopicManager::GetSingleton(); !topics || !topics->menuOpen) s_talkShotKey.clear();

            const bool phantasmOn = PhantasmStills::Available();
            if (phantasmOn) PhantasmWatchdog();

            std::unordered_map<std::string, ImVec2> seen;
            std::unordered_set<std::string> phantasmSeen;
            std::optional<Request> pick;
            for (const auto& candidate : CollectCandidates(*settings, player)) {
                RE::Actor* actor = candidate.actor.get();
                if (!actor || !IsShowable(actor)) continue;
                const std::string key = KeyOf(actor);
                if (key.empty() || seen.contains(key) || phantasmSeen.contains(key)) continue;
                const bool retake = IsRetakePending(key);
                if (actor != player && BadlyHurt(actor) && (HasCapture(key) || HasAutoFile(key))) continue;

                if (phantasmOn && !PhantasmScreenOnly(key)) {
                    phantasmSeen.insert(key);
                    if (seedOnly) continue;
                    const bool forced = retake || (candidate.inspected && s_inspect.fresh);
                    const bool save = settings->spStaticSave && !IsRefKey(key);
                    const Route route = TryPhantasm(actor, key, forced, save);
                    if (route == Route::kSent && candidate.inspected) s_inspect.queued = true;
                    if (route != Route::kScreen) continue;
                }
                if (actor == player && !candidate.byV2Camera) {
                    auto* camera = RE::PlayerCamera::GetSingleton();
                    if (!camera || camera->IsInFirstPerson()) continue;
                }

                const bool talkReshot = candidate.isSpeaker && s_talkShotKey != key;
                const bool freshInspect = candidate.inspected && s_inspect.fresh;
                if (!retake && !talkReshot && !freshInspect && (HasCapture(key) || HasAutoFile(key))) continue;

                RE::NiPoint3 focus;
                ImVec2 center;
                float side = 0.0f;
                if (!CropFor(actor, w, h, focus, center, side)) continue;
                side = std::min(side, std::min(w, h));
                center = ShiftInside(center, side, w, h);
                seen[key] = center;
                if (seedOnly || pick) continue;

                const auto last = s_lastCenter.find(key);
                if (last == s_lastCenter.end()) continue;
                const float moved = PixelDistance(last->second, center) / side;
                const char* gate = moved > kSteadyFraction ? "not steady" :
                                   FailedGate(actor, candidate.framed, candidate.byV2Camera, candidate.inspected, focus, center, side, w, h);
                if (gate) continue;

                const float half = side * 0.5f;
                Request request;
                request.key = key;
                request.box.left   = static_cast<UINT>(center.x - half);
                request.box.top    = static_cast<UINT>(center.y - half);
                request.box.right  = static_cast<UINT>(center.x + half);
                request.box.bottom = static_cast<UINT>(center.y + half);
                request.box.front  = 0;
                request.box.back   = 1;
                request.save = settings->spStaticSave && !IsRefKey(key);
                request.generation = s_generation.load();
                if (talkReshot) s_talkShotKey = key;
                if (candidate.inspected) s_inspect.queued = true;
                pick = std::move(request);
            }
            s_lastCenter = std::move(seen);

            if (pick) {
                std::lock_guard lk(s_requestLock);
                s_request = std::move(pick);
            }
        }

        void SaveAsync(DirectX::ScratchImage&& a_image, std::string a_key)
        {
            std::thread([image = std::move(a_image), key = std::move(a_key)]() {
                const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                std::error_code ec;
                std::filesystem::create_directories(std::filesystem::path(Widen(kAutoFolder)), ec);
                const auto path = AutoPath(key, ".jpg");
                auto setQuality = [](IPropertyBag2* a_props) {
                    PROPBAG2 option{};
                    option.pstrName = const_cast<wchar_t*>(L"ImageQuality");
                    VARIANT value{};
                    value.vt = VT_R4;
                    value.fltVal = kJpegQuality;
                    a_props->Write(1, &option, &value);
                };
                const HRESULT hr = DirectX::SaveToWICFile(*image.GetImage(0, 0, 0), DirectX::WIC_FLAGS_NONE,
                                                          DirectX::GetWICCodec(DirectX::WIC_CODEC_JPEG), path.c_str(),
                                                          nullptr, setQuality);
                if (FAILED(hr)) {
                    logger::warn("StaticPortrait: saving {} failed hr=0x{:08X}", key, static_cast<std::uint32_t>(hr));
                } else {
                    std::filesystem::remove(AutoPath(key, ".png"), ec);
                    logger::info("StaticPortrait: saved Portraits\\Auto\\{}.jpg", key);
                }
                if (SUCCEEDED(com)) CoUninitialize();
            }).detach();
        }

        std::unordered_set<std::string> ProtectedKeys()
        {
            std::unordered_set<std::string> keep;
            if (auto* player = RE::PlayerCharacter::GetSingleton()) keep.insert(KeyOf(player));
            for (auto* ally : FollowerHUD::GetCachedAllies()) {
                if (ally) keep.insert(KeyOf(ally));
            }
            return keep;
        }

        void EvictOverCap(const std::unordered_set<std::string>& keep)
        {
            while (s_cache.size() > kCacheCap) {
                auto oldest = s_cache.end();
                for (auto it = s_cache.begin(); it != s_cache.end(); ++it) {
                    if (keep.contains(it->first)) continue;
                    if (oldest == s_cache.end() || it->second.lastUsed < oldest->second.lastUsed) oldest = it;
                }
                if (oldest == s_cache.end()) return;
                if (oldest->second.srv) oldest->second.srv->Release();
                s_cache.erase(oldest);
            }
        }

        ID3D11ShaderResourceView* UploadTexture(ID3D11Device* a_device, const DirectX::ScratchImage& a_image)
        {
            ID3D11Resource* texture = nullptr;
            if (FAILED(DirectX::CreateTexture(a_device, a_image.GetImages(), a_image.GetImageCount(), a_image.GetMetadata(), &texture)))
                return nullptr;
            D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
            srvDesc.Format = a_image.GetMetadata().format;
            srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            srvDesc.Texture2D.MipLevels = static_cast<UINT>(a_image.GetMetadata().mipLevels);
            ID3D11ShaderResourceView* srv = nullptr;
            const HRESULT hr = a_device->CreateShaderResourceView(texture, &srvDesc, &srv);
            texture->Release();
            return SUCCEEDED(hr) ? srv : nullptr;
        }

        void Grade(DirectX::ScratchImage& a_image, DXGI_FORMAT a_format, float a_strength);

        struct FinishedShot {
            Request               done;
            DirectX::ScratchImage image;
            UINT                  width = 0, height = 0;
        };
        std::mutex s_finishedLock;
        std::vector<FinishedShot> s_finished;
        std::atomic<int> s_shotsInWork{ 0 };

        constexpr int kLinearSteps = 4096;
        struct SrgbTables {
            float         toLinear[256];
            std::uint8_t  toSrgb[kLinearSteps + 1];
            SrgbTables()
            {
                for (int i = 0; i < 256; ++i) {
                    const float c = i / 255.0f;
                    toLinear[i] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
                }
                for (int i = 0; i <= kLinearSteps; ++i) {
                    const float l = static_cast<float>(i) / kLinearSteps;
                    const float c = l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1.0f / 2.4f) - 0.055f;
                    toSrgb[i] = static_cast<std::uint8_t>(std::clamp(c, 0.0f, 1.0f) * 255.0f + 0.5f);
                }
            }
        };
        const SrgbTables& Tables()
        {
            static const SrgbTables tables;
            return tables;
        }

        void CompositeOnBackdrop(DirectX::ScratchImage& a_image)
        {
            const auto& tables = Tables();
            const auto* img = a_image.GetImage(0, 0, 0);
            const float cx = img->width * 0.5f, cy = img->height * 0.5f;
            const float reach = std::sqrt(cx * cx + cy * cy);
            constexpr std::uint8_t kCenter[3] = { 0x2A, 0x26, 0x22 };
            constexpr std::uint8_t kEdge[3] = { 0x0E, 0x0D, 0x0C };
            for (std::size_t y = 0; y < img->height; ++y) {
                auto* row = img->pixels + y * img->rowPitch;
                for (std::size_t x = 0; x < img->width; ++x) {
                    auto* px = row + x * 4;
                    const float alpha = px[3] / 255.0f;
                    const float dx = x - cx, dy = y - cy;
                    const float t = std::sqrt(dx * dx + dy * dy) / reach;
                    for (int c = 0; c < 3; ++c) {
                        const float back = tables.toLinear[kCenter[c]] + (tables.toLinear[kEdge[c]] - tables.toLinear[kCenter[c]]) * t;
                        const float lit = std::clamp(tables.toLinear[px[c]] + back * (1.0f - alpha), 0.0f, 1.0f);
                        px[c] = tables.toSrgb[static_cast<int>(lit * kLinearSteps + 0.5f)];
                    }
                    px[3] = 0xFF;
                }
            }
        }

        void ProcessShot(DirectX::ScratchImage a_raw, Request a_done, DXGI_FORMAT a_format, int a_boost, bool a_premultiplied)
        {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            FinishedShot shot;
            shot.done = std::move(a_done);
            shot.width = static_cast<UINT>(a_raw.GetMetadata().width);
            shot.height = static_cast<UINT>(a_raw.GetMetadata().height);
            DirectX::ScratchImage sized;
            const auto filter = a_premultiplied ? DirectX::TEX_FILTER_CUBIC | DirectX::TEX_FILTER_SRGB : DirectX::TEX_FILTER_CUBIC;
            bool ok = SUCCEEDED(DirectX::Resize(*a_raw.GetImage(0, 0, 0), kOutputPx, kOutputPx, filter, sized));
            if (ok) {
                if (a_premultiplied) CompositeOnBackdrop(sized);
                if (a_boost > 0) Grade(sized, a_format, a_boost / 100.0f);
                if (FAILED(DirectX::GenerateMipMaps(*sized.GetImage(0, 0, 0), DirectX::TEX_FILTER_LINEAR, 0, shot.image)))
                    shot.image = std::move(sized);
                std::lock_guard lk(s_finishedLock);
                s_finished.push_back(std::move(shot));
            } else {
                --s_shotsInWork;
            }
            if (SUCCEEDED(com)) CoUninitialize();
        }

        void BuildFromStaging(ID3D11DeviceContext* a_context)
        {
            D3D11_MAPPED_SUBRESOURCE mapped{};
            const HRESULT hr = a_context->Map(s_staging, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
            if (hr == DXGI_ERROR_WAS_STILL_DRAWING) return;

            D3D11_TEXTURE2D_DESC desc{};
            s_staging->GetDesc(&desc);
            DirectX::ScratchImage raw;
            const bool mappedOk = SUCCEEDED(hr);
            bool copied = false;
            if (mappedOk && SUCCEEDED(raw.Initialize2D(desc.Format, desc.Width, desc.Height, 1, 1))) {
                const auto* img = raw.GetImage(0, 0, 0);
                for (UINT y = 0; y < desc.Height; ++y) {
                    auto* dst = img->pixels + y * img->rowPitch;
                    std::memcpy(dst, static_cast<const std::uint8_t*>(mapped.pData) + y * mapped.RowPitch,
                                static_cast<std::size_t>(desc.Width) * 4);
                    for (UINT x = 0; x < desc.Width; ++x) dst[x * 4 + 3] = 0xFF;
                }
                copied = true;
            }
            if (mappedOk) a_context->Unmap(s_staging, 0);
            s_staging->Release();
            s_staging = nullptr;
            Request done = std::move(s_stagingFor);
            s_stagingFor = {};
            if (!copied) return;

            if (IsRefKey(done.key) && done.generation != s_generation.load()) return;

            ++s_shotsInWork;
            constexpr bool kOpaqueCopy = false;
            std::thread(ProcessShot, std::move(raw), std::move(done), desc.Format, Settings::GetSingleton()->spSnapshotBoost, kOpaqueCopy).detach();
        }

        DXGI_FORMAT PhantasmFormat()
        {
            const DXGI_FORMAT back = s_backFormat.load();
            const bool srgb = back == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || back == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
            return srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
        }

        void NotePhantasmFailure(const std::string& a_key, std::string_view a_reason)
        {
            if (a_reason == "gpu-unavailable" || a_reason == "faulted" || a_reason == "no-image" ||
                a_reason == "image-register-failed") {
                PhantasmStills::TurnOff(std::string(a_reason).c_str());
                return;
            }
            auto& backoff = s_phantasmBackoff[a_key];
            if (a_reason == "unrenderable") {
                backoff.screenOnly = true;
            } else if (a_reason == "missing" || a_reason == "dead" || a_reason == "not-loaded") {
                backoff.retryAt = Clock::now() + kPhantasmGoneRetry;
            } else {
                backoff.retryAt = Clock::now() + kPhantasmRetry;
                if (++backoff.tries >= kPhantasmMaxTries) backoff.screenOnly = true;
            }
            logger::debug("StaticPortrait: Phantasm still for {} failed, {}", a_key, a_reason);
        }

        void OnPhantasmStill(const PHANTASM_API::Still* a_still, void*)
        {
            if (!a_still) return;
            PhantasmJob job;
            bool classic = false;
            {
                std::lock_guard lk(s_phantasmLock);
                if (!s_phantasmJob || s_phantasmJob->id != a_still->requestId) return;
                job = std::move(*s_phantasmJob);
                s_phantasmJob.reset();
                if (!a_still->ok) {
                    NotePhantasmFailure(job.key, a_still->reason ? a_still->reason : "");
                    return;
                }
                classic = a_still->size >= offsetof(PHANTASM_API::Still, classicPose) + sizeof(bool) && a_still->classicPose;
                auto& backoff = s_phantasmBackoff[job.key];
                backoff.tries = 0;
                backoff.landedAt = Clock::now();
                if (classic && !backoff.classicRetried) backoff.classicRetryAt = Clock::now() + kClassicPoseRetry;
            }
            if (job.generation != s_generation.load() || !a_still->rgba || a_still->width == 0 || a_still->height == 0) return;

            const DXGI_FORMAT format = PhantasmFormat();
            DirectX::ScratchImage raw;
            if (FAILED(raw.Initialize2D(format, a_still->width, a_still->height, 1, 1))) return;
            const auto* img = raw.GetImage(0, 0, 0);
            const std::size_t rowBytes = static_cast<std::size_t>(a_still->width) * 4;
            for (std::uint32_t y = 0; y < a_still->height; ++y)
                std::memcpy(img->pixels + y * img->rowPitch, a_still->rgba + y * rowBytes, rowBytes);

            Request done;
            done.key = job.key;
            done.save = job.save && !classic;
            done.generation = job.generation;
            logger::debug("StaticPortrait: Phantasm still for {} took {} ms, classic pose {}", job.key,
                std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - job.sent).count(), classic);
            ++s_shotsInWork;
            constexpr bool kPremultiplied = true;
            constexpr int kNoBoost = 0;
            std::thread(ProcessShot, std::move(raw), std::move(done), format, kNoBoost, kPremultiplied).detach();
        }

        void UploadFinished(ID3D11Device* a_device)
        {
            std::vector<FinishedShot> ready;
            {
                std::lock_guard lk(s_finishedLock);
                ready.swap(s_finished);
            }
            for (auto& shot : ready) {
                --s_shotsInWork;
                if (IsRefKey(shot.done.key) && shot.done.generation != s_generation.load()) continue;
                auto* srv = UploadTexture(a_device, shot.image);
                if (!srv) continue;

                const auto keep = ProtectedKeys();
                {
                    std::lock_guard lk(s_cacheLock);
                    auto& entry = s_cache[shot.done.key];
                    if (entry.srv) entry.srv->Release();
                    entry.srv = srv;
                    entry.lastUsed = ++s_useClock;
                    s_retake.erase(shot.done.key);
                    EvictOverCap(keep);
                }
                logger::info("StaticPortrait: captured {} ({}x{} px)", shot.done.key, shot.width, shot.height);
                if (shot.done.save && Settings::GetSingleton()->spStaticSave) SaveAsync(std::move(shot.image), shot.done.key);
            }
        }

        void Grade(DirectX::ScratchImage& a_image, DXGI_FORMAT a_format, float a_strength)
        {
            const float contrast = 1.0f + kGradeContrast * a_strength;
            const float saturation = 1.0f + kGradeSaturation * a_strength;
            const float gamma = 1.0f - kGradeMidLift * a_strength;
            std::uint8_t lift[256];
            for (int i = 0; i < 256; ++i)
                lift[i] = static_cast<std::uint8_t>(std::pow(i / 255.0f, gamma) * 255.0f + 0.5f);
            const bool bgra = a_format == DXGI_FORMAT_B8G8R8A8_UNORM || a_format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
            const int r = bgra ? 2 : 0, b = bgra ? 0 : 2;
            const auto* img = a_image.GetImage(0, 0, 0);
            for (std::size_t y = 0; y < img->height; ++y) {
                auto* row = img->pixels + y * img->rowPitch;
                for (std::size_t x = 0; x < img->width; ++x) {
                    auto* px = row + x * 4;
                    float c[3] = { px[r] / 255.0f, px[1] / 255.0f, px[b] / 255.0f };
                    for (auto& v : c) v = (v - 0.5f) * contrast + 0.5f;
                    const float luma = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
                    for (auto& v : c) v = std::clamp(luma + (v - luma) * saturation, 0.0f, 1.0f);
                    px[r] = lift[static_cast<int>(c[0] * 255.0f + 0.5f)];
                    px[1] = lift[static_cast<int>(c[1] * 255.0f + 0.5f)];
                    px[b] = lift[static_cast<int>(c[2] * 255.0f + 0.5f)];
                }
            }
        }

        bool IsSupportedFormat(DXGI_FORMAT a_format)
        {
            return a_format == DXGI_FORMAT_R8G8B8A8_UNORM || a_format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
                   a_format == DXGI_FORMAT_B8G8R8A8_UNORM || a_format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
        }

        void StartCopy(ID3D11DeviceContext* a_context, ID3D11Device* a_device, ID3D11Texture2D* a_backbuffer,
                       const D3D11_TEXTURE2D_DESC& a_backDesc)
        {
            std::optional<Request> request;
            {
                std::lock_guard lk(s_requestLock);
                request = std::move(s_request);
                s_request.reset();
            }
            if (!request) return;
            const D3D11_BOX& box = request->box;
            if (box.right <= box.left || box.bottom <= box.top || box.right > a_backDesc.Width || box.bottom > a_backDesc.Height)
                return;

            D3D11_TEXTURE2D_DESC desc = a_backDesc;
            desc.Width = box.right - box.left;
            desc.Height = box.bottom - box.top;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Usage = D3D11_USAGE_STAGING;
            desc.BindFlags = 0;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            desc.MiscFlags = 0;
            if (FAILED(a_device->CreateTexture2D(&desc, nullptr, &s_staging)) || !s_staging) {
                s_staging = nullptr;
                return;
            }
            a_context->CopySubresourceRegion(s_staging, 0, 0, 0, 0, a_backbuffer, 0, &box);
            s_stagingFor = std::move(*request);
        }
    }

    std::string KeyOf(RE::Actor* a_actor)
    {
        if (!a_actor) return {};
        if (a_actor->IsPlayerRef()) {
            const std::string name = a_actor->GetDisplayFullName();
            char hash[16];
            snprintf(hash, sizeof(hash), "%08X", Fnv1a(name));
            return (!name.empty() && IsAscii(name)) ? "Player-" + SafeFileName(name) : std::string("Player-") + hash;
        }
        char buf[256];
        if (auto* base = a_actor->GetActorBase(); base && (base->GetFormID() >> 24) != 0xFF) {
            if (auto* file = base->GetFile(0)) {
                snprintf(buf, sizeof(buf), "%s-0x%X", std::string(file->GetFilename()).c_str(), base->GetLocalFormID() & 0x00FFFFFF);
                return buf;
            }
        }
        snprintf(buf, sizeof(buf), "ref-%08X", a_actor->GetFormID());
        return buf;
    }

    bool IsRetakePending(const std::string& a_key)
    {
        std::lock_guard lk(s_cacheLock);
        return s_retake.contains(a_key);
    }

    ID3D11ShaderResourceView* Find(RE::Actor* a_actor)
    {
        if (!a_actor) return nullptr;
        const std::string key = KeyOf(a_actor);
        std::lock_guard lk(s_cacheLock);
        auto it = s_cache.find(key);
        if (it == s_cache.end()) return nullptr;
        it->second.lastUsed = ++s_useClock;
        return it->second.srv;
    }

    void Retake(RE::Actor* a_actor)
    {
        const std::string key = KeyOf(a_actor);
        if (key.empty()) return;
        std::lock_guard lk(s_cacheLock);
        s_retake.insert(key);
    }

    void RetakePlayerNow()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) return;
        Retake(player);
        if (PhantasmStills::Available() && !PhantasmScreenOnly(KeyOf(player))) return;
        if (s_shotActive || PartySheetV2Camera::IsActive()) return;
        constexpr bool kPortraitShot = true;
        if (!PartySheetV2Camera::Enter(kPortraitShot)) {
            logger::info("StaticPortrait: camera busy, the shot waits for a view of the face");
            return;
        }
        s_shotActive = true;
        s_shotKey = KeyOf(player);
        s_shotStart = Clock::now();
        logger::info("StaticPortrait: player shot started");
    }

    namespace {
        void FinishShotWhenDone()
        {
            if (!s_shotActive) return;
            const bool landed = !IsRetakePending(s_shotKey);
            const bool timedOut = Clock::now() - s_shotStart > kShotTimeout;
            if (!landed && !timedOut && PartySheetV2Camera::IsActive()) return;
            s_shotActive = false;
            if (PartySheetV2Camera::IsActive() && !PartySheetV2::IsVisible()) PartySheetV2Camera::Exit();
            logger::info("StaticPortrait: player shot {}", landed ? "done" : "timed out");
        }
    }

    void RequestInspectShot(RE::Actor* a_actor)
    {
        if (!a_actor) return;
        constexpr bool kFresh = true;
        s_inspect = { a_actor->GetHandle(), Clock::now() + kInspectShotWindow, false, kFresh };
    }

    void PrioritizeShot(RE::Actor* a_actor)
    {
        if (!a_actor) return;
        constexpr bool kFresh = false;
        s_inspect = { a_actor->GetHandle(), Clock::now() + kInspectShotWindow, false, kFresh };
    }

    void OnLoad()
    {
        ++s_generation;
        {
            std::lock_guard lk(s_requestLock);
            s_request.reset();
        }
        s_lastCenter.clear();
        s_seedOnly = true;
        s_talkShotKey.clear();
        s_inspect = {};
        s_shotActive = false;
        std::uint32_t phantasmId = 0;
        {
            std::lock_guard lk(s_phantasmLock);
            if (s_phantasmJob) phantasmId = s_phantasmJob->id;
            s_phantasmJob.reset();
            s_phantasmBackoff.clear();
        }
        PhantasmStills::Cancel(phantasmId);
        std::lock_guard lk(s_cacheLock);
        for (auto it = s_cache.begin(); it != s_cache.end();) {
            if (IsRefKey(it->first)) {
                if (it->second.srv) it->second.srv->Release();
                it = s_cache.erase(it);
            } else {
                ++it;
            }
        }
    }

    void Tick()
    {
        FinishShotWhenDone();
        if (s_taskQueued || s_disabled) return;
        auto* settings = Settings::GetSingleton();
        if (!settings || !AnyoneWantsStatic(*settings)) return;
        const auto now = Clock::now();
        if (now - s_lastTick < kTickInterval) return;
        s_lastTick = now;
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) return;
        s_taskQueued = true;
        tasks->AddTask([]() { Update(); });
    }

    enum FrameWork { kReadBackOrCopy, kReadBackOnly, kCopyOnly };
    void FrameStep(ID3D11DeviceContext* a_context, FrameWork a_work);
    void OnFrameCopy(ID3D11DeviceContext* a_context);

    namespace {

        bool IsWorldBlurred()
        {
            auto* blur = RE::UIBlurManager::GetSingleton();
            return blur && blur->blurCount != 0;
        }

        struct PreUICapture {
            static void thunk(void* a_bsgraphics, std::uint8_t a_flags)
            {
                func(a_bsgraphics, a_flags);
                auto* renderer = RE::BSGraphics::Renderer::GetSingleton();
                if (renderer && !IsWorldBlurred())
                    OnFrameCopy(reinterpret_cast<ID3D11DeviceContext*>(renderer->GetRuntimeData().context));
            }
            static inline REL::Relocation<decltype(thunk)> func;
        };
    }

    void InstallPreUICapture()
    {
        REL::Relocation<std::uintptr_t> site{ REL::RelocationID(35556, 36555), REL::Relocate(0x39F, 0x365) };
        if (*reinterpret_cast<std::uint8_t*>(site.address()) != 0xE8) {
            logger::warn("StaticPortrait: pre UI capture site is patched by another mod, copying at Present instead");
            return;
        }
        PreUICapture::func = SKSE::GetTrampoline().write_call<5>(site.address(), PreUICapture::thunk);
        s_preUIHooked = true;
        logger::info("StaticPortrait: pre UI capture installed");
    }

    void OnFrame(ID3D11DeviceContext* a_context)
    {
        FrameStep(a_context, s_preUIHooked ? kReadBackOnly : kReadBackOrCopy);
    }

    void OnFrameCopy(ID3D11DeviceContext* a_context)
    {
        FrameStep(a_context, kCopyOnly);
    }

    void FrameStep(ID3D11DeviceContext* a_context, FrameWork a_work)
    {
        if (!a_context || s_disabled) return;
        auto* settings = Settings::GetSingleton();
        const bool wanted = settings && AnyoneWantsStatic(*settings);
        if (!wanted && !s_staging && s_shotsInWork == 0) return;
        auto* renderer = RE::BSGraphics::Renderer::GetSingleton();
        if (!renderer) return;
        auto* device = reinterpret_cast<ID3D11Device*>(renderer->GetRuntimeData().forwarder);
        auto* swapChain = reinterpret_cast<IDXGISwapChain*>(renderer->GetRuntimeData().renderWindows[0].swapChain);
        if (!device || !swapChain) return;
        if (a_work != kCopyOnly) UploadFinished(device);

        ID3D11Texture2D* backbuffer = nullptr;
        if (FAILED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backbuffer))) || !backbuffer)
            return;
        D3D11_TEXTURE2D_DESC backDesc{};
        backbuffer->GetDesc(&backDesc);

        if (!IsSupportedFormat(backDesc.Format) || backDesc.SampleDesc.Count > 1) {
            logger::warn("StaticPortrait: backbuffer format {} samples {} not supported, capture off for this session",
                         static_cast<int>(backDesc.Format), backDesc.SampleDesc.Count);
            s_disabled = true;
            backbuffer->Release();
            return;
        }
        s_backW = backDesc.Width;
        s_backH = backDesc.Height;
        s_backFormat = backDesc.Format;

        if (s_staging) {
            if (a_work != kCopyOnly) BuildFromStaging(a_context);
        } else if (wanted && a_work != kReadBackOnly) {
            StartCopy(a_context, device, backbuffer, backDesc);
        }
        backbuffer->Release();
    }
}
