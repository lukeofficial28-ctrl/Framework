#include "Engine/Rendering/MeshLibrary.h"
#include "System/Core/Logger.h"
#include "Engine/Rendering/ModelLoader.h"
#include "Engine/Rendering/PrimitiveMesh.h"

#include <algorithm>
#include <cctype>

namespace Engine::Rendering
{
    namespace
    {
        std::string NormalizeMeshKey(const std::filesystem::path& projectRoot, const std::string& rawKey)
        {
            if (rawKey.empty() || rawKey.rfind("Primitive:", 0) == 0)
            {
                return rawKey;
            }
            std::filesystem::path p(rawKey);
            if (p.is_absolute() && !projectRoot.empty())
            {
                std::error_code ec;
                const auto rel = std::filesystem::relative(p, projectRoot, ec);
                if (!ec && !rel.empty())
                {
                    p = rel;
                }
            }
            std::string key = p.lexically_normal().generic_string();
            for (char& c : key)
            {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return key;
        }
    } // namespace

    bool MeshLibrary::Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& projectRoot)
    {
        Shutdown();
        m_device = &device;
        m_projectRoot = projectRoot;

        // Create 1x1 white & black fallback textures for untextured / non-emissive meshes
        const u8 whitePixel[4] = { 255, 255, 255, 255 };
        if (!m_device->CreateTexture2DFromRGBA8(1, 1, whitePixel, m_defaultWhiteTexture, m_defaultWhiteSRV))
        {
            ENGINE_LOG_WARN("Rendering", "Failed to create default white fallback texture.");
        }
        const u8 blackPixel[4] = { 0, 0, 0, 255 };
        if (!m_device->CreateTexture2DFromRGBA8(1, 1, blackPixel, m_defaultBlackTexture, m_defaultBlackSRV))
        {
            ENGINE_LOG_WARN("Rendering", "Failed to create default black fallback texture.");
        }

        RegisterPrimitive("Primitive:Cube",          PrimitiveMeshGenerator::CreateCube(1.0f));
        RegisterPrimitive("Primitive:Sphere",        PrimitiveMeshGenerator::CreateSphere(0.5f, 24, 16));
        RegisterPrimitive("Primitive:Capsule",       PrimitiveMeshGenerator::CreateCapsule(0.35f, 1.1f, 24, 8));
        RegisterPrimitive("Primitive:Plane",         PrimitiveMeshGenerator::CreatePlane(10.0f, 10.0f, 1));
        RegisterPrimitive("Primitive:Humanoid",          PrimitiveMeshGenerator::CreateHumanoidBlock());
        RegisterPrimitive("Primitive:EnemyHumanoid",     PrimitiveMeshGenerator::CreateEnemyHumanoidBlock());
        RegisterPrimitive("Primitive:ConcreteBarricade",   PrimitiveMeshGenerator::CreateConcreteBarricade());
        RegisterPrimitive("Primitive:RuinedPillar",        PrimitiveMeshGenerator::CreateRuinedPillar());
        RegisterPrimitive("Primitive:RubbleBlock",         PrimitiveMeshGenerator::CreateRubbleBlock());
        RegisterPrimitive("Primitive:BrokenConduitPylon",  PrimitiveMeshGenerator::CreateBrokenConduitPylon());
        RegisterPrimitive("Primitive:ShatteredDebrisField",PrimitiveMeshGenerator::CreateShatteredDebrisField());

        ENGINE_LOG_INFO("Rendering", "MeshLibrary initialized with built-in 3D primitives and GLTF texture pipeline.");
        return true;
    }

    void MeshLibrary::Shutdown()
    {
        for (auto& [key, mesh] : m_cache)
        {
            if (mesh)
            {
                mesh->Shutdown(m_device);
            }
        }
        m_cache.clear();

        if (m_device && m_defaultWhiteSRV.IsValid())
        {
            m_device->GetSRVHeap().Free(m_defaultWhiteSRV);
        }
        m_defaultWhiteSRV = {};
        m_defaultWhiteTexture.Reset();
        if (m_device && m_defaultBlackSRV.IsValid())
        {
            m_device->GetSRVHeap().Free(m_defaultBlackSRV);
        }
        m_defaultBlackSRV = {};
        m_defaultBlackTexture.Reset();
        m_device = nullptr;
    }

