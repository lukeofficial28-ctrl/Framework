#pragma once

namespace Engine::Rendering
{
    class ParticlePass;
    class TrailPass;
    class DebugPass;
    class HoloRingPass;
    class GhostTrailPass;
    class ArcBoltPass;
    class GroundFissurePass;
    class SpatialRiftPass;
    class AuraShellPass;
    class HexBarrierPass;
    class ParticleFormationPass;

    // Lightweight non-owning view bundling all render VFX passes so simulation and gameplay
    // APIs avoid passing 6-10 separate pass pointers and including heavy pass headers.
    struct VFXPassSet
    {
        ParticlePass* Particle = nullptr;
        TrailPass* Trail = nullptr;
        DebugPass* Debug = nullptr;
        HoloRingPass* HoloRing = nullptr;
        GhostTrailPass* GhostTrail = nullptr;
        ArcBoltPass* ArcBolt = nullptr;
        GroundFissurePass* GroundFissure = nullptr;
        SpatialRiftPass* SpatialRift = nullptr;
        AuraShellPass* AuraShell = nullptr;
        HexBarrierPass* HexBarrier = nullptr;
        ParticleFormationPass* ParticleFormation = nullptr;
    };
} // namespace Engine::Rendering
