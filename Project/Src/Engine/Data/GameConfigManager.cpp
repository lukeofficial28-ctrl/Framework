#include "Engine/Data/GameConfigManager.h"
#include "System/Core/Logger.h"
#include "System/Serialization/JsonCodec.h"

namespace Engine::Serialization
{
    namespace
    {
        f32 GetF(const rapidjson::Value& obj, const char* key, f32 fb)
        {
            return (obj.IsObject() && obj.HasMember(key) && obj[key].IsNumber()) ? obj[key].GetFloat() : fb;
        }

        i32 GetI(const rapidjson::Value& obj, const char* key, i32 fb)
        {
            return (obj.IsObject() && obj.HasMember(key) && obj[key].IsInt()) ? obj[key].GetInt() : fb;
        }

        u32 GetU(const rapidjson::Value& obj, const char* key, u32 fb)
        {
            return (obj.IsObject() && obj.HasMember(key) && obj[key].IsUint()) ? obj[key].GetUint() : fb;
        }

        bool GetB(const rapidjson::Value& obj, const char* key, bool fb)
        {
            return (obj.IsObject() && obj.HasMember(key) && obj[key].IsBool()) ? obj[key].GetBool() : fb;
        }

        std::string GetS(const rapidjson::Value& obj, const char* key, const std::string& fb)
        {
            return (obj.IsObject() && obj.HasMember(key) && obj[key].IsString()) ? std::string(obj[key].GetString()) : fb;
        }

        System::Math::Vector3 GetV3(const rapidjson::Value& obj, const char* key, const System::Math::Vector3& fb)
        {
            if (obj.IsObject() && obj.HasMember(key) && obj[key].IsArray() && obj[key].Size() >= 3)
            {
                const auto& a = obj[key];
                return { a[0].GetFloat(), a[1].GetFloat(), a[2].GetFloat() };
            }
            return fb;
        }

        System::Math::Vector4 GetV4(const rapidjson::Value& obj, const char* key, const System::Math::Vector4& fb)
        {
            if (obj.IsObject() && obj.HasMember(key) && obj[key].IsArray() && obj[key].Size() >= 4)
            {
                const auto& a = obj[key];
                return { a[0].GetFloat(), a[1].GetFloat(), a[2].GetFloat(), a[3].GetFloat() };
            }
            return fb;
        }

        ShakePreset GetShake(const rapidjson::Value& obj, const char* key, const ShakePreset& fb)
        {
            if (obj.IsObject() && obj.HasMember(key) && obj[key].IsArray() && obj[key].Size() >= 2)
            {
                const auto& a = obj[key];
                return { a[0].GetFloat(), a[1].GetFloat() };
            }
            return fb;
        }

        const rapidjson::Value* GetObj(const rapidjson::Value& root, const char* key)
        {
            if (root.IsObject() && root.HasMember(key) && root[key].IsObject())
            {
                return &root[key];
            }
            return nullptr;
        }
    } // namespace

    bool GameConfigManager::LoadAll(const std::filesystem::path& projectRoot)
    {
        m_projectRoot = projectRoot;
        return ReloadAll();
    }

    bool GameConfigManager::ReloadAll()
    {
        LoadEngineConfig();
        LoadCombatConfig();
        LoadPlayerConfig();
        LoadCameraConfig();
        LoadGameFlowConfig();
        LoadVisualThemeConfig();
        LoadAudioConfig();
        LoadInputConfig();
        ++m_reloadCount;
        ENGINE_LOG_INFO("Config", "Loaded all external JSON configs from Assets/Data/Config (generation #" + std::to_string(m_reloadCount) + ").");
        return true;
    }

    void GameConfigManager::LoadEngineConfig()
    {
        EngineRuntimeConfig cfg{};
        System::Serialization::JsonDocument doc;
        if (doc.LoadFromFile(m_projectRoot / "Assets" / "Data" / "Config" / "EngineConfig.json"))
        {
            const auto& r = doc.Raw();
            cfg.InitialStageManifest = GetS(r, "initialStageManifest", cfg.InitialStageManifest);
            cfg.DefaultScenePath = GetS(r, "defaultScenePath", cfg.DefaultScenePath);
            cfg.PlayerEntityName = GetS(r, "playerEntityName", cfg.PlayerEntityName);
        }
        m_engine = std::move(cfg);
    }

