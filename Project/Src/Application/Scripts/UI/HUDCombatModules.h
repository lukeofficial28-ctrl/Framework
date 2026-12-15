#pragma once

#include "Application/Scripts/UI/HUDPrimitives.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Scene/World.h"

#include <DirectXMath.h>

namespace Game::UI
{
    struct CombatDrawArgs
    {
        ImDrawList* DrawList = nullptr;
        HUDScaleContext Scale{};
        const Engine::Rendering::SceneCamera* Camera = nullptr;
        const Engine::Scene::World* World = nullptr;
        const Engine::Scene::EntityRecord* Player = nullptr;
        const PlayHUDContext* HUD = nullptr;
        DirectX::XMMATRIX ViewProj{};
        float Dt = 0.016f;

        [[nodiscard]] bool ProjectToScreen(const System::Math::Vector3& worldPos, ImVec2& outScreen) const noexcept
        {
            const DirectX::XMVECTOR p = DirectX::XMVectorSet(worldPos.X, worldPos.Y, worldPos.Z, 1.0f);
            const DirectX::XMVECTOR clip = DirectX::XMVector4Transform(p, ViewProj);
            DirectX::XMFLOAT4 c{};
            DirectX::XMStoreFloat4(&c, clip);
            if (c.w <= 0.05f) return false;
            const float invW = 1.0f / c.w;
            const float ndcX = c.x * invW;
            const float ndcY = c.y * invW;
            const float ndcZ = c.z * invW;
            if (ndcZ < 0.0f || ndcZ > 1.0f || ndcX < -1.2f || ndcX > 1.2f || ndcY < -1.2f || ndcY > 1.2f)
                return false;
            outScreen.x = Scale.Origin.x + (ndcX * 0.5f + 0.5f) * Scale.Size.x;
            outScreen.y = Scale.Origin.y + (0.5f - ndcY * 0.5f) * Scale.Size.y;
            return true;
        }
    };

    void DrawPlayerStatusHUD(const CombatDrawArgs& args);
    void DrawBossAndObjectiveHUD(const CombatDrawArgs& args);
    void DrawWorldMarkersHUD(const CombatDrawArgs& args);
    void DrawComboAndHintsHUD(const CombatDrawArgs& args);
} // namespace Game::UI
