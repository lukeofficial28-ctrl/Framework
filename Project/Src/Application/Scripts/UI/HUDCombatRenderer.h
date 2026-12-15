#pragma once

#include "Application/Scripts/UI/GameHUD.h"

namespace Game::UI
{
    void DrawCombatHUDImpl(
        const Engine::Rendering::SceneCamera& sceneCamera,
        const Engine::Scene::World& world,
        const PlayHUDContext& playHUD);
} // namespace Game::UI
