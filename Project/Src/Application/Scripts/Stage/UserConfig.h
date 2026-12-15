#pragma once

#include "System/Core/CoreTypes.h"

#include <filesystem>

namespace Engine::Audio { class AudioManager; }
#include "System/Platform/PlatformWindow.h"
namespace Engine::Rendering { class PostProcessSystem; }

namespace Game
{
    class GameCamera;

    enum class GameLanguage : Engine::u8
    {
        Japanese = 0,
        English  = 1
    };

    struct UserSettingsData
    {
        GameLanguage Language = GameLanguage::Japanese;
        Engine::f32 HUDScale = 1.0f;
        bool ShowControlHints = false;

        Engine::f32 MasterVolume = 1.0f;
        Engine::f32 BGMVolume = 0.75f;
        Engine::f32 SEVolume = 0.85f;

        bool BloomEnabled = true;
        Engine::f32 BloomIntensity = 0.45f;
        bool FXAAEnabled = true;
        bool Fullscreen = false;

        Engine::f32 CameraSensX = 0.0024f;
        Engine::f32 CameraSensY = 0.0020f;
        Engine::f32 BaseFOV = 60.0f;
        bool InvertX = false;
        bool InvertY = false;
        bool EnableDynamicFOV = true;
    };

    // Persists & restores all user audio, graphics, display, and camera settings
    // to Assets/Data/Save/settings.json.
    class UserConfig final
    {
    public:
        void Initialize(const std::filesystem::path& projectRoot);
        bool Load();
        bool Save() const;

        void CaptureFromSystems(
            const Engine::Audio::AudioManager& audio,
            const Engine::Rendering::PostProcessSystem& postProcess,
            const System::Platform::PlatformWindow& window,
            const GameCamera& camera) noexcept;

        void ApplyToSystems(
            Engine::Audio::AudioManager& audio,
            Engine::Rendering::PostProcessSystem& postProcess,
            System::Platform::PlatformWindow& window,
            GameCamera& camera,
            bool applyFullscreen = true) const;

        [[nodiscard]] UserSettingsData& Data() noexcept { return m_data; }
        [[nodiscard]] const UserSettingsData& Data() const noexcept { return m_data; }

    private:
        std::filesystem::path m_filePath;
        UserSettingsData m_data{};
    };
} // namespace Game