    void GameConfigManager::LoadCombatConfig()
    {
        CombatConfig cfg{};
        System::Serialization::JsonDocument doc;
        if (doc.LoadFromFile(m_projectRoot / "Assets" / "Data" / "Config" / "CombatConfig.json"))
        {
            const auto& r = doc.Raw();
            if (const auto* d = GetObj(r, "damage"))
            {
                cfg.CounterMultiplier = GetF(*d, "counterMultiplier", cfg.CounterMultiplier);
                cfg.PoiseBreakMultiplier = GetF(*d, "poiseBreakMultiplier", cfg.PoiseBreakMultiplier);
                cfg.HeavyHitMultiplierThreshold = GetF(*d, "heavyHitMultiplierThreshold", cfg.HeavyHitMultiplierThreshold);
                cfg.HeavyExtraMultiplierThreshold = GetF(*d, "heavyExtraMultiplierThreshold", cfg.HeavyExtraMultiplierThreshold);
                cfg.HeavyEnemyMultiplierThreshold = GetF(*d, "heavyEnemyMultiplierThreshold", cfg.HeavyEnemyMultiplierThreshold);
                if (d->HasMember("heavyEnemyActionSetIds") && (*d)["heavyEnemyActionSetIds"].IsArray())
                {
                    cfg.HeavyEnemyActionSetIds.clear();
                    for (const auto& item : (*d)["heavyEnemyActionSetIds"].GetArray())
                    {
                        if (item.IsString()) cfg.HeavyEnemyActionSetIds.emplace_back(item.GetString());
                    }
                }
            }
            if (const auto* p = GetObj(r, "poise"))
            {
                cfg.PoiseBaseDamage = GetF(*p, "baseDamage", cfg.PoiseBaseDamage);
                cfg.PoiseCounterMultiplier = GetF(*p, "counterMultiplier", cfg.PoiseCounterMultiplier);
                cfg.PoiseHeavyMultiplier = GetF(*p, "heavyMultiplier", cfg.PoiseHeavyMultiplier);
                cfg.PoiseDirectNormalDamage = GetF(*p, "directNormalDamage", cfg.PoiseDirectNormalDamage);
                cfg.PoiseDirectCriticalDamage = GetF(*p, "directCriticalDamage", cfg.PoiseDirectCriticalDamage);
                cfg.PoiseBreakDurationSec = GetF(*p, "breakDurationSec", cfg.PoiseBreakDurationSec);
                cfg.PoiseRecoverDelaySec = GetF(*p, "recoverDelaySec", cfg.PoiseRecoverDelaySec);
                cfg.PoiseRecoverPerSec = GetF(*p, "recoverPerSec", cfg.PoiseRecoverPerSec);
            }
            if (const auto* ai = GetObj(r, "ai"))
            {
                cfg.EnrageHpRatio = GetF(*ai, "enrageHpRatio", cfg.EnrageHpRatio);
                cfg.EnragedCooldownRate = GetF(*ai, "enragedCooldownRate", cfg.EnragedCooldownRate);
                cfg.MinAttackCooldownSec = GetF(*ai, "minAttackCooldownSec", cfg.MinAttackCooldownSec);
                cfg.ActionRangeTolerance = GetF(*ai, "actionRangeTolerance", cfg.ActionRangeTolerance);
                cfg.RepeatActionWeightPenalty = GetF(*ai, "repeatActionWeightPenalty", cfg.RepeatActionWeightPenalty);
                cfg.JustDodgeDetectRadius = GetF(*ai, "justDodgeDetectRadius", cfg.JustDodgeDetectRadius);
                cfg.JustDodgeWindupTailSec = GetF(*ai, "justDodgeWindupTailSec", cfg.JustDodgeWindupTailSec);
                cfg.MaxSimultaneousAttackers = static_cast<u32>(std::max(1, GetI(*ai, "maxSimultaneousAttackers", static_cast<i32>(cfg.MaxSimultaneousAttackers))));
                cfg.InitialAttackCooldownSec = GetF(*ai, "initialAttackCooldownSec", cfg.InitialAttackCooldownSec);
                cfg.TurnSpeedWindup = GetF(*ai, "turnSpeedWindup", cfg.TurnSpeedWindup);
                cfg.TurnSpeedChase = GetF(*ai, "turnSpeedChase", cfg.TurnSpeedChase);
                cfg.TurnSpeedRoar = GetF(*ai, "turnSpeedRoar", cfg.TurnSpeedRoar);
                cfg.SeparationPadding = GetF(*ai, "separationPadding", cfg.SeparationPadding);
                cfg.SeparationWeight = GetF(*ai, "separationWeight", cfg.SeparationWeight);
                cfg.StrafeSpeedRatio = GetF(*ai, "strafeSpeedRatio", cfg.StrafeSpeedRatio);
                cfg.ApproachStopRatio = GetF(*ai, "approachStopRatio", cfg.ApproachStopRatio);
                cfg.StrafeMinDistance = GetF(*ai, "strafeMinDistance", cfg.StrafeMinDistance);
                cfg.NavRepathIntervalSec = GetF(*ai, "navRepathIntervalSec", cfg.NavRepathIntervalSec);
                cfg.NavFailRepathIntervalSec = GetF(*ai, "navFailRepathIntervalSec", cfg.NavFailRepathIntervalSec);
                cfg.NavGoalMoveThresholdSq = GetF(*ai, "navGoalMoveThresholdSq", cfg.NavGoalMoveThresholdSq);
                cfg.NavWaypointReachTol = GetF(*ai, "navWaypointReachTol", cfg.NavWaypointReachTol);
                cfg.NavFinalWaypointReachTol = GetF(*ai, "navFinalWaypointReachTol", cfg.NavFinalWaypointReachTol);
            }
            if (const auto* tg = GetObj(r, "telegraph"))
            {
                cfg.TelegraphHoldThreshold = GetF(*tg, "holdThreshold", cfg.TelegraphHoldThreshold);
                cfg.TelegraphMinFreq = GetF(*tg, "minFreq", cfg.TelegraphMinFreq);
                cfg.TelegraphMaxFreq = GetF(*tg, "maxFreq", cfg.TelegraphMaxFreq);
                cfg.TelegraphMaxIntensity = GetF(*tg, "maxIntensity", cfg.TelegraphMaxIntensity);
                cfg.TelegraphNormalBaseColor = GetV3(*tg, "normalBaseColor", cfg.TelegraphNormalBaseColor);
                cfg.TelegraphNormalPeakColor = GetV3(*tg, "normalPeakColor", cfg.TelegraphNormalPeakColor);
                cfg.TelegraphUnblockableBaseColor = GetV3(*tg, "unblockableBaseColor", cfg.TelegraphUnblockableBaseColor);
                cfg.TelegraphUnblockablePeakColor = GetV3(*tg, "unblockablePeakColor", cfg.TelegraphUnblockablePeakColor);
                cfg.PoiseBreakEmissiveTint = GetV3(*tg, "poiseBreakTint", cfg.PoiseBreakEmissiveTint);
                cfg.EnrageEmissiveTint = GetV3(*tg, "enrageTint", cfg.EnrageEmissiveTint);
                cfg.RoarEmissiveTint = GetV3(*tg, "roarTint", cfg.RoarEmissiveTint);
            }
            if (const auto* fb = GetObj(r, "feedback"))
            {
                cfg.ComboResetSec = GetF(*fb, "comboResetSec", cfg.ComboResetSec);
                cfg.PopupLifetimeSec = GetF(*fb, "popupLifetimeSec", cfg.PopupLifetimeSec);
                cfg.CalloutLifetimeSec = GetF(*fb, "calloutLifetimeSec", cfg.CalloutLifetimeSec);
                cfg.PopupRiseSpeed = GetF(*fb, "popupRiseSpeed", cfg.PopupRiseSpeed);
                cfg.HitFlashDurationSec = GetF(*fb, "hitFlashDurationSec", cfg.HitFlashDurationSec);
                cfg.HitFlashPeakIntensity = GetF(*fb, "hitFlashPeakIntensity", cfg.HitFlashPeakIntensity);
                cfg.ShieldHitFlashDurationSec = GetF(*fb, "shieldHitFlashDurationSec", cfg.ShieldHitFlashDurationSec);
                cfg.DefaultEmissiveMapIntensity = GetF(*fb, "defaultEmissiveMapIntensity", cfg.DefaultEmissiveMapIntensity);
                cfg.HitFlashEmissive = GetV3(*fb, "hitFlashEmissive", cfg.HitFlashEmissive);
                cfg.MinHitStopSec = GetF(*fb, "minHitStopSec", cfg.MinHitStopSec);
                cfg.KillSlowBossSec = GetF(*fb, "killSlowBossSec", cfg.KillSlowBossSec);
                cfg.KillSlowWaveSec = GetF(*fb, "killSlowWaveSec", cfg.KillSlowWaveSec);
                cfg.KillSlowTimeScale = GetF(*fb, "killSlowTimeScale", cfg.KillSlowTimeScale);
                cfg.ShakePlayerHit = GetShake(*fb, "shakePlayerHit", cfg.ShakePlayerHit);
                cfg.ShakeEnemyHit = GetShake(*fb, "shakeEnemyHit", cfg.ShakeEnemyHit);
                cfg.ShakePoiseBreak = GetShake(*fb, "shakePoiseBreak", cfg.ShakePoiseBreak);
                cfg.ShakeKill = GetShake(*fb, "shakeKill", cfg.ShakeKill);
                cfg.ShakeBossDirectKill = GetShake(*fb, "shakeBossDirectKill", cfg.ShakeBossDirectKill);
                cfg.ShakeDirectCrit = GetShake(*fb, "shakeDirectCrit", cfg.ShakeDirectCrit);
                cfg.ShakeDirectNormal = GetShake(*fb, "shakeDirectNormal", cfg.ShakeDirectNormal);
            }
            if (const auto* vfx = GetObj(r, "hitVfx"))
            {
                cfg.VfxPlayerSwordSlash = GetS(*vfx, "playerSwordSlash", cfg.VfxPlayerSwordSlash);
                cfg.VfxPlayerSwordHeavy = GetS(*vfx, "playerSwordHeavy", cfg.VfxPlayerSwordHeavy);
                cfg.VfxPlayerCounterBreak = GetS(*vfx, "playerCounterBreak", cfg.VfxPlayerCounterBreak);
                cfg.VfxPlayerUltLightning = GetS(*vfx, "playerUltLightning", cfg.VfxPlayerUltLightning);
                cfg.VfxEnemyClaw = GetS(*vfx, "enemyClaw", cfg.VfxEnemyClaw);
                cfg.VfxEnemyHeavySlam = GetS(*vfx, "enemyHeavySlam", cfg.VfxEnemyHeavySlam);
            }
            if (const auto* ph = GetObj(r, "physics"))
            {
                cfg.Physics.DefaultLightKnockback = GetF(*ph, "defaultLightKnockback", cfg.Physics.DefaultLightKnockback);
                cfg.Physics.DefaultHeavyKnockback = GetF(*ph, "defaultHeavyKnockback", cfg.Physics.DefaultHeavyKnockback);
                cfg.Physics.KnockbackDamping = GetF(*ph, "knockbackDamping", cfg.Physics.KnockbackDamping);
                cfg.Physics.HitStopTimeScale = GetF(*ph, "hitStopTimeScale", cfg.Physics.HitStopTimeScale);
                cfg.Physics.DeathFallAngleDeg = GetF(*ph, "deathFallAngleDeg", cfg.Physics.DeathFallAngleDeg);
                cfg.Physics.DeathFallBlendSpeed = GetF(*ph, "deathFallBlendSpeed", cfg.Physics.DeathFallBlendSpeed);
                cfg.Physics.ObbHurtBoxPadding = GetF(*ph, "obbHurtBoxPadding", cfg.Physics.ObbHurtBoxPadding);
            }
            if (const auto* ac = GetObj(r, "audioCues"))
            {
                cfg.AudioCues.HitLight = GetS(*ac, "hitLight", cfg.AudioCues.HitLight);
                cfg.AudioCues.HitHeavy = GetS(*ac, "hitHeavy", cfg.AudioCues.HitHeavy);
                cfg.AudioCues.CounterHit = GetS(*ac, "counterHit", cfg.AudioCues.CounterHit);
                cfg.AudioCues.PlayerHit = GetS(*ac, "playerHit", cfg.AudioCues.PlayerHit);
                cfg.AudioCues.PlayerHitHeavy = GetS(*ac, "playerHitHeavy", cfg.AudioCues.PlayerHitHeavy);
                cfg.AudioCues.PoiseBreak = GetS(*ac, "poiseBreak", cfg.AudioCues.PoiseBreak);
                cfg.AudioCues.Evade = GetS(*ac, "evade", cfg.AudioCues.Evade);
                cfg.AudioCues.EnemyDefeat = GetS(*ac, "enemyDefeat", cfg.AudioCues.EnemyDefeat);
                cfg.AudioCues.ShieldBreak = GetS(*ac, "shieldBreak", cfg.AudioCues.ShieldBreak);
                cfg.AudioCues.BossHeavyImpact = GetS(*ac, "bossHeavyImpact", cfg.AudioCues.BossHeavyImpact);
                cfg.AudioCues.JustDodgeWarningSE = GetS(*ac, "justDodgeWarningSE", cfg.AudioCues.JustDodgeWarningSE);
            }
            if (const auto* co = GetObj(r, "callouts"))
            {
                cfg.Callouts.Evade = GetS(*co, "evade", cfg.Callouts.Evade);
                cfg.Callouts.Counter = GetS(*co, "counter", cfg.Callouts.Counter);
                cfg.Callouts.PoiseBreak = GetS(*co, "poiseBreak", cfg.Callouts.PoiseBreak);
                cfg.Callouts.ShieldBreak = GetS(*co, "shieldBreak", cfg.Callouts.ShieldBreak);
                cfg.Callouts.CoreExposed = GetS(*co, "coreExposed", cfg.Callouts.CoreExposed);
                cfg.Callouts.Enraged = GetS(*co, "enraged", cfg.Callouts.Enraged);
            }
            if (const auto* fm = GetObj(r, "formation"))
            {
                cfg.Formation.RecoveryEndWarningSec = GetF(*fm, "recoveryEndWarningSec", cfg.Formation.RecoveryEndWarningSec);
                cfg.Formation.FallenFloorOffset = GetF(*fm, "fallenFloorOffset", cfg.Formation.FallenFloorOffset);
                cfg.Formation.FallenGravity = GetF(*fm, "fallenGravity", cfg.Formation.FallenGravity);
                cfg.Formation.FallenBounceDamping = GetF(*fm, "fallenBounceDamping", cfg.Formation.FallenBounceDamping);
                cfg.Formation.FallenBounceThreshold = GetF(*fm, "fallenBounceThreshold", cfg.Formation.FallenBounceThreshold);
                cfg.Formation.WindupCoreLead = GetF(*fm, "windupCoreLead", cfg.Formation.WindupCoreLead);
                cfg.Formation.WindupMaxVisibleHeight = GetF(*fm, "windupMaxVisibleHeight", cfg.Formation.WindupMaxVisibleHeight);
                cfg.Formation.WindupMaxLateral = GetF(*fm, "windupMaxLateral", cfg.Formation.WindupMaxLateral);
                cfg.Formation.MinAttackRange = GetF(*fm, "minAttackRange", cfg.Formation.MinAttackRange);
                cfg.Formation.ShieldRecoveryCooldownSec = GetF(*fm, "shieldRecoveryCooldownSec", cfg.Formation.ShieldRecoveryCooldownSec);
                cfg.Formation.FlashPulseDurationSec = GetF(*fm, "flashPulseDurationSec", cfg.Formation.FlashPulseDurationSec);
                cfg.Formation.CubeBaseSize = GetF(*fm, "cubeBaseSize", cfg.Formation.CubeBaseSize);
                cfg.Formation.CubeLayerShellEnd = GetI(*fm, "cubeLayerShellEnd", cfg.Formation.CubeLayerShellEnd);
                cfg.Formation.CubeLayerRingsEnd = GetI(*fm, "cubeLayerRingsEnd", cfg.Formation.CubeLayerRingsEnd);
                cfg.Formation.CubeLayerRibbonsEnd = GetI(*fm, "cubeLayerRibbonsEnd", cfg.Formation.CubeLayerRibbonsEnd);

                cfg.Formation.ShakeShieldBreak = GetShake(*fm, "shakeShieldBreak", cfg.Formation.ShakeShieldBreak);
                cfg.Formation.ShakeDeathDisintegration = GetShake(*fm, "shakeDeathDisintegration", cfg.Formation.ShakeDeathDisintegration);
                cfg.Formation.ShakeEnrage = GetShake(*fm, "shakeEnrage", cfg.Formation.ShakeEnrage);
                cfg.Formation.ShakeFallenLand = GetShake(*fm, "shakeFallenLand", cfg.Formation.ShakeFallenLand);
                cfg.Formation.ShakeMeteorImpact = GetShake(*fm, "shakeMeteorImpact", cfg.Formation.ShakeMeteorImpact);
                cfg.Formation.ShakeMultiPillarImpact = GetShake(*fm, "shakeMultiPillarImpact", cfg.Formation.ShakeMultiPillarImpact);
                cfg.Formation.ShakeVerticalSlashImpact = GetShake(*fm, "shakeVerticalSlashImpact", cfg.Formation.ShakeVerticalSlashImpact);
                cfg.Formation.ShakeDefaultSlamImpact = GetShake(*fm, "shakeDefaultSlamImpact", cfg.Formation.ShakeDefaultSlamImpact);

                cfg.Formation.CalmCoreBottom = GetV3(*fm, "calmCoreBottom", cfg.Formation.CalmCoreBottom);
                cfg.Formation.CalmCoreMid = GetV3(*fm, "calmCoreMid", cfg.Formation.CalmCoreMid);
                cfg.Formation.CalmCoreTop = GetV3(*fm, "calmCoreTop", cfg.Formation.CalmCoreTop);
                cfg.Formation.EnragedCoreBottom = GetV3(*fm, "enragedCoreBottom", cfg.Formation.EnragedCoreBottom);
                cfg.Formation.EnragedCoreMid = GetV3(*fm, "enragedCoreMid", cfg.Formation.EnragedCoreMid);
                cfg.Formation.EnragedCoreTop = GetV3(*fm, "enragedCoreTop", cfg.Formation.EnragedCoreTop);
                cfg.Formation.ImpactRedCore = GetV3(*fm, "impactRedCore", cfg.Formation.ImpactRedCore);
                cfg.Formation.ImpactRedHot = GetV3(*fm, "impactRedHot", cfg.Formation.ImpactRedHot);
                cfg.Formation.ImpactGoldHot = GetV3(*fm, "impactGoldHot", cfg.Formation.ImpactGoldHot);
                cfg.Formation.ShieldBreakCyanA = GetV3(*fm, "shieldBreakCyanA", cfg.Formation.ShieldBreakCyanA);
                cfg.Formation.ShieldBreakCyanB = GetV3(*fm, "shieldBreakCyanB", cfg.Formation.ShieldBreakCyanB);
            }
        }
        m_combat = std::move(cfg);
    }

