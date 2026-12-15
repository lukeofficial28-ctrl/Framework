#include "Engine/AI/NavigationSystem.h"

#include "System/Core/JobSystem.h"
#include "System/Core/Logger.h"
#include "Engine/Rendering/Passes/DebugPass.h"
#include "Engine/Rendering/Mesh.h"
#include "Engine/Rendering/MeshLibrary.h"
#include "Engine/Scene/World.h"

#include <Recast.h>
#include <DetourCommon.h>
#include <DetourNavMesh.h>
#include <DetourNavMeshBuilder.h>
#include <DetourNavMeshQuery.h>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <random>

namespace Engine::AI
{
    namespace
    {
        constexpr i32 kMaxPathPolys = 256;
        constexpr i32 kMaxStraightPathVerts = 256;
        constexpr u32 kNavMeshFileMagic = 0x4D56414Eu; // 'NAVM'
        constexpr u32 kNavMeshFileVersion = 1u;

        struct NavMeshFileHeader
        {
            u32 Magic = kNavMeshFileMagic;
            u32 Version = kNavMeshFileVersion;
            dtNavMeshParams Params{};
            i32 TileCount = 0;
            NavMeshBuildSettings Settings{};
        };

        struct NavMeshTileHeader
        {
            dtTileRef TileRef = 0;
            i32 DataSize = 0;
        };

        f32 RandomUnitFloat()
        {
            thread_local std::mt19937 rng{ std::random_device{}() };
            thread_local std::uniform_real_distribution<f32> dist(0.0f, 1.0f);
            return dist(rng);
        }

        void AppendOrientedBoxTriangles(
            const System::Math::Matrix4x4& worldMatrix,
            const System::Math::Vector3& localCenterOffset,
            const System::Math::Vector3& localHalfExtents,
            std::vector<f32>& outVerts,
            std::vector<i32>& outIndices,
            System::Math::Vector3* inOutMin,
            System::Math::Vector3* inOutMax)
        {
            const f32 hx = std::max(0.05f, std::abs(localHalfExtents.X));
            const f32 hy = std::max(0.05f, std::abs(localHalfExtents.Y));
            const f32 hz = std::max(0.05f, std::abs(localHalfExtents.Z));

            const System::Math::Vector3 localCorners[8] = {
                { localCenterOffset.X - hx, localCenterOffset.Y - hy, localCenterOffset.Z - hz },
                { localCenterOffset.X + hx, localCenterOffset.Y - hy, localCenterOffset.Z - hz },
                { localCenterOffset.X + hx, localCenterOffset.Y - hy, localCenterOffset.Z + hz },
                { localCenterOffset.X - hx, localCenterOffset.Y - hy, localCenterOffset.Z + hz },
                { localCenterOffset.X - hx, localCenterOffset.Y + hy, localCenterOffset.Z - hz },
                { localCenterOffset.X + hx, localCenterOffset.Y + hy, localCenterOffset.Z - hz },
                { localCenterOffset.X + hx, localCenterOffset.Y + hy, localCenterOffset.Z + hz },
                { localCenterOffset.X - hx, localCenterOffset.Y + hy, localCenterOffset.Z + hz },
            };

            const DirectX::XMMATRIX wm = worldMatrix.ToXMMatrix();
            const i32 base = static_cast<i32>(outVerts.size() / 3u);
            for (const auto& lc : localCorners)
            {
                const DirectX::XMVECTOR wp = DirectX::XMVector3TransformCoord(DirectX::XMVectorSet(lc.X, lc.Y, lc.Z, 1.0f), wm);
                const System::Math::Vector3 c = System::Math::Vector3::FromXMVector(wp);
                outVerts.push_back(c.X);
                outVerts.push_back(c.Y);
                outVerts.push_back(c.Z);
                if (inOutMin && inOutMax)
                {
                    inOutMin->X = std::min(inOutMin->X, c.X);
                    inOutMin->Y = std::min(inOutMin->Y, c.Y);
                    inOutMin->Z = std::min(inOutMin->Z, c.Z);
                    inOutMax->X = std::max(inOutMax->X, c.X);
                    inOutMax->Y = std::max(inOutMax->Y, c.Y);
                    inOutMax->Z = std::max(inOutMax->Z, c.Z);
                }
            }

            static constexpr i32 kBoxTris[36] = {
                4, 7, 6,  4, 6, 5,
                0, 1, 2,  0, 2, 3,
                0, 4, 5,  0, 5, 1,
                2, 6, 7,  2, 7, 3,
                0, 3, 7,  0, 7, 4,
                1, 5, 6,  1, 6, 2,
            };
            for (i32 idx : kBoxTris)
            {
                outIndices.push_back(base + idx);
            }
        }
    } // namespace

    NavigationSystem& NavigationSystem::Instance()
    {
        static NavigationSystem s_instance;
        return s_instance;
    }

    NavigationSystem::NavigationSystem()
    {
        m_filter = std::make_unique<dtQueryFilter>();
        m_filter->setIncludeFlags(0xFFFFu);
        m_filter->setExcludeFlags(0u);
    }

    NavigationSystem::~NavigationSystem()
    {
        Shutdown();
    }

    bool NavigationSystem::Initialize()
    {
        return true;
    }

    void NavigationSystem::Shutdown()
    {
        Clear();
    }

