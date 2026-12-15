#include "Application/Scripts/Character/CharacterBase.h"
#include "Engine/Physics/CollisionSystem.h"
#include "System/Core/Logger.h"
#include "System/Serialization/JsonCodec.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <numbers>

namespace Game
{
    namespace
    {
        std::string NormalizeLower(std::string s)
        {
            std::replace(s.begin(), s.end(), '\\', '/');
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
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
    } // namespace

    void CharacterLibrary::Initialize(const std::filesystem::path& projectRoot)
    {
        m_charactersDir = projectRoot / "Assets" / "Data" / "Characters";
        Refresh();
    }

    void CharacterLibrary::Refresh()
    {
        m_archetypes.clear();
        std::error_code ec;
        if (!std::filesystem::exists(m_charactersDir, ec))
        {
            return;
        }

        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(m_charactersDir, ec))
        {
            if (!entry.is_regular_file()) continue;
            const std::string name = entry.path().filename().string();
            const std::string lower = NormalizeLower(name);
            if (lower.size() > 15 && lower.ends_with(".character.json"))
            {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());

        for (const auto& f : files)
        {
            CharacterArchetype arch{};
            if (LoadArchetypeFile(f, arch))
            {
                m_archetypes.push_back(std::move(arch));
            }
        }
        ENGINE_LOG_INFO("CharacterLibrary", "Loaded " + std::to_string(m_archetypes.size()) + " character archetypes.");
    }

