#pragma once

#include "System/Core/BuildConfig.h"
#include "System/RHI/DescriptorHeap.h"
#include "System/RHI/GraphicsDevice.h"
#include "Engine/Rendering/Mesh.h"

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Engine::Rendering
{
    class MeshLibrary final : public System::Core::NonCopyable
    {
    public:
        bool Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& projectRoot);
        void Shutdown();

        [[nodiscard]] const GPUMesh* GetOrLoad(const std::string& assetKey);
        [[nodiscard]] bool IsLoaded(const std::string& assetKey) const noexcept;
        bool RegisterLoadedMesh(const std::string& assetKey, const MeshData& meshData);
        bool ReloadAsset(const std::string& assetKey);

        // Scans Assets/Art/ recursively for .glb and .gltf files and returns project-relative paths.
        [[nodiscard]] std::vector<std::string> ScanArtModelAssets() const;
        [[nodiscard]] System::RHI::DescriptorAllocation GetDefaultWhiteTextureSRV() const noexcept
        {
            return m_defaultWhiteSRV;
        }
        [[nodiscard]] System::RHI::DescriptorAllocation GetDefaultBlackTextureSRV() const noexcept
        {
            return m_defaultBlackSRV;
        }

    private:
        bool RegisterPrimitive(const std::string& key, const MeshData& meshData);

        System::RHI::GraphicsDevice* m_device = nullptr;
        std::filesystem::path m_projectRoot;
        std::unordered_map<std::string, std::unique_ptr<GPUMesh>> m_cache;

        System::RHI::ComPtr<ID3D12Resource> m_defaultWhiteTexture;
        System::RHI::DescriptorAllocation m_defaultWhiteSRV{};
        System::RHI::ComPtr<ID3D12Resource> m_defaultBlackTexture;
        System::RHI::DescriptorAllocation m_defaultBlackSRV{};
    };
} // namespace Engine::Rendering
