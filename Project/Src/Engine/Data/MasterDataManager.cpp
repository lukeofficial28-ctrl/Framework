#include "Engine/Data/MasterDataManager.h"
#include "Engine/Animation/DefaultAnimations.h"
#include "System/Core/Logger.h"
#include "System/Serialization/JsonCodec.h"
#include "Engine/Data/TimelineSerializer.h"

namespace Engine::Serialization
{
    bool MasterDataManager::Initialize(const std::filesystem::path& projectRoot)
    {
        m_projectRoot = projectRoot;
        m_playerJsonPath = m_projectRoot / "Assets" / "Data" / "Characters" / "Player.json";
        m_enemyJsonPath = m_projectRoot / "Assets" / "Data" / "Characters" / "EnemyWarrior.json";
        m_watchedTimestamps.clear();
        m_pollAccumulatorSec = 0.0f;
        return ReloadAll();
    }

    bool MasterDataManager::ReloadAll()
    {
        const bool pOk = LoadPlayerMasterData();
        const bool eOk = LoadEnemyMasterData();
        LoadReferencedTimelines();

        // Snapshot initial timestamps
        HasFileChanged(m_playerJsonPath);
        HasFileChanged(m_enemyJsonPath);
        for (const auto& route : m_playerData.ComboRoutes)
        {
            HasFileChanged(m_projectRoot / route.TimelinePath);
        }
        HasFileChanged(m_projectRoot / m_enemyWarriorData.AttackTimelinePath);

        return pOk || eOk;
    }

    bool MasterDataManager::PollHotReload(f32 deltaTimeSec)
    {
        m_pollAccumulatorSec += deltaTimeSec;
        if (m_pollAccumulatorSec < 0.50f)
        {
            return false;
        }
        m_pollAccumulatorSec = 0.0f;

        bool reloadedAny = false;
        if (HasFileChanged(m_playerJsonPath))
        {
            if (LoadPlayerMasterData())
            {
                reloadedAny = true;
                ++m_hotReloadCount;
                ENGINE_LOG_INFO("HotReload", "Auto-reloaded Player.json (live parameters updated).");
            }
        }
        if (HasFileChanged(m_enemyJsonPath))
        {
            if (LoadEnemyMasterData())
            {
                reloadedAny = true;
                ++m_hotReloadCount;
                ENGINE_LOG_INFO("HotReload", "Auto-reloaded EnemyWarrior.json (live parameters updated).");
            }
        }

        for (const auto& route : m_playerData.ComboRoutes)
        {
            const auto tlFullPath = m_projectRoot / route.TimelinePath;
            if (HasFileChanged(tlFullPath))
            {
                Animation::AnimationClipTimeline tl{};
                if (TimelineSerializer::LoadTimeline(tlFullPath, tl))
                {
                    m_timelines[route.TimelinePath] = std::move(tl);
                    reloadedAny = true;
                    ++m_hotReloadCount;
                    ENGINE_LOG_INFO("HotReload", "Auto-reloaded timeline JSON: " + route.TimelinePath);
                }
            }
        }

        const auto enemyTlPath = m_projectRoot / m_enemyWarriorData.AttackTimelinePath;
        if (HasFileChanged(enemyTlPath))
        {
            Animation::AnimationClipTimeline tl{};
            if (TimelineSerializer::LoadTimeline(enemyTlPath, tl))
            {
                m_timelines[m_enemyWarriorData.AttackTimelinePath] = std::move(tl);
                reloadedAny = true;
                ++m_hotReloadCount;
                ENGINE_LOG_INFO("HotReload", "Auto-reloaded enemy timeline JSON: " + m_enemyWarriorData.AttackTimelinePath);
            }
        }

        return reloadedAny;
    }

