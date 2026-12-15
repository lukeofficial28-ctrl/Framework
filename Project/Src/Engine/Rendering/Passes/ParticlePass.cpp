#include "Engine/Rendering/Passes/ParticlePass.h"
#include "System/Core/Logger.h"
#include "System/Serialization/JsonCodec.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <numbers>

namespace Engine::Rendering
{
    namespace
    {
        constexpr f32 kPi = std::numbers::pi_v<f32>;
        constexpr f32 kTwoPi = 2.0f * kPi;
        constexpr f32 kMinEmissive = 0.05f;
        constexpr f32 kMinLifetime = 0.04f;
        constexpr f32 kEaseOutExponent = 2.6f;

        struct alignas(16) ParticleCBData
        {
            DirectX::XMFLOAT4X4 ViewProj;
            DirectX::XMFLOAT4 CameraRight;
            DirectX::XMFLOAT4 CameraUp;
            DirectX::XMFLOAT4 DepthParams;
        };

        System::Math::Vector4 ReadColor4(const rapidjson::Value& obj, const char* key, const System::Math::Vector4& fallback)
        {
            if (obj.HasMember(key) && obj[key].IsArray() && obj[key].Size() >= 4)
            {
                const auto& a = obj[key];
                return { a[0].GetFloat(), a[1].GetFloat(), a[2].GetFloat(), a[3].GetFloat() };
            }
            return fallback;
        }

        rapidjson::Value MakeColor4Array(const System::Math::Vector4& v, rapidjson::Document::AllocatorType& alloc)
        {
            rapidjson::Value arr(rapidjson::kArrayType);
            arr.PushBack(v.X, alloc).PushBack(v.Y, alloc).PushBack(v.Z, alloc).PushBack(v.W, alloc);
            return arr;
        }

        f32 GetFloatField(const rapidjson::Value& obj, const char* key, f32 fallback)
        {
            return (obj.HasMember(key) && obj[key].IsNumber()) ? obj[key].GetFloat() : fallback;
        }

        u32 GetUIntField(const rapidjson::Value& obj, const char* key, u32 fallback)
        {
            return (obj.HasMember(key) && obj[key].IsUint()) ? obj[key].GetUint() : fallback;
        }

        bool GetBoolField(const rapidjson::Value& obj, const char* key, bool fallback)
        {
            return (obj.HasMember(key) && obj[key].IsBool()) ? obj[key].GetBool() : fallback;
        }

        std::string GetStringField(const rapidjson::Value& obj, const char* key, const std::string& fallback)
        {
            return (obj.HasMember(key) && obj[key].IsString()) ? std::string(obj[key].GetString()) : fallback;
        }

        VFXLayerDesc ParseLayerFromJson(const rapidjson::Value& obj, const std::string& defaultName)
        {
            VFXLayerDesc layer{};
            layer.LayerName = GetStringField(obj, "layerName", defaultName);
            layer.Shape = ParticlePass::StringToShape(GetStringField(obj, "shape", "SoftOrb"));
            layer.AngleMode = ParticlePass::StringToAngleMode(GetStringField(obj, "angleMode", "Random"));
            layer.SpawnCount = GetUIntField(obj, "spawnCount", layer.SpawnCount);
            layer.Delay = GetFloatField(obj, "delay", layer.Delay);
            layer.DelayJitter = GetFloatField(obj, "delayJitter", layer.DelayJitter);
            layer.LifetimeMin = GetFloatField(obj, "lifetimeMin", layer.LifetimeMin);
            layer.LifetimeMax = GetFloatField(obj, "lifetimeMax", layer.LifetimeMax);
            layer.SpeedMin = GetFloatField(obj, "speedMin", layer.SpeedMin);
            layer.SpeedMax = GetFloatField(obj, "speedMax", layer.SpeedMax);
            layer.DirectionBias = GetFloatField(obj, "directionBias", layer.DirectionBias);
            layer.UpwardBias = GetFloatField(obj, "upwardBias", layer.UpwardBias);
            layer.SpawnRadius = GetFloatField(obj, "spawnRadius", layer.SpawnRadius);
            layer.Gravity = GetFloatField(obj, "gravity", layer.Gravity);
            layer.Drag = GetFloatField(obj, "drag", layer.Drag);
            layer.StartSize = GetFloatField(obj, "startSize", layer.StartSize);
            layer.EndSize = GetFloatField(obj, "endSize", layer.EndSize);
            layer.AspectRatio = GetFloatField(obj, "aspectRatio", layer.AspectRatio);
            layer.ShapeParam = GetFloatField(obj, "shapeParam", layer.ShapeParam);
            layer.AngleOffsetRad = GetFloatField(obj, "angleOffsetRad", layer.AngleOffsetRad);
            layer.ClawSpacing = GetFloatField(obj, "clawSpacing", layer.ClawSpacing);
            layer.StartColor = ReadColor4(obj, "startColor", layer.StartColor);
            layer.EndColor = ReadColor4(obj, "endColor", layer.EndColor);
            layer.EmissiveMultiplier = GetFloatField(obj, "emissiveMultiplier", layer.EmissiveMultiplier);
            layer.AdditiveBlend = GetBoolField(obj, "additiveBlend", layer.AdditiveBlend);
            layer.DissolveStrength = GetFloatField(obj, "dissolveStrength", layer.DissolveStrength);
            layer.AlignToVelocity = GetBoolField(obj, "alignToVelocity", layer.Shape == ParticleShape::SparkStreak);
            layer.EaseOutScale = GetBoolField(obj, "easeOutScale",
                layer.Shape == ParticleShape::ShockRing || layer.Shape == ParticleShape::SlashFlare || layer.Shape == ParticleShape::CrossStar);
            return layer;
        }