    bool CharacterLibrary::LoadArchetypeFile(const std::filesystem::path& path, CharacterArchetype& outArch) const
    {
        System::Serialization::JsonDocument doc;
        if (!doc.LoadFromFile(path))
        {
            return false;
        }
        const auto& root = doc.Raw();
        outArch = {};

        auto rdStr = [](const rapidjson::Value& o, const char* k, const std::string& fb) -> std::string
        {
            return (o.IsObject() && o.HasMember(k) && o[k].IsString()) ? std::string(o[k].GetString()) : fb;
        };
        auto rdFlt = [](const rapidjson::Value& o, const char* k, Engine::f32 fb) -> Engine::f32
        {
            return (o.IsObject() && o.HasMember(k) && o[k].IsNumber()) ? o[k].GetFloat() : fb;
        };
        auto rdBool = [](const rapidjson::Value& o, const char* k, bool fb) -> bool
        {
            return (o.IsObject() && o.HasMember(k) && o[k].IsBool()) ? o[k].GetBool() : fb;
        };

        const auto& idObj  = (root.HasMember("identity") && root["identity"].IsObject()) ? root["identity"] : root;
        const auto& visObj = (root.HasMember("visual")   && root["visual"].IsObject())   ? root["visual"]   : root;
        const auto& stObj  = (root.HasMember("stats")    && root["stats"].IsObject())    ? root["stats"]    : root;
        const auto& bsObj  = (root.HasMember("boss")     && root["boss"].IsObject())     ? root["boss"]     : root;

        outArch.CharacterId = rdStr(idObj, "characterId", path.stem().string());
        outArch.DisplayName = rdStr(idObj, "displayName", outArch.CharacterId);
        const std::string teamStr = rdStr(idObj, "team", "Enemy");
        outArch.Team = (teamStr == "Player") ? Engine::Scene::CombatTeam::Player : Engine::Scene::CombatTeam::Enemy;
        outArch.ModelAssetPath = rdStr(visObj, "modelAssetPath", "");
        outArch.WeaponModelPath = rdStr(visObj, "weaponModelPath", "");
        outArch.WeaponAttachBone = rdStr(visObj, "weaponAttachBone", "hand_r");
        outArch.WeaponTrailBaseOffset = ReadVec3(visObj, "weaponTrailBaseOffset", outArch.WeaponTrailBaseOffset);
        outArch.WeaponTrailTipOffset = ReadVec3(visObj, "weaponTrailTipOffset", outArch.WeaponTrailTipOffset);
        outArch.ActionSetId = rdStr(idObj, "actionSetId", outArch.CharacterId);

        outArch.MaxHP = rdFlt(stObj, "maxHealth", rdFlt(stObj, "maxHP", 150.0f));
        outArch.MaxStamina = rdFlt(stObj, "maxStamina", 100.0f);
        outArch.BaseAttackPower = rdFlt(stObj, "baseAttackPower", 18.0f);
        outArch.MoveSpeed = rdFlt(stObj, "moveSpeed", 4.0f);
        outArch.SprintSpeed = rdFlt(stObj, "sprintSpeed", 6.5f);
        outArch.DodgeSpeed = rdFlt(stObj, "dodgeSpeed", 15.0f);
        outArch.DodgeDuration = rdFlt(stObj, "dodgeDuration", 0.24f);
        outArch.HurtBoxRadius = rdFlt(stObj, "hurtBoxRadius", 0.55f);
        outArch.HurtBoxHeight = rdFlt(stObj, "hurtBoxHeight", 1.75f);
        outArch.MaxPoise = rdFlt(stObj, "maxPoise", 0.0f);
        outArch.IsBoss = rdBool(idObj, "isBoss", false);
        outArch.PartnerEntityName = rdStr(idObj, "partnerEntityName", "");
        outArch.InitialRoarDuration = rdFlt(bsObj, "initialRoarDuration", 0.0f);
        outArch.EnrageRoarDuration = rdFlt(bsObj, "enrageRoarDuration", 0.0f);

        if (root.HasMember("clips") && root["clips"].IsObject())
        {
            const auto& cl = root["clips"];
            auto rd = [&](const char* k, std::string& dst)
            {
                if (cl.HasMember(k) && cl[k].IsString()) dst = cl[k].GetString();
            };
            rd("idle", outArch.Clips.Idle);
            rd("walk", outArch.Clips.Walk);
            rd("run", outArch.Clips.Run);
            rd("dodge", outArch.Clips.Dodge);
            rd("hit", outArch.Clips.Hit);
            rd("died", outArch.Clips.Died);
            rd("omen", outArch.Clips.Omen);
            rd("rearGap", outArch.Clips.RearGap);
            rd("roar", outArch.Clips.Roar);
            rd("ult", outArch.Clips.Ult);
            rd("ultimate", outArch.Clips.Ult);
        }

        if (root.HasMember("ai") && root["ai"].IsObject())
        {
            const auto& ai = root["ai"];
            if (ai.HasMember("aggroRange") && ai["aggroRange"].IsNumber()) outArch.AI.AggroRange = ai["aggroRange"].GetFloat();
            if (ai.HasMember("attackRange") && ai["attackRange"].IsNumber()) outArch.AI.AttackRange = ai["attackRange"].GetFloat();
            if (ai.HasMember("preferredDistance") && ai["preferredDistance"].IsNumber()) outArch.AI.PreferredDistance = ai["preferredDistance"].GetFloat();
            if (ai.HasMember("circlingSpeed") && ai["circlingSpeed"].IsNumber()) outArch.AI.CirclingSpeed = ai["circlingSpeed"].GetFloat();
            if (ai.HasMember("attackCooldown") && ai["attackCooldown"].IsNumber()) outArch.AI.AttackCooldown = ai["attackCooldown"].GetFloat();
            if (ai.HasMember("usesCombatToken") && ai["usesCombatToken"].IsBool()) outArch.AI.UsesCombatToken = ai["usesCombatToken"].GetBool();
        }

        if (bsObj.HasMember("hover") && bsObj["hover"].IsObject())
        {
            const auto& hv = bsObj["hover"];
            if (hv.HasMember("hoverStationary") && hv["hoverStationary"].IsBool()) outArch.Hover.HoverStationary = hv["hoverStationary"].GetBool();
            else if (hv.HasMember("stationary") && hv["stationary"].IsBool())      outArch.Hover.HoverStationary = hv["stationary"].GetBool();
            if (hv.HasMember("hoverHeight") && hv["hoverHeight"].IsNumber())       outArch.Hover.HoverHeight = hv["hoverHeight"].GetFloat();
            if (hv.HasMember("hoverBobAmplitude") && hv["hoverBobAmplitude"].IsNumber()) outArch.Hover.HoverBobAmplitude = hv["hoverBobAmplitude"].GetFloat();
            if (hv.HasMember("hoverBobSpeed") && hv["hoverBobSpeed"].IsNumber())   outArch.Hover.HoverBobSpeed = hv["hoverBobSpeed"].GetFloat();
        }

        if (bsObj.HasMember("shield") && bsObj["shield"].IsObject())
        {
            const auto& sh = bsObj["shield"];
            if (sh.HasMember("maxShieldHP") && sh["maxShieldHP"].IsNumber())                       outArch.Shield.MaxShieldHP = sh["maxShieldHP"].GetFloat();
            else if (sh.HasMember("maxShieldHealth") && sh["maxShieldHealth"].IsNumber())          outArch.Shield.MaxShieldHP = sh["maxShieldHealth"].GetFloat();
            if (sh.HasMember("enragedShieldMult") && sh["enragedShieldMult"].IsNumber())           outArch.Shield.EnragedShieldMult = sh["enragedShieldMult"].GetFloat();
            if (sh.HasMember("fallenDurationSec") && sh["fallenDurationSec"].IsNumber())           outArch.Shield.FallenDurationSec = sh["fallenDurationSec"].GetFloat();
            if (sh.HasMember("fallenDamageCap") && sh["fallenDamageCap"].IsNumber())               outArch.Shield.FallenDamageCap = sh["fallenDamageCap"].GetFloat();
            if (sh.HasMember("weakPointRadius") && sh["weakPointRadius"].IsNumber())               outArch.Shield.WeakPointRadius = sh["weakPointRadius"].GetFloat();
            if (sh.HasMember("exposeWeakPointOnRecovery") && sh["exposeWeakPointOnRecovery"].IsBool()) outArch.Shield.ExposeWeakPointOnRecovery = sh["exposeWeakPointOnRecovery"].GetBool();
        }

        if (bsObj.HasMember("particleFormation") && bsObj["particleFormation"].IsObject())
        {
            const auto& pf = bsObj["particleFormation"];
            if (pf.HasMember("enabled") && pf["enabled"].IsBool())                   outArch.ParticleFormation.Enabled = pf["enabled"].GetBool();
            if (pf.HasMember("particleCount") && pf["particleCount"].IsUint())       outArch.ParticleFormation.ParticleCount = pf["particleCount"].GetUint();
            if (pf.HasMember("shellRadius") && pf["shellRadius"].IsNumber())         outArch.ParticleFormation.ShellRadius = pf["shellRadius"].GetFloat();
            if (pf.HasMember("ring1Radius") && pf["ring1Radius"].IsNumber())         outArch.ParticleFormation.Ring1Radius = pf["ring1Radius"].GetFloat();
            if (pf.HasMember("ring2Radius") && pf["ring2Radius"].IsNumber())         outArch.ParticleFormation.Ring2Radius = pf["ring2Radius"].GetFloat();
            if (pf.HasMember("ring3Radius") && pf["ring3Radius"].IsNumber())         outArch.ParticleFormation.Ring3Radius = pf["ring3Radius"].GetFloat();
            if (pf.HasMember("ribbonMaxRadius") && pf["ribbonMaxRadius"].IsNumber()) outArch.ParticleFormation.RibbonMaxRadius = pf["ribbonMaxRadius"].GetFloat();
            if (pf.HasMember("ribbonHeight") && pf["ribbonHeight"].IsNumber())       outArch.ParticleFormation.RibbonHeight = pf["ribbonHeight"].GetFloat();
            if (pf.HasMember("satelliteRadius") && pf["satelliteRadius"].IsNumber()) outArch.ParticleFormation.SatelliteRadius = pf["satelliteRadius"].GetFloat();
            if (pf.HasMember("satelliteHeight") && pf["satelliteHeight"].IsNumber()) outArch.ParticleFormation.SatelliteHeight = pf["satelliteHeight"].GetFloat();
            if (pf.HasMember("attackAmbientRatio") && pf["attackAmbientRatio"].IsNumber()) outArch.ParticleFormation.AttackAmbientRatio = pf["attackAmbientRatio"].GetFloat();
            if (pf.HasMember("coreScale") && pf["coreScale"].IsNumber())             outArch.ParticleFormation.CoreScale = pf["coreScale"].GetFloat();
            if (pf.HasMember("cubeDisintegrationOnDeath") && pf["cubeDisintegrationOnDeath"].IsBool()) outArch.ParticleFormation.CubeDisintegrationOnDeath = pf["cubeDisintegrationOnDeath"].GetBool();
        }

        if (root.HasMember("comboActions") && root["comboActions"].IsArray())
        {
            for (const auto& item : root["comboActions"].GetArray())
            {
                if (item.IsString()) outArch.ComboActions.push_back(item.GetString());
            }
        }
        return true;
    }