    void NavigationSystem::Clear()
    {
        std::lock_guard<std::mutex> lock(m_navMutex);
        if (m_navQuery)
        {
            dtFreeNavMeshQuery(m_navQuery);
            m_navQuery = nullptr;
        }
        if (m_navMesh)
        {
            dtFreeNavMesh(m_navMesh);
            m_navMesh = nullptr;
        }
        m_debugTriangles.clear();
        m_debugEdges.clear();
        m_hasNavMesh.store(false, std::memory_order_release);
        m_polygonCount.store(0, std::memory_order_relaxed);
        m_vertexCount.store(0, std::memory_order_relaxed);
        m_inputTriangleCount.store(0, std::memory_order_relaxed);
        SetBakeStatus("クリア済み");
    }

    void NavigationSystem::SetBakeStatus(std::string status)
    {
        std::lock_guard<std::mutex> lock(m_statusMutex);
        m_bakeStatusMessage = std::move(status);
    }

    std::string NavigationSystem::GetBakeStatus() const
    {
        std::lock_guard<std::mutex> lock(m_statusMutex);
        return m_bakeStatusMessage;
    }

    bool NavigationSystem::CollectSceneGeometry(
        const Scene::World& world,
        Rendering::MeshLibrary& meshLibrary,
        GeometrySnapshot& outGeom) const
    {
        outGeom.Vertices.clear();
        outGeom.Indices.clear();
        outGeom.ObstacleVertices.clear();
        outGeom.ObstacleIndices.clear();
        outGeom.BoundsMin = { FLT_MAX, FLT_MAX, FLT_MAX };
        outGeom.BoundsMax = { -FLT_MAX, -FLT_MAX, -FLT_MAX };

        // Check if this stage explicitly marks walkable terrain with MeshRenderer.MeshCollider == true
        // (e.g. Stage1 has 13 walkable Ground/Stairs props and 23 distant background skyscrapers with MeshCollider=false!)
        bool hasExplicitMeshColliders = false;
        for (const auto& entity : world.GetEntities())
        {
            if (entity.Active && entity.MeshRenderer.Enabled && entity.MeshRenderer.MeshCollider &&
                !entity.Combat.Enabled && !entity.EnemyAI.Enabled && !entity.Animator.Enabled)
            {
                hasExplicitMeshColliders = true;
                break;
            }
        }

        for (const auto& entity : world.GetEntities())
        {
            if (!entity.Active)
            {
                continue;
            }
            if (entity.Combat.Enabled || entity.EnemyAI.Enabled || entity.Animator.Enabled)
            {
                continue;
            }
            if (entity.Name == "Player" || entity.Name == "PlayerCharacter" || entity.Name == "VFXRefActor")
            {
                continue;
            }

            bool contributedMesh = false;
            if (entity.MeshRenderer.Enabled && !entity.MeshRenderer.MeshAssetPath.empty())
            {
                if (!hasExplicitMeshColliders || entity.MeshRenderer.MeshCollider)
                {
                    if (const auto* gpuMesh = meshLibrary.GetOrLoad(entity.MeshRenderer.MeshAssetPath))
                    {
                        if (gpuMesh->HasCollisionGeometry() && !gpuMesh->GetSkeleton().HasBones())
                        {
                            const auto& srcPos = gpuMesh->GetCollisionPositions();
                            const auto& srcIdx = gpuMesh->GetCollisionIndices();
                            const DirectX::XMMATRIX worldMat = entity.Transform.WorldMatrix.ToXMMatrix();
                            const i32 vertOffset = static_cast<i32>(outGeom.Vertices.size() / 3u);

                            outGeom.Vertices.reserve(outGeom.Vertices.size() + srcPos.size() * 3u);
                            for (const auto& p : srcPos)
                            {
                                const DirectX::XMVECTOR lp = DirectX::XMVectorSet(p.X, p.Y, p.Z, 1.0f);
                                const DirectX::XMVECTOR wp = DirectX::XMVector3TransformCoord(lp, worldMat);
                                const System::Math::Vector3 w = System::Math::Vector3::FromXMVector(wp);

                                outGeom.Vertices.push_back(w.X);
                                outGeom.Vertices.push_back(w.Y);
                                outGeom.Vertices.push_back(w.Z);

                                outGeom.BoundsMin.X = std::min(outGeom.BoundsMin.X, w.X);
                                outGeom.BoundsMin.Y = std::min(outGeom.BoundsMin.Y, w.Y);
                                outGeom.BoundsMin.Z = std::min(outGeom.BoundsMin.Z, w.Z);
                                outGeom.BoundsMax.X = std::max(outGeom.BoundsMax.X, w.X);
                                outGeom.BoundsMax.Y = std::max(outGeom.BoundsMax.Y, w.Y);
                                outGeom.BoundsMax.Z = std::max(outGeom.BoundsMax.Z, w.Z);
                            }

                            outGeom.Indices.reserve(outGeom.Indices.size() + srcIdx.size());
                            for (u32 idx : srcIdx)
                            {
                                outGeom.Indices.push_back(vertOffset + static_cast<i32>(idx));
                            }
                            contributedMesh = true;
                        }
                    }
                }
            }

            // Include permanent static wall BoxColliders as non-walkable RC_NULL_AREA obstacle volumes
            // (Skip temporary mission gates named *Barrier* so NavMesh stays connected across areas once unlocked!)
            if (!contributedMesh && entity.BoxCollider.Enabled && entity.BoxCollider.IsStatic)
            {
                if (entity.Name.find("Barrier") == std::string::npos)
                {
                    AppendOrientedBoxTriangles(
                        entity.Transform.WorldMatrix,
                        entity.BoxCollider.CenterOffset,
                        entity.BoxCollider.HalfExtents,
                        outGeom.ObstacleVertices,
                        outGeom.ObstacleIndices,
                        nullptr,
                        nullptr);
                }
            }
        }

        // If a scene has no static floor mesh at all (e.g. blank scene), provide a safe fallback arena floor
        if (outGeom.Vertices.empty() || outGeom.Indices.size() < 3u)
        {
            const System::Math::Matrix4x4 ident = System::Math::Matrix4x4::Identity();
            AppendOrientedBoxTriangles(
                ident,
                { 0.0f, -0.25f, 0.0f },
                { 30.0f, 0.25f, 30.0f },
                outGeom.Vertices,
                outGeom.Indices,
                &outGeom.BoundsMin,
                &outGeom.BoundsMax);
        }

        return !outGeom.Vertices.empty() && outGeom.Indices.size() >= 3u;
    }

