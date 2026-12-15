#pragma once

#include "System/Core/BuildConfig.h"

#if WITH_EDITOR

#include "Application/Scripts/Character/CharacterBase.h"
#include "Engine/Rendering/MeshLibrary.h"
#include "Engine/Data/ActionLibrary.h"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace Editor
{
    struct DataValidationIssue
    {
        enum class Severity : unsigned char
        {
            Warning = 0,
            Error = 1
        };

        Severity Level = Severity::Warning;
        std::string Category;
        std::string AssetPath;
        std::string Message;
    };

    class DataDiagnosticsWindow final
    {
    public:
        void ValidateAll(
            const Game::CharacterLibrary& characterLibrary,
            const Engine::Serialization::ActionLibrary& actionLibrary,
            Engine::Rendering::MeshLibrary& meshLibrary);

        void Draw(
            const Game::CharacterLibrary& characterLibrary,
            Engine::Serialization::ActionLibrary& actionLibrary,
            Engine::Rendering::MeshLibrary& meshLibrary,
            const std::function<void()>& reloadMasterDataCallback);

        [[nodiscard]] std::size_t GetErrorCount() const noexcept { return m_errorCount; }
        [[nodiscard]] std::size_t GetWarningCount() const noexcept { return m_warningCount; }

    private:
        void PushIssue(
            DataValidationIssue::Severity level,
            std::string category,
            std::string assetPath,
            std::string message);

        std::vector<DataValidationIssue> m_issues;
        std::size_t m_errorCount = 0;
        std::size_t m_warningCount = 0;
        bool m_hasScannedOnce = false;
        int m_filterSeverity = 0; // 0: All, 1: Errors only, 2: Warnings only
        char m_searchFilter[128]{};
    };
} // namespace Editor

#endif // WITH_EDITOR
