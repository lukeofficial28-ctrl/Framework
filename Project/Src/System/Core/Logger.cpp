#include "System/Core/Logger.h"

#include <Windows.h>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace System::Core
{
    Logger& Logger::Get()
    {
        static Logger instance;
        return instance;
    }

    Logger::~Logger()
    {
        Shutdown();
    }

    bool Logger::Initialize(const std::filesystem::path& logDirectory)
    {
        std::scoped_lock lock(m_mutex);
        if (m_initialized)
        {
            return true;
        }

        std::error_code ec;
        std::filesystem::create_directories(logDirectory, ec);

        const std::string fileName = "Engine_" + BuildTimestampString(true) + ".log";
        m_logFilePath = logDirectory / fileName;
        m_fileStream.open(m_logFilePath, std::ios::out | std::ios::trunc);
        m_initialized = true;

        return m_fileStream.is_open();
    }

    void Logger::Shutdown()
    {
        std::scoped_lock lock(m_mutex);
        if (!m_initialized)
        {
            return;
        }

        if (m_fileStream.is_open())
        {
            m_fileStream.flush();
            m_fileStream.close();
        }
        m_initialized = false;
    }

    void Logger::SetMinLevel(LogLevel minLevel) noexcept
    {
        std::scoped_lock lock(m_mutex);
        m_minLevel = minLevel;
    }

    void Logger::Log(LogLevel level, std::string_view category, std::string_view message)
    {
        std::scoped_lock lock(m_mutex);
        if (static_cast<u8>(level) < static_cast<u8>(m_minLevel))
        {
            return;
        }

        LogEntry entry;
        entry.Level = level;
        entry.Timestamp = BuildTimestampString(false);
        entry.Category = std::string(category);
        entry.Message = std::string(message);

        std::string formatted;
        formatted.reserve(entry.Timestamp.size() + entry.Category.size() + entry.Message.size() + 24);
        formatted.append("[").append(entry.Timestamp).append("][")
                 .append(LevelToString(level)).append("][")
                 .append(entry.Category).append("] ")
                 .append(entry.Message).append("\n");

        if (m_fileStream.is_open())
        {
            m_fileStream << formatted;
            m_fileStream.flush();
        }

        // Convert UTF-8 log line to UTF-16 for OutputDebugStringW
        const int wideLen = ::MultiByteToWideChar(
            CP_UTF8, 0, formatted.c_str(), static_cast<int>(formatted.size()), nullptr, 0);
        if (wideLen > 0)
        {
            std::wstring wide(static_cast<std::size_t>(wideLen), L'\0');
            ::MultiByteToWideChar(
                CP_UTF8, 0, formatted.c_str(), static_cast<int>(formatted.size()), wide.data(), wideLen);
            ::OutputDebugStringW(wide.c_str());
        }

        if (m_history.size() >= kMaxHistoryEntries)
        {
            m_history.pop_front();
        }
        m_history.push_back(std::move(entry));
    }

    std::vector<LogEntry> Logger::GetHistorySnapshot() const
    {
        std::scoped_lock lock(m_mutex);
        return { m_history.begin(), m_history.end() };
    }

    void Logger::ClearHistory()
    {
        std::scoped_lock lock(m_mutex);
        m_history.clear();
    }

    const char* Logger::LevelToString(LogLevel level) noexcept
    {
        switch (level)
        {
        case LogLevel::Trace:   return "TRACE";
        case LogLevel::Debug:   return "DEBUG";
        case LogLevel::Info:    return "INFO ";
        case LogLevel::Warning: return "WARN ";
        case LogLevel::Error:   return "ERROR";
        case LogLevel::Fatal:   return "FATAL";
        default:                return "UNKWN";
        }
    }

    std::string Logger::BuildTimestampString(bool forFilename)
    {
        const auto now = std::chrono::system_clock::now();
        const std::time_t rawTime = std::chrono::system_clock::to_time_t(now);
        std::tm localTime{};
        localtime_s(&localTime, &rawTime);

        std::ostringstream oss;
        if (forFilename)
        {
            oss << std::put_time(&localTime, "%Y%m%d_%H%M%S");
        }
        else
        {
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                now.time_since_epoch()) % 1000;
            oss << std::put_time(&localTime, "%H:%M:%S")
                << '.' << std::setw(3) << std::setfill('0') << ms.count();
        }
        return oss.str();
    }
} // namespace System::Core