    bool NavigationSystem::InternalBake(const GeometrySnapshot& geom, const NavMeshBuildSettings& settings)
    {
        const auto startTime = std::chrono::steady_clock::now();

        if (geom.Vertices.empty() || geom.Indices.size() < 3u)
        {
            SetBakeStatus("エラー: ベイク対象のジオメトリがありません");
            return false;
        }

        const f32* nverts = geom.Vertices.data();
        const i32 nvertCount = static_cast<i32>(geom.Vertices.size() / 3u);
        std::vector<i32> triIndices = geom.Indices;
        const i32 ntriCount = static_cast<i32>(triIndices.size() / 3u);
        m_inputTriangleCount.store(ntriCount, std::memory_order_relaxed);

        rcContext ctx;

        rcConfig cfg{};
        std::memset(&cfg, 0, sizeof(cfg));
        cfg.cs = std::clamp(settings.CellSize, 0.05f, 1.0f);
        cfg.ch = std::clamp(settings.CellHeight, 0.02f, 0.5f);
        cfg.walkableSlopeAngle = std::clamp(settings.AgentMaxSlope, 10.0f, 85.0f);
        cfg.walkableHeight = static_cast<i32>(std::ceil(settings.AgentHeight / cfg.ch));
        cfg.walkableClimb = static_cast<i32>(std::floor(settings.AgentMaxClimb / cfg.ch));
        cfg.walkableRadius = static_cast<i32>(std::ceil(settings.AgentRadius / cfg.cs));
        cfg.maxEdgeLen = static_cast<i32>(settings.EdgeMaxLen / cfg.cs);
        cfg.maxSimplificationError = settings.EdgeMaxError;
        cfg.minRegionArea = static_cast<i32>(rcSqr(settings.MinRegionArea / cfg.cs));
        cfg.mergeRegionArea = static_cast<i32>(rcSqr(settings.MergeRegionArea / cfg.cs));
        cfg.maxVertsPerPoly = std::clamp(settings.VertsPerPoly, 3, 6);
        cfg.detailSampleDist = (settings.DetailSampleDist < 0.9f) ? 0.0f : (cfg.cs * settings.DetailSampleDist);
        cfg.detailSampleMaxError = cfg.ch * settings.DetailSampleMaxError;

        cfg.bmin[0] = geom.BoundsMin.X - cfg.walkableRadius * cfg.cs;
        cfg.bmin[1] = geom.BoundsMin.Y - 1.0f;
        cfg.bmin[2] = geom.BoundsMin.Z - cfg.walkableRadius * cfg.cs;
        cfg.bmax[0] = geom.BoundsMax.X + cfg.walkableRadius * cfg.cs;
        cfg.bmax[1] = geom.BoundsMax.Y + 1.0f;
        cfg.bmax[2] = geom.BoundsMax.Z + cfg.walkableRadius * cfg.cs;

        rcCalcGridSize(cfg.bmin, cfg.bmax, cfg.cs, &cfg.width, &cfg.height);

        // Guard against excessively huge voxel grids (auto-coarsen CellSize if bounds are gigantic)
        constexpr i32 kMaxGridDim = 1536;
        if (cfg.width > kMaxGridDim || cfg.height > kMaxGridDim)
        {
            const f32 spanX = cfg.bmax[0] - cfg.bmin[0];
            const f32 spanZ = cfg.bmax[2] - cfg.bmin[2];
            cfg.cs = std::max(cfg.cs, std::max(spanX, spanZ) / static_cast<f32>(kMaxGridDim));
            cfg.walkableRadius = static_cast<i32>(std::ceil(settings.AgentRadius / cfg.cs));
            cfg.maxEdgeLen = static_cast<i32>(settings.EdgeMaxLen / cfg.cs);
            cfg.minRegionArea = static_cast<i32>(rcSqr(settings.MinRegionArea / cfg.cs));
            cfg.mergeRegionArea = static_cast<i32>(rcSqr(settings.MergeRegionArea / cfg.cs));
            rcCalcGridSize(cfg.bmin, cfg.bmax, cfg.cs, &cfg.width, &cfg.height);
        }

        m_bakeProgress.store(0.15f, std::memory_order_relaxed);
        SetBakeStatus("ハイトフィールド生成中...");

        rcHeightfield* solid = rcAllocHeightfield();
        if (!solid || !rcCreateHeightfield(&ctx, *solid, cfg.width, cfg.height, cfg.bmin, cfg.bmax, cfg.cs, cfg.ch))
        {
            rcFreeHeightField(solid);
            SetBakeStatus("エラー: ハイトフィールド作成失敗");
            return false;
        }

        std::vector<unsigned char> triAreas(static_cast<std::size_t>(ntriCount), 0u);
        rcMarkWalkableTriangles(&ctx, cfg.walkableSlopeAngle, nverts, nvertCount, triIndices.data(), ntriCount, triAreas.data());

        i32 walkableTris = 0;
        for (unsigned char a : triAreas)
        {
            if (a == RC_WALKABLE_AREA) ++walkableTris;
        }

        // Auto-handle flipped winding if all stage triangles came in CCW instead of CW
        if (walkableTris == 0)
        {
            for (i32 t = 0; t < ntriCount; ++t)
            {
                std::swap(triIndices[static_cast<std::size_t>(t * 3 + 1)], triIndices[static_cast<std::size_t>(t * 3 + 2)]);
            }
            std::fill(triAreas.begin(), triAreas.end(), 0u);
            rcMarkWalkableTriangles(&ctx, cfg.walkableSlopeAngle, nverts, nvertCount, triIndices.data(), ntriCount, triAreas.data());
            for (unsigned char a : triAreas)
            {
                if (a == RC_WALKABLE_AREA) ++walkableTris;
            }
        }

        if (walkableTris == 0)
        {
            rcFreeHeightField(solid);
            SetBakeStatus("エラー: 歩行可能な床ポリゴンが見つかりませんでした");
            return false;
        }

        if (!rcRasterizeTriangles(&ctx, nverts, nvertCount, triIndices.data(), triAreas.data(), ntriCount, *solid, cfg.walkableClimb))
        {
            rcFreeHeightField(solid);
            SetBakeStatus("エラー: ラスタライズ失敗");
            return false;
        }

        // Carve static wall BoxColliders out of walkable floor as non-walkable RC_NULL_AREA obstacles
        if (!geom.ObstacleVertices.empty() && geom.ObstacleIndices.size() >= 3u)
        {
            const i32 obsVertCount = static_cast<i32>(geom.ObstacleVertices.size() / 3u);
            const i32 obsTriCount = static_cast<i32>(geom.ObstacleIndices.size() / 3u);
            std::vector<unsigned char> obsAreas(static_cast<std::size_t>(obsTriCount), RC_NULL_AREA);
            rcRasterizeTriangles(
                &ctx,
                geom.ObstacleVertices.data(),
                obsVertCount,
                geom.ObstacleIndices.data(),
                obsAreas.data(),
                obsTriCount,
                *solid,
                cfg.walkableClimb);
        }

        m_bakeProgress.store(0.35f, std::memory_order_relaxed);
        SetBakeStatus("フィルタリング & コンパクト化...");

        rcFilterLowHangingWalkableObstacles(&ctx, cfg.walkableClimb, *solid);
        rcFilterLedgeSpans(&ctx, cfg.walkableHeight, cfg.walkableClimb, *solid);
        rcFilterWalkableLowHeightSpans(&ctx, cfg.walkableHeight, *solid);

        rcCompactHeightfield* chf = rcAllocCompactHeightfield();
        if (!chf || !rcBuildCompactHeightfield(&ctx, cfg.walkableHeight, cfg.walkableClimb, *solid, *chf))
        {
            rcFreeHeightField(solid);
            rcFreeCompactHeightfield(chf);
            SetBakeStatus("エラー: コンパクトハイトフィールド失敗");
            return false;
        }
        rcFreeHeightField(solid);
        solid = nullptr;

        m_bakeProgress.store(0.55f, std::memory_order_relaxed);
        SetBakeStatus("エージェント半径侵食 & リージョン分割中...");

        if (!rcErodeWalkableArea(&ctx, cfg.walkableRadius, *chf))
        {
            rcFreeCompactHeightfield(chf);
            SetBakeStatus("エラー: 歩行エリア侵食失敗");
            return false;
        }

        if (!rcBuildDistanceField(&ctx, *chf))
        {
            rcFreeCompactHeightfield(chf);
            SetBakeStatus("エラー: 距離フィールド生成失敗");
            return false;
        }

        if (!rcBuildRegions(&ctx, *chf, 0, cfg.minRegionArea, cfg.mergeRegionArea))
        {
            rcFreeCompactHeightfield(chf);
            SetBakeStatus("エラー: リージョン分割失敗");
            return false;
        }

        m_bakeProgress.store(0.72f, std::memory_order_relaxed);
        SetBakeStatus("輪郭抽出 & ポリメッシュ構築中...");

        rcContourSet* cset = rcAllocContourSet();
        if (!cset || !rcBuildContours(&ctx, *chf, cfg.maxSimplificationError, cfg.maxEdgeLen, *cset))
        {
            rcFreeCompactHeightfield(chf);
            rcFreeContourSet(cset);
            SetBakeStatus("エラー: 輪郭抽出失敗");
            return false;
        }

        rcPolyMesh* pmesh = rcAllocPolyMesh();
        if (!pmesh || !rcBuildPolyMesh(&ctx, *cset, cfg.maxVertsPerPoly, *pmesh))
        {
            rcFreeCompactHeightfield(chf);
            rcFreeContourSet(cset);
            rcFreePolyMesh(pmesh);
            SetBakeStatus("エラー: ポリメッシュ構築失敗");
            return false;
        }

        rcPolyMeshDetail* dmesh = rcAllocPolyMeshDetail();
        if (!dmesh || !rcBuildPolyMeshDetail(&ctx, *pmesh, *chf, cfg.detailSampleDist, cfg.detailSampleMaxError, *dmesh))
        {
            rcFreeCompactHeightfield(chf);
            rcFreeContourSet(cset);
            rcFreePolyMesh(pmesh);
            rcFreePolyMeshDetail(dmesh);
            SetBakeStatus("エラー: 詳細メッシュ構築失敗");
            return false;
        }

        rcFreeCompactHeightfield(chf);
        rcFreeContourSet(cset);

        if (pmesh->npolys <= 0)
        {
            rcFreePolyMesh(pmesh);
            rcFreePolyMeshDetail(dmesh);
            SetBakeStatus("エラー: 有効なNavMeshポリゴンが0件でした");
            return false;
        }

        m_bakeProgress.store(0.90f, std::memory_order_relaxed);
        SetBakeStatus("Detour NavMesh パッキング中...");

        for (i32 i = 0; i < pmesh->npolys; ++i)
        {
            if (pmesh->areas[i] == RC_WALKABLE_AREA)
            {
                pmesh->flags[i] = 1u;
            }
        }

        dtNavMeshCreateParams params{};
        std::memset(&params, 0, sizeof(params));
        params.verts = pmesh->verts;
        params.vertCount = pmesh->nverts;
        params.polys = pmesh->polys;
        params.polyAreas = pmesh->areas;
        params.polyFlags = pmesh->flags;
        params.polyCount = pmesh->npolys;
        params.nvp = pmesh->nvp;
        params.detailMeshes = dmesh->meshes;
        params.detailVerts = dmesh->verts;
        params.detailVertsCount = dmesh->nverts;
        params.detailTris = dmesh->tris;
        params.detailTriCount = dmesh->ntris;
        params.walkableHeight = settings.AgentHeight;
        params.walkableRadius = settings.AgentRadius;
        params.walkableClimb = settings.AgentMaxClimb;
        rcVcopy(params.bmin, pmesh->bmin);
        rcVcopy(params.bmax, pmesh->bmax);
        params.cs = cfg.cs;
        params.ch = cfg.ch;
        params.buildBvTree = true;

        unsigned char* navData = nullptr;
        i32 navDataSize = 0;
        if (!dtCreateNavMeshData(&params, &navData, &navDataSize))
        {
            rcFreePolyMesh(pmesh);
            rcFreePolyMeshDetail(dmesh);
            SetBakeStatus("エラー: Detourデータ生成失敗");
            return false;
        }

        dtNavMesh* newNavMesh = dtAllocNavMesh();
        if (!newNavMesh || dtStatusFailed(newNavMesh->init(navData, navDataSize, DT_TILE_FREE_DATA)))
        {
            dtFree(navData);
            dtFreeNavMesh(newNavMesh);
            rcFreePolyMesh(pmesh);
            rcFreePolyMeshDetail(dmesh);
            SetBakeStatus("エラー: dtNavMesh 初期化失敗");
            return false;
        }

        dtNavMeshQuery* newNavQuery = dtAllocNavMeshQuery();
        if (!newNavQuery || dtStatusFailed(newNavQuery->init(newNavMesh, 2048)))
        {
            dtFreeNavMeshQuery(newNavQuery);
            dtFreeNavMesh(newNavMesh);
            rcFreePolyMesh(pmesh);
            rcFreePolyMeshDetail(dmesh);
            SetBakeStatus("エラー: dtNavMeshQuery 初期化失敗");
            return false;
        }

        const i32 polyCount = pmesh->npolys;
        const i32 vertCount = pmesh->nverts;
        rcFreePolyMesh(pmesh);
        rcFreePolyMeshDetail(dmesh);

        {
            std::lock_guard<std::mutex> lock(m_navMutex);
            if (m_navQuery) dtFreeNavMeshQuery(m_navQuery);
            if (m_navMesh) dtFreeNavMesh(m_navMesh);
            m_navMesh = newNavMesh;
            m_navQuery = newNavQuery;
            RebuildDebugGeometryFromNavMeshLocked();
            m_polygonCount.store(polyCount, std::memory_order_relaxed);
            m_vertexCount.store(vertCount, std::memory_order_relaxed);
            m_hasNavMesh.store(true, std::memory_order_release);
        }

        const auto endTime = std::chrono::steady_clock::now();
        const f32 elapsedMs = std::chrono::duration<f32, std::milli>(endTime - startTime).count();
        m_lastBakeTimeMs.store(elapsedMs, std::memory_order_relaxed);
        m_bakeProgress.store(1.0f, std::memory_order_relaxed);
        SetBakeStatus("ベイク完了");

        ENGINE_LOG_INFO(
            "Navigation",
            "NavMesh baked successfully: " + std::to_string(polyCount) + " polys, " +
            std::to_string(vertCount) + " verts (" + std::to_string(static_cast<i32>(elapsedMs)) + " ms)");
        return true;
    }

