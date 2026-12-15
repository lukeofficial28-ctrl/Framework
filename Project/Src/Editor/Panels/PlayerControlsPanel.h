#pragma once

#include "System/Core/BuildConfig.h"

#if WITH_EDITOR

#include "Application/Scripts/Character/Player/PlayerBase.h"
#include "System/Platform/InputDevice.h"
#include "Engine/Scene/World.h"
#include "Engine/Data/PlayerControlsConfig.h"

#include <string>

namespace Editor
{
    // Editor settings panel for player_controls.json (keybinds, camera sensitivity,
    // auto lock-on switch, and equipped WeaponBase selector).
    class PlayerControlsWindow final
    {
    public:
        void Draw(
            Engine::Serialization::PlayerControlsConfig& controlsConfig,
            System::Platform::InputDevice& inputManager,
            Game::PlayerBase& player,
            Engine::Scene::World& world);

    private:
        int m_capturingBindingIndex = -1;
        std::string m_statusMessage;
    };
} // namespace Editor

#endif // WITH_EDITOR
