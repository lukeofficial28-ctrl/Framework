#include "Engine/Scene/SceneSerializer.h"
#include "System/Core/Logger.h"
#include "System/Serialization/JsonCodec.h"

#include <DirectXMath.h>

namespace Engine::Serialization
{
    namespace
    {
        rapidjson::Value MakeVec3Array(const System::Math::Vector3& v, rapidjson::Document::AllocatorType& alloc)
        {
            rapidjson::Value arr(rapidjson::kArrayType);
            arr.PushBack(v.X, alloc).PushBack(v.Y, alloc).PushBack(v.Z, alloc);
            return arr;
        }

        rapidjson::Value MakeVec4Array(const System::Math::Vector4& v, rapidjson::Document::AllocatorType& alloc)
        {
            rapidjson::Value arr(rapidjson::kArrayType);
            arr.PushBack(v.X, alloc).PushBack(v.Y, alloc).PushBack(v.Z, alloc).PushBack(v.W, alloc);
            return arr;
        }

        System::Math::Vector3 ReadVec3Array(const rapidjson::Value& obj, const char* key, const System::Math::Vector3& fallback)
        {
            if (obj.HasMember(key) && obj[key].IsArray() && obj[key].Size() >= 3)
            {
                const auto& a = obj[key];
                return { a[0].GetFloat(), a[1].GetFloat(), a[2].GetFloat() };
            }
            return fallback;
        }

        System::Math::Vector4 ReadVec4Array(const rapidjson::Value& obj, const char* key, const System::Math::Vector4& fallback)
        {
            if (obj.HasMember(key) && obj[key].IsArray() && obj[key].Size() >= 4)
            {
                const auto& a = obj[key];
                return { a[0].GetFloat(), a[1].GetFloat(), a[2].GetFloat(), a[3].GetFloat() };
            }
            return fallback;
        }
    } // namespace