    const CharacterArchetype* CharacterLibrary::FindById(const std::string& characterId) const
    {
        for (const auto& a : m_archetypes)
        {
            if (a.CharacterId == characterId) return &a;
        }
        return nullptr;
    }

    const CharacterArchetype* CharacterLibrary::FindByModelPath(const std::string& modelAssetPath) const
    {
        if (modelAssetPath.empty()) return nullptr;
        const std::string norm = NormalizeLower(modelAssetPath);
        for (const auto& a : m_archetypes)
        {
            if (NormalizeLower(a.ModelAssetPath) == norm) return &a;
        }
        return nullptr;
    }

    Engine::Scene::EntityRecord* CharacterBase::FindPlayer(
        Engine::Scene::World& world,
        const std::string& preferredName) noexcept
    {
        if (!preferredName.empty())
        {
            if (auto* byName = world.FindEntityByName(preferredName); byName && byName->Active)
            {
                return byName;
            }
        }
        for (auto& e : world.GetEntities())
        {
            if (e.Active && e.Combat.Enabled && e.Combat.Team == Engine::Scene::CombatTeam::Player)
            {
                return &e;
            }
        }
        return nullptr;
    }

    const Engine::Scene::EntityRecord* CharacterBase::FindPlayer(
        const Engine::Scene::World& world,
        const std::string& preferredName) noexcept
    {
        if (!preferredName.empty())
        {
            if (const auto* byName = world.FindEntityByName(preferredName); byName && byName->Active)
            {
                return byName;
            }
        }
        for (const auto& e : world.GetEntities())
        {
            if (e.Active && e.Combat.Enabled && e.Combat.Team == Engine::Scene::CombatTeam::Player)
            {
                return &e;
            }
        }
        return nullptr;
    }

