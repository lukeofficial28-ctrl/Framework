#include "Editor/Panels/InspectorPanel.h"

#if WITH_EDITOR

#include "Editor/EditorWindowIds.h"

#include <DirectXMath.h>
#include <imgui.h>
#include <cmath>
#include <cstdio>

namespace Editor
{
    namespace
    {
        constexpr const char* kBuiltInPrimitives[] =
        {
            "Primitive:Humanoid",
            "Primitive:EnemyHumanoid",
            "Primitive:Capsule",
            "Primitive:Cube",
            "Primitive:Sphere",
            "Primitive:Plane"
        };
    } // namespace

    void InspectorWindow::DrawSelectedColliderDebug(
        Engine::Scene::EntityId selectedEntityId,
        const Engine::Scene::World& world,
        Engine::Rendering::DebugPass& DebugPass)
    {
        const auto* sel = world.FindEntity(selectedEntityId);
        if (!sel || !sel->Active || !sel->BoxCollider.Enabled)
        {
            return;
        }

        const auto& d = sel->BoxCollider;
        const System::Math::Vector3 he{
            std::abs(sel->Transform.Scale.X) * d.HalfExtents.X,
            std::abs(sel->Transform.Scale.Y) * d.HalfExtents.Y,
            std::abs(sel->Transform.Scale.Z) * d.HalfExtents.Z
        };
        const DirectX::XMMATRIX rot =
            DirectX::XMMatrixRotationX(sel->Transform.RotationEuler.X) *
            DirectX::XMMatrixRotationY(sel->Transform.RotationEuler.Y) *
            DirectX::XMMatrixRotationZ(sel->Transform.RotationEuler.Z);
        const auto toWorld = [&](float lx, float ly, float lz) -> System::Math::Vector3
        {
            const DirectX::XMVECTOR v = DirectX::XMVector3TransformNormal(
                DirectX::XMVectorSet(
                    lx + d.CenterOffset.X * sel->Transform.Scale.X,
                    ly + d.CenterOffset.Y * sel->Transform.Scale.Y,
                    lz + d.CenterOffset.Z * sel->Transform.Scale.Z,
                    0.0f),
                rot);
            const auto p = System::Math::Vector3::FromXMVector(v);
            return { sel->Transform.Position.X + p.X, sel->Transform.Position.Y + p.Y, sel->Transform.Position.Z + p.Z };
        };
        const System::Math::Vector3 c[8] = {
            toWorld(-he.X, -he.Y, -he.Z), toWorld( he.X, -he.Y, -he.Z),
            toWorld( he.X, -he.Y,  he.Z), toWorld(-he.X, -he.Y,  he.Z),
            toWorld(-he.X,  he.Y, -he.Z), toWorld( he.X,  he.Y, -he.Z),
            toWorld( he.X,  he.Y,  he.Z), toWorld(-he.X,  he.Y,  he.Z)
        };
        const System::Math::Vector4 col{ 0.25f, 0.95f, 0.45f, 0.9f };
        for (int i = 0; i < 4; ++i)
        {
            DebugPass.DrawLine(c[i], c[(i + 1) % 4], col, true);
            DebugPass.DrawLine(c[i + 4], c[((i + 1) % 4) + 4], col, true);
            DebugPass.DrawLine(c[i], c[i + 4], col, true);
        }
    }