    bool SceneSerializer::SaveScene(
        const std::filesystem::path& path,
        const Scene::World& world,
        const Rendering::SceneCamera& editorCamera)
    {
        System::Serialization::JsonDocument doc;
        auto& root = doc.Raw();
        auto& alloc = root.GetAllocator();

        root.AddMember("schemaVersion", 1, alloc);

        // Environment settings
        {
            const auto& env = world.GetEnvironment();
            rapidjson::Value envObj(rapidjson::kObjectType);
            envObj.AddMember("ambientSkyColor", MakeVec3Array(env.AmbientSkyColor, alloc), alloc);
            envObj.AddMember("ambientGroundColor", MakeVec3Array(env.AmbientGroundColor, alloc), alloc);
            envObj.AddMember("clearColor", MakeVec4Array(env.ClearColor, alloc), alloc);
            root.AddMember("environment", envObj, alloc);
        }

        // Editor Camera state
        {
            rapidjson::Value camObj(rapidjson::kObjectType);
            camObj.AddMember("position", MakeVec3Array(editorCamera.Position, alloc), alloc);
            camObj.AddMember("yawDeg", DirectX::XMConvertToDegrees(editorCamera.YawRadians), alloc);
            camObj.AddMember("pitchDeg", DirectX::XMConvertToDegrees(editorCamera.PitchRadians), alloc);
            camObj.AddMember("fovDeg", editorCamera.FOVDegrees, alloc);
            camObj.AddMember("moveSpeed", editorCamera.MoveSpeed, alloc);
            root.AddMember("editorCamera", camObj, alloc);
        }

        // Entities
        rapidjson::Value entitiesArr(rapidjson::kArrayType);
        for (const auto& entity : world.GetEntities())
        {
            if (!entity.Active)
            {
                continue;
            }

            rapidjson::Value eObj(rapidjson::kObjectType);
            eObj.AddMember("name", rapidjson::Value(entity.Name, alloc), alloc);

            // Transform
            {
                rapidjson::Value tObj(rapidjson::kObjectType);
                const System::Math::Vector3 rotDeg{
                    DirectX::XMConvertToDegrees(entity.Transform.RotationEuler.X),
                    DirectX::XMConvertToDegrees(entity.Transform.RotationEuler.Y),
                    DirectX::XMConvertToDegrees(entity.Transform.RotationEuler.Z)
                };
                tObj.AddMember("position", MakeVec3Array(entity.Transform.Position, alloc), alloc);
                tObj.AddMember("rotationDeg", MakeVec3Array(rotDeg, alloc), alloc);
                tObj.AddMember("scale", MakeVec3Array(entity.Transform.Scale, alloc), alloc);
                eObj.AddMember("transform", tObj, alloc);
            }

            // MeshRenderer
            if (entity.MeshRenderer.Enabled)
            {
                rapidjson::Value mObj(rapidjson::kObjectType);
                mObj.AddMember("enabled", true, alloc);
                mObj.AddMember("meshAssetPath", rapidjson::Value(entity.MeshRenderer.MeshAssetPath, alloc), alloc);
                mObj.AddMember("baseColor", MakeVec4Array(entity.MeshRenderer.BaseColor, alloc), alloc);
                if (entity.MeshRenderer.EmissiveColor.X > 0.001f ||
                    entity.MeshRenderer.EmissiveColor.Y > 0.001f ||
                    entity.MeshRenderer.EmissiveColor.Z > 0.001f)
                {
                    mObj.AddMember("emissiveColor", MakeVec3Array(entity.MeshRenderer.EmissiveColor, alloc), alloc);
                }
                mObj.AddMember("metallic", entity.MeshRenderer.Metallic, alloc);
                mObj.AddMember("roughness", entity.MeshRenderer.Roughness, alloc);
                eObj.AddMember("meshRenderer", mObj, alloc);
            }

            // DirectionalLight
            if (entity.DirectionalLight.Enabled)
            {
                rapidjson::Value lObj(rapidjson::kObjectType);
                lObj.AddMember("enabled", true, alloc);
                lObj.AddMember("color", MakeVec3Array(entity.DirectionalLight.Color, alloc), alloc);
                lObj.AddMember("intensity", entity.DirectionalLight.Intensity, alloc);
                eObj.AddMember("directionalLight", lObj, alloc);
            }

            // Camera
            if (entity.Camera.Enabled)
            {
                rapidjson::Value cObj(rapidjson::kObjectType);
                cObj.AddMember("enabled", true, alloc);
                cObj.AddMember("fovDegrees", entity.Camera.FOVDegrees, alloc);
                cObj.AddMember("nearZ", entity.Camera.NearZ, alloc);
                cObj.AddMember("farZ", entity.Camera.FarZ, alloc);
                eObj.AddMember("camera", cObj, alloc);
            }

            // Animator
            if (entity.Animator.Enabled)
            {
                rapidjson::Value aObj(rapidjson::kObjectType);
                aObj.AddMember("enabled", true, alloc);
                aObj.AddMember("activeClipName", rapidjson::Value(entity.Animator.ActiveClipName, alloc), alloc);
                aObj.AddMember("looping", entity.Animator.Looping, alloc);
                eObj.AddMember("animator", aObj, alloc);
            }

            // Combat
            if (entity.Combat.Enabled)
            {
                rapidjson::Value cbObj(rapidjson::kObjectType);
                cbObj.AddMember("enabled", true, alloc);
                const char* teamStr = (entity.Combat.Team == Scene::CombatTeam::Player) ? "Player"
                    : ((entity.Combat.Team == Scene::CombatTeam::Enemy) ? "Enemy" : "Neutral");
                cbObj.AddMember("team", rapidjson::Value(teamStr, alloc), alloc);
                cbObj.AddMember("maxHP", entity.Combat.MaxHP, alloc);
                cbObj.AddMember("baseAttackPower", entity.Combat.BaseAttackPower, alloc);
                cbObj.AddMember("hurtBoxRadius", entity.Combat.HurtBoxRadius, alloc);
                cbObj.AddMember("hurtBoxHeight", entity.Combat.HurtBoxHeight, alloc);
                eObj.AddMember("combat", cbObj, alloc);
            }

            // EnemyAI
            if (entity.EnemyAI.Enabled)
            {
                rapidjson::Value aiObj(rapidjson::kObjectType);
                aiObj.AddMember("enabled", true, alloc);
                aiObj.AddMember("canAttack", entity.EnemyAI.CanAttack, alloc);
                aiObj.AddMember("aggroRange", entity.EnemyAI.AggroRange, alloc);
                aiObj.AddMember("attackRange", entity.EnemyAI.AttackRange, alloc);
                aiObj.AddMember("moveSpeed", entity.EnemyAI.MoveSpeed, alloc);
                aiObj.AddMember("attackCooldown", entity.EnemyAI.AttackCooldown, alloc);
                eObj.AddMember("enemyAI", aiObj, alloc);
            }

            // BoxCollider
            if (entity.BoxCollider.Enabled)
            {
                rapidjson::Value colObj(rapidjson::kObjectType);
                colObj.AddMember("enabled", true, alloc);
                colObj.AddMember("centerOffset", MakeVec3Array(entity.BoxCollider.CenterOffset, alloc), alloc);
                colObj.AddMember("halfExtents", MakeVec3Array(entity.BoxCollider.HalfExtents, alloc), alloc);
                colObj.AddMember("isStatic", entity.BoxCollider.IsStatic, alloc);
                colObj.AddMember("blockCamera", entity.BoxCollider.BlockCamera, alloc);
                eObj.AddMember("boxCollider", colObj, alloc);
            }

            entitiesArr.PushBack(eObj, alloc);
        }

        root.AddMember("entities", entitiesArr, alloc);

        if (!doc.SaveToFile(path, true))
        {
            return false;
        }

        ENGINE_LOG_INFO("SceneSerializer", "Saved scene to: " + path.string());
        return true;
    }

