#include "Editor/Panels/AssetBrowserPanel.h"

#if WITH_EDITOR

#include "Editor/EditorWindowIds.h"
#include "System/Core/JobSystem.h"
#include "System/Core/Logger.h"

#include <DirectXTex.h>
#include <rapidjson/document.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

namespace Editor
{
    namespace
    {
        std::string ToLowerAscii(std::string s)
        {
            for (char& c : s)
            {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return s;
        }

        std::string NormalizeSlashes(const std::filesystem::path& p)
        {
            std::string s = p.generic_string();
            return s;
        }

        std::string GenerateGuidString()
        {
            thread_local std::mt19937_64 rng{ std::random_device{}() };
            const std::uint64_t a = rng();
            const std::uint64_t b = rng();
            char buf[40]{};
            std::snprintf(
                buf, sizeof(buf),
                "%08x-%04x-%04x-%04x-%012llx",
                static_cast<unsigned int>((a >> 32) & 0xFFFFFFFFu),
                static_cast<unsigned int>((a >> 16) & 0xFFFFu),
                static_cast<unsigned int>((a & 0x0FFFu) | 0x4000u),
                static_cast<unsigned int>(((b >> 48) & 0x3FFFu) | 0x8000u),
                static_cast<unsigned long long>(b & 0xFFFFFFFFFFFFull));
            return buf;
        }

        AssetCategory ClassifyAsset(const std::string& relPathLower, const std::string& extLower)
        {
            if (extLower == ".gltf" || extLower == ".glb" || extLower == ".fbx" || extLower == ".obj")
                return AssetCategory::Model;
            if (extLower == ".png" || extLower == ".jpg" || extLower == ".jpeg" || extLower == ".tga" || extLower == ".dds" || extLower == ".bmp" || extLower == ".hdr")
                return AssetCategory::Texture;
            if (extLower == ".hlsl" || extLower == ".hlsli" || extLower == ".cso")
                return AssetCategory::Shader;
            if (extLower == ".ttf" || extLower == ".otf" || extLower == ".fnt")
                return AssetCategory::Font;
            if (extLower == ".wav" || extLower == ".ogg" || extLower == ".mp3")
                return AssetCategory::Sound;
            if (extLower == ".anim" || relPathLower.find("/animations/") != std::string::npos)
                return AssetCategory::Animation;
            if (extLower == ".prefab" || relPathLower.find("/prefabs/") != std::string::npos)
                return AssetCategory::Prefab;
            if (extLower == ".scene" || relPathLower.find("/scenes/") != std::string::npos || extLower == ".navmesh")
                return AssetCategory::Scene;
            if (relPathLower.find("/vfx/") != std::string::npos)
                return AssetCategory::VFX;
            return AssetCategory::Data;
        }

        const char* CategoryLabel(AssetCategory c) noexcept
        {
            switch (c)
            {
            case AssetCategory::All:       return "All";
            case AssetCategory::Model:     return "Model";
            case AssetCategory::Texture:   return "Texture";
            case AssetCategory::Shader:    return "Shader";
            case AssetCategory::Animation: return "Animation";
            case AssetCategory::Font:      return "Font";
            case AssetCategory::Scene:     return "Scene";
            case AssetCategory::Prefab:    return "Prefab";
            case AssetCategory::Sound:     return "Sound";
            case AssetCategory::Data:      return "Data";
            case AssetCategory::VFX:       return "VFX";
            default:                       return "Data";
            }
        }

        ImVec4 CategoryColor(AssetCategory c) noexcept
        {
            switch (c)
            {
            case AssetCategory::Model:     return ImVec4(0.95f, 0.65f, 0.25f, 1.0f);
            case AssetCategory::Texture:   return ImVec4(0.30f, 0.88f, 0.50f, 1.0f);
            case AssetCategory::Shader:    return ImVec4(0.75f, 0.50f, 0.98f, 1.0f);
            case AssetCategory::Animation: return ImVec4(0.95f, 0.48f, 0.72f, 1.0f);
            case AssetCategory::Font:      return ImVec4(0.82f, 0.82f, 0.88f, 1.0f);
            case AssetCategory::Scene:     return ImVec4(0.32f, 0.78f, 0.98f, 1.0f);
            case AssetCategory::Prefab:    return ImVec4(0.45f, 0.68f, 1.00f, 1.0f);
            case AssetCategory::Sound:     return ImVec4(1.00f, 0.82f, 0.28f, 1.0f);
            case AssetCategory::VFX:       return ImVec4(1.00f, 0.45f, 0.30f, 1.0f);
            default:                       return ImVec4(0.65f, 0.75f, 0.85f, 1.0f);
            }
        }

        std::string ReadGuidFromMeta(const std::filesystem::path& metaPath)
        {
            std::ifstream ifs(metaPath);
            if (!ifs) return {};
            std::stringstream ss;
            ss << ifs.rdbuf();
            rapidjson::Document doc;
            if (doc.Parse(ss.str().c_str()).HasParseError() || !doc.IsObject()) return {};
            if (doc.HasMember("guid") && doc["guid"].IsString())
            {
                return doc["guid"].GetString();
            }
            return {};
        }

        bool WriteMetaFile(const std::filesystem::path& assetPath, AssetCategory category, std::uintmax_t fileSize, std::string& outGuid)
        {
            outGuid = GenerateGuidString();
            rapidjson::Document doc;
            doc.SetObject();
            auto& alloc = doc.GetAllocator();
            doc.AddMember("guid", rapidjson::Value(outGuid.c_str(), alloc), alloc);
            doc.AddMember("type", rapidjson::Value(CategoryLabel(category), alloc), alloc);
            const std::string rel = NormalizeSlashes(assetPath);
            doc.AddMember("sourcePath", rapidjson::Value(rel.c_str(), alloc), alloc);
            doc.AddMember("fileSize", static_cast<std::uint64_t>(fileSize), alloc);

            rapidjson::StringBuffer sb;
            rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(sb);
            doc.Accept(writer);

            std::ofstream ofs(assetPath.string() + ".meta", std::ios::trunc);
            if (!ofs) return false;
            ofs << sb.GetString() << "\n";
            return ofs.good();
        }

        std::wstring Utf8ToWidePath(const std::string& utf8)
        {
            if (utf8.empty()) return {};
            const int len = ::MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
            if (len <= 0) return {};
            std::wstring out(static_cast<std::size_t>(len), L'\0');
            ::MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), out.data(), len);
            return out;
        }

