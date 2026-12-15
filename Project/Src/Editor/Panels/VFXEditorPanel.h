#pragma once

#include "System/Core/BuildConfig.h"

#if WITH_EDITOR

#include "Application/Scripts/Character/CharacterBase.h"
#include "System/Core/Math.h"
#include "Engine/Rendering/Passes/ParticlePass.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Rendering/Passes/TrailPass.h"
#include "Engine/Scene/World.h"

#include <functional>
#include <string>
#include <vector>

namespace Editor
{
    class VFXEditorWindow final
    {
    public:
        using ExitPlayCallback = std::function<void()>;

        void Initialize(Engine::Rendering::ParticlePass& ParticlePass);
        void SetExitPlayCallback(ExitPlayCallback cb) { m_exitPlayCb = std::move(cb); }

        [[nodiscard]] bool IsInVFXLab() const noexcept { return m_inVFXLab; }
        [[nodiscard]] float GetPreviewTimeScale() const noexcept { return m_inVFXLab ? m_previewTimeScale : 1.0f; }

        void DrawAndUpdate(
            float deltaTimeSec,
            bool drawWindow,
            const Game::CharacterLibrary& characterLibrary,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Rendering::TrailPass& TrailPass);

    private:
        void RefreshAssetList(Engine::Rendering::ParticlePass& ParticlePass);
        void SelectAsset(const std::string& assetPath, Engine::Rendering::ParticlePass& ParticlePass);

        void LaunchVFXLab(
            const Game::CharacterLibrary& characterLibrary,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Rendering::TrailPass& TrailPass);
        void RebuildLabReferenceActor(
            const Game::CharacterLibrary& characterLibrary,
            Engine::Scene::World& world) const;
        void ApplyVFXStudioTheme(Engine::Scene::World& world) const;
        void ReturnToMainScene(
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Rendering::TrailPass& TrailPass);

        System::Math::Vector3 ResolvePreviewPosition(const Engine::Scene::World& world) const;
        System::Math::Vector3 ResolvePreviewDirection() const;
        void SpawnPreviewWithSoloFilter(
            Engine::Rendering::ParticlePass& ParticlePass,
            const System::Math::Vector3& pos,
            const System::Math::Vector3& dir) const;
        void SpawnSingleLayerPreview(
            int layerIndex,
            Engine::Rendering::ParticlePass& ParticlePass,
            const System::Math::Vector3& pos,
            const System::Math::Vector3& dir) const;

        // 3-Pane Pro VFX Studio Draw Methods
        void DrawLibraryPanel(
            const Game::CharacterLibrary& characterLibrary,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Rendering::TrailPass& TrailPass,
            const System::Math::Vector3& previewPos,
            const System::Math::Vector3& previewDir);
        void DrawTimelinePanel(
            Engine::Rendering::ParticlePass& ParticlePass,
            const System::Math::Vector3& previewPos,
            const System::Math::Vector3& previewDir,
            bool& outModified);
        void DrawInspectorPanel(
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Rendering::TrailPass& TrailPass,
            const System::Math::Vector3& previewPos,
            const System::Math::Vector3& previewDir,
            bool& outModified);

        static Engine::Rendering::VFXEffectDesc BuildStarterTemplate(int templateIdx, const std::string& name);

        std::vector<std::string> m_vfxAssets;
        std::string m_selectedAssetPath;
        Engine::Rendering::VFXEffectDesc m_editingDesc{};
        int m_selectedLayerIndex = 0;
        int m_soloLayerIndex = -1; // -1 = no solo, >= 0 = preview only this layer
        bool m_hasLoadedAsset = false;
        bool m_dirtyUnsaved = false;

        // Interactive timeline bar drag state
        int m_dragLayerIndex = -1;
        int m_dragMode = 0; // 0: none, 1: move delay, 2: resize lifetime
        float m_dragOrigDelay = 0.0f;
        float m_dragOrigLifeMax = 0.25f;
        float m_dragStartMouseX = 0.0f;

        // Dedicated VFX Lab studio state (protects Main Scene via snapshot)
        Engine::Scene::World m_savedMainWorld;
        Engine::Rendering::SceneCamera m_savedMainCamera;
        bool m_hasSavedMainScene = false;
        bool m_inVFXLab = false;
        int m_studioThemeIdx = 0; // 0: Pitch Black (HDR bloom pop), 1: Dark Studio, 2: Neutral Slate
        int m_refActorMode = 1;   // 0: None, 1: Player (Sword_Player.gltf), 2: Cat (Cat.gltf)
        int m_spawnDirMode = 0;   // 0: Up, 1: Forward, 2: Random
        float m_previewTimeScale = 1.0f;
        int m_newTemplateIdx = 0;
        std::string m_statusMessage;
        ExitPlayCallback m_exitPlayCb;

        // Real-time 3D viewport preview state
        bool m_loopPreview = false;
        float m_loopIntervalSec = 0.75f;
        float m_loopTimerSec = 0.0f;
        bool m_anchorToPlayer = true;
        System::Math::Vector3 m_customPreviewPos{ 0.0f, 1.25f, 0.0f };

        // Quick trail preview animation state
        bool m_previewTrailActive = false;
        float m_previewTrailTimer = 0.0f;
        System::Math::Vector4 m_previewTrailColor{ 0.22f, 0.84f, 1.0f, 0.78f };
        float m_previewTrailEmissive = 1.45f;
        float m_previewTrailWidth = 0.78f;

        char m_newPresetName[64] = "vfx_custom_burst";
    };
} // namespace Editor

#endif // WITH_EDITOR
