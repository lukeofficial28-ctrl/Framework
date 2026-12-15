#pragma once

#include "Application/Scripts/UI/GameHUD.h"

namespace Game::UI
{
    void DrawGameFlowOverlaysImpl(
        const PlayHUDContext& playHUD,
        const std::function<void(Game::GameFlowAction)>& actionCallback);
} // namespace Game::UI
