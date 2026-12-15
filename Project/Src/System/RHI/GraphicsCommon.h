#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/Logger.h"

#include <Windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <cstdio>
#include <string>

namespace System::RHI
{
    using Microsoft::WRL::ComPtr;

    inline constexpr u32 kFrameCount = 3;

    inline std::string HResultToString(HRESULT hr)
    {
        char buf[32]{};
        std::snprintf(buf, sizeof(buf), "0x%08X", static_cast<unsigned int>(hr));
        return std::string(buf);
    }

    inline bool CheckHResult(HRESULT hr, const char* expr, const char* file, int line)
    {
        if (SUCCEEDED(hr))
        {
            return true;
        }
        const std::string msg = std::string("D3D12 call failed (") + HResultToString(hr) + "): " +
            expr + " at " + file + ":" + std::to_string(line);
        ENGINE_LOG_ERROR("D3D12", msg);
        return false;
    }
} // namespace System::RHI

#define ENGINE_DX_CHECK(expr) ::System::RHI::CheckHResult((expr), #expr, __FILE__, __LINE__)