    const GPUMesh* MeshLibrary::GetOrLoad(const std::string& assetKey)
    {
        if (assetKey.empty() || !m_device)
        {
            return nullptr;
        }

        const std::string key = NormalizeMeshKey(m_projectRoot, assetKey);
        const auto it = m_cache.find(key);
        if (it != m_cache.end())
        {
            return it->second.get();
        }

        std::filesystem::path filePath(assetKey);
        if (filePath.is_relative())
        {
            filePath = m_projectRoot / filePath;
        }

        if (!std::filesystem::exists(filePath))
        {
            ENGINE_LOG_WARN("Rendering", "Mesh asset not found: " + filePath.string());
            m_cache.emplace(key, nullptr);
            return nullptr;
        }

        MeshData cpuMesh{};
        if (!GLTFLoader::LoadFromFile(filePath, cpuMesh))
        {
            m_cache.emplace(key, nullptr);
            return nullptr;
        }

        auto gpuMesh = std::make_unique<GPUMesh>();
        if (!gpuMesh->Upload(*m_device, cpuMesh))
        {
            m_cache.emplace(key, nullptr);
            return nullptr;
        }

        const GPUMesh* rawPtr = gpuMesh.get();
        m_cache.emplace(key, std::move(gpuMesh));
        return rawPtr;
    }

    bool MeshLibrary::IsLoaded(const std::string& assetKey) const noexcept
    {
        return m_cache.find(NormalizeMeshKey(m_projectRoot, assetKey)) != m_cache.end();
    }

    bool MeshLibrary::RegisterLoadedMesh(const std::string& assetKey, const MeshData& meshData)
    {
        if (assetKey.empty() || !m_device)
        {
            return false;
        }
        const std::string key = NormalizeMeshKey(m_projectRoot, assetKey);
        if (m_cache.find(key) != m_cache.end())
        {
            return true;
        }
        auto gpuMesh = std::make_unique<GPUMesh>();
        if (!gpuMesh->Upload(*m_device, meshData))
        {
            m_cache.emplace(key, nullptr);
            return false;
        }
        m_cache.emplace(key, std::move(gpuMesh));
        return true;
    }

    bool MeshLibrary::ReloadAsset(const std::string& assetKey)
    {
        if (assetKey.empty() || assetKey.rfind("Primitive:", 0) == 0)
        {
            return m_cache.find(assetKey) != m_cache.end();
        }

        const std::string key = NormalizeMeshKey(m_projectRoot, assetKey);
        const auto it = m_cache.find(key);
        if (it != m_cache.end())
        {
            if (it->second)
            {
                it->second->Shutdown(m_device);
            }
            m_cache.erase(it);
        }
        return GetOrLoad(assetKey) != nullptr;
    }

    std::vector<std::string> MeshLibrary::ScanArtModelAssets() const
    {
        std::vector<std::string> results;
        const std::filesystem::path artRoot = m_projectRoot / "Assets" / "Art";
        if (!std::filesystem::exists(artRoot))
        {
            return results;
        }

        std::error_code ec;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(artRoot, ec))
        {
            if (!entry.is_regular_file())
            {
                continue;
            }
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext == ".glb" || ext == ".gltf")
            {
                const auto rel = std::filesystem::relative(entry.path(), m_projectRoot, ec);
                results.push_back(rel.generic_string());
            }
        }
        std::sort(results.begin(), results.end());
        return results;
    }

    bool MeshLibrary::RegisterPrimitive(const std::string& key, const MeshData& meshData)
    {
        auto gpuMesh = std::make_unique<GPUMesh>();
        if (!gpuMesh->Upload(*m_device, meshData))
        {
            return false;
        }
        m_cache.emplace(key, std::move(gpuMesh));
        return true;
    }
} // namespace Engine::Rendering
