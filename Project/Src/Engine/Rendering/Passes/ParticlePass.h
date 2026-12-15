#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"
#include "System/RHI/GraphicsDevice.h"
#include "System/Core/Math.h"
#include "Engine/Rendering/SceneCamera.h"

#include <array>
#include <filesystem>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

namespace Engine::Rendering
{
    enum class ParticleShape : u8
    {
        SoftOrb = 0,
        SlashFlare = 1,
        ShockRing = 2,
        SparkStreak = 3,
        CrossStar = 4
    };

    enum class VFXAngleMode : u8
    {
        Random = 0,
        BaseSlash = 1,
        Cross90 = 2,
        ParallelClaw3 = 3,
        RingHorizontal = 4
    };

    struct VFXLayerDesc
    {
        std::string LayerName = "Layer_0";
        ParticleShape Shape = ParticleShape::SoftOrb;
        VFXAngleMode AngleMode = VFXAngleMode::Random;
        u32 SpawnCount = 16;
        f32 Delay = 0.0f;
        f32 DelayJitter = 0.0f;
        f32 LifetimeMin = 0.16f;
        f32 LifetimeMax = 0.34f;
        f32 SpeedMin = 1.5f;
        f32 SpeedMax = 5.0f;
        f32 DirectionBias = 0.35f;
        f32 UpwardBias = 0.0f;
        f32 SpawnRadius = 0.16f;
        f32 Gravity = -4.0f;
        f32 Drag = 2.0f;
        f32 StartSize = 0.20f;
        f32 EndSize = 0.03f;
        f32 AspectRatio = 1.0f;
        f32 ShapeParam = 0.15f;
        f32 AngleOffsetRad = 0.0f;
        f32 ClawSpacing = 0.16f;
        System::Math::Vector4 StartColor{ 0.4f, 0.9f, 1.0f, 1.0f };
        System::Math::Vector4 EndColor{ 0.1f, 0.3f, 1.0f, 0.0f };
        f32 EmissiveMultiplier = 1.6f;
        bool AdditiveBlend = true;
        f32 DissolveStrength = 0.85f;
        bool AlignToVelocity = false;
        bool EaseOutScale = false;
        bool Enabled = true; // Editor solo/mute toggle (not saved as disabled unless desired)
    };

    struct VFXEffectDesc
    {
        std::string Name = "DefaultVFX";
        f32 SpawnRatePerSec = 0.0f;
        std::vector<VFXLayerDesc> Layers{ VFXLayerDesc{} };
    };

    struct ParticleVertex
    {
        System::Math::Vector3 CenterWS{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector4 CornerUV{ 0.0f, 0.0f, 0.0f, 0.0f };
        System::Math::Vector4 Color{ 1.0f, 1.0f, 1.0f, 1.0f };
        System::Math::Vector4 Params{ 0.2f, 0.0f, 0.0f, 0.8f };
        System::Math::Vector4 ShapeExt{ 0.0f, 1.0f, 0.15f, 0.0f };
    };

    class ParticlePass final : public System::Core::NonCopyable
    {
    public:
        static constexpr u32 kMaxParticles = 4096;
        static constexpr u32 kVerticesPerParticle = 6;
        static constexpr u32 kMaxParticleVertices = kMaxParticles * kVerticesPerParticle;

        bool Initialize(
            System::RHI::GraphicsDevice& device,
            const std::filesystem::path& projectRoot,
            const std::filesystem::path& shaderRoot,
            DXGI_FORMAT rtvFormat = DXGI_FORMAT_R16G16B16A16_FLOAT);
        void Shutdown();

        void SpawnEffect(
            const std::string& assetPathOrPreset,
            const System::Math::Vector3& worldPosition,
            const System::Math::Vector3& directionHint = { 0.0f, 1.0f, 0.0f },
            f32 intensityScale = 1.0f);

        void SpawnEffectWithDesc(
            const VFXEffectDesc& desc,
            const System::Math::Vector3& worldPosition,
            const System::Math::Vector3& directionHint = { 0.0f, 1.0f, 0.0f },
            f32 intensityScale = 1.0f);

        // Clears JSON effect cache so modified Assets/VFX/*.json files reload on next spawn
        void ReloadAllEffects();

        [[nodiscard]] std::vector<std::string> ScanVFXAssets() const;
        bool LoadEffectDesc(const std::string& assetPath, VFXEffectDesc& outDesc) const;
        bool SaveEffectDesc(const std::string& assetPath, const VFXEffectDesc& desc);
        void SetCachedEffectDesc(const std::string& assetPath, const VFXEffectDesc& desc);

        void Clear();
        void Update(f32 deltaTimeSec);
        void Render(
            System::RHI::GraphicsDevice& device,
            const SceneCamera& camera,
            const System::Math::Matrix4x4& viewProjMatrix,
            f32 totalTimeSec,
            u32& outDrawCalls);

        [[nodiscard]] u32 GetActiveParticleCount() const noexcept { return static_cast<u32>(m_particles.size()); }

        [[nodiscard]] static const char* ShapeToString(ParticleShape shape) noexcept;
        [[nodiscard]] static ParticleShape StringToShape(const std::string& str) noexcept;
        [[nodiscard]] static const char* AngleModeToString(VFXAngleMode mode) noexcept;
        [[nodiscard]] static VFXAngleMode StringToAngleMode(const std::string& str) noexcept;

    private:
        struct ParticleInstance
        {
            System::Math::Vector3 Position{ 0.0f, 0.0f, 0.0f };
            System::Math::Vector3 Velocity{ 0.0f, 0.0f, 0.0f };
            f32 Delay = 0.0f;
            f32 Age = 0.0f;
            f32 Lifetime = 0.3f;
            f32 Gravity = -4.0f;
            f32 Drag = 2.0f;
            f32 StartSize = 0.2f;
            f32 EndSize = 0.03f;
            f32 Rotation = 0.0f;
            f32 AngularVelocity = 0.0f;
            f32 DissolveStrength = 0.85f;
            f32 AspectRatio = 1.0f;
            f32 ShapeParam = 0.15f;
            System::Math::Vector4 StartColor{ 1.0f, 1.0f, 1.0f, 1.0f };
            System::Math::Vector4 EndColor{ 1.0f, 1.0f, 1.0f, 0.0f };
            ParticleShape Shape = ParticleShape::SoftOrb;
            bool Additive = true;
            bool AlignToVelocity = false;
            bool EaseOutScale = false;
        };

        void PushParticle(const ParticleInstance& p);
        const VFXEffectDesc& GetOrLoadEffect(const std::string& assetPathOrPreset);
        f32 RandomRange(f32 minVal, f32 maxVal);

        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_additivePSO;
        System::RHI::ComPtr<ID3D12PipelineState> m_alphaBlendPSO;

        std::array<System::RHI::ComPtr<ID3D12Resource>, System::RHI::kFrameCount> m_vertexBuffers;
        std::array<ParticleVertex*, System::RHI::kFrameCount> m_mappedVertices{};

        std::filesystem::path m_projectRoot;
        std::unordered_map<std::string, VFXEffectDesc> m_effectCache;
        VFXEffectDesc m_fallbackEffect{};
        std::vector<ParticleInstance> m_particles;
        std::vector<ParticleVertex> m_additiveVerts;
        std::vector<ParticleVertex> m_alphaVerts;
        std::mt19937 m_rng{ 0xA1B2C3D4u };
        bool m_initialized = false;
    };

    using VFXSystem = ParticlePass;
} // namespace Engine::Rendering
