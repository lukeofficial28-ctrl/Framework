#pragma once

#include "System/Core/BuildConfig.h"

#include <filesystem>
#include <string>

namespace System::Platform
{
    // Centralizes Project/Assets and Project/UserData directory discovery across
    // Visual Studio runs (working dir = Project/), direct exe launches (x64/Debug/Project.exe),
    // and packaged distributions (Assets/ adjacent to executable).
    class FileSystem final : public Core::NonCopyable
    {
    public:
        static FileSystem& Get();

        bool Initialize();

        [[nodiscard]] const std::filesystem::path& GetProjectRoot() const noexcept { return m_projectRoot; }
        [[nodiscard]] const std::filesystem::path& GetAssetsDir() const noexcept { return m_assetsDir; }
        [[nodiscard]] const std::filesystem::path& GetUserDataDir() const noexcept { return m_userDataDir; }
        [[nodiscard]] const std::filesystem::path& GetSaveDir() const noexcept { return m_saveDir; }
        [[nodiscard]] const std::filesystem::path& GetSettingsDir() const noexcept { return m_settingsDir; }
        [[nodiscard]] const std::filesystem::path& GetCacheDir() const noexcept { return m_cacheDir; }
        [[nodiscard]] const std::filesystem::path& GetLogsDir() const noexcept { return m_logsDir; }

        [[nodiscard]] std::filesystem::path ResolveAssetPath(const std::filesystem::path& relativeOrAbsolute) const;
        [[nodiscard]] std::filesystem::path ResolveUserDataPath(const std::filesystem::path& relativePath) const;

    private:
        FileSystem() = default;

        std::filesystem::path m_projectRoot;
        std::filesystem::path m_assetsDir;
        std::filesystem::path m_userDataDir;
        std::filesystem::path m_saveDir;
        std::filesystem::path m_settingsDir;
        std::filesystem::path m_cacheDir;
        std::filesystem::path m_logsDir;
        bool m_isInitialized = false;
    };
} // namespace System::Platform
