#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"

#include <dxcapi.h>
#include <filesystem>
#include <string>
#include <vector>

namespace System::RHI
{
    struct ShaderCompileRequest
    {
        std::filesystem::path SourcePath;
        std::wstring EntryPoint = L"main";
        std::wstring TargetProfile = L"vs_6_0";
        std::vector<std::wstring> Defines;
        bool EnableDebugInfo = (ENGINE_DEBUG != 0);
    };

    struct ShaderBytecode
    {
        std::vector<u8> Data;

        [[nodiscard]] bool IsValid() const noexcept { return !Data.empty(); }
        [[nodiscard]] D3D12_SHADER_BYTECODE ToD3D12Bytecode() const noexcept
        {
            return D3D12_SHADER_BYTECODE{ Data.data(), Data.size() };
        }
    };

    class ShaderCompiler final : public Core::NonCopyable
    {
    public:
        bool Initialize(const std::filesystem::path& shaderLogDirectory);
        void Shutdown();

        [[nodiscard]] ShaderBytecode CompileFromFile(const ShaderCompileRequest& request) const;

    private:
        void WriteCompileLog(const std::filesystem::path& shaderPath, const std::wstring& entryPoint, const std::string& logText) const;

        ComPtr<IDxcUtils> m_utils;
        ComPtr<IDxcCompiler3> m_compiler;
        ComPtr<IDxcIncludeHandler> m_includeHandler;
        std::filesystem::path m_logDirectory;
        std::filesystem::path m_cacheDirectory;
    };
} // namespace System::RHI