    Engine::i32 CharacterBase::FindBoneIndexCaseInsensitive(
        const Engine::Animation::Skeleton& skeleton,
        const std::string& boneName) noexcept
    {
        const Engine::i32 exact = skeleton.FindBoneIndex(boneName);
        if (exact >= 0) return exact;
        const std::string target = NormalizeLower(boneName);
        for (std::size_t i = 0; i < skeleton.Bones.size(); ++i)
        {
            if (NormalizeLower(skeleton.Bones[i].Name) == target)
            {
                return static_cast<Engine::i32>(i);
            }
        }
        return -1;
    }

    bool CharacterBase::IsExternalModelPath(const std::string& path) noexcept
    {
        return (path.find(".gltf") != std::string::npos) || (path.find(".glb") != std::string::npos);
    }

    Engine::f32 CharacterBase::WrapAngleRad(Engine::f32 angle) noexcept
    {
        constexpr Engine::f32 kPi = std::numbers::pi_v<Engine::f32>;
        constexpr Engine::f32 kTwoPi = 2.0f * kPi;
        while (angle > kPi)  angle -= kTwoPi;
        while (angle < -kPi) angle += kTwoPi;
        return angle;
    }

    void CharacterBase::RotateTowardYaw(
        Engine::Scene::EntityRecord& entity,
        Engine::f32 targetYawRad,
        Engine::f32 turnSpeed,
        Engine::f32 deltaTimeSec) noexcept
    {
        if (turnSpeed <= 0.0f)
        {
            entity.Transform.RotationEuler.Y = WrapAngleRad(targetYawRad);
        }
        else
        {
            const Engine::f32 deltaYaw = WrapAngleRad(targetYawRad - entity.Transform.RotationEuler.Y);
            entity.Transform.RotationEuler.Y = WrapAngleRad(
                entity.Transform.RotationEuler.Y + deltaYaw * std::min(1.0f, deltaTimeSec * turnSpeed));
        }
        entity.Transform.Dirty = true;
    }

    void CharacterBase::MoveHorizontalWithCollision(
        const Engine::Scene::World& world,
        Engine::Scene::EntityRecord& entity,
        Engine::f32 dirX,
        Engine::f32 dirZ,
        Engine::f32 speed,
        Engine::f32 deltaTimeSec) noexcept
    {
        entity.Transform.Position.X += dirX * speed * deltaTimeSec;
        entity.Transform.Position.Z += dirZ * speed * deltaTimeSec;
        PhysicsCollisionSystem::ResolveCapsuleVsStaticColliders(
            world,
            entity.Transform.Position,
            entity.Combat.HurtBoxRadius,
            entity.Combat.HurtBoxHeight);
        entity.Transform.Dirty = true;
    }

