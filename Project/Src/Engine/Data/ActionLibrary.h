#pragma once

#include "Engine/Animation/ActionDefinition.h"

#include <filesystem>
#include <string>
#include <vector>

namespace Engine::Serialization
{
    class ActionLibrary final
    {
    public:
        void Initialize(const std::filesystem::path& projectRoot);
        void Refresh();

        [[nodiscard]] std::vector<std::string> GetCharacterIds() const;
        [[nodiscard]] const Animation::CharacterActionSet* FindActionSet(const std::string& characterId) const;
        [[nodiscard]] const Animation::CharacterActionSet* FindActionSetByModelPath(const std::string& modelAssetPath) const;
        [[nodiscard]] Animation::CharacterActionSet* FindActionSetMutable(const std::string& characterId);
        [[nodiscard]] Animation::CharacterActionSet* FindActionSetByModelPathMutable(const std::string& modelAssetPath);

        bool SaveActionSet(const Animation::CharacterActionSet& actionSet);
        bool LoadActionSet(const std::filesystem::path& path, Animation::CharacterActionSet& outSet) const;

    private:
        void EnsureStarterActionSets();
        std::filesystem::path GetActionSetPath(const std::string& characterId) const;

        std::filesystem::path m_projectRoot;
        std::filesystem::path m_actionsDir;
        std::vector<Animation::CharacterActionSet> m_sets;
    };
} // namespace Engine::Serialization
