#include "Engine/Scene/World.h"

#include <algorithm>

namespace Engine::Scene
{
    EntityId World::CreateEntity(std::string name)
    {
        EntityRecord rec;
        rec.Id.Index = static_cast<u32>(m_entities.size());
        rec.Id.Generation = m_nextGeneration++;
        rec.Name = std::move(name);
        rec.Transform.Dirty = true;
        m_entities.push_back(std::move(rec));
        return m_entities.back().Id;
    }

    void World::DestroyEntity(EntityId id)
    {
        const auto it = std::find_if(m_entities.begin(), m_entities.end(),
            [id](const EntityRecord& e) { return e.Id == id; });
        if (it != m_entities.end())
        {
            it->Active = false;
        }
    }

    void World::Clear()
    {
        m_entities.clear();
        m_environment = {};
    }

    void World::UpdateTransforms()
    {
        for (auto& entity : m_entities)
        {
            if (!entity.Active || !entity.Transform.Dirty || entity.Transform.UseDirectWorldMatrix)
            {
                continue;
            }

            entity.Transform.WorldMatrix = System::Math::Matrix4x4::CreateTRS(
                entity.Transform.Position,
                entity.Transform.RotationEuler,
                entity.Transform.Scale);
            entity.Transform.Dirty = false;
        }
    }

    EntityRecord* World::FindEntity(EntityId id)
    {
        const auto it = std::find_if(m_entities.begin(), m_entities.end(),
            [id](const EntityRecord& e) { return e.Active && e.Id == id; });
        return (it != m_entities.end()) ? &(*it) : nullptr;
    }

    const EntityRecord* World::FindEntity(EntityId id) const
    {
        const auto it = std::find_if(m_entities.begin(), m_entities.end(),
            [id](const EntityRecord& e) { return e.Active && e.Id == id; });
        return (it != m_entities.end()) ? &(*it) : nullptr;
    }

    EntityRecord* World::FindEntityByName(const std::string& name)
    {
        const auto it = std::find_if(m_entities.begin(), m_entities.end(),
            [&name](const EntityRecord& e) { return e.Active && e.Name == name; });
        return (it != m_entities.end()) ? &(*it) : nullptr;
    }

    const EntityRecord* World::FindEntityByName(const std::string& name) const
    {
        const auto it = std::find_if(m_entities.begin(), m_entities.end(),
            [&name](const EntityRecord& e) { return e.Active && e.Name == name; });
        return (it != m_entities.end()) ? &(*it) : nullptr;
    }
} // namespace Engine::Scene