    void NavigationSystem::RebuildDebugGeometryFromNavMeshLocked()
    {
        m_debugTriangles.clear();
        m_debugEdges.clear();
        if (!m_navMesh)
        {
            return;
        }

        const dtNavMesh* nav = m_navMesh;
        const i32 maxTiles = nav->getMaxTiles();
        constexpr f32 kYOffset = 0.08f;

        for (i32 t = 0; t < maxTiles; ++t)
        {
            const dtMeshTile* tile = nav->getTile(t);
            if (!tile || !tile->header) continue;

            for (i32 p = 0; p < tile->header->polyCount; ++p)
            {
                const dtPoly& poly = tile->polys[p];
                if (poly.vertCount < 3 || poly.getType() == DT_POLYTYPE_OFFMESH_CONNECTION)
                {
                    continue;
                }

                std::vector<System::Math::Vector3> pts;
                pts.reserve(poly.vertCount);
                for (i32 v = 0; v < poly.vertCount; ++v)
                {
                    const f32* fv = &tile->verts[poly.verts[v] * 3];
                    pts.push_back({ fv[0], fv[1] + kYOffset, fv[2] });
                }

                for (std::size_t k = 1; k + 1 < pts.size(); ++k)
                {
                    m_debugTriangles.push_back({ pts[0], pts[k], pts[k + 1] });
                }

                for (i32 v = 0; v < poly.vertCount; ++v)
                {
                    const i32 nextV = (v + 1) % poly.vertCount;
                    const bool isBoundary = (poly.neis[v] == 0);
                    m_debugEdges.push_back({ pts[static_cast<std::size_t>(v)], pts[static_cast<std::size_t>(nextV)], isBoundary });
                }
            }
        }
    }

