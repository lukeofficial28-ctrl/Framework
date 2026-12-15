#include "Application/Scripts/Stage/CinematicChoreography.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace Game
{
    void CinematicChoreography::ResetPostProcessAndOverlays(
        Engine::Rendering::RenderPipeline& renderPipeline,
        bool resetVignetteColor) noexcept
    {
        auto& pp = renderPipeline.GetPostProcess().GetSettings();
        pp.Desaturation = 0.0f;
        pp.ChromaticAberration = 0.0f;
        pp.VignetteAdd = 0.0f;
        if (resetVignetteColor)
        {
            pp.VignetteColorR = 0.0f;
            pp.VignetteColorG = 0.0f;
            pp.VignetteColorB = 0.0f;
        }
        pp.FlashAmount = 0.0f;
        pp.RadialBlur = 0.0f;
        pp.BloomIntensityAdd = 0.0f;
        renderPipeline.SetVoxelVortex({});
        renderPipeline.SetResultOverlay({});
    }

    void CinematicChoreography::ResetForPlayModeEnter(Engine::Rendering::RenderPipeline& renderPipeline) noexcept
    {
        m_clearResultCommitted = false;
        m_resultRankImpactPlayed = false;
        m_deathImpactPlayed = false;
        m_resultTickAccum = 0.0f;
        m_resultChromaticSpike = 0.0f;
        m_resultFlashAmount = 0.0f;
        m_combatDesat = 0.0f;
        m_combatChromatic = 0.0f;
        m_combatFlash = 0.0f;
        m_combatVignette = 0.0f;
        m_combatRadialBlur = 0.0f;
        m_combatBloomBoost = 0.0f;
        m_combatVignetteColor = { 0.0f, 0.0f, 0.0f };
        ResetPostProcessAndOverlays(renderPipeline, true);
    }

    void CinematicChoreography::ResetForSessionBegin(Engine::Rendering::RenderPipeline& renderPipeline) noexcept
    {
        m_clearResultCommitted = false;
        m_titleWarpingToGame = false;
        m_titleWarpTimer = 0.0f;
        m_resultRankImpactPlayed = false;
        m_deathImpactPlayed = false;
        m_resultTickAccum = 0.0f;
        m_resultChromaticSpike = 0.0f;
        m_resultFlashAmount = 0.0f;
        m_combatDesat = 0.0f;
        m_combatChromatic = 0.0f;
        m_combatFlash = 0.0f;
        m_combatVignette = 0.0f;
        m_combatRadialBlur = 0.0f;
        m_combatBloomBoost = 0.0f;
        m_combatVignetteColor = { 0.0f, 0.0f, 0.0f };
        ResetPostProcessAndOverlays(renderPipeline, true);
        renderPipeline.SetTitleCoreMode(false);
    }

    void CinematicChoreography::ResetForExitOrTitle(
        Engine::Rendering::RenderPipeline& renderPipeline,
        bool resetVignetteColor) noexcept
    {
        m_clearResultCommitted = false;
        m_titleWarpingToGame = false;
        m_titleWarpTimer = 0.0f;
        m_sceneFadeInAlpha = 0.0f;
        m_resultRankImpactPlayed = false;
        m_deathImpactPlayed = false;
        m_resultChromaticSpike = 0.0f;
        m_resultFlashAmount = 0.0f;
        m_combatDesat = 0.0f;
        m_combatChromatic = 0.0f;
        m_combatFlash = 0.0f;
        m_combatVignette = 0.0f;
        m_combatRadialBlur = 0.0f;
        m_combatBloomBoost = 0.0f;
        m_combatVignetteColor = { 0.0f, 0.0f, 0.0f };
        ResetPostProcessAndOverlays(renderPipeline, resetVignetteColor);
    }

    void CinematicChoreography::TriggerCombatJustDodge() noexcept
    {
        m_combatDesat = std::max(m_combatDesat, 0.56f);
        m_combatChromatic = std::max(m_combatChromatic, 0.0095f);
        m_combatFlash = std::max(m_combatFlash, 0.16f);
        m_combatVignette = std::max(m_combatVignette, 0.24f);
        m_combatRadialBlur = std::max(m_combatRadialBlur, 0.55f);
        m_combatBloomBoost = std::max(m_combatBloomBoost, 0.38f);
        m_combatVignetteColor = { 0.08f, 0.72f, 1.00f };
    }

    void CinematicChoreography::TriggerCombatImpactSpike(bool heavy) noexcept
    {
        m_combatChromatic = std::max(m_combatChromatic, heavy ? 0.0125f : 0.0060f);
        m_combatFlash = std::max(m_combatFlash, heavy ? 0.25f : 0.10f);
        m_combatBloomBoost = std::max(m_combatBloomBoost, heavy ? 0.45f : 0.18f);
        if (heavy)
        {
            m_combatRadialBlur = std::max(m_combatRadialBlur, 0.48f);
        }
    }

    void CinematicChoreography::TriggerCombatPlayerHit(bool heavy) noexcept
    {
        m_combatChromatic = std::max(m_combatChromatic, heavy ? 0.0105f : 0.0065f);
        m_combatVignette = std::max(m_combatVignette, heavy ? 0.44f : 0.28f);
        m_combatVignetteColor = { 0.96f, 0.08f, 0.14f };
    }

    void CinematicChoreography::TriggerCombatKillFinish(bool isBoss) noexcept
    {
        m_combatDesat = std::max(m_combatDesat, isBoss ? 0.78f : 0.58f);
        m_combatChromatic = std::max(m_combatChromatic, isBoss ? 0.0145f : 0.0085f);
        m_combatFlash = std::max(m_combatFlash, isBoss ? 0.32f : 0.18f);
        m_combatRadialBlur = std::max(m_combatRadialBlur, isBoss ? 0.72f : 0.42f);
        m_combatBloomBoost = std::max(m_combatBloomBoost, isBoss ? 0.72f : 0.44f);
    }

    void CinematicChoreography::TriggerCombatRadialBlur(Engine::f32 strength) noexcept
    {
        m_combatRadialBlur = std::max(m_combatRadialBlur, std::clamp(strength, 0.0f, 1.0f));
    }

    void CinematicChoreography::UpdateCombatPostProcess(
        Engine::f32 dt,
        Engine::f32 totalTimeSec,
        Engine::f32 playerHpRatio,
        Engine::Rendering::RenderPipeline& renderPipeline) noexcept
    {
        const Engine::f32 safeDt = std::clamp(dt, 0.0f, 0.05f);
        m_combatDesat = std::max(0.0f, m_combatDesat - safeDt * 1.95f);
        m_combatChromatic = std::max(0.0f, m_combatChromatic - safeDt * 0.065f);
        m_combatFlash = std::max(0.0f, m_combatFlash - safeDt * 1.65f);
        m_combatVignette = std::max(0.0f, m_combatVignette - safeDt * 1.25f);
        m_combatRadialBlur = std::max(0.0f, m_combatRadialBlur - safeDt * 2.40f);
        m_combatBloomBoost = std::max(0.0f, m_combatBloomBoost - safeDt * 1.75f);

        auto& pp = renderPipeline.GetPostProcess().GetSettings();
        pp.Desaturation = m_combatDesat;
        pp.PreserveEnergy = 1.0f;
        pp.ChromaticAberration = m_combatChromatic;
        pp.FlashAmount = m_combatFlash;
        pp.RadialBlur = m_combatRadialBlur;
        pp.BloomIntensityAdd = m_combatBloomBoost;

        Engine::f32 finalVig = m_combatVignette;
        System::Math::Vector3 finalVigCol = m_combatVignetteColor;
        if (playerHpRatio > 0.0f && playerHpRatio <= 0.30f)
        {
            const Engine::f32 danger = std::clamp((0.30f - playerHpRatio) / 0.30f, 0.0f, 1.0f);
            const Engine::f32 heartbeat = 0.5f + 0.5f * std::sin(totalTimeSec * 5.2f);
            const Engine::f32 lowHpVig = (0.10f + 0.14f * heartbeat) * (0.45f + 0.55f * danger);
            if (lowHpVig > finalVig)
            {
                finalVig = lowHpVig;
                finalVigCol = { 0.85f, 0.06f, 0.10f };
            }
        }
        pp.VignetteAdd = finalVig;
        pp.VignetteColorR = finalVigCol.X;
        pp.VignetteColorG = finalVigCol.Y;
        pp.VignetteColorB = finalVigCol.Z;
    }

    void CinematicChoreography::BeginTitleWarp() noexcept
    {
        m_titleWarpingToGame = true;
        m_titleWarpTimer = 0.0f;
    }

    bool CinematicChoreography::UpdateTitleWarp(
        Engine::f32 effectiveDt,
        const Engine::Serialization::GameFlowConfig& flowCfg,
        bool preloaderRunning) noexcept
    {
        if (!m_titleWarpingToGame)
        {
            return false;
        }

        const Engine::f32 warpDur = std::max(0.05f, flowCfg.TitleWarpDurationSec);
        m_titleWarpTimer += effectiveDt;
        if (preloaderRunning && m_titleWarpTimer > warpDur * flowCfg.TitleWarpPreloadHoldRatio)
        {
            m_titleWarpTimer = warpDur * flowCfg.TitleWarpPreloadHoldRatio;
        }
        if (m_titleWarpTimer >= warpDur && !preloaderRunning)
        {
            m_sceneFadeInAlpha = 1.0f;
            return true;
        }
        return false;
    }

    void CinematicChoreography::UpdateSceneFadeIn(
        Engine::f32 effectiveDt,
        const Engine::Serialization::GameFlowConfig& flowCfg) noexcept
    {
        if (m_sceneFadeInAlpha > 0.0f)
        {
            m_sceneFadeInAlpha = std::max(0.0f, m_sceneFadeInAlpha - effectiveDt * flowCfg.SceneFadeInSpeed);
        }
    }

    void CinematicChoreography::OnBattleOutcomeUpdated(
        GameFlowState flowState,
        bool isExStageSelected,
        bool isTutorialSelected,
        const Engine::Serialization::GameConfigManager& configManager,
        const Engine::Scene::World& world,
        BattleRecordSystem& battleRecord,
        GameCamera& gameCamera)
    {
        if (flowState == GameFlowState::StageClear && !m_clearResultCommitted)
        {
            const auto& vtCfg = configManager.GetVisualTheme();
            const auto& camCfg = configManager.GetCamera();
            m_clearResultCommitted = true;
            if (isTutorialSelected)
            {
                battleRecord.MarkTutorialCleared();
            }
            else
            {
                battleRecord.CommitClearAndCheckNewRecord(isExStageSelected);
            }
            m_resultChromaticSpike = vtCfg.ClearInitialChromaticSpike;
            m_resultFlashAmount = vtCfg.ClearInitialFlash;
            const auto* p = world.FindEntityByName(configManager.GetEngine().PlayerEntityName);
            m_vortexCenter = p
                ? System::Math::Vector3{ p->Transform.Position.X, p->Transform.Position.Y + vtCfg.VortexCenterYOffset, p->Transform.Position.Z }
                : System::Math::Vector3{ 8.5f, 11.2f, 79.0f };
            gameCamera.TriggerCinematicOrbit(
                m_vortexCenter, camCfg.ClearOrbitDistance, camCfg.ClearOrbitPitchDeg, camCfg.ClearOrbitSpeedDeg);
        }
        else if (flowState == GameFlowState::GameOver && !m_deathImpactPlayed)
        {
            const auto& vtCfg = configManager.GetVisualTheme();
            m_deathImpactPlayed = true;
            m_resultChromaticSpike = vtCfg.DeathInitialChromaticSpike;
            m_resultFlashAmount = vtCfg.DeathInitialFlash;
        }
    }

    void CinematicChoreography::UpdateTitleCorePass(
        Engine::f32 dt,
        Engine::f32 totalTimeSec,
        Engine::f32 stateTimer,
        bool isSettingsMenuOpen,
        bool isExStageSelected,
        Engine::f32 mouseX,
        Engine::f32 mouseY,
        Engine::u32 windowWidth,
        Engine::u32 windowHeight,
        const Engine::Serialization::VisualThemeConfig& vt,
        const Engine::Serialization::GameFlowConfig& flowCfg,
        Engine::Rendering::RenderPipeline& renderPipeline) noexcept
    {
        const bool isExWarpTheme = m_titleWarpingToGame && isExStageSelected;
        const bool isExHoverTheme = !isSettingsMenuOpen && (m_titleFocusIndex == 3);
        System::Math::Vector3 tgtPrimary{};
        System::Math::Vector3 tgtSecondary{};
        System::Math::Vector3 tgtCore{};
        Engine::f32 hoverEnergy = isSettingsMenuOpen ? 0.80f : 0.42f;
        if (isExWarpTheme)
        {
            tgtPrimary   = { 1.00f, 0.04f, 0.14f };
            tgtSecondary = { 0.38f, 0.02f, 0.54f };
            tgtCore      = { 1.00f, 0.68f, 0.76f };
            hoverEnergy  = 1.00f;
        }
        else if (isExHoverTheme)
        {
            tgtPrimary   = { 0.94f, 0.05f, 0.16f };
            tgtSecondary = { 0.42f, 0.04f, 0.62f };
            tgtCore      = { 1.00f, 0.36f, 0.52f };
            hoverEnergy  = 1.00f;
        }
        else
        {
            const int themeIdx = (isSettingsMenuOpen || m_titleFocusIndex == 1) ? 1 : ((m_titleFocusIndex == 2) ? 2 : 0);
            const auto& theme = vt.TitleThemes[static_cast<std::size_t>(themeIdx)];
            tgtPrimary   = theme.Primary;
            tgtSecondary = theme.Secondary;
            tgtCore      = theme.Core;
        }
        const Engine::f32 lk = std::min(1.0f, dt * vt.TitleColorBlendSpeed);
        m_titlePrimaryCol.X += (tgtPrimary.X - m_titlePrimaryCol.X) * lk;
        m_titlePrimaryCol.Y += (tgtPrimary.Y - m_titlePrimaryCol.Y) * lk;
        m_titlePrimaryCol.Z += (tgtPrimary.Z - m_titlePrimaryCol.Z) * lk;
        m_titleSecondaryCol.X += (tgtSecondary.X - m_titleSecondaryCol.X) * lk;
        m_titleSecondaryCol.Y += (tgtSecondary.Y - m_titleSecondaryCol.Y) * lk;
        m_titleSecondaryCol.Z += (tgtSecondary.Z - m_titleSecondaryCol.Z) * lk;
        m_titleCoreCol.X += (tgtCore.X - m_titleCoreCol.X) * lk;
        m_titleCoreCol.Y += (tgtCore.Y - m_titleCoreCol.Y) * lk;
        m_titleCoreCol.Z += (tgtCore.Z - m_titleCoreCol.Z) * lk;

        const Engine::f32 tgtSet = isSettingsMenuOpen ? 1.0f : 0.0f;
        m_titleSettingsBlend += (tgtSet - m_titleSettingsBlend) * std::min(1.0f, dt * vt.TitleSettingsBlendSpeed);

        const auto& pp = renderPipeline.GetPostProcess().GetSettings();
        Engine::Rendering::TitleCoreParams tp{};
        tp.PrimaryColor   = m_titlePrimaryCol;
        tp.SecondaryColor = m_titleSecondaryCol;
        tp.CoreColor      = m_titleCoreCol;
        tp.TimeSec        = totalTimeSec;
        tp.IntroProgress  = std::clamp(stateTimer / std::max(0.05f, vt.TitleIntroDurationSec), 0.0f, 1.0f);
        tp.SettingsBlend  = m_titleSettingsBlend;
        tp.WarpProgress   = m_titleWarpingToGame ? std::clamp(m_titleWarpTimer / std::max(0.05f, flowCfg.TitleWarpDurationSec), 0.0f, 1.0f) : 0.0f;
        tp.MouseNormX     = (windowWidth > 0) ? std::clamp(static_cast<Engine::f32>(mouseX) / static_cast<Engine::f32>(windowWidth), 0.0f, 1.0f) : 0.5f;
        tp.MouseNormY     = (windowHeight > 0) ? std::clamp(static_cast<Engine::f32>(mouseY) / static_cast<Engine::f32>(windowHeight), 0.0f, 1.0f) : 0.5f;
        tp.HoverEnergy    = hoverEnergy;
        tp.BloomPreview   = pp.BloomEnabled ? std::clamp(0.45f + pp.BloomIntensity * 1.15f, 0.25f, 2.2f) : 0.20f;
        tp.CoreCenterXNorm = vt.TitleCoreCenterXNorm;
        renderPipeline.SetTitleCoreMode(true, tp);
        renderPipeline.SetVoxelVortex({});
        renderPipeline.SetResultOverlay({});
    }

    void CinematicChoreography::UpdateResultOverlayPass(
        Engine::f32 dt,
        Engine::f32 totalTimeSec,
        GameFlowState flowState,
        Engine::f32 stateTimer,
        const BattleRecordSystem& battleRecord,
        const Engine::Serialization::VisualThemeConfig& vt,
        const Engine::Serialization::GameFlowConfig& fc,
        Engine::Audio::AudioManager& audio,
        Engine::Rendering::RenderPipeline& renderPipeline)
    {
        const bool isDeath = (flowState == GameFlowState::GameOver);
        const Engine::f32 stT = stateTimer;

        m_resultChromaticSpike = std::max(0.0f, m_resultChromaticSpike - dt * vt.ChromaticDecaySpeed);
        m_resultFlashAmount = std::max(0.0f, m_resultFlashAmount - dt * vt.FlashDecaySpeed);

        // 1. Selective Monochrome + Vignette + Chromatic Spike
        auto& pp = renderPipeline.GetPostProcess().GetSettings();
        const Engine::f32 desatRamp = std::clamp(stT / std::max(0.05f, vt.DesaturationRampSec), 0.0f, 1.0f);
        pp.Desaturation = desatRamp * (isDeath ? vt.DeathMaxDesaturation : vt.ClearMaxDesaturation);
        pp.PreserveEnergy = isDeath ? vt.DeathPreserveEnergy : vt.ClearPreserveEnergy;
        pp.ChromaticAberration = m_resultChromaticSpike + (isDeath ? vt.DeathChromaticBase : 0.0f);
        pp.VignetteAdd = desatRamp * (isDeath ? vt.DeathVignetteAdd : vt.ClearVignetteAdd);
        pp.VignetteColorR = isDeath ? vt.DeathVignetteColor.X : 0.0f;
        pp.VignetteColorG = isDeath ? vt.DeathVignetteColor.Y : 0.0f;
        pp.VignetteColorB = isDeath ? vt.DeathVignetteColor.Z : 0.0f;
        pp.FlashAmount = m_resultFlashAmount;

        // 2. GPU Voxel Vortex with 3-Stop Rank-Synced Gradient
        const auto clearGrade = battleRecord.CalculateRank();
        const std::size_t gradeIdx = static_cast<std::size_t>(std::clamp(static_cast<int>(clearGrade), 0, 3));
        const auto& rankGrad = vt.RankGradients[gradeIdx];
        if (!isDeath)
        {
            Engine::Rendering::VoxelVortexParams vp{};
            vp.Active = true;
            vp.Center = m_vortexCenter;
            vp.TimeSec = totalTimeSec;
            vp.ExpandProgress = std::clamp(stT / std::max(0.05f, vt.VortexExpandDurationSec), 0.0f, 1.0f);
            vp.Opacity = std::clamp(stT / std::max(0.05f, vt.VortexFadeInDurationSec), 0.0f, 1.0f);
            vp.BaseRadius = vt.VortexBaseRadius;
            vp.CubeSize = vt.VortexCubeSize;
            vp.SpinSpeed = vt.VortexSpinSpeed;
            vp.GlowIntensity = vt.VortexGlowIntensity;
            vp.CoreColor  = rankGrad.Core;
            vp.MidColor   = rankGrad.Mid;
            vp.OuterColor = rankGrad.Outer;
            vp.CubeCount  = vt.VortexCubeCount;
            renderPipeline.SetVoxelVortex(vp);
        }
        else
        {
            renderPipeline.SetVoxelVortex({});
        }

        // 3. GPU Frosted-Glass Letterbox + Sliding Banner + Telemetry Capsule + Double-Hexagon Rank
        const Engine::f32 bannerIn = std::clamp((stT - fc.BannerDelaySec) / std::max(0.05f, fc.BannerDurationSec), 0.0f, 1.0f);
        const Engine::f32 slideUpT = isDeath
            ? 1.0f
            : std::clamp((stT - fc.SlideUpDelaySec) / std::max(0.05f, fc.SlideUpDurationSec), 0.0f, 1.0f);
        const Engine::f32 slideEase = slideUpT * slideUpT * (3.0f - 2.0f * slideUpT);

        const Engine::f32 countStart = isDeath ? fc.DeathCountStartSec : fc.ClearCountStartSec;
        const Engine::f32 countDur   = std::max(0.05f, isDeath ? fc.DeathCountDurationSec : fc.ClearCountDurationSec);
        const Engine::f32 resultCountProg = std::clamp((stT - countStart) / countDur, 0.0f, 1.0f);
        if (resultCountProg > 0.02f && resultCountProg < 0.99f)
        {
            m_resultTickAccum += dt;
            if (m_resultTickAccum >= fc.TickIntervalSec)
            {
                m_resultTickAccum = 0.0f;
                audio.PlayCue("ResultTick", 1.0f, 1.0f + resultCountProg * 0.27f);
            }
        }

        const Engine::f32 rankStamp = (!isDeath) ? std::clamp((stT - fc.RankStampDelaySec) / std::max(0.05f, fc.RankStampDurationSec), 0.0f, 1.0f) : 0.0f;
        if (!isDeath && stT >= fc.RankStampDelaySec && !m_resultRankImpactPlayed)
        {
            m_resultRankImpactPlayed = true;
            m_resultChromaticSpike = vt.RankStampChromaticSpike;
            m_resultFlashAmount = vt.RankStampFlashAmount;
            const bool isS = (clearGrade == BattleRankGrade::S);
            audio.PlayCue(isS ? "RankSFanfare" : "RankStamp");
        }

        Engine::Rendering::ResultOverlayParams resultOverlay{};
        resultOverlay.Active = true;
        resultOverlay.IsGameOver = isDeath;
        resultOverlay.PrimaryColor = isDeath ? System::Math::Vector3{ 0.96f, 0.16f, 0.26f } : rankGrad.Core;
        resultOverlay.RankColor    = rankGrad.Mid;
        resultOverlay.OverallAlpha = std::clamp(stT / 0.35f, 0.0f, 1.0f);
        resultOverlay.BannerCenterY = isDeath ? 0.225f : (0.480f + (0.165f - 0.480f) * slideEase);
        resultOverlay.LetterboxFrac = 0.088f;
        resultOverlay.BannerAlpha = bannerIn;
        resultOverlay.TelemetryAlpha = std::clamp((stT - (countStart - 0.12f)) / 0.30f, 0.0f, 1.0f);
        resultOverlay.RankStampProgress = rankStamp;
        resultOverlay.HexCenterX = 0.855f;
        resultOverlay.TimeSec = totalTimeSec;
        renderPipeline.SetResultOverlay(resultOverlay);
    }

    void CinematicChoreography::PopulateHUDContext(
        bool isPlayMode,
        GameFlowState flowState,
        Engine::f32 stateTimer,
        const Engine::Serialization::GameFlowConfig& fc,
        PlayHUDContext& hudCtx) noexcept
    {
        hudCtx.TitleTransitionProgress = m_titleWarpingToGame
            ? std::clamp(m_titleWarpTimer / 0.68f, 0.0f, 1.0f)
            : 0.0f;
        hudCtx.SceneFadeInAlpha = m_sceneFadeInAlpha;
        hudCtx.OutTitleFocusIndex = &m_titleFocusIndex;

        if (isPlayMode && (flowState == GameFlowState::StageClear || flowState == GameFlowState::GameOver))
        {
            const bool isDeath = (flowState == GameFlowState::GameOver);
            const Engine::f32 stT = stateTimer;
            const Engine::f32 slideUpT = isDeath ? 1.0f : std::clamp((stT - fc.SlideUpDelaySec) / std::max(0.05f, fc.SlideUpDurationSec), 0.0f, 1.0f);
            const Engine::f32 slideEase = slideUpT * slideUpT * (3.0f - 2.0f * slideUpT);
            const Engine::f32 countStart = isDeath ? fc.DeathCountStartSec : fc.ClearCountStartSec;
            const Engine::f32 countDur   = std::max(0.05f, isDeath ? fc.DeathCountDurationSec : fc.ClearCountDurationSec);
            const Engine::f32 menuStart  = isDeath ? fc.DeathMenuDelaySec : fc.ClearMenuDelaySec;

            hudCtx.ResultBannerCenterY  = isDeath ? 0.225f : (0.480f + (0.165f - 0.480f) * slideEase);
            hudCtx.ResultBannerAlpha    = std::clamp((stT - fc.BannerDelaySec) / std::max(0.05f, fc.BannerDurationSec), 0.0f, 1.0f);
            hudCtx.ResultTelemetryAlpha = std::clamp((stT - (countStart - 0.12f)) / 0.30f, 0.0f, 1.0f);
            hudCtx.ResultCountProgress  = std::clamp((stT - countStart) / countDur, 0.0f, 1.0f);
            hudCtx.ResultRankStamp      = (!isDeath) ? std::clamp((stT - fc.RankStampDelaySec) / std::max(0.05f, fc.RankStampDurationSec), 0.0f, 1.0f) : 0.0f;
            hudCtx.ResultMenuAlpha      = std::clamp((stT - menuStart) / 0.45f, 0.0f, 1.0f);
            hudCtx.ResultHexCenterX     = 0.855f;
        }
    }
} // namespace Game