    System::Math::Vector3 CharacterBase::ComputeKnockbackDirection(
        const Engine::Scene::EntityRecord& attacker,
        const Engine::Scene::EntityRecord& target) noexcept
    {
        Engine::f32 kx = target.Transform.Position.X - attacker.Transform.Position.X;
        Engine::f32 kz = target.Transform.Position.Z - attacker.Transform.Position.Z;
        const Engine::f32 len = std::sqrt(kx * kx + kz * kz);
        if (len > 1e-4f)
        {
            return { kx / len, 0.0f, kz / len };
        }
        const auto fwd = attacker.Transform.GetForward();
        return { fwd.X, 0.0f, fwd.Z };
    }

    std::string CharacterBase::ResolveClipName(
        const Engine::Rendering::GPUMesh* mesh,
        std::initializer_list<const char*> candidates)
    {
        if (!mesh)
        {
            return {};
        }
        for (const char* cand : candidates)
        {
            if (cand && cand[0] != '\0' && mesh->FindAnimationClip(cand) != nullptr)
            {
                return cand;
            }
        }
        if (!mesh->GetAnimations().empty())
        {
            return mesh->GetAnimations().front().Name;
        }
        return {};
    }

    void CharacterBase::DebugDrawHitBoxVolume(
        Engine::Rendering::DebugPass& DebugPass,
        const Engine::Animation::ActiveHitBoxVolume& hb,
        const System::Math::Vector4& color,
        int segments)
    {
        switch (hb.Shape)
        {
        case Engine::Animation::HitBoxShape::Sphere:
            DebugPass.DrawSphere(hb.WorldCenter, hb.Radius, color, segments, false);
            break;
        case Engine::Animation::HitBoxShape::Capsule:
            if (hb.CapsuleHalfHeight > 1e-4f)
                DebugPass.DrawCapsule(hb.WorldCenter, hb.BoneWorldMatrix, hb.Radius, hb.CapsuleHalfHeight, color, std::max(8, segments - 2), false);
            else
                DebugPass.DrawSphere(hb.WorldCenter, hb.Radius, color, segments, false);
            break;
        case Engine::Animation::HitBoxShape::Box:
            DebugPass.DrawOBB(hb.WorldCenter, hb.BoxHalfExtents, hb.BoneWorldMatrix, color, false);
            break;
        case Engine::Animation::HitBoxShape::Fan:
            DebugPass.DrawFan(hb.WorldCenter, hb.BoneWorldMatrix, hb.Radius, hb.FanAngleDegrees, hb.FanHeight, color, segments, false);
            break;
        }
    }

    void CharacterBase::DebugDrawHitBoxEvent(
        Engine::Rendering::DebugPass& DebugPass,
        const Engine::Scene::EntityRecord& entity,
        const Engine::Animation::Skeleton& skeleton,
        const Engine::Animation::HitBoxNotifyData& hbData,
        const System::Math::Vector4& color,
        int segments)
    {
        const System::Math::Matrix4x4 basisWorld = hbData.AttachToBone
            ? entity.Animator.GetBoneWorldMatrix(skeleton, hbData.BoneName, entity.Transform.WorldMatrix)
            : entity.Transform.WorldMatrix;
        const DirectX::XMVECTOR offV = DirectX::XMVectorSet(hbData.LocalOffset.X, hbData.LocalOffset.Y, hbData.LocalOffset.Z, 1.0f);
        const System::Math::Vector3 ctr = System::Math::Vector3::FromXMVector(
            DirectX::XMVector3TransformCoord(offV, basisWorld.ToXMMatrix()));

        Engine::Animation::ActiveHitBoxVolume vol{};
        vol.Shape = hbData.Shape;
        vol.WorldCenter = ctr;
        vol.BoneWorldMatrix = basisWorld;
        vol.Radius = hbData.Radius;
        vol.CapsuleHalfHeight = hbData.CapsuleHalfHeight;
        vol.BoxHalfExtents = hbData.BoxHalfExtents;
        vol.FanAngleDegrees = hbData.FanAngleDegrees;
        vol.FanHeight = hbData.FanHeight;
        DebugDrawHitBoxVolume(DebugPass, vol, color, segments);
    }