    void GameConfigManager::LoadPlayerConfig()
    {
        PlayerConfig cfg{};
        System::Serialization::JsonDocument doc;
        if (doc.LoadFromFile(m_projectRoot / "Assets" / "Data" / "Config" / "PlayerConfig.json"))
        {
            const auto& r = doc.Raw();
            if (const auto* u = GetObj(r, "ult"))
            {
                cfg.UltInitialPoints = GetF(*u, "initialPoints", cfg.UltInitialPoints);
                cfg.UltPassiveRegenPerSec = GetF(*u, "passiveRegenPerSec", cfg.UltPassiveRegenPerSec);
                cfg.UltGainOnJustDodge = GetF(*u, "gainOnJustDodge", cfg.UltGainOnJustDodge);
                cfg.UltGainOnHit = GetF(*u, "gainOnHit", cfg.UltGainOnHit);
                if (u->HasMember("comboUltGainScales") && (*u)["comboUltGainScales"].IsArray())
                {
                    const auto& arr = (*u)["comboUltGainScales"];
                    for (rapidjson::SizeType i = 0; i < arr.Size() && i < 4; ++i)
                    {
                        if (arr[i].IsNumber()) cfg.ComboUltGainScales[i] = arr[i].GetFloat();
                    }
                }
                cfg.UltChargeDurationSec = GetF(*u, "chargeDurationSec", cfg.UltChargeDurationSec);
                cfg.UltDashDurationSec = GetF(*u, "dashDurationSec", cfg.UltDashDurationSec);
                cfg.UltDashDistance = GetF(*u, "dashDistance", cfg.UltDashDistance);
                cfg.UltTotalDurationSec = GetF(*u, "totalDurationSec", cfg.UltTotalDurationSec);
                cfg.UltInvincibleSec = GetF(*u, "invincibleSec", cfg.UltInvincibleSec);
                cfg.UltMultiHitIntervalSec = GetF(*u, "multiHitIntervalSec", cfg.UltMultiHitIntervalSec);
                cfg.UltMultiHitRadius = GetF(*u, "multiHitRadius", cfg.UltMultiHitRadius);
                cfg.UltMultiHitHeight = GetF(*u, "multiHitHeight", cfg.UltMultiHitHeight);
                cfg.UltMultiHitDamage = GetF(*u, "multiHitDamage", cfg.UltMultiHitDamage);
                cfg.UltMultiHitKnockback = GetF(*u, "multiHitKnockback", cfg.UltMultiHitKnockback);
                cfg.UltMultiHitStopSec = GetF(*u, "multiHitStopSec", cfg.UltMultiHitStopSec);
                cfg.UltFinisherRadius = GetF(*u, "finisherRadius", cfg.UltFinisherRadius);
                cfg.UltFinisherHeight = GetF(*u, "finisherHeight", cfg.UltFinisherHeight);
                cfg.UltFinisherDamage = GetF(*u, "finisherDamage", cfg.UltFinisherDamage);
                cfg.UltFinisherKnockback = GetF(*u, "finisherKnockback", cfg.UltFinisherKnockback);
                cfg.UltFinisherHitStopSec = GetF(*u, "finisherHitStopSec", cfg.UltFinisherHitStopSec);
                cfg.UltFinisherShake = GetShake(*u, "finisherShake", cfg.UltFinisherShake);
                cfg.UltGhostCaptureIntervalSec = GetF(*u, "ghostCaptureIntervalSec", cfg.UltGhostCaptureIntervalSec);
                cfg.UltGhostColor = GetV3(*u, "ghostColor", cfg.UltGhostColor);
                cfg.UltGhostDurationSec = GetF(*u, "ghostDurationSec", cfg.UltGhostDurationSec);
                cfg.UltBoltPrimaryColor = GetV3(*u, "boltPrimaryColor", cfg.UltBoltPrimaryColor);
                cfg.UltBoltSecondaryColor = GetV3(*u, "boltSecondaryColor", cfg.UltBoltSecondaryColor);
                cfg.UltTrailColor = GetV4(*u, "trailColor", cfg.UltTrailColor);
                cfg.UltTrailEmissive = GetF(*u, "trailEmissive", cfg.UltTrailEmissive);
                cfg.UltTrailWidth = GetF(*u, "trailWidth", cfg.UltTrailWidth);
                cfg.UltTrailLifetimeSec = GetF(*u, "trailLifetimeSec", cfg.UltTrailLifetimeSec);
                cfg.UltFinisherBoltCount = GetI(*u, "finisherBoltCount", cfg.UltFinisherBoltCount);
                cfg.UltFinisherBoltRadius = GetF(*u, "finisherBoltRadius", cfg.UltFinisherBoltRadius);
                cfg.UltVfxHitPath = GetS(*u, "vfxHitPath", cfg.UltVfxHitPath);
            }
            if (const auto* j = GetObj(r, "justDodge"))
            {
                cfg.JustDodgeSlowDurationSec = GetF(*j, "slowDurationSec", cfg.JustDodgeSlowDurationSec);
                cfg.JustDodgeSlowTimeScale = GetF(*j, "slowTimeScale", cfg.JustDodgeSlowTimeScale);
                cfg.JustDodgeCounterWindowSec = GetF(*j, "counterWindowSec", cfg.JustDodgeCounterWindowSec);
                cfg.JustDodgeInvincibleSec = GetF(*j, "invincibleSec", cfg.JustDodgeInvincibleSec);
                cfg.JustDodgeShake = GetShake(*j, "shake", cfg.JustDodgeShake);
                cfg.VfxJustDodgeFlash = GetS(*j, "vfxPath", cfg.VfxJustDodgeFlash);
                cfg.VfxDodgeDust = GetS(*j, "dodgeDustVfxPath", cfg.VfxDodgeDust);
            }
            if (const auto* f = GetObj(r, "flashCounter"))
            {
                cfg.FlashCounterMaxRange = GetF(*f, "maxRange", cfg.FlashCounterMaxRange);
                cfg.FlashCounterWeakPointMaxRange = GetF(*f, "weakPointMaxRange", cfg.FlashCounterWeakPointMaxRange);
                cfg.FlashCounterSearchRange = GetF(*f, "searchRange", cfg.FlashCounterSearchRange);
                cfg.FlashCounterStopDistance = GetF(*f, "stopDistance", cfg.FlashCounterStopDistance);
                cfg.FlashCounterInvincibleSec = GetF(*f, "invincibleSec", cfg.FlashCounterInvincibleSec);
                cfg.FlashCounterDamageMultiplier = GetF(*f, "damageMultiplier", cfg.FlashCounterDamageMultiplier);
                cfg.FlashCounterAnimSpeedMultiplier = GetF(*f, "animSpeedMultiplier", cfg.FlashCounterAnimSpeedMultiplier);
                cfg.FlashCounterStepMultiplier = GetF(*f, "stepMultiplier", cfg.FlashCounterStepMultiplier);
                cfg.FlashCounterGhostColor = GetV3(*f, "ghostColor", cfg.FlashCounterGhostColor);
                cfg.FlashCounterGhostDurationSec = GetF(*f, "ghostDurationSec", cfg.FlashCounterGhostDurationSec);
                cfg.FlashCounterBoltColor = GetV3(*f, "boltColor", cfg.FlashCounterBoltColor);
                cfg.FlashCounterBoltHalfWidth = GetF(*f, "boltHalfWidth", cfg.FlashCounterBoltHalfWidth);
                cfg.FlashCounterBoltLifetimeSec = GetF(*f, "boltLifetimeSec", cfg.FlashCounterBoltLifetimeSec);
                cfg.FlashCounterTrailColor = GetV4(*f, "trailColor", cfg.FlashCounterTrailColor);
            }
            if (const auto* ib = GetObj(r, "inputBuffers"))
            {
                cfg.InputBufferDodgeSec = GetF(*ib, "dodgeSec", cfg.InputBufferDodgeSec);
                cfg.InputBufferAttackSec = GetF(*ib, "attackSec", cfg.InputBufferAttackSec);
                cfg.InputBufferJumpSec = GetF(*ib, "jumpSec", cfg.InputBufferJumpSec);
                cfg.InputBufferUltSec = GetF(*ib, "ultSec", cfg.InputBufferUltSec);
                cfg.HitReactEvadeCancelSec = GetF(*ib, "hitReactEvadeCancelSec", cfg.HitReactEvadeCancelSec);
                cfg.HitReactActionCancelSec = GetF(*ib, "hitReactActionCancelSec", cfg.HitReactActionCancelSec);
                cfg.DashAttackDamageMultiplier = GetF(*ib, "dashAttackDamageMultiplier", cfg.DashAttackDamageMultiplier);
                cfg.DashAttackStepMultiplier = GetF(*ib, "dashAttackStepMultiplier", cfg.DashAttackStepMultiplier);
            }
            if (const auto* m = GetObj(r, "movement"))
            {
                cfg.DodgeMaxCharges = std::max(1, GetI(*m, "dodgeMaxCharges", cfg.DodgeMaxCharges));
                cfg.DodgeChargeRegenSec = GetF(*m, "dodgeChargeRegenSec", cfg.DodgeChargeRegenSec);
                cfg.DodgeChainGateSec = GetF(*m, "dodgeChainGateSec", cfg.DodgeChainGateSec);
                cfg.DodgeMinInvincibleSec = GetF(*m, "dodgeMinInvincibleSec", cfg.DodgeMinInvincibleSec);
                cfg.DodgeInvinciblePadSec = GetF(*m, "dodgeInvinciblePadSec", cfg.DodgeInvinciblePadSec);
                cfg.DodgeJustWindowSec = GetF(*m, "dodgeJustWindowSec", cfg.DodgeJustWindowSec);
                cfg.DodgeLateCancelSec = GetF(*m, "dodgeLateCancelSec", cfg.DodgeLateCancelSec);
                cfg.DodgeSpeedCurveStart = GetF(*m, "dodgeSpeedCurveStart", cfg.DodgeSpeedCurveStart);
                cfg.DodgeSpeedCurveDrop = GetF(*m, "dodgeSpeedCurveDrop", cfg.DodgeSpeedCurveDrop);
                cfg.DodgeGhostIntervalSec = GetF(*m, "dodgeGhostIntervalSec", cfg.DodgeGhostIntervalSec);
                cfg.DodgeGhostDurationSec = GetF(*m, "dodgeGhostDurationSec", cfg.DodgeGhostDurationSec);
                cfg.DodgeGhostColorNormal = GetV3(*m, "dodgeGhostColorNormal", cfg.DodgeGhostColorNormal);
                cfg.DodgeGhostColorCounter = GetV3(*m, "dodgeGhostColorCounter", cfg.DodgeGhostColorCounter);
                cfg.AirDashGravityScale = GetF(*m, "airDashGravityScale", cfg.AirDashGravityScale);
                cfg.AirMoveSpeedMultiplier = GetF(*m, "airMoveSpeedMultiplier", cfg.AirMoveSpeedMultiplier);
                cfg.TurnSpeedMove = GetF(*m, "turnSpeedMove", cfg.TurnSpeedMove);
                cfg.SoftLockOnRange = GetF(*m, "softLockOnRange", cfg.SoftLockOnRange);
                cfg.DashCancelMinFrame = GetF(*m, "dashCancelMinFrame", cfg.DashCancelMinFrame);
                cfg.DodgeCooldownSec = GetF(*m, "dodgeCooldownSec", cfg.DodgeCooldownSec);
                cfg.DashAttackMinElapsedSec = GetF(*m, "dashAttackMinElapsedSec", cfg.DashAttackMinElapsedSec);
                cfg.JumpInitialVelocity = GetF(*m, "jumpInitialVelocity", cfg.JumpInitialVelocity);
                cfg.JumpGravity = GetF(*m, "jumpGravity", cfg.JumpGravity);
                cfg.JumpClipName = GetS(*m, "jumpClipName", cfg.JumpClipName);
                cfg.PlungeCooldownSec = GetF(*m, "plungeCooldownSec", cfg.PlungeCooldownSec);
                cfg.PlungeMinAirTimeSec = GetF(*m, "plungeMinAirTimeSec", cfg.PlungeMinAirTimeSec);
                cfg.PlungeDamage = GetF(*m, "plungeDamage", cfg.PlungeDamage);
                cfg.PlungeRadius = GetF(*m, "plungeRadius", cfg.PlungeRadius);
                cfg.PlungeKnockback = GetF(*m, "plungeKnockback", cfg.PlungeKnockback);
                cfg.LockOnMaxRange = GetF(*m, "lockOnMaxRange", cfg.LockOnMaxRange);
                cfg.StandoffPadding = GetF(*m, "standoffPadding", cfg.StandoffPadding);
                cfg.StandoffPushScale = GetF(*m, "standoffPushScale", cfg.StandoffPushScale);
                cfg.StandoffMaxPush = GetF(*m, "standoffMaxPush", cfg.StandoffMaxPush);
                cfg.RmbTapMaxSec = GetF(*m, "rmbTapMaxSec", cfg.RmbTapMaxSec);
                cfg.RmbTapMaxDragPx = GetF(*m, "rmbTapMaxDragPx", cfg.RmbTapMaxDragPx);
            }
            if (const auto* s = GetObj(r, "standUpIntro"))
            {
                cfg.StandUpIntroClipName = GetS(*s, "clipName", cfg.StandUpIntroClipName);
                cfg.StandUpIntroClipStartSec = GetF(*s, "clipStartTimeSec", cfg.StandUpIntroClipStartSec);
                cfg.StandUpIntroSkipMinSec = GetF(*s, "skipMinSec", cfg.StandUpIntroSkipMinSec);
                cfg.StandUpIntroHoldSec = GetF(*s, "holdDurationSec", cfg.StandUpIntroHoldSec);
                cfg.StandUpIntroTransitionSec = GetF(*s, "transitionDurationSec", cfg.StandUpIntroTransitionSec);
            }
        }
        m_player = std::move(cfg);
    }

