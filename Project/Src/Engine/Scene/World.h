#pragma once

#include "Engine/Animation/Animator.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/ColliderComponent.h"
#include "Engine/Scene/Components/CombatComponent.h"
#include "Engine/Scene/Components/EnemyAIComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshComponent.h"
#include "Engine/Scene/Components/TransformComponent.h"
#include "System/Core/CoreTypes.h"
#include "System/Core/Math.h"

#include <string>
#include <vector>

namespace Engine::Scene
{
    struct EntityTag {};
    using EntityId = Handle<EntityTag>;

    struct SceneEnvironmentSettings
    {
        System::Math::Vector3 AmbientSkyColor{ 0.34f, 0.42f, 0.56f };
        System::Math::Vector3 AmbientGroundColor{ 0.14f, 0.13f, 0.12f };
        System::Math::Vector4 ClearColor{ 0.09f, 0.11f, 0.15f, 1.0f };
    };

    struct EntityRecord
    {
        EntityId Id{};
        std::string Name;
        TransformComponent Transform{};
        MeshRendererComponent MeshRenderer{};
        DirectionalLightComponent DirectionalLight{};
        CameraComponent Camera{};
        Animation::Animator Animator{};
        CombatComponent Combat{};
        EnemyAIComponent EnemyAI{};
        BoxColliderComponent BoxCollider{};
        bool Active = true;
    };

    class World final
    {
    public:
        EntityId CreateEntity(std::string name);
        void DestroyEntity(EntityId id);
        void Clear();
        void UpdateTransforms();

        [[nodiscard]] EntityRecord* FindEntity(EntityId id);
        [[nodiscard]] const EntityRecord* FindEntity(EntityId id) const;
        [[nodiscard]] EntityRecord* FindEntityByName(const std::string& name);
        [[nodiscard]] const EntityRecord* FindEntityByName(const std::string& name) const;
        [[nodiscard]] std::vector<EntityRecord>& GetEntities() noexcept { return m_entities; }
        [[nodiscard]] const std::vector<EntityRecord>& GetEntities() const noexcept { return m_entities; }

        [[nodiscard]] SceneEnvironmentSettings& GetEnvironment() noexcept { return m_environment; }
        [[nodiscard]] const SceneEnvironmentSettings& GetEnvironment() const noexcept { return m_environment; }

    private:
        std::vector<EntityRecord> m_entities;
        SceneEnvironmentSettings m_environment{};
        u32 m_nextGeneration = 1;
    };
} // namespace Engine::Scene
