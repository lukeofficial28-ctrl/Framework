#pragma once

#include "Application/Scripts/UI/GameHUD.h"

#include <functional>

namespace Game::UI
{
    void DrawResultOverlayUI(
        const PlayHUDContext& playHUD,
        const std::function<void(Game::GameFlowAction)>& actionCallback);
} // namespace Game::UI
