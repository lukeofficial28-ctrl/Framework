#include "Editor/Panels/HierarchyPanel.h"

#if WITH_EDITOR

#include "Editor/EditorWindowIds.h"

#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>

namespace Editor
{
    namespace
    {
        bool ContainsCaseInsensitive(const std::string& haystack, const char* needle)
        {
            if (!needle || needle[0] == '\0')
            {
                return true;
            }
            std::string h = haystack;
            std::string n = needle;
            std::transform(h.begin(), h.end(), h.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return h.find(n) != std::string::npos;
        }
    } // namespace

    void HierarchyWindow::Draw(
        bool isPlayMode,
        Engine::Scene::World& world,
        Engine::Scene::EntityId& inOutSelectedEntity,
        char* outMeshPathBuffer,
        std::size_t meshPathBufferSize)
    {
        if (!ImGui::Begin(WinId::Hierarchy))
        {
            ImGui::End();
            return;
        }

        if (isPlayMode)
        {
            ImGui::BeginDisabled();
        }

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.50f, 0.28f, 1.0f));
        if (ImGui::Button("+ キューブ"))
        {
            const auto id = world.CreateEntity("Cube_" + std::to_string(world.GetEntities().size()));
            if (auto* rec = world.FindEntity(id))
            {
                rec->Transform.Position = { 0.0f, 0.5f, 0.0f };
                rec->Transform.Dirty = true;
                rec->MeshRenderer.Enabled = true;
                rec->MeshRenderer.MeshAssetPath = "Primitive:Cube";
            }
            world.UpdateTransforms();
            inOutSelectedEntity = id;
        }
        ImGui::PopStyleColor();
        ImGui::SameLine();
        if (ImGui::Button("+ 球体"))
        {
            const auto id = world.CreateEntity("Sphere_" + std::to_string(world.GetEntities().size()));
            if (auto* rec = world.FindEntity(id))
            {
                rec->Transform.Position = { 2.0f, 0.5f, 0.0f };
                rec->Transform.Dirty = true;
                rec->MeshRenderer.Enabled = true;
                rec->MeshRenderer.MeshAssetPath = "Primitive:Sphere";
            }
            world.UpdateTransforms();
            inOutSelectedEntity = id;
        }
        ImGui::SameLine();
        if (ImGui::Button("+ カプセル"))
        {
            const auto id = world.CreateEntity("Capsule_" + std::to_string(world.GetEntities().size()));
            if (auto* rec = world.FindEntity(id))
            {
                rec->MeshRenderer.Enabled = true;
                rec->MeshRenderer.MeshAssetPath = "Primitive:Capsule";
            }
            world.UpdateTransforms();
            inOutSelectedEntity = id;
        }

        if (isPlayMode)
        {
            ImGui::EndDisabled();
        }

        // Search box + category filter pills
        static char s_searchBuf[64]{};
        static int s_filterCategory = 0; // 0:All, 1:Char, 2:Light, 3:Stage

        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##HierarchySearch", "名前で検索...", s_searchBuf, sizeof(s_searchBuf));

        const char* kCats[] = { "すべて", "キャラ", "ライト", "ステージ" };
        for (int i = 0; i < 4; ++i)
        {
            if (i > 0) ImGui::SameLine(0, 4.0f);
            const bool active = (s_filterCategory == i);
            if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.48f, 0.82f, 1.0f));
            if (ImGui::SmallButton(kCats[i])) s_filterCategory = i;
            if (active) ImGui::PopStyleColor();
        }

        ImGui::Separator();

        for (const auto& entity : world.GetEntities())
        {
            if (!entity.Active)
            {
                continue;
            }
            if (!ContainsCaseInsensitive(entity.Name, s_searchBuf))
            {
                continue;
            }

            const bool isChar = entity.Combat.Enabled || entity.Animator.Enabled;
            const bool isLight = entity.DirectionalLight.Enabled || entity.Camera.Enabled;
            if (s_filterCategory == 1 && !isChar) continue;
            if (s_filterCategory == 2 && !isLight) continue;
            if (s_filterCategory == 3 && (isChar || isLight)) continue;

            const bool selected = (entity.Id == inOutSelectedEntity);
            const char* badge = isChar ? "[キャラ] " : (isLight ? "[環境] " : "[配置] ");
            const std::string label = std::string(badge) + entity.Name;

            ImGui::PushID(static_cast<int>(entity.Id.Generation));
            if (ImGui::Selectable(label.c_str(), selected))
            {
                inOutSelectedEntity = entity.Id;
                if (outMeshPathBuffer && meshPathBufferSize > 0)
                {
                    std::snprintf(outMeshPathBuffer, meshPathBufferSize, "%s", entity.MeshRenderer.MeshAssetPath.c_str());
                }
            }
            ImGui::PopID();
        }

        ImGui::End();
    }
} // namespace Editor

#endif // WITH_EDITOR
