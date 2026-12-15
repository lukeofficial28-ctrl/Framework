#pragma once

#include "Application/Scripts/UI/GameHUD.h"

#include <functional>

namespace Game::UI
{
    void DrawPauseOverlayUI(
        const PlayHUDContext& playHUD,
        const std::function<void(Game::GameFlowAction)>& actionCallback);
} // namespace Game::UI
