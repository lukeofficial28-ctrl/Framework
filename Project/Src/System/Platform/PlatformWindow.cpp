#include "System/Platform/PlatformWindow.h"
#include "System/Core/Logger.h"
#include "../../../Resources/resource.h"

#include <algorithm>

namespace System::Platform
{
    PlatformWindow::~PlatformWindow()
    {
        Destroy();
    }

    bool PlatformWindow::Create(HINSTANCE instance, const WindowDesc& desc)
    {
        m_instance = instance;
        m_width = desc.StartAsSplash ? desc.SplashWidth : desc.Width;
        m_height = desc.StartAsSplash ? desc.SplashHeight : desc.Height;

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(WNDCLASSEXW);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &PlatformWindow::StaticWindowProc;
        wc.hInstance = m_instance;
        wc.hIcon = static_cast<HICON>(::LoadImageW(
            m_instance,
            MAKEINTRESOURCEW(IDI_APP_ICON),
            IMAGE_ICON,
            ::GetSystemMetrics(SM_CXICON),
            ::GetSystemMetrics(SM_CYICON),
            LR_DEFAULTCOLOR | LR_SHARED));
        wc.hIconSm = static_cast<HICON>(::LoadImageW(
            m_instance,
            MAKEINTRESOURCEW(IDI_APP_ICON),
            IMAGE_ICON,
            ::GetSystemMetrics(SM_CXSMICON),
            ::GetSystemMetrics(SM_CYSMICON),
            LR_DEFAULTCOLOR | LR_SHARED));
        wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = static_cast<HBRUSH>(::GetStockObject(BLACK_BRUSH));
        wc.lpszClassName = m_className.c_str();

        if (!::RegisterClassExW(&wc))
        {
            const DWORD err = ::GetLastError();
            if (err != ERROR_CLASS_ALREADY_EXISTS)
            {
                ENGINE_LOG_ERROR("Platform", "Failed to register Win32 window class.");
                return false;
            }
        }

        if (desc.StartAsSplash)
        {
            const int screenW = ::GetSystemMetrics(SM_CXSCREEN);
            const int screenH = ::GetSystemMetrics(SM_CYSCREEN);
            const int sw = static_cast<int>(m_width);
            const int sh = static_cast<int>(m_height);
            const int posX = std::max(0, (screenW - sw) / 2);
            const int posY = std::max(0, (screenH - sh) / 2);

            m_hwnd = ::CreateWindowExW(
                0,
                m_className.c_str(),
                desc.Title.c_str(),
                WS_POPUP,
                posX,
                posY,
                sw,
                sh,
                nullptr,
                nullptr,
                m_instance,
                this);

            if (!m_hwnd)
            {
                ENGINE_LOG_ERROR("Platform", "Failed to create Win32 splash window.");
                return false;
            }

            const int diameter = std::max(2, desc.SplashCornerRadius * 2);
            HRGN hRgn = ::CreateRoundRectRgn(0, 0, sw + 1, sh + 1, diameter, diameter);
            ::SetWindowRgn(m_hwnd, hRgn, TRUE);
        }
        else
        {
            DWORD style = WS_OVERLAPPEDWINDOW;
            if (!desc.Resizable)
            {
                style &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);
            }

            RECT rect{ 0, 0, static_cast<LONG>(m_width), static_cast<LONG>(m_height) };
            ::AdjustWindowRect(&rect, style, FALSE);

            int winW = rect.right - rect.left;
            int winH = rect.bottom - rect.top;
            RECT workArea{};
            int workX = 0;
            int workY = 0;
            int workW = ::GetSystemMetrics(SM_CXSCREEN);
            int workH = ::GetSystemMetrics(SM_CYSCREEN);
            if (::SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0))
            {
                workX = workArea.left;
                workY = workArea.top;
                workW = workArea.right - workArea.left;
                workH = workArea.bottom - workArea.top;
            }
            const bool maximizeToWorkArea = (winW >= workW && winH >= workH);
            winW = std::min(winW, workW);
            winH = std::min(winH, workH);
            const int posX = workX + std::max(0, (workW - winW) / 2);
            const int posY = workY + std::max(0, (workH - winH) / 2);