        bool IsNormalMapPath(const std::string& pathLower)
        {
            return pathLower.find("_normal") != std::string::npos ||
                   pathLower.find("_nrm") != std::string::npos ||
                   pathLower.find("normalmap") != std::string::npos ||
                   pathLower.find("_n.") != std::string::npos;
        }

        bool ConvertTextureToDdsCache(const std::filesystem::path& srcPath, bool forceRebuild, bool& outSkipped)
        {
            outSkipped = false;
            const std::filesystem::path dstPath(srcPath.string() + ".cache.dds");
            std::error_code ec;
            if (!forceRebuild && std::filesystem::exists(dstPath, ec))
            {
                const auto srcTime = std::filesystem::last_write_time(srcPath, ec);
                const auto dstTime = std::filesystem::last_write_time(dstPath, ec);
                if (!ec && dstTime >= srcTime)
                {
                    outSkipped = true;
                    return true;
                }
            }

            const std::wstring wSrc = Utf8ToWidePath(srcPath.string());
            const std::wstring wDst = Utf8ToWidePath(dstPath.string());
            const std::string extLower = ToLowerAscii(srcPath.extension().string());

            DirectX::TexMetadata meta{};
            DirectX::ScratchImage srcImg;
            HRESULT hr = E_FAIL;
            if (extLower == ".tga")
            {
                hr = DirectX::LoadFromTGAFile(wSrc.c_str(), &meta, srcImg);
            }
            else if (extLower == ".hdr")
            {
                hr = DirectX::LoadFromHDRFile(wSrc.c_str(), &meta, srcImg);
            }
            else
            {
                hr = DirectX::LoadFromWICFile(wSrc.c_str(), DirectX::WIC_FLAGS_FORCE_RGB, &meta, srcImg);
            }
            if (FAILED(hr))
            {
                return false;
            }

            // Ensure dimensions are >= 4 and multiples of 4 for BC compression
            const std::size_t alignedW = std::max<std::size_t>(4u, (meta.width + 3u) & ~std::size_t(3u));
            const std::size_t alignedH = std::max<std::size_t>(4u, (meta.height + 3u) & ~std::size_t(3u));

            DirectX::ScratchImage resizedImg;
            const DirectX::ScratchImage* workingImg = &srcImg;
            if (alignedW != meta.width || alignedH != meta.height)
            {
                if (SUCCEEDED(DirectX::Resize(
                        srcImg.GetImages(), srcImg.GetImageCount(), meta,
                        alignedW, alignedH, DirectX::TEX_FILTER_FANT, resizedImg)))
                {
                    workingImg = &resizedImg;
                    meta = resizedImg.GetMetadata();
                }
            }

            // Generate full mipmap chain
            DirectX::ScratchImage mipChain;
            if (SUCCEEDED(DirectX::GenerateMipMaps(
                    workingImg->GetImages(), workingImg->GetImageCount(), meta,
                    DirectX::TEX_FILTER_FANT, 0, mipChain)))
            {
                workingImg = &mipChain;
                meta = mipChain.GetMetadata();
            }

            const std::string lowerFull = ToLowerAscii(srcPath.generic_string());
            const DXGI_FORMAT targetFmt = IsNormalMapPath(lowerFull)
                ? DXGI_FORMAT_BC5_UNORM
                : DXGI_FORMAT_BC3_UNORM_SRGB; // Fast high-quality CPU BC compression (BC3/DXT5 or BC5 for normals)

            DirectX::ScratchImage compressed;
            hr = DirectX::Compress(
                workingImg->GetImages(),
                workingImg->GetImageCount(),
                meta,
                targetFmt,
                DirectX::TEX_COMPRESS_PARALLEL,
                DirectX::TEX_THRESHOLD_DEFAULT,
                compressed);
            if (FAILED(hr))
            {
                // Fallback: save uncompressed RGBA mipmapped DDS
                hr = DirectX::SaveToDDSFile(
                    workingImg->GetImages(),
                    workingImg->GetImageCount(),
                    meta,
                    DirectX::DDS_FLAGS_NONE,
                    wDst.c_str());
                return SUCCEEDED(hr);
            }

            hr = DirectX::SaveToDDSFile(
                compressed.GetImages(),
                compressed.GetImageCount(),
                compressed.GetMetadata(),
                DirectX::DDS_FLAGS_NONE,
                wDst.c_str());
            return SUCCEEDED(hr);
        }
    } // namespace

    void AssetBrowserWindow::Refresh(const Engine::Rendering::MeshLibrary& meshLibrary)
    {
        m_discoveredArtModels = meshLibrary.ScanArtModelAssets();
        ScanAllAssets();
        m_scannedOnce = true;
    }

    void AssetBrowserWindow::ScanAllAssets()
    {
        m_allAssets.clear();
        m_selectedAssetIdx = -1;

        std::error_code ec;
        const std::filesystem::path root("Assets");
        if (!std::filesystem::exists(root, ec))
        {
            return;
        }

        for (auto it = std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, ec);
             it != std::filesystem::recursive_directory_iterator();
             it.increment(ec))
        {
            if (ec || !it->is_regular_file(ec)) continue;
            const auto& p = it->path();
            const std::string fileName = p.filename().string();
            const std::string extLower = ToLowerAscii(p.extension().string());
            const std::string fileLower = ToLowerAscii(fileName);

            // Skip generated sidecars / temp files / binary gltf buffers
            if (extLower == ".meta" || extLower == ".bak" || extLower == ".tmp" || extLower == ".bin")
            {
                continue;
            }
            if (fileLower.size() >= 10u && fileLower.compare(fileLower.size() - 10u, 10u, ".cache.dds") == 0)
            {
                continue;
            }

            AssetEntry entry{};
            entry.RelativePath = NormalizeSlashes(p);
            entry.FileName = fileName;
            entry.ExtensionLower = extLower;
            entry.Category = ClassifyAsset(ToLowerAscii(entry.RelativePath), extLower);
            entry.FileSizeBytes = std::filesystem::file_size(p, ec);

            const std::filesystem::path metaPath(p.string() + ".meta");
            entry.HasMeta = std::filesystem::exists(metaPath, ec);
            if (entry.HasMeta)
            {
                entry.Guid = ReadGuidFromMeta(metaPath);
            }
            if (entry.Category == AssetCategory::Texture && extLower != ".dds")
            {
                entry.HasDdsCache = std::filesystem::exists(p.string() + ".cache.dds", ec);
            }
            m_allAssets.push_back(std::move(entry));
        }

        std::sort(m_allAssets.begin(), m_allAssets.end(),
            [](const AssetEntry& a, const AssetEntry& b) { return a.RelativePath < b.RelativePath; });
    }

    void AssetBrowserWindow::ScanAndCreateMetaFiles()
    {
        std::error_code ec;
        const std::filesystem::path root("Assets");
        if (!std::filesystem::exists(root, ec)) return;

        // Clean up orphan .meta files
        std::vector<std::filesystem::path> orphans;
        for (auto it = std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, ec);
             it != std::filesystem::recursive_directory_iterator();
             it.increment(ec))
        {
            if (ec || !it->is_regular_file(ec)) continue;
            if (ToLowerAscii(it->path().extension().string()) == ".meta")
            {
                const std::string s = it->path().string();
                const std::filesystem::path orig(s.substr(0, s.size() - 5u));
                if (!std::filesystem::exists(orig, ec))
                {
                    orphans.push_back(it->path());
                }
            }
        }
        for (const auto& o : orphans)
        {
            std::filesystem::remove(o, ec);
        }

        int createdCount = 0;
        for (auto& a : m_allAssets)
        {
            if (!a.HasMeta)
            {
                std::string guid;
                if (WriteMetaFile(a.RelativePath, a.Category, a.FileSizeBytes, guid))
                {
                    a.HasMeta = true;
                    a.Guid = guid;
                    ++createdCount;
                }
            }
        }

        char buf[160]{};
        std::snprintf(buf, sizeof(buf), "Meta処理完了: 新規 %d 件作成 / 孤立 %zu 件整理", createdCount, orphans.size());
        m_statusBanner = buf;
        ENGINE_LOG_INFO("AssetBrowser", m_statusBanner);
    }

    void AssetBrowserWindow::StartDdsConversionAsync(bool forceRebuild)
    {
        bool expected = false;
        if (!m_ddsRunning.compare_exchange_strong(expected, true))
        {
            return;
        }

        std::vector<std::filesystem::path> targets;
        for (const auto& a : m_allAssets)
        {
            if (a.Category == AssetCategory::Texture && a.ExtensionLower != ".dds")
            {
                targets.emplace_back(a.RelativePath);
            }
        }

        m_ddsDone.store(0);
        m_ddsTotal.store(static_cast<int>(targets.size()));
        m_ddsConverted.store(0);
        m_ddsSkipped.store(0);

        if (targets.empty())
        {
            m_ddsRunning.store(false);
            m_statusBanner = "DDS変換対象のテクスチャはありませんでした";
            return;
        }

        auto work = [this, targets = std::move(targets), forceRebuild]()
        {
            HRESULT comHr = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            for (const auto& p : targets)
            {
                {
                    std::lock_guard<std::mutex> lock(m_ddsStatusMutex);
                    m_ddsCurrentFile = p.filename().string();
                }
                bool skipped = false;
                if (ConvertTextureToDdsCache(p, forceRebuild, skipped))
                {
                    if (skipped) m_ddsSkipped.fetch_add(1);
                    else m_ddsConverted.fetch_add(1);
                }
                m_ddsDone.fetch_add(1);
            }
            if (SUCCEEDED(comHr))
            {
                ::CoUninitialize();
            }
            m_ddsRunning.store(false);
            ENGINE_LOG_INFO(
                "AssetBrowser",
                "DDS optimization finished: converted=" + std::to_string(m_ddsConverted.load()) +
                ", skipped=" + std::to_string(m_ddsSkipped.load()));
        };

        if (System::Core::JobSystem::Instance().IsRunning())
        {
            System::Core::JobSystem::Instance().PushJob(std::move(work), System::Core::JobPriority::Low);
        }
        else
        {
            work();
        }
    }

    void AssetBrowserWindow::ApplyModelToSelected(
        const std::string& assetPath,
        bool isPlayMode,
        Engine::Rendering::RenderPipeline& renderPipeline,
        Engine::Scene::World& world,
        Engine::Scene::EntityId selectedEntityId,
        char* outMeshPathBuffer,
        std::size_t meshPathBufferSize)
    {
        auto* selectedEntity = world.FindEntity(selectedEntityId);
        if (!selectedEntity || isPlayMode)
        {
            m_statusBanner = "ヒエラルキーでオブジェクトを選択してください (編集中のみ適用可)";
            ENGINE_LOG_WARN("AssetBrowser", "Select an entity in Hierarchy first to assign " + assetPath);
            return;
        }

        selectedEntity->MeshRenderer.Enabled = true;
        selectedEntity->MeshRenderer.MeshAssetPath = assetPath;
        if (outMeshPathBuffer && meshPathBufferSize > 0)
        {
            std::snprintf(outMeshPathBuffer, meshPathBufferSize, "%s", assetPath.c_str());
        }
        if (const auto* mesh = renderPipeline.GetMeshLibrary().GetOrLoad(assetPath))
        {
            if (mesh->GetSkeleton().HasBones())
            {
                selectedEntity->Animator.Enabled = true;
                if (!mesh->GetAnimations().empty())
                {
                    selectedEntity->Animator.ActiveClipName = mesh->GetAnimations().front().Name;
                }
            }
        }
        m_statusBanner = selectedEntity->Name + " にモデルを適用しました";
        ENGINE_LOG_INFO("AssetBrowser", "Assigned " + assetPath + " to " + selectedEntity->Name);
    }

    void AssetBrowserWindow::SpawnModelIntoScene(
        const std::string& assetPath,
        bool isPlayMode,
        Engine::Rendering::RenderPipeline& renderPipeline,
        Engine::Scene::World& world)
    {
        if (isPlayMode) return;
        const std::filesystem::path p(assetPath);
        const std::string baseName = p.stem().string();
        const auto id = world.CreateEntity(baseName + "_" + std::to_string(world.GetEntities().size()));
        if (auto* rec = world.FindEntity(id))
        {
            rec->MeshRenderer.Enabled = true;
            rec->MeshRenderer.MeshAssetPath = assetPath;
            rec->Transform.Dirty = true;
            if (const auto* mesh = renderPipeline.GetMeshLibrary().GetOrLoad(assetPath))
            {
                if (mesh->GetSkeleton().HasBones())
                {
                    rec->Animator.Enabled = true;
                    if (!mesh->GetAnimations().empty())
                    {
                        rec->Animator.ActiveClipName = mesh->GetAnimations().front().Name;
                    }
                }
            }
            world.UpdateTransforms();
            m_statusBanner = "シーンに配置しました: " + rec->Name;
            ENGINE_LOG_INFO("AssetBrowser", "Spawned model into scene: " + assetPath);
        }
    }

    void AssetBrowserWindow::Draw(
        bool isPlayMode,
        Engine::Rendering::RenderPipeline& renderPipeline,
        Engine::Scene::World& world,
        Engine::Scene::EntityId selectedEntityId,
        char* outMeshPathBuffer,
        std::size_t meshPathBufferSize)
    {
        if (!m_scannedOnce)
        {
            Refresh(renderPipeline.GetMeshLibrary());
        }

        if (!ImGui::Begin(WinId::AssetBrowser))
        {
            ImGui::End();
            return;
        }

        // Row 1: Asset Pipeline Toolbar (FrameworkDx12 style!)
        if (ImGui::Button("再スキャン (Rebuild)"))
        {
            Refresh(renderPipeline.GetMeshLibrary());
            m_statusBanner = "全アセットを再スキャンしました (" + std::to_string(m_allAssets.size()) + " 件)";
        }
        ImGui::SameLine();
        if (ImGui::Button("Metaファイル一括作成 (Scan/Create)"))
        {
            ScanAndCreateMetaFiles();
        }
        ImGui::SameLine();

        const bool ddsBusy = m_ddsRunning.load();
        if (ddsBusy) ImGui::BeginDisabled();
        if (ImGui::Button("全テクスチャ DDS 最適化 (Convert to DDS)"))
        {
            StartDdsConversionAsync(false);
        }
        ImGui::SameLine();
        if (ImGui::Button("強制再最適化"))
        {
            StartDdsConversionAsync(true);
        }
        if (ddsBusy) ImGui::EndDisabled();

        if (ddsBusy)
        {
            ImGui::SameLine();
            const int done = m_ddsDone.load();
            const int total = std::max(1, m_ddsTotal.load());
            std::string curFile;
            {
                std::lock_guard<std::mutex> lock(m_ddsStatusMutex);
                curFile = m_ddsCurrentFile;
            }
            char progTxt[128]{};
            std::snprintf(progTxt, sizeof(progTxt), "DDS変換中 %d/%d (%s)", done, total, curFile.c_str());
            ImGui::ProgressBar(static_cast<float>(done) / static_cast<float>(total), ImVec2(240.0f, 0.0f), progTxt);
        }
        else if (!m_statusBanner.empty())
        {
            ImGui::SameLine(0.0f, 12.0f);
            ImGui::TextColored(ImVec4(0.42f, 0.92f, 0.58f, 1.0f), "%s", m_statusBanner.c_str());
        }

        // Row 2: Search + View Mode Toggle
        ImGui::SetNextItemWidth(240.0f);
        ImGui::InputTextWithHint("##AssetSearch", "ファイル名・パスで検索...", m_searchBuffer, sizeof(m_searchBuffer));
        ImGui::SameLine();
        if (ImGui::Button("クリア"))
        {
            m_searchBuffer[0] = '\0';
        }
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        if (ImGui::Button(m_gridView ? "グリッド表示" : "リスト表示"))
        {
            m_gridView = !m_gridView;
        }

        // Filter matching indices
        const std::string queryLower = ToLowerAscii(m_searchBuffer);
        std::vector<int> filteredIndices;
        filteredIndices.reserve(m_allAssets.size());
        for (int i = 0; i < static_cast<int>(m_allAssets.size()); ++i)
        {
            const auto& a = m_allAssets[static_cast<std::size_t>(i)];
            if (m_activeCategory != AssetCategory::All && a.Category != m_activeCategory) continue;
            if (!queryLower.empty() && ToLowerAscii(a.RelativePath).find(queryLower) == std::string::npos) continue;
            filteredIndices.push_back(i);
        }

        ImGui::SameLine();
        ImGui::TextDisabled("(%zu 件 / 全 %zu 件)", filteredIndices.size(), m_allAssets.size());

        // Row 3: Category Filter Pills
        static constexpr AssetCategory kCategories[] = {
            AssetCategory::All,
            AssetCategory::Model,
            AssetCategory::Texture,
            AssetCategory::Shader,
            AssetCategory::VFX,
            AssetCategory::Animation,
            AssetCategory::Font,
            AssetCategory::Scene,
            AssetCategory::Prefab,
            AssetCategory::Sound,
            AssetCategory::Data
        };
        for (int ci = 0; ci < static_cast<int>(IM_ARRAYSIZE(kCategories)); ++ci)
        {
            if (ci > 0) ImGui::SameLine(0.0f, 4.0f);
            const AssetCategory cat = kCategories[ci];
            const bool active = (m_activeCategory == cat);
            if (active)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.48f, 0.84f, 1.0f));
            }
            if (ImGui::SmallButton(CategoryLabel(cat)))
            {
                m_activeCategory = cat;
            }
            if (active)
            {
                ImGui::PopStyleColor();
            }
        }

        ImGui::Separator();

        // Split content: Left browser | Right quick details card when an asset is selected
        const bool hasSelection = (m_selectedAssetIdx >= 0 && m_selectedAssetIdx < static_cast<int>(m_allAssets.size()));
        const float detailW = hasSelection ? 270.0f : 0.0f;
        const float listW = std::max(220.0f, ImGui::GetContentRegionAvail().x - (hasSelection ? (detailW + 8.0f) : 0.0f));

        ImGui::BeginChild("##AssetBrowserContent", ImVec2(listW, 0.0f), true);
        if (filteredIndices.empty())
        {
            ImGui::TextDisabled("条件に一致するアセットが見つかりません。");
        }
        else if (m_gridView)
        {
            const float cellW = 132.0f;
            const float cellH = 62.0f;
            const int cols = std::max(1, static_cast<int>((listW - 16.0f) / (cellW + 6.0f)));
            int colIdx = 0;

            for (int idx : filteredIndices)
            {
                const auto& a = m_allAssets[static_cast<std::size_t>(idx)];
                const bool isSel = (idx == m_selectedAssetIdx);
                if (colIdx > 0) ImGui::SameLine(0.0f, 6.0f);

                ImGui::PushID(idx);
                const ImVec2 p0 = ImGui::GetCursorScreenPos();
                const ImVec2 p1(p0.x + cellW, p0.y + cellH);

                if (ImGui::InvisibleButton("##Tile", ImVec2(cellW, cellH)))
                {
                    m_selectedAssetIdx = idx;
                }
                const bool hovered = ImGui::IsItemHovered();
                if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && a.Category == AssetCategory::Model)
                {
                    ApplyModelToSelected(a.RelativePath, isPlayMode, renderPipeline, world, selectedEntityId, outMeshPathBuffer, meshPathBufferSize);
                }

                ImDrawList* dl = ImGui::GetWindowDrawList();
                const ImVec4 c = CategoryColor(a.Category);
                const ImU32 bg = isSel
                    ? IM_COL32(34, 62, 92, 255)
                    : (hovered ? IM_COL32(38, 44, 58, 255) : IM_COL32(22, 26, 35, 255));
                const ImU32 border = isSel
                    ? IM_COL32(95, 205, 255, 255)
                    : IM_COL32(55, 64, 80, 190);
                const ImU32 stripe = ImGui::ColorConvertFloat4ToU32(c);

                dl->AddRectFilled(p0, p1, bg, 5.0f);
                dl->AddRectFilled(p0, ImVec2(p0.x + cellW, p0.y + 4.0f), stripe, 5.0f, ImDrawFlags_RoundCornersTop);
                dl->AddRect(p0, p1, border, 5.0f, 0, isSel ? 1.8f : 1.0f);

                char badge[32]{};
                std::snprintf(badge, sizeof(badge), "%s%s", CategoryLabel(a.Category), a.HasDdsCache ? " [DDS]" : "");
                dl->AddText(ImVec2(p0.x + 7.0f, p0.y + 10.0f), stripe, badge);

                std::string shortName = a.FileName;
                if (shortName.size() > 17u) shortName = shortName.substr(0, 15u) + "..";
                dl->AddText(ImVec2(p0.x + 7.0f, p0.y + 28.0f), IM_COL32(235, 240, 248, 255), shortName.c_str());

                char sizeBuf[32]{};
                if (a.FileSizeBytes >= 1024u * 1024u)
                    std::snprintf(sizeBuf, sizeof(sizeBuf), "%.1f MB", static_cast<double>(a.FileSizeBytes) / (1024.0 * 1024.0));
                else
                    std::snprintf(sizeBuf, sizeof(sizeBuf), "%.1f KB", static_cast<double>(a.FileSizeBytes) / 1024.0);
                dl->AddText(ImVec2(p0.x + 7.0f, p0.y + 45.0f), IM_COL32(145, 158, 175, 220), sizeBuf);

                if (hovered)
                {
                    ImGui::BeginTooltip();
                    ImGui::TextUnformatted(a.RelativePath.c_str());
                    if (!a.Guid.empty()) ImGui::TextDisabled("GUID: %s", a.Guid.c_str());
                    if (a.Category == AssetCategory::Model)
                        ImGui::TextColored(ImVec4(0.4f, 0.9f, 1.0f, 1.0f), "ダブルクリック: 選択オブジェクトへ適用");
                    ImGui::EndTooltip();
                }

                ImGui::PopID();
                if (++colIdx >= cols) colIdx = 0;
            }
        }
        else
        {
            if (ImGui::BeginTable("##AssetListTable", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable))
            {
                ImGui::TableSetupColumn("種別", ImGuiTableColumnFlags_WidthFixed, 76.0f);
                ImGui::TableSetupColumn("ファイル名", ImGuiTableColumnFlags_WidthFixed, 190.0f);
                ImGui::TableSetupColumn("パス", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("サイズ", ImGuiTableColumnFlags_WidthFixed, 75.0f);
                ImGui::TableHeadersRow();

                for (int idx : filteredIndices)
                {
                    const auto& a = m_allAssets[static_cast<std::size_t>(idx)];
                    const bool isSel = (idx == m_selectedAssetIdx);
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextColored(CategoryColor(a.Category), "%s", CategoryLabel(a.Category));
                    ImGui::TableNextColumn();
                    ImGui::PushID(idx);
                    if (ImGui::Selectable(a.FileName.c_str(), isSel, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick))
                    {
                        m_selectedAssetIdx = idx;
                        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && a.Category == AssetCategory::Model)
                        {
                            ApplyModelToSelected(a.RelativePath, isPlayMode, renderPipeline, world, selectedEntityId, outMeshPathBuffer, meshPathBufferSize);
                        }
                    }
                    ImGui::PopID();
                    ImGui::TableNextColumn();
                    ImGui::TextDisabled("%s", a.RelativePath.c_str());
                    ImGui::TableNextColumn();
                    if (a.FileSizeBytes >= 1024u * 1024u)
                        ImGui::Text("%.1f MB", static_cast<double>(a.FileSizeBytes) / (1024.0 * 1024.0));
                    else
                        ImGui::Text("%.1f KB", static_cast<double>(a.FileSizeBytes) / 1024.0);
                }
                ImGui::EndTable();
            }
        }
        ImGui::EndChild();

        // Right quick detail & action panel
        if (hasSelection)
        {
            const auto& sel = m_allAssets[static_cast<std::size_t>(m_selectedAssetIdx)];
            ImGui::SameLine();
            ImGui::BeginChild("##AssetDetailBox", ImVec2(detailW, 0.0f), true);
            ImGui::TextColored(CategoryColor(sel.Category), "[%s]", CategoryLabel(sel.Category));
            ImGui::SameLine();
            ImGui::TextWrapped("%s", sel.FileName.c_str());
            ImGui::Separator();
            ImGui::TextDisabled("パス: %s", sel.RelativePath.c_str());
            if (!sel.Guid.empty())
            {
                ImGui::TextDisabled("GUID: %s", sel.Guid.c_str());
                if (ImGui::SmallButton("GUIDコピー"))
                {
                    ImGui::SetClipboardText(sel.Guid.c_str());
                }
            }
            else
            {
                ImGui::TextDisabled("Meta: 未作成 (上部ボタンで一括生成可)");
            }

            if (sel.Category == AssetCategory::Texture && sel.HasDdsCache)
            {
                ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.55f, 1.0f), "● DDS最適化キャッシュあり");
            }

            if (sel.Category == AssetCategory::Model)
            {
                ImGui::Spacing();
                if (ImGui::Button("選択オブジェクトに適用", ImVec2(-1.0f, 26.0f)))
                {
                    ApplyModelToSelected(sel.RelativePath, isPlayMode, renderPipeline, world, selectedEntityId, outMeshPathBuffer, meshPathBufferSize);
                }
                if (ImGui::Button("+ シーンに新規配置 (Spawn)", ImVec2(-1.0f, 26.0f)))
                {
                    SpawnModelIntoScene(sel.RelativePath, isPlayMode, renderPipeline, world);
                }
            }
            ImGui::EndChild();
        }

        ImGui::End();
    }
} // namespace Editor

#endif // WITH_EDITOR