    void InspectorWindow::Draw(
        bool isPlayMode,
        Engine::Scene::EntityId& inOutSelectedEntity,
        int& inOutGizmoOperation,
        int& inOutGizmoMode,
        char* meshPathBuffer,
        std::size_t meshPathBufferSize,
        const std::vector<std::string>& discoveredArtModels,
        TimelineWindow& timelineWindow,
        System::RHI::GraphicsDevice& graphicsDevice,
        Engine::Rendering::RenderPipeline& renderPipeline,
        Engine::Rendering::SceneCamera& sceneCamera,
        Engine::Scene::World& world,
        const Engine::Serialization::MasterDataManager& masterData,
        const std::function<void()>& masterDataReloadCallback)
    {
        if (!ImGui::Begin(WinId::Inspector))
        {
            ImGui::End();
            return;
        }

        // Resolve skeleton for Timeline Notify bone selector
        const Engine::Animation::Skeleton* notifySkeleton = nullptr;
        auto resolveSkeleton = [&](const Engine::Scene::EntityRecord* ent) -> const Engine::Animation::Skeleton*
        {
            if (!ent || !ent->MeshRenderer.Enabled) return nullptr;
            if (const auto* mesh = renderPipeline.GetMeshLibrary().GetOrLoad(ent->MeshRenderer.MeshAssetPath))
            {
                if (mesh->GetSkeleton().HasBones()) return &mesh->GetSkeleton();
            }
            return nullptr;
        };
        if (inOutSelectedEntity.IsValid())
        {
            notifySkeleton = resolveSkeleton(world.FindEntity(inOutSelectedEntity));
        }
        if (!notifySkeleton)
        {
            notifySkeleton = resolveSkeleton(world.FindEntityByName("PlayerCharacter"));
        }
        timelineWindow.DrawSelectedNotifyInspector(notifySkeleton);

        ImGui::Separator();

        if (auto* selected = world.FindEntity(inOutSelectedEntity))
        {
            ImGui::TextColored(ImVec4(0.45f, 0.85f, 1.0f, 1.0f), "選択中: %s", selected->Name.c_str());
            if (!isPlayMode)
            {
                ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.22f, 0.22f, 1.0f));
                if (ImGui::SmallButton("削除"))
                {
                    world.DestroyEntity(selected->Id);
                    inOutSelectedEntity = {};
                    ImGui::PopStyleColor();
                    ImGui::End();
                    return;
                }
                ImGui::PopStyleColor();
            }

            if (ImGui::CollapsingHeader("トランスフォーム (位置・回転・拡大縮小)", ImGuiTreeNodeFlags_DefaultOpen))
            {
                bool dirty = false;
                dirty |= ImGui::DragFloat3("位置 (Position)", &selected->Transform.Position.X, 0.05f);

                float rotDeg[3] =
                {
                    DirectX::XMConvertToDegrees(selected->Transform.RotationEuler.X),
                    DirectX::XMConvertToDegrees(selected->Transform.RotationEuler.Y),
                    DirectX::XMConvertToDegrees(selected->Transform.RotationEuler.Z)
                };
                if (ImGui::DragFloat3("回転 (度)", rotDeg, 0.5f))
                {
                    selected->Transform.RotationEuler.X = DirectX::XMConvertToRadians(rotDeg[0]);
                    selected->Transform.RotationEuler.Y = DirectX::XMConvertToRadians(rotDeg[1]);
                    selected->Transform.RotationEuler.Z = DirectX::XMConvertToRadians(rotDeg[2]);
                    dirty = true;
                }

                dirty |= ImGui::DragFloat3("スケール (Scale)", &selected->Transform.Scale.X, 0.05f, 0.01f, 100.0f);
                if (dirty)
                {
                    selected->Transform.Dirty = true;
                }

                ImGui::Separator();
                ImGui::TextDisabled("ギズモ操作 (キー 1 / 2 / 3):");
                ImGui::RadioButton("移動", &inOutGizmoOperation, 0);
                ImGui::SameLine();
                ImGui::RadioButton("回転", &inOutGizmoOperation, 1);
                ImGui::SameLine();
                ImGui::RadioButton("拡縮", &inOutGizmoOperation, 2);

                ImGui::RadioButton("ローカル", &inOutGizmoMode, 0);
                ImGui::SameLine();
                ImGui::RadioButton("ワールド", &inOutGizmoMode, 1);
            }

