#pragma once

#include "System/Core/BuildConfig.h"

#if WITH_EDITOR

#include "Engine/Rendering/RenderPipeline.h"
#include "Engine/Scene/World.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace Editor
{
    enum class AssetCategory : std::uint8_t
    {
        All = 0,
        Model,
        Texture,
        Shader,
        Animation,
        Font,
        Scene,
        Prefab,
        Sound,
        Data,
        VFX
    };

    struct AssetEntry
    {
        std::string RelativePath;
        std::string FileName;
        std::string ExtensionLower;
        std::string Guid;
        AssetCategory Category = AssetCategory::Data;
        std::uintmax_t FileSizeBytes = 0;
        bool HasMeta = false;
        bool HasDdsCache = false;
    };

    class AssetBrowserWindow final
    {
    public:
        void Refresh(const Engine::Rendering::MeshLibrary& meshLibrary);

        void Draw(
            bool isPlayMode,
            Engine::Rendering::RenderPipeline& renderPipeline,
            Engine::Scene::World& world,
            Engine::Scene::EntityId selectedEntityId,
            char* outMeshPathBuffer,
            std::size_t meshPathBufferSize);

        [[nodiscard]] const std::vector<std::string>& GetDiscoveredModels() const noexcept
        {
            return m_discoveredArtModels;
        }

    private:
        void ScanAllAssets();
        void ScanAndCreateMetaFiles();
        void StartDdsConversionAsync(bool forceRebuild);
        void ApplyModelToSelected(
            const std::string& assetPath,
            bool isPlayMode,
            Engine::Rendering::RenderPipeline& renderPipeline,
            Engine::Scene::World& world,
            Engine::Scene::EntityId selectedEntityId,
            char* outMeshPathBuffer,
            std::size_t meshPathBufferSize);
        void SpawnModelIntoScene(
            const std::string& assetPath,
            bool isPlayMode,
            Engine::Rendering::RenderPipeline& renderPipeline,
            Engine::Scene::World& world);

        std::vector<std::string> m_discoveredArtModels;
        std::vector<AssetEntry> m_allAssets;
        bool m_scannedOnce = false;

        char m_searchBuffer[128]{};
        AssetCategory m_activeCategory = AssetCategory::All;
        bool m_gridView = true;
        int m_selectedAssetIdx = -1;
        std::string m_statusBanner;

        // Async DirectXTex DDS optimization progress
        std::atomic<bool> m_ddsRunning{ false };
        std::atomic<int> m_ddsDone{ 0 };
        std::atomic<int> m_ddsTotal{ 0 };
        std::atomic<int> m_ddsConverted{ 0 };
        std::atomic<int> m_ddsSkipped{ 0 };
        std::mutex m_ddsStatusMutex;
        std::string m_ddsCurrentFile;
    };
} // namespace Editor

#endif // WITH_EDITOR
