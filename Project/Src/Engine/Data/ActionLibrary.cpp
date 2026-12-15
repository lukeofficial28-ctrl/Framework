#include "Engine/Data/ActionLibrary.h"
#include "Engine/Animation/DefaultAnimations.h"
#include "System/Core/Logger.h"
#include "System/Serialization/JsonCodec.h"

#include <algorithm>

namespace Engine::Serialization
{
    namespace
    {
        const char* NotifyTypeToStr(Animation::NotifyTrackType type) noexcept
        {
            switch (type)
            {
            case Animation::NotifyTrackType::HitBox:      return "HitBox";
            case Animation::NotifyTrackType::VFX:         return "VFX";
            case Animation::NotifyTrackType::Audio:       return "Audio";
            default:                                      return "CustomEvent";
            }
        }

        Animation::NotifyTrackType StrToNotifyType(std::string_view str) noexcept
        {
            if (str == "HitBox") return Animation::NotifyTrackType::HitBox;
            if (str == "VFX")    return Animation::NotifyTrackType::VFX;
            if (str == "Audio")  return Animation::NotifyTrackType::Audio;
            return Animation::NotifyTrackType::CustomEvent;
        }

        const char* ShapeToStr(Animation::HitBoxShape shape) noexcept
        {
            switch (shape)
            {
            case Animation::HitBoxShape::Sphere:  return "Sphere";
            case Animation::HitBoxShape::Capsule: return "Capsule";
            case Animation::HitBoxShape::Box:     return "Box";
            case Animation::HitBoxShape::Fan:     return "Fan";
            default:                              return "Capsule";
            }
        }

        Animation::HitBoxShape StrToShape(std::string_view str) noexcept
        {
            if (str == "Sphere") return Animation::HitBoxShape::Sphere;
            if (str == "Box")    return Animation::HitBoxShape::Box;
            if (str == "Fan")    return Animation::HitBoxShape::Fan;
            return Animation::HitBoxShape::Capsule;
        }

        const char* FormationShapeToStr(Animation::FormationShape s) noexcept
        {
            switch (s)
            {
            case Animation::FormationShape::SweepPalm:    return "SweepPalm";
            case Animation::FormationShape::TwinHands:    return "TwinHands";
            case Animation::FormationShape::DrillFist:    return "DrillFist";
            case Animation::FormationShape::GreatSword:   return "GreatSword";
            case Animation::FormationShape::TripleClaw:   return "TripleClaw";
            case Animation::FormationShape::MultiPillar:  return "MultiPillar";
            case Animation::FormationShape::MeteorSphere: return "MeteorSphere";
            default:                                      return "Hand";
            }
        }

        Animation::FormationShape StrToFormationShape(std::string_view str) noexcept
        {
            if (str == "SweepPalm")    return Animation::FormationShape::SweepPalm;
            if (str == "TwinHands")    return Animation::FormationShape::TwinHands;
            if (str == "DrillFist")    return Animation::FormationShape::DrillFist;
            if (str == "GreatSword")   return Animation::FormationShape::GreatSword;
            if (str == "TripleClaw")   return Animation::FormationShape::TripleClaw;
            if (str == "MultiPillar")  return Animation::FormationShape::MultiPillar;
            if (str == "MeteorSphere") return Animation::FormationShape::MeteorSphere;
            return Animation::FormationShape::Hand;
        }

        const char* FormationTrajectoryToStr(Animation::FormationTrajectory t) noexcept
        {
            switch (t)
            {
            case Animation::FormationTrajectory::HorizontalSweep: return "HorizontalSweep";
            case Animation::FormationTrajectory::TwinClap:        return "TwinClap";
            case Animation::FormationTrajectory::LinearRush:      return "LinearRush";
            case Animation::FormationTrajectory::VerticalSlash:   return "VerticalSlash";
            case Animation::FormationTrajectory::MultiStrike:     return "MultiStrike";
            case Animation::FormationTrajectory::MultiPillar:     return "MultiPillar";
            case Animation::FormationTrajectory::MeteorDrop:      return "MeteorDrop";
            default:                                              return "OverheadSlam";
            }
        }

        Animation::FormationTrajectory StrToFormationTrajectory(std::string_view str) noexcept
        {
            if (str == "HorizontalSweep") return Animation::FormationTrajectory::HorizontalSweep;
            if (str == "TwinClap")        return Animation::FormationTrajectory::TwinClap;
            if (str == "LinearRush")      return Animation::FormationTrajectory::LinearRush;
            if (str == "VerticalSlash")   return Animation::FormationTrajectory::VerticalSlash;
            if (str == "MultiStrike")     return Animation::FormationTrajectory::MultiStrike;
            if (str == "MultiPillar")     return Animation::FormationTrajectory::MultiPillar;
            if (str == "MeteorDrop")      return Animation::FormationTrajectory::MeteorDrop;
            return Animation::FormationTrajectory::OverheadSlam;
        }

        rapidjson::Value MakeVec3(const System::Math::Vector3& v, rapidjson::Document::AllocatorType& a)
        {
            rapidjson::Value arr(rapidjson::kArrayType);
            arr.PushBack(v.X, a).PushBack(v.Y, a).PushBack(v.Z, a);
            return arr;
        }

        rapidjson::Value MakeVec4(const System::Math::Vector4& v, rapidjson::Document::AllocatorType& a)
        {
            rapidjson::Value arr(rapidjson::kArrayType);
            arr.PushBack(v.X, a).PushBack(v.Y, a).PushBack(v.Z, a).PushBack(v.W, a);
            return arr;
        }