    bool SceneSerializer::LoadScene(
        const std::filesystem::path& path,
        Scene::World& outWorld,
        Rendering::SceneCamera& outEditorCamera)
    {
        System::Serialization::JsonDocument doc;
        if (!doc.LoadFromFile(path))
        {
            return false;
        }

        const auto& root = doc.Raw();
        outWorld.Clear();

        if (root.HasMember("environment") && root["environment"].IsObject())
        {
            const auto& envObj = root["environment"];
            auto& env = outWorld.GetEnvironment();
            env.AmbientSkyColor = ReadVec3Array(envObj, "ambientSkyColor", env.AmbientSkyColor);
            env.AmbientGroundColor = ReadVec3Array(envObj, "ambientGroundColor", env.AmbientGroundColor);
            env.ClearColor = ReadVec4Array(envObj, "clearColor", env.ClearColor);
        }

        if (root.HasMember("editorCamera") && root["editorCamera"].IsObject())
        {
            const auto& camObj = root["editorCamera"];
            outEditorCamera.Position = ReadVec3Array(camObj, "position", outEditorCamera.Position);
            if (camObj.HasMember("yawDeg") && camObj["yawDeg"].IsNumber())
            {
                outEditorCamera.YawRadians = DirectX::XMConvertToRadians(camObj["yawDeg"].GetFloat());
            }
            if (camObj.HasMember("pitchDeg") && camObj["pitchDeg"].IsNumber())
            {
                outEditorCamera.PitchRadians = DirectX::XMConvertToRadians(camObj["pitchDeg"].GetFloat());
            }
            if (camObj.HasMember("fovDeg") && camObj["fovDeg"].IsNumber())
            {
                outEditorCamera.FOVDegrees = camObj["fovDeg"].GetFloat();
            }
            if (camObj.HasMember("moveSpeed") && camObj["moveSpeed"].IsNumber())
            {
                outEditorCamera.MoveSpeed = camObj["moveSpeed"].GetFloat();
            }
        }

        u32 loadedCount = 0;
        if (root.HasMember("entities") && root["entities"].IsArray())
        {
            for (const auto& eObj : root["entities"].GetArray())
            {
                if (!eObj.IsObject())
                {
                    continue;
                }

                const std::string name = (eObj.HasMember("name") && eObj["name"].IsString())
                    ? eObj["name"].GetString()
                    : ("Entity_" + std::to_string(loadedCount));

                const auto id = outWorld.CreateEntity(name);
                auto* rec = outWorld.FindEntity(id);
                if (!rec)
                {
                    continue;
                }

                if (eObj.HasMember("transform") && eObj["transform"].IsObject())
                {
                    const auto& tObj = eObj["transform"];
                    rec->Transform.Position = ReadVec3Array(tObj, "position", rec->Transform.Position);
                    const System::Math::Vector3 rotDeg = ReadVec3Array(tObj, "rotationDeg", { 0.0f, 0.0f, 0.0f });
                    rec->Transform.RotationEuler = {
                        DirectX::XMConvertToRadians(rotDeg.X),
                        DirectX::XMConvertToRadians(rotDeg.Y),
                        DirectX::XMConvertToRadians(rotDeg.Z)
                    };
                    rec->Transform.Scale = ReadVec3Array(tObj, "scale", rec->Transform.Scale);
                    rec->Transform.Dirty = true;
                }

                if (eObj.HasMember("meshRenderer") && eObj["meshRenderer"].IsObject())
                {
                    const auto& mObj = eObj["meshRenderer"];
                    rec->MeshRenderer.Enabled = mObj.HasMember("enabled") ? mObj["enabled"].GetBool() : true;
                    if (mObj.HasMember("meshAssetPath") && mObj["meshAssetPath"].IsString())
                    {
                        rec->MeshRenderer.MeshAssetPath = mObj["meshAssetPath"].GetString();
                    }
                    rec->MeshRenderer.BaseColor = ReadVec4Array(mObj, "baseColor", rec->MeshRenderer.BaseColor);
                    rec->MeshRenderer.EmissiveColor = ReadVec3Array(mObj, "emissiveColor", rec->MeshRenderer.EmissiveColor);
                    if (mObj.HasMember("metallic") && mObj["metallic"].IsNumber())
                    {
                        rec->MeshRenderer.Metallic = mObj["metallic"].GetFloat();
                    }
                    if (mObj.HasMember("roughness") && mObj["roughness"].IsNumber())
                    {
                        rec->MeshRenderer.Roughness = mObj["roughness"].GetFloat();
                    }
                }

                if (eObj.HasMember("directionalLight") && eObj["directionalLight"].IsObject())
                {
                    const auto& lObj = eObj["directionalLight"];
                    rec->DirectionalLight.Enabled = lObj.HasMember("enabled") ? lObj["enabled"].GetBool() : true;
                    rec->DirectionalLight.Color = ReadVec3Array(lObj, "color", rec->DirectionalLight.Color);
                    if (lObj.HasMember("intensity") && lObj["intensity"].IsNumber())
                    {
                        rec->DirectionalLight.Intensity = lObj["intensity"].GetFloat();
                    }
                }

                if (eObj.HasMember("camera") && eObj["camera"].IsObject())
                {
                    const auto& cObj = eObj["camera"];
                    rec->Camera.Enabled = cObj.HasMember("enabled") ? cObj["enabled"].GetBool() : true;
                    if (cObj.HasMember("fovDegrees") && cObj["fovDegrees"].IsNumber())
                    {
                        rec->Camera.FOVDegrees = cObj["fovDegrees"].GetFloat();
                    }
                    if (cObj.HasMember("nearZ") && cObj["nearZ"].IsNumber())
                    {
                        rec->Camera.NearZ = cObj["nearZ"].GetFloat();
                    }
                    if (cObj.HasMember("farZ") && cObj["farZ"].IsNumber())
                    {
                        rec->Camera.FarZ = cObj["farZ"].GetFloat();
                    }
                }

                if (eObj.HasMember("animator") && eObj["animator"].IsObject())
                {
                    const auto& aObj = eObj["animator"];
                    rec->Animator.Enabled = aObj.HasMember("enabled") ? aObj["enabled"].GetBool() : true;
                    if (aObj.HasMember("activeClipName") && aObj["activeClipName"].IsString())
                    {
                        rec->Animator.ActiveClipName = aObj["activeClipName"].GetString();
                    }
                    if (aObj.HasMember("looping") && aObj["looping"].IsBool())
                    {
                        rec->Animator.Looping = aObj["looping"].GetBool();
                    }
                }

                if (eObj.HasMember("combat") && eObj["combat"].IsObject())
                {
                    const auto& cbObj = eObj["combat"];
                    rec->Combat.Enabled = cbObj.HasMember("enabled") ? cbObj["enabled"].GetBool() : true;
                    if (cbObj.HasMember("team") && cbObj["team"].IsString())
                    {
                        const std::string t = cbObj["team"].GetString();
                        if (t == "Player")     rec->Combat.Team = Scene::CombatTeam::Player;
                        else if (t == "Enemy") rec->Combat.Team = Scene::CombatTeam::Enemy;
                        else                   rec->Combat.Team = Scene::CombatTeam::Neutral;
                    }
                    if (cbObj.HasMember("maxHP") && cbObj["maxHP"].IsNumber())
                    {
                        rec->Combat.MaxHP = cbObj["maxHP"].GetFloat();
                        rec->Combat.CurrentHP = rec->Combat.MaxHP;
                    }
                    if (cbObj.HasMember("baseAttackPower") && cbObj["baseAttackPower"].IsNumber())
                    {
                        rec->Combat.BaseAttackPower = cbObj["baseAttackPower"].GetFloat();
                    }
                    if (cbObj.HasMember("hurtBoxRadius") && cbObj["hurtBoxRadius"].IsNumber())
                    {
                        rec->Combat.HurtBoxRadius = cbObj["hurtBoxRadius"].GetFloat();
                    }
                    if (cbObj.HasMember("hurtBoxHeight") && cbObj["hurtBoxHeight"].IsNumber())
                    {
                        rec->Combat.HurtBoxHeight = cbObj["hurtBoxHeight"].GetFloat();
                    }
                }

                if (eObj.HasMember("enemyAI") && eObj["enemyAI"].IsObject())
                {
                    const auto& aiObj = eObj["enemyAI"];
                    rec->EnemyAI.Enabled = aiObj.HasMember("enabled") ? aiObj["enabled"].GetBool() : true;
                    if (aiObj.HasMember("canAttack") && aiObj["canAttack"].IsBool())
                    {
                        rec->EnemyAI.CanAttack = aiObj["canAttack"].GetBool();
                    }
                    if (aiObj.HasMember("aggroRange") && aiObj["aggroRange"].IsNumber())
                    {
                        rec->EnemyAI.AggroRange = aiObj["aggroRange"].GetFloat();
                    }
                    if (aiObj.HasMember("attackRange") && aiObj["attackRange"].IsNumber())
                    {
                        rec->EnemyAI.AttackRange = aiObj["attackRange"].GetFloat();
                    }
                    if (aiObj.HasMember("moveSpeed") && aiObj["moveSpeed"].IsNumber())
                    {
                        rec->EnemyAI.MoveSpeed = aiObj["moveSpeed"].GetFloat();
                    }
                    if (aiObj.HasMember("attackCooldown") && aiObj["attackCooldown"].IsNumber())
                    {
                        rec->EnemyAI.AttackCooldown = aiObj["attackCooldown"].GetFloat();
                    }
                }

                if (eObj.HasMember("boxCollider") && eObj["boxCollider"].IsObject())
                {
                    const auto& colObj = eObj["boxCollider"];
                    rec->BoxCollider.Enabled = colObj.HasMember("enabled") ? colObj["enabled"].GetBool() : true;
                    rec->BoxCollider.CenterOffset = ReadVec3Array(colObj, "centerOffset", rec->BoxCollider.CenterOffset);
                    rec->BoxCollider.HalfExtents = ReadVec3Array(colObj, "halfExtents", rec->BoxCollider.HalfExtents);
                    if (colObj.HasMember("isStatic") && colObj["isStatic"].IsBool())
                    {
                        rec->BoxCollider.IsStatic = colObj["isStatic"].GetBool();
                    }
                    if (colObj.HasMember("blockCamera") && colObj["blockCamera"].IsBool())
                    {
                        rec->BoxCollider.BlockCamera = colObj["blockCamera"].GetBool();
                    }
                }

                ++loadedCount;
            }
        }

        outWorld.UpdateTransforms();
        ENGINE_LOG_INFO("SceneSerializer", "Loaded scene from: " + path.string() + " (" + std::to_string(loadedCount) + " entities)");
        return true;
    }
} // namespace Engine::Serialization
