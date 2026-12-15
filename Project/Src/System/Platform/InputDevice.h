#pragma once

#include "System/Core/CoreTypes.h"

#include <Windows.h>
#include <array>
#include <string>
#include <unordered_map>
#include <vector>

namespace System::Platform
{
    enum class MouseButton : u8
    {
        Left = 0,
        Right = 1,
        Middle = 2
    };

    enum class CursorLockMode : u8
    {
        Unlocked = 0, // Cursor visible, unclipped, absolute position
        Confined,     // Cursor visible, clipped to client rect
        Locked        // Cursor hidden, clipped & centered, raw relative delta
    };

    class InputDevice final
    {
    public:
        InputDevice() = default;
        ~InputDevice();

        void Initialize(HWND hwnd);
        void Shutdown();

        // Forward Win32 messages (WM_INPUT, WM_KEYDOWN, WM_L/R/MBUTTONDOWN, WM_MOUSEWHEEL, WM_ACTIVATEAPP, WM_SETCURSOR)
        bool ProcessMessage(UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& outResult) noexcept;

        void Update(HWND hwnd);
        void OnMouseWheel(i32 wheelDelta) noexcept;
        void ApplyActionBindings(const std::unordered_map<std::string, std::vector<std::string>>& bindings);
        void SetActionBindings(const std::string& action, const std::vector<std::string>& keyNames);

        // OS Cursor Lock & Raw Mouse Control (ported & enhanced from FrameworkDx12 CursorController + InputDevice)
        void SetCursorLockMode(CursorLockMode mode);
        [[nodiscard]] CursorLockMode GetCursorLockMode() const noexcept { return m_cursorLockMode; }
        [[nodiscard]] bool IsCursorLocked() const noexcept { return m_cursorLockMode == CursorLockMode::Locked && m_isWindowFocused; }
        [[nodiscard]] bool IsCursorVisible() const noexcept { return m_cursorVisible; }
        [[nodiscard]] bool IsWindowFocused() const noexcept { return m_isWindowFocused; }
        void RequestMouseActionGuardUntilRelease() noexcept;
        [[nodiscard]] bool IsMouseActionSuppressed() const noexcept { return m_suppressMouseActionsUntilRelease; }

        [[nodiscard]] bool IsKeyDown(u8 vkCode) const noexcept;
        [[nodiscard]] bool IsKeyTriggered(u8 vkCode) const noexcept;
        [[nodiscard]] bool IsKeyReleased(u8 vkCode) const noexcept;

        [[nodiscard]] bool IsActionDown(const std::string& action, u8 fallbackVk = 0) const noexcept;
        [[nodiscard]] bool IsActionTriggered(const std::string& action, u8 fallbackVk = 0) const noexcept;
        [[nodiscard]] bool IsActionReleased(const std::string& action, u8 fallbackVk = 0) const noexcept;

        [[nodiscard]] bool IsMouseDown(MouseButton button) const noexcept;
        [[nodiscard]] bool IsMouseTriggered(MouseButton button) const noexcept;
        [[nodiscard]] bool IsMouseReleased(MouseButton button) const noexcept;

        [[nodiscard]] f32 GetMouseX() const noexcept { return m_mouseX; }
        [[nodiscard]] f32 GetMouseY() const noexcept { return m_mouseY; }
        [[nodiscard]] f32 GetMouseDeltaX() const noexcept { return m_mouseDeltaX; }
        [[nodiscard]] f32 GetMouseDeltaY() const noexcept { return m_mouseDeltaY; }
        [[nodiscard]] f32 GetWheelDelta() const noexcept { return m_wheelDelta; }

        [[nodiscard]] static u8 KeyNameToVK(const std::string& keyName) noexcept;

    private:
        void RegisterRawMouseInput(HWND hwnd) noexcept;
        void ApplyOsCursorVisibility(bool visible) noexcept;
        bool GetEffectiveClipScreenRect(RECT& outScreenRect) const noexcept;
        void RefreshCursorClip() noexcept;
        void CenterCursorInClipRect() noexcept;
        void ApplyOsCursorState() noexcept;
        void OnWindowFocusChanged(bool focused) noexcept;

        HWND m_hwnd = nullptr;
        bool m_rawMouseRegistered = false;
        bool m_isWindowFocused = true;
        bool m_cursorVisible = true;
        CursorLockMode m_cursorLockMode = CursorLockMode::Unlocked;
        i32 m_suppressDeltaFrames = 0;
        bool m_suppressMouseActionsUntilRelease = false;

        std::array<u8, 256> m_currentKeys{};
        std::array<u8, 256> m_previousKeys{};
        std::array<u8, 256> m_triggeredKeys{};
        std::array<u8, 256> m_latchedKeyTriggers{};

        std::array<u8, 3> m_currentMouse{};
        std::array<u8, 3> m_previousMouse{};
        std::array<u8, 3> m_triggeredMouse{};
        std::array<u8, 3> m_latchedMouseTriggers{};

        std::unordered_map<std::string, std::vector<u8>> m_actionBindings;

        i32 m_rawDeltaAccumX = 0;
        i32 m_rawDeltaAccumY = 0;
        f32 m_mouseX = 0.0f;
        f32 m_mouseY = 0.0f;
        f32 m_mouseDeltaX = 0.0f;
        f32 m_mouseDeltaY = 0.0f;
        f32 m_wheelDelta = 0.0f;
        i32 m_pendingWheelDelta = 0;
        bool m_hasPreviousMousePos = false;
    };
} // namespace System::Platform

