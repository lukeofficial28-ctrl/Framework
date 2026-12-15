#include "System/Platform/InputDevice.h"

#include <algorithm>
#include <cctype>

namespace System::Platform
{
    InputDevice::~InputDevice()
    {
        Shutdown();
    }

    void InputDevice::RegisterRawMouseInput(HWND hwnd) noexcept
    {
        if (!hwnd || m_rawMouseRegistered)
        {
            return;
        }
        RAWINPUTDEVICE rid{};
        rid.usUsagePage = 0x01; // HID_USAGE_PAGE_GENERIC
        rid.usUsage = 0x02;     // HID_USAGE_GENERIC_MOUSE
        rid.dwFlags = 0;
        rid.hwndTarget = hwnd;
        if (::RegisterRawInputDevices(&rid, 1, sizeof(rid)))
        {
            m_rawMouseRegistered = true;
        }
    }

    void InputDevice::Initialize(HWND hwnd)
    {
        m_hwnd = hwnd;
        m_rawMouseRegistered = false;
        m_isWindowFocused = (hwnd != nullptr) && (::GetForegroundWindow() == hwnd) && !::IsIconic(hwnd);
        m_cursorLockMode = CursorLockMode::Unlocked;
        m_cursorVisible = true;
        m_suppressDeltaFrames = 0;
        m_suppressMouseActionsUntilRelease = false;
        m_rawDeltaAccumX = 0;
        m_rawDeltaAccumY = 0;
        m_triggeredKeys.fill(0);
        m_latchedKeyTriggers.fill(0);
        m_triggeredMouse.fill(0);
        m_latchedMouseTriggers.fill(0);
        RegisterRawMouseInput(hwnd);
    }

    void InputDevice::Shutdown()
    {
        ::ClipCursor(nullptr);
        m_cursorLockMode = CursorLockMode::Unlocked;
        m_suppressMouseActionsUntilRelease = false;
        if (!m_cursorVisible)
        {
            ApplyOsCursorVisibility(true);
        }
    }

    void InputDevice::ApplyOsCursorVisibility(bool visible) noexcept
    {
        m_cursorVisible = visible;
        if (visible)
        {
            int guard = 0;
            while (::ShowCursor(TRUE) < 0 && guard < 32) { ++guard; }
            ::SetCursor(::LoadCursorW(nullptr, IDC_ARROW));
        }
        else
        {
            int guard = 0;
            while (::ShowCursor(FALSE) >= 0 && guard < 32) { ++guard; }
            ::SetCursor(nullptr);
        }
    }

    bool InputDevice::GetEffectiveClipScreenRect(RECT& outScreenRect) const noexcept
    {
        if (!m_hwnd || !::IsWindow(m_hwnd) || ::IsIconic(m_hwnd))
        {
            return false;
        }
        RECT clientRc{};
        if (!::GetClientRect(m_hwnd, &clientRc))
        {
            return false;
        }
        if ((clientRc.right - clientRc.left) <= 4 || (clientRc.bottom - clientRc.top) <= 4)
        {
            return false;
        }
        POINT lt{ clientRc.left, clientRc.top };
        POINT rb{ clientRc.right, clientRc.bottom };
        if (!::ClientToScreen(m_hwnd, &lt) || !::ClientToScreen(m_hwnd, &rb))
        {
            return false;
        }
        outScreenRect = { lt.x, lt.y, rb.x, rb.y };
        if ((outScreenRect.right - outScreenRect.left) > 8 && (outScreenRect.bottom - outScreenRect.top) > 8)
        {
            ::InflateRect(&outScreenRect, -1, -1);
        }
        return true;
    }

    void InputDevice::RefreshCursorClip() noexcept
    {
        if (!m_isWindowFocused || m_cursorLockMode == CursorLockMode::Unlocked)
        {
            ::ClipCursor(nullptr);
            return;
        }
        RECT clipRc{};
        if (GetEffectiveClipScreenRect(clipRc))
        {
            ::ClipCursor(&clipRc);
        }
        else
        {
            ::ClipCursor(nullptr);
        }
    }

    void InputDevice::CenterCursorInClipRect() noexcept
    {
        RECT clipRc{};
        if (GetEffectiveClipScreenRect(clipRc))
        {
            const int cx = (clipRc.left + clipRc.right) / 2;
            const int cy = (clipRc.top + clipRc.bottom) / 2;
            ::SetCursorPos(cx, cy);
        }
    }

