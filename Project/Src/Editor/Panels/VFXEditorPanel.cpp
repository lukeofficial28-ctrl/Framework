#include "Editor/Panels/VFXEditorPanel.h"

#if WITH_EDITOR

#include "Editor/EditorWindowIds.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Editor
{
    namespace
    {
        constexpr const char* kTemplateLabels[] =
        {
            "斬撃ヒット (3層: 閃光+火花+衝撃輪)",
            "重撃/叩きつけ (3層: 衝撃輪+爆炎+飛散)",
            "電撃/必殺 (3層: 十字星+稲妻+衝撃輪)",
            "オーラ/チャージ (連続湧き)",
            "ダスト/煙 (ソフト粒)",
            "空の1層 (ゼロから作成)"
        };

        constexpr const char* kRefActorLabels[] =
        {
            "なし (エフェクト単体)",
            "プレイヤー基準 (サイズ確認)",
            "敵 Cat 基準 (サイズ確認)"
        };

        constexpr const char* kSpawnDirLabels[] =
        {
            "上向き (+Y)",
            "前方 (+Z)",
            "ランダム"
        };

        const char* ShapeJapaneseName(Engine::Rendering::ParticleShape s) noexcept
        {
            switch (s)
            {
            case Engine::Rendering::ParticleShape::SoftOrb:     return "光球・煙";
            case Engine::Rendering::ParticleShape::SlashFlare:  return "斬撃閃光";
            case Engine::Rendering::ParticleShape::ShockRing:   return "衝撃波輪";
            case Engine::Rendering::ParticleShape::SparkStreak: return "鋭い火花";
            case Engine::Rendering::ParticleShape::CrossStar:   return "十字閃光";
            default:                                            return "光球";
            }
        }

        const char* ShapeHintText(Engine::Rendering::ParticleShape s) noexcept
        {
            switch (s)
            {
            case Engine::Rendering::ParticleShape::SoftOrb:     return "やわらかい光の玉・炎の芯・煙・オーラに最適";
            case Engine::Rendering::ParticleShape::SlashFlare:  return "剣や爪が切り裂いた瞬間の鋭い光の帯";
            case Engine::Rendering::ParticleShape::ShockRing:   return "ヒットや着弾から輪っか状に広がる衝撃波";
            case Engine::Rendering::ParticleShape::SparkStreak: return "高速で四方に飛び散る細長い火花・稲妻";
            case Engine::Rendering::ParticleShape::CrossStar:   return "ジャスト回避や必殺技のキラーン十字閃光";
            default:                                            return "";
            }
        }

        ImU32 Vec4ToU32(const System::Math::Vector4& c, float alphaOverride = -1.0f) noexcept
        {
            const float a = (alphaOverride >= 0.0f) ? alphaOverride : c.W;
            return IM_COL32(
                static_cast<int>(std::clamp(c.X, 0.0f, 1.0f) * 255.0f),
                static_cast<int>(std::clamp(c.Y, 0.0f, 1.0f) * 255.0f),
                static_cast<int>(std::clamp(c.Z, 0.0f, 1.0f) * 255.0f),
                static_cast<int>(std::clamp(a, 0.0f, 1.0f) * 255.0f));
        }

        void HelpTooltip(const char* text)
        {
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            {
                ImGui::BeginTooltip();
                ImGui::PushTextWrapPos(280.0f);
                ImGui::TextUnformatted(text);
                ImGui::PopTextWrapPos();
                ImGui::EndTooltip();
            }
        }

        // Draws a crisp vector icon representing each procedural SDF particle shape!
        void DrawShapeVectorIcon(ImDrawList* dl, const ImVec2& center, float r, Engine::Rendering::ParticleShape shape, ImU32 col)
        {
            switch (shape)
            {
            case Engine::Rendering::ParticleShape::SoftOrb:
                dl->AddCircleFilled(center, r * 0.92f, (col & 0x00FFFFFFu) | 0x38000000u, 20);
                dl->AddCircleFilled(center, r * 0.58f, (col & 0x00FFFFFFu) | 0x99000000u, 20);
                dl->AddCircleFilled(center, r * 0.30f, col, 16);
                break;

            case Engine::Rendering::ParticleShape::SlashFlare:
            {
                const ImVec2 p0(center.x - r * 0.95f, center.y + r * 0.65f);
                const ImVec2 p1(center.x + r * 0.95f, center.y - r * 0.65f);
                const ImVec2 mid1(center.x - r * 0.12f, center.y - r * 0.22f);
                const ImVec2 mid2(center.x + r * 0.12f, center.y + r * 0.22f);
                dl->AddQuadFilled(p0, mid1, p1, mid2, col);
                dl->AddLine(p0, p1, IM_COL32(255, 255, 255, 235), 1.6f);
                break;
            }

            case Engine::Rendering::ParticleShape::ShockRing:
                dl->AddCircle(center, r * 0.82f, (col & 0x00FFFFFFu) | 0x66000000u, 24, 4.5f);
                dl->AddCircle(center, r * 0.82f, col, 24, 2.0f);
                break;

            case Engine::Rendering::ParticleShape::SparkStreak:
                dl->AddLine(ImVec2(center.x - r * 0.75f, center.y + r * 0.55f), ImVec2(center.x + r * 0.85f, center.y - r * 0.55f), col, 2.4f);
                dl->AddLine(ImVec2(center.x - r * 0.45f, center.y - r * 0.50f), ImVec2(center.x + r * 0.35f, center.y - r * 0.85f), col, 1.8f);
                dl->AddLine(ImVec2(center.x - r * 0.15f, center.y + r * 0.85f), ImVec2(center.x + r * 0.65f, center.y + r * 0.30f), col, 1.8f);
                break;

            case Engine::Rendering::ParticleShape::CrossStar:
                dl->AddLine(ImVec2(center.x - r * 0.95f, center.y), ImVec2(center.x + r * 0.95f, center.y), col, 2.4f);
                dl->AddLine(ImVec2(center.x, center.y - r * 0.95f), ImVec2(center.x, center.y + r * 0.95f), col, 2.4f);
                dl->AddCircleFilled(center, r * 0.28f, IM_COL32(255, 255, 255, 245), 12);
                break;
            }
        }

        struct ColorPalettePreset
        {
            const char* Label;
            System::Math::Vector4 StartCol;
            System::Math::Vector4 EndCol;
            float Emissive;
            bool Additive;
        };

        constexpr ColorPalettePreset kColorPalettes[] =
        {
            { "炎",   { 1.00f, 0.86f, 0.28f, 1.0f }, { 0.92f, 0.14f, 0.04f, 0.0f }, 4.2f, true  },
            { "雷",   { 1.00f, 0.95f, 0.45f, 1.0f }, { 0.20f, 0.88f, 1.00f, 0.0f }, 4.8f, true  },
            { "斬撃", { 0.85f, 0.97f, 1.00f, 1.0f }, { 0.12f, 0.62f, 1.00f, 0.0f }, 4.0f, true  },
            { "氷",   { 0.78f, 0.95f, 1.00f, 1.0f }, { 0.28f, 0.56f, 0.95f, 0.0f }, 3.2f, true  },
            { "紅",   { 1.00f, 0.45f, 0.30f, 1.0f }, { 0.85f, 0.05f, 0.18f, 0.0f }, 4.4f, true  },
            { "闇",   { 0.72f, 0.28f, 1.00f, 1.0f }, { 0.18f, 0.04f, 0.38f, 0.0f }, 3.6f, true  },
            { "煙",   { 0.82f, 0.85f, 0.90f, 0.55f }, { 0.58f, 0.64f, 0.72f, 0.0f }, 1.0f, false }
        };

        std::string ShortAssetName(const std::string& path)
        {
            const auto slash = path.find_last_of("/\\");
            return (slash != std::string::npos) ? path.substr(slash + 1) : path;
        }
    } // namespace

    void VFXEditorWindow::Initialize(Engine::Rendering::ParticlePass& ParticlePass)
    {
        RefreshAssetList(ParticlePass);
        if (!m_vfxAssets.empty())
        {
            SelectAsset(m_vfxAssets.front(), ParticlePass);
        }
    }

    void VFXEditorWindow::RefreshAssetList(Engine::Rendering::ParticlePass& ParticlePass)
    {
        m_vfxAssets = ParticlePass.ScanVFXAssets();
    }

    void VFXEditorWindow::SelectAsset(
        const std::string& assetPath,
        Engine::Rendering::ParticlePass& ParticlePass)
    {
        m_selectedAssetPath = assetPath;
        m_selectedLayerIndex = 0;
        m_soloLayerIndex = -1;
        m_dirtyUnsaved = false;
        Engine::Rendering::VFXEffectDesc loaded{};
        if (ParticlePass.LoadEffectDesc(assetPath, loaded))
        {
            m_editingDesc = std::move(loaded);
            m_hasLoadedAsset = true;
        }
        else
        {
            m_editingDesc = {};
            m_editingDesc.Name = "vfx_new";
            m_hasLoadedAsset = false;
        }
        if (m_editingDesc.Layers.empty())
        {
            m_editingDesc.Layers.push_back(Engine::Rendering::VFXLayerDesc{});
        }
    }

    Engine::Rendering::VFXEffectDesc VFXEditorWindow::BuildStarterTemplate(int templateIdx, const std::string& name)
    {
        Engine::Rendering::VFXEffectDesc desc{};
        desc.Name = name;
        desc.SpawnRatePerSec = 0.0f;
        desc.Layers.clear();

        if (templateIdx == 0)
        {
            Engine::Rendering::VFXLayerDesc flare{};
            flare.LayerName = "斬撃フラッシュ";
            flare.Shape = Engine::Rendering::ParticleShape::SlashFlare;
            flare.AngleMode = Engine::Rendering::VFXAngleMode::BaseSlash;
            flare.Delay = 0.0f;
            flare.SpawnCount = 2;
            flare.LifetimeMin = 0.14f; flare.LifetimeMax = 0.22f;
            flare.SpeedMin = 0.2f; flare.SpeedMax = 0.6f;
            flare.Gravity = 0.0f; flare.Drag = 4.0f;
            flare.StartSize = 0.45f; flare.EndSize = 1.65f;
            flare.AspectRatio = 4.2f; flare.ShapeParam = 0.35f;
            flare.StartColor = { 0.85f, 0.96f, 1.0f, 1.0f };
            flare.EndColor = { 0.12f, 0.68f, 1.0f, 0.0f };
            flare.EmissiveMultiplier = 4.2f;
            flare.EaseOutScale = true;
            desc.Layers.push_back(flare);

            Engine::Rendering::VFXLayerDesc sparks{};
            sparks.LayerName = "飛散火花";
            sparks.Shape = Engine::Rendering::ParticleShape::SparkStreak;
            sparks.AlignToVelocity = true;
            sparks.Delay = 0.01f;
            sparks.SpawnCount = 20;
            sparks.LifetimeMin = 0.20f; sparks.LifetimeMax = 0.42f;
            sparks.SpeedMin = 5.0f; sparks.SpeedMax = 12.5f;
            sparks.Gravity = -9.5f; sparks.Drag = 2.6f;
            sparks.StartSize = 0.10f; sparks.EndSize = 0.02f;
            sparks.AspectRatio = 4.8f;
            sparks.StartColor = { 1.0f, 0.94f, 0.72f, 1.0f };
            sparks.EndColor = { 0.18f, 0.75f, 1.0f, 0.0f };
            sparks.EmissiveMultiplier = 3.8f;
            desc.Layers.push_back(sparks);

            Engine::Rendering::VFXLayerDesc ring{};
            ring.LayerName = "衝撃リング";
            ring.Shape = Engine::Rendering::ParticleShape::ShockRing;
            ring.Delay = 0.015f;
            ring.SpawnCount = 1;
            ring.LifetimeMin = 0.18f; ring.LifetimeMax = 0.24f;
            ring.SpeedMin = 0.0f; ring.SpeedMax = 0.1f;
            ring.Gravity = 0.0f; ring.Drag = 1.0f;
            ring.StartSize = 0.25f; ring.EndSize = 1.45f;
            ring.ShapeParam = 0.16f;
            ring.StartColor = { 0.45f, 0.90f, 1.0f, 0.95f };
            ring.EndColor = { 0.12f, 0.55f, 1.0f, 0.0f };
            ring.EmissiveMultiplier = 3.0f;
            ring.EaseOutScale = true;
            desc.Layers.push_back(ring);
        }
        else if (templateIdx == 1)
        {
            Engine::Rendering::VFXLayerDesc ring{};
            ring.LayerName = "地面衝撃波";
            ring.Shape = Engine::Rendering::ParticleShape::ShockRing;
            ring.AngleMode = Engine::Rendering::VFXAngleMode::RingHorizontal;
            ring.SpawnCount = 2;
            ring.LifetimeMin = 0.26f; ring.LifetimeMax = 0.36f;
            ring.SpeedMin = 0.0f; ring.SpeedMax = 0.2f;
            ring.Gravity = 0.0f; ring.Drag = 1.0f;
            ring.StartSize = 0.55f; ring.EndSize = 3.10f;
            ring.ShapeParam = 0.22f;
            ring.StartColor = { 1.0f, 0.52f, 0.16f, 1.0f };
            ring.EndColor = { 0.85f, 0.12f, 0.04f, 0.0f };
            ring.EmissiveMultiplier = 4.4f;
            ring.EaseOutScale = true;
            desc.Layers.push_back(ring);

            Engine::Rendering::VFXLayerDesc core{};
            core.LayerName = "爆炎コア";
            core.Shape = Engine::Rendering::ParticleShape::SoftOrb;
            core.SpawnCount = 10;
            core.LifetimeMin = 0.20f; core.LifetimeMax = 0.38f;
            core.SpeedMin = 1.2f; core.SpeedMax = 4.2f;
            core.Gravity = 1.5f; core.Drag = 3.0f;
            core.StartSize = 0.45f; core.EndSize = 1.20f;
            core.StartColor = { 1.0f, 0.78f, 0.28f, 0.95f };
            core.EndColor = { 0.75f, 0.14f, 0.04f, 0.0f };
            core.EmissiveMultiplier = 3.5f;
            desc.Layers.push_back(core);

            Engine::Rendering::VFXLayerDesc embers{};
            embers.LayerName = "飛散火花";
            embers.Shape = Engine::Rendering::ParticleShape::SparkStreak;
            embers.AlignToVelocity = true;
            embers.Delay = 0.02f;
            embers.SpawnCount = 28;
            embers.LifetimeMin = 0.28f; embers.LifetimeMax = 0.55f;
            embers.SpeedMin = 6.0f; embers.SpeedMax = 14.0f;
            embers.Gravity = -14.0f; embers.Drag = 1.8f;
            embers.StartSize = 0.12f; embers.EndSize = 0.03f;
            embers.AspectRatio = 4.5f;
            embers.StartColor = { 1.0f, 0.84f, 0.32f, 1.0f };
            embers.EndColor = { 1.0f, 0.22f, 0.04f, 0.0f };
            embers.EmissiveMultiplier = 4.0f;
            desc.Layers.push_back(embers);
        }
        else if (templateIdx == 2)
        {
            Engine::Rendering::VFXLayerDesc star{};
            star.LayerName = "十字フラッシュ";
            star.Shape = Engine::Rendering::ParticleShape::CrossStar;
            star.AngleMode = Engine::Rendering::VFXAngleMode::Cross90;
            star.SpawnCount = 2;
            star.LifetimeMin = 0.18f; star.LifetimeMax = 0.25f;
            star.SpeedMin = 0.0f; star.SpeedMax = 0.2f;
            star.Gravity = 0.0f; star.Drag = 2.0f;
            star.StartSize = 0.50f; star.EndSize = 2.40f;
            star.ShapeParam = 0.25f;
            star.StartColor = { 1.0f, 0.95f, 0.55f, 1.0f };
            star.EndColor = { 0.25f, 0.88f, 1.0f, 0.0f };
            star.EmissiveMultiplier = 5.2f;
            star.EaseOutScale = true;
            desc.Layers.push_back(star);

            Engine::Rendering::VFXLayerDesc bolts{};
            bolts.LayerName = "雷スパーク";
            bolts.Shape = Engine::Rendering::ParticleShape::SparkStreak;
            bolts.AlignToVelocity = true;
            bolts.SpawnCount = 26;
            bolts.LifetimeMin = 0.16f; bolts.LifetimeMax = 0.35f;
            bolts.SpeedMin = 7.0f; bolts.SpeedMax = 16.0f;
            bolts.Gravity = -4.0f; bolts.Drag = 3.2f;
            bolts.StartSize = 0.11f; bolts.EndSize = 0.02f;
            bolts.AspectRatio = 6.0f;
            bolts.StartColor = { 1.0f, 0.92f, 0.38f, 1.0f };
            bolts.EndColor = { 0.22f, 0.92f, 1.0f, 0.0f };
            bolts.EmissiveMultiplier = 4.8f;
            desc.Layers.push_back(bolts);

            Engine::Rendering::VFXLayerDesc ring{};
            ring.LayerName = "プラズマ輪";
            ring.Shape = Engine::Rendering::ParticleShape::ShockRing;
            ring.Delay = 0.02f;
            ring.SpawnCount = 1;
            ring.LifetimeMin = 0.22f; ring.LifetimeMax = 0.28f;
            ring.SpeedMin = 0.0f; ring.SpeedMax = 0.1f;
            ring.Gravity = 0.0f; ring.Drag = 1.0f;
            ring.StartSize = 0.35f; ring.EndSize = 2.20f;
            ring.ShapeParam = 0.14f;
            ring.StartColor = { 0.30f, 0.94f, 1.0f, 1.0f };
            ring.EndColor = { 0.10f, 0.45f, 1.0f, 0.0f };
            ring.EmissiveMultiplier = 4.0f;
            ring.EaseOutScale = true;
            desc.Layers.push_back(ring);
        }
        else if (templateIdx == 3)
        {
            desc.SpawnRatePerSec = 10.0f;
            Engine::Rendering::VFXLayerDesc aura{};
            aura.LayerName = "上昇オーラ粒";
            aura.Shape = Engine::Rendering::ParticleShape::SoftOrb;
            aura.SpawnCount = 4;
            aura.LifetimeMin = 0.55f; aura.LifetimeMax = 0.95f;
            aura.SpeedMin = 0.8f; aura.SpeedMax = 2.2f;
            aura.Gravity = 2.4f; aura.Drag = 1.2f;
            aura.StartSize = 0.18f; aura.EndSize = 0.03f;
            aura.StartColor = { 0.28f, 0.90f, 1.0f, 0.90f };
            aura.EndColor = { 0.12f, 0.42f, 1.0f, 0.0f };
            aura.EmissiveMultiplier = 3.2f;
            desc.Layers.push_back(aura);
        }
        else if (templateIdx == 4)
        {
            Engine::Rendering::VFXLayerDesc dust{};
            dust.LayerName = "土煙・ダスト";
            dust.Shape = Engine::Rendering::ParticleShape::SoftOrb;
            dust.SpawnCount = 16;
            dust.LifetimeMin = 0.28f; dust.LifetimeMax = 0.55f;
            dust.SpeedMin = 0.8f; dust.SpeedMax = 3.0f;
            dust.Gravity = 0.5f; dust.Drag = 3.2f;
            dust.StartSize = 0.26f; dust.EndSize = 0.68f;
            dust.StartColor = { 0.82f, 0.85f, 0.90f, 0.55f };
            dust.EndColor = { 0.65f, 0.70f, 0.78f, 0.0f };
            dust.EmissiveMultiplier = 1.0f;
            dust.AdditiveBlend = false;
            dust.DissolveStrength = 0.75f;
            desc.Layers.push_back(dust);
        }
        else
        {
            Engine::Rendering::VFXLayerDesc blank{};
            blank.LayerName = "レイヤー1";
            desc.Layers.push_back(blank);
        }

        return desc;
    }

    void VFXEditorWindow::ApplyVFXStudioTheme(Engine::Scene::World& world) const
    {
        auto& env = world.GetEnvironment();
        System::Math::Vector4 floorCol{ 0.016f, 0.020f, 0.028f, 1.0f };
        float keyIntensity = 0.95f;

        if (m_studioThemeIdx == 0)
        {
            env.ClearColor = { 0.012f, 0.016f, 0.024f, 1.0f };
            env.AmbientSkyColor = { 0.08f, 0.11f, 0.16f };
            env.AmbientGroundColor = { 0.03f, 0.035f, 0.045f };
            floorCol = { 0.016f, 0.020f, 0.028f, 1.0f };
            keyIntensity = 0.95f;
        }
        else if (m_studioThemeIdx == 1)
        {
            env.ClearColor = { 0.035f, 0.044f, 0.062f, 1.0f };
            env.AmbientSkyColor = { 0.16f, 0.21f, 0.30f };
            env.AmbientGroundColor = { 0.06f, 0.065f, 0.075f };
            floorCol = { 0.038f, 0.044f, 0.056f, 1.0f };
            keyIntensity = 1.40f;
        }
        else
        {
            env.ClearColor = { 0.07f, 0.085f, 0.115f, 1.0f };
            env.AmbientSkyColor = { 0.26f, 0.32f, 0.42f };
            env.AmbientGroundColor = { 0.11f, 0.11f, 0.12f };
            floorCol = { 0.095f, 0.108f, 0.132f, 1.0f };
            keyIntensity = 1.75f;
        }

        if (auto* floor = world.FindEntityByName("VfxLabFloor"))
        {
            floor->MeshRenderer.BaseColor = floorCol;
        }
        if (auto* light = world.FindEntityByName("VfxLabKeyLight"))
        {
            light->DirectionalLight.Intensity = keyIntensity;
        }
    }

    void VFXEditorWindow::RebuildLabReferenceActor(
        const Game::CharacterLibrary& characterLibrary,
        Engine::Scene::World& world) const
    {
        if (auto* oldRef = world.FindEntityByName("VfxRefActor"))
        {
            world.DestroyEntity(oldRef->Id);
        }
        if (auto* oldWep = world.FindEntityByName("VfxRefActor_Weapon"))
        {
            world.DestroyEntity(oldWep->Id);
        }

        if (m_refActorMode == 0)
        {
            world.UpdateTransforms();
            return;
        }

        const char* charId = (m_refActorMode == 1) ? "Player" : "Cat";
        const System::Math::Vector3 refPos{ -1.45f, 0.0f, 0.0f };
        if (const auto* arch = characterLibrary.FindById(charId))
        {
            const auto id = Game::CharacterBase::SpawnCharacter(world, *arch, "VfxRefActor", refPos, 90.0f);
            if (auto* rec = world.FindEntity(id))
            {
                rec->Combat.Enabled = false;
                rec->EnemyAI.Enabled = false;
                rec->Animator.ActiveClipName = arch->Clips.Idle.empty() ? "Idle" : arch->Clips.Idle;
            }
        }
        world.UpdateTransforms();
    }

    void VFXEditorWindow::LaunchVFXLab(
        const Game::CharacterLibrary& characterLibrary,
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera,
        Engine::Rendering::ParticlePass& ParticlePass,
        Engine::Rendering::TrailPass& TrailPass)
    {
        if (m_exitPlayCb)
        {
            m_exitPlayCb();
        }
        if (!m_inVFXLab)
        {
            m_savedMainWorld = world;
            m_savedMainCamera = camera;
            m_hasSavedMainScene = true;
        }

        ParticlePass.Clear();
        TrailPass.Clear();
        world.Clear();

        {
            const auto id = world.CreateEntity("VfxLabFloor");
            if (auto* rec = world.FindEntity(id))
            {
                rec->Transform.Position = { 0.0f, -0.015f, 0.0f };
                rec->Transform.Scale = { 4.5f, 1.0f, 4.5f };
                rec->Transform.Dirty = true;
                rec->MeshRenderer.Enabled = true;
                rec->MeshRenderer.MeshAssetPath = "Primitive:Plane";
                rec->MeshRenderer.BaseColor = { 0.016f, 0.020f, 0.028f, 1.0f };
                rec->MeshRenderer.Metallic = 0.02f;
                rec->MeshRenderer.Roughness = 0.95f;
            }
        }

        {
            const auto id = world.CreateEntity("VfxLabKeyLight");
            if (auto* rec = world.FindEntity(id))
            {
                rec->Transform.Position = { 0.0f, 10.0f, 0.0f };
                rec->Transform.RotationEuler = {
                    DirectX::XMConvertToRadians(48.0f),
                    DirectX::XMConvertToRadians(-35.0f),
                    0.0f
                };
                rec->Transform.Dirty = true;
                rec->DirectionalLight.Enabled = true;
                rec->DirectionalLight.Color = { 0.94f, 0.97f, 1.00f };
                rec->DirectionalLight.Intensity = 0.95f;
            }
        }

        ApplyVFXStudioTheme(world);
        RebuildLabReferenceActor(characterLibrary, world);

        m_anchorToPlayer = false;
        m_customPreviewPos = { 0.0f, 1.25f, 0.0f };
        m_loopPreview = true;
        m_loopTimerSec = 0.0f;
        m_inVFXLab = true;

        camera.LookAt({ 0.0f, 2.05f, -4.6f }, { 0.0f, 1.20f, 0.0f });
        world.UpdateTransforms();

        if (m_hasLoadedAsset)
        {
            SpawnPreviewWithSoloFilter(ParticlePass, m_customPreviewPos, ResolvePreviewDirection());
        }
        m_statusMessage = "VFXスタジオ起動中";
        ENGINE_LOG_INFO("VFXLab", "Launched dedicated Pro VFX Studio.");
    }

    void VFXEditorWindow::ReturnToMainScene(
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera,
        Engine::Rendering::ParticlePass& ParticlePass,
        Engine::Rendering::TrailPass& TrailPass)
    {
        m_loopPreview = false;
        m_previewTrailActive = false;
        m_previewTimeScale = 1.0f;
        ParticlePass.Clear();
        TrailPass.Clear();
        if (m_hasSavedMainScene)
        {
            world = m_savedMainWorld;
            camera = m_savedMainCamera;
            world.UpdateTransforms();
            m_hasSavedMainScene = false;
        }
        m_inVFXLab = false;
        m_statusMessage = "メインシーンに戻りました";
    }

    System::Math::Vector3 VFXEditorWindow::ResolvePreviewPosition(const Engine::Scene::World& world) const
    {
        if (!m_inVFXLab && m_anchorToPlayer)
        {
            if (const auto* player = world.FindEntityByName("PlayerCharacter"))
            {
                const auto fwd = player->Transform.GetForward();
                return {
                    player->Transform.Position.X + fwd.X * 0.9f,
                    player->Transform.Position.Y + 1.35f,
                    player->Transform.Position.Z + fwd.Z * 0.9f
                };
            }
        }
        return m_customPreviewPos;
    }

    System::Math::Vector3 VFXEditorWindow::ResolvePreviewDirection() const
    {
        if (m_spawnDirMode == 1) return { 0.0f, 0.15f, 1.0f };
        if (m_spawnDirMode == 2)
        {
            const float a = static_cast<float>(ImGui::GetTime() * 7.13);
            return { std::cos(a), 0.35f, std::sin(a) };
        }
        return { 0.0f, 1.0f, 0.0f };
    }

    void VFXEditorWindow::SpawnPreviewWithSoloFilter(
        Engine::Rendering::ParticlePass& ParticlePass,
        const System::Math::Vector3& pos,
        const System::Math::Vector3& dir) const
    {
        if (m_soloLayerIndex >= 0 && m_soloLayerIndex < static_cast<int>(m_editingDesc.Layers.size()))
        {
            SpawnSingleLayerPreview(m_soloLayerIndex, ParticlePass, pos, dir);
            return;
        }
        ParticlePass.SpawnEffectWithDesc(m_editingDesc, pos, dir);
    }

    void VFXEditorWindow::SpawnSingleLayerPreview(
        int layerIndex,
        Engine::Rendering::ParticlePass& ParticlePass,
        const System::Math::Vector3& pos,
        const System::Math::Vector3& dir) const
    {
        if (layerIndex < 0 || layerIndex >= static_cast<int>(m_editingDesc.Layers.size())) return;
        Engine::Rendering::VFXEffectDesc single = m_editingDesc;
        single.Layers.clear();
        auto layer = m_editingDesc.Layers[static_cast<std::size_t>(layerIndex)];
        layer.Enabled = true;
        single.Layers.push_back(std::move(layer));
        ParticlePass.SpawnEffectWithDesc(single, pos, dir);
    }

    //=========================================================================
    // LEFT PANE: VFX Asset Library, Studio Launcher & Template Creator
    //=========================================================================
    void VFXEditorWindow::DrawLibraryPanel(
        const Game::CharacterLibrary& characterLibrary,
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera,
        Engine::Rendering::ParticlePass& ParticlePass,
        Engine::Rendering::TrailPass& TrailPass,
        const System::Math::Vector3& previewPos,
        const System::Math::Vector3& previewDir)
    {
        if (!ImGui::Begin(WinId::VFXEditor))
        {
            ImGui::End();
            return;
        }

        // Studio Launch / Return
        if (m_inVFXLab)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.32f, 0.16f, 1.0f));
            if (ImGui::Button("<< メインシーンに戻る", ImVec2(-1.0f, 28.0f)))
            {
                ReturnToMainScene(world, camera, ParticlePass, TrailPass);
            }
            ImGui::PopStyleColor();

            ImGui::TextDisabled("背景:");
            ImGui::SameLine();
            static constexpr const char* kThemeLabels[3] = { "漆黒", "暗", "標準" };
            for (int t = 0; t < 3; ++t)
            {
                if (t > 0) ImGui::SameLine(0.0f, 4.0f);
                const bool active = (m_studioThemeIdx == t);
                if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.48f, 0.84f, 1.0f));
                if (ImGui::SmallButton(kThemeLabels[t]))
                {
                    m_studioThemeIdx = t;
                    ApplyVFXStudioTheme(world);
                }
                if (active) ImGui::PopStyleColor();
            }

            ImGui::SetNextItemWidth(-1.0f);
            if (ImGui::Combo("##RefActor", &m_refActorMode, kRefActorLabels, IM_ARRAYSIZE(kRefActorLabels)))
            {
                RebuildLabReferenceActor(characterLibrary, world);
            }
            HelpTooltip("エフェクトの横にキャラを並べて実際のサイズ感を確認できます");

            if (ImGui::SmallButton("カメラ正面リセット"))
            {
                camera.LookAt({ 0.0f, 2.05f, -4.6f }, { 0.0f, 1.20f, 0.0f });
            }
        }
        else
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.56f, 0.36f, 1.0f));
            if (ImGui::Button("▶ VFXスタジオを起動", ImVec2(-1.0f, 34.0f)))
            {
                LaunchVFXLab(characterLibrary, world, camera, ParticlePass, TrailPass);
            }
            ImGui::PopStyleColor();
            ImGui::TextWrapped("専用の暗いスタジオでエフェクトをリアルタイムに作って確認できます。");
        }

        ImGui::Separator();

        // Save / Reload prominent action bar
        const bool pushedDirtyColor = m_dirtyUnsaved;
        if (pushedDirtyColor)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.60f, 0.30f, 1.0f));
        }
        const std::string saveLbl = m_dirtyUnsaved ? "保存する * (Ctrl+S)" : "保存 (Ctrl+S)";
        const bool ctrlS = ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false);
        if ((ImGui::Button(saveLbl.c_str(), ImVec2(-72.0f, 26.0f)) || ctrlS) && !m_selectedAssetPath.empty())
        {
            if (ParticlePass.SaveEffectDesc(m_selectedAssetPath, m_editingDesc))
            {
                ParticlePass.SetCachedEffectDesc(m_selectedAssetPath, m_editingDesc);
                m_dirtyUnsaved = false;
                m_statusMessage = "保存OK: " + ShortAssetName(m_selectedAssetPath);
            }
        }
        if (pushedDirtyColor) ImGui::PopStyleColor();

        ImGui::SameLine();
        if (ImGui::Button("戻す", ImVec2(-1.0f, 26.0f)) && !m_selectedAssetPath.empty())
        {
            SelectAsset(m_selectedAssetPath, ParticlePass);
            ParticlePass.SetCachedEffectDesc(m_selectedAssetPath, m_editingDesc);
            m_statusMessage = "保存済み状態に戻しました";
        }
        HelpTooltip("編集前のJSONファイルから読み込み直します");

        if (!m_statusMessage.empty())
        {
            ImGui::TextColored(ImVec4(0.45f, 0.95f, 0.60f, 1.0f), "%s", m_statusMessage.c_str());
        }

        ImGui::Separator();

        // New VFX creator
        if (ImGui::CollapsingHeader("新しくエフェクトを作る", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::Combo("##NewTpl", &m_newTemplateIdx, kTemplateLabels, IM_ARRAYSIZE(kTemplateLabels));
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputTextWithHint("##NewName", "新しいファイル名 (英数字)", m_newPresetName, sizeof(m_newPresetName));
            if (ImGui::Button("+ テンプレから作成", ImVec2(-76.0f, 24.0f)) && m_newPresetName[0] != '\0')
            {
                const std::string newPath = std::string("Assets/VFX/") + m_newPresetName + ".json";
                auto fresh = BuildStarterTemplate(m_newTemplateIdx, m_newPresetName);
                if (ParticlePass.SaveEffectDesc(newPath, fresh))
                {
                    RefreshAssetList(ParticlePass);
                    SelectAsset(newPath, ParticlePass);
                    ParticlePass.Clear();
                    SpawnPreviewWithSoloFilter(ParticlePass, previewPos, previewDir);
                    m_statusMessage = "作成しました: " + ShortAssetName(newPath);
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("複製", ImVec2(-1.0f, 24.0f)) && m_hasLoadedAsset && m_newPresetName[0] != '\0')
            {
                const std::string copyPath = std::string("Assets/VFX/") + m_newPresetName + ".json";
                auto copyDesc = m_editingDesc;
                copyDesc.Name = m_newPresetName;
                if (ParticlePass.SaveEffectDesc(copyPath, copyDesc))
                {
                    RefreshAssetList(ParticlePass);
                    SelectAsset(copyPath, ParticlePass);
                    m_statusMessage = "複製しました: " + ShortAssetName(copyPath);
                }
            }
        }

        ImGui::Separator();

        // Asset browser list
        ImGui::Text("エフェクト一覧 (%zu)", m_vfxAssets.size());
        ImGui::SameLine();
        if (ImGui::SmallButton("再読込"))
        {
            RefreshAssetList(ParticlePass);
        }

        ImGui::BeginChild("##VfxAssetList", ImVec2(0.0f, 0.0f), true);
        for (const auto& path : m_vfxAssets)
        {
            const bool isSel = (path == m_selectedAssetPath);
            std::string label = ShortAssetName(path);
            if (isSel && m_dirtyUnsaved) label += " *";
            if (ImGui::Selectable(label.c_str(), isSel))
            {
                SelectAsset(path, ParticlePass);
                ParticlePass.Clear();
                SpawnPreviewWithSoloFilter(ParticlePass, previewPos, previewDir);
                m_loopTimerSec = 0.0f;
            }
        }
        ImGui::EndChild();

        ImGui::End();
    }

    //=========================================================================
    // BOTTOM PANE: Interactive Multi-Layer VFX Timeline (Mute/Solo + Bar Drag)
    //=========================================================================
    void VFXEditorWindow::DrawTimelinePanel(
        Engine::Rendering::ParticlePass& ParticlePass,
        const System::Math::Vector3& previewPos,
        const System::Math::Vector3& previewDir,
        bool& outModified)
    {
        if (!ImGui::Begin(WinId::VFXTimeline))
        {
            ImGui::End();
            return;
        }

        // Top Playback & Layer Control Bar
        const bool spaceBurst = m_inVFXLab && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Space, false);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.56f, 0.34f, 1.0f));
        if (ImGui::Button("▶ 発射 (Space)") || spaceBurst)
        {
            SpawnPreviewWithSoloFilter(ParticlePass, previewPos, previewDir);
            m_loopTimerSec = 0.0f;
        }
        ImGui::PopStyleColor();

        ImGui::SameLine();
        ImGui::Checkbox("自動ループ", &m_loopPreview);
        if (m_loopPreview && m_editingDesc.SpawnRatePerSec <= 0.1f)
        {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(72.0f);
            ImGui::DragFloat("##LoopInt", &m_loopIntervalSec, 0.02f, 0.12f, 3.0f, "%.2fs");
            HelpTooltip("自動ループの間隔 (秒)");
        }

        ImGui::SameLine();
        if (ImGui::Button("消去"))
        {
            ParticlePass.Clear();
        }

        // Slow-motion speed pills
        ImGui::SameLine(0.0f, 14.0f);
        ImGui::TextDisabled("速度:");
        static constexpr float kSpeeds[4] = { 0.15f, 0.35f, 0.65f, 1.0f };
        static constexpr const char* kSpeedLabels[4] = { "0.15x", "0.35x", "0.65x", "1.0x" };
        for (int s = 0; s < 4; ++s)
        {
            ImGui::SameLine(0.0f, 3.0f);
            const bool active = (std::abs(m_previewTimeScale - kSpeeds[s]) < 0.02f);
            if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.48f, 0.84f, 1.0f));
            if (ImGui::SmallButton(kSpeedLabels[s])) m_previewTimeScale = kSpeeds[s];
            if (active) ImGui::PopStyleColor();
        }

        ImGui::SameLine(0.0f, 14.0f);
        ImGui::SetNextItemWidth(92.0f);
        ImGui::Combo("##DirMode", &m_spawnDirMode, kSpawnDirLabels, IM_ARRAYSIZE(kSpawnDirLabels));
        HelpTooltip("エフェクトが発生・飛び散る基準方向を切り替えてテストできます");

        ImGui::SameLine(0.0f, 14.0f);
        if (ImGui::Button("+ 層を追加"))
        {
            Engine::Rendering::VFXLayerDesc nl{};
            nl.LayerName = "レイヤー" + std::to_string(m_editingDesc.Layers.size() + 1);
            m_editingDesc.Layers.push_back(std::move(nl));
            m_selectedLayerIndex = static_cast<int>(m_editingDesc.Layers.size()) - 1;
            outModified = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("層を複製"))
        {
            auto dup = m_editingDesc.Layers[static_cast<std::size_t>(m_selectedLayerIndex)];
            dup.LayerName += "_copy";
            dup.Delay = std::min(0.6f, dup.Delay + 0.02f);
            m_editingDesc.Layers.push_back(std::move(dup));
            m_selectedLayerIndex = static_cast<int>(m_editingDesc.Layers.size()) - 1;
            outModified = true;
        }
        if (m_editingDesc.Layers.size() > 1)
        {
            ImGui::SameLine();
            if (ImGui::Button("削除"))
            {
                m_editingDesc.Layers.erase(m_editingDesc.Layers.begin() + m_selectedLayerIndex);
                if (m_soloLayerIndex == m_selectedLayerIndex) m_soloLayerIndex = -1;
                else if (m_soloLayerIndex > m_selectedLayerIndex) --m_soloLayerIndex;
                m_selectedLayerIndex = std::clamp(m_selectedLayerIndex, 0, static_cast<int>(m_editingDesc.Layers.size()) - 1);
                outModified = true;
            }
        }
        ImGui::SameLine(0.0f, 14.0f);
        ImGui::TextDisabled("粒数: %u", ParticlePass.GetActiveParticleCount());

        ImGui::Separator();

        // Compute timeline duration window (auto-fits all layers cleanly)
        float maxTimelineSec = 0.80f;
        for (const auto& l : m_editingDesc.Layers)
        {
            maxTimelineSec = std::max(maxTimelineSec, l.Delay + l.LifetimeMax + 0.10f);
        }
        maxTimelineSec = std::clamp(maxTimelineSec, 0.50f, 4.0f);

        // Split: Left Layer List (Mute/Solo/Select) | Right Interactive Bars
        constexpr float kLeftColW = 270.0f;
        constexpr float kRowH = 28.0f;
        constexpr float kRulerH = 22.0f;

        ImGui::BeginChild("##VfxTimelineCanvas", ImVec2(0.0f, 0.0f), true, ImGuiWindowFlags_HorizontalScrollbar);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float availW = std::max(560.0f, ImGui::GetContentRegionAvail().x);
        const float trackX = origin.x + kLeftColW;
        const float trackW = std::max(260.0f, availW - kLeftColW - 12.0f);
        const int numLayers = static_cast<int>(m_editingDesc.Layers.size());
        const float totalH = kRulerH + static_cast<float>(numLayers) * kRowH + 8.0f;

        // Ruler background & vertical grid ticks
        dl->AddRectFilled(ImVec2(trackX, origin.y), ImVec2(trackX + trackW, origin.y + kRulerH), IM_COL32(22, 26, 36, 255));
        constexpr int kTicks = 8;
        for (int t = 0; t <= kTicks; ++t)
        {
            const float ratio = static_cast<float>(t) / static_cast<float>(kTicks);
            const float gx = trackX + ratio * trackW;
            dl->AddLine(ImVec2(gx, origin.y), ImVec2(gx, origin.y + totalH), IM_COL32(55, 65, 82, 110), 1.0f);
            char tBuf[16]{};
            std::snprintf(tBuf, sizeof(tBuf), "%.2fs", ratio * maxTimelineSec);
            dl->AddText(ImVec2(gx + 3.0f, origin.y + 4.0f), IM_COL32(165, 180, 200, 220), tBuf);
        }

        // Layer rows
        for (int i = 0; i < numLayers; ++i)
        {
            auto& l = m_editingDesc.Layers[static_cast<std::size_t>(i)];
            const float rowY = origin.y + kRulerH + static_cast<float>(i) * kRowH;
            const bool isSel = (i == m_selectedLayerIndex);
            const bool isSolo = (m_soloLayerIndex == i);
            const bool isEffectiveOn = (m_soloLayerIndex >= 0) ? isSolo : l.Enabled;

            // Row background stripe
            const ImU32 rowBg = isSel
                ? IM_COL32(34, 52, 76, 210)
                : ((i % 2 == 0) ? IM_COL32(20, 23, 30, 180) : IM_COL32(26, 30, 39, 180));
            dl->AddRectFilled(ImVec2(origin.x, rowY), ImVec2(origin.x + availW, rowY + kRowH - 1.0f), rowBg);

            // Color swatch bar on far left
            dl->AddRectFilled(ImVec2(origin.x + 2.0f, rowY + 3.0f), ImVec2(origin.x + 7.0f, rowY + kRowH - 4.0f), Vec4ToU32(l.StartColor, 1.0f));

            // Left controls: Mute [表示] / Solo [S] / Selectable Name
            ImGui::PushID(i);
            ImGui::SetCursorScreenPos(ImVec2(origin.x + 12.0f, rowY + 4.0f));

            const bool pushedMuted = !l.Enabled;
            if (pushedMuted) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.32f, 0.22f, 0.22f, 0.85f));
            if (ImGui::SmallButton(l.Enabled ? "ON" : "OFF"))
            {
                l.Enabled = !l.Enabled;
                outModified = true;
            }
            if (pushedMuted) ImGui::PopStyleColor();
            HelpTooltip("このレイヤーの表示 ON/OFF を切り替えます");

            ImGui::SameLine(0.0f, 3.0f);
            if (isSolo) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.86f, 0.62f, 0.14f, 1.0f));
            if (ImGui::SmallButton("S"))
            {
                m_soloLayerIndex = isSolo ? -1 : i;
                ParticlePass.Clear();
                SpawnPreviewWithSoloFilter(ParticlePass, previewPos, previewDir);
            }
            if (isSolo) ImGui::PopStyleColor();
            HelpTooltip("ソロ再生: このレイヤー1つだけを単体確認します");

            ImGui::SameLine(0.0f, 5.0f);
            char rowLabel[128]{};
            std::snprintf(rowLabel, sizeof(rowLabel), "%s (%s)", l.LayerName.c_str(), ShapeJapaneseName(l.Shape));
            if (ImGui::Selectable(rowLabel, isSel, 0, ImVec2(kLeftColW - 88.0f, kRowH - 6.0f)))
            {
                m_selectedLayerIndex = i;
            }

            // Right side: Draggable Timing Bar [Delay .. Delay + LifetimeMax]
            const float x0 = trackX + std::clamp(l.Delay / maxTimelineSec, 0.0f, 1.0f) * trackW;
            const float x1 = trackX + std::clamp((l.Delay + std::max(0.03f, l.LifetimeMax)) / maxTimelineSec, 0.0f, 1.0f) * trackW;
            const float barW = std::max(14.0f, x1 - x0);
            const ImVec2 bMin(x0, rowY + 4.0f);
            const ImVec2 bMax(x0 + barW, rowY + kRowH - 5.0f);

            const ImU32 barCol = isEffectiveOn
                ? Vec4ToU32(l.StartColor, isSel ? 0.92f : 0.72f)
                : IM_COL32(90, 95, 105, 110);
            dl->AddRectFilled(bMin, bMax, barCol, 4.0f);
            dl->AddRect(bMin, bMax, isSel ? IM_COL32(255, 255, 255, 230) : IM_COL32(20, 24, 32, 200), 4.0f, 0, isSel ? 1.8f : 1.0f);

            // Resize handle on right edge
            const ImVec2 hMin(bMax.x - 6.0f, bMin.y + 2.0f);
            const ImVec2 hMax(bMax.x - 1.0f, bMax.y - 2.0f);
            dl->AddRectFilled(hMin, hMax, IM_COL32(255, 255, 255, 210), 2.0f);

            // Bar caption (Delay + SpawnCount)
            char barTxt[48]{};
            std::snprintf(barTxt, sizeof(barTxt), "+%.2fs (%u粒)", l.Delay, l.SpawnCount);
            dl->AddText(ImVec2(bMin.x + 5.0f, bMin.y + 2.0f), IM_COL32(10, 14, 20, 240), barTxt);

            // Invisible interactive button over the bar for click/drag
            ImGui::SetCursorScreenPos(bMin);
            ImGui::InvisibleButton("##BarDrag", ImVec2(barW, bMax.y - bMin.y));
            if (ImGui::IsItemHovered())
            {
                const float mx = ImGui::GetIO().MousePos.x;
                ImGui::SetMouseCursor((mx >= bMax.x - 8.0f) ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_Hand);
                ImGui::BeginTooltip();
                ImGui::Text("%s (%s)", l.LayerName.c_str(), ShapeJapaneseName(l.Shape));
                ImGui::Text("開始遅延: %.3f秒  |  寿命: %.2f〜%.2f秒  |  %u粒", l.Delay, l.LifetimeMin, l.LifetimeMax, l.SpawnCount);
                ImGui::TextDisabled("ドラッグ: 開始タイミング移動 / 右端ドラッグ: 寿命の長さを変更");
                ImGui::EndTooltip();
            }
            if (ImGui::IsItemActivated())
            {
                m_selectedLayerIndex = i;
                m_dragLayerIndex = i;
                m_dragOrigDelay = l.Delay;
                m_dragOrigLifeMax = l.LifetimeMax;
                m_dragStartMouseX = ImGui::GetIO().MousePos.x;
                m_dragMode = (m_dragStartMouseX >= bMax.x - 8.0f) ? 2 : 1;
            }
            if (m_dragLayerIndex == i && ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                const float deltaSec = ((ImGui::GetIO().MousePos.x - m_dragStartMouseX) / trackW) * maxTimelineSec;
                if (m_dragMode == 1)
                {
                    l.Delay = std::clamp(m_dragOrigDelay + deltaSec, 0.0f, 1.5f);
                    outModified = true;
                }
                else if (m_dragMode == 2)
                {
                    const float newMax = std::clamp(m_dragOrigLifeMax + deltaSec, 0.05f, 4.0f);
                    const float ratio = (m_dragOrigLifeMax > 0.01f) ? (l.LifetimeMin / m_dragOrigLifeMax) : 0.7f;
                    l.LifetimeMax = newMax;
                    l.LifetimeMin = std::clamp(newMax * std::clamp(ratio, 0.35f, 1.0f), 0.04f, newMax);
                    outModified = true;
                }
            }
            if (m_dragLayerIndex == i && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                m_dragLayerIndex = -1;
                m_dragMode = 0;
            }

            ImGui::PopID();
        }

        // Animated loop playhead line
        if (m_loopPreview)
        {
            const float playRatio = std::clamp(m_loopTimerSec / maxTimelineSec, 0.0f, 1.0f);
            const float px = trackX + playRatio * trackW;
            dl->AddLine(ImVec2(px, origin.y), ImVec2(px, origin.y + totalH), IM_COL32(255, 220, 75, 220), 2.0f);
        }

        // Reserve canvas height
        ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + totalH));
        ImGui::Dummy(ImVec2(availW, 4.0f));
        ImGui::EndChild();

        ImGui::End();
    }

    //=========================================================================
    // RIGHT PANE: Artist-Friendly Visual Layer Inspector
    //=========================================================================
    void VFXEditorWindow::DrawInspectorPanel(
        Engine::Rendering::ParticlePass& ParticlePass,
        Engine::Rendering::TrailPass& TrailPass,
        const System::Math::Vector3& previewPos,
        const System::Math::Vector3& previewDir,
        bool& outModified)
    {
        if (!ImGui::Begin(WinId::VFXInspector))
        {
            ImGui::End();
            return;
        }

        if (m_editingDesc.Layers.empty())
        {
            m_editingDesc.Layers.push_back(Engine::Rendering::VFXLayerDesc{});
        }
        m_selectedLayerIndex = std::clamp(m_selectedLayerIndex, 0, static_cast<int>(m_editingDesc.Layers.size()) - 1);
        auto& layer = m_editingDesc.Layers[static_cast<std::size_t>(m_selectedLayerIndex)];

        // Layer Header Bar
        char nameBuf[64]{};
        std::snprintf(nameBuf, sizeof(nameBuf), "%s", layer.LayerName.c_str());
        ImGui::SetNextItemWidth(-108.0f);
        if (ImGui::InputText("##LayerName", nameBuf, sizeof(nameBuf)))
        {
            layer.LayerName = nameBuf;
            outModified = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("この層だけ発射", ImVec2(-1.0f, 0.0f)))
        {
            ParticlePass.Clear();
            SpawnSingleLayerPreview(m_selectedLayerIndex, ParticlePass, previewPos, previewDir);
        }
        HelpTooltip("選択しているこのレイヤー1つだけをテスト発射して確認します");

        ImGui::Separator();

        if (ImGui::BeginTabBar("##VfxInspectorTabs"))
        {
            //-----------------------------------------------------------------
            // TAB 1: 見た目・色 (Visual Shape Cards + Color Palette + Curves)
            //-----------------------------------------------------------------
            if (ImGui::BeginTabItem("見た目・色"))
            {
                ImGui::TextDisabled("粒のかたち (クリックで変更)");
                const float availW = ImGui::GetContentRegionAvail().x;
                const float cardW = std::max(54.0f, (availW - 4.0f * 4.0f) / 5.0f);
                constexpr float kCardH = 54.0f;

                ImDrawList* dl = ImGui::GetWindowDrawList();
                for (int s = 0; s < 5; ++s)
                {
                    if (s > 0) ImGui::SameLine(0.0f, 4.0f);
                    const auto shape = static_cast<Engine::Rendering::ParticleShape>(s);
                    const bool isSel = (layer.Shape == shape);
                    const ImVec2 p0 = ImGui::GetCursorScreenPos();
                    const ImVec2 p1(p0.x + cardW, p0.y + kCardH);

                    ImGui::PushID(s + 100);
                    if (ImGui::InvisibleButton("##ShapeCard", ImVec2(cardW, kCardH)))
                    {
                        layer.Shape = shape;
                        outModified = true;
                    }
                    const bool hovered = ImGui::IsItemHovered();
                    HelpTooltip(ShapeHintText(shape));
                    ImGui::PopID();

                    const ImU32 bg = isSel
                        ? IM_COL32(34, 68, 98, 255)
                        : (hovered ? IM_COL32(42, 50, 66, 255) : IM_COL32(26, 30, 40, 255));
                    const ImU32 border = isSel ? IM_COL32(90, 210, 255, 255) : IM_COL32(62, 72, 90, 200);
                    dl->AddRectFilled(p0, p1, bg, 6.0f);
                    dl->AddRect(p0, p1, border, 6.0f, 0, isSel ? 2.0f : 1.0f);

                    const ImU32 iconCol = isSel ? Vec4ToU32(layer.StartColor, 1.0f) : IM_COL32(205, 218, 235, 230);
                    DrawShapeVectorIcon(dl, ImVec2(p0.x + cardW * 0.5f, p0.y + 21.0f), 13.0f, shape, iconCol);

                    const char* lbl = ShapeJapaneseName(shape);
                    const ImVec2 tSz = ImGui::CalcTextSize(lbl);
                    dl->AddText(ImVec2(p0.x + (cardW - tSz.x) * 0.5f, p1.y - 17.0f),
                        isSel ? IM_COL32(240, 250, 255, 255) : IM_COL32(175, 188, 205, 230), lbl);
                }

                ImGui::Spacing();
                ImGui::Separator();

                // One-Click Attribute Color Palettes
                ImGui::TextDisabled("属性カラー 1クリック設定");
                for (int pi = 0; pi < static_cast<int>(IM_ARRAYSIZE(kColorPalettes)); ++pi)
                {
                    if (pi > 0) ImGui::SameLine(0.0f, 4.0f);
                    const auto& pal = kColorPalettes[pi];
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(pal.StartCol.X * 0.60f, pal.StartCol.Y * 0.60f, pal.StartCol.Z * 0.60f, 0.92f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(pal.StartCol.X * 0.85f, pal.StartCol.Y * 0.85f, pal.StartCol.Z * 0.85f, 1.0f));
                    if (ImGui::SmallButton(pal.Label))
                    {
                        layer.StartColor = pal.StartCol;
                        layer.EndColor = pal.EndCol;
                        layer.EmissiveMultiplier = pal.Emissive;
                        layer.AdditiveBlend = pal.Additive;
                        outModified = true;
                    }
                    ImGui::PopStyleColor(2);
                }

                // Live Color Gradient Bar (Start -> End)
                {
                    const ImVec2 g0 = ImGui::GetCursorScreenPos();
                    const float gw = ImGui::GetContentRegionAvail().x;
                    const ImVec2 g1(g0.x + gw, g0.y + 18.0f);
                    dl->AddRectFilledMultiColor(
                        g0, g1,
                        Vec4ToU32(layer.StartColor, 1.0f),
                        Vec4ToU32(layer.EndColor, 1.0f),
                        Vec4ToU32(layer.EndColor, 1.0f),
                        Vec4ToU32(layer.StartColor, 1.0f));
                    dl->AddRect(g0, g1, IM_COL32(95, 110, 130, 200), 3.0f);
                    ImGui::Dummy(ImVec2(gw, 20.0f));
                }

                const ImGuiColorEditFlags colFlags = ImGuiColorEditFlags_PickerHueWheel | ImGuiColorEditFlags_AlphaBar;
                outModified |= ImGui::ColorEdit4("出た瞬間の色", &layer.StartColor.X, colFlags);
                outModified |= ImGui::ColorEdit4("消える時の色", &layer.EndColor.X, colFlags);

                outModified |= ImGui::SliderFloat("光り具合 (HDR発光)", &layer.EmissiveMultiplier, 0.2f, 8.0f, "%.2f");
                HelpTooltip("値を上げるほどHDRブルームで眩しく光ります (通常1.0 / 強発光3.5〜5.5)");

                // Blend mode 2-pill toggle
                ImGui::TextDisabled("合成タイプ:");
                ImGui::SameLine();
                const bool wasAdditive = layer.AdditiveBlend;
                if (wasAdditive) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.50f, 0.84f, 1.0f));
                if (ImGui::SmallButton("光らせる (加算)")) { layer.AdditiveBlend = true; outModified = true; }
                if (wasAdditive) ImGui::PopStyleColor();
                ImGui::SameLine(0.0f, 4.0f);
                const bool wasAlpha = !layer.AdditiveBlend;
                if (wasAlpha) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.50f, 0.84f, 1.0f));
                if (ImGui::SmallButton("煙・霧 (通常)")) { layer.AdditiveBlend = false; outModified = true; }
                if (wasAlpha) ImGui::PopStyleColor();

                ImGui::Separator();

                // Size Curve Preview + Sliders
                ImGui::TextDisabled("大きさの変化 (開始 → 終了)");
                {
                    const ImVec2 c0 = ImGui::GetCursorScreenPos();
                    const float cw = ImGui::GetContentRegionAvail().x;
                    constexpr float ch = 36.0f;
                    const ImVec2 c1(c0.x + cw, c0.y + ch);
                    dl->AddRectFilled(c0, c1, IM_COL32(18, 22, 30, 220), 4.0f);
                    dl->AddRect(c0, c1, IM_COL32(60, 70, 88, 180), 4.0f);
                    const float maxS = std::max({ 0.5f, layer.StartSize, layer.EndSize });
                    ImVec2 prev{};
                    for (int k = 0; k <= 24; ++k)
                    {
                        const float u = static_cast<float>(k) / 24.0f;
                        const float su = layer.EaseOutScale ? (1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u)) : u;
                        const float sz = layer.StartSize + (layer.EndSize - layer.StartSize) * su;
                        const ImVec2 pt(c0.x + 6.0f + u * (cw - 12.0f), c1.y - 4.0f - (sz / maxS) * (ch - 8.0f));
                        if (k > 0) dl->AddLine(prev, pt, IM_COL32(95, 215, 255, 240), 2.0f);
                        prev = pt;
                    }
                    ImGui::Dummy(ImVec2(cw, ch + 2.0f));
                }

                outModified |= ImGui::SliderFloat("開始サイズ (m)", &layer.StartSize, 0.01f, 4.0f, "%.2f");
                outModified |= ImGui::SliderFloat("終了サイズ (m)", &layer.EndSize, 0.0f, 4.5f, "%.2f");
                outModified |= ImGui::Checkbox("最初に一気に広がる (衝撃波向け)", &layer.EaseOutScale);

                ImGui::Separator();

                // Context-aware shape parameters (plain Japanese labels per shape!)
                ImGui::TextDisabled("かたちの微調整 (%s)", ShapeJapaneseName(layer.Shape));
                if (layer.Shape == Engine::Rendering::ParticleShape::ShockRing)
                {
                    outModified |= ImGui::SliderFloat("リングの太さ", &layer.ShapeParam, 0.04f, 0.55f, "%.2f");
                    static constexpr const char* kRingModes[] = { "カメラ正面", "地面に水平" };
                    int rm = (layer.AngleMode == Engine::Rendering::VFXAngleMode::RingHorizontal) ? 1 : 0;
                    if (ImGui::Combo("リングの向き", &rm, kRingModes, 2))
                    {
                        layer.AngleMode = (rm == 1) ? Engine::Rendering::VFXAngleMode::RingHorizontal : Engine::Rendering::VFXAngleMode::Random;
                        outModified = true;
                    }
                }
                else if (layer.Shape == Engine::Rendering::ParticleShape::SlashFlare)
                {
                    outModified |= ImGui::SliderFloat("斬撃の細長さ", &layer.AspectRatio, 1.0f, 10.0f, "%.1f");
                    outModified |= ImGui::SliderFloat("刃の鋭さ", &layer.ShapeParam, 0.05f, 1.5f, "%.2f");
                    static constexpr const char* kSlashModes[] = { "ランダム角度", "斜め一閃", "十字クロス", "3本爪ひっかき" };
                    int sm = std::clamp(static_cast<int>(layer.AngleMode), 0, 3);
                    if (ImGui::Combo("斬撃の配置", &sm, kSlashModes, 4))
                    {
                        layer.AngleMode = static_cast<Engine::Rendering::VFXAngleMode>(sm);
                        outModified = true;
                    }
                }
                else if (layer.Shape == Engine::Rendering::ParticleShape::SparkStreak)
                {
                    outModified |= ImGui::SliderFloat("火花の長さ", &layer.AspectRatio, 1.0f, 10.0f, "%.1f");
                    outModified |= ImGui::Checkbox("飛ぶ方向へ自動で向ける", &layer.AlignToVelocity);
                }
                else if (layer.Shape == Engine::Rendering::ParticleShape::CrossStar)
                {
                    outModified |= ImGui::SliderFloat("光芒の細さ", &layer.ShapeParam, 0.05f, 1.2f, "%.2f");
                    outModified |= ImGui::SliderFloat("縦横バランス", &layer.AspectRatio, 0.5f, 4.0f, "%.2f");
                }
                else
                {
                    outModified |= ImGui::SliderFloat("消え際のぼかし", &layer.DissolveStrength, 0.0f, 1.5f, "%.2f");
                }

                ImGui::EndTabItem();
            }

            //-----------------------------------------------------------------
            // TAB 2: 動き・発生 (Emitter Count, Speed, Gravity, Spread)
            //-----------------------------------------------------------------
            if (ImGui::BeginTabItem("動き・発生"))
            {
                int spawnCount = static_cast<int>(layer.SpawnCount);
                if (ImGui::SliderInt("1回に出る粒の数", &spawnCount, 1, 256))
                {
                    layer.SpawnCount = static_cast<Engine::u32>(std::max(1, spawnCount));
                    outModified = true;
                }
                HelpTooltip("1回の発生で同時に飛び出すパーティクル数です");

                outModified |= ImGui::SliderFloat("連続湧き (/秒・0で単発)", &m_editingDesc.SpawnRatePerSec, 0.0f, 30.0f, "%.1f");
                HelpTooltip("0にするとヒット用の単発バースト、1以上にするとオーラのように連続発生します");

                ImGui::Separator();
                outModified |= ImGui::SliderFloat("発生の遅れ (秒)", &layer.Delay, 0.0f, 1.0f, "%.3fs");
                HelpTooltip("下のタイムラインのバーを左右にドラッグしても調整できます");
                outModified |= ImGui::DragFloatRange2("消えるまでの時間 (秒)", &layer.LifetimeMin, &layer.LifetimeMax, 0.01f, 0.04f, 4.0f, "最小 %.2fs", "最大 %.2fs");

                ImGui::Separator();
                outModified |= ImGui::DragFloatRange2("飛び散る速さ (m/s)", &layer.SpeedMin, &layer.SpeedMax, 0.05f, 0.0f, 25.0f, "遅 %.1f", "速 %.1f");
                outModified |= ImGui::SliderFloat("重力 (-で落下 / +で上昇)", &layer.Gravity, -25.0f, 10.0f, "%.1f");
                outModified |= ImGui::SliderFloat("空気抵抗 (減速の強さ)", &layer.Drag, 0.0f, 10.0f, "%.1f");
                HelpTooltip("大きくすると最初に勢いよく飛び出して空中でフワッと止まります");

                ImGui::Separator();
                outModified |= ImGui::SliderFloat("発生位置の広がり (m)", &layer.SpawnRadius, 0.0f, 2.0f, "%.2f");
                outModified |= ImGui::SliderFloat("方向へのまとまり度", &layer.DirectionBias, 0.0f, 1.0f, "%.2f");
                HelpTooltip("0=全方向に均等飛び散り / 1=攻撃方向へまっすぐ噴出");

                ImGui::EndTabItem();
            }

            //-----------------------------------------------------------------
            // TAB 3: 剣閃トレイル
            //-----------------------------------------------------------------
            if (ImGui::BeginTabItem("剣閃トレイル"))
            {
                ImGui::TextWrapped("剣を振ったときに残る光の帯（リボン）の見た目を確認できます。");
                ImGui::Spacing();
                ImGui::ColorEdit4("軌跡カラー", &m_previewTrailColor.X, ImGuiColorEditFlags_PickerHueWheel | ImGuiColorEditFlags_AlphaBar);
                ImGui::SliderFloat("発光強度 (HDR)", &m_previewTrailEmissive, 0.5f, 8.0f, "%.2f");
                ImGui::SliderFloat("軌跡の幅 (m)", &m_previewTrailWidth, 0.3f, 2.5f, "%.2f");
                ImGui::Spacing();
                if (ImGui::Button("▶ 剣閃トレイルをテスト再生", ImVec2(-1.0f, 32.0f)))
                {
                    m_previewTrailActive = true;
                    m_previewTrailTimer = 0.0f;
                    TrailPass.EndCurrentTrail();
                }
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }

        ImGui::End();
    }

    //=========================================================================
    // MAIN UPDATE & 3-PANE DISPATCH
    //=========================================================================
    void VFXEditorWindow::DrawAndUpdate(
        float deltaTimeSec,
        bool drawWindow,
        const Game::CharacterLibrary& characterLibrary,
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera,
        Engine::Rendering::ParticlePass& ParticlePass,
        Engine::Rendering::TrailPass& TrailPass)
    {
        const float scaledDt = deltaTimeSec * GetPreviewTimeScale();
        const System::Math::Vector3 previewPos = ResolvePreviewPosition(world);
        const System::Math::Vector3 previewDir = ResolvePreviewDirection();

        if (m_loopPreview && m_hasLoadedAsset && scaledDt > 0.0f)
        {
            const float interval = (m_editingDesc.SpawnRatePerSec > 0.1f)
                ? (1.0f / m_editingDesc.SpawnRatePerSec)
                : std::max(0.08f, m_loopIntervalSec);
            m_loopTimerSec += scaledDt;
            if (m_loopTimerSec >= interval)
            {
                m_loopTimerSec = 0.0f;
                SpawnPreviewWithSoloFilter(ParticlePass, previewPos, previewDir);
            }
        }

        if (m_previewTrailActive && scaledDt > 0.0f)
        {
            m_previewTrailTimer += scaledDt;
            constexpr float kPreviewDuration = 0.36f;
            const float t = std::clamp(m_previewTrailTimer / kPreviewDuration, 0.0f, 1.0f);
            const float angle = -1.6f + t * 3.2f;
            const System::Math::Vector3 baseWS{
                previewPos.X + std::sin(angle) * 0.45f,
                previewPos.Y - 0.10f + std::cos(angle) * 0.18f,
                previewPos.Z + std::cos(angle) * 0.45f
            };
            const System::Math::Vector3 tipWS{
                previewPos.X + std::sin(angle) * 1.45f,
                previewPos.Y + 0.12f + std::cos(angle) * 0.35f,
                previewPos.Z + std::cos(angle) * 1.45f
            };
            TrailPass.AddSample(baseWS, tipWS, m_previewTrailColor, m_previewTrailEmissive, m_previewTrailWidth, 0.26f);

            if (m_previewTrailTimer >= kPreviewDuration)
            {
                m_previewTrailActive = false;
                TrailPass.EndCurrentTrail();
            }
        }

        if (!drawWindow)
        {
            return;
        }

        if (m_editingDesc.Layers.empty())
        {
            m_editingDesc.Layers.push_back(Engine::Rendering::VFXLayerDesc{});
        }
        m_selectedLayerIndex = std::clamp(m_selectedLayerIndex, 0, static_cast<int>(m_editingDesc.Layers.size()) - 1);

        bool modified = false;
        DrawLibraryPanel(characterLibrary, world, camera, ParticlePass, TrailPass, previewPos, previewDir);
        DrawTimelinePanel(ParticlePass, previewPos, previewDir, modified);
        DrawInspectorPanel(ParticlePass, TrailPass, previewPos, previewDir, modified);

        if (modified && !m_selectedAssetPath.empty())
        {
            auto& layer = m_editingDesc.Layers[static_cast<std::size_t>(m_selectedLayerIndex)];
            layer.LifetimeMax = std::max(layer.LifetimeMin, layer.LifetimeMax);
            layer.SpeedMax = std::max(layer.SpeedMin, layer.SpeedMax);
            ParticlePass.SetCachedEffectDesc(m_selectedAssetPath, m_editingDesc);
            m_dirtyUnsaved = true;
        }
    }
} // namespace Editor

#endif // WITH_EDITOR