        rapidjson::Value SerializeLayerToJson(const VFXLayerDesc& layer, rapidjson::Document::AllocatorType& alloc)
        {
            rapidjson::Value obj(rapidjson::kObjectType);
            obj.AddMember("layerName", rapidjson::Value(layer.LayerName, alloc), alloc);
            obj.AddMember("shape", rapidjson::Value(ParticlePass::ShapeToString(layer.Shape), alloc), alloc);
            obj.AddMember("angleMode", rapidjson::Value(ParticlePass::AngleModeToString(layer.AngleMode), alloc), alloc);
            obj.AddMember("spawnCount", layer.SpawnCount, alloc);
            obj.AddMember("delay", layer.Delay, alloc);
            obj.AddMember("delayJitter", layer.DelayJitter, alloc);
            obj.AddMember("lifetimeMin", layer.LifetimeMin, alloc);
            obj.AddMember("lifetimeMax", layer.LifetimeMax, alloc);
            obj.AddMember("speedMin", layer.SpeedMin, alloc);
            obj.AddMember("speedMax", layer.SpeedMax, alloc);
            obj.AddMember("directionBias", layer.DirectionBias, alloc);
            obj.AddMember("upwardBias", layer.UpwardBias, alloc);
            obj.AddMember("spawnRadius", layer.SpawnRadius, alloc);
            obj.AddMember("gravity", layer.Gravity, alloc);
            obj.AddMember("drag", layer.Drag, alloc);
            obj.AddMember("startSize", layer.StartSize, alloc);
            obj.AddMember("endSize", layer.EndSize, alloc);
            obj.AddMember("aspectRatio", layer.AspectRatio, alloc);
            obj.AddMember("shapeParam", layer.ShapeParam, alloc);
            obj.AddMember("angleOffsetRad", layer.AngleOffsetRad, alloc);
            obj.AddMember("clawSpacing", layer.ClawSpacing, alloc);
            obj.AddMember("startColor", MakeColor4Array(layer.StartColor, alloc), alloc);
            obj.AddMember("endColor", MakeColor4Array(layer.EndColor, alloc), alloc);
            obj.AddMember("emissiveMultiplier", layer.EmissiveMultiplier, alloc);
            obj.AddMember("additiveBlend", layer.AdditiveBlend, alloc);
            obj.AddMember("dissolveStrength", layer.DissolveStrength, alloc);
            obj.AddMember("alignToVelocity", layer.AlignToVelocity, alloc);
            obj.AddMember("easeOutScale", layer.EaseOutScale, alloc);
            return obj;
        }
    } // namespace

    const char* ParticlePass::ShapeToString(ParticleShape shape) noexcept
    {
        switch (shape)
        {
        case ParticleShape::SlashFlare:  return "SlashFlare";
        case ParticleShape::ShockRing:   return "ShockRing";
        case ParticleShape::SparkStreak: return "SparkStreak";
        case ParticleShape::CrossStar:   return "CrossStar";
        default:                         return "SoftOrb";
        }
    }

    ParticleShape ParticlePass::StringToShape(const std::string& str) noexcept
    {
        if (str == "SlashFlare")  return ParticleShape::SlashFlare;
        if (str == "ShockRing")   return ParticleShape::ShockRing;
        if (str == "SparkStreak") return ParticleShape::SparkStreak;
        if (str == "CrossStar")   return ParticleShape::CrossStar;
        return ParticleShape::SoftOrb;
    }

    const char* ParticlePass::AngleModeToString(VFXAngleMode mode) noexcept
    {
        switch (mode)
        {
        case VFXAngleMode::BaseSlash:      return "BaseSlash";
        case VFXAngleMode::Cross90:        return "Cross90";
        case VFXAngleMode::ParallelClaw3:  return "ParallelClaw3";
        case VFXAngleMode::RingHorizontal: return "RingHorizontal";
        default:                           return "Random";
        }
    }