    void InputDevice::ApplyOsCursorState() noexcept
    {
        if (!m_isWindowFocused || m_cursorLockMode == CursorLockMode::Unlocked)
        {
            ::ClipCursor(nullptr);
            ApplyOsCursorVisibility(true);
            m_suppressDeltaFrames = 2;
            m_rawDeltaAccumX = 0;
            m_rawDeltaAccumY = 0;
            m_mouseDeltaX = 0.0f;
            m_mouseDeltaY = 0.0f;
            return;
        }

        if (m_cursorLockMode == CursorLockMode::Confined)
        {
            ApplyOsCursorVisibility(true);
            RefreshCursorClip();
            m_suppressDeltaFrames = 2;
            return;
        }

        // CursorLockMode::Locked
        ApplyOsCursorVisibility(false);
        RefreshCursorClip();
        CenterCursorInClipRect();
        m_suppressDeltaFrames = 2;
        m_rawDeltaAccumX = 0;
        m_rawDeltaAccumY = 0;
        m_mouseDeltaX = 0.0f;
        m_mouseDeltaY = 0.0f;
        m_hasPreviousMousePos = false;
    }

    void InputDevice::SetCursorLockMode(CursorLockMode mode)
    {
        if (m_cursorLockMode == mode)
        {
            return;
        }
        const CursorLockMode prevMode = m_cursorLockMode;
        m_cursorLockMode = mode;

        if (prevMode == CursorLockMode::Locked && mode == CursorLockMode::Unlocked)
        {
            ::ClipCursor(nullptr);
            if (m_isWindowFocused)
            {
                CenterCursorInClipRect();
            }
            ApplyOsCursorVisibility(true);
            m_suppressDeltaFrames = 2;
            m_rawDeltaAccumX = 0;
            m_rawDeltaAccumY = 0;
            m_mouseDeltaX = 0.0f;
            m_mouseDeltaY = 0.0f;
            m_hasPreviousMousePos = false;
            return;
        }

        if (prevMode != CursorLockMode::Locked && mode == CursorLockMode::Locked)
        {
            RequestMouseActionGuardUntilRelease();
        }

        ApplyOsCursorState();
    }

    void InputDevice::RequestMouseActionGuardUntilRelease() noexcept
    {
        if ((::GetAsyncKeyState(VK_LBUTTON) & 0x8000) ||
            (::GetAsyncKeyState(VK_RBUTTON) & 0x8000) ||
            (::GetAsyncKeyState(VK_MBUTTON) & 0x8000))
        {
            m_suppressMouseActionsUntilRelease = true;
            m_triggeredMouse.fill(0);
            m_latchedMouseTriggers.fill(0);
        }
    }

    void InputDevice::OnWindowFocusChanged(bool focused) noexcept
    {
        if (m_isWindowFocused == focused)
        {
            return;
        }
        m_isWindowFocused = focused;
        if (!focused)
        {
            ::ClipCursor(nullptr);
            ApplyOsCursorVisibility(true);
            m_mouseDeltaX = 0.0f;
            m_mouseDeltaY = 0.0f;
            m_rawDeltaAccumX = 0;
            m_rawDeltaAccumY = 0;
            m_latchedKeyTriggers.fill(0);
            m_latchedMouseTriggers.fill(0);
            m_hasPreviousMousePos = false;
        }
        else
        {
            m_suppressDeltaFrames = 2;
            ApplyOsCursorState();
        }
    }

