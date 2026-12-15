#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsDevice.h"

#include <Windows.h>
#include <d3d12.h>
#include <filesystem>
#include <string>

struct ImFont;

namespace Engine::UI
{
    struct UIFontSet
    {
        ImFont* Small     = nullptr; // 14px crisp label/keycap
        ImFont* Body      = nullptr; // 18px clean UI body
        ImFont* Subhead   = nullptr; // 24px button/section title
        ImFont* Display   = nullptr; // 34px heading / damage / banner
        ImFont* Large     = nullptr; // 54px combo digits / titles
        ImFont* Hero      = nullptr; // 84px rank stamp / hero logo
        ImFont* Telemetry = nullptr; // 16px crisp monospace numeric
    };

    // Standalone Runtime UI Backend (Dear ImGui Win32 + DX12 + Japanese/SF Fonts + Splash Screen).
    // Compiled in ALL build configurations (Debug, Release, Shipping) so that Title, Combat HUD,
    // Pause, Settings, Result, and Splash screens render identically even when WITH_EDITOR=0.
    class UiBackend final : public System::Core::NonCopyable
    {
    public:
        UiBackend() = default;
        ~UiBackend();

        bool Initialize(
            HWND hwnd,
            System::RHI::GraphicsDevice& graphicsDevice,
            bool enableEditorDocking,
            const std::filesystem::path& iniFilePath = {});
        void Shutdown();

        [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized; }
        [[nodiscard]] bool WantsMouseCapture() const noexcept;
        [[nodiscard]] bool WantsKeyboardCapture() const noexcept;
        [[nodiscard]] const UIFontSet& GetFontSet() const noexcept { return m_fontSet; }

        bool HandleWin32Message(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& outResult);

        void BeginFrame();
        void RenderDrawData(ID3D12GraphicsCommandList* commandList);

        void RenderSplashFrame(
            System::RHI::GraphicsDevice& graphicsDevice,
            f32 progress,
            const std::string& statusText,
            const std::filesystem::path& splashImagePath,
            const char* subtitleText = nullptr);

    private:
        System::RHI::GraphicsDevice* m_graphicsDevice = nullptr;
        System::RHI::ComPtr<ID3D12Resource> m_splashTexture;
        System::RHI::DescriptorAllocation m_splashSRV{};
        UIFontSet m_fontSet{};
        std::string m_iniFilePathStorage;
        bool m_splashLoadAttempted = false;
        bool m_initialized = false;
    };
} // namespace Engine::UI
