#include "Application/Scripts/UI/HUDFlowOverlays.h"
#include "Application/Scripts/UI/HUDLocalization.h"
#include "Application/Scripts/UI/HUDPauseOverlay.h"
#include "Application/Scripts/UI/HUDPrimitives.h"
#include "Application/Scripts/UI/HUDResultOverlay.h"
#include "Application/Scripts/UI/HUDSettingsOverlay.h"
#include "Application/Scripts/UI/HUDTitleOverlay.h"

#include <algorithm>

namespace Game::UI
{
    void DrawGameFlowOverlaysImpl(
        const PlayHUDContext& playHUD,
        const std::function<void(Game::GameFlowAction)>& actionCallback)
    {
        // Keep active language synchronized with live UserConfig on every overlay frame
        const GameLanguage activeLang = playHUD.UserConfigPtr
            ? playHUD.UserConfigPtr->Data().Language
            : playHUD.Language;
        SetLanguage(activeLang);

        const HUDRect vpRect = ResolveHUDRect(playHUD);
        const ImVec2 vpMax(vpRect.Pos.x + vpRect.Size.x, vpRect.Pos.y + vpRect.Size.y);

        // Smooth post-warp fade-in when entering stage from TitleScene
        if (playHUD.FlowState == Game::GameFlowState::Playing && playHUD.SceneFadeInAlpha > 0.005f)
        {
            ImDrawList* fg = ImGui::GetForegroundDrawList();
            fg->AddRectFilled(
                vpRect.Pos, vpMax,
                ColRGBA(0.96f, 0.98f, 1.0f, std::clamp(playHUD.SceneFadeInAlpha, 0.0f, 1.0f)));
        }

        const bool showOverlay =
            (playHUD.FlowState != Game::GameFlowState::Playing) ||
            playHUD.IsPauseMenuOpen ||
            playHUD.IsSettingsMenuOpen;
        if (!showOverlay)
        {
            return;
        }

        // 1. Title Screen
        if (playHUD.FlowState == Game::GameFlowState::Title)
        {
            DrawTitleForegroundUI(playHUD, actionCallback);
            if (!playHUD.IsSettingsMenuOpen)
            {
                return;
            }
        }

        // 2. Mission Clear / Game Over Result Screen
        if ((playHUD.FlowState == Game::GameFlowState::StageClear ||
             playHUD.FlowState == Game::GameFlowState::GameOver) && !playHUD.IsSettingsMenuOpen)
        {
            DrawResultOverlayUI(playHUD, actionCallback);
            return;
        }

        // 3. Atmospheric Veil over Frozen Combat Scene (Pause / In-Game Settings)
        if (playHUD.FlowState != Game::GameFlowState::Title)
        {
            ImDrawList* bg = ImGui::GetBackgroundDrawList();
            bg->AddRectFilledMultiColor(
                vpRect.Pos, vpMax,
                ColRGBA(0.02f, 0.03f, 0.06f, 0.84f),
                ColRGBA(0.02f, 0.04f, 0.07f, 0.72f),
                ColRGBA(0.01f, 0.02f, 0.04f, 0.88f),
                ColRGBA(0.02f, 0.03f, 0.06f, 0.80f));
        }

        // 4. Tabbed Settings Overlay (Title or In-Game)
        if (playHUD.IsSettingsMenuOpen)
        {
            DrawSettingsOverlayUI(playHUD, actionCallback);
            return;
        }

        // 5. Pause Overlay
        if (playHUD.FlowState == Game::GameFlowState::Playing && playHUD.IsPauseMenuOpen)
        {
            DrawPauseOverlayUI(playHUD, actionCallback);
        }
    }
} // namespace Game::UI
