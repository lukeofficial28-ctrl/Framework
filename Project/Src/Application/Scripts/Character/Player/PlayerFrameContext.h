#pragma once

#include "Application/Scripts/Character/Player/PlayerBase.h"
#include "Application/Scripts/Character/CombatSystem.h"
#include "Application/Scripts/Character/Enemies/EnemyAISystem.h"
#include "Application/Scripts/Stage/BattleRecordSystem.h"
#include "Engine/Rendering/Passes/ArcBoltPass.h"
#include "Engine/Rendering/Passes/AuraShellPass.h"
#include "Engine/Rendering/Passes/DebugPass.h"
#include "Engine/Rendering/Passes/GhostTrailPass.h"
#include "Engine/Rendering/Passes/GroundFissurePass.h"
#include "Engine/Rendering/Passes/HoloRingPass.h"
#include "Engine/Rendering/Passes/ParticlePass.h"
#include "Engine/Rendering/Passes/SpatialRiftPass.h"
#include "Engine/Rendering/Passes/TrailPass.h"

namespace Game
{
    struct PlayerBase::FrameContext
    {
        const System::Platform::InputDevice& Input;
        Engine::f32 DeltaTimeSec;
        Engine::f32 UnscaledDeltaTimeSec;
        bool AllowPlayerControl;
        bool AllowAttackClick;
        bool ShowDebugHitBoxes;
        bool RmbQuickTapDodge;
        Engine::f32 CamYaw;

        Engine::Scene::EntityRecord& Player;
        const Engine::Rendering::GPUMesh* PlayerMesh;
        const CharacterArchetype* PlayerArch;
        const Engine::Animation::CharacterActionSet* PlayerActionSet;
        const Engine::Scene::EntityRecord* LockedTarget;

        Engine::Scene::World& World;
        Engine::Rendering::MeshLibrary& MeshLibrary;
        Engine::Rendering::SceneCamera& Camera;
        Engine::Rendering::ParticlePass& ParticlePass;
        Engine::Rendering::TrailPass& TrailPass;
        Engine::Rendering::DebugPass& DebugPass;
        Engine::Audio::AudioManager& AudioManager;
        CombatSystem& Combat;
        const EnemyAISystem& EnemyAI;
        BattleRecordSystem* BattleRecord;
        Engine::Rendering::GhostTrailPass* GhostTrailPass;
        Engine::Rendering::ArcBoltPass* ArcBoltPass;
        Engine::Rendering::GroundFissurePass* GroundFissurePass;
        Engine::Rendering::SpatialRiftPass* SpatialRiftPass;
        Engine::Rendering::AuraShellPass* AuraShellPass;

        bool HasMoveInput = false;
        System::Math::Vector3 CamRelMoveDir{ 0.0f, 0.0f, 0.0f };

        [[nodiscard]] const Engine::Animation::ActionAsset* FindActionById(const std::string& id) const noexcept
        {
            if (!PlayerActionSet) return nullptr;
            for (const auto& act : PlayerActionSet->Actions)
            {
                if (act.Id == id || act.ClipName == id) return &act;
            }
            return nullptr;
        }
    };
} // namespace Game