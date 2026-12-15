#include "Application/Scripts/UI/GameHUD.h"
#include "Application/Scripts/UI/HUDCombatRenderer.h"
#include "Application/Scripts/UI/HUDFlowOverlays.h"
#include "Application/Scripts/UI/HUDPrimitives.h"

namespace Game
{
    void GameHUDRenderer::SetFonts(const GameHUDFonts& fonts) noexcept
    {
        UI::SetHUDFonts(fonts);
    }

    const GameHUDFonts& GameHUDRenderer::GetFonts() noexcept
    {
        return UI::GetHUDFonts();
    }

    void GameHUDRenderer::DrawCombatHUD(
        const Engine::Rendering::SceneCamera& sceneCamera,
        const Engine::Scene::World& world,
        const PlayHUDContext& playHUD)
    {
        UI::DrawCombatHUDImpl(sceneCamera, world, playHUD);
    }

    void GameHUDRenderer::DrawGameFlowOverlays(
        const PlayHUDContext& playHUD,
        const std::function<void(Game::GameFlowAction)>& actionCallback)
    {
        UI::DrawGameFlowOverlaysImpl(playHUD, actionCallback);
    }
} // namespace Game