    bool NavigationSystem::BakeSync(const Scene::World& world, Rendering::MeshLibrary& meshLibrary)
    {
        bool expected = false;
        if (!m_isBaking.compare_exchange_strong(expected, true))
        {
            return false;
        }
        m_bakeProgress.store(0.05f, std::memory_order_relaxed);
        SetBakeStatus("シーンジオメトリ収集中...");

        GeometrySnapshot geom;
        const bool collected = CollectSceneGeometry(world, meshLibrary, geom);
        const bool ok = collected ? InternalBake(geom, m_settings) : false;
        m_isBaking.store(false, std::memory_order_release);
        return ok;
    }

    void NavigationSystem::BakeAsync(
        const Scene::World& world,
        Rendering::MeshLibrary& meshLibrary,
        std::function<void(bool success)> onComplete)
    {
        bool expected = false;
        if (!m_isBaking.compare_exchange_strong(expected, true))
        {
            if (onComplete) onComplete(false);
            return;
        }

        m_bakeProgress.store(0.05f, std::memory_order_relaxed);
        SetBakeStatus("シーンジオメトリ収集中...");

        auto geomPtr = std::make_shared<GeometrySnapshot>();
        if (!CollectSceneGeometry(world, meshLibrary, *geomPtr))
        {
            SetBakeStatus("エラー: ジオメトリ収集失敗");
            m_isBaking.store(false, std::memory_order_release);
            if (onComplete) onComplete(false);
            return;
        }

        const NavMeshBuildSettings settingsCopy = m_settings;

        if (System::Core::JobSystem::Instance().IsRunning())
        {
            System::Core::JobSystem::Instance().PushJob([this, geomPtr, settingsCopy, onComplete = std::move(onComplete)]()
            {
                const bool ok = InternalBake(*geomPtr, settingsCopy);
                m_isBaking.store(false, std::memory_order_release);
                if (onComplete) onComplete(ok);
            }, System::Core::JobPriority::Normal);
        }
        else
        {
            const bool ok = InternalBake(*geomPtr, settingsCopy);
            m_isBaking.store(false, std::memory_order_release);
            if (onComplete) onComplete(ok);
        }
    }

