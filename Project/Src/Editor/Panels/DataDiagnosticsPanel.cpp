#include "Editor/Panels/DataDiagnosticsPanel.h"

#if WITH_EDITOR

#include "Editor/EditorWindowIds.h"
#include "System/Core/Logger.h"

#include <rapidjson/document.h>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace Editor
{
    namespace
    {
        std::string ToLowerStr(std::string s)
        {
            for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return s;
        }

        bool ParseJsonFile(const std::filesystem::path& path, rapidjson::Document& outDoc, std::string& outErr)
        {
            std::ifstream ifs(path);
            if (!ifs)
            {
                outErr = "ファイルを開けませんでした";
                return false;
            }
            std::stringstream ss;
            ss << ifs.rdbuf();
            const std::string content = ss.str();
            if (outDoc.Parse(content.c_str()).HasParseError())
            {
                outErr = "JSON構文エラー (offset " + std::to_string(outDoc.GetErrorOffset()) + ")";
                return false;
            }
            return true;
        }

        bool FileExistsRelative(const std::string& path)
        {
            if (path.empty()) return false;
            std::error_code ec;
            return std::filesystem::exists(std::filesystem::path(path), ec);
        }
    } // namespace

    void DataDiagnosticsWindow::PushIssue(
        DataValidationIssue::Severity level,
        std::string category,
        std::string assetPath,
        std::string message)
    {
        if (level == DataValidationIssue::Severity::Error) ++m_errorCount;
        else ++m_warningCount;
        m_issues.push_back({ level, std::move(category), std::move(assetPath), std::move(message) });
    }

    void DataDiagnosticsWindow::ValidateAll(
        const Game::CharacterLibrary& characterLibrary,
        const Engine::Serialization::ActionLibrary& actionLibrary,
        Engine::Rendering::MeshLibrary& meshLibrary)
    {
        m_issues.clear();
        m_errorCount = 0;
        m_warningCount = 0;
        m_hasScannedOnce = true;

        std::error_code ec;

        // 1. Characters (*.character.json)
        for (const auto& arch : characterLibrary.GetAll())
        {
            const std::string src = "Assets/Data/Characters/" + arch.CharacterId + ".character.json";
            if (arch.ModelAssetPath.empty())
            {
                PushIssue(DataValidationIssue::Severity::Error, "Character", src, "ModelAssetPath が空です");
            }
            else if (arch.ModelAssetPath.rfind("Primitive:", 0) != 0 && !FileExistsRelative(arch.ModelAssetPath))
            {
                PushIssue(DataValidationIssue::Severity::Error, "Character", src, "参照モデルが存在しません: " + arch.ModelAssetPath);
            }
            else if (arch.ModelAssetPath.rfind("Primitive:", 0) != 0)
            {
                // Verify animation clips exist on skeleton if mesh is already loaded
                if (const auto* mesh = meshLibrary.GetOrLoad(arch.ModelAssetPath))
                {
                    auto checkClip = [&](const char* slot, const std::string& clipName, bool required)
                    {
                        if (clipName.empty()) return;
                        if (mesh->FindAnimationClip(clipName) == nullptr)
                        {
                            PushIssue(
                                required ? DataValidationIssue::Severity::Warning : DataValidationIssue::Severity::Warning,
                                "Animation",
                                src,
                                std::string(slot) + " クリップ '" + clipName + "' がモデル内に見つかりません");
                        }
                    };
                    checkClip("Idle", arch.Clips.Idle, true);
                    checkClip("Run", arch.Clips.Run, false);
                    checkClip("Died", arch.Clips.Died, false);
                    if (arch.InitialRoarDuration > 0.01f || arch.EnrageRoarDuration > 0.01f)
                    {
                        checkClip("Roar", arch.Clips.Roar, true);
                    }
                }
            }

            if (!arch.WeaponModelPath.empty() && !FileExistsRelative(arch.WeaponModelPath))
            {
                PushIssue(DataValidationIssue::Severity::Error, "Character", src, "武器モデルが存在しません: " + arch.WeaponModelPath);
            }

            if (!arch.ActionSetId.empty() && actionLibrary.FindActionSet(arch.ActionSetId) == nullptr)
            {
                PushIssue(DataValidationIssue::Severity::Error, "Character", src, "ActionSetId が見つかりません: " + arch.ActionSetId);
            }

            if (arch.MaxHP <= 0.0f)
            {
                PushIssue(DataValidationIssue::Severity::Error, "Character", src, "MaxHP が 0 以下です");
            }
            if (arch.HurtBoxRadius <= 0.05f)
            {
                PushIssue(DataValidationIssue::Severity::Warning, "Character", src, "HurtBoxRadius が極端に小さいです");
            }
        }

        // 2. Actions (*.actions.json)
        for (const auto& cid : actionLibrary.GetCharacterIds())
        {
            const auto* set = actionLibrary.FindActionSet(cid);
            if (!set) continue;
            const std::string src = "Assets/Data/Actions/" + cid + ".actions.json";

            if (set->Actions.empty())
            {
                PushIssue(DataValidationIssue::Severity::Warning, "Action", src, "アクションが1件も定義されていません");
                continue;
            }

            for (const auto& act : set->Actions)
            {
                if (act.ClipName.empty())
                {
                    PushIssue(DataValidationIssue::Severity::Error, "Action", src, "[" + act.Id + "] ClipName が空です");
                }
                if (act.Timeline.TotalFrames <= 0)
                {
                    PushIssue(DataValidationIssue::Severity::Error, "Action", src, "[" + act.Id + "] TotalFrames が 0 以下です");
                }

                for (const auto& ev : act.Timeline.Events)
                {
                    if (ev.StartFrame > ev.EndFrame)
                    {
                        PushIssue(
                            DataValidationIssue::Severity::Error,
                            "Action",
                            src,
                            "[" + act.Id + "/" + ev.Name + "] StartFrame(" + std::to_string(ev.StartFrame) +
                            ") > EndFrame(" + std::to_string(ev.EndFrame) + ")");
                    }
                    if (ev.Type == Engine::Animation::NotifyTrackType::HitBox && ev.HitBox.Radius <= 0.01f)
                    {
                        PushIssue(
                            DataValidationIssue::Severity::Warning,
                            "HitBox",
                            src,
                            "[" + act.Id + "/" + ev.Name + "] HitBox Radius が 0 に近いです");
                    }
                    if (ev.Type == Engine::Animation::NotifyTrackType::VFX && !ev.VFX.VFXAssetPath.empty())
                    {
                        if (!FileExistsRelative(ev.VFX.VFXAssetPath))
                        {
                            PushIssue(
                                DataValidationIssue::Severity::Error,
                                "VFX参照",
                                src,
                                "[" + act.Id + "/" + ev.Name + "] VFXファイルが存在しません: " + ev.VFX.VFXAssetPath);
                        }
                    }
                    if (ev.Type == Engine::Animation::NotifyTrackType::Audio && !ev.Audio.AudioAssetPath.empty())
                    {
                        const bool isPath = (ev.Audio.AudioAssetPath.find('/') != std::string::npos || ev.Audio.AudioAssetPath.find('\\') != std::string::npos);
                        if (isPath && !FileExistsRelative(ev.Audio.AudioAssetPath))
                        {
                            PushIssue(
                                DataValidationIssue::Severity::Error,
                                "Audio参照",
                                src,
                                "[" + act.Id + "/" + ev.Name + "] 音声ファイルが存在しません: " + ev.Audio.AudioAssetPath);
                        }
                    }
                }
            }
        }

        // 3. VFX JSON files (Assets/VFX/*.json)
        if (std::filesystem::exists("Assets/VFX", ec))
        {
            for (const auto& entry : std::filesystem::directory_iterator("Assets/VFX", ec))
            {
                if (ec || !entry.is_regular_file(ec)) continue;
                if (ToLowerStr(entry.path().extension().string()) != ".json") continue;
                rapidjson::Document doc;
                std::string err;
                const std::string pStr = entry.path().generic_string();
                if (!ParseJsonFile(entry.path(), doc, err))
                {
                    PushIssue(DataValidationIssue::Severity::Error, "VFX", pStr, err);
                    continue;
                }
                if (!doc.IsObject())
                {
                    PushIssue(DataValidationIssue::Severity::Error, "VFX", pStr, "ルートがJSONオブジェクトではありません");
                }
                else if (doc.HasMember("layers") && doc["layers"].IsArray() && doc["layers"].Empty())
                {
                    PushIssue(DataValidationIssue::Severity::Warning, "VFX", pStr, "layers 配列が空です (パーティクルが発生しません)");
                }
            }
        }

        // 4. Config & MasterData JSON syntax + AudioConfig cue wav checks
        const std::vector<std::filesystem::path> configDirs = { "Assets/Data/Config", "Assets/Data" };
        for (const auto& dir : configDirs)
        {
            if (!std::filesystem::exists(dir, ec)) continue;
            for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
            {
                if (ec || !entry.is_regular_file(ec)) continue;
                if (ToLowerStr(entry.path().extension().string()) != ".json") continue;
                rapidjson::Document doc;
                std::string err;
                const std::string pStr = entry.path().generic_string();
                if (!ParseJsonFile(entry.path(), doc, err))
                {
                    PushIssue(DataValidationIssue::Severity::Error, "Config", pStr, err);
                    continue;
                }
                if (entry.path().filename() == "AudioConfig.json" && doc.IsObject() && doc.HasMember("cues") && doc["cues"].IsObject())
                {
                    for (auto it = doc["cues"].MemberBegin(); it != doc["cues"].MemberEnd(); ++it)
                    {
                        if (!it->value.IsObject()) continue;
                        if (it->value.HasMember("file") && it->value["file"].IsString())
                        {
                            const std::string wav = it->value["file"].GetString();
                            if (!wav.empty() && wav.find('/') != std::string::npos && !FileExistsRelative(wav))
                            {
                                PushIssue(
                                    DataValidationIssue::Severity::Warning,
                                    "Audio",
                                    pStr,
                                    "Cue '" + std::string(it->name.GetString()) + "' のファイルが存在しません: " + wav);
                            }
                        }
                    }
                }
            }
        }

        // 5. Scene JSON files (Assets/Data/Scenes/*.json)
        if (std::filesystem::exists("Assets/Data/Scenes", ec))
        {
            for (const auto& entry : std::filesystem::directory_iterator("Assets/Data/Scenes", ec))
            {
                if (ec || !entry.is_regular_file(ec)) continue;
                if (ToLowerStr(entry.path().extension().string()) != ".json") continue;
                rapidjson::Document doc;
                std::string err;
                const std::string pStr = entry.path().generic_string();
                if (!ParseJsonFile(entry.path(), doc, err))
                {
                    PushIssue(DataValidationIssue::Severity::Error, "Scene", pStr, err);
                    continue;
                }
                if (doc.IsObject() && doc.HasMember("entities") && doc["entities"].IsArray())
                {
                    for (const auto& ent : doc["entities"].GetArray())
                    {
                        if (!ent.IsObject() || !ent.HasMember("meshRenderer") || !ent["meshRenderer"].IsObject()) continue;
                        const auto& mr = ent["meshRenderer"];
                        if (mr.HasMember("meshAssetPath") && mr["meshAssetPath"].IsString())
                        {
                            const std::string mp = mr["meshAssetPath"].GetString();
                            if (!mp.empty() && mp.rfind("Primitive:", 0) != 0 && !FileExistsRelative(mp))
                            {
                                PushIssue(DataValidationIssue::Severity::Error, "Scene", pStr, "参照メッシュが存在しません: " + mp);
                            }
                        }
                    }
                }
            }
        }

        // Sort errors before warnings
        std::stable_sort(m_issues.begin(), m_issues.end(),
            [](const DataValidationIssue& a, const DataValidationIssue& b)
            {
                return static_cast<int>(a.Level) > static_cast<int>(b.Level);
            });

        ENGINE_LOG_INFO(
            "Diagnostics",
            "Data validation finished: " + std::to_string(m_errorCount) + " error(s), " +
            std::to_string(m_warningCount) + " warning(s).");
    }

    void DataDiagnosticsWindow::Draw(
        const Game::CharacterLibrary& characterLibrary,
        Engine::Serialization::ActionLibrary& actionLibrary,
        Engine::Rendering::MeshLibrary& meshLibrary,
        const std::function<void()>& reloadMasterDataCallback)
    {
        if (!ImGui::Begin(WinId::DataDiagnostics))
        {
            ImGui::End();
            return;
        }

        if (!m_hasScannedOnce)
        {
            ValidateAll(characterLibrary, actionLibrary, meshLibrary);
        }

        if (m_errorCount == 0 && m_warningCount == 0)
        {
            ImGui::TextColored(
                ImVec4(0.32f, 0.94f, 0.52f, 1.0f),
                "[OK] 全データ正常！ (キャラクター・アクション・VFX・オーディオ・設定・シーンの参照切れ 0 件)");
        }
        else
        {
            ImGui::TextColored(
                m_errorCount > 0 ? ImVec4(1.0f, 0.40f, 0.35f, 1.0f) : ImVec4(1.0f, 0.82f, 0.28f, 1.0f),
                "[!] 検出された問題: エラー %zu 件 / 警告 %zu 件",
                m_errorCount,
                m_warningCount);
        }

        if (ImGui::Button("再スキャン (Validate All)"))
        {
            ValidateAll(characterLibrary, actionLibrary, meshLibrary);
        }
        ImGui::SameLine();
        if (ImGui::Button("全JSON再読み込み＋再スキャン"))
        {
            actionLibrary.Refresh();
            if (reloadMasterDataCallback) reloadMasterDataCallback();
            ValidateAll(characterLibrary, actionLibrary, meshLibrary);
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(135.0f);
        static constexpr const char* kFilterNames[] = { "すべて表示", "エラーのみ", "警告のみ" };
        ImGui::Combo("##DiagSeverity", &m_filterSeverity, kFilterNames, IM_ARRAYSIZE(kFilterNames));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(200.0f);
        ImGui::InputTextWithHint("##DiagSearch", "ファイル・内容で検索...", m_searchFilter, sizeof(m_searchFilter));

        ImGui::Separator();

        const std::string qLower = ToLowerStr(m_searchFilter);
        if (ImGui::BeginTable("##DiagTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable))
        {
            ImGui::TableSetupColumn("種別", ImGuiTableColumnFlags_WidthFixed, 68.0f);
            ImGui::TableSetupColumn("カテゴリ", ImGuiTableColumnFlags_WidthFixed, 95.0f);
            ImGui::TableSetupColumn("対象ファイル", ImGuiTableColumnFlags_WidthFixed, 260.0f);
            ImGui::TableSetupColumn("内容", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();

            for (const auto& issue : m_issues)
            {
                const bool isErr = (issue.Level == DataValidationIssue::Severity::Error);
                if (m_filterSeverity == 1 && !isErr) continue;
                if (m_filterSeverity == 2 && isErr) continue;
                if (!qLower.empty())
                {
                    if (ToLowerStr(issue.AssetPath).find(qLower) == std::string::npos &&
                        ToLowerStr(issue.Message).find(qLower) == std::string::npos &&
                        ToLowerStr(issue.Category).find(qLower) == std::string::npos)
                    {
                        continue;
                    }
                }

                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (isErr)
                    ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "ERROR");
                else
                    ImGui::TextColored(ImVec4(1.0f, 0.84f, 0.28f, 1.0f), "WARN");

                ImGui::TableNextColumn();
                ImGui::TextUnformatted(issue.Category.c_str());

                ImGui::TableNextColumn();
                ImGui::TextDisabled("%s", issue.AssetPath.c_str());

                ImGui::TableNextColumn();
                ImGui::TextWrapped("%s", issue.Message.c_str());
            }
            ImGui::EndTable();
        }

        ImGui::End();
    }
} // namespace Editor

#endif // WITH_EDITOR
