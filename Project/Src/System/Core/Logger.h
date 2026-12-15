#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"

#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace System::Core
{
    enum class LogLevel : u8
    {
        Trace = 0,
        Debug,
        Info,
        Warning,
        Error,
        Fatal
    };

    struct LogEntry
    {
        LogLevel Level = LogLevel::Info;
        std::string Timestamp;
        std::string Category;
        std::string Message;
    };

    class Logger final : public NonCopyable
    {
    public:
        static Logger& Get();

        bool Initialize(const std::filesystem::path& logDirectory);
        void Shutdown();

        void Log(LogLevel level, std::string_view category, std::string_view message);
        void SetMinLevel(LogLevel minLevel) noexcept;
        [[nodiscard]] LogLevel GetMinLevel() const noexcept { return m_minLevel; }

        [[nodiscard]] std::vector<LogEntry> GetHistorySnapshot() const;
        void ClearHistory();

        [[nodiscard]] static const char* LevelToString(LogLevel level) noexcept;

    private:
        Logger() = default;
        ~Logger();

        static std::string BuildTimestampString(bool forFilename);

        mutable std::mutex m_mutex;
        std::ofstream m_fileStream;
        std::deque<LogEntry> m_history;
        std::filesystem::path m_logFilePath;
        LogLevel m_minLevel =
#if ENGINE_DEBUG
            LogLevel::Trace;
#elif ENGINE_RELEASE
            LogLevel::Debug;
#else
            LogLevel::Info;
#endif
        static constexpr std::size_t kMaxHistoryEntries = 2048;
        bool m_initialized = false;
    };
} // namespace System::Core

#define ENGINE_LOG_TRACE(category, msg)   ::System::Core::Logger::Get().Log(::System::Core::LogLevel::Trace, category, msg)
#define ENGINE_LOG_DEBUG(category, msg)   ::System::Core::Logger::Get().Log(::System::Core::LogLevel::Debug, category, msg)
#define ENGINE_LOG_INFO(category, msg)    ::System::Core::Logger::Get().Log(::System::Core::LogLevel::Info, category, msg)
#define ENGINE_LOG_WARN(category, msg)    ::System::Core::Logger::Get().Log(::System::Core::LogLevel::Warning, category, msg)
#define ENGINE_LOG_ERROR(category, msg)   ::System::Core::Logger::Get().Log(::System::Core::LogLevel::Error, category, msg)
#define ENGINE_LOG_FATAL(category, msg)   ::System::Core::Logger::Get().Log(::System::Core::LogLevel::Fatal, category, msg)