            m_hwnd = ::CreateWindowExW(
                0,
                m_className.c_str(),
                desc.Title.c_str(),
                style,
                posX,
                posY,
                winW,
                winH,
                nullptr,
                nullptr,
                m_instance,
                this);

            if (!m_hwnd)
            {
                ENGINE_LOG_ERROR("Platform", "Failed to create Win32 window.");
                return false;
            }

            ::ShowWindow(m_hwnd, maximizeToWorkArea ? SW_MAXIMIZE : SW_SHOW);
            ::UpdateWindow(m_hwnd);
            RECT cli{};
            ::GetClientRect(m_hwnd, &cli);
            m_width = static_cast<u32>(std::max<LONG>(1, cli.right - cli.left));
            m_height = static_cast<u32>(std::max<LONG>(1, cli.bottom - cli.top));
            return true;
        }

        ::ShowWindow(m_hwnd, SW_SHOW);
        ::UpdateWindow(m_hwnd);
        return true;
    }

    void PlatformWindow::SetNormalWindowMode(u32 clientWidth, u32 clientHeight)
    {
        if (!m_hwnd)
        {
            return;
        }

        ::SetWindowRgn(m_hwnd, nullptr, TRUE);
        ::SetWindowLongW(m_hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);

        RECT rect{ 0, 0, static_cast<LONG>(clientWidth), static_cast<LONG>(clientHeight) };
        ::AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);

        int winW = rect.right - rect.left;
        int winH = rect.bottom - rect.top;

        HMONITOR monitor = ::MonitorFromWindow(m_hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{};
        mi.cbSize = sizeof(MONITORINFO);
        int workX = 0;
        int workY = 0;
        int workW = ::GetSystemMetrics(SM_CXSCREEN);
        int workH = ::GetSystemMetrics(SM_CYSCREEN);
        if (::GetMonitorInfoW(monitor, &mi))
        {
            workX = mi.rcWork.left;
            workY = mi.rcWork.top;
            workW = mi.rcWork.right - mi.rcWork.left;
            workH = mi.rcWork.bottom - mi.rcWork.top;
        }

        const bool maximizeToWorkArea = (winW >= workW && winH >= workH);
        winW = std::min(winW, workW);
        winH = std::min(winH, workH);
        const int posX = workX + std::max(0, (workW - winW) / 2);
        const int posY = workY + std::max(0, (workH - winH) / 2);

        ::SetWindowPos(m_hwnd, HWND_NOTOPMOST, posX, posY, winW, winH, SWP_SHOWWINDOW | SWP_FRAMECHANGED);
        if (maximizeToWorkArea)
        {
            ::ShowWindow(m_hwnd, SW_MAXIMIZE);
        }

        RECT cli{};
        ::GetClientRect(m_hwnd, &cli);
        const u32 actualW = static_cast<u32>(std::max<LONG>(1, cli.right - cli.left));
        const u32 actualH = static_cast<u32>(std::max<LONG>(1, cli.bottom - cli.top));
        m_width = actualW;
        m_height = actualH;

        if (m_resizeCallback)
        {
            m_resizeCallback(m_width, m_height);
        }

        ::SetForegroundWindow(m_hwnd);
        ::SetFocus(m_hwnd);
    }

    void PlatformWindow::SetFullscreen(bool fullscreen)
    {
        if (!m_hwnd || m_isFullscreen == fullscreen)
        {
            return;
        }

        if (fullscreen)
        {
            ::GetWindowRect(m_hwnd, &m_windowedRect);
            HMONITOR monitor = ::MonitorFromWindow(m_hwnd, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi{};
            mi.cbSize = sizeof(MONITORINFO);
            ::GetMonitorInfoW(monitor, &mi);

            ::SetWindowRgn(m_hwnd, nullptr, TRUE);
            ::SetWindowLongW(m_hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
            ::SetWindowPos(
                m_hwnd,
                HWND_TOP,
                mi.rcMonitor.left,
                mi.rcMonitor.top,
                mi.rcMonitor.right - mi.rcMonitor.left,
                mi.rcMonitor.bottom - mi.rcMonitor.top,
                SWP_FRAMECHANGED | SWP_SHOWWINDOW);
            m_isFullscreen = true;
        }
        else
        {
            ::SetWindowLongW(m_hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
            ::SetWindowPos(
                m_hwnd,
                HWND_NOTOPMOST,
                m_windowedRect.left,
                m_windowedRect.top,
                std::max<LONG>(640, m_windowedRect.right - m_windowedRect.left),
                std::max<LONG>(360, m_windowedRect.bottom - m_windowedRect.top),
                SWP_FRAMECHANGED | SWP_SHOWWINDOW);
            m_isFullscreen = false;
        }

        RECT cli{};
        ::GetClientRect(m_hwnd, &cli);
        const u32 newW = static_cast<u32>(std::max<LONG>(1, cli.right - cli.left));
        const u32 newH = static_cast<u32>(std::max<LONG>(1, cli.bottom - cli.top));
        m_width = newW;
        m_height = newH;
        if (m_resizeCallback)
        {
            m_resizeCallback(m_width, m_height);
        }
    }

    void PlatformWindow::Destroy()
    {
        if (m_hwnd)
        {
            ::DestroyWindow(m_hwnd);
            m_hwnd = nullptr;
        }
        if (m_instance)
        {
            ::UnregisterClassW(m_className.c_str(), m_instance);
            m_instance = nullptr;
        }
    }

    bool PlatformWindow::PumpMessages()
    {
        MSG msg{};
        while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
            {
                return false;
            }
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }
        return true;
    }

    void PlatformWindow::SetTitle(const std::wstring& title)
    {
        if (m_hwnd)
        {
            ::SetWindowTextW(m_hwnd, title.c_str());
        }
    }

    void PlatformWindow::SetMessageHook(MessageHookCallback callback)
    {
        m_messageHook = std::move(callback);
    }

    void PlatformWindow::SetResizeCallback(ResizeCallback callback)
    {
        m_resizeCallback = std::move(callback);
    }

    LRESULT CALLBACK PlatformWindow::StaticWindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        PlatformWindow* self = nullptr;
        if (msg == WM_NCCREATE)
        {
            auto* createStruct = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = static_cast<PlatformWindow*>(createStruct->lpCreateParams);
            ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        else
        {
            self = reinterpret_cast<PlatformWindow*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }

        if (self)
        {
            return self->HandleMessage(hwnd, msg, wParam, lParam);
        }
        return ::DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    LRESULT PlatformWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        if (m_messageHook)
        {
            LRESULT hookedResult = 0;
            if (m_messageHook(hwnd, msg, wParam, lParam, hookedResult))
            {
                return hookedResult;
            }
        }

        switch (msg)
        {
        case WM_SIZE:
        {
            m_minimized = (wParam == SIZE_MINIMIZED);
            const u32 newWidth = LOWORD(lParam);
            const u32 newHeight = HIWORD(lParam);
            if (!m_minimized && newWidth > 0 && newHeight > 0 &&
                (newWidth != m_width || newHeight != m_height))
            {
                m_width = newWidth;
                m_height = newHeight;
                if (m_resizeCallback)
                {
                    m_resizeCallback(m_width, m_height);
                }
            }
            return 0;
        }
        case WM_DESTROY:
            ::PostQuitMessage(0);
            return 0;
        default:
            break;
        }

        return ::DefWindowProcW(hwnd, msg, wParam, lParam);
    }
} // namespace System::Platform