    Engine::Scene::EntityId CharacterBase::SpawnCharacter(
        Engine::Scene::World& world,
        const CharacterArchetype& arch,
        const std::string& entityName,
        const System::Math::Vector3& position,
        Engine::f32 yawDegrees)
    {
        const auto id = world.CreateEntity(entityName);
        if (auto* rec = world.FindEntity(id))
        {
            rec->Transform.Position = position;
            rec->Transform.RotationEuler = { 0.0f, DirectX::XMConvertToRadians(yawDegrees), 0.0f };
            rec->Transform.Dirty = true;

            rec->MeshRenderer.Enabled = !arch.ModelAssetPath.empty();
            rec->MeshRenderer.MeshAssetPath = arch.ModelAssetPath;
            rec->MeshRenderer.CastShadow = !arch.ModelAssetPath.empty();

            rec->Animator.Enabled = !arch.ModelAssetPath.empty();
            rec->Animator.ActiveClipName = arch.Clips.Idle;

            rec->Combat.Enabled = true;
            rec->Combat.Team = arch.Team;
            rec->Combat.DisplayLabel = arch.DisplayName;
            rec->Combat.MaxHP = arch.MaxHP;
            rec->Combat.MaxStamina = arch.MaxStamina;
            rec->Combat.BaseAttackPower = arch.BaseAttackPower;
            rec->Combat.HurtBoxRadius = arch.HurtBoxRadius;
            rec->Combat.HurtBoxHeight = arch.HurtBoxHeight;
            rec->Combat.HitClipName = arch.Clips.Hit;
            rec->Combat.DiedClipName = arch.Clips.Died;
            rec->Combat.MaxPoise = arch.MaxPoise;
            rec->Combat.IsBoss = arch.IsBoss;
            rec->Combat.PartnerEntityName = arch.PartnerEntityName;
            rec->Combat.MaxShieldHP = arch.Shield.MaxShieldHP;
            rec->Combat.EnragedShieldMult = arch.Shield.EnragedShieldMult;
            rec->Combat.ShieldBrokenDuration = arch.Shield.FallenDurationSec;
            rec->Combat.ShieldBrokenDamageCap = arch.Shield.FallenDamageCap;
            rec->Combat.ExposeWeakPointOnRecovery = arch.Shield.ExposeWeakPointOnRecovery;
            rec->Combat.WeakPointRadius = arch.Shield.WeakPointRadius;
            rec->Combat.CubeDisintegrationOnDeath = arch.ParticleFormation.CubeDisintegrationOnDeath;
            rec->Combat.SpawnPosition = position;
            rec->Combat.HasRecordedSpawnPos = true;
            rec->Combat.ResetRuntimeState();

            if (arch.Team == Engine::Scene::CombatTeam::Enemy)
            {
                rec->EnemyAI.Enabled = true;
                rec->EnemyAI.CanAttack = true;
                rec->EnemyAI.UseNavMesh = !arch.Hover.HoverStationary;
                rec->EnemyAI.ActionSetId = arch.ActionSetId;
                rec->EnemyAI.AggroRange = arch.AI.AggroRange;
                rec->EnemyAI.AttackRange = arch.AI.AttackRange;
                rec->EnemyAI.MoveSpeed = arch.MoveSpeed;
                rec->EnemyAI.AttackCooldown = arch.AI.AttackCooldown;
                rec->EnemyAI.IdleClipName = arch.Clips.Idle;
                rec->EnemyAI.MoveClipName = !arch.Clips.Run.empty() ? arch.Clips.Run : arch.Clips.Walk;
                rec->EnemyAI.HitClipName = arch.Clips.Hit;
                rec->EnemyAI.DiedClipName = arch.Clips.Died;
                rec->EnemyAI.RoarClipName = arch.Clips.Roar;
                rec->EnemyAI.InitialRoarDuration = arch.InitialRoarDuration;
                rec->EnemyAI.EnrageRoarDuration = arch.EnrageRoarDuration;

                rec->EnemyAI.HoverStationary = arch.Hover.HoverStationary;
                rec->EnemyAI.HoverHeight = arch.Hover.HoverHeight;
                rec->EnemyAI.HoverBobAmplitude = arch.Hover.HoverBobAmplitude;
                rec->EnemyAI.HoverBobSpeed = arch.Hover.HoverBobSpeed;
                rec->EnemyAI.ParticleFormationEnabled = arch.ParticleFormation.Enabled;
                rec->EnemyAI.FormationParticleCount = arch.ParticleFormation.ParticleCount;
                rec->EnemyAI.FormationShellRadius = arch.ParticleFormation.ShellRadius;
                rec->EnemyAI.FormationRing1Radius = arch.ParticleFormation.Ring1Radius;
                rec->EnemyAI.FormationRing2Radius = arch.ParticleFormation.Ring2Radius;
                rec->EnemyAI.FormationRing3Radius = arch.ParticleFormation.Ring3Radius;
                rec->EnemyAI.FormationRibbonMaxRadius = arch.ParticleFormation.RibbonMaxRadius;
                rec->EnemyAI.FormationRibbonHeight = arch.ParticleFormation.RibbonHeight;
                rec->EnemyAI.FormationSatelliteRadius = arch.ParticleFormation.SatelliteRadius;
                rec->EnemyAI.FormationSatelliteHeight = arch.ParticleFormation.SatelliteHeight;
                rec->EnemyAI.FormationAttackAmbientRatio = arch.ParticleFormation.AttackAmbientRatio;
                rec->EnemyAI.FormationCoreScale = arch.ParticleFormation.CoreScale;
                rec->EnemyAI.ResetRuntimeState(0.8f);

                if (arch.Hover.HoverStationary)
                {
                    rec->Transform.Position.Y = position.Y + arch.Hover.HoverHeight;
                    rec->Transform.Dirty = true;
                }
            }
        }

        // Automatically spawn bone-attached weapon if defined in CharacterArchetype JSON
        if (!arch.WeaponModelPath.empty())
        {
            const std::string weaponName = entityName + "_Weapon";
            if (auto* existing = world.FindEntityByName(weaponName))
            {
                existing->MeshRenderer.Enabled = true;
                existing->MeshRenderer.MeshAssetPath = arch.WeaponModelPath;
                existing->Transform.AttachParentName = entityName;
                existing->Transform.AttachBoneName = arch.WeaponAttachBone;
                existing->Transform.UseDirectWorldMatrix = true;
            }
            else
            {
                const auto wid = world.CreateEntity(weaponName);
                if (auto* w = world.FindEntity(wid))
                {
                    w->Transform.Position = position;
                    w->Transform.AttachParentName = entityName;
                    w->Transform.AttachBoneName = arch.WeaponAttachBone;
                    w->Transform.UseDirectWorldMatrix = true;
                    w->MeshRenderer.Enabled = true;
                    w->MeshRenderer.MeshAssetPath = arch.WeaponModelPath;
                    w->MeshRenderer.CastShadow = true;
                }
            }
        }

        return id;
    }

