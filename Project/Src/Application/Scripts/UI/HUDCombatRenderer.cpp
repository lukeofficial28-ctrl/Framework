#include "Application/Scripts/UI/HUDCombatRenderer.h"
#include "Application/Scripts/UI/HUDCombatModules.h"
#include "Application/Scripts/UI/HUDLocalization.h"

namespace Game::UI
{
    void DrawCombatHUDImpl(
        const Engine::Rendering::SceneCamera& sceneCamera,
        const Engine::Scene::World& world,
        const PlayHUDContext& playHUD)
    {
        if (playHUD.FlowState == Game::GameFlowState::StageClear ||
            playHUD.FlowState == Game::GameFlowState::GameOver)
        {
            return;
        }

        // Sync active UI language immediately from live UserConfig
        const GameLanguage activeLang = playHUD.UserConfigPtr
            ? playHUD.UserConfigPtr->Data().Language
            : playHUD.Language;
        SetLanguage(activeLang);

        auto& anim = GetHUDAnimState();
        const float dt = anim.ComputeCombatDt(playHUD.TotalTimeSec);
        anim.PruneStaleTrails(playHUD.TotalTimeSec);

        const HUDScaleContext sc = ResolveScaleContext(playHUD);
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        dl->PushClipRect(sc.Origin, sc.Max(), true);

        const float aspect = (sc.Size.y > 0.0f) ? (sc.Size.x / sc.Size.y) : 1.777f;

        CombatDrawArgs args{};
        args.DrawList = dl;
        args.Scale    = sc;
        args.Camera   = &sceneCamera;
        args.World    = &world;
        args.Player   = world.FindEntityByName("PlayerCharacter");
        args.HUD      = &playHUD;
        args.ViewProj = sceneCamera.GetViewProjectionMatrix(aspect).ToXMMatrix();
        args.Dt       = dt;

        // Clean layered order: World markers -> Boss & Objective -> Combo -> Player Vital
        DrawWorldMarkersHUD(args);
        DrawBossAndObjectiveHUD(args);
        DrawComboAndHintsHUD(args);
        DrawPlayerStatusHUD(args);

        dl->PopClipRect();
    }
} // namespace Game::UI