    bool NavigationSystem::FindPath(
        const System::Math::Vector3& startPos,
        const System::Math::Vector3& endPos,
        std::vector<System::Math::Vector3>& outWaypoints,
        const System::Math::Vector3& searchExtents) const
    {
        outWaypoints.clear();
        if (!HasNavMesh())
        {
            return false;
        }

        std::lock_guard<std::mutex> lock(m_navMutex);
        if (!m_navQuery || !m_filter)
        {
            return false;
        }

        const f32 start[3] = { startPos.X, startPos.Y, startPos.Z };
        const f32 end[3] = { endPos.X, endPos.Y, endPos.Z };
        const f32 ext[3] = { searchExtents.X, searchExtents.Y, searchExtents.Z };

        dtPolyRef startRef = 0;
        dtPolyRef endRef = 0;
        f32 nearestStart[3]{};
        f32 nearestEnd[3]{};

        if (dtStatusFailed(m_navQuery->findNearestPoly(start, ext, m_filter.get(), &startRef, nearestStart)) || !startRef)
        {
            return false;
        }
        if (dtStatusFailed(m_navQuery->findNearestPoly(end, ext, m_filter.get(), &endRef, nearestEnd)) || !endRef)
        {
            return false;
        }

        dtPolyRef polys[kMaxPathPolys]{};
        i32 polyCount = 0;
        if (dtStatusFailed(m_navQuery->findPath(startRef, endRef, nearestStart, nearestEnd, m_filter.get(), polys, &polyCount, kMaxPathPolys)) ||
            polyCount <= 0)
        {
            return false;
        }

        f32 endPt[3] = { nearestEnd[0], nearestEnd[1], nearestEnd[2] };
        if (polys[polyCount - 1] != endRef)
        {
            m_navQuery->closestPointOnPoly(polys[polyCount - 1], nearestEnd, endPt, nullptr);
        }

        f32 straightPath[kMaxStraightPathVerts * 3]{};
        unsigned char straightFlags[kMaxStraightPathVerts]{};
        dtPolyRef straightPolys[kMaxStraightPathVerts]{};
        i32 straightCount = 0;

        if (dtStatusFailed(m_navQuery->findStraightPath(
                nearestStart,
                endPt,
                polys,
                polyCount,
                straightPath,
                straightFlags,
                straightPolys,
                &straightCount,
                kMaxStraightPathVerts)) ||
            straightCount <= 0)
        {
            return false;
        }

        outWaypoints.reserve(static_cast<std::size_t>(straightCount));
        for (i32 i = 0; i < straightCount; ++i)
        {
            outWaypoints.push_back({
                straightPath[i * 3 + 0],
                straightPath[i * 3 + 1],
                straightPath[i * 3 + 2]
            });
        }
        return !outWaypoints.empty();
    }