    bool MasterDataManager::HasFileChanged(const std::filesystem::path& path)
    {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec))
        {
            return false;
        }
        const auto currentWriteTime = std::filesystem::last_write_time(path, ec);
        if (ec)
        {
            return false;
        }

        const std::string key = path.string();
        const auto it = m_watchedTimestamps.find(key);
        if (it == m_watchedTimestamps.end())
        {
            m_watchedTimestamps[key] = currentWriteTime;
            return false;
        }
        if (it->second != currentWriteTime)
        {
            it->second = currentWriteTime;
            return true;
        }
        return false;
    }

    bool MasterDataManager::LoadPlayerMasterData()
    {
        System::Serialization::JsonDocument doc;
        if (!doc.LoadFromFile(m_playerJsonPath))
        {
            // Fallback defaults
            m_playerData = {};
            m_playerData.ComboRoutes = {
                { "Slash01", "Player_Slash_01", "Assets/Data/Timelines/tl_player_slash_01.json", 18, 30, "Slash02" },
                { "Slash02", "Player_Slash_02", "Assets/Data/Timelines/tl_player_slash_02.json", 0, 999, "" }
            };
            return false;
        }

        PlayerMasterData data{};
        data.MaxHP = doc.GetFloat("maxHP", data.MaxHP);
        data.MaxStamina = doc.GetFloat("maxStamina", data.MaxStamina);
        data.StaminaRegenPerSec = doc.GetFloat("staminaRegenPerSec", data.StaminaRegenPerSec);
        data.DodgeStaminaCost = doc.GetFloat("dodgeStaminaCost", data.DodgeStaminaCost);
        data.AttackStaminaCost = doc.GetFloat("attackStaminaCost", data.AttackStaminaCost);
        data.SprintStaminaPerSec = doc.GetFloat("sprintStaminaPerSec", data.SprintStaminaPerSec);
        data.MoveSpeed = doc.GetFloat("moveSpeed", data.MoveSpeed);
        data.SprintSpeed = doc.GetFloat("sprintSpeed", data.SprintSpeed);
        data.DodgeSpeed = doc.GetFloat("dodgeSpeed", data.DodgeSpeed);
        data.DodgeInvincibleSec = doc.GetFloat("dodgeInvincibleSec", data.DodgeInvincibleSec);
        data.BaseAttackPower = doc.GetFloat("baseAttackPower", data.BaseAttackPower);

        const auto& root = doc.Raw();
        if (root.HasMember("comboRoutes") && root["comboRoutes"].IsArray())
        {
            for (const auto& rObj : root["comboRoutes"].GetArray())
            {
                if (!rObj.IsObject())
                {
                    continue;
                }
                ComboRouteDef route{};
                if (rObj.HasMember("state") && rObj["state"].IsString()) route.StateName = rObj["state"].GetString();
                if (rObj.HasMember("clipName") && rObj["clipName"].IsString()) route.ClipName = rObj["clipName"].GetString();
                if (rObj.HasMember("timelinePath") && rObj["timelinePath"].IsString()) route.TimelinePath = rObj["timelinePath"].GetString();
                if (rObj.HasMember("comboWindowStartFrame") && rObj["comboWindowStartFrame"].IsInt()) route.ComboWindowStartFrame = rObj["comboWindowStartFrame"].GetInt();
                if (rObj.HasMember("comboTransitionFrame") && rObj["comboTransitionFrame"].IsInt()) route.ComboTransitionFrame = rObj["comboTransitionFrame"].GetInt();
                if (rObj.HasMember("nextState") && rObj["nextState"].IsString()) route.NextState = rObj["nextState"].GetString();
                data.ComboRoutes.push_back(std::move(route));
            }
        }

        if (data.ComboRoutes.empty())
        {
            data.ComboRoutes = {
                { "Slash01", "Player_Slash_01", "Assets/Data/Timelines/tl_player_slash_01.json", 18, 30, "Slash02" },
                { "Slash02", "Player_Slash_02", "Assets/Data/Timelines/tl_player_slash_02.json", 0, 999, "" }
            };
        }

        m_playerData = std::move(data);
        ENGINE_LOG_INFO("MasterData", "Loaded Player.json (MaxHP=" + std::to_string(static_cast<int>(m_playerData.MaxHP)) +
            ", Stamina=" + std::to_string(static_cast<int>(m_playerData.MaxStamina)) +
            ", i-frame=" + std::to_string(m_playerData.DodgeInvincibleSec) + "s)");
        return true;
    }

    bool MasterDataManager::LoadEnemyMasterData()
    {
        System::Serialization::JsonDocument doc;
        if (!doc.LoadFromFile(m_enemyJsonPath))
        {
            m_enemyWarriorData = {};
            return false;
        }

        EnemyMasterData data{};
        data.MaxHP = doc.GetFloat("maxHP", data.MaxHP);
        data.BaseAttackPower = doc.GetFloat("baseAttackPower", data.BaseAttackPower);
        data.AggroRange = doc.GetFloat("aggroRange", data.AggroRange);
        data.AttackRange = doc.GetFloat("attackRange", data.AttackRange);
        data.MoveSpeed = doc.GetFloat("moveSpeed", data.MoveSpeed);
        data.AttackCooldown = doc.GetFloat("attackCooldown", data.AttackCooldown);
        data.AttackClipName = doc.GetString("attackClipName", data.AttackClipName);
        data.AttackTimelinePath = doc.GetString("attackTimelinePath", data.AttackTimelinePath);

        m_enemyWarriorData = std::move(data);
        ENGINE_LOG_INFO("MasterData", "Loaded EnemyWarrior.json (MaxHP=" + std::to_string(static_cast<int>(m_enemyWarriorData.MaxHP)) +
            ", ATK=" + std::to_string(static_cast<int>(m_enemyWarriorData.BaseAttackPower)) + ")");
        return true;
    }

    void MasterDataManager::LoadReferencedTimelines()
    {
        for (const auto& route : m_playerData.ComboRoutes)
        {
            if (route.TimelinePath.empty())
            {
                continue;
            }
            Animation::AnimationClipTimeline tl{};
            const auto fullPath = m_projectRoot / route.TimelinePath;
            if (TimelineSerializer::LoadTimeline(fullPath, tl))
            {
                m_timelines[route.TimelinePath] = std::move(tl);
            }
        }

        if (!m_enemyWarriorData.AttackTimelinePath.empty())
        {
            Animation::AnimationClipTimeline tl{};
            const auto fullPath = m_projectRoot / m_enemyWarriorData.AttackTimelinePath;
            if (TimelineSerializer::LoadTimeline(fullPath, tl))
            {
                m_timelines[m_enemyWarriorData.AttackTimelinePath] = std::move(tl);
            }
        }
    }

    const Animation::AnimationClipTimeline* MasterDataManager::FindTimelineByPath(const std::string& relativePath) const noexcept
    {
        const auto it = m_timelines.find(relativePath);
        return (it != m_timelines.end()) ? &it->second : nullptr;
    }
} // namespace Engine::Serialization
