#include "Application/GameApplication.h"

#include <Windows.h>
#include <objbase.h>
#include <cwchar>

int WINAPI wWinMain(
    _In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE /*hPrevInstance*/,
    _In_ LPWSTR lpCmdLine,
    _In_ int /*nShowCmd*/)
{
    // Prevent Windows DWM DPI bitmap stretching/zooming at 1920x1080 on scaled displays
    ::SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    Game::LaunchOptions options{};
    if (lpCmdLine != nullptr)
    {
        if (std::wcsstr(lpCmdLine, L"--editor-smoke-test") != nullptr)
        {
            options.BootInEditorMode = true;
            options.MaxFrames = 30;
        }
        else if (std::wcsstr(lpCmdLine, L"--ex-smoke-test") != nullptr)
        {
            options.BootDirectlyToExStage = true;
            options.MaxFrames = 60;
        }
        else if (std::wcsstr(lpCmdLine, L"--smoke-test") != nullptr)
        {
            options.MaxFrames = 30;
        }

        if (std::wcsstr(lpCmdLine, L"--editor") != nullptr)
        {
            options.BootInEditorMode = true;
        }
    }

    Game::GameApplication app;
    int exitCode = -1;
    if (app.Initialize(hInstance, options))
    {
        exitCode = app.Run();
    }
    app.Shutdown();

    ::CoUninitialize();
    return exitCode;
}
