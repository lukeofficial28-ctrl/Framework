#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"
#include "System/RHI/DescriptorHeap.h"
#include "System/RHI/GraphicsDevice.h"

#include <filesystem>

namespace Engine::Rendering
{
    struct PostProcessSettings
    {
        bool BloomEnabled = true;
        bool FXAAEnabled = true;
        f32 BloomThreshold = 1.25f;
        f32 BloomSoftKnee = 0.25f;
        f32 BloomIntensity = 0.45f;
        f32 Exposure = 1.05f;

        // Cinematic grading (MISSION CLEAR / SIGNAL LOST / Impact spikes)
        f32 Desaturation = 0.0f;         // 0..1 selective monochrome
        f32 PreserveEnergy = 1.0f;       // 0..1 preserve high-emissive cyan/gold/red during monochrome
        f32 ChromaticAberration = 0.0f;  // radial RGB split
        f32 VignetteAdd = 0.0f;          // extra vignette intensity
        f32 VignetteColorR = 0.0f;
        f32 VignetteColorG = 0.0f;
        f32 VignetteColorB = 0.0f;
        f32 FlashAmount = 0.0f;
        f32 RadialBlur = 0.0f;           // 0..1 edge-weighted radial speed blur (dash/counter/ult/plunge)
        f32 BloomIntensityAdd = 0.0f;    // Transient combat impact HDR bloom boost (never mutates user slider)
    };

    class PostProcessSystem final : public System::Core::NonCopyable
    {
    public:
        static constexpr DXGI_FORMAT kHDRFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;

        bool Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot);
        void Shutdown(System::RHI::GraphicsDevice& device);
        bool OnResize(System::RHI::GraphicsDevice& device, u32 width, u32 height);

        // Transitions HDR scene buffer to RENDER_TARGET and binds it with the main DSV.
        void BeginHDRScenePass(
            System::RHI::GraphicsDevice& device,
            const f32 clearColor[4]);

        // Rebinds the active HDR RTV with or without the main DSV (used around depth-SRV reads like soft particles).
        void BindHDRRenderTarget(System::RHI::GraphicsDevice& device, bool withDepth) noexcept;

        // Runs Bright-Pass -> Gaussian Blur H/V -> Final ACES ToneMap composite into BackBuffer
        // (optionally fitted cleanly into an editor docked viewport rect).
        void EndHDRAndCompositeToBackBuffer(
            System::RHI::GraphicsDevice& device,
            u32& outDrawCalls,
            const D3D12_VIEWPORT* outputViewport = nullptr);

        [[nodiscard]] PostProcessSettings& GetSettings() noexcept { return m_settings; }
        [[nodiscard]] const PostProcessSettings& GetSettings() const noexcept { return m_settings; }
        [[nodiscard]] bool IsReady() const noexcept { return m_compositePSO != nullptr && m_hdrSceneColor != nullptr; }

    private:
        bool CreateRenderTargets(System::RHI::GraphicsDevice& device, u32 width, u32 height);
        void ReleaseRenderTargets();

        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_bloomExtractPSO;
        System::RHI::ComPtr<ID3D12PipelineState> m_gaussianBlurPSO;
        System::RHI::ComPtr<ID3D12PipelineState> m_compositePSO;
        System::RHI::ComPtr<ID3D12PipelineState> m_fxaaPSO;

        System::RHI::ComPtr<ID3D12Resource> m_hdrSceneColor;
        System::RHI::ComPtr<ID3D12Resource> m_bloomA; // Half-res bright & final blurred
        System::RHI::ComPtr<ID3D12Resource> m_bloomB; // Half-res horizontal blur scratch
        System::RHI::ComPtr<ID3D12Resource> m_ldrColor; // Intermediate LDR RT for FXAA pass

        System::RHI::DescriptorAllocation m_hdrRTV{};
        System::RHI::DescriptorAllocation m_hdrSRV{};
        System::RHI::DescriptorAllocation m_bloomARTV{};
        System::RHI::DescriptorAllocation m_bloomASRV{};
        System::RHI::DescriptorAllocation m_bloomBRTV{};
        System::RHI::DescriptorAllocation m_bloomBSRV{};
        System::RHI::DescriptorAllocation m_ldrRTV{};
        System::RHI::DescriptorAllocation m_ldrSRV{};

        D3D12_RESOURCE_STATES m_hdrState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        D3D12_RESOURCE_STATES m_bloomAState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        D3D12_RESOURCE_STATES m_bloomBState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        D3D12_RESOURCE_STATES m_ldrState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

        u32 m_width = 0;
        u32 m_height = 0;
        u32 m_bloomWidth = 0;
        u32 m_bloomHeight = 0;
        PostProcessSettings m_settings{};
        bool m_descriptorsAllocated = false;
    };
} // namespace Engine::Rendering