    void CharacterBase::SyncAttachedEntities(
        Engine::Scene::World& world,
        Engine::Rendering::MeshLibrary& meshLibrary)
    {
        for (auto& entity : world.GetEntities())
        {
            if (!entity.Active || entity.Transform.AttachParentName.empty())
            {
                continue;
            }
            const auto* parent = world.FindEntityByName(entity.Transform.AttachParentName);
            if (!parent || !parent->Active)
            {
                entity.MeshRenderer.Enabled = false;
                continue;
            }

            const auto* parentMesh = parent->MeshRenderer.Enabled
                ? meshLibrary.GetOrLoad(parent->MeshRenderer.MeshAssetPath)
                : nullptr;
            if (parentMesh && parentMesh->GetSkeleton().HasBones() && parent->Animator.HasEvaluatedPose())
            {
                const Engine::i32 boneIdx = FindBoneIndexCaseInsensitive(
                    parentMesh->GetSkeleton(), entity.Transform.AttachBoneName);
                if (boneIdx >= 0 && static_cast<std::size_t>(boneIdx) < parent->Animator.GetBoneModelMatrices().size())
                {
                    const auto& boneModel = parent->Animator.GetBoneModelMatrices()[static_cast<std::size_t>(boneIdx)];
                    const DirectX::XMMATRIX worldMat = boneModel.ToXMMatrix() * parent->Transform.WorldMatrix.ToXMMatrix();
                    entity.Transform.WorldMatrix = System::Math::Matrix4x4::FromXMMatrix(worldMat);
                    entity.Transform.Position = {
                        entity.Transform.WorldMatrix.M._41,
                        entity.Transform.WorldMatrix.M._42,
                        entity.Transform.WorldMatrix.M._43
                    };
                    entity.Transform.UseDirectWorldMatrix = true;
                    entity.Transform.Dirty = false;
                    continue;
                }
            }

            entity.Transform.WorldMatrix = parent->Transform.WorldMatrix;
            entity.Transform.Position = parent->Transform.Position;
            entity.Transform.UseDirectWorldMatrix = true;
            entity.Transform.Dirty = false;
        }
    }

