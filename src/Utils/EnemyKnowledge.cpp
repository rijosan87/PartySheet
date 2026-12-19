#include "../../includes/Utils/EnemyKnowledge.h"
#include "../../includes/LocalizationManager.h"
#include "../../includes/Settings.h"
#include "../../includes/Utils/ResistVerdicts.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <mutex>
#include <tuple>
#include <unordered_map>

namespace EnemyKnowledge {

    namespace {
        constexpr std::uint32_t kMaxEntries = 4096;
        constexpr std::uint32_t kMaxKeyBytes = 256;
        constexpr std::uint32_t kMinEntryBytes = 14;
        constexpr std::uint8_t  kHighestStage = static_cast<std::uint8_t>(Stage::Resists);

        constexpr std::string_view kKeywordPrefix = "kw:";
        constexpr std::string_view kRacePrefix = "race:";
        constexpr std::string_view kBestiaryPrefix = "Bestiary";

        std::unordered_map<std::string, Entry> s_entries;
        std::vector<StudyListener>             s_listeners;
        std::mutex                             s_lock;
        bool                                   s_capWarned = false;

        void WarnCapOnce() {
            if (s_capWarned) return;
            s_capWarned = true;
            logger::warn("[Knowledge] {} studied types reached, new types are not recorded", kMaxEntries);
        }

        float DaysPassed() {
            auto* calendar = RE::Calendar::GetSingleton();
            return calendar ? calendar->GetDaysPassed() : 0.0f;
        }

        bool IsValidKey(const std::string& a_key) {
            if (a_key.empty() || a_key.size() > kMaxKeyBytes) return false;
            const std::string_view key(a_key);
            if (key.starts_with(kKeywordPrefix)) return key.size() > kKeywordPrefix.size();
            if (key.starts_with(kRacePrefix)) return key.size() > kRacePrefix.size();
            return false;
        }

        void MergeInto(std::unordered_map<std::string, Entry>& a_map, std::string&& a_key, const Entry& a_entry) {
            auto [it, added] = a_map.try_emplace(std::move(a_key), a_entry);
            if (added) return;
            Entry& kept = it->second;
            kept.stage = std::max(kept.stage, a_entry.stage);
            const std::uint64_t sum = static_cast<std::uint64_t>(kept.inspectCount) + a_entry.inspectCount;
            kept.inspectCount = static_cast<std::uint32_t>(std::min<std::uint64_t>(sum, std::numeric_limits<std::uint32_t>::max()));
            kept.firstStudiedDay = std::min(kept.firstStudiedDay, a_entry.firstStudiedDay);
        }

        using Raised = std::vector<std::tuple<std::string, Stage, Stage>>;

        Raised ApplyStudy(const std::vector<std::string>& a_keys, Stage a_stage, bool a_countInspect) {
            Raised raised;
            const float today = DaysPassed();

            std::lock_guard lock(s_lock);
            for (const auto& key : a_keys) {
                auto it = s_entries.find(key);
                if (it == s_entries.end()) {
                    if (s_entries.size() >= kMaxEntries) {
                        WarnCapOnce();
                        continue;
                    }
                    it = s_entries.emplace(key, Entry{ Stage::None, 0, today }).first;
                }
                Entry& entry = it->second;
                if (a_countInspect && entry.inspectCount < std::numeric_limits<std::uint32_t>::max()) ++entry.inspectCount;
                if (a_stage > entry.stage) {
                    raised.emplace_back(key, entry.stage, a_stage);
                    entry.stage = a_stage;
                }
            }
            return raised;
        }

        void NotifyRaised(const Raised& a_raised) {
            if (a_raised.empty()) return;
            std::vector<StudyListener> listeners;
            {
                std::lock_guard lock(s_lock);
                listeners = s_listeners;
            }
            for (const auto& [key, oldStage, newStage] : a_raised) {
                logger::debug("[Knowledge] {} studied to stage {}", key, static_cast<int>(newStage));
                for (auto listener : listeners) listener(key, oldStage, newStage);
            }
        }

        bool GatingOn() { return Settings::GetSingleton()->requireAlteration != 0; }

        bool HasSomethingToShow(RE::Actor* a_actor) {
            const auto summary = ResistVerdicts::Summary(ResistVerdicts::Collect(a_actor, true), 2, 2);
            return !summary.weak.empty() || !summary.resists.empty();
        }

        void AnnounceIfLearned(RE::Actor* a_actor, const Raised& a_raised) {
            if (!GatingOn()) return;
            const bool learned = std::ranges::any_of(a_raised, [](const auto& a_entry) {
                return std::get<2>(a_entry) == Stage::Resists;
            });
            if (!learned || !HasSomethingToShow(a_actor)) return;
            auto*       race = a_actor->GetRace();
            const char* raceName = race ? race->GetFullName() : nullptr;
            std::string text = LocalizationManager::Get("InspectCard.WeaknessesLearned");
            if (auto at = text.find("%1"); at != std::string::npos) text.replace(at, 2, raceName && *raceName ? raceName : a_actor->GetDisplayFullName());
            RE::SendHUDMessage::ShowHUDMessage(text.c_str());
        }

