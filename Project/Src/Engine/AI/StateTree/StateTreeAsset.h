#pragma once

#include "Engine/AI/StateTree/StateTreeTypes.h"

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Engine::AI
{
    // Data asset representing a complete hierarchical StateTree (loaded from / saved to Assets/Data/AI/*.json).
    struct StateTreeAsset
    {
        std::string Name = "ST_EnemyWarrior";
        std::filesystem::path AssetPath;
        std::vector<StateTreeNode> Nodes;

        void BuildHierarchy();
        [[nodiscard]] i32 FindNodeIndex(const std::string& id) const noexcept;
        [[nodiscard]] i32 FindRootIndex() const noexcept;

        static StateTreeAsset CreateDefaultEnemyWarriorTree();
    };

    class StateTreeSerializer final
    {
    public:
        static bool LoadFromFile(const std::filesystem::path& path, StateTreeAsset& outAsset);
        static bool SaveToFile(const std::filesystem::path& path, const StateTreeAsset& asset);
    };

    // Shared library of StateTree assets (supports hot-reload & Editor live editing).
    class StateTreeLibrary final
    {
    public:
        void Initialize(const std::filesystem::path& projectRoot);
        [[nodiscard]] std::shared_ptr<StateTreeAsset> GetOrLoad(const std::string& relativePath);
        bool SaveAsset(const std::string& relativePath);
        [[nodiscard]] const std::unordered_map<std::string, std::shared_ptr<StateTreeAsset>>& GetLoadedAssets() const noexcept { return m_assets; }

    private:
        std::filesystem::path m_projectRoot;
        std::unordered_map<std::string, std::shared_ptr<StateTreeAsset>> m_assets;
    };
} // namespace Engine::AI