        System::Math::Vector3 ReadVec3(const rapidjson::Value& obj, const char* key, const System::Math::Vector3& fb)
        {
            if (obj.HasMember(key) && obj[key].IsArray() && obj[key].Size() >= 3)
            {
                const auto& a = obj[key];
                return { a[0].GetFloat(), a[1].GetFloat(), a[2].GetFloat() };
            }
            return fb;
        }

        System::Math::Vector4 ReadVec4(const rapidjson::Value& obj, const char* key, const System::Math::Vector4& fb)
        {
            if (obj.HasMember(key) && obj[key].IsArray() && obj[key].Size() >= 4)
            {
                const auto& a = obj[key];
                return { a[0].GetFloat(), a[1].GetFloat(), a[2].GetFloat(), a[3].GetFloat() };
            }
            return fb;
        }

        Animation::ActionAsset MakeEnemyStarterAction(
            const std::string& id,
            const std::string& name,
            const std::string& clipName,
            f32 radius,
            f32 fanAngle,
            f32 damageMult)
        {
            Animation::ActionAsset atk{};
            atk.Id = id;
            atk.DisplayName = name;
            atk.ClipName = clipName;
            atk.PlaybackSpeed = 1.0f;
            atk.Timeline.ClipName = clipName;
            atk.Timeline.FrameRate = 60;
            atk.Timeline.TotalFrames = 64;
            atk.Timeline.Phases.WindupEndFrame = 20;
            atk.Timeline.Phases.ActiveEndFrame = 40;
            atk.Timeline.Phases.StepStartFrame = 16;
            atk.Timeline.Phases.StepEndFrame = 30;
            atk.Timeline.Phases.StepSpeed = 3.5f;
            atk.Timeline.Phases.CancelStartFrame = 48;
            atk.Timeline.Phases.CancelEndFrame = 64;

            Animation::AnimationNotifyEvent hb{};
            hb.Name = "MainHitBox";
            hb.Type = Animation::NotifyTrackType::HitBox;
            hb.StartFrame = 22;
            hb.EndFrame = 36;
            hb.HitBox.AttachToBone = false;
            hb.HitBox.Shape = Animation::HitBoxShape::Fan;
            hb.HitBox.LocalOffset = { 0.0f, 0.9f, 0.4f };
            hb.HitBox.Radius = radius;
            hb.HitBox.FanAngleDegrees = fanAngle;
            hb.HitBox.FanHeight = 1.6f;
            hb.HitBox.DamageMultiplier = damageMult;
            hb.HitBox.HitStopSeconds = 0.07f;
            hb.HitBox.KnockbackForce = 6.5f;
            atk.Timeline.Events.push_back(std::move(hb));

            Animation::AnimationNotifyEvent se{};
            se.Name = "SE_Swing";
            se.Type = Animation::NotifyTrackType::Audio;
            se.StartFrame = 18;
            se.EndFrame = 26;
            se.Audio.AudioAssetPath = "se_sword_swing";
            se.Audio.Volume = 0.80f;
            atk.Timeline.Events.push_back(std::move(se));
            return atk;
        }
    } // namespace

    void ActionLibrary::Initialize(const std::filesystem::path& projectRoot)
    {
        m_projectRoot = projectRoot;
        m_actionsDir = m_projectRoot / "Assets" / "Data" / "Characters";
        std::error_code ec;
        std::filesystem::create_directories(m_actionsDir, ec);
        Refresh();
    }

    std::filesystem::path ActionLibrary::GetActionSetPath(const std::string& characterId) const
    {
        return m_actionsDir / characterId / (characterId + ".Character.json");
    }

    void ActionLibrary::EnsureStarterActionSets()
    {
        // 1. Player starter action set
        if (!std::filesystem::exists(GetActionSetPath("Player")))
        {
            Animation::CharacterActionSet playerSet{};
            playerSet.CharacterId = "Player";
            playerSet.DisplayName = "Player (Humanoid)";
            playerSet.ModelAssetPath = "Primitive:Humanoid";

            Animation::ActionAsset s1{};
            s1.Id = "Slash01";
            s1.DisplayName = "Slash Combo 1";
            s1.ClipName = "Player_Slash_01";
            s1.Timeline = Animation::ProceduralAnimationLibrary::CreateDefaultSlashTimeline();
            s1.Timeline.Phases = { 14, 34, 10, 22, 3.0f, 26, 56, 0, 0 };
            playerSet.Actions.push_back(std::move(s1));

            Animation::ActionAsset s2{};
            s2.Id = "Slash02";
            s2.DisplayName = "Slash Combo 2 (Rising)";
            s2.ClipName = "Player_Slash_02";
            s2.Timeline = Animation::ProceduralAnimationLibrary::CreateDefaultSlash02Timeline();
            s2.Timeline.Phases = { 12, 30, 8, 20, 4.0f, 28, 52, 0, 0 };
            playerSet.Actions.push_back(std::move(s2));

            SaveActionSet(playerSet);
        }

        // 2. Imported Enemy 4 models starter action sets
        struct EnemyStarterInfo
        {
            const char* Id;
            const char* Display;
            const char* ModelPath;
            const char* Clip1;
            const char* Clip2;
            f32 Radius;
            f32 Angle;
        };
        const EnemyStarterInfo starters[] = {
            { "Cat",      "Enemy: Cat",       "Assets/Art/Characters/Enemies/Cat/Cat.gltf",           "Attack_1", nullptr,    2.2f, 110.0f },
            { "Crab",     "Enemy: Crab",      "Assets/Art/Characters/Enemies/Crab/Crab.gltf",         "Attack_1", "Attack_2", 2.6f, 130.0f },
            { "AlphaCat", "Enemy: AlphaCat",  "Assets/Art/Characters/Enemies/AlphaCat/Alpha_Cat.gltf","Attack_1", "Attack_2", 2.8f, 125.0f },
            { "OmegaCat", "Enemy: OmegaCat",  "Assets/Art/Characters/Enemies/OmegaCat/Omega_Cat.gltf","Attack_1", "Attack_2", 2.8f, 125.0f }
        };

        for (const auto& info : starters)
        {
            if (std::filesystem::exists(GetActionSetPath(info.Id)))
            {
                continue;
            }
            Animation::CharacterActionSet set{};
            set.CharacterId = info.Id;
            set.DisplayName = info.Display;
            set.ModelAssetPath = info.ModelPath;
            set.Actions.push_back(MakeEnemyStarterAction("Attack_1", std::string(info.Id) + " Claw Strike", info.Clip1, info.Radius, info.Angle, 1.2f));
            if (info.Clip2)
            {
                set.Actions.push_back(MakeEnemyStarterAction("Attack_2", std::string(info.Id) + " Heavy Sweep", info.Clip2, info.Radius * 1.15f, info.Angle + 25.0f, 1.6f));
            }
            SaveActionSet(set);
        }
    }