    bool InputDevice::ProcessMessage(UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& outResult) noexcept
    {
        switch (msg)
        {
        case WM_INPUT:
        {
            UINT dwSize = 0;
            if (::GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, nullptr, &dwSize, sizeof(RAWINPUTHEADER)) == 0 &&
                dwSize > 0 && dwSize <= sizeof(RAWINPUT) + 64)
            {
                alignas(8) BYTE buf[sizeof(RAWINPUT) + 64]{};
                if (::GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, buf, &dwSize, sizeof(RAWINPUTHEADER)) == dwSize)
                {
                    const auto* raw = reinterpret_cast<const RAWINPUT*>(buf);
                    if (raw->header.dwType == RIM_TYPEMOUSE)
                    {
                        if ((raw->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) == 0)
                        {
                            m_rawDeltaAccumX += static_cast<i32>(raw->data.mouse.lLastX);
                            m_rawDeltaAccumY += static_cast<i32>(raw->data.mouse.lLastY);
                        }
                        if (raw->data.mouse.usButtonFlags & RI_MOUSE_LEFT_BUTTON_DOWN)
                        {
                            m_latchedMouseTriggers[0] = 1;
                            m_latchedKeyTriggers[VK_LBUTTON] = 1;
                        }
                        if (raw->data.mouse.usButtonFlags & RI_MOUSE_RIGHT_BUTTON_DOWN)
                        {
                            m_latchedMouseTriggers[1] = 1;
                            m_latchedKeyTriggers[VK_RBUTTON] = 1;
                        }
                        if (raw->data.mouse.usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_DOWN)
                        {
                            m_latchedMouseTriggers[2] = 1;
                            m_latchedKeyTriggers[VK_MBUTTON] = 1;
                        }
                    }
                }
            }
            return false;
        }
        case WM_MOUSEWHEEL:
            OnMouseWheel(GET_WHEEL_DELTA_WPARAM(wParam));
            return false;

        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
        {
            // Ignore OS key-repeat events (bit 30 = previous key state)
            const bool isRepeat = (lParam & (1LL << 30)) != 0;
            if (!isRepeat && wParam < 256)
            {
                m_latchedKeyTriggers[static_cast<std::size_t>(wParam)] = 1;
            }
            return false;
        }
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
            m_latchedMouseTriggers[0] = 1;
            m_latchedKeyTriggers[VK_LBUTTON] = 1;
            return false;

        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
            m_latchedMouseTriggers[1] = 1;
            m_latchedKeyTriggers[VK_RBUTTON] = 1;
            return false;

        case WM_MBUTTONDOWN:
        case WM_MBUTTONDBLCLK:
            m_latchedMouseTriggers[2] = 1;
            m_latchedKeyTriggers[VK_MBUTTON] = 1;
            return false;

        case WM_ACTIVATEAPP:
            OnWindowFocusChanged(wParam != FALSE);
            return false;

        case WM_KILLFOCUS:
            OnWindowFocusChanged(false);
            return false;

        case WM_SETCURSOR:
            if (IsCursorLocked() && LOWORD(lParam) == HTCLIENT)
            {
                ::SetCursor(nullptr);
                outResult = TRUE;
                return true;
            }
            return false;