    VFXAngleMode ParticlePass::StringToAngleMode(const std::string& str) noexcept
    {
        if (str == "BaseSlash")      return VFXAngleMode::BaseSlash;
        if (str == "Cross90")        return VFXAngleMode::Cross90;
        if (str == "ParallelClaw3")  return VFXAngleMode::ParallelClaw3;
        if (str == "RingHorizontal") return VFXAngleMode::RingHorizontal;
        return VFXAngleMode::Random;
    }

    bool ParticlePass::Initialize(
        System::RHI::GraphicsDevice& device,
        const std::filesystem::path& projectRoot,
        const std::filesystem::path& shaderRoot,
        DXGI_FORMAT rtvFormat)
    {
        Shutdown();
        m_projectRoot = projectRoot;
        m_fallbackEffect = {};
        m_fallbackEffect.Name = "fallback_vfx";

        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = shaderRoot / "VFX" / "Particle_VS.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq;
        psReq.SourcePath = shaderRoot / "VFX" / "Particle_PS.hlsl";
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vsBytecode = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto psBytecode = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vsBytecode.IsValid() || !psBytecode.IsValid())
        {
            ENGINE_LOG_ERROR("VFX", "Failed to compile Particle_VS / Particle_PS shaders.");
            return false;
        }

        D3D12_DESCRIPTOR_RANGE srvRange{};
        srvRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        srvRange.NumDescriptors = 1;
        srvRange.BaseShaderRegister = 0;
        srvRange.RegisterSpace = 0;
        srvRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

        D3D12_ROOT_PARAMETER rootParams[2]{};
        rootParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rootParams[0].Descriptor.ShaderRegister = 0;
        rootParams[0].Descriptor.RegisterSpace = 0;
        rootParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        rootParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rootParams[1].DescriptorTable.NumDescriptorRanges = 1;
        rootParams[1].DescriptorTable.pDescriptorRanges = &srvRange;
        rootParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_ROOT_SIGNATURE_DESC rsDesc{};
        rsDesc.NumParameters = 2;
        rsDesc.pParameters = rootParams;
        rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