    void GameConfigManager::LoadCameraConfig()
    {
        CameraConfig cfg{};
        System::Serialization::JsonDocument doc;
        if (doc.LoadFromFile(m_projectRoot / "Assets" / "Data" / "Config" / "CameraConfig.json"))
        {
            const auto& r = doc.Raw();
            if (const auto* t = GetObj(r, "tps"))
            {
                cfg.BaseFovDeg = GetF(*t, "baseFovDeg", cfg.BaseFovDeg);
                cfg.TargetDistance = GetF(*t, "targetDistance", cfg.TargetDistance);
                cfg.PivotHeight = GetF(*t, "pivotHeight", cfg.PivotHeight);
                cfg.ShoulderOffset = GetF(*t, "shoulderOffset", cfg.ShoulderOffset);
                cfg.DefaultPitchRad = GetF(*t, "defaultPitchRad", cfg.DefaultPitchRad);
                cfg.SensitivityX = GetF(*t, "sensitivityX", cfg.SensitivityX);
                cfg.SensitivityY = GetF(*t, "sensitivityY", cfg.SensitivityY);
                cfg.HorizontalFollowSpeed = GetF(*t, "horizontalFollowSpeed", cfg.HorizontalFollowSpeed);
                cfg.VerticalFollowSpeed = GetF(*t, "verticalFollowSpeed", cfg.VerticalFollowSpeed);
                cfg.DashFovAdd = GetF(*t, "dashFovAdd", cfg.DashFovAdd);
                cfg.DashDistanceAdd = GetF(*t, "dashDistanceAdd", cfg.DashDistanceAdd);
            }
            if (const auto* l = GetObj(r, "lockOn"))
            {
                cfg.LockOnFocusPullRatio = GetF(*l, "focusPullRatio", cfg.LockOnFocusPullRatio);
                cfg.LockOnFocusPullMax = GetF(*l, "focusPullMax", cfg.LockOnFocusPullMax);
                cfg.LockOnDistanceAdd = GetF(*l, "distanceAdd", cfg.LockOnDistanceAdd);
                cfg.LockOnShoulderAdd = GetF(*l, "shoulderAdd", cfg.LockOnShoulderAdd);
                cfg.LockOnPivotLiftY = GetF(*l, "pivotLiftY", cfg.LockOnPivotLiftY);
                cfg.LockOnBasePitchRad = GetF(*l, "basePitchRad", cfg.LockOnBasePitchRad);
                cfg.LockOnBlendSpeed = GetF(*l, "blendSpeed", cfg.LockOnBlendSpeed);
            }
            if (const auto* c = GetObj(r, "collision"))
            {
                cfg.CollisionSmoothIn = GetF(*c, "smoothIn", cfg.CollisionSmoothIn);
                cfg.CollisionSmoothOut = GetF(*c, "smoothOut", cfg.CollisionSmoothOut);
                cfg.CollisionLiftAmount = GetF(*c, "liftAmount", cfg.CollisionLiftAmount);
                cfg.WallMargin = GetF(*c, "wallMargin", cfg.WallMargin);
                cfg.MinArmLength = GetF(*c, "minArmLength", cfg.MinArmLength);
                cfg.GroundFloorOffset = GetF(*c, "groundFloorOffset", cfg.GroundFloorOffset);
            }
            if (const auto* u = GetObj(r, "ultCinematic"))
            {
                cfg.CinematicTelephotoFovDeg = GetF(*u, "telephotoFovDeg", cfg.CinematicTelephotoFovDeg);
                cfg.UltBlendOutDurationSec = GetF(*u, "blendOutDurationSec", cfg.UltBlendOutDurationSec);
                cfg.UltPhaseInEndSec = GetF(*u, "phaseInEndSec", cfg.UltPhaseInEndSec);
                cfg.UltPhasePassEndSec = GetF(*u, "phasePassEndSec", cfg.UltPhasePassEndSec);
                cfg.UltPhasePanEndSec = GetF(*u, "phasePanEndSec", cfg.UltPhasePanEndSec);
                cfg.UltPassForwardDist = GetF(*u, "passForwardDist", cfg.UltPassForwardDist);
                cfg.UltPassLeftOffset = GetF(*u, "passLeftOffset", cfg.UltPassLeftOffset);
                cfg.UltPassEyeHeight = GetF(*u, "passEyeHeight", cfg.UltPassEyeHeight);
                cfg.UltPassFocusForwardDist = GetF(*u, "passFocusForwardDist", cfg.UltPassFocusForwardDist);
                cfg.UltPassFocusHeight = GetF(*u, "passFocusHeight", cfg.UltPassFocusHeight);
                cfg.UltFinishForwardDist = GetF(*u, "finishForwardDist", cfg.UltFinishForwardDist);
                cfg.UltFinishLeftOffset = GetF(*u, "finishLeftOffset", cfg.UltFinishLeftOffset);
                cfg.UltFinishEyeHeight = GetF(*u, "finishEyeHeight", cfg.UltFinishEyeHeight);
                cfg.UltFinishFocusForwardDist = GetF(*u, "finishFocusForwardDist", cfg.UltFinishFocusForwardDist);
                cfg.UltFinishFocusHeight = GetF(*u, "finishFocusHeight", cfg.UltFinishFocusHeight);
            }
            if (const auto* i = GetObj(r, "introCinematic"))
            {
                cfg.IntroHeroFovDeg = GetF(*i, "heroFovDeg", cfg.IntroHeroFovDeg);
                cfg.IntroFrontDistStart = GetF(*i, "frontDistStart", cfg.IntroFrontDistStart);
                cfg.IntroFrontDistEnd = GetF(*i, "frontDistEnd", cfg.IntroFrontDistEnd);
                cfg.IntroSideOffsetStart = GetF(*i, "sideOffsetStart", cfg.IntroSideOffsetStart);
                cfg.IntroSideOffsetEnd = GetF(*i, "sideOffsetEnd", cfg.IntroSideOffsetEnd);
                cfg.IntroCamHeightStart = GetF(*i, "camHeightStart", cfg.IntroCamHeightStart);
                cfg.IntroCamHeightEnd = GetF(*i, "camHeightEnd", cfg.IntroCamHeightEnd);
                cfg.IntroFocusHeightStart = GetF(*i, "focusHeightStart", cfg.IntroFocusHeightStart);
                cfg.IntroFocusHeightEnd = GetF(*i, "focusHeightEnd", cfg.IntroFocusHeightEnd);
            }
            if (const auto* o = GetObj(r, "orbits"))
            {
                cfg.ClearOrbitDistance = GetF(*o, "clearOrbitDistance", cfg.ClearOrbitDistance);
                cfg.ClearOrbitPitchDeg = GetF(*o, "clearOrbitPitchDeg", cfg.ClearOrbitPitchDeg);
                cfg.ClearOrbitSpeedDeg = GetF(*o, "clearOrbitSpeedDeg", cfg.ClearOrbitSpeedDeg);
                cfg.TitleOrbitRadius = GetF(*o, "titleOrbitRadius", cfg.TitleOrbitRadius);
                cfg.TitleOrbitHeight = GetF(*o, "titleOrbitHeight", cfg.TitleOrbitHeight);
                cfg.TitleOrbitSpeed = GetF(*o, "titleOrbitSpeed", cfg.TitleOrbitSpeed);
                cfg.TitleOrbitLookAt = GetV3(*o, "titleOrbitLookAt", cfg.TitleOrbitLookAt);
            }
        }
        m_camera = cfg;
    }