    void CharacterBase::SnapToGround(
        const Engine::Scene::World& world,
        Engine::Rendering::MeshLibrary& meshLibrary,
        Engine::Scene::EntityRecord& entity,
        Engine::f32 deltaTimeSec,
        Engine::f32 stepUpHeight,
        Engine::f32 maxDropHeight) noexcept
    {
        Engine::f32 groundY = entity.Transform.Position.Y;
        if (PhysicsCollisionSystem::SampleGroundHeight(
                world, meshLibrary, entity.Transform.Position, stepUpHeight, maxDropHeight, groundY))
        {
            const Engine::f32 blend = std::min(1.0f, deltaTimeSec * 22.0f);
            entity.Transform.Position.Y += (groundY - entity.Transform.Position.Y) * blend;
            entity.Transform.Dirty = true;
        }
    }

    bool CharacterBase::ComputeWeaponTrailPoints(
        const Engine::Scene::EntityRecord& character,
        const CharacterArchetype* archetype,
        Engine::Rendering::MeshLibrary& meshLibrary,
        System::Math::Vector3& outBaseWS,
        System::Math::Vector3& outTipWS,
        const System::Math::Vector3* overrideBaseOffset,
        const System::Math::Vector3* overrideTipOffset)
    {
        const auto* mesh = character.MeshRenderer.Enabled
            ? meshLibrary.GetOrLoad(character.MeshRenderer.MeshAssetPath)
            : nullptr;
        if (!mesh || !mesh->GetSkeleton().HasBones() || !character.Animator.HasEvaluatedPose())
        {
            return false;
        }

        const auto& skel = mesh->GetSkeleton();
        if (skel.FindBoneIndex("SwordBase") >= 0 && skel.FindBoneIndex("SwordTip") >= 0)
        {
            const auto baseMat = character.Animator.GetBoneWorldMatrix(skel, "SwordBase", character.Transform.WorldMatrix);
            const auto tipMat = character.Animator.GetBoneWorldMatrix(skel, "SwordTip", character.Transform.WorldMatrix);
            outBaseWS = { baseMat.M._41, baseMat.M._42, baseMat.M._43 };
            outTipWS = { tipMat.M._41, tipMat.M._42, tipMat.M._43 };
            return true;
        }

        const std::string boneName = archetype ? archetype->WeaponAttachBone : "hand_r";
        const Engine::i32 boneIdx = FindBoneIndexCaseInsensitive(skel, boneName);
        if (boneIdx < 0 || static_cast<std::size_t>(boneIdx) >= character.Animator.GetBoneModelMatrices().size())
        {
            return false;
        }

        const DirectX::XMMATRIX handWorld =
            character.Animator.GetBoneModelMatrices()[static_cast<std::size_t>(boneIdx)].ToXMMatrix() *
            character.Transform.WorldMatrix.ToXMMatrix();

        const auto baseOff = overrideBaseOffset
            ? *overrideBaseOffset
            : (archetype ? archetype->WeaponTrailBaseOffset : System::Math::Vector3{ -0.035f, 0.0f, 0.0f });
        const auto tipOff = overrideTipOffset
            ? *overrideTipOffset
            : (archetype ? archetype->WeaponTrailTipOffset : System::Math::Vector3{ -0.92f, -0.02f, 0.0f });
        outBaseWS = System::Math::Vector3::FromXMVector(
            DirectX::XMVector3TransformCoord(DirectX::XMVectorSet(baseOff.X, baseOff.Y, baseOff.Z, 1.0f), handWorld));
        outTipWS = System::Math::Vector3::FromXMVector(
            DirectX::XMVector3TransformCoord(DirectX::XMVectorSet(tipOff.X, tipOff.Y, tipOff.Z, 1.0f), handWorld));
        return true;
    }
} // namespace Game
