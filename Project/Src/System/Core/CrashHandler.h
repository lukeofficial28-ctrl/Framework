#pragma once

#include <filesystem>

namespace System::Core
{
    class CrashHandler final
    {
    public:
        static void Install(const std::filesystem::path& dumpDirectory);
        static void Uninstall();
    };
} // namespace System::Core

