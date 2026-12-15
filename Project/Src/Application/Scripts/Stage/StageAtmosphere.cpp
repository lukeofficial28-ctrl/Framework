#include "Application/Scripts/Stage/StageDirector.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>

namespace Game
{
    void StageDirector::DrawEnergyBarriers(
        const Engine::Scene::World& world,
        Engine::Rendering::DebugPass& DebugPass,
        Engine::f32 timeSec) const
    {
        if (!m_loaded) return;

        auto drawLaserPanel = [&](
            const System::Math::Vector3& center,
            const System::Math::Vector3& halfExtents,
            const System::Math::Vector4& frameColor,
            const System::Math::Vector4& gridColor,
            bool isGateLock)
        {
            const bool alongX = (halfExtents.X >= halfExtents.Z);
            const Engine::f32 span = alongX ? halfExtents.X : halfExtents.Z;
            const Engine::f32 h = halfExtents.Y;

            // Clamp panel display height so perimeter fences look sleek (approx 3.4m tall from floor)
            // while locked gates stand tall and unmistakable
            const Engine::f32 yBot = center.Y - h;
            const Engine::f32 yTop = isGateLock ? (center.Y + h * 0.65f) : (yBot + std::min(h * 2.0f, 3.6f));

            auto pt = [&](Engine::f32 u, Engine::f32 y) -> System::Math::Vector3
            {
                return alongX
                    ? System::Math::Vector3{ center.X + u, y, center.Z }
                    : System::Math::Vector3{ center.X, y, center.Z + u };
            };

            // Outer glowing frame
            DebugPass.DrawLine(pt(-span, yBot), pt(+span, yBot), frameColor, true);
            DebugPass.DrawLine(pt(-span, yTop), pt(+span, yTop), frameColor, true);
            DebugPass.DrawLine(pt(-span, yBot), pt(-span, yTop), frameColor, true);
            DebugPass.DrawLine(pt(+span, yBot), pt(+span, yTop), frameColor, true);

            if (isGateLock)
            {
                // Locked Gate: crisp amber-gold energy barrier lattice (no noisy X wires)
                const int hLines = 5;
                for (int i = 1; i < hLines; ++i)
                {
                    const Engine::f32 t = static_cast<Engine::f32>(i) / static_cast<Engine::f32>(hLines);
                    const Engine::f32 y = yBot + (yTop - yBot) * t;
                    DebugPass.DrawLine(pt(-span, y), pt(+span, y), gridColor, true);
                }
                const int vCount = std::max(3, static_cast<int>(std::round((span * 2.0f) / 1.4f)));
                for (int i = 1; i < vCount; ++i)
                {
                    const Engine::f32 u = -span + (2.0f * span) * (static_cast<Engine::f32>(i) / static_cast<Engine::f32>(vCount));
                    DebugPass.DrawLine(pt(u, yBot), pt(u, yTop), gridColor, true);
                }
                const Engine::f32 scanT = std::fmod(timeSec * 0.45f, 1.0f);
                const Engine::f32 scanY = yBot + (yTop - yBot) * scanT;
                const System::Math::Vector4 scanCol{ 1.0f, 0.90f, 0.42f, 0.95f };
                DebugPass.DrawLine(pt(-span, scanY), pt(+span, scanY), scanCol, true);
            }
            else
            {
                // Perimeter EnergyWall: sleek minimal top/bottom cyan border frame (zero visual clutter!)
                const Engine::f32 midY = yBot + (yTop - yBot) * 0.5f;
                DebugPass.DrawLine(pt(-span, midY), pt(+span, midY), gridColor, true);
            }
        };

        // 1. Draw all 32 perimeter EnergyWalls (Blue Area walls, White corners, Green bridge rails)
        const Engine::f32 pulse = 0.82f + 0.18f * std::sin(timeSec * 2.4f);
        for (const auto& wall : m_energyWalls)
        {
            const System::Math::Vector4 frame{
                wall.Color.X * 0.85f * pulse,
                wall.Color.Y * 0.85f * pulse,
                wall.Color.Z * 0.85f * pulse,
                0.78f
            };
            const System::Math::Vector4 grid{
                wall.Color.X * 0.48f * pulse,
                wall.Color.Y * 0.48f * pulse,
                wall.Color.Z * 0.48f * pulse,
                0.45f
            };
            drawLaserPanel(wall.Position, wall.HalfExtents, frame, grid, false);
        }

        // 2. Draw all currently locked StageBarrier passage gates
        const Engine::f32 gatePulse = 0.78f + 0.22f * std::sin(timeSec * 5.2f);
        for (const auto& link : m_barriers)
        {
            const auto* ent = link.EntityId.IsValid() ? world.FindEntity(link.EntityId) : world.FindEntityByName(link.EntityName);
            if (!ent || !ent->Active || !ent->BoxCollider.Enabled)
            {
                continue;
            }
            const System::Math::Vector3 half{
                link.Size.X * 0.5f,
                link.Size.Y * 0.5f,
                link.Size.Z * 0.5f
            };
            const System::Math::Vector4 frame{
                std::min(1.0f, link.Color.X * 1.15f * gatePulse),
                std::min(1.0f, link.Color.Y * 0.55f * gatePulse),
                std::min(1.0f, link.Color.Z * 0.35f * gatePulse),
                0.95f
            };
            const System::Math::Vector4 grid{
                link.Color.X * 0.85f * gatePulse,
                link.Color.Y * 0.38f * gatePulse,
                link.Color.Z * 0.22f * gatePulse,
                0.70f
            };
            drawLaserPanel(link.Position, half, frame, grid, true);
        }
    }

