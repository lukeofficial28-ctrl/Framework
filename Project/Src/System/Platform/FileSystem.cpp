#include "System/Platform/FileSystem.h"

#include <Windows.h>
#include <iterator>

namespace System::Platform
{
    FileSystem& FileSystem::Get()
    {
        static FileSystem s_instance;
        return s_instance;
    }

    bool FileSystem::Initialize()
    {
        if (m_isInitialized)
        {
            return true;
        }

        std::error_code ec;
        std::filesystem::path resolvedRoot;

        wchar_t exeBuf[MAX_PATH * 4]{};
        const DWORD exeLen = ::GetModuleFileNameW(nullptr, exeBuf, static_cast<DWORD>(std::size(exeBuf)));
        std::filesystem::path exeDir;
        if (exeLen > 0 && exeLen < std::size(exeBuf))
        {
            exeDir = std::filesystem::path(exeBuf).parent_path();
        }

        // 1. Packaged distribution: Assets/ next to executable
        if (!exeDir.empty() && std::filesystem::exists(exeDir / "Assets", ec))
        {
            resolvedRoot = exeDir;
        }
        // 2. Current working directory has Assets/ (e.g., VS debugging with $(ProjectDir))
        else if (std::filesystem::exists("Assets", ec))
        {
            resolvedRoot = std::filesystem::current_path(ec);
        }
        // 3. Current working directory has Project/Assets/
        else if (std::filesystem::exists("Project/Assets", ec))
        {
            resolvedRoot = std::filesystem::current_path(ec) / "Project";
        }
        // 4. Walk up from executable directory (e.g., E:\FW\x64\Debug\Project.exe -> E:\FW\Project)
        else if (!exeDir.empty())
        {
            std::filesystem::path cursor = exeDir;
            for (int depth = 0; depth < 6; ++depth)
            {
                const auto parent = cursor.parent_path();
                if (parent.empty() || parent == cursor)
                {
                    break;
                }
                cursor = parent;
                if (std::filesystem::exists(cursor / "Assets", ec))
                {
                    resolvedRoot = cursor;
                    break;
                }
                if (std::filesystem::exists(cursor / "Project" / "Assets", ec))
                {
                    resolvedRoot = cursor / "Project";
                    break;
                }
            }
        }

        if (resolvedRoot.empty())
        {
            resolvedRoot = !exeDir.empty() ? exeDir : std::filesystem::current_path(ec);
        }

        m_projectRoot = std::filesystem::weakly_canonical(resolvedRoot, ec);
        if (ec || m_projectRoot.empty())
        {
            m_projectRoot = resolvedRoot;
        }

        // Set CWD to Project/ so relative "Assets/..." paths work seamlessly everywhere
        std::filesystem::current_path(m_projectRoot, ec);

        m_assetsDir   = m_projectRoot / "Assets";
        m_userDataDir = m_projectRoot / "UserData";
        m_saveDir     = m_userDataDir / "Save";
        m_settingsDir = m_userDataDir / "Settings";
        m_cacheDir    = m_userDataDir / "Cache";
        m_logsDir     = m_userDataDir / "Logs";

        std::filesystem::create_directories(m_saveDir, ec);
        std::filesystem::create_directories(m_settingsDir, ec);
        std::filesystem::create_directories(m_cacheDir / "Shaders", ec);
        std::filesystem::create_directories(m_logsDir / "ShaderCompile", ec);

        m_isInitialized = true;
        return true;
    }

    std::filesystem::path FileSystem::ResolveAssetPath(const std::filesystem::path& relativeOrAbsolute) const
    {
        if (relativeOrAbsolute.empty() || relativeOrAbsolute.is_absolute())
        {
            return relativeOrAbsolute;
        }
        return m_projectRoot / relativeOrAbsolute;
    }

    std::filesystem::path FileSystem::ResolveUserDataPath(const std::filesystem::path& relativePath) const
    {
        if (relativePath.empty() || relativePath.is_absolute())
        {
            return relativePath;
        }
        return m_userDataDir / relativePath;
    }
} // namespace System::Platform