        bool IsPlayerSide(RE::Actor* a_actor) {
            if (!a_actor) return false;
            if (a_actor->IsPlayerRef() || a_actor->IsPlayerTeammate()) return true;
            const auto commander = a_actor->GetCommandingActor();
            return commander && (commander->IsPlayerRef() || commander->IsPlayerTeammate());
        }
    }

    std::vector<std::string> TypeKeysOf(RE::Actor* a_actor) {
        std::vector<std::string> keys;
        if (!a_actor || a_actor->IsPlayerRef()) return keys;

        if (auto* base = a_actor->GetActorBase()) {
            for (std::uint32_t i = 0; i < base->numKeywords; ++i) {
                auto*       keyword = base->keywords[i];
                const char* editorID = keyword ? keyword->GetFormEditorID() : nullptr;
                if (!editorID) continue;
                const std::string_view id(editorID);
                if (id.size() > kBestiaryPrefix.size() && id.starts_with(kBestiaryPrefix) &&
                    id.size() + kKeywordPrefix.size() <= kMaxKeyBytes)
                    keys.push_back(std::string(kKeywordPrefix) + std::string(id));
            }
        }
        if (!keys.empty()) return keys;

        if (a_actor->HasKeywordString("ActorTypeNPC")) return keys;

        auto* race = a_actor->GetRace();
        auto* file = race ? race->GetFile(0) : nullptr;
        if (!file) return keys;
        const std::string plugin(file->GetFilename());
        if (plugin.empty()) return keys;

        char localID[16];
        std::snprintf(localID, sizeof(localID), "|0x%X", race->GetLocalFormID());
        std::string key = std::string(kRacePrefix) + plugin + localID;
        if (key.size() <= kMaxKeyBytes) keys.push_back(std::move(key));
        return keys;
    }

    void RecordInspect(RE::ActorHandle a_actor, Stage a_stage) {
        if (a_stage == Stage::None) return;
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) return;

