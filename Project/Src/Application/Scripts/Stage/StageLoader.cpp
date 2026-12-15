#include "Application/Scripts/Stage/StageDirector.h"
#include "System/Core/Logger.h"
#include "System/Serialization/JsonCodec.h"

#include <algorithm>
#include <cmath>

namespace Game
{
    namespace
    {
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
    } // namespace

    bool StageDirector::LoadStage(
        const std::filesystem::path& projectRoot,
        const std::filesystem::path& stageManifestRelPath,
        const CharacterLibrary& characterLibrary,
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera)
    {
        m_loaded = false;
        m_missions.clear();
        m_barriers.clear();
        m_energyWalls.clear();
        m_ambientVfxEmitters.clear();
        m_ambientArcEmitters.clear();
        m_flickerLights.clear();
        m_atmosphereTimeSec = 0.0f;
        m_ashSpawnTimerSec = 0.0f;
        m_totalStageEnemies = 0;
        m_defeatedStageEnemies = 0;
        m_bannerTimer = 0.0f;

        const auto manifestPath = stageManifestRelPath.is_absolute()
            ? stageManifestRelPath
            : (projectRoot / stageManifestRelPath);

        System::Serialization::JsonDocument manifestDoc;
        if (!manifestDoc.LoadFromFile(manifestPath))
        {
            ENGINE_LOG_WARN("StageDirector", "Stage manifest not found: " + manifestPath.string());
            return false;
        }

        m_stageId = manifestDoc.GetString("stageId", "Stage1");
        m_stageBGMKey = manifestDoc.GetString("bgmKey", "bgm_battle");
        const std::string envRel = manifestDoc.GetString("environmentFile", "");
        const std::string misRel = manifestDoc.GetString("missionsFile", "");
        const std::string playerCharId = manifestDoc.GetString("playerCharacter", "Player");
        const auto playerSpawn = ReadVec3(manifestDoc.Raw(), "playerSpawn", { 0.0f, 0.0f, -5.0f });
        const Engine::f32 playerYawDeg = manifestDoc.GetFloat("playerYawDeg", 0.0f);
        const auto camPos = ReadVec3(manifestDoc.Raw(), "cameraSpawnPos", { 0.0f, 3.6f, -11.5f });
        const auto camLook = ReadVec3(manifestDoc.Raw(), "cameraSpawnLook", { 0.0f, 1.3f, 2.0f });

        world.Clear();

        // 1. Load modular Environment JSON (lights, props, static colliders, barriers)
        if (!envRel.empty())
        {
            System::Serialization::JsonDocument envDoc;
            if (envDoc.LoadFromFile(projectRoot / envRel))
            {
                const auto& r = envDoc.Raw();
                auto& env = world.GetEnvironment();
                env.ClearColor = ReadVec4(r, "clearColor", env.ClearColor);
                env.AmbientSkyColor = ReadVec3(r, "ambientSky", env.AmbientSkyColor);
                env.AmbientGroundColor = ReadVec3(r, "ambientGround", env.AmbientGroundColor);

                if (r.HasMember("lights") && r["lights"].IsArray())
                {
                    for (const auto& lt : r["lights"].GetArray())
                    {
                        if (!lt.IsObject()) continue;
                        const std::string name = (lt.HasMember("name") && lt["name"].IsString()) ? lt["name"].GetString() : "StageLight";
                        const auto id = world.CreateEntity(name);
                        if (auto* rec = world.FindEntity(id))
                        {
                            rec->Transform.Position = ReadVec3(lt, "position", { 0.0f, 10.0f, 0.0f });
                            rec->Transform.RotationEuler = ReadVec3(lt, "rotation", { 0.0f, 0.0f, 0.0f });
                            rec->Transform.Dirty = true;
                            rec->DirectionalLight.Enabled = true;
                            rec->DirectionalLight.IsPointLight =
                                (lt.HasMember("type") && lt["type"].IsString() && std::string(lt["type"].GetString()) == "Point");
                            rec->DirectionalLight.Color = ReadVec3(lt, "color", { 1.0f, 0.95f, 0.9f });
                            rec->DirectionalLight.Intensity = (lt.HasMember("intensity") && lt["intensity"].IsNumber()) ? lt["intensity"].GetFloat() : 1.5f;
                            rec->DirectionalLight.Radius = (lt.HasMember("radius") && lt["radius"].IsNumber()) ? lt["radius"].GetFloat() : 24.0f;

                            if (rec->DirectionalLight.IsPointLight &&
                                (name.rfind("FireLight_", 0) == 0 || name.rfind("SparkLight_", 0) == 0))
                            {
                                StageFlickerLightRef fl{};
                                fl.EntityName = name;
                                fl.BaseIntensity = rec->DirectionalLight.Intensity;
                                fl.Phase = static_cast<Engine::f32>(m_flickerLights.size()) * 1.73f;
                                fl.IsSparkFlicker = (name.rfind("SparkLight_", 0) == 0);
                                m_flickerLights.push_back(std::move(fl));
                            }
                        }
                    }
                }

                if (r.HasMember("props") && r["props"].IsArray())
                {
                    for (const auto& pr : r["props"].GetArray())
                    {
                        if (!pr.IsObject()) continue;
                        const std::string name = (pr.HasMember("name") && pr["name"].IsString()) ? pr["name"].GetString() : "StageProp";
                        const auto id = world.CreateEntity(name);
                        if (auto* rec = world.FindEntity(id))
                        {
                            rec->Transform.Position = ReadVec3(pr, "position", { 0.0f, 0.0f, 0.0f });
                            rec->Transform.RotationEuler = ReadVec3(pr, "rotation", { 0.0f, 0.0f, 0.0f });
                            rec->Transform.Scale = ReadVec3(pr, "scale", { 1.0f, 1.0f, 1.0f });
                            rec->Transform.Dirty = true;
                            rec->MeshRenderer.Enabled = true;
                            rec->MeshRenderer.MeshAssetPath = (pr.HasMember("modelPath") && pr["modelPath"].IsString()) ? pr["modelPath"].GetString() : "";
                            rec->MeshRenderer.CastShadow = (pr.HasMember("castShadow") && pr["castShadow"].IsBool()) ? pr["castShadow"].GetBool() : false;
                            rec->MeshRenderer.MeshCollider = (pr.HasMember("meshCollider") && pr["meshCollider"].IsBool()) ? pr["meshCollider"].GetBool() : false;
                            rec->MeshRenderer.Roughness = (pr.HasMember("roughness") && pr["roughness"].IsNumber()) ? pr["roughness"].GetFloat() : 0.78f;
                            rec->MeshRenderer.Metallic = (pr.HasMember("metallic") && pr["metallic"].IsNumber()) ? pr["metallic"].GetFloat() : 0.08f;
                            rec->MeshRenderer.BaseColor = ReadVec4(pr, "baseColor", { 1.0f, 1.0f, 1.0f, 1.0f });
                            const Engine::f32 defaultWeathering = rec->MeshRenderer.MeshCollider ? 0.92f : 0.0f;
                            rec->MeshRenderer.SurfaceWeathering = (pr.HasMember("weathering") && pr["weathering"].IsNumber())
                                ? pr["weathering"].GetFloat()
                                : defaultWeathering;
                        }
                    }
                }

                if (r.HasMember("boxColliders") && r["boxColliders"].IsArray())
                {
                    for (const auto& bc : r["boxColliders"].GetArray())
                    {
                        if (!bc.IsObject()) continue;
                        const std::string name = (bc.HasMember("name") && bc["name"].IsString()) ? bc["name"].GetString() : "StageWall";
                        const auto pos = ReadVec3(bc, "position", { 0.0f, 0.0f, 0.0f });
                        const auto rot = ReadVec3(bc, "rotation", { 0.0f, 0.0f, 0.0f });
                        const auto scl = ReadVec3(bc, "scale", { 1.0f, 1.0f, 1.0f });
                        const auto half = ReadVec3(bc, "halfExtents", { 0.5f, 0.5f, 0.5f });
                        const bool visWall = (bc.HasMember("visibleEnergyWall") && bc["visibleEnergyWall"].IsBool())
                            ? bc["visibleEnergyWall"].GetBool()
                            : false;
                        const auto wallCol = ReadVec3(bc, "color", { 0.18f, 0.62f, 1.0f });

                        const auto id = world.CreateEntity(name);
                        if (auto* rec = world.FindEntity(id))
                        {
                            rec->Transform.Position = pos;
                            rec->Transform.RotationEuler = rot;
                            rec->Transform.Scale = scl;
                            rec->Transform.Dirty = true;
                            rec->BoxCollider.Enabled = true;
                            rec->BoxCollider.IsStatic = true;
                            rec->BoxCollider.BlockCamera = false;
                            rec->BoxCollider.CenterOffset = ReadVec3(bc, "centerOffset", { 0.0f, 0.0f, 0.0f });
                            rec->BoxCollider.HalfExtents = half;
                        }

                        if (visWall)
                        {
                            m_energyWalls.push_back({
                                name,
                                pos,
                                rot,
                                { half.X * std::abs(scl.X), half.Y * std::abs(scl.Y), half.Z * std::abs(scl.Z) },
                                wallCol
                            });
                        }
                    }
                }

                if (r.HasMember("barriers") && r["barriers"].IsArray())
                {
                    for (const auto& br : r["barriers"].GetArray())
                    {
                        if (!br.IsObject()) continue;
                        const std::string name = (br.HasMember("name") && br["name"].IsString()) ? br["name"].GetString() : "StageBarrier";
                        const std::string barrierId = (br.HasMember("barrierId") && br["barrierId"].IsString()) ? br["barrierId"].GetString() : name;
                        const bool initLocked = (br.HasMember("initialLocked") && br["initialLocked"].IsBool()) ? br["initialLocked"].GetBool() : false;
                        const auto pos = ReadVec3(br, "position", { 0.0f, 4.0f, 0.0f });
                        const auto rot = ReadVec3(br, "rotation", { 0.0f, 0.0f, 0.0f });
                        const auto sz = ReadVec3(br, "size", { 9.0f, 8.0f, 0.8f });
                        const auto col = ReadVec3(br, "color", { 1.0f, 0.35f, 0.14f });

                        const auto id = world.CreateEntity(name);
                        if (auto* rec = world.FindEntity(id))
                        {
                            rec->Transform.Position = pos;
                            rec->Transform.RotationEuler = rot;
                            rec->Transform.Scale = { std::max(0.2f, sz.X), std::max(0.2f, sz.Y), std::max(0.15f, sz.Z) };
                            rec->Transform.Dirty = true;

                            // Rendered as crisp holographic laser grid via DrawEnergyBarriers (no blinding solid cube!)
                            rec->MeshRenderer.Enabled = false;
                            rec->MeshRenderer.CastShadow = false;

                            rec->BoxCollider.Enabled = initLocked;
                            rec->BoxCollider.IsStatic = true;
                            rec->BoxCollider.BlockCamera = false;
                            rec->BoxCollider.HalfExtents = { 0.5f, 0.5f, 0.5f };

                            m_barriers.push_back({ barrierId, name, id, pos, rot, sz, col, initLocked });
                        }
                    }
                }

                if (r.HasMember("ambientVfx") && r["ambientVfx"].IsArray())
                {
                    Engine::u32 idx = 0;
                    for (const auto& av : r["ambientVfx"].GetArray())
                    {
                        if (!av.IsObject()) continue;
                        StageAmbientVfxEmitter em{};
                        em.Name = (av.HasMember("name") && av["name"].IsString()) ? av["name"].GetString() : "AmbientVfx";
                        em.VfxPath = (av.HasMember("vfxPath") && av["vfxPath"].IsString()) ? av["vfxPath"].GetString() : "";
                        em.Position = ReadVec3(av, "position", { 0.0f, 0.0f, 0.0f });
                        em.Direction = ReadVec3(av, "direction", { 0.0f, 1.0f, 0.0f });
                        em.IntervalSec = std::max(0.08f, (av.HasMember("intervalSec") && av["intervalSec"].IsNumber()) ? av["intervalSec"].GetFloat() : 0.45f);
                        em.ActiveRange = std::max(8.0f, (av.HasMember("activeRange") && av["activeRange"].IsNumber()) ? av["activeRange"].GetFloat() : 42.0f);
                        // Desynchronize emitter phases so fires/sparks never pulse in robotic lockstep
                        em.TimerSec = std::fmod(static_cast<Engine::f32>(idx) * 0.37f, em.IntervalSec);
                        if (!em.VfxPath.empty())
                        {
                            m_ambientVfxEmitters.push_back(std::move(em));
                        }
                        ++idx;
                    }
                }

                if (r.HasMember("ambientArcs") && r["ambientArcs"].IsArray())
                {
                    Engine::u32 idx = 0;
                    for (const auto& aa : r["ambientArcs"].GetArray())
                    {
                        if (!aa.IsObject()) continue;
                        StageAmbientArcEmitter arc{};
                        arc.Name = (aa.HasMember("name") && aa["name"].IsString()) ? aa["name"].GetString() : "AmbientArc";
                        arc.StartPos = ReadVec3(aa, "startPos", { 0.0f, 2.0f, 0.0f });
                        arc.EndPos = ReadVec3(aa, "endPos", { 1.0f, 2.5f, 0.0f });
                        arc.Color = ReadVec3(aa, "color", { 0.35f, 0.88f, 1.0f });
                        arc.HalfWidth = (aa.HasMember("halfWidth") && aa["halfWidth"].IsNumber()) ? aa["halfWidth"].GetFloat() : 0.16f;
                        arc.LifetimeSec = (aa.HasMember("lifetimeSec") && aa["lifetimeSec"].IsNumber()) ? aa["lifetimeSec"].GetFloat() : 0.18f;
                        arc.IntervalSec = std::max(0.35f, (aa.HasMember("intervalSec") && aa["intervalSec"].IsNumber()) ? aa["intervalSec"].GetFloat() : 2.2f);
                        arc.ActiveRange = std::max(10.0f, (aa.HasMember("activeRange") && aa["activeRange"].IsNumber()) ? aa["activeRange"].GetFloat() : 46.0f);
                        arc.TimerSec = std::fmod(static_cast<Engine::f32>(idx) * 0.71f, arc.IntervalSec);
                        m_ambientArcEmitters.push_back(std::move(arc));
                        ++idx;
                    }
                }
            }
        }

        // 2. Load modular Missions JSON (Area 1..4 triggers, barriers, wave spawns)
        if (!misRel.empty())
        {
            System::Serialization::JsonDocument misDoc;
            if (misDoc.LoadFromFile(projectRoot / misRel))
            {
                const auto& r = misDoc.Raw();
                if (r.HasMember("missions") && r["missions"].IsArray())
                {
                    for (const auto& mObj : r["missions"].GetArray())
                    {
                        if (!mObj.IsObject()) continue;
                        StageMissionDef def{};
                        if (mObj.HasMember("id") && mObj["id"].IsString()) def.Id = mObj["id"].GetString();
                        if (mObj.HasMember("areaIndex") && mObj["areaIndex"].IsInt()) def.AreaIndex = mObj["areaIndex"].GetInt();
                        if (mObj.HasMember("title") && mObj["title"].IsString()) def.Title = mObj["title"].GetString();
                        if (mObj.HasMember("description") && mObj["description"].IsString()) def.Description = mObj["description"].GetString();
                        if (mObj.HasMember("autoStart") && mObj["autoStart"].IsBool()) def.AutoStart = mObj["autoStart"].GetBool();
                        if (mObj.HasMember("bgmOverride") && mObj["bgmOverride"].IsString()) def.BGMOverride = mObj["bgmOverride"].GetString();
                        def.TriggerCenter = ReadVec3(mObj, "triggerCenter", { 0.0f, 0.0f, 0.0f });
                        def.TriggerHalfExtents = ReadVec3(mObj, "triggerHalfExtents", { 8.0f, 4.0f, 8.0f });

                        if (mObj.HasMember("lockBarriers") && mObj["lockBarriers"].IsArray())
                        {
                            for (const auto& b : mObj["lockBarriers"].GetArray())
                                if (b.IsString()) def.LockBarriers.push_back(b.GetString());
                        }
                        if (mObj.HasMember("unlockBarriersOnClear") && mObj["unlockBarriersOnClear"].IsArray())
                        {
                            for (const auto& b : mObj["unlockBarriersOnClear"].GetArray())
                                if (b.IsString()) def.UnlockBarriersOnClear.push_back(b.GetString());
                        }
                        if (mObj.HasMember("waves") && mObj["waves"].IsArray())
                        {
                            for (const auto& wObj : mObj["waves"].GetArray())
                            {
                                if (!wObj.IsObject()) continue;
                                StageWaveSpawn sp{};
                                if (wObj.HasMember("characterId") && wObj["characterId"].IsString()) sp.CharacterId = wObj["characterId"].GetString();
                                if (wObj.HasMember("name") && wObj["name"].IsString()) sp.EntityName = wObj["name"].GetString();
                                sp.Position = ReadVec3(wObj, "position", { 0.0f, 0.0f, 0.0f });
                                if (wObj.HasMember("yawDeg") && wObj["yawDeg"].IsNumber()) sp.YawDeg = wObj["yawDeg"].GetFloat();
                                def.Waves.push_back(std::move(sp));
                                ++m_totalStageEnemies;
                            }
                        }
                        m_missions.push_back(std::move(def));
                    }
                }
            }
        }

        // 3. Spawn Player via CharacterBase (with Sword.gltf auto-attached to hand_r!)
        if (const auto* playerArch = characterLibrary.FindById(playerCharId))
        {
            CharacterBase::SpawnCharacter(world, *playerArch, "PlayerCharacter", playerSpawn, playerYawDeg);
        }

        // Spawn Area 1 preview enemy in Edit Mode so user can immediately see & inspect it
        for (const auto& m : m_missions)
        {
            if (m.AutoStart)
            {
                for (const auto& w : m.Waves)
                {
                    if (const auto* enemyArch = characterLibrary.FindById(w.CharacterId))
                    {
                        CharacterBase::SpawnCharacter(world, *enemyArch, w.EntityName, w.Position, w.YawDeg);
                    }
                }
            }
        }

        camera.LookAt(camPos, camLook);
        world.UpdateTransforms();
        m_loaded = true;
        ENGINE_LOG_INFO("StageDirector", "Loaded modular stage '" + m_stageId + "' (" +
            std::to_string(m_missions.size()) + " areas, " + std::to_string(m_barriers.size()) + " barriers, " +
            std::to_string(m_totalStageEnemies) + " total enemies).");
        return true;
    }