        System::RHI::ComPtr<ID3DBlob> serializedRootSig;
        System::RHI::ComPtr<ID3DBlob> errorBlob;
        if (!ENGINE_DX_CHECK(::D3D12SerializeRootSignature(
                &rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &serializedRootSig, &errorBlob)))
        {
            return false;
        }

        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateRootSignature(
                0,
                serializedRootSig->GetBufferPointer(),
                serializedRootSig->GetBufferSize(),
                IID_PPV_ARGS(&m_rootSignature))))
        {
            return false;
        }

        const D3D12_INPUT_ELEMENT_DESC inputLayout[] =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, static_cast<UINT>(offsetof(ParticleVertex, CenterWS)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(ParticleVertex, CornerUV)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(ParticleVertex, Color)),    D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(ParticleVertex, Params)),   D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(ParticleVertex, ShapeExt)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };

        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
        psoDesc.pRootSignature = m_rootSignature.Get();
        psoDesc.VS = vsBytecode.ToD3D12Bytecode();
        psoDesc.PS = psBytecode.ToD3D12Bytecode();
        psoDesc.InputLayout = { inputLayout, static_cast<UINT>(_countof(inputLayout)) };
        psoDesc.SampleMask = UINT_MAX;

        D3D12_RASTERIZER_DESC rasterDesc{};
        rasterDesc.FillMode = D3D12_FILL_MODE_SOLID;
        rasterDesc.CullMode = D3D12_CULL_MODE_NONE;
        rasterDesc.DepthClipEnable = TRUE;
        psoDesc.RasterizerState = rasterDesc;

        D3D12_DEPTH_STENCIL_DESC depthDesc{};
        depthDesc.DepthEnable = FALSE;
        depthDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        depthDesc.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        depthDesc.StencilEnable = FALSE;
        psoDesc.DepthStencilState = depthDesc;

        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.NumRenderTargets = 1;
        psoDesc.RTVFormats[0] = rtvFormat;
        psoDesc.DSVFormat = DXGI_FORMAT_UNKNOWN;
        psoDesc.SampleDesc.Count = 1;

        {
            D3D12_BLEND_DESC blend{};
            blend.RenderTarget[0].BlendEnable = TRUE;
            blend.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
            blend.RenderTarget[0].DestBlend = D3D12_BLEND_ONE;
            blend.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
            blend.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
            blend.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ONE;
            blend.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
            blend.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
            psoDesc.BlendState = blend;

            if (!ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_additivePSO))))
            {
                return false;
            }
        }

        {
            D3D12_BLEND_DESC blend{};
            blend.RenderTarget[0].BlendEnable = TRUE;
            blend.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
            blend.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
            blend.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
            blend.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
            blend.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
            blend.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
            blend.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
            psoDesc.BlendState = blend;

            if (!ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_alphaBlendPSO))))
            {
                return false;
            }
        }

        const u64 bufferBytes = static_cast<u64>(kMaxParticleVertices) * sizeof(ParticleVertex);
        D3D12_HEAP_PROPERTIES heapProps{};
        heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;
        heapProps.CreationNodeMask = 1;
        heapProps.VisibleNodeMask = 1;

        D3D12_RESOURCE_DESC resDesc{};
        resDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        resDesc.Width = bufferBytes;
        resDesc.Height = 1;
        resDesc.DepthOrArraySize = 1;
        resDesc.MipLevels = 1;
        resDesc.Format = DXGI_FORMAT_UNKNOWN;
        resDesc.SampleDesc.Count = 1;
        resDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

        for (u32 i = 0; i < System::RHI::kFrameCount; ++i)
        {
            if (!ENGINE_DX_CHECK(device.GetDevice()->CreateCommittedResource(
                    &heapProps,
                    D3D12_HEAP_FLAG_NONE,
                    &resDesc,
                    D3D12_RESOURCE_STATE_GENERIC_READ,
                    nullptr,
                    IID_PPV_ARGS(&m_vertexBuffers[i]))))
            {
                Shutdown();
                return false;
            }

            D3D12_RANGE readRange{ 0, 0 };
            void* mapped = nullptr;
            if (!ENGINE_DX_CHECK(m_vertexBuffers[i]->Map(0, &readRange, &mapped)))
            {
                Shutdown();
                return false;
            }
            m_mappedVertices[i] = static_cast<ParticleVertex*>(mapped);
        }

        m_particles.reserve(1024);
        m_additiveVerts.reserve(4096);
        m_alphaVerts.reserve(2048);
        m_initialized = true;
        ENGINE_LOG_INFO("VFX", "ParticlePass initialized (Data-Driven Multi-Layer JSON + Procedural SDF PSOs).");
        return true;
    }

    void ParticlePass::Shutdown()
    {
        for (u32 i = 0; i < System::RHI::kFrameCount; ++i)
        {
            if (m_vertexBuffers[i] && m_mappedVertices[i])
            {
                m_vertexBuffers[i]->Unmap(0, nullptr);
            }
            m_mappedVertices[i] = nullptr;
            m_vertexBuffers[i].Reset();
        }
        m_alphaBlendPSO.Reset();
        m_additivePSO.Reset();
        m_rootSignature.Reset();
        m_particles.clear();
        m_effectCache.clear();
        m_initialized = false;
    }

    void ParticlePass::ReloadAllEffects()
    {
        m_effectCache.clear();
        ENGINE_LOG_INFO("VFX", "Cleared VFX JSON cache (Hot-Reload ready).");
    }

    std::vector<std::string> ParticlePass::ScanVFXAssets() const
    {
        std::vector<std::string> results;
        const std::filesystem::path vfxDir = m_projectRoot / "Assets" / "VFX";
        if (!std::filesystem::exists(vfxDir))
        {
            return results;
        }
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(vfxDir, ec))
        {
            if (entry.is_regular_file() && entry.path().extension() == ".json")
            {
                const std::filesystem::path rel = std::filesystem::relative(entry.path(), m_projectRoot, ec);
                std::string relStr = ec ? entry.path().string() : rel.generic_string();
                results.push_back(std::move(relStr));
            }
        }
        std::sort(results.begin(), results.end());
        return results;
    }

    bool ParticlePass::LoadEffectDesc(const std::string& assetPath, VFXEffectDesc& outDesc) const
    {
        std::filesystem::path filePath(assetPath);
        if (filePath.is_relative())
        {
            filePath = m_projectRoot / filePath;
        }
        if (!std::filesystem::exists(filePath))
        {
            return false;
        }

        System::Serialization::JsonDocument doc;
        if (!doc.LoadFromFile(filePath))
        {
            return false;
        }

        const auto& root = doc.Raw();
        VFXEffectDesc desc{};
        desc.Name = doc.GetString("name", filePath.stem().string());
        desc.SpawnRatePerSec = doc.GetFloat("spawnRatePerSec", 0.0f);
        desc.Layers.clear();

        if (root.HasMember("layers") && root["layers"].IsArray() && !root["layers"].Empty())
        {
            u32 idx = 0;
            for (const auto& lObj : root["layers"].GetArray())
            {
                if (!lObj.IsObject()) continue;
                desc.Layers.push_back(ParseLayerFromJson(lObj, "Layer_" + std::to_string(idx++)));
            }
        }
        else
        {
            // Schema v1 single-layer flat JSON backward compatibility
            desc.Layers.push_back(ParseLayerFromJson(root, desc.Name));
        }

        if (desc.Layers.empty())
        {
            desc.Layers.push_back(VFXLayerDesc{});
        }

        outDesc = std::move(desc);
        return true;
    }

    bool ParticlePass::SaveEffectDesc(const std::string& assetPath, const VFXEffectDesc& desc)
    {
        std::filesystem::path filePath(assetPath);
        if (filePath.is_relative())
        {
            filePath = m_projectRoot / filePath;
        }

        System::Serialization::JsonDocument doc;
        auto& root = doc.Raw();
        auto& alloc = root.GetAllocator();

        root.AddMember("schemaVersion", 2, alloc);
        root.AddMember("name", rapidjson::Value(desc.Name, alloc), alloc);
        root.AddMember("spawnRatePerSec", desc.SpawnRatePerSec, alloc);

        rapidjson::Value layersArr(rapidjson::kArrayType);
        for (const auto& layer : desc.Layers)
        {
            layersArr.PushBack(SerializeLayerToJson(layer, alloc), alloc);
        }
        root.AddMember("layers", layersArr, alloc);

        if (!doc.SaveToFile(filePath, true))
        {
            return false;
        }

        SetCachedEffectDesc(assetPath, desc);
        ENGINE_LOG_INFO("VFX", "Saved Multi-Layer VFX JSON: " + filePath.string());
        return true;
    }

    void ParticlePass::SetCachedEffectDesc(const std::string& assetPath, const VFXEffectDesc& desc)
    {
        m_effectCache[assetPath] = desc;
        if (!desc.Name.empty())
        {
            m_effectCache[desc.Name] = desc;
        }
    }

    const VFXEffectDesc& ParticlePass::GetOrLoadEffect(const std::string& assetPathOrPreset)
    {
        if (const auto cached = m_effectCache.find(assetPathOrPreset); cached != m_effectCache.end())
        {
            return cached->second;
        }

        VFXEffectDesc loaded{};
        if (LoadEffectDesc(assetPathOrPreset, loaded))
        {
            const auto [it, inserted] = m_effectCache.emplace(assetPathOrPreset, std::move(loaded));
            ENGINE_LOG_INFO("VFX", "Loaded VFX JSON: " + assetPathOrPreset + " (" + std::to_string(it->second.Layers.size()) + " layers)");
            return it->second;
        }

        // Try resolving short preset names into Assets/VFX/<name>.json
        const std::string guessedPath = "Assets/VFX/" + assetPathOrPreset + ".json";
        if (LoadEffectDesc(guessedPath, loaded))
        {
            const auto [it, inserted] = m_effectCache.emplace(assetPathOrPreset, std::move(loaded));
            return it->second;
        }

        // Fallback to Assets/VFX/HitSpark.json or SlashSpark.json if present on disk
        const char* diskFallback = (assetPathOrPreset.find("dust") != std::string::npos || assetPathOrPreset.find("dodge") != std::string::npos)
            ? "Assets/VFX/DodgeDust.json"
            : ((assetPathOrPreset.find("hit") != std::string::npos || assetPathOrPreset.find("spark") != std::string::npos)
                ? "Assets/VFX/HitSpark.json"
                : "Assets/VFX/SlashSpark.json");
        if (diskFallback != assetPathOrPreset && LoadEffectDesc(diskFallback, loaded))
        {
            const auto [it, inserted] = m_effectCache.emplace(assetPathOrPreset, std::move(loaded));
            return it->second;
        }

        return m_fallbackEffect;
    }

    f32 ParticlePass::RandomRange(f32 minVal, f32 maxVal)
    {
        if (maxVal <= minVal)
        {
            return minVal;
        }
        std::uniform_real_distribution<f32> dist(minVal, maxVal);
        return dist(m_rng);
    }

    void ParticlePass::PushParticle(const ParticleInstance& p)
    {
        if (m_particles.size() < kMaxParticles)
        {
            m_particles.push_back(p);
        }
    }

    void ParticlePass::SpawnEffect(
        const std::string& assetPathOrPreset,
        const System::Math::Vector3& worldPosition,
        const System::Math::Vector3& directionHint,
        f32 intensityScale)
    {
        if (!m_initialized || assetPathOrPreset.empty())
        {
            return;
        }

        const VFXEffectDesc& desc = GetOrLoadEffect(assetPathOrPreset);
        SpawnEffectWithDesc(desc, worldPosition, directionHint, intensityScale);
    }

    void ParticlePass::SpawnEffectWithDesc(
        const VFXEffectDesc& desc,
        const System::Math::Vector3& worldPosition,
        const System::Math::Vector3& directionHint,
        f32 intensityScale)
    {
        if (!m_initialized)
        {
            return;
        }

        const f32 sc = std::clamp(intensityScale, 0.45f, 2.5f);
        System::Math::Vector3 nDir = directionHint;
        const f32 nLen = std::sqrt(nDir.X * nDir.X + nDir.Y * nDir.Y + nDir.Z * nDir.Z);
        if (nLen > 1e-4f)
        {
            nDir.X /= nLen;
            nDir.Y /= nLen;
            nDir.Z /= nLen;
        }
        else
        {
            nDir = { 0.0f, 1.0f, 0.0f };
        }

        // Shared base slash angle per effect burst so multi-layer SlashFlare / Cross90 / ParallelClaw3 align coherently
        const f32 baseSlashAngle = RandomRange(-0.78f, 0.78f);

        for (const auto& layer : desc.Layers)
        {
            if (!layer.Enabled)
            {
                continue;
            }
            const f32 emissive = std::max(kMinEmissive, layer.EmissiveMultiplier);
            const u32 count = std::max<u32>(1, layer.SpawnCount);

            for (u32 i = 0; i < count; ++i)
            {
                if (m_particles.size() >= kMaxParticles)
                {
                    return;
                }

                ParticleInstance p{};
                p.Delay = std::max(0.0f, layer.Delay + ((layer.DelayJitter > 0.0f)
                    ? (layer.AngleMode == VFXAngleMode::ParallelClaw3
                        ? static_cast<f32>(i) * layer.DelayJitter
                        : RandomRange(0.0f, layer.DelayJitter))
                    : 0.0f));
                p.Lifetime = std::max(kMinLifetime, RandomRange(layer.LifetimeMin, layer.LifetimeMax));
                p.Gravity = layer.Gravity;
                p.Drag = layer.Drag;
                p.Shape = layer.Shape;
                p.AspectRatio = layer.AspectRatio * ((layer.Shape == ParticleShape::SparkStreak) ? RandomRange(0.8f, 1.3f) : 1.0f);
                p.ShapeParam = layer.ShapeParam;
                p.DissolveStrength = layer.DissolveStrength;
                p.Additive = layer.AdditiveBlend;
                p.AlignToVelocity = layer.AlignToVelocity;
                p.EaseOutScale = layer.EaseOutScale;

                const f32 sizeJitter = (count > 3) ? RandomRange(0.78f, 1.25f) : 1.0f;
                p.StartSize = layer.StartSize * sizeJitter * sc;
                p.EndSize = layer.EndSize * sc;

                p.StartColor = {
                    layer.StartColor.X * emissive,
                    layer.StartColor.Y * emissive,
                    layer.StartColor.Z * emissive,
                    layer.StartColor.W
                };
                p.EndColor = {
                    layer.EndColor.X * emissive,
                    layer.EndColor.Y * emissive,
                    layer.EndColor.Z * emissive,
                    layer.EndColor.W
                };

                // Position & Velocity & Rotation based on AngleMode
                if (layer.AngleMode == VFXAngleMode::ParallelClaw3)
                {
                    const f32 centerIdx = 0.5f * static_cast<f32>(count - 1);
                    const f32 off = (static_cast<f32>(i) - centerIdx) * layer.ClawSpacing * sc;
                    const f32 ang = baseSlashAngle + layer.AngleOffsetRad;
                    p.Position = {
                        worldPosition.X - std::sin(ang) * off,
                        worldPosition.Y + std::cos(ang) * off,
                        worldPosition.Z
                    };
                    p.Rotation = ang;
                    p.AngularVelocity = RandomRange(-0.4f, 0.4f);
                }
                else if (layer.AngleMode == VFXAngleMode::RingHorizontal)
                {
                    const f32 ang = (static_cast<f32>(i) / static_cast<f32>(count)) * kTwoPi + RandomRange(-0.2f, 0.2f);
                    const f32 spd = RandomRange(layer.SpeedMin, layer.SpeedMax) * std::sqrt(sc);
                    p.Position = {
                        worldPosition.X + std::cos(ang) * layer.SpawnRadius,
                        worldPosition.Y + RandomRange(-0.15f, 0.20f),
                        worldPosition.Z + std::sin(ang) * layer.SpawnRadius
                    };
                    p.Velocity = {
                        std::cos(ang) * spd,
                        RandomRange(0.4f, 2.0f) * std::max(0.25f, layer.UpwardBias * 2.5f),
                        std::sin(ang) * spd
                    };
                    p.Rotation = RandomRange(0.0f, kTwoPi);
                    p.AngularVelocity = RandomRange(-3.0f, 3.0f);
                }
                else
                {
                    const f32 r = layer.SpawnRadius;
                    p.Position = {
                        worldPosition.X + ((r > 0.0f) ? RandomRange(-r, r) : 0.0f),
                        worldPosition.Y + ((r > 0.0f) ? RandomRange(-r, r) : 0.0f),
                        worldPosition.Z + ((r > 0.0f) ? RandomRange(-r, r) : 0.0f)
                    };

                    if (layer.SpeedMax > 0.001f)
                    {
                        const f32 theta = RandomRange(0.0f, kTwoPi);
                        const f32 cosPhi = RandomRange(-0.90f, 0.95f);
                        const f32 sinPhi = std::sqrt(std::max(0.0f, 1.0f - cosPhi * cosPhi));
                        System::Math::Vector3 dir{
                            sinPhi * std::cos(theta) + nDir.X * layer.DirectionBias,
                            cosPhi + nDir.Y * layer.DirectionBias + layer.UpwardBias,
                            sinPhi * std::sin(theta) + nDir.Z * layer.DirectionBias
                        };
                        const f32 len = std::sqrt(dir.X * dir.X + dir.Y * dir.Y + dir.Z * dir.Z);
                        if (len > 1e-5f) { dir.X /= len; dir.Y /= len; dir.Z /= len; }
                        const f32 spd = RandomRange(layer.SpeedMin, layer.SpeedMax) * std::sqrt(sc);
                        p.Velocity = { dir.X * spd, dir.Y * spd, dir.Z * spd };
                    }

                    if (layer.AngleMode == VFXAngleMode::BaseSlash)
                    {
                        p.Rotation = baseSlashAngle + layer.AngleOffsetRad;
                        p.AngularVelocity = RandomRange(-0.4f, 0.4f);
                    }
                    else if (layer.AngleMode == VFXAngleMode::Cross90)
                    {
                        p.Rotation = baseSlashAngle + kPi * 0.5f + layer.AngleOffsetRad + RandomRange(-0.18f, 0.18f);
                        p.AngularVelocity = RandomRange(-0.4f, 0.4f);
                    }
                    else
                    {
                        p.Rotation = (layer.Shape == ParticleShape::CrossStar)
                            ? RandomRange(-0.45f, 0.45f)
                            : RandomRange(0.0f, kTwoPi);
                        p.AngularVelocity = (layer.Shape == ParticleShape::ShockRing || layer.Shape == ParticleShape::CrossStar)
                            ? RandomRange(-2.2f, 2.2f)
                            : RandomRange(-6.0f, 6.0f);
                    }
                }

                PushParticle(p);
            }
        }
    }

    void ParticlePass::Clear()
    {
        m_particles.clear();
    }

    void ParticlePass::Update(f32 deltaTimeSec)
    {
        if (m_particles.empty() || deltaTimeSec <= 0.0f)
        {
            return;
        }

        std::size_t writeIdx = 0;
        for (std::size_t i = 0; i < m_particles.size(); ++i)
        {
            ParticleInstance p = m_particles[i];
            if (p.Delay > 0.0f)
            {
                p.Delay = std::max(0.0f, p.Delay - deltaTimeSec);
                m_particles[writeIdx++] = p;
                continue;
            }
            p.Age += deltaTimeSec;
            if (p.Age >= p.Lifetime)
            {
                continue;
            }

            const f32 dragFactor = std::max(0.0f, 1.0f - p.Drag * deltaTimeSec);
            p.Velocity.X *= dragFactor;
            p.Velocity.Y = p.Velocity.Y * dragFactor + p.Gravity * deltaTimeSec;
            p.Velocity.Z *= dragFactor;

            p.Position.X += p.Velocity.X * deltaTimeSec;
            p.Position.Y += p.Velocity.Y * deltaTimeSec;
            p.Position.Z += p.Velocity.Z * deltaTimeSec;
            p.Rotation += p.AngularVelocity * deltaTimeSec;

            m_particles[writeIdx++] = p;
        }
        m_particles.resize(writeIdx);
    }

    void ParticlePass::Render(
        System::RHI::GraphicsDevice& device,
        const SceneCamera& camera,
        const System::Math::Matrix4x4& viewProjMatrix,
        f32 totalTimeSec,
        u32& outDrawCalls)
    {
        if (!m_initialized || m_particles.empty())
        {
            return;
        }

        m_additiveVerts.clear();
        m_alphaVerts.clear();

        static constexpr System::Math::Vector4 kQuadCorners[6] =
        {
            { -1.0f, -1.0f, 0.0f, 1.0f },
            { -1.0f,  1.0f, 0.0f, 0.0f },
            {  1.0f,  1.0f, 1.0f, 0.0f },
            { -1.0f, -1.0f, 0.0f, 1.0f },
            {  1.0f,  1.0f, 1.0f, 0.0f },
            {  1.0f, -1.0f, 1.0f, 1.0f }
        };

        const System::Math::Vector3 camRight = camera.GetRight();
        const System::Math::Vector3 camUp = camera.GetUp();

        for (const auto& p : m_particles)
        {
            if (p.Delay > 0.0f)
            {
                continue;
            }
            const f32 t = std::clamp(p.Age / p.Lifetime, 0.0f, 1.0f);
            const f32 scaleT = p.EaseOutScale ? (1.0f - std::pow(1.0f - t, kEaseOutExponent)) : t;
            const f32 size = p.StartSize + (p.EndSize - p.StartSize) * scaleT;
            const System::Math::Vector4 color{
                p.StartColor.X + (p.EndColor.X - p.StartColor.X) * t,
                p.StartColor.Y + (p.EndColor.Y - p.StartColor.Y) * t,
                p.StartColor.Z + (p.EndColor.Z - p.StartColor.Z) * t,
                p.StartColor.W + (p.EndColor.W - p.StartColor.W) * t
            };

            f32 rotation = p.Rotation;
            f32 aspectX = p.AspectRatio;
            if (p.AlignToVelocity)
            {
                const f32 vx = p.Velocity.X * camRight.X + p.Velocity.Y * camRight.Y + p.Velocity.Z * camRight.Z;
                const f32 vy = p.Velocity.X * camUp.X + p.Velocity.Y * camUp.Y + p.Velocity.Z * camUp.Z;
                const f32 projSpeed = std::sqrt(vx * vx + vy * vy);
                if (projSpeed > 0.05f)
                {
                    rotation = std::atan2(vy, vx);
                    const f32 speedStretch = std::clamp(0.45f + projSpeed * 0.095f, 0.45f, 1.35f);
                    aspectX = std::max(1.2f, p.AspectRatio * speedStretch);
                }
            }

            const System::Math::Vector4 params{ size, t, rotation, p.DissolveStrength };
            const System::Math::Vector4 shapeExt{
                static_cast<f32>(static_cast<u8>(p.Shape)),
                aspectX,
                p.ShapeParam,
                0.0f
            };

            auto& dstVec = p.Additive ? m_additiveVerts : m_alphaVerts;
            for (const auto& corner : kQuadCorners)
            {
                dstVec.push_back({ p.Position, corner, color, params, shapeExt });
            }
        }

        const u32 alphaCount = static_cast<u32>(m_alphaVerts.size());
        const u32 additiveCount = static_cast<u32>(m_additiveVerts.size());
        const u32 totalVerts = alphaCount + additiveCount;
        if (totalVerts == 0 || totalVerts > kMaxParticleVertices)
        {
            return;
        }

        const u32 frameIdx = device.GetCurrentFrameIndex();
        ParticleVertex* mapped = m_mappedVertices[frameIdx];
        if (!mapped)
        {
            return;
        }

        if (alphaCount > 0)
        {
            std::memcpy(mapped, m_alphaVerts.data(), static_cast<std::size_t>(alphaCount) * sizeof(ParticleVertex));
        }
        if (additiveCount > 0)
        {
            std::memcpy(mapped + alphaCount, m_additiveVerts.data(), static_cast<std::size_t>(additiveCount) * sizeof(ParticleVertex));
        }

        ParticleCBData cb{};
        cb.ViewProj = viewProjMatrix.M;
        cb.CameraRight = { camRight.X, camRight.Y, camRight.Z, totalTimeSec };
        cb.CameraUp = { camUp.X, camUp.Y, camUp.Z, 0.0f };
        cb.DepthParams = {
            camera.NearZ,
            camera.FarZ,
            static_cast<f32>(std::max<u32>(1u, device.GetWidth())),
            static_cast<f32>(std::max<u32>(1u, device.GetHeight()))
        };
        const D3D12_GPU_VIRTUAL_ADDRESS cbAddr = device.GetConstantBufferRing().Upload(cb);

        D3D12_VERTEX_BUFFER_VIEW vbView{};
        vbView.BufferLocation = m_vertexBuffers[frameIdx]->GetGPUVirtualAddress();
        vbView.SizeInBytes = static_cast<UINT>(totalVerts * sizeof(ParticleVertex));
        vbView.StrideInBytes = static_cast<UINT>(sizeof(ParticleVertex));

        auto* cmdList = device.GetCommandList();
        ID3D12DescriptorHeap* heaps[] = { device.GetSRVHeap().GetNative() };
        cmdList->SetDescriptorHeaps(1, heaps);
        cmdList->SetGraphicsRootSignature(m_rootSignature.Get());
        cmdList->SetGraphicsRootConstantBufferView(0, cbAddr);
        cmdList->SetGraphicsRootDescriptorTable(1, device.GetDepthSRVGPUHandle());
        cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmdList->IASetVertexBuffers(0, 1, &vbView);

        if (alphaCount > 0)
        {
            cmdList->SetPipelineState(m_alphaBlendPSO.Get());
            cmdList->DrawInstanced(alphaCount, 1, 0, 0);
            ++outDrawCalls;
        }
        if (additiveCount > 0)
        {
            cmdList->SetPipelineState(m_additivePSO.Get());
            cmdList->DrawInstanced(additiveCount, 1, alphaCount, 0);
            ++outDrawCalls;
        }
    }
} // namespace Engine::Rendering
