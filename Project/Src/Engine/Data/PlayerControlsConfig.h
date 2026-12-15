#pragma once

#include "System/Core/CoreTypes.h"

#include <filesystem>
#include <string>

#include "System/Platform/InputDevice.h"

namespace Engine::Serialization
{
    struct PlayerControlsData
    {
        std::string MoveForward  = "W";
        std::string MoveBackward = "S";
        std::string MoveLeft     = "A";
        std::string MoveRight    = "D";
        std::string Sprint       = "LShift";
        std::string Dodge        = "LShift";
        std::string LightAttack  = "LMB";
        std::string HeavyAttack  = "E";
        std::string LockOn       = "MMB";
        std::string Jump         = "Space";
        std::string Ultimate     = "R";

        f32 CameraSensitivity = 2.4f;
        bool InvertCameraX = false;
        bool InvertCameraY = false;
        bool AutoSwitchLockOn = true;
    };

    // RapidJSON-backed player controls & camera sensitivity configuration
    // stored at Assets/Data/Config/player_controls.json and shared by Editor.exe & Game.exe.
    class PlayerControlsConfig final
    {
    public:
        bool Initialize(const std::filesystem::path& projectRoot);
        bool Reload();
        bool Save() const;
        void ResetToDefaults() noexcept { m_data = PlayerControlsData{}; }

        void ApplyToInput(System::Platform::InputDevice& input) const;

        [[nodiscard]] PlayerControlsData& Data() noexcept { return m_data; }
        [[nodiscard]] const PlayerControlsData& Data() const noexcept { return m_data; }
        [[nodiscard]] const std::filesystem::path& GetFilePath() const noexcept { return m_filePath; }

        [[nodiscard]] static std::string VKToKeyName(u8 vk);
        [[nodiscard]] static bool PollAnyPressedKeyName(std::string& outKeyName);

    private:
        std::filesystem::path m_filePath;
        PlayerControlsData m_data{};
    };
} // namespace Engine::Serialization