            if (ImGui::CollapsingHeader("メッシュ・マテリアル", ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::Checkbox("メッシュ描画を有効化", &selected->MeshRenderer.Enabled);
                if (selected->MeshRenderer.Enabled)
                {
                    const char* previewLabel = selected->MeshRenderer.MeshAssetPath.empty()
                        ? "メッシュ / .gltf を選択"
                        : selected->MeshRenderer.MeshAssetPath.c_str();
                    if (ImGui::BeginCombo("モデルアセット", previewLabel))
                    {
                        for (int i = 0; i < IM_ARRAYSIZE(kBuiltInPrimitives); ++i)
                        {
                            const bool isSel = (selected->MeshRenderer.MeshAssetPath == kBuiltInPrimitives[i]);
                            if (ImGui::Selectable(kBuiltInPrimitives[i], isSel))
                            {
                                selected->MeshRenderer.MeshAssetPath = kBuiltInPrimitives[i];
                                std::snprintf(meshPathBuffer, meshPathBufferSize, "%s", kBuiltInPrimitives[i]);
                            }
                        }
                        if (!discoveredArtModels.empty())
                        {
                            ImGui::Separator();
                            for (const auto& artModel : discoveredArtModels)
                            {
                                const bool isSel = (selected->MeshRenderer.MeshAssetPath == artModel);
                                if (ImGui::Selectable(artModel.c_str(), isSel))
                                {
                                    selected->MeshRenderer.MeshAssetPath = artModel;
                                    std::snprintf(meshPathBuffer, meshPathBufferSize, "%s", artModel.c_str());
                                    if (const auto* mesh = renderPipeline.GetMeshLibrary().GetOrLoad(artModel))
                                    {
                                        if (mesh->GetSkeleton().HasBones())
                                        {
                                            selected->Animator.Enabled = true;
                                            if (!mesh->GetAnimations().empty())
                                            {
                                                selected->Animator.ActiveClipName = mesh->GetAnimations().front().Name;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        ImGui::EndCombo();
                    }

                    if (meshPathBuffer[0] == '\0' && !selected->MeshRenderer.MeshAssetPath.empty())
                    {
                        std::snprintf(meshPathBuffer, meshPathBufferSize, "%s", selected->MeshRenderer.MeshAssetPath.c_str());
                    }

                    ImGui::InputText("アセットパス", meshPathBuffer, meshPathBufferSize);
                    if (ImGui::Button("適用 / 再読込"))
                    {
                        selected->MeshRenderer.MeshAssetPath = meshPathBuffer;
                        renderPipeline.GetMeshLibrary().ReloadAsset(selected->MeshRenderer.MeshAssetPath);
                    }

                    if (const auto* mesh = renderPipeline.GetMeshLibrary().GetOrLoad(selected->MeshRenderer.MeshAssetPath))
                    {
                        ImGui::TextDisabled(
                            "頂点: %u | 三角形: %u | ボーン: %zu | モーション: %zu",
                            mesh->GetVertexCount(),
                            mesh->GetIndexCount() / 3,
                            mesh->GetSkeleton().Bones.size(),
                            mesh->GetAnimations().size());
                    }
                    else
                    {
                        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "メッシュが読み込まれていません。");
                    }

                    ImGui::ColorEdit4("ベースカラー", &selected->MeshRenderer.BaseColor.X);
                    ImGui::SliderFloat("メタリック (金属感)", &selected->MeshRenderer.Metallic, 0.0f, 1.0f);
                    ImGui::SliderFloat("ラフネス (粗さ)", &selected->MeshRenderer.Roughness, 0.05f, 1.0f);
                }
            }

            if (ImGui::CollapsingHeader("アニメーター", selected->Animator.Enabled ? ImGuiTreeNodeFlags_DefaultOpen : 0))
            {
                ImGui::Checkbox("アニメーションを有効化", &selected->Animator.Enabled);
                if (selected->Animator.Enabled)
                {
                    ImGui::Text("再生クリップ: %s", selected->Animator.ActiveClipName.c_str());
                    ImGui::Text("現在フレーム: %.1f", selected->Animator.GetCurrentFrame(60.0f));
                    ImGui::SliderFloat("再生速度", &selected->Animator.PlaybackSpeed, 0.1f, 3.0f);
                    bool showBones = renderPipeline.AreBonesVisible();
                    if (ImGui::Checkbox("ボーン(骨格)をデバッグ表示", &showBones))
                    {
                        renderPipeline.SetShowBones(showBones);
                    }
                }
            }

            if (ImGui::CollapsingHeader("戦闘ステータス・敵AI", (selected->Combat.Enabled || selected->EnemyAI.Enabled) ? ImGuiTreeNodeFlags_DefaultOpen : 0))
            {
                ImGui::Checkbox("戦闘コンポーネントを有効化", &selected->Combat.Enabled);
                if (selected->Combat.Enabled)
                {
                    ImGui::DragFloat("最大HP", &selected->Combat.MaxHP, 1.0f, 1.0f, 10000.0f);
                    ImGui::Text("現在HP: %.0f / %.0f | スタミナ: %.0f / %.0f",
                        selected->Combat.CurrentHP, selected->Combat.MaxHP,
                        selected->Combat.CurrentStamina, selected->Combat.MaxStamina);
                    ImGui::DragFloat("基礎攻撃力", &selected->Combat.BaseAttackPower, 1.0f, 1.0f, 500.0f);
                    ImGui::DragFloat("やられ判定 半径", &selected->Combat.HurtBoxRadius, 0.02f, 0.1f, 3.0f);
                    ImGui::DragFloat("やられ判定 高さ", &selected->Combat.HurtBoxHeight, 0.05f, 0.5f, 5.0f);
                }

                ImGui::Checkbox("敵AIを有効化", &selected->EnemyAI.Enabled);
                if (selected->EnemyAI.Enabled)
                {
                    ImGui::Checkbox("攻撃を行う", &selected->EnemyAI.CanAttack);
                    ImGui::DragFloat("索敵距離 (m)", &selected->EnemyAI.AggroRange, 0.2f, 1.0f, 40.0f);
                    ImGui::DragFloat("攻撃開始距離 (m)", &selected->EnemyAI.AttackRange, 0.1f, 0.5f, 10.0f);
                    ImGui::DragFloat("移動速度 (m/s)", &selected->EnemyAI.MoveSpeed, 0.1f, 0.0f, 15.0f);
                    ImGui::DragFloat("攻撃クールダウン (秒)", &selected->EnemyAI.AttackCooldown, 0.1f, 0.5f, 10.0f);
                }
            }

            if (ImGui::CollapsingHeader("ボックスコライダー", selected->BoxCollider.Enabled ? ImGuiTreeNodeFlags_DefaultOpen : 0))
            {
                ImGui::Checkbox("コライダーを有効化", &selected->BoxCollider.Enabled);
                if (selected->BoxCollider.Enabled)
                {
                    ImGui::DragFloat3("中心オフセット", &selected->BoxCollider.CenterOffset.X, 0.05f);
                    ImGui::DragFloat3("半径サイズ (HalfExtents)", &selected->BoxCollider.HalfExtents.X, 0.05f, 0.05f, 50.0f);
                    ImGui::Checkbox("静的障害物 (壁・床)", &selected->BoxCollider.IsStatic);
                    ImGui::Checkbox("TPSカメラの貫通を防止", &selected->BoxCollider.BlockCamera);
                }
            }

            if (ImGui::CollapsingHeader("ディレクショナルライト (太陽光)", selected->DirectionalLight.Enabled ? ImGuiTreeNodeFlags_DefaultOpen : 0))
            {
                ImGui::Checkbox("ライトを有効化", &selected->DirectionalLight.Enabled);
                if (selected->DirectionalLight.Enabled)
                {
                    ImGui::ColorEdit3("ライトカラー", &selected->DirectionalLight.Color.X);
                    ImGui::SliderFloat("光量 (Intensity)", &selected->DirectionalLight.Intensity, 0.0f, 10.0f);
                    const auto dir = selected->Transform.GetForward();
                    ImGui::TextDisabled("向き: (%.2f, %.2f, %.2f)", dir.X, dir.Y, dir.Z);
                }
            }

            if (ImGui::CollapsingHeader("カメラ", selected->Camera.Enabled ? ImGuiTreeNodeFlags_DefaultOpen : 0))
            {
                ImGui::Checkbox("カメラを有効化", &selected->Camera.Enabled);
                if (selected->Camera.Enabled)
                {
                    ImGui::SliderFloat("視野角 FOV (度)", &selected->Camera.FOVDegrees, 20.0f, 110.0f);
                    ImGui::DragFloat("ニアクリップ", &selected->Camera.NearZ, 0.01f, 0.01f, 10.0f);
                    ImGui::DragFloat("ファークリップ", &selected->Camera.FarZ, 1.0f, 10.0f, 5000.0f);
                    if (ImGui::Button("このカメラ位置へ移動"))
                    {
                        const auto pos = selected->Transform.Position;
                        const auto fwd = selected->Transform.GetForward();
                        sceneCamera.LookAt(pos, { pos.X + fwd.X, pos.Y + fwd.Y, pos.Z + fwd.Z });
                        sceneCamera.FOVDegrees = selected->Camera.FOVDegrees;
                    }
                }
            }
        }
        else
        {
            ImGui::TextWrapped("左の「ヒエラルキー」からオブジェクトを選択すると、ここで位置・モデル・戦闘パラメータを編集できます。");
            ImGui::Spacing();
            ImGui::TextDisabled("ヒント:");
            ImGui::BulletText("アクション編集は「2.アクション・戦闘」");
            ImGui::BulletText("戦闘・敵モーション検証は「3.実験室」");
            ImGui::BulletText("エフェクト調整は「4.VFX・見た目」");
        }

        ImGui::Separator();
        if (ImGui::CollapsingHeader("描画設定・影・HDRブルーム・マスターデータ"))
        {
            auto& env = world.GetEnvironment();
            ImGui::ColorEdit4("背景色 (ClearColor)", &env.ClearColor.X);
            ImGui::ColorEdit3("環境光 (空)", &env.AmbientSkyColor.X);
            ImGui::ColorEdit3("環境光 (地面)", &env.AmbientGroundColor.X);

            bool vsync = graphicsDevice.IsVSyncEnabled();
            if (ImGui::Checkbox("垂直同期 (VSync)", &vsync))
            {
                graphicsDevice.SetVSyncEnabled(vsync);
            }

            bool shadows = renderPipeline.AreShadowsEnabled();
            if (ImGui::Checkbox("リアルタイム影 (2048 PCF)", &shadows))
            {
                renderPipeline.SetShadowsEnabled(shadows);
            }

            auto& pp = renderPipeline.GetPostProcess().GetSettings();
            ImGui::Checkbox("HDRブルーム発光", &pp.BloomEnabled);
            ImGui::SliderFloat("ブルーム閾値", &pp.BloomThreshold, 1.2f, 3.0f);
            ImGui::SliderFloat("ブルーム強度", &pp.BloomIntensity, 0.0f, 0.85f);
            ImGui::SliderFloat("ACES露出 (Exposure)", &pp.Exposure, 0.3f, 2.0f);

            ImGui::Separator();
            ImGui::TextDisabled("マスターデータ自動再読込回数: %u", masterData.GetHotReloadCount());
            if (ImGui::Button("マスターデータJSONを今すぐ再読込"))
            {
                if (masterDataReloadCallback)
                {
                    masterDataReloadCallback();
                }
            }
        }

        ImGui::End();
    }
} // namespace Editor

#endif // WITH_EDITOR
