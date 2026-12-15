#include "System/RHI/ShaderCompiler.h"
#include "System/Core/Logger.h"

#include <cstring>
#include <fstream>
#include <sstream>
#include <thread>

namespace System::RHI
{
    namespace
    {
        constexpr u32 kShaderCacheMagic = 0x434C5844u; // 'DXLC'
        constexpr u32 kShaderCacheVersion = 1u;

        u64 Fnv1a64(u64 hash, const void* data, std::size_t size) noexcept
        {
            const auto* bytes = static_cast<const u8*>(data);
            for (std::size_t i = 0; i < size; ++i)
            {
                hash ^= bytes[i];
                hash *= 1099511628211ull;
            }
            return hash;
        }

        u64 ComputeRequestHash(const ShaderCompileRequest& req) noexcept
        {
            u64 h = 14695981039346656037ull;
            const std::string pathStr = req.SourcePath.generic_string();
            h = Fnv1a64(h, pathStr.data(), pathStr.size());
            h = Fnv1a64(h, req.EntryPoint.data(), req.EntryPoint.size() * sizeof(wchar_t));
            h = Fnv1a64(h, req.TargetProfile.data(), req.TargetProfile.size() * sizeof(wchar_t));
            const u8 dbg = req.EnableDebugInfo ? 1u : 0u;
            h = Fnv1a64(h, &dbg, sizeof(dbg));
            for (const auto& def : req.Defines)
            {
                h = Fnv1a64(h, def.data(), def.size() * sizeof(wchar_t));
            }
            return h;
        }

        std::string NarrowAscii(const std::wstring& ws)
        {
            std::string out;
            out.reserve(ws.size());
            for (wchar_t ch : ws)
            {
                out.push_back((ch >= 0 && ch <= 0x7F) ? static_cast<char>(ch) : '_');
            }
            return out;
        }

        u64 GetFileTimestamp(const std::filesystem::path& p) noexcept
        {
            std::error_code ec;
            const auto wt = std::filesystem::last_write_time(p, ec);
            if (ec)
            {
                return 0;
            }
            return static_cast<u64>(wt.time_since_epoch().count());
        }
    } // namespace

