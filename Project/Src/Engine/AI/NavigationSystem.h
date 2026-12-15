#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

class dtNavMesh;
class dtNavMeshQuery;
class dtQueryFilter;

namespace Engine::Scene
{
    class World;
}

namespace Engine::Rendering
{
    class MeshLibrary;
    class DebugPass;
}

namespace Engine::AI
{
    struct NavMeshBuildSettings
    {
        f32 CellSize = 0.20f;
        f32 CellHeight = 0.08f;

        f32 AgentHeight = 2.0f;
        f32 AgentRadius = 0.40f;
        f32 AgentMaxClimb = 0.85f;
        f32 AgentMaxSlope = 75.0f;

        f32 MinRegionArea = 1.0f;
        f32 MergeRegionArea = 20.0f;

        f32 EdgeMaxLen = 12.0f;
        f32 EdgeMaxError = 1.3f;
        i32 VertsPerPoly = 6;

        f32 DetailSampleDist = 6.0f;
        f32 DetailSampleMaxError = 1.0f;
    };

    class NavigationSystem final : public System::Core::NonCopyable
    {
    public:
        static NavigationSystem& Instance();

        bool Initialize();
        void Shutdown();
        void Clear();

        // Synchronous bake on caller thread
        bool BakeSync(const Scene::World& world, Rendering::MeshLibrary& meshLibrary);

        // Asynchronous bake on JobSystem (captures world geometry snapshot on caller thread, zero frame stall)
        void BakeAsync(
            const Scene::World& world,
            Rendering::MeshLibrary& meshLibrary,
            std::function<void(bool success)> onComplete = nullptr);

        // Queries (thread-safe)
        [[nodiscard]] bool FindPath(
            const System::Math::Vector3& startPos,
            const System::Math::Vector3& endPos,
            std::vector<System::Math::Vector3>& outWaypoints,
            const System::Math::Vector3& searchExtents = { 3.0f, 5.0f, 3.0f }) const;

        [[nodiscard]] bool GetClosestPoint(
            const System::Math::Vector3& point,
            System::Math::Vector3& outClosestPoint,
            const System::Math::Vector3& searchExtents = { 3.0f, 5.0f, 3.0f }) const;

        [[nodiscard]] bool Raycast(
            const System::Math::Vector3& startPos,
            const System::Math::Vector3& endPos,
            System::Math::Vector3& outHitPoint,
            bool& outHasHit,
            const System::Math::Vector3& searchExtents = { 2.5f, 4.0f, 2.5f }) const;

        [[nodiscard]] bool GetRandomPointAroundCircle(
            const System::Math::Vector3& center,
            f32 radius,
            System::Math::Vector3& outRandomPoint,
            const System::Math::Vector3& searchExtents = { 3.0f, 5.0f, 3.0f }) const;

        // Binary .navmesh cache persistence
        bool SaveNavMesh(const std::filesystem::path& filePath) const;
        bool LoadNavMesh(const std::filesystem::path& filePath);

        // 3D Debug visualization via DebugPass
        void DebugDraw(
            Rendering::DebugPass& DebugPass,
            bool showPolys = true,
            bool showEdges = true) const;

        // Status & Metrics
        [[nodiscard]] bool HasNavMesh() const noexcept { return m_hasNavMesh.load(std::memory_order_acquire); }
        [[nodiscard]] bool IsBaking() const noexcept { return m_isBaking.load(std::memory_order_acquire); }
        [[nodiscard]] f32 GetBakeProgress() const noexcept { return m_bakeProgress.load(std::memory_order_relaxed); }
        [[nodiscard]] std::string GetBakeStatus() const;
        [[nodiscard]] i32 GetPolygonCount() const noexcept { return m_polygonCount.load(std::memory_order_relaxed); }
        [[nodiscard]] i32 GetVertexCount() const noexcept { return m_vertexCount.load(std::memory_order_relaxed); }
        [[nodiscard]] i32 GetInputTriangleCount() const noexcept { return m_inputTriangleCount.load(std::memory_order_relaxed); }
        [[nodiscard]] f32 GetLastBakeTimeMs() const noexcept { return m_lastBakeTimeMs.load(std::memory_order_relaxed); }

        [[nodiscard]] NavMeshBuildSettings& GetSettings() noexcept { return m_settings; }
        [[nodiscard]] const NavMeshBuildSettings& GetSettings() const noexcept { return m_settings; }

        void SetDebugDrawNavMesh(bool enabled) noexcept { m_debugDrawNavMesh = enabled; }
        [[nodiscard]] bool IsDebugDrawNavMeshEnabled() const noexcept { return m_debugDrawNavMesh; }
        void SetDebugDrawAgentPaths(bool enabled) noexcept { m_debugDrawAgentPaths = enabled; }
        [[nodiscard]] bool IsDebugDrawAgentPathsEnabled() const noexcept { return m_debugDrawAgentPaths; }

    private:
        NavigationSystem();
        ~NavigationSystem();

        struct GeometrySnapshot
        {
            std::vector<f32> Vertices;        // x, y, z interleaved (walkable meshes)
            std::vector<i32> Indices;         // walkable mesh triangles
            std::vector<f32> ObstacleVertices; // static wall BoxColliders (rasterized as RC_NULL_AREA)
            std::vector<i32> ObstacleIndices;
            System::Math::Vector3 BoundsMin{ 0.0f, 0.0f, 0.0f };
            System::Math::Vector3 BoundsMax{ 0.0f, 0.0f, 0.0f };
        };

        struct DebugNavTriangle
        {
            System::Math::Vector3 A;
            System::Math::Vector3 B;
            System::Math::Vector3 C;
        };

        struct DebugNavEdge
        {
            System::Math::Vector3 A;
            System::Math::Vector3 B;
            bool IsBoundary = false;
        };

        bool CollectSceneGeometry(
            const Scene::World& world,
            Rendering::MeshLibrary& meshLibrary,
            GeometrySnapshot& outGeom) const;

        bool InternalBake(const GeometrySnapshot& geom, const NavMeshBuildSettings& settings);
        void RebuildDebugGeometryFromNavMeshLocked();
        void SetBakeStatus(std::string status);

        mutable std::mutex m_navMutex;
        mutable std::mutex m_statusMutex;

        dtNavMesh* m_navMesh = nullptr;
        dtNavMeshQuery* m_navQuery = nullptr;
        std::unique_ptr<dtQueryFilter> m_filter;

        NavMeshBuildSettings m_settings{};

        std::atomic<bool> m_hasNavMesh{ false };
        std::atomic<bool> m_isBaking{ false };
        std::atomic<f32> m_bakeProgress{ 0.0f };
        std::atomic<i32> m_polygonCount{ 0 };
        std::atomic<i32> m_vertexCount{ 0 };
        std::atomic<i32> m_inputTriangleCount{ 0 };
        std::atomic<f32> m_lastBakeTimeMs{ 0.0f };
        std::string m_bakeStatusMessage = "待機中";

        std::vector<DebugNavTriangle> m_debugTriangles;
        std::vector<DebugNavEdge> m_debugEdges;

        bool m_debugDrawNavMesh = false;
        bool m_debugDrawAgentPaths = true;
    };
} // namespace Engine::AI