        default:
            return false;
        }
    }

    u8 InputDevice::KeyNameToVK(const std::string& keyName) noexcept
    {
        if (keyName.empty()) return 0;
        std::string u = keyName;
        std::transform(u.begin(), u.end(), u.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });

        if (u.size() == 1)
        {
            const char c = u[0];
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
            {
                return static_cast<u8>(c);
            }
        }
        if (u == "SPACE")  return VK_SPACE;
        if (u == "SHIFT" || u == "LSHIFT" || u == "RSHIFT") return VK_SHIFT;
        if (u == "CTRL" || u == "LCTRL" || u == "CONTROL") return VK_CONTROL;
        if (u == "ALT" || u == "LALT")    return VK_MENU;
        if (u == "ENTER" || u == "RETURN") return VK_RETURN;
        if (u == "ESC" || u == "ESCAPE")   return VK_ESCAPE;
        if (u == "TAB")    return VK_TAB;
        if (u == "LMB")    return VK_LBUTTON;
        if (u == "RMB")    return VK_RBUTTON;
        if (u == "MMB")    return VK_MBUTTON;
        if (u == "UP")     return VK_UP;
        if (u == "DOWN")   return VK_DOWN;
        if (u == "LEFT")   return VK_LEFT;
        if (u == "RIGHT")  return VK_RIGHT;
        if (u.size() >= 2 && u[0] == 'F')
        {
            const int fn = std::atoi(u.c_str() + 1);
            if (fn >= 1 && fn <= 12)
            {
                return static_cast<u8>(VK_F1 + (fn - 1));
            }
        }
        return 0;
    }

    void InputDevice::ApplyActionBindings(const std::unordered_map<std::string, std::vector<std::string>>& bindings)
    {
        m_actionBindings.clear();
        for (const auto& [action, names] : bindings)
        {
            std::vector<u8> vks;
            for (const auto& name : names)
            {
                const u8 vk = KeyNameToVK(name);
                if (vk != 0)
                {
                    vks.push_back(vk);
                }
            }
            if (!vks.empty())
            {
                m_actionBindings[action] = std::move(vks);
            }
        }
    }

    void InputDevice::Update(HWND hwnd)
    {
        if (hwnd != m_hwnd && hwnd != nullptr)
        {
            Initialize(hwnd);
        }

        const bool windowActive = (hwnd != nullptr) && (::GetForegroundWindow() == hwnd) && !::IsIconic(hwnd);
        if (windowActive != m_isWindowFocused)
        {
            OnWindowFocusChanged(windowActive);
        }

        m_previousKeys = m_currentKeys;
        m_previousMouse = m_currentMouse;

        if (windowActive)
        {
            const auto frameLatchedKeys = m_latchedKeyTriggers;
            const auto frameLatchedMouse = m_latchedMouseTriggers;
            m_latchedKeyTriggers.fill(0);
            m_latchedMouseTriggers.fill(0);

            for (std::size_t i = 0; i < m_currentKeys.size(); ++i)
            {
                m_currentKeys[i] = (::GetAsyncKeyState(static_cast<int>(i)) & 0x8000) ? 1 : 0;
                // Strictly single-edge trigger:
                // - Normal press: curr==1 && prev==0
                // - Ultra-fast tap completely between frames: curr==0 && prev==0 && WM_KEYDOWN latched
                // This guarantees WM_KEYDOWN arriving 1 frame after GetAsyncKeyState NEVER double-triggers!
                const bool risingEdge = (m_currentKeys[i] != 0 && m_previousKeys[i] == 0);
                const bool interFrameTap = (m_currentKeys[i] == 0 && m_previousKeys[i] == 0 && frameLatchedKeys[i] != 0);
                m_triggeredKeys[i] = (risingEdge || interFrameTap) ? 1 : 0;
            }
            m_currentMouse[0] = m_currentKeys[VK_LBUTTON];
            m_currentMouse[1] = m_currentKeys[VK_RBUTTON];
            m_currentMouse[2] = m_currentKeys[VK_MBUTTON];
            for (std::size_t b = 0; b < m_currentMouse.size(); ++b)
            {
                const bool risingEdge = (m_currentMouse[b] != 0 && m_previousMouse[b] == 0);
                const bool interFrameTap = (m_currentMouse[b] == 0 && m_previousMouse[b] == 0 && frameLatchedMouse[b] != 0);
                m_triggeredMouse[b] = (risingEdge || interFrameTap) ? 1 : 0;
            }
        }
        else
        {
            m_currentKeys.fill(0);
            m_currentMouse.fill(0);
            m_triggeredKeys.fill(0);
            m_triggeredMouse.fill(0);
            m_latchedKeyTriggers.fill(0);
            m_latchedMouseTriggers.fill(0);
        }

        if (m_suppressMouseActionsUntilRelease)
        {
            if (m_currentMouse[0] == 0 && m_currentMouse[1] == 0 && m_currentMouse[2] == 0)
            {
                m_suppressMouseActionsUntilRelease = false;
            }
            else
            {
                m_triggeredMouse.fill(0);
                m_triggeredKeys[VK_LBUTTON] = 0;
                m_triggeredKeys[VK_RBUTTON] = 0;
                m_triggeredKeys[VK_MBUTTON] = 0;
            }
        }

        const i32 rawDX = m_rawDeltaAccumX;
        const i32 rawDY = m_rawDeltaAccumY;
        m_rawDeltaAccumX = 0;
        m_rawDeltaAccumY = 0;

        i32 cursorFallbackDX = 0;
        i32 cursorFallbackDY = 0;
        if (IsCursorLocked())
        {
            if (!m_rawMouseRegistered && m_hwnd)
            {
                RegisterRawMouseInput(m_hwnd);
            }
            RefreshCursorClip();
            RECT clipRect{};
            if (GetEffectiveClipScreenRect(clipRect))
            {
                const int centerX = (clipRect.left + clipRect.right) / 2;
                const int centerY = (clipRect.top + clipRect.bottom) / 2;
                POINT curPt{};
                if (::GetCursorPos(&curPt))
                {
                    cursorFallbackDX = curPt.x - centerX;
                    cursorFallbackDY = curPt.y - centerY;
                    if (cursorFallbackDX != 0 || cursorFallbackDY != 0)
                    {
                        ::SetCursorPos(centerX, centerY);
                    }
                }
            }
        }

        POINT cursorPos{};
        if (::GetCursorPos(&cursorPos))
        {
            if (hwnd)
            {
                ::ScreenToClient(hwnd, &cursorPos);
            }
            const f32 newX = static_cast<f32>(cursorPos.x);
            const f32 newY = static_cast<f32>(cursorPos.y);

            if (m_suppressDeltaFrames > 0)
            {
                m_mouseDeltaX = 0.0f;
                m_mouseDeltaY = 0.0f;
                --m_suppressDeltaFrames;
                m_mouseX = newX;
                m_mouseY = newY;
                m_hasPreviousMousePos = true;
            }
            else if (IsCursorLocked())
            {
                const bool hasRaw = (rawDX != 0 || rawDY != 0);
                m_mouseDeltaX = static_cast<f32>(hasRaw ? rawDX : cursorFallbackDX);
                m_mouseDeltaY = static_cast<f32>(hasRaw ? rawDY : cursorFallbackDY);
                m_mouseX = newX;
                m_mouseY = newY;
                m_hasPreviousMousePos = false;
            }
            else
            {
                if (m_hasPreviousMousePos)
                {
                    m_mouseDeltaX = newX - m_mouseX;
                    m_mouseDeltaY = newY - m_mouseY;
                }
                else
                {
                    m_mouseDeltaX = 0.0f;
                    m_mouseDeltaY = 0.0f;
                    m_hasPreviousMousePos = true;
                }
                m_mouseX = newX;
                m_mouseY = newY;
            }
        }

        m_wheelDelta = static_cast<f32>(m_pendingWheelDelta) / static_cast<f32>(WHEEL_DELTA);
        m_pendingWheelDelta = 0;
    }

    void InputDevice::OnMouseWheel(i32 wheelDelta) noexcept
    {
        m_pendingWheelDelta += wheelDelta;
    }

    bool InputDevice::IsKeyDown(u8 vkCode) const noexcept
    {
        return m_currentKeys[vkCode] != 0;
    }

    bool InputDevice::IsKeyTriggered(u8 vkCode) const noexcept
    {
        if (m_suppressMouseActionsUntilRelease &&
            (vkCode == VK_LBUTTON || vkCode == VK_RBUTTON || vkCode == VK_MBUTTON))
        {
            return false;
        }
        return m_triggeredKeys[vkCode] != 0;
    }

    bool InputDevice::IsKeyReleased(u8 vkCode) const noexcept
    {
        return m_currentKeys[vkCode] == 0 && m_previousKeys[vkCode] != 0;
    }

    bool InputDevice::IsActionDown(const std::string& action, u8 fallbackVk) const noexcept
    {
        if (const auto it = m_actionBindings.find(action); it != m_actionBindings.end())
        {
            for (u8 vk : it->second)
            {
                if (IsKeyDown(vk)) return true;
            }
            return false;
        }
        return (fallbackVk != 0) ? IsKeyDown(fallbackVk) : false;
    }

    void InputDevice::SetActionBindings(const std::string& action, const std::vector<std::string>& keyNames)
    {
        std::vector<u8> vks;
        vks.reserve(keyNames.size());
        for (const auto& name : keyNames)
        {
            if (const u8 vk = KeyNameToVK(name); vk != 0)
            {
                vks.push_back(vk);
            }
        }
        if (!vks.empty())
        {
            m_actionBindings[action] = std::move(vks);
        }
    }

    bool InputDevice::IsActionTriggered(const std::string& action, u8 fallbackVk) const noexcept
    {
        if (const auto it = m_actionBindings.find(action); it != m_actionBindings.end())
        {
            for (u8 vk : it->second)
            {
                if (IsKeyTriggered(vk)) return true;
            }
            return false;
        }
        return (fallbackVk != 0) ? IsKeyTriggered(fallbackVk) : false;
    }

    bool InputDevice::IsActionReleased(const std::string& action, u8 fallbackVk) const noexcept
    {
        if (const auto it = m_actionBindings.find(action); it != m_actionBindings.end())
        {
            for (u8 vk : it->second)
            {
                if (IsKeyReleased(vk)) return true;
            }
            return false;
        }
        return (fallbackVk != 0) ? IsKeyReleased(fallbackVk) : false;
    }

    bool InputDevice::IsMouseDown(MouseButton button) const noexcept
    {
        return m_currentMouse[static_cast<std::size_t>(button)] != 0;
    }

    bool InputDevice::IsMouseTriggered(MouseButton button) const noexcept
    {
        if (m_suppressMouseActionsUntilRelease)
        {
            return false;
        }
        const auto idx = static_cast<std::size_t>(button);
        return m_triggeredMouse[idx] != 0;
    }

    bool InputDevice::IsMouseReleased(MouseButton button) const noexcept
    {
        const auto idx = static_cast<std::size_t>(button);
        return m_currentMouse[idx] == 0 && m_previousMouse[idx] != 0;
    }
} // namespace System::Platform