    bool NavigationSystem::GetClosestPoint(
        const System::Math::Vector3& point,
        System::Math::Vector3& outClosestPoint,
        const System::Math::Vector3& searchExtents) const
    {
        if (!HasNavMesh()) return false;

        std::lock_guard<std::mutex> lock(m_navMutex);
        if (!m_navQuery || !m_filter) return false;

        const f32 pt[3] = { point.X, point.Y, point.Z };
        const f32 ext[3] = { searchExtents.X, searchExtents.Y, searchExtents.Z };
        dtPolyRef ref = 0;
        f32 closest[3]{};

        if (dtStatusFailed(m_navQuery->findNearestPoly(pt, ext, m_filter.get(), &ref, closest)) || !ref)
        {
            return false;
        }
        outClosestPoint = { closest[0], closest[1], closest[2] };
        return true;
    }

    bool NavigationSystem::Raycast(
        const System::Math::Vector3& startPos,
        const System::Math::Vector3& endPos,
        System::Math::Vector3& outHitPoint,
        bool& outHasHit,
        const System::Math::Vector3& searchExtents) const
    {
        outHasHit = false;
        outHitPoint = endPos;
        if (!HasNavMesh()) return false;

        std::lock_guard<std::mutex> lock(m_navMutex);
        if (!m_navQuery || !m_filter) return false;

        const f32 start[3] = { startPos.X, startPos.Y, startPos.Z };
        const f32 end[3] = { endPos.X, endPos.Y, endPos.Z };
        const f32 ext[3] = { searchExtents.X, searchExtents.Y, searchExtents.Z };
        dtPolyRef startRef = 0;
        f32 nearestStart[3]{};

        if (dtStatusFailed(m_navQuery->findNearestPoly(start, ext, m_filter.get(), &startRef, nearestStart)) || !startRef)
        {
            return false;
        }

        f32 t = 0.0f;
        f32 hitNormal[3]{};
        dtPolyRef path[64]{};
        i32 pathCount = 0;

        if (dtStatusFailed(m_navQuery->raycast(startRef, nearestStart, end, m_filter.get(), &t, hitNormal, path, &pathCount, 64)))
        {
            return false;
        }

        if (t < 1.0f)
        {
            outHasHit = true;
            outHitPoint = {
                nearestStart[0] + (end[0] - nearestStart[0]) * t,
                nearestStart[1] + (end[1] - nearestStart[1]) * t,
                nearestStart[2] + (end[2] - nearestStart[2]) * t
            };
        }
        return true;
    }

    bool NavigationSystem::GetRandomPointAroundCircle(
        const System::Math::Vector3& center,
        f32 radius,
        System::Math::Vector3& outRandomPoint,
        const System::Math::Vector3& searchExtents) const
    {
        if (!HasNavMesh()) return false;

        std::lock_guard<std::mutex> lock(m_navMutex);
        if (!m_navQuery || !m_filter) return false;

        const f32 c[3] = { center.X, center.Y, center.Z };
        const f32 ext[3] = { searchExtents.X, searchExtents.Y, searchExtents.Z };
        dtPolyRef centerRef = 0;
        f32 nearestCenter[3]{};
        if (dtStatusFailed(m_navQuery->findNearestPoly(c, ext, m_filter.get(), &centerRef, nearestCenter)) || !centerRef)
        {
            return false;
        }

        dtPolyRef randRef = 0;
        f32 randPt[3]{};
        if (dtStatusFailed(m_navQuery->findRandomPointAroundCircle(centerRef, nearestCenter, radius, m_filter.get(), &RandomUnitFloat, &randRef, randPt)))
        {
            return false;
        }
        outRandomPoint = { randPt[0], randPt[1], randPt[2] };
        return true;
    }