    void GameConfigManager::LoadGameFlowConfig()
    {
        GameFlowConfig cfg{};
        System::Serialization::JsonDocument doc;
        if (doc.LoadFromFile(m_projectRoot / "Assets" / "Data" / "Config" / "GameFlowConfig.json"))
        {
            const auto& r = doc.Raw();
            if (const auto* f = GetObj(r, "flow"))
            {
                cfg.TitleWarpDurationSec = GetF(*f, "titleWarpDurationSec", cfg.TitleWarpDurationSec);
                cfg.TitleWarpPreloadHoldRatio = GetF(*f, "titleWarpPreloadHoldRatio", cfg.TitleWarpPreloadHoldRatio);
                cfg.SceneFadeInSpeed = GetF(*f, "sceneFadeInSpeed", cfg.SceneFadeInSpeed);
                cfg.EndSlowMotionScale = GetF(*f, "endSlowMotionScale", cfg.EndSlowMotionScale);
                cfg.TitleBarRefreshSec = GetF(*f, "titleBarRefreshSec", cfg.TitleBarRefreshSec);
            }
            if (const auto* c = GetObj(r, "resultChoreography"))
            {
                cfg.BannerDelaySec = GetF(*c, "bannerDelaySec", cfg.BannerDelaySec);
                cfg.BannerDurationSec = GetF(*c, "bannerDurationSec", cfg.BannerDurationSec);
                cfg.SlideUpDelaySec = GetF(*c, "slideUpDelaySec", cfg.SlideUpDelaySec);
                cfg.SlideUpDurationSec = GetF(*c, "slideUpDurationSec", cfg.SlideUpDurationSec);
                cfg.ClearCountStartSec = GetF(*c, "clearCountStartSec", cfg.ClearCountStartSec);
                cfg.ClearCountDurationSec = GetF(*c, "clearCountDurationSec", cfg.ClearCountDurationSec);
                cfg.DeathCountStartSec = GetF(*c, "deathCountStartSec", cfg.DeathCountStartSec);
                cfg.DeathCountDurationSec = GetF(*c, "deathCountDurationSec", cfg.DeathCountDurationSec);
                cfg.RankStampDelaySec = GetF(*c, "rankStampDelaySec", cfg.RankStampDelaySec);
                cfg.RankStampDurationSec = GetF(*c, "rankStampDurationSec", cfg.RankStampDurationSec);
                cfg.ClearMenuDelaySec = GetF(*c, "clearMenuDelaySec", cfg.ClearMenuDelaySec);
                cfg.DeathMenuDelaySec = GetF(*c, "deathMenuDelaySec", cfg.DeathMenuDelaySec);
                cfg.TickIntervalSec = GetF(*c, "tickIntervalSec", cfg.TickIntervalSec);
            }
            if (const auto* s = GetObj(r, "scoring"))
            {
                cfg.TimeTierSSec = GetF(*s, "timeTierSSec", cfg.TimeTierSSec);
                cfg.TimeTierASec = GetF(*s, "timeTierASec", cfg.TimeTierASec);
                cfg.TimeTierBSec = GetF(*s, "timeTierBSec", cfg.TimeTierBSec);
                cfg.TimeScoreS = GetI(*s, "timeScoreS", cfg.TimeScoreS);
                cfg.TimeScoreA = GetI(*s, "timeScoreA", cfg.TimeScoreA);
                cfg.TimeScoreB = GetI(*s, "timeScoreB", cfg.TimeScoreB);
                cfg.TimeScoreC = GetI(*s, "timeScoreC", cfg.TimeScoreC);
                cfg.JustDodgePointsEach = GetI(*s, "justDodgePointsEach", cfg.JustDodgePointsEach);
                cfg.JustDodgeMaxPoints = GetI(*s, "justDodgeMaxPoints", cfg.JustDodgeMaxPoints);
                cfg.HitsZeroBonus = GetI(*s, "hitsZeroBonus", cfg.HitsZeroBonus);
                cfg.HitsOneBonus = GetI(*s, "hitsOneBonus", cfg.HitsOneBonus);
                cfg.HitsThreePenalty = GetI(*s, "hitsThreePenalty", cfg.HitsThreePenalty);
                cfg.HitsSixPenalty = GetI(*s, "hitsSixPenalty", cfg.HitsSixPenalty);
                cfg.HitsManyPenalty = GetI(*s, "hitsManyPenalty", cfg.HitsManyPenalty);
                cfg.PoiseBreakPointsEach = GetI(*s, "poiseBreakPointsEach", cfg.PoiseBreakPointsEach);
                cfg.PoiseBreakMaxPoints = GetI(*s, "poiseBreakMaxPoints", cfg.PoiseBreakMaxPoints);
                cfg.CounterPointsEach = GetI(*s, "counterPointsEach", cfg.CounterPointsEach);
                cfg.CounterMaxPoints = GetI(*s, "counterMaxPoints", cfg.CounterMaxPoints);
                cfg.MaxComboThreshold = GetI(*s, "maxComboThreshold", cfg.MaxComboThreshold);
                cfg.MaxComboBonus = GetI(*s, "maxComboBonus", cfg.MaxComboBonus);
                cfg.RankSMinScore = GetI(*s, "rankSMinScore", cfg.RankSMinScore);
                cfg.RankSRequireZeroHits = GetB(*s, "rankSRequireZeroHits", cfg.RankSRequireZeroHits);
                cfg.RankAMinScore = GetI(*s, "rankAMinScore", cfg.RankAMinScore);
                cfg.RankBMinScore = GetI(*s, "rankBMinScore", cfg.RankBMinScore);
            }
        }
        m_gameFlow = cfg;
    }

