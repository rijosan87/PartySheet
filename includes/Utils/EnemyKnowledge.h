#pragma once

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace EnemyKnowledge {
    enum class Stage : std::uint8_t { None = 0, Basic = 1, Stats = 2, Traits = 3, Resists = 4 };

    struct Entry {
        Stage         stage = Stage::None;
        std::uint32_t inspectCount = 0;
        float         firstStudiedDay = 0.0f;
    };

    inline constexpr std::uint32_t kRecordType = 'KNOW';
    inline constexpr std::uint32_t kRecordVersion = 1;

    void RecordInspect(RE::ActorHandle a_actor, Stage a_stage);

    void RecordKill(RE::Actor* a_victim, RE::Actor* a_killer);

    bool IsLearned(RE::Actor* a_actor);

    bool ResistsKnown(RE::Actor* a_actor);

    std::vector<std::string> TypeKeysOf(RE::Actor* a_actor);

    Stage GetStage(const std::vector<std::string>& a_keys);

    void ForEach(const std::function<void(std::string_view, const Entry&)>& a_fn);

    using StudyListener = void (*)(std::string_view a_key, Stage a_old, Stage a_new);
    void AddStudyListener(StudyListener a_fn);

    void OnGameSave(SKSE::SerializationInterface* a_serde);
    void LoadRecord(SKSE::SerializationInterface* a_serde, std::uint32_t a_version, std::uint32_t a_length);
    void Clear();
}
