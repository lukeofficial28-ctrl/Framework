#pragma once

#include "Engine/Animation/Skeleton.h"
#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace Engine::Serialization
{
    struct ComboRouteDef
    {
        std::string StateName = "Slash01";
        std::string ClipName = "Player_Slash_01";
        std::string TimelinePath = "Assets/Data/Timelines/tl_player_slash_01.json";
        i32 ComboWindowStartFrame = 18;
        i32 ComboTransitionFrame = 30;
        std::string NextState = "Slash02";
    };

    struct PlayerMasterData
    {
        f32 MaxHP = 120.0f;
        f32 MaxStamina = 100.0f;
        f32 StaminaRegenPerSec = 26.0f;
        f32 DodgeStaminaCost = 25.0f;
        f32 AttackStaminaCost = 14.0f;
        f32 SprintStaminaPerSec = 18.0f;
        f32 MoveSpeed = 5.2f;
        f32 SprintSpeed = 8.4f;
        f32 DodgeSpeed = 12.0f;
        f32 DodgeInvincibleSec = 0.35f;
        f32 BaseAttackPower = 26.0f;
        std::vector<ComboRouteDef> ComboRoutes;
    };

    struct EnemyMasterData
    {
        f32 MaxHP = 130.0f;
        f32 BaseAttackPower = 18.0f;
        f32 AggroRange = 12.5f;
        f32 AttackRange = 2.3f;
        f32 MoveSpeed = 2.9f;
        f32 AttackCooldown = 2.2f;
        std::string AttackClipName = "Enemy_Attack_01";
        std::string AttackTimelinePath = "Assets/Data/Timelines/tl_enemy_attack_01.json";
    };

    class MasterDataManager final : public System::Core::NonCopyable
    {
    public:
        bool Initialize(const std::filesystem::path& projectRoot);

        // Checks tracked JSON files periodically and reloads them automatically if modified on disk.
        // Returns true if any master data or timeline file was hot-reloaded this tick.
        bool PollHotReload(f32 deltaTimeSec);

        bool ReloadAll();

        [[nodiscard]] const PlayerMasterData& GetPlayerData() const noexcept { return m_playerData; }
        [[nodiscard]] const EnemyMasterData& GetEnemyWarriorData() const noexcept { return m_enemyWarriorData; }
        [[nodiscard]] const Animation::AnimationClipTimeline* FindTimelineByPath(const std::string& relativePath) const noexcept;
        [[nodiscard]] u32 GetHotReloadCount() const noexcept { return m_hotReloadCount; }

    private:
        bool LoadPlayerMasterData();
        bool LoadEnemyMasterData();
        void LoadReferencedTimelines();
        bool HasFileChanged(const std::filesystem::path& path);

        std::filesystem::path m_projectRoot;
        std::filesystem::path m_playerJsonPath;
        std::filesystem::path m_enemyJsonPath;

        PlayerMasterData m_playerData{};
        EnemyMasterData m_enemyWarriorData{};
        std::unordered_map<std::string, Animation::AnimationClipTimeline> m_timelines;
        std::unordered_map<std::string, std::filesystem::file_time_type> m_watchedTimestamps;

        f32 m_pollAccumulatorSec = 0.0f;
        u32 m_hotReloadCount = 0;
    };
} // namespace Engine::Serialization
