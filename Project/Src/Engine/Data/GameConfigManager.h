#pragma once

#include "Engine/Data/Config/CombatConfigData.h"
#include "Engine/Data/Config/GameplayConfigData.h"

#include <filesystem>

namespace Engine::Serialization
{
    class GameConfigManager final
    {
    public:
        bool LoadAll(const std::filesystem::path& projectRoot);
        bool ReloadAll();

        [[nodiscard]] const EngineRuntimeConfig& GetEngine() const noexcept { return m_engine; }
        [[nodiscard]] const CombatConfig& GetCombat() const noexcept { return m_combat; }
        [[nodiscard]] const PlayerConfig& GetPlayer() const noexcept { return m_player; }
        [[nodiscard]] const CameraConfig& GetCamera() const noexcept { return m_camera; }
        [[nodiscard]] const GameFlowConfig& GetGameFlow() const noexcept { return m_gameFlow; }
        [[nodiscard]] const VisualThemeConfig& GetVisualTheme() const noexcept { return m_visualTheme; }
        [[nodiscard]] const AudioConfig& GetAudio() const noexcept { return m_audio; }
        [[nodiscard]] const InputConfig& GetInput() const noexcept { return m_input; }
        [[nodiscard]] u32 GetReloadCount() const noexcept { return m_reloadCount; }

    private:
        void LoadEngineConfig();
        void LoadCombatConfig();
        void LoadPlayerConfig();
        void LoadCameraConfig();
        void LoadGameFlowConfig();
        void LoadVisualThemeConfig();
        void LoadAudioConfig();
        void LoadInputConfig();

        std::filesystem::path m_projectRoot;
        EngineRuntimeConfig m_engine{};
        CombatConfig m_combat{};
        PlayerConfig m_player{};
        CameraConfig m_camera{};
        GameFlowConfig m_gameFlow{};
        VisualThemeConfig m_visualTheme{};
        AudioConfig m_audio{};
        InputConfig m_input{};
        u32 m_reloadCount = 0;
    };
} // namespace Engine::Serialization