    bool ShaderCompiler::Initialize(const std::filesystem::path& shaderLogDirectory)
    {
        m_logDirectory = shaderLogDirectory;
        m_cacheDirectory = shaderLogDirectory.parent_path().parent_path() / "Cache" / "Shaders";
        std::error_code ec;
        std::filesystem::create_directories(m_logDirectory, ec);
        std::filesystem::create_directories(m_cacheDirectory, ec);

        if (!ENGINE_DX_CHECK(::DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&m_utils))))
        {
            return false;
        }
        if (!ENGINE_DX_CHECK(::DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&m_compiler))))
        {
            return false;
        }
        if (!ENGINE_DX_CHECK(m_utils->CreateDefaultIncludeHandler(&m_includeHandler)))
        {
            return false;
        }

        ENGINE_LOG_INFO("ShaderCompiler", "DXC Shader Compiler initialized (with .dxil binary disk cache).");
        return true;
    }

    void ShaderCompiler::Shutdown()
    {
        m_includeHandler.Reset();
        m_compiler.Reset();
        m_utils.Reset();
    }

    ShaderBytecode ShaderCompiler::CompileFromFile(const ShaderCompileRequest& request) const
    {
        ShaderBytecode output{};
        if (!m_utils || !m_compiler)
        {
            ENGINE_LOG_ERROR("ShaderCompiler", "ShaderCompiler is not initialized.");
            return output;
        }

        // Fast .dxil binary cache lookup (validated by source HLSL timestamp + compile flags hash)
        const u64 sourceTimestamp = GetFileTimestamp(request.SourcePath);
        const u64 reqHash = ComputeRequestHash(request);
        std::ostringstream hashHex;
        hashHex << std::hex << reqHash;
        const std::filesystem::path cachePath = m_cacheDirectory / (
            request.SourcePath.stem().string() + "_" +
            NarrowAscii(request.EntryPoint) + "_" +
            NarrowAscii(request.TargetProfile) + "_" +
            hashHex.str() + ".dxil");

        if (sourceTimestamp != 0 && std::filesystem::exists(cachePath))
        {
            std::ifstream ifs(cachePath, std::ios::binary);
            if (ifs.is_open())
            {
                u32 magic = 0;
                u32 version = 0;
                u64 cachedTimestamp = 0;
                u64 cachedHash = 0;
                u32 dataSize = 0;
                ifs.read(reinterpret_cast<char*>(&magic), sizeof(magic));
                ifs.read(reinterpret_cast<char*>(&version), sizeof(version));
                ifs.read(reinterpret_cast<char*>(&cachedTimestamp), sizeof(cachedTimestamp));
                ifs.read(reinterpret_cast<char*>(&cachedHash), sizeof(cachedHash));
                ifs.read(reinterpret_cast<char*>(&dataSize), sizeof(dataSize));
                if (ifs.good() &&
                    magic == kShaderCacheMagic &&
                    version == kShaderCacheVersion &&
                    cachedTimestamp == sourceTimestamp &&
                    cachedHash == reqHash &&
                    dataSize > 0 &&
                    dataSize < 64u * 1024u * 1024u)
                {
                    output.Data.resize(dataSize);
                    ifs.read(reinterpret_cast<char*>(output.Data.data()), static_cast<std::streamsize>(dataSize));
                    if (ifs.good())
                    {
                        return output;
                    }
                    output.Data.clear();
                }
            }
        }

        ComPtr<IDxcBlobEncoding> sourceBlob;
        const HRESULT loadHr = m_utils->LoadFile(request.SourcePath.c_str(), nullptr, &sourceBlob);
        if (FAILED(loadHr) || !sourceBlob)
        {
            ENGINE_LOG_ERROR("ShaderCompiler", "Failed to load HLSL file: " + request.SourcePath.string());
            return output;
        }

        DxcBuffer sourceBuffer{};
        sourceBuffer.Ptr = sourceBlob->GetBufferPointer();
        sourceBuffer.Size = sourceBlob->GetBufferSize();
        sourceBuffer.Encoding = DXC_CP_UTF8;

        const std::wstring filename = request.SourcePath.filename().wstring();
        const std::wstring includeDir = request.SourcePath.parent_path().wstring();

        std::vector<LPCWSTR> args;
        args.push_back(filename.c_str());
        args.push_back(L"-E");
        args.push_back(request.EntryPoint.c_str());
        args.push_back(L"-T");
        args.push_back(request.TargetProfile.c_str());
        args.push_back(L"-I");
        args.push_back(includeDir.c_str());
        args.push_back(L"-HV");
        args.push_back(L"2021");

        if (request.EnableDebugInfo)
        {
            args.push_back(L"-Zi");
            args.push_back(L"-Qembed_debug");
            args.push_back(L"-Od");
        }
        else
        {
            args.push_back(L"-O3");
        }

        for (const auto& def : request.Defines)
        {
            args.push_back(L"-D");
            args.push_back(def.c_str());
        }

        ComPtr<IDxcResult> compileResult;
        const HRESULT hr = m_compiler->Compile(
            &sourceBuffer,
            args.data(),
            static_cast<UINT32>(args.size()),
            m_includeHandler.Get(),
            IID_PPV_ARGS(&compileResult));

        if (FAILED(hr) || !compileResult)
        {
            ENGINE_LOG_ERROR("ShaderCompiler", "DXC Compile invocation failed for: " + request.SourcePath.string());
            return output;
        }

        ComPtr<IDxcBlobUtf8> errors;
        compileResult->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr);
        if (errors && errors->GetStringLength() > 0)
        {
            const std::string errText(errors->GetStringPointer(), errors->GetStringLength());
            WriteCompileLog(request.SourcePath, request.EntryPoint, errText);
            ENGINE_LOG_WARN("ShaderCompiler", "DXC diagnostic for " + request.SourcePath.string() + ":\n" + errText);
        }

        HRESULT compileStatus = E_FAIL;
        compileResult->GetStatus(&compileStatus);
        if (FAILED(compileStatus))
        {
            ENGINE_LOG_ERROR("ShaderCompiler", "Shader compilation failed: " + request.SourcePath.string());
            return output;
        }

        ComPtr<IDxcBlob> objectBlob;
        if (FAILED(compileResult->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&objectBlob), nullptr)) || !objectBlob)
        {
            ENGINE_LOG_ERROR("ShaderCompiler", "Failed to retrieve compiled DXIL object.");
            return output;
        }

        output.Data.resize(objectBlob->GetBufferSize());
        std::memcpy(output.Data.data(), objectBlob->GetBufferPointer(), objectBlob->GetBufferSize());

        // Persist compiled DXIL bytecode to disk atomically so future launches skip DXC compilation
        if (sourceTimestamp != 0 && !output.Data.empty())
        {
            const std::size_t tid = std::hash<std::thread::id>{}(std::this_thread::get_id());
            std::filesystem::path tmpPath = cachePath;
            tmpPath += "." + std::to_string(tid) + ".tmp";
            {
                std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
                if (ofs.is_open())
                {
                    const u32 dataSize = static_cast<u32>(output.Data.size());
                    ofs.write(reinterpret_cast<const char*>(&kShaderCacheMagic), sizeof(kShaderCacheMagic));
                    ofs.write(reinterpret_cast<const char*>(&kShaderCacheVersion), sizeof(kShaderCacheVersion));
                    ofs.write(reinterpret_cast<const char*>(&sourceTimestamp), sizeof(sourceTimestamp));
                    ofs.write(reinterpret_cast<const char*>(&reqHash), sizeof(reqHash));
                    ofs.write(reinterpret_cast<const char*>(&dataSize), sizeof(dataSize));
                    ofs.write(reinterpret_cast<const char*>(output.Data.data()), static_cast<std::streamsize>(dataSize));
                }
            }
            std::error_code ec;
            std::filesystem::rename(tmpPath, cachePath, ec);
            if (ec)
            {
                std::filesystem::remove(tmpPath, ec);
            }
        }

        return output;
    }

    void ShaderCompiler::WriteCompileLog(
        const std::filesystem::path& shaderPath,
        const std::wstring& entryPoint,
        const std::string& logText) const
    {
        std::error_code ec;
        std::filesystem::create_directories(m_logDirectory, ec);

        std::string entryNarrow;
        entryNarrow.reserve(entryPoint.size());
        for (wchar_t ch : entryPoint)
        {
            entryNarrow.push_back((ch >= 0 && ch <= 0x7F) ? static_cast<char>(ch) : '_');
        }
        const std::filesystem::path outPath =
            m_logDirectory / (shaderPath.stem().string() + "_" + entryNarrow + ".log");
        std::ofstream ofs(outPath, std::ios::out | std::ios::trunc);
        if (ofs.is_open())
        {
            ofs << logText;
        }
    }
} // namespace System::RHI