    bool StageDirector::TeleportPlayerToArea(
        Engine::i32 areaIndex,
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera)
    {
        if (!m_loaded) return false;
        auto* player = world.FindEntityByName("PlayerCharacter");
        if (!player) return false;

        System::Math::Vector3 dst{ 0.0f, 0.0f, -5.0f };
        switch (areaIndex)
        {
        case 1: dst = { 0.0f, 0.0f, -5.0f }; break;
        case 2: dst = { 0.0f, 3.25f, 24.0f }; break;
        case 3: dst = { 35.0f, 6.55f, 52.0f }; break;
        case 4: dst = { 8.5f, 8.20f, 79.0f }; break;
        default: return false;
        }

        player->Transform.Position = dst;
        player->Transform.RotationEuler = { 0.0f, 0.0f, 0.0f };
        player->Transform.Dirty = true;
        world.UpdateTransforms();

        // If warping past Area 1, complete Tutorial & release Area1 dummy immortality
        if (areaIndex >= 2 && IsTutorialActive())
        {
            m_tutorialStep = TutorialStep::Completed;
            RefreshTutorialTexts();
            if (auto* tutEnemy = world.FindEntityByName("Area1_Tutorial_Monster"))
            {
                tutEnemy->Combat.MinHP = 0.0f;
            }
        }

        camera.LookAt({ dst.X, dst.Y + 3.4f, dst.Z - 6.5f }, { dst.X, dst.Y + 1.3f, dst.Z + 3.0f });
        ShowBanner("DEBUG WARP : AREA " + std::to_string(areaIndex), "エリア " + std::to_string(areaIndex) + " へ移動しました (F1-F4)", 2.2f);
        ENGINE_LOG_INFO("StageDirector", "Teleported player to Area " + std::to_string(areaIndex));
        return true;
    }

    std::vector<std::string> StageDirector::CollectStageModelPaths(
        const Engine::Scene::World& world,
        const CharacterLibrary& characterLibrary) const
    {
        std::vector<std::string> paths;
        for (const auto& e : world.GetEntities())
        {
            if (e.Active && e.MeshRenderer.Enabled && !e.MeshRenderer.MeshAssetPath.empty())
            {
                paths.push_back(e.MeshRenderer.MeshAssetPath);
            }
        }
        for (const auto& arch : characterLibrary.GetAll())
        {
            if (!arch.ModelAssetPath.empty()) paths.push_back(arch.ModelAssetPath);
            if (!arch.WeaponModelPath.empty()) paths.push_back(arch.WeaponModelPath);
        }
        for (const auto& m : m_missions)
        {
            for (const auto& w : m.Waves)
            {
                if (const auto* arch = characterLibrary.FindById(w.CharacterId))
                {
                    if (!arch->ModelAssetPath.empty()) paths.push_back(arch->ModelAssetPath);
                    if (!arch->WeaponModelPath.empty()) paths.push_back(arch->WeaponModelPath);
                }
            }
        }
        return paths;
    }
} // namespace Game