        tasks->AddTask([a_actor, a_stage]() {
            const auto actor = a_actor.get();
            if (!actor) return;
            const auto keys = TypeKeysOf(actor.get());
            if (keys.empty()) return;
            const auto raised = ApplyStudy(keys, a_stage, true);
            NotifyRaised(raised);
            AnnounceIfLearned(actor.get(), raised);
        });
    }

    void RecordKill(RE::Actor* a_victim, RE::Actor* a_killer) {
        if (!a_victim || !IsPlayerSide(a_killer)) return;
        const auto keys = TypeKeysOf(a_victim);
        if (keys.empty()) return;
        logger::debug("[Knowledge] kill of {} by {}", a_victim->GetName(), a_killer->GetName());
        const auto raised = ApplyStudy(keys, Stage::Resists, false);
        NotifyRaised(raised);
        AnnounceIfLearned(a_victim, raised);
    }

    bool IsLearned(RE::Actor* a_actor) {
        const auto keys = TypeKeysOf(a_actor);
        return !keys.empty() && GetStage(keys) >= Stage::Resists;
    }

    bool ResistsKnown(RE::Actor* a_actor) {
        if (!GatingOn()) return true;
        return TypeKeysOf(a_actor).empty() || IsLearned(a_actor);
    }

    Stage GetStage(const std::vector<std::string>& a_keys) {
        Stage best = Stage::None;
        std::lock_guard lock(s_lock);
        for (const auto& key : a_keys) {
            if (auto it = s_entries.find(key); it != s_entries.end()) best = std::max(best, it->second.stage);
        }
        return best;
    }

    void ForEach(const std::function<void(std::string_view, const Entry&)>& a_fn) {
        if (!a_fn) return;
        std::vector<std::pair<std::string, Entry>> copy;
        {
            std::lock_guard lock(s_lock);
            copy.assign(s_entries.begin(), s_entries.end());
        }
        for (const auto& [key, entry] : copy) a_fn(key, entry);
    }

    void AddStudyListener(StudyListener a_fn) {
        if (!a_fn) return;
        std::lock_guard lock(s_lock);
        s_listeners.push_back(a_fn);
    }

    void Clear() {
        std::lock_guard lock(s_lock);
        s_entries.clear();
        s_capWarned = false;
    }

    namespace {
        class RecordReader {
        public:
            RecordReader(SKSE::SerializationInterface* a_serde, std::uint32_t a_length) :
                serde(a_serde), remaining(a_length) {}

            template <class T>
            bool Read(T& a_value) {
                return ReadBytes(std::addressof(a_value), sizeof(T));
            }

            bool ReadBytes(void* a_dst, std::uint32_t a_size) {
                if (!serde || a_size > remaining) return false;
                const std::uint32_t read = serde->ReadRecordData(a_dst, a_size);
                if (read > remaining) return false;
                remaining -= read;
                return read == a_size;
            }

            bool ReadKey(std::string& a_out) {
                std::uint32_t size = 0;
                if (!Read(size) || size > kMaxKeyBytes || size > remaining) return false;
                a_out.resize(size);
                return size == 0 || ReadBytes(a_out.data(), size);
            }

            std::uint32_t Remaining() const { return remaining; }

        private:
            SKSE::SerializationInterface* serde;
            std::uint32_t                 remaining;
        };

        template <class T>
        bool WriteChecked(SKSE::SerializationInterface* a_serde, const T& a_value) {
            return a_serde && a_serde->WriteRecordData(std::addressof(a_value), sizeof(T));
        }

        bool WriteStringChecked(SKSE::SerializationInterface* a_serde, const std::string& a_str) {
            const std::uint32_t size = static_cast<std::uint32_t>(a_str.length());
            if (!WriteChecked(a_serde, size)) return false;
            return size == 0 || a_serde->WriteRecordData(a_str.data(), size);
        }

        bool ReadKnowledgeRecord(SKSE::SerializationInterface* a_serde, std::uint32_t a_length,
                                 std::unordered_map<std::string, Entry>& a_out) {
            RecordReader  reader(a_serde, a_length);
            std::uint32_t count = 0;
            if (!reader.Read(count)) {
                logger::error("[Knowledge] record too short for the entry count");
                return false;
            }
            if (count > kMaxEntries || count > reader.Remaining() / kMinEntryBytes) {
                logger::error("[Knowledge] entry count {} does not fit, cap {}, {} bytes left", count, kMaxEntries, reader.Remaining());
                return false;
            }
            a_out.reserve(count);

            for (std::uint32_t i = 0; i < count; ++i) {
                std::string   key;
                std::uint8_t  stage = 0;
                Entry         entry;
                if (!reader.ReadKey(key) || !reader.Read(stage) || !reader.Read(entry.inspectCount) ||
                    !reader.Read(entry.firstStudiedDay)) {
                    logger::error("[Knowledge] entry {} of {} is cut short", i, count);
                    return false;
                }

                const char* reason = nullptr;
                if (!IsValidKey(key)) reason = "bad key";
                else if (stage < 1 || stage > kHighestStage) reason = "stage out of range";
                else if (!std::isfinite(entry.firstStudiedDay)) reason = "day is not a number";
                if (reason) {
                    logger::warn("[Knowledge] dropped saved entry '{}', {}", key, reason);
                    continue;
                }
                entry.stage = static_cast<Stage>(stage);
                MergeInto(a_out, std::move(key), entry);
            }

            if (reader.Remaining() != 0) {
                logger::error("[Knowledge] {} trailing bytes after {} entries", reader.Remaining(), count);
                return false;
            }
            return true;
        }
    }

    void OnGameSave(SKSE::SerializationInterface* a_serde) {
        if (!a_serde) return;

        std::lock_guard lock(s_lock);
        if (s_entries.empty()) return;

        if (s_entries.size() > kMaxEntries) {
            logger::error("[Knowledge] save skipped, {} entries exceeds cap {}", s_entries.size(), kMaxEntries);
            return;
        }
        for (const auto& [key, entry] : s_entries) {
            const auto stage = static_cast<std::uint8_t>(entry.stage);
            if (!IsValidKey(key) || stage < 1 || stage > kHighestStage || !std::isfinite(entry.firstStudiedDay)) {
                logger::error("[Knowledge] save skipped, entry '{}' is out of range", key);
                return;
            }
        }

        if (!a_serde->OpenRecord(kRecordType, kRecordVersion)) {
            logger::error("[Knowledge] failed to open the cosave record");
            return;
        }

        const std::uint32_t count = static_cast<std::uint32_t>(s_entries.size());
        if (!WriteChecked(a_serde, count)) {
            logger::error("[Knowledge] save failed, entry count");
            return;
        }
        for (const auto& [key, entry] : s_entries) {
            const auto stage = static_cast<std::uint8_t>(entry.stage);
            const bool ok = WriteStringChecked(a_serde, key) && WriteChecked(a_serde, stage) &&
                            WriteChecked(a_serde, entry.inspectCount) && WriteChecked(a_serde, entry.firstStudiedDay);
            if (!ok) {
                logger::error("[Knowledge] save failed at entry '{}'", key);
                return;
            }
        }
        logger::info("[Knowledge] saved {} studied types, v{}", count, kRecordVersion);
    }

    void LoadRecord(SKSE::SerializationInterface* a_serde, std::uint32_t a_version, std::uint32_t a_length) {
        if (a_version < 1 || a_version > kRecordVersion) {
            logger::warn("[Knowledge] unsupported cosave version {}", a_version);
            return;
        }

        std::unordered_map<std::string, Entry> loaded;
        if (!ReadKnowledgeRecord(a_serde, a_length, loaded)) {
            logger::error("[Knowledge] rejected a malformed cosave record, v{} {} bytes", a_version, a_length);
            return;
        }

        std::lock_guard lock(s_lock);
        s_entries = std::move(loaded);
        logger::info("[Knowledge] loaded {} studied types, v{}", s_entries.size(), a_version);
    }
}