    bool NavigationSystem::SaveNavMesh(const std::filesystem::path& filePath) const
    {
        std::lock_guard<std::mutex> lock(m_navMutex);
        if (!m_navMesh)
        {
            return false;
        }

        std::error_code ec;
        if (filePath.has_parent_path())
        {
            std::filesystem::create_directories(filePath.parent_path(), ec);
        }

        std::ofstream ofs(filePath, std::ios::binary | std::ios::trunc);
        if (!ofs)
        {
            return false;
        }

        const dtNavMesh* nav = m_navMesh;
        NavMeshFileHeader header{};
        header.Params = *nav->getParams();
        header.Settings = m_settings;
        header.TileCount = 0;

        for (i32 i = 0; i < nav->getMaxTiles(); ++i)
        {
            const dtMeshTile* tile = nav->getTile(i);
            if (!tile || !tile->header || !tile->dataSize) continue;
            ++header.TileCount;
        }

        ofs.write(reinterpret_cast<const char*>(&header), sizeof(header));

        for (i32 i = 0; i < nav->getMaxTiles(); ++i)
        {
            const dtMeshTile* tile = nav->getTile(i);
            if (!tile || !tile->header || !tile->dataSize) continue;

            NavMeshTileHeader th{};
            th.TileRef = nav->getTileRef(tile);
            th.DataSize = tile->dataSize;
            ofs.write(reinterpret_cast<const char*>(&th), sizeof(th));
            ofs.write(reinterpret_cast<const char*>(tile->data), tile->dataSize);
        }

        return ofs.good();
    }

    bool NavigationSystem::LoadNavMesh(const std::filesystem::path& filePath)
    {
        std::ifstream ifs(filePath, std::ios::binary);
        if (!ifs)
        {
            return false;
        }

        NavMeshFileHeader header{};
        ifs.read(reinterpret_cast<char*>(&header), sizeof(header));
        if (!ifs || header.Magic != kNavMeshFileMagic || header.Version != kNavMeshFileVersion || header.TileCount <= 0)
        {
            return false;
        }

        dtNavMesh* newNav = dtAllocNavMesh();
        if (!newNav || dtStatusFailed(newNav->init(&header.Params)))
        {
            dtFreeNavMesh(newNav);
            return false;
        }

        i32 totalPolys = 0;
        i32 totalVerts = 0;

        for (i32 i = 0; i < header.TileCount; ++i)
        {
            NavMeshTileHeader th{};
            ifs.read(reinterpret_cast<char*>(&th), sizeof(th));
            if (!ifs || th.DataSize <= 0)
            {
                dtFreeNavMesh(newNav);
                return false;
            }

            auto* data = static_cast<unsigned char*>(dtAlloc(static_cast<std::size_t>(th.DataSize), DT_ALLOC_PERM));
            if (!data)
            {
                dtFreeNavMesh(newNav);
                return false;
            }
            ifs.read(reinterpret_cast<char*>(data), th.DataSize);
            if (!ifs)
            {
                dtFree(data);
                dtFreeNavMesh(newNav);
                return false;
            }

            if (dtStatusFailed(newNav->addTile(data, th.DataSize, DT_TILE_FREE_DATA, th.TileRef, nullptr)))
            {
                dtFree(data);
                dtFreeNavMesh(newNav);
                return false;
            }
        }

        for (i32 t = 0; t < newNav->getMaxTiles(); ++t)
        {
            const dtMeshTile* tile = static_cast<const dtNavMesh*>(newNav)->getTile(t);
            if (!tile || !tile->header) continue;
            totalPolys += tile->header->polyCount;
            totalVerts += tile->header->vertCount;
        }

        dtNavMeshQuery* newQuery = dtAllocNavMeshQuery();
        if (!newQuery || dtStatusFailed(newQuery->init(newNav, 2048)))
        {
            dtFreeNavMeshQuery(newQuery);
            dtFreeNavMesh(newNav);
            return false;
        }

        {
            std::lock_guard<std::mutex> lock(m_navMutex);
            if (m_navQuery) dtFreeNavMeshQuery(m_navQuery);
            if (m_navMesh) dtFreeNavMesh(m_navMesh);
            m_navMesh = newNav;
            m_navQuery = newQuery;
            m_settings = header.Settings;
            RebuildDebugGeometryFromNavMeshLocked();
            m_polygonCount.store(totalPolys, std::memory_order_relaxed);
            m_vertexCount.store(totalVerts, std::memory_order_relaxed);
            m_hasNavMesh.store(true, std::memory_order_release);
        }

        SetBakeStatus("キャッシュ復元済み");
        ENGINE_LOG_INFO(
            "Navigation",
            "Loaded NavMesh cache: " + filePath.string() + " (" + std::to_string(totalPolys) + " polys)");
        return true;
    }

    void NavigationSystem::DebugDraw(
        Rendering::DebugPass& DebugPass,
        bool showPolys,
        bool showEdges) const
    {
        if (!HasNavMesh())
        {
            return;
        }

        std::lock_guard<std::mutex> lock(m_navMutex);

        if (showPolys)
        {
            constexpr System::Math::Vector4 kFillCol{ 0.08f, 0.72f, 0.95f, 0.22f };
            for (const auto& tri : m_debugTriangles)
            {
                DebugPass.DrawTriangleFilled(tri.A, tri.B, tri.C, kFillCol);
            }
        }

        if (showEdges)
        {
            constexpr System::Math::Vector4 kBoundaryCol{ 0.15f, 0.96f, 1.0f, 0.92f };
            constexpr System::Math::Vector4 kInnerCol{ 0.08f, 0.48f, 0.72f, 0.45f };
            for (const auto& e : m_debugEdges)
            {
                DebugPass.DrawLine(e.A, e.B, e.IsBoundary ? kBoundaryCol : kInnerCol, true);
            }
        }
    }
} // namespace Engine::AI