    void GameConfigManager::LoadVisualThemeConfig()
    {
        VisualThemeConfig cfg{};
        System::Serialization::JsonDocument doc;
        if (doc.LoadFromFile(m_projectRoot / "Assets" / "Data" / "Config" / "VisualThemeConfig.json"))
        {
            const auto& r = doc.Raw();
            if (const auto* tc = GetObj(r, "titleCore"))
            {
                cfg.TitleCoreCenterXNorm = GetF(*tc, "coreCenterXNorm", cfg.TitleCoreCenterXNorm);
                cfg.TitleIntroDurationSec = GetF(*tc, "introDurationSec", cfg.TitleIntroDurationSec);
                cfg.TitleColorBlendSpeed = GetF(*tc, "colorBlendSpeed", cfg.TitleColorBlendSpeed);
                cfg.TitleSettingsBlendSpeed = GetF(*tc, "settingsBlendSpeed", cfg.TitleSettingsBlendSpeed);
                if (tc->HasMember("themes") && (*tc)["themes"].IsArray())
                {
                    const auto& arr = (*tc)["themes"];
                    for (rapidjson::SizeType i = 0; i < arr.Size() && i < 3; ++i)
                    {
                        if (!arr[i].IsObject()) continue;
                        cfg.TitleThemes[i].Primary = GetV3(arr[i], "primary", cfg.TitleThemes[i].Primary);
                        cfg.TitleThemes[i].Secondary = GetV3(arr[i], "secondary", cfg.TitleThemes[i].Secondary);
                        cfg.TitleThemes[i].Core = GetV3(arr[i], "core", cfg.TitleThemes[i].Core);
                    }
                }
            }
            if (const auto* pp = GetObj(r, "postProcess"))
            {
                cfg.DefaultBloomThreshold = GetF(*pp, "defaultBloomThreshold", cfg.DefaultBloomThreshold);
                cfg.DefaultBloomSoftKnee = GetF(*pp, "defaultBloomSoftKnee", cfg.DefaultBloomSoftKnee);
                cfg.DefaultBloomIntensity = GetF(*pp, "defaultBloomIntensity", cfg.DefaultBloomIntensity);
                cfg.DefaultExposure = GetF(*pp, "defaultExposure", cfg.DefaultExposure);
                cfg.DesaturationRampSec = GetF(*pp, "desaturationRampSec", cfg.DesaturationRampSec);
                cfg.ClearMaxDesaturation = GetF(*pp, "clearMaxDesaturation", cfg.ClearMaxDesaturation);
                cfg.DeathMaxDesaturation = GetF(*pp, "deathMaxDesaturation", cfg.DeathMaxDesaturation);
                cfg.ClearPreserveEnergy = GetF(*pp, "clearPreserveEnergy", cfg.ClearPreserveEnergy);
                cfg.DeathPreserveEnergy = GetF(*pp, "deathPreserveEnergy", cfg.DeathPreserveEnergy);
                cfg.ClearVignetteAdd = GetF(*pp, "clearVignetteAdd", cfg.ClearVignetteAdd);
                cfg.DeathVignetteAdd = GetF(*pp, "deathVignetteAdd", cfg.DeathVignetteAdd);
                cfg.DeathVignetteColor = GetV3(*pp, "deathVignetteColor", cfg.DeathVignetteColor);
                cfg.ClearInitialChromaticSpike = GetF(*pp, "clearInitialChromaticSpike", cfg.ClearInitialChromaticSpike);
                cfg.DeathInitialChromaticSpike = GetF(*pp, "deathInitialChromaticSpike", cfg.DeathInitialChromaticSpike);
                cfg.DeathChromaticBase = GetF(*pp, "deathChromaticBase", cfg.DeathChromaticBase);
                cfg.ChromaticDecaySpeed = GetF(*pp, "chromaticDecaySpeed", cfg.ChromaticDecaySpeed);
                cfg.ClearInitialFlash = GetF(*pp, "clearInitialFlash", cfg.ClearInitialFlash);
                cfg.DeathInitialFlash = GetF(*pp, "deathInitialFlash", cfg.DeathInitialFlash);
                cfg.FlashDecaySpeed = GetF(*pp, "flashDecaySpeed", cfg.FlashDecaySpeed);
                cfg.RankStampChromaticSpike = GetF(*pp, "rankStampChromaticSpike", cfg.RankStampChromaticSpike);
                cfg.RankStampFlashAmount = GetF(*pp, "rankStampFlashAmount", cfg.RankStampFlashAmount);
            }
            if (const auto* vv = GetObj(r, "voxelVortex"))
            {
                cfg.VortexCubeCount = GetU(*vv, "cubeCount", cfg.VortexCubeCount);
                cfg.VortexBaseRadius = GetF(*vv, "baseRadius", cfg.VortexBaseRadius);
                cfg.VortexCubeSize = GetF(*vv, "cubeSize", cfg.VortexCubeSize);
                cfg.VortexSpinSpeed = GetF(*vv, "spinSpeed", cfg.VortexSpinSpeed);
                cfg.VortexGlowIntensity = GetF(*vv, "glowIntensity", cfg.VortexGlowIntensity);
                cfg.VortexExpandDurationSec = GetF(*vv, "expandDurationSec", cfg.VortexExpandDurationSec);
                cfg.VortexFadeInDurationSec = GetF(*vv, "fadeInDurationSec", cfg.VortexFadeInDurationSec);
                cfg.VortexCenterYOffset = GetF(*vv, "centerYOffset", cfg.VortexCenterYOffset);
                if (const auto* rg = GetObj(*vv, "rankGradients"))
                {
                    constexpr const char* kKeys[4] = { "C", "B", "A", "S" };
                    for (int idx = 0; idx < 4; ++idx)
                    {
                        if (const auto* g = GetObj(*rg, kKeys[idx]))
                        {
                            cfg.RankGradients[idx].Core = GetV3(*g, "core", cfg.RankGradients[idx].Core);
                            cfg.RankGradients[idx].Mid = GetV3(*g, "mid", cfg.RankGradients[idx].Mid);
                            cfg.RankGradients[idx].Outer = GetV3(*g, "outer", cfg.RankGradients[idx].Outer);
                        }
                    }
                }
            }
            if (const auto* gr = GetObj(r, "grid"))
            {
                cfg.GridMinorStep = GetF(*gr, "minorStep", cfg.GridMinorStep);
                cfg.GridMajorStep = GetF(*gr, "majorStep", cfg.GridMajorStep);
                cfg.GridFadeDistance = GetF(*gr, "fadeDistance", cfg.GridFadeDistance);
            }
        }
        m_visualTheme = cfg;
    }