    void StageDirector::SubmitHexBarriers(
        const Engine::Scene::World& world,
        Engine::Rendering::HexBarrierPass& hexPass) const
    {
        if (!m_loaded) return;

        // 1. Perimeter EnergyWalls -> Translucent Cyan Hexagonal Honeycomb Walls (Screenshot 4!)
        for (const auto& wall : m_energyWalls)
        {
            const bool alongX = (wall.HalfExtents.X >= wall.HalfExtents.Z);
            const Engine::f32 span = alongX ? wall.HalfExtents.X : wall.HalfExtents.Z;
            const Engine::f32 yBot = wall.Position.Y - wall.HalfExtents.Y;
            const Engine::f32 visH = std::min(wall.HalfExtents.Y * 2.0f, 5.2f);
            const Engine::f32 halfH = visH * 0.5f;

            Engine::Rendering::HexBarrierPanel panel{};
            panel.Center = { wall.Position.X, yBot + halfH, wall.Position.Z };
            panel.RightHalfSpan = alongX
                ? System::Math::Vector3{ span, 0.0f, 0.0f }
                : System::Math::Vector3{ 0.0f, 0.0f, span };
            panel.UpHalfSpan = { 0.0f, halfH, 0.0f };
            const bool hasJsonCol = (wall.Color.X + wall.Color.Y + wall.Color.Z) > 0.05f;
            panel.Color = hasJsonCol ? wall.Color : System::Math::Vector3{ 0.22f, 0.78f, 1.00f };
            panel.Opacity = 0.72f;
            panel.IsGateLock = false;
            panel.HexScale = 0.82f;
            panel.GlowIntensity = 1.45f;
            hexPass.Submit(panel);
        }

        // 2. Locked Passage Barriers -> Intense Golden-Amber Hexagonal Honeycomb Gates (Screenshots 4 & 6!)
        for (const auto& link : m_barriers)
        {
            const auto* ent = link.EntityId.IsValid() ? world.FindEntity(link.EntityId) : world.FindEntityByName(link.EntityName);
            if (!ent || !ent->Active || !ent->BoxCollider.Enabled)
            {
                continue;
            }
            const bool alongX = (link.Size.X >= link.Size.Z);
            const Engine::f32 halfW = (alongX ? link.Size.X : link.Size.Z) * 0.5f;
            const Engine::f32 yBot = link.Position.Y - link.Size.Y * 0.5f;
            const Engine::f32 visH = std::min(link.Size.Y, 6.4f);
            const Engine::f32 halfH = visH * 0.5f;

            Engine::Rendering::HexBarrierPanel panel{};
            panel.Center = { link.Position.X, yBot + halfH, link.Position.Z };
            panel.RightHalfSpan = alongX
                ? System::Math::Vector3{ halfW, 0.0f, 0.0f }
                : System::Math::Vector3{ 0.0f, 0.0f, halfW };
            panel.UpHalfSpan = { 0.0f, halfH, 0.0f };
            panel.Color = { 1.00f, 0.72f, 0.16f };
            panel.Opacity = 0.90f;
            panel.IsGateLock = true;
            panel.HexScale = 0.95f;
            panel.GlowIntensity = 2.15f;
            hexPass.Submit(panel);
        }
    }

