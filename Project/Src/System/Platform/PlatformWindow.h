#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"

#include <Windows.h>
#include <functional>
#include <string>

namespace System::Platform
{
    struct WindowDesc
    {
        std::wstring Title = L"GameEngine";
        u32 Width = 1600;
        u32 Height = 900;
        bool Resizable = true;
        bool StartAsSplash = false;
        u32 SplashWidth = 720;
        u32 SplashHeight = 500;
        i32 SplashCornerRadius = 16;
    };

    class PlatformWindow final : public Core::NonCopyable
    {
    public:
        using MessageHookCallback = std::function<bool(HWND, UINT, WPARAM, LPARAM, LRESULT&)>;
        using ResizeCallback = std::function<void(u32, u32)>;

        PlatformWindow() = default;
        ~PlatformWindow();

        bool Create(HINSTANCE instance, const WindowDesc& desc);
        void Destroy();

        // Transitions a borderless rounded Splash window smoothly to a centered normal app window.
        void SetNormalWindowMode(u32 clientWidth, u32 clientHeight);
        void SetFullscreen(bool fullscreen);
        [[nodiscard]] bool IsFullscreen() const noexcept { return m_isFullscreen; }

        // Returns false when WM_QUIT is received.
        bool PumpMessages();

        void SetTitle(const std::wstring& title);
        void SetMessageHook(MessageHookCallback callback);
        void SetMessageCallback(MessageHookCallback callback) { SetMessageHook(std::move(callback)); }
        void SetResizeCallback(ResizeCallback callback);

        [[nodiscard]] HWND GetHandle() const noexcept { return m_hwnd; }
        [[nodiscard]] u32 GetWidth() const noexcept { return m_width; }
        [[nodiscard]] u32 GetHeight() const noexcept { return m_height; }
        [[nodiscard]] bool IsMinimized() const noexcept { return m_minimized; }

    private:
        static LRESULT CALLBACK StaticWindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
        LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

        HINSTANCE m_instance = nullptr;
        HWND m_hwnd = nullptr;
        std::wstring m_className = L"GameEngineMainWindowClass";
        u32 m_width = 0;
        u32 m_height = 0;
        bool m_minimized = false;
        bool m_isFullscreen = false;
        RECT m_windowedRect{ 100, 100, 1700, 1000 };
        MessageHookCallback m_messageHook;
        ResizeCallback m_resizeCallback;
    };
} // namespace System::Platform

