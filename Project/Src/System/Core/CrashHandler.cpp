#include "System/Core/CrashHandler.h"
#include "System/Core/Logger.h"

#include <Windows.h>
#include <DbgHelp.h>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace System::Core
{
    namespace
    {
        std::filesystem::path g_dumpDirectory;
        LPTOP_LEVEL_EXCEPTION_FILTER g_previousFilter = nullptr;

        std::wstring BuildDumpFilename()
        {
            const auto now = std::chrono::system_clock::now();
            const std::time_t rawTime = std::chrono::system_clock::to_time_t(now);
            std::tm localTime{};
            localtime_s(&localTime, &rawTime);

            std::wostringstream oss;
            oss << L"Crash_" << std::put_time(&localTime, L"%Y%m%d_%H%M%S") << L".dmp";
            return oss.str();
        }

        LONG WINAPI UnhandledExceptionCallback(EXCEPTION_POINTERS* exceptionPointers)
        {
            std::error_code ec;
            std::filesystem::create_directories(g_dumpDirectory, ec);

            const std::filesystem::path dumpPath = g_dumpDirectory / BuildDumpFilename();
            HANDLE hFile = ::CreateFileW(
                dumpPath.c_str(),
                GENERIC_WRITE,
                FILE_SHARE_READ,
                nullptr,
                CREATE_ALWAYS,
                FILE_ATTRIBUTE_NORMAL,
                nullptr);

            if (hFile != INVALID_HANDLE_VALUE)
            {
                MINIDUMP_EXCEPTION_INFORMATION dumpInfo{};
                dumpInfo.ThreadId = ::GetCurrentThreadId();
                dumpInfo.ExceptionPointers = exceptionPointers;
                dumpInfo.ClientPointers = FALSE;

                const MINIDUMP_TYPE dumpType = static_cast<MINIDUMP_TYPE>(
                    MiniDumpWithDataSegs |
                    MiniDumpWithHandleData |
                    MiniDumpWithUnloadedModules |
                    MiniDumpWithThreadInfo);

                ::MiniDumpWriteDump(
                    ::GetCurrentProcess(),
                    ::GetCurrentProcessId(),
                    hFile,
                    dumpType,
                    exceptionPointers ? &dumpInfo : nullptr,
                    nullptr,
                    nullptr);

                ::CloseHandle(hFile);
            }

            ENGINE_LOG_FATAL("CrashHandler", "Unhandled exception caught. MiniDump written.");
            Logger::Get().Shutdown();

            return EXCEPTION_EXECUTE_HANDLER;
        }
    } // namespace

    void CrashHandler::Install(const std::filesystem::path& dumpDirectory)
    {
        g_dumpDirectory = dumpDirectory;
        std::error_code ec;
        std::filesystem::create_directories(g_dumpDirectory, ec);
        g_previousFilter = ::SetUnhandledExceptionFilter(&UnhandledExceptionCallback);
    }

    void CrashHandler::Uninstall()
    {
        ::SetUnhandledExceptionFilter(g_previousFilter);
        g_previousFilter = nullptr;
    }
} // namespace System::Core