    void StageDirector::UpdateEnvironmentAtmosphere(
        Engine::f32 deltaTimeSec,
        Engine::Scene::World& world,
        const Engine::Rendering::SceneCamera& camera,
        Engine::Rendering::ParticlePass& ParticlePass,
        Engine::Rendering::ArcBoltPass& arcBoltPass,
        Engine::Audio::AudioManager* audioManager)
    {
        if (!m_loaded || deltaTimeSec <= 0.0f)
        {
            return;
        }
        const Engine::f32 dt = std::min(deltaTimeSec, 0.1f);
        m_atmosphereTimeSec += dt;

        auto nextRand01 = [this]() noexcept -> Engine::f32
        {
            m_atmosphereRng = m_atmosphereRng * 1664525u + 1013904223u;
            return static_cast<Engine::f32>((m_atmosphereRng >> 8) & 0x00FFFFFFu) / static_cast<Engine::f32>(0x01000000u);
        };

        // Determine focus point (Player in Play mode, Camera look area in Editor)
        System::Math::Vector3 focusPos = camera.Position;
        if (const auto* player = world.FindEntityByName("PlayerCharacter"))
        {
            if (player->Active)
            {
                const Engine::f32 cdx = player->Transform.Position.X - camera.Position.X;
                const Engine::f32 cdz = player->Transform.Position.Z - camera.Position.Z;
                if (cdx * cdx + cdz * cdz < 36.0f * 36.0f)
                {
                    focusPos = player->Transform.Position;
                }
            }
        }

        // 1. World-placed ruined fires, rising smoke plumes, embers & sparking conduits
        for (auto& em : m_ambientVfxEmitters)
        {
            const Engine::f32 dx = em.Position.X - focusPos.X;
            const Engine::f32 dy = em.Position.Y - focusPos.Y;
            const Engine::f32 dz = em.Position.Z - focusPos.Z;
            if (dx * dx + dy * dy + dz * dz > em.ActiveRange * em.ActiveRange)
            {
                continue;
            }
            em.TimerSec -= dt;
            if (em.TimerSec <= 0.0f)
            {
                em.TimerSec = em.IntervalSec * (0.75f + 0.50f * nextRand01());
                ParticlePass.SpawnEffect(em.VfxPath, em.Position, em.Direction);
            }
        }

        // 2. Crackling GPU electric lightning arcs jumping across damaged cyber conduits
        for (auto& arc : m_ambientArcEmitters)
        {
            const Engine::f32 dx = arc.StartPos.X - focusPos.X;
            const Engine::f32 dy = arc.StartPos.Y - focusPos.Y;
            const Engine::f32 dz = arc.StartPos.Z - focusPos.Z;
            if (dx * dx + dy * dy + dz * dz > arc.ActiveRange * arc.ActiveRange)
            {
                continue;
            }
            arc.TimerSec -= dt;
            if (arc.TimerSec <= 0.0f)
            {
                arc.TimerSec = arc.IntervalSec * (0.55f + 0.90f * nextRand01());
                const System::Math::Vector3 jitterEnd{
                    arc.EndPos.X + (nextRand01() - 0.5f) * 0.45f,
                    arc.EndPos.Y + (nextRand01() - 0.5f) * 0.35f,
                    arc.EndPos.Z + (nextRand01() - 0.5f) * 0.45f
                };
                arcBoltPass.SpawnBolt(arc.StartPos, jitterEnd, arc.Color, arc.HalfWidth, arc.LifetimeSec);
                ParticlePass.SpawnEffect("Assets/VFX/vfx_env_electric_spark.json", arc.StartPos, { 0.0f, 1.0f, 0.0f });
                if (audioManager)
                {
                    const Engine::f32 distSq = dx * dx + dy * dy + dz * dz;
                    constexpr Engine::f32 kMaxSparkHearDist = 18.0f;
                    if (distSq < kMaxSparkHearDist * kMaxSparkHearDist)
                    {
                        audioManager->PlayCue3D("EnvSpark", arc.StartPos, 1.0f, 1.0f, 2.0f, kMaxSparkHearDist);
                    }
                }
            }
        }

        // 3. Ambient floating ash & drifting glowing embers around active player/camera zone
        m_ashSpawnTimerSec -= dt;
        if (m_ashSpawnTimerSec <= 0.0f && !m_ambientAshVfxPath.empty())
        {
            m_ashSpawnTimerSec = 0.24f;
            const Engine::f32 angle = nextRand01() * 6.2831853f;
            const Engine::f32 dist = 2.0f + nextRand01() * 12.0f;
            const System::Math::Vector3 ashPos{
                focusPos.X + std::cos(angle) * dist,
                focusPos.Y + 0.8f + nextRand01() * 4.8f,
                focusPos.Z + std::sin(angle) * dist
            };
            ParticlePass.SpawnEffect(m_ambientAshVfxPath, ashPos, { 0.35f, -0.25f, 0.15f });
        }

        // 4. Organic flickering for ruined fire & sparking conduit PointLights
        for (const auto& fl : m_flickerLights)
        {
            if (auto* lt = world.FindEntityByName(fl.EntityName))
            {
                if (!lt->Active || !lt->DirectionalLight.Enabled) continue;
                const Engine::f32 t = m_atmosphereTimeSec + fl.Phase;
                if (fl.IsSparkFlicker)
                {
                    const Engine::f32 burst = (std::sin(t * 17.0f) * std::sin(t * 29.0f) > 0.62f) ? 1.85f : 0.45f;
                    lt->DirectionalLight.Intensity = fl.BaseIntensity * burst;
                }
                else
                {
                    const Engine::f32 wave = 0.80f + 0.14f * std::sin(t * 7.3f) + 0.10f * std::sin(t * 15.1f) + 0.06f * std::cos(t * 23.7f);
                    lt->DirectionalLight.Intensity = fl.BaseIntensity * std::max(0.35f, wave);
                }
            }
        }
        // 5. Dynamic Battle-Tension Atmospheric Lighting (shifts subtly from serene ruins -> intense boss/enrage mood)
        {
            bool anyEnemyAlive = false;
            bool anyBossAlive = false;
            bool anyBossEnraged = false;
            for (const auto& e : world.GetEntities())
            {
                if (!e.Active || !e.Combat.IsAlive() || e.Combat.Team != Engine::Scene::CombatTeam::Enemy) continue;
                anyEnemyAlive = true;
                if (e.Combat.IsBoss)
                {
                    anyBossAlive = true;
                    if (e.Combat.IsEnraged) anyBossEnraged = true;
                }
            }
            System::Math::Vector3 tgtSky{ 0.36f, 0.45f, 0.60f };
            System::Math::Vector3 tgtGround{ 0.15f, 0.14f, 0.13f };
            if (anyBossEnraged)
            {
                tgtSky    = { 0.44f, 0.25f, 0.34f };
                tgtGround = { 0.20f, 0.11f, 0.11f };
            }
            else if (anyBossAlive)
            {
                tgtSky    = { 0.34f, 0.35f, 0.49f };
                tgtGround = { 0.16f, 0.12f, 0.13f };
            }
            else if (anyEnemyAlive)
            {
                tgtSky    = { 0.32f, 0.40f, 0.54f };
                tgtGround = { 0.14f, 0.13f, 0.13f };
            }
            auto& env = world.GetEnvironment();
            const Engine::f32 blend = std::min(1.0f, dt * 1.35f);
            env.AmbientSkyColor.X    += (tgtSky.X - env.AmbientSkyColor.X) * blend;
            env.AmbientSkyColor.Y    += (tgtSky.Y - env.AmbientSkyColor.Y) * blend;
            env.AmbientSkyColor.Z    += (tgtSky.Z - env.AmbientSkyColor.Z) * blend;
            env.AmbientGroundColor.X += (tgtGround.X - env.AmbientGroundColor.X) * blend;
            env.AmbientGroundColor.Y += (tgtGround.Y - env.AmbientGroundColor.Y) * blend;
            env.AmbientGroundColor.Z += (tgtGround.Z - env.AmbientGroundColor.Z) * blend;
        }
    }
} // namespace Game