    void GameConfigManager::LoadAudioConfig()
    {
        AudioConfig cfg{};
        System::Serialization::JsonDocument doc;
        if (doc.LoadFromFile(m_projectRoot / "Assets" / "Data" / "Config" / "AudioConfig.json"))
        {
            const auto& r = doc.Raw();
            if (const auto* a = GetObj(r, "aliases"))
            {
                for (auto it = a->MemberBegin(); it != a->MemberEnd(); ++it)
                {
                    if (it->name.IsString() && it->value.IsString())
                    {
                        cfg.Aliases[it->name.GetString()] = it->value.GetString();
                    }
                }
            }
            if (const auto* c = GetObj(r, "cues"))
            {
                for (auto it = c->MemberBegin(); it != c->MemberEnd(); ++it)
                {
                    if (it->name.IsString() && it->value.IsObject())
                    {
                        AudioCueDef cue{};
                        cue.SoundKey = GetS(it->value, "sound", it->name.GetString());
                        cue.Volume = GetF(it->value, "volume", 1.0f);
                        cue.Pitch = GetF(it->value, "pitch", 1.0f);
                        cue.PitchJitter = std::clamp(GetF(it->value, "pitchJitter", 0.0f), 0.0f, 0.35f);
                        cue.CooldownSec = std::max(0.0f, GetF(it->value, "cooldownSec", 0.0f));
                        cfg.Cues[it->name.GetString()] = std::move(cue);
                    }
                }
            }
        }
        m_audio = std::move(cfg);
    }

    void GameConfigManager::LoadInputConfig()
    {
        InputConfig cfg{};
        System::Serialization::JsonDocument doc;
        if (doc.LoadFromFile(m_projectRoot / "Assets" / "Data" / "Config" / "InputConfig.json"))
        {
            const auto& r = doc.Raw();
            if (const auto* acts = GetObj(r, "actions"))
            {
                for (auto it = acts->MemberBegin(); it != acts->MemberEnd(); ++it)
                {
                    if (!it->name.IsString() || !it->value.IsArray()) continue;
                    std::vector<std::string> keys;
                    for (const auto& k : it->value.GetArray())
                    {
                        if (k.IsString()) keys.emplace_back(k.GetString());
                    }
                    cfg.ActionBindings[it->name.GetString()] = std::move(keys);
                }
            }
        }
        m_input = std::move(cfg);
    }
} // namespace Engine::Serialization