    void ActionLibrary::Refresh()
    {
        m_sets.clear();
        if (!std::filesystem::exists(m_actionsDir))
        {
            return;
        }

        std::error_code ec;
        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(m_actionsDir, ec))
        {
            if (!entry.is_regular_file()) continue;
            std::string fn = entry.path().filename().string();
            std::transform(fn.begin(), fn.end(), fn.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (fn.ends_with(".character.json") || fn.ends_with(".actions.json"))
            {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());

        for (const auto& f : files)
        {
            Animation::CharacterActionSet set{};
            if (LoadActionSet(f, set))
            {
                m_sets.push_back(std::move(set));
            }
        }
        ENGINE_LOG_INFO("ActionLibrary", "Loaded " + std::to_string(m_sets.size()) + " character action sets from unified *.Character.json.");
    }

    std::vector<std::string> ActionLibrary::GetCharacterIds() const
    {
        std::vector<std::string> ids;
        ids.reserve(m_sets.size());
        for (const auto& s : m_sets)
        {
            ids.push_back(s.CharacterId);
        }
        return ids;
    }

    const Animation::CharacterActionSet* ActionLibrary::FindActionSet(const std::string& characterId) const
    {
        for (const auto& s : m_sets)
        {
            if (s.CharacterId == characterId) return &s;
        }
        return nullptr;
    }

    const Animation::CharacterActionSet* ActionLibrary::FindActionSetByModelPath(const std::string& modelAssetPath) const
    {
        if (modelAssetPath.empty())
        {
            return nullptr;
        }
        auto normalizePath = [](std::string p)
        {
            std::replace(p.begin(), p.end(), '\\', '/');
            std::transform(p.begin(), p.end(), p.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return p;
        };
        const std::string targetNorm = normalizePath(modelAssetPath);
        for (const auto& s : m_sets)
        {
            if (normalizePath(s.ModelAssetPath) == targetNorm)
            {
                return &s;
            }
        }
        return nullptr;
    }

    Animation::CharacterActionSet* ActionLibrary::FindActionSetMutable(const std::string& characterId)
    {
        for (auto& s : m_sets)
        {
            if (s.CharacterId == characterId) return &s;
        }
        return nullptr;
    }

    Animation::CharacterActionSet* ActionLibrary::FindActionSetByModelPathMutable(const std::string& modelAssetPath)
    {
        if (modelAssetPath.empty())
        {
            return nullptr;
        }
        auto normalizePath = [](std::string p)
        {
            std::replace(p.begin(), p.end(), '\\', '/');
            std::transform(p.begin(), p.end(), p.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return p;
        };
        const std::string targetNorm = normalizePath(modelAssetPath);
        for (auto& s : m_sets)
        {
            if (normalizePath(s.ModelAssetPath) == targetNorm)
            {
                return &s;
            }
        }
        return nullptr;
    }

    bool ActionLibrary::SaveActionSet(const Animation::CharacterActionSet& actionSet)
    {
        const auto path = GetActionSetPath(actionSet.CharacterId);
        System::Serialization::JsonDocument doc;
        const bool existed = doc.LoadFromFile(path);
        auto& root = doc.Raw();
        if (!root.IsObject()) root.SetObject();
        auto& alloc = root.GetAllocator();

        if (!existed)
        {
            root.AddMember("schemaVersion", 2, alloc);
            root.AddMember("characterId", rapidjson::Value(actionSet.CharacterId, alloc), alloc);
            root.AddMember("displayName", rapidjson::Value(actionSet.DisplayName, alloc), alloc);
            root.AddMember("modelAssetPath", rapidjson::Value(actionSet.ModelAssetPath, alloc), alloc);
        }

        rapidjson::Value actionsArr(rapidjson::kArrayType);
        for (const auto& act : actionSet.Actions)
        {
            rapidjson::Value aObj(rapidjson::kObjectType);
            aObj.AddMember("id", rapidjson::Value(act.Id, alloc), alloc);
            aObj.AddMember("displayName", rapidjson::Value(act.DisplayName, alloc), alloc);
            aObj.AddMember("clipName", rapidjson::Value(act.ClipName, alloc), alloc);
            aObj.AddMember("playbackSpeed", act.PlaybackSpeed, alloc);
            if (!act.WindupClipName.empty() || act.WindupDuration > 0.0f)
            {
                aObj.AddMember("windupClipName", rapidjson::Value(act.WindupClipName, alloc), alloc);
                aObj.AddMember("windupDuration", act.WindupDuration, alloc);
                aObj.AddMember("windupAnimSpeed", act.WindupAnimSpeed, alloc);
                aObj.AddMember("trackingLockTime", act.WindupTrackingLockSec, alloc);
            }
            if (!act.RecoveryClipName.empty() || act.RecoveryDuration > 0.0f)
            {
                aObj.AddMember("recoveryClipName", rapidjson::Value(act.RecoveryClipName, alloc), alloc);
                aObj.AddMember("recoveryDuration", act.RecoveryDuration, alloc);
                aObj.AddMember("recoveryAnimSpeed", act.RecoveryAnimSpeed, alloc);
                aObj.AddMember("canCancelByHit", act.RecoveryCanCancelByHit, alloc);
            }
            aObj.AddMember("minRange", act.MinRange, alloc);
            aObj.AddMember("maxRange", act.MaxRange, alloc);
            aObj.AddMember("weight", act.Weight, alloc);
            aObj.AddMember("cooldown", act.Cooldown, alloc);
            if (act.SuperArmor)  aObj.AddMember("superArmor", true, alloc);
            if (act.EnragedOnly) aObj.AddMember("enragedOnly", true, alloc);
            aObj.AddMember("frameRate", act.Timeline.FrameRate, alloc);
            aObj.AddMember("totalFrames", act.Timeline.TotalFrames, alloc);

            rapidjson::Value ph(rapidjson::kObjectType);
            ph.AddMember("windupEndFrame", act.Timeline.Phases.WindupEndFrame, alloc);
            ph.AddMember("activeEndFrame", act.Timeline.Phases.ActiveEndFrame, alloc);
            ph.AddMember("stepStartFrame", act.Timeline.Phases.StepStartFrame, alloc);
            ph.AddMember("stepEndFrame", act.Timeline.Phases.StepEndFrame, alloc);
            ph.AddMember("stepSpeed", act.Timeline.Phases.StepSpeed, alloc);
            ph.AddMember("cancelStartFrame", act.Timeline.Phases.CancelStartFrame, alloc);
            ph.AddMember("cancelEndFrame", act.Timeline.Phases.CancelEndFrame, alloc);
            ph.AddMember("invincibleStartFrame", act.Timeline.Phases.InvincibleStartFrame, alloc);
            ph.AddMember("invincibleEndFrame", act.Timeline.Phases.InvincibleEndFrame, alloc);
            aObj.AddMember("phases", ph, alloc);

            rapidjson::Value evArr(rapidjson::kArrayType);
            for (const auto& ev : act.Timeline.Events)
            {
                rapidjson::Value evObj(rapidjson::kObjectType);
                evObj.AddMember("name", rapidjson::Value(ev.Name, alloc), alloc);
                evObj.AddMember("type", rapidjson::Value(NotifyTypeToStr(ev.Type), alloc), alloc);
                evObj.AddMember("startFrame", ev.StartFrame, alloc);
                evObj.AddMember("endFrame", ev.EndFrame, alloc);

                if (ev.Type == Animation::NotifyTrackType::HitBox)
                {
                    rapidjson::Value hb(rapidjson::kObjectType);
                    hb.AddMember("boneName", rapidjson::Value(ev.HitBox.BoneName, alloc), alloc);
                    hb.AddMember("attachToBone", ev.HitBox.AttachToBone, alloc);
                    hb.AddMember("shape", rapidjson::Value(ShapeToStr(ev.HitBox.Shape), alloc), alloc);
                    hb.AddMember("localOffset", MakeVec3(ev.HitBox.LocalOffset, alloc), alloc);
                    hb.AddMember("radius", ev.HitBox.Radius, alloc);
                    hb.AddMember("capsuleHalfHeight", ev.HitBox.CapsuleHalfHeight, alloc);
                    hb.AddMember("boxHalfExtents", MakeVec3(ev.HitBox.BoxHalfExtents, alloc), alloc);
                    hb.AddMember("fanAngleDegrees", ev.HitBox.FanAngleDegrees, alloc);
                    hb.AddMember("fanHeight", ev.HitBox.FanHeight, alloc);
                    hb.AddMember("damageMultiplier", ev.HitBox.DamageMultiplier, alloc);
                    hb.AddMember("hitStopSeconds", ev.HitBox.HitStopSeconds, alloc);
                    hb.AddMember("knockbackForce", ev.HitBox.KnockbackForce, alloc);
                    hb.AddMember("isUnblockable", ev.HitBox.IsUnblockable, alloc);
                    if (!ev.HitBox.HitVfxPath.empty())
                    {
                        hb.AddMember("hitVfxPath", rapidjson::Value(ev.HitBox.HitVfxPath, alloc), alloc);
                    }
                    evObj.AddMember("hitBox", hb, alloc);
                }
                else if (ev.Type == Animation::NotifyTrackType::VFX)
                {
                    rapidjson::Value vfx(rapidjson::kObjectType);
                    vfx.AddMember("boneName", rapidjson::Value(ev.VFX.BoneName, alloc), alloc);
                    vfx.AddMember("localOffset", MakeVec3(ev.VFX.LocalOffset, alloc), alloc);
                    vfx.AddMember("vfxAssetPath", rapidjson::Value(ev.VFX.VFXAssetPath, alloc), alloc);
                    vfx.AddMember("enableWeaponTrail", ev.VFX.EnableWeaponTrail, alloc);
                    vfx.AddMember("trailColor", MakeVec4(ev.VFX.TrailColor, alloc), alloc);
                    vfx.AddMember("trailWidthScale", ev.VFX.TrailWidthScale, alloc);
                    vfx.AddMember("trailEmissiveIntensity", ev.VFX.TrailEmissiveIntensity, alloc);
                    evObj.AddMember("vfx", vfx, alloc);
                }
                else if (ev.Type == Animation::NotifyTrackType::Audio)
                {
                    rapidjson::Value aud(rapidjson::kObjectType);
                    aud.AddMember("audioAssetPath", rapidjson::Value(ev.Audio.AudioAssetPath, alloc), alloc);
                    aud.AddMember("volume", ev.Audio.Volume, alloc);
                    evObj.AddMember("audio", aud, alloc);
                }
                evArr.PushBack(evObj, alloc);
            }
            aObj.AddMember("events", evArr, alloc);
            if (act.FormationAttack.Enabled)
            {
                const auto& fa = act.FormationAttack;
                rapidjson::Value faObj(rapidjson::kObjectType);
                faObj.AddMember("shape", rapidjson::Value(FormationShapeToStr(fa.Shape), alloc), alloc);
                faObj.AddMember("trajectory", rapidjson::Value(FormationTrajectoryToStr(fa.Trajectory), alloc), alloc);
                faObj.AddMember("activeDurationSec", fa.ActiveDurationSec, alloc);
                faObj.AddMember("windupStartHeight", fa.WindupStartHeight, alloc);
                faObj.AddMember("windupPeakHeight", fa.WindupPeakHeight, alloc);
                faObj.AddMember("activeEndHeight", fa.ActiveEndHeight, alloc);
                faObj.AddMember("sweepSpan", fa.SweepSpan, alloc);
                faObj.AddMember("rushOvershoot", fa.RushOvershoot, alloc);
                faObj.AddMember("multiHitCount", fa.MultiHitCount, alloc);
                faObj.AddMember("pillarCount", fa.PillarCount, alloc);
                faObj.AddMember("pillarOrbitRadius", fa.PillarOrbitRadius, alloc);
                faObj.AddMember("windupEasePower", fa.WindupEasePower, alloc);
                faObj.AddMember("activeEasePower", fa.ActiveEasePower, alloc);
                faObj.AddMember("particleScale", fa.ParticleScale, alloc);
                faObj.AddMember("recoveryRestForward", fa.RecoveryRestForward, alloc);
                faObj.AddMember("recoveryRestRight", fa.RecoveryRestRight, alloc);
                faObj.AddMember("hitRadius", fa.HitRadius, alloc);
                faObj.AddMember("hitWindowStart", fa.HitWindowStart, alloc);
                faObj.AddMember("hitWindowEnd", fa.HitWindowEnd, alloc);
                faObj.AddMember("damage", fa.Damage, alloc);
                faObj.AddMember("knockbackForce", fa.KnockbackForce, alloc);
                faObj.AddMember("hitStopSec", fa.HitStopSec, alloc);
                faObj.AddMember("justDodgeFlashLeadSec", fa.JustDodgeFlashLeadSec, alloc);
                faObj.AddMember("impactCraterRadius", fa.ImpactCraterRadius, alloc);
                faObj.AddMember("impactLightningRays", fa.ImpactLightningRays, alloc);
                faObj.AddMember("impactFissureLineCount", fa.ImpactFissureLineCount, alloc);
                faObj.AddMember("skyLightningOnImpact", fa.SkyLightningOnImpact, alloc);
                aObj.AddMember("formationAttack", faObj, alloc);
            }
            actionsArr.PushBack(aObj, alloc);
        }
        if (root.HasMember("attacks"))
        {
            root["attacks"] = std::move(actionsArr);
        }
        else if (root.HasMember("actions"))
        {
            root["actions"] = std::move(actionsArr);
        }
        else
        {
            root.AddMember("attacks", actionsArr, alloc);
        }

        if (!doc.SaveToFile(path, true))
        {
            return false;
        }

        if (auto* existing = FindActionSetMutable(actionSet.CharacterId))
        {
            *existing = actionSet;
        }
        else
        {
            m_sets.push_back(actionSet);
        }
        ENGINE_LOG_INFO("ActionLibrary", "Saved action set: " + path.string());
        return true;
    }

    bool ActionLibrary::LoadActionSet(const std::filesystem::path& path, Animation::CharacterActionSet& outSet) const
    {
        System::Serialization::JsonDocument doc;
        if (!doc.LoadFromFile(path))
        {
            return false;
        }

        const auto& root = doc.Raw();
        Animation::CharacterActionSet set{};
        const auto& idObj  = (root.HasMember("identity") && root["identity"].IsObject()) ? root["identity"] : root;
        const auto& visObj = (root.HasMember("visual")   && root["visual"].IsObject())   ? root["visual"]   : root;
        set.CharacterId    = (idObj.HasMember("characterId") && idObj["characterId"].IsString()) ? idObj["characterId"].GetString() : path.stem().string();
        set.DisplayName    = (idObj.HasMember("displayName") && idObj["displayName"].IsString()) ? idObj["displayName"].GetString() : set.CharacterId;
        set.ModelAssetPath = (visObj.HasMember("modelAssetPath") && visObj["modelAssetPath"].IsString()) ? visObj["modelAssetPath"].GetString() : "Primitive:Humanoid";

        const rapidjson::Value* actsVal = nullptr;
        if (root.HasMember("attacks") && root["attacks"].IsArray())      actsVal = &root["attacks"];
        else if (root.HasMember("actions") && root["actions"].IsArray()) actsVal = &root["actions"];

        if (actsVal)
        {
            for (const auto& aObj : actsVal->GetArray())
            {
                if (!aObj.IsObject()) continue;

                Animation::ActionAsset act{};
                if (aObj.HasMember("id") && aObj["id"].IsString())                   act.Id = aObj["id"].GetString();
                if (aObj.HasMember("displayName") && aObj["displayName"].IsString()) act.DisplayName = aObj["displayName"].GetString();
                if (aObj.HasMember("clipName") && aObj["clipName"].IsString())       act.ClipName = aObj["clipName"].GetString();
                if (aObj.HasMember("playbackSpeed") && aObj["playbackSpeed"].IsNumber()) act.PlaybackSpeed = aObj["playbackSpeed"].GetFloat();

                if (aObj.HasMember("windupClipName") && aObj["windupClipName"].IsString())     act.WindupClipName = aObj["windupClipName"].GetString();
                if (aObj.HasMember("windupDuration") && aObj["windupDuration"].IsNumber())     act.WindupDuration = aObj["windupDuration"].GetFloat();
                if (aObj.HasMember("windupAnimSpeed") && aObj["windupAnimSpeed"].IsNumber())   act.WindupAnimSpeed = aObj["windupAnimSpeed"].GetFloat();
                if (aObj.HasMember("trackingLockTime") && aObj["trackingLockTime"].IsNumber()) act.WindupTrackingLockSec = aObj["trackingLockTime"].GetFloat();
                else if (aObj.HasMember("windupTrackingLockSec") && aObj["windupTrackingLockSec"].IsNumber()) act.WindupTrackingLockSec = aObj["windupTrackingLockSec"].GetFloat();
                if (aObj.HasMember("recoveryClipName") && aObj["recoveryClipName"].IsString()) act.RecoveryClipName = aObj["recoveryClipName"].GetString();
                if (aObj.HasMember("recoveryDuration") && aObj["recoveryDuration"].IsNumber()) act.RecoveryDuration = aObj["recoveryDuration"].GetFloat();
                if (aObj.HasMember("recoveryAnimSpeed") && aObj["recoveryAnimSpeed"].IsNumber()) act.RecoveryAnimSpeed = aObj["recoveryAnimSpeed"].GetFloat();
                if (aObj.HasMember("canCancelByHit") && aObj["canCancelByHit"].IsBool())       act.RecoveryCanCancelByHit = aObj["canCancelByHit"].GetBool();
                else if (aObj.HasMember("recoveryCanCancelByHit") && aObj["recoveryCanCancelByHit"].IsBool()) act.RecoveryCanCancelByHit = aObj["recoveryCanCancelByHit"].GetBool();
                if (aObj.HasMember("minRange") && aObj["minRange"].IsNumber())   act.MinRange = aObj["minRange"].GetFloat();
                if (aObj.HasMember("maxRange") && aObj["maxRange"].IsNumber())   act.MaxRange = aObj["maxRange"].GetFloat();
                if (aObj.HasMember("weight") && aObj["weight"].IsNumber())       act.Weight = aObj["weight"].GetFloat();
                if (aObj.HasMember("cooldown") && aObj["cooldown"].IsNumber())   act.Cooldown = aObj["cooldown"].GetFloat();
                if (aObj.HasMember("superArmor") && aObj["superArmor"].IsBool()) act.SuperArmor = aObj["superArmor"].GetBool();
                if (aObj.HasMember("enragedOnly") && aObj["enragedOnly"].IsBool()) act.EnragedOnly = aObj["enragedOnly"].GetBool();

                act.Timeline.ClipName = act.ClipName;
                if (aObj.HasMember("frameRate") && aObj["frameRate"].IsInt())     act.Timeline.FrameRate = aObj["frameRate"].GetInt();
                if (aObj.HasMember("totalFrames") && aObj["totalFrames"].IsInt()) act.Timeline.TotalFrames = aObj["totalFrames"].GetInt();

                if (aObj.HasMember("phases") && aObj["phases"].IsObject())
                {
                    const auto& ph = aObj["phases"];
                    if (ph.HasMember("windupEndFrame") && ph["windupEndFrame"].IsInt())         act.Timeline.Phases.WindupEndFrame = ph["windupEndFrame"].GetInt();
                    if (ph.HasMember("activeEndFrame") && ph["activeEndFrame"].IsInt())         act.Timeline.Phases.ActiveEndFrame = ph["activeEndFrame"].GetInt();
                    if (ph.HasMember("stepStartFrame") && ph["stepStartFrame"].IsInt())         act.Timeline.Phases.StepStartFrame = ph["stepStartFrame"].GetInt();
                    if (ph.HasMember("stepEndFrame") && ph["stepEndFrame"].IsInt())             act.Timeline.Phases.StepEndFrame = ph["stepEndFrame"].GetInt();
                    if (ph.HasMember("stepSpeed") && ph["stepSpeed"].IsNumber())                act.Timeline.Phases.StepSpeed = ph["stepSpeed"].GetFloat();
                    if (ph.HasMember("cancelStartFrame") && ph["cancelStartFrame"].IsInt())     act.Timeline.Phases.CancelStartFrame = ph["cancelStartFrame"].GetInt();
                    if (ph.HasMember("cancelEndFrame") && ph["cancelEndFrame"].IsInt())         act.Timeline.Phases.CancelEndFrame = ph["cancelEndFrame"].GetInt();
                    if (ph.HasMember("invincibleStartFrame") && ph["invincibleStartFrame"].IsInt()) act.Timeline.Phases.InvincibleStartFrame = ph["invincibleStartFrame"].GetInt();
                    if (ph.HasMember("invincibleEndFrame") && ph["invincibleEndFrame"].IsInt())     act.Timeline.Phases.InvincibleEndFrame = ph["invincibleEndFrame"].GetInt();
                }

                if (aObj.HasMember("events") && aObj["events"].IsArray())
                {
                    for (const auto& evObj : aObj["events"].GetArray())
                    {
                        if (!evObj.IsObject()) continue;
                        Animation::AnimationNotifyEvent ev{};
                        if (evObj.HasMember("name") && evObj["name"].IsString()) ev.Name = evObj["name"].GetString();
                        if (evObj.HasMember("type") && evObj["type"].IsString()) ev.Type = StrToNotifyType(evObj["type"].GetString());
                        if (evObj.HasMember("startFrame") && evObj["startFrame"].IsInt()) ev.StartFrame = evObj["startFrame"].GetInt();
                        if (evObj.HasMember("endFrame") && evObj["endFrame"].IsInt())     ev.EndFrame = evObj["endFrame"].GetInt();

                        if (evObj.HasMember("hitBox") && evObj["hitBox"].IsObject())
                        {
                            const auto& hb = evObj["hitBox"];
                            if (hb.HasMember("boneName") && hb["boneName"].IsString()) ev.HitBox.BoneName = hb["boneName"].GetString();
                            if (hb.HasMember("attachToBone") && hb["attachToBone"].IsBool()) ev.HitBox.AttachToBone = hb["attachToBone"].GetBool();
                            if (hb.HasMember("shape") && hb["shape"].IsString()) ev.HitBox.Shape = StrToShape(hb["shape"].GetString());
                            ev.HitBox.LocalOffset = ReadVec3(hb, "localOffset", ev.HitBox.LocalOffset);
                            if (hb.HasMember("radius") && hb["radius"].IsNumber()) ev.HitBox.Radius = hb["radius"].GetFloat();
                            if (hb.HasMember("capsuleHalfHeight") && hb["capsuleHalfHeight"].IsNumber()) ev.HitBox.CapsuleHalfHeight = hb["capsuleHalfHeight"].GetFloat();
                            ev.HitBox.BoxHalfExtents = ReadVec3(hb, "boxHalfExtents", ev.HitBox.BoxHalfExtents);
                            if (hb.HasMember("fanAngleDegrees") && hb["fanAngleDegrees"].IsNumber()) ev.HitBox.FanAngleDegrees = hb["fanAngleDegrees"].GetFloat();
                            if (hb.HasMember("fanHeight") && hb["fanHeight"].IsNumber()) ev.HitBox.FanHeight = hb["fanHeight"].GetFloat();
                            if (hb.HasMember("damageMultiplier") && hb["damageMultiplier"].IsNumber()) ev.HitBox.DamageMultiplier = hb["damageMultiplier"].GetFloat();
                            if (hb.HasMember("hitStopSeconds") && hb["hitStopSeconds"].IsNumber()) ev.HitBox.HitStopSeconds = hb["hitStopSeconds"].GetFloat();
                            if (hb.HasMember("knockbackForce") && hb["knockbackForce"].IsNumber()) ev.HitBox.KnockbackForce = hb["knockbackForce"].GetFloat();
                            if (hb.HasMember("isUnblockable") && hb["isUnblockable"].IsBool()) ev.HitBox.IsUnblockable = hb["isUnblockable"].GetBool();
                            if (hb.HasMember("hitVfxPath") && hb["hitVfxPath"].IsString()) ev.HitBox.HitVfxPath = hb["hitVfxPath"].GetString();
                        }
                        if (evObj.HasMember("vfx") && evObj["vfx"].IsObject())
                        {
                            const auto& vfx = evObj["vfx"];
                            if (vfx.HasMember("boneName") && vfx["boneName"].IsString()) ev.VFX.BoneName = vfx["boneName"].GetString();
                            ev.VFX.LocalOffset = ReadVec3(vfx, "localOffset", ev.VFX.LocalOffset);
                            if (vfx.HasMember("vfxAssetPath") && vfx["vfxAssetPath"].IsString()) ev.VFX.VFXAssetPath = vfx["vfxAssetPath"].GetString();
                            if (vfx.HasMember("enableWeaponTrail") && vfx["enableWeaponTrail"].IsBool()) ev.VFX.EnableWeaponTrail = vfx["enableWeaponTrail"].GetBool();
                            ev.VFX.TrailColor = ReadVec4(vfx, "trailColor", ev.VFX.TrailColor);
                            if (vfx.HasMember("trailWidthScale") && vfx["trailWidthScale"].IsNumber()) ev.VFX.TrailWidthScale = vfx["trailWidthScale"].GetFloat();
                            if (vfx.HasMember("trailEmissiveIntensity") && vfx["trailEmissiveIntensity"].IsNumber()) ev.VFX.TrailEmissiveIntensity = vfx["trailEmissiveIntensity"].GetFloat();
                        }
                        if (evObj.HasMember("audio") && evObj["audio"].IsObject())
                        {
                            const auto& aud = evObj["audio"];
                            if (aud.HasMember("audioAssetPath") && aud["audioAssetPath"].IsString()) ev.Audio.AudioAssetPath = aud["audioAssetPath"].GetString();
                            if (aud.HasMember("volume") && aud["volume"].IsNumber()) ev.Audio.Volume = aud["volume"].GetFloat();
                        }
                        act.Timeline.Events.push_back(std::move(ev));
                    }
                }
                if (aObj.HasMember("formationAttack") && aObj["formationAttack"].IsObject())
                {
                    const auto& f = aObj["formationAttack"];
                    auto& fa = act.FormationAttack;
                    fa.Enabled = true;
                    if (f.HasMember("shape") && f["shape"].IsString())           fa.Shape = StrToFormationShape(f["shape"].GetString());
                    if (f.HasMember("trajectory") && f["trajectory"].IsString()) fa.Trajectory = StrToFormationTrajectory(f["trajectory"].GetString());
                    if (f.HasMember("activeDurationSec") && f["activeDurationSec"].IsNumber()) fa.ActiveDurationSec = f["activeDurationSec"].GetFloat();
                    if (f.HasMember("windupStartHeight") && f["windupStartHeight"].IsNumber()) fa.WindupStartHeight = f["windupStartHeight"].GetFloat();
                    if (f.HasMember("windupPeakHeight") && f["windupPeakHeight"].IsNumber())   fa.WindupPeakHeight = f["windupPeakHeight"].GetFloat();
                    if (f.HasMember("activeEndHeight") && f["activeEndHeight"].IsNumber())     fa.ActiveEndHeight = f["activeEndHeight"].GetFloat();
                    if (f.HasMember("sweepSpan") && f["sweepSpan"].IsNumber())                 fa.SweepSpan = f["sweepSpan"].GetFloat();
                    if (f.HasMember("rushOvershoot") && f["rushOvershoot"].IsNumber())         fa.RushOvershoot = f["rushOvershoot"].GetFloat();
                    if (f.HasMember("multiHitCount") && f["multiHitCount"].IsUint())           fa.MultiHitCount = f["multiHitCount"].GetUint();
                    if (f.HasMember("pillarCount") && f["pillarCount"].IsUint())               fa.PillarCount = f["pillarCount"].GetUint();
                    if (f.HasMember("pillarOrbitRadius") && f["pillarOrbitRadius"].IsNumber()) fa.PillarOrbitRadius = f["pillarOrbitRadius"].GetFloat();
                    if (f.HasMember("windupEasePower") && f["windupEasePower"].IsNumber())     fa.WindupEasePower = f["windupEasePower"].GetFloat();
                    if (f.HasMember("activeEasePower") && f["activeEasePower"].IsNumber())     fa.ActiveEasePower = f["activeEasePower"].GetFloat();
                    if (f.HasMember("particleScale") && f["particleScale"].IsNumber())         fa.ParticleScale = f["particleScale"].GetFloat();
                    if (f.HasMember("recoveryRestForward") && f["recoveryRestForward"].IsNumber()) fa.RecoveryRestForward = f["recoveryRestForward"].GetFloat();
                    if (f.HasMember("recoveryRestRight") && f["recoveryRestRight"].IsNumber())     fa.RecoveryRestRight = f["recoveryRestRight"].GetFloat();
                    if (f.HasMember("hitRadius") && f["hitRadius"].IsNumber())                 fa.HitRadius = f["hitRadius"].GetFloat();
                    if (f.HasMember("hitWindowStart") && f["hitWindowStart"].IsNumber())       fa.HitWindowStart = f["hitWindowStart"].GetFloat();
                    if (f.HasMember("hitWindowEnd") && f["hitWindowEnd"].IsNumber())           fa.HitWindowEnd = f["hitWindowEnd"].GetFloat();
                    if (f.HasMember("damage") && f["damage"].IsNumber())                       fa.Damage = f["damage"].GetFloat();
                    if (f.HasMember("knockbackForce") && f["knockbackForce"].IsNumber())       fa.KnockbackForce = f["knockbackForce"].GetFloat();
                    if (f.HasMember("hitStopSec") && f["hitStopSec"].IsNumber())               fa.HitStopSec = f["hitStopSec"].GetFloat();
                    if (f.HasMember("justDodgeFlashLeadSec") && f["justDodgeFlashLeadSec"].IsNumber()) fa.JustDodgeFlashLeadSec = f["justDodgeFlashLeadSec"].GetFloat();
                    if (f.HasMember("impactCraterRadius") && f["impactCraterRadius"].IsNumber())       fa.ImpactCraterRadius = f["impactCraterRadius"].GetFloat();
                    if (f.HasMember("impactLightningRays") && f["impactLightningRays"].IsUint())       fa.ImpactLightningRays = f["impactLightningRays"].GetUint();
                    if (f.HasMember("impactFissureLineCount") && f["impactFissureLineCount"].IsUint()) fa.ImpactFissureLineCount = f["impactFissureLineCount"].GetUint();
                    if (f.HasMember("skyLightningOnImpact") && f["skyLightningOnImpact"].IsBool())     fa.SkyLightningOnImpact = f["skyLightningOnImpact"].GetBool();
                }
                set.Actions.push_back(std::move(act));
            }
        }

        outSet = std::move(set);
        return true;
    }
} // namespace Engine::Serialization
