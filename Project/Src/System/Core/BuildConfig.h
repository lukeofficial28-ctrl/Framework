#pragma once

#ifndef ENGINE_DEBUG
#define ENGINE_DEBUG 0
#endif

#ifndef ENGINE_RELEASE
#define ENGINE_RELEASE 0
#endif

#ifndef ENGINE_SHIPPING
#define ENGINE_SHIPPING 0
#endif

#ifndef ENABLE_EDITOR
#define ENABLE_EDITOR 0
#endif

#ifndef WITH_EDITOR
#define WITH_EDITOR ENABLE_EDITOR
#endif

#ifndef ENABLE_PROFILER
#define ENABLE_PROFILER 0
#endif

#ifndef ENABLE_D3D12_DEBUG_LAYER
#define ENABLE_D3D12_DEBUG_LAYER 0
#endif

#include <cstdlib>

namespace System::Core
{
    class NonCopyable
    {
    public:
        NonCopyable() = default;
        ~NonCopyable() = default;

        NonCopyable(const NonCopyable&) = delete;
        NonCopyable& operator=(const NonCopyable&) = delete;
        NonCopyable(NonCopyable&&) = default;
        NonCopyable& operator=(NonCopyable&&) = default;
    };

    inline constexpr const char* GetBuildConfigurationName() noexcept
    {
#if ENGINE_DEBUG
        return "Debug";
#elif ENGINE_RELEASE
        return "Release";
#elif ENGINE_SHIPPING
        return "Shipping";
#else
        return "Unknown";
#endif
    }
} // namespace System::Core

#if ENGINE_DEBUG || ENGINE_RELEASE
#define FW_DEBUG_BREAK() __debugbreak()
#else
#define FW_DEBUG_BREAK() ((void)0)
#endif

