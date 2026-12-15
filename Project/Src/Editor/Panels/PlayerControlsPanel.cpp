#include "Editor/Panels/PlayerControlsPanel.h"

#if WITH_EDITOR

#include "Editor/EditorWindowIds.h"

#include <imgui.h>
#include <Windows.h>

namespace Editor
{
    void PlayerControlsWindow::Draw(
        Engine::Serialization::PlayerControlsConfig& controlsConfig,
        System::Platform::InputDevice& inputManager,
        Game::PlayerBase& player,
        Engine::Scene::World& world)
    {
        if (!ImGui::Begin(WinId::PlayerControls))
        {
            ImGui::End();
            return;
        }

        auto& data = controlsConfig.Data();
        bool changed = false;

        ImGui::Text("設定ファイル: %s", controlsConfig.GetFilePath().string().c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("JSON保存 & 即時反映"))
        {
            controlsConfig.ApplyToInput(inputManager);
            player.ApplyPlayerControls(data);
            if (controlsConfig.Save())
            {
                m_statusMessage = "player_controls.json を保存し即時反映しました。";
            }
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("初期値に戻す"))
        {
            controlsConfig.ResetToDefaults();
            controlsConfig.ApplyToInput(inputManager);
            player.ApplyPlayerControls(controlsConfig.Data());
            controlsConfig.Save();
            m_capturingBindingIndex = -1;
            m_statusMessage = "操作設定を初期値へ戻しました。";
        }
        if (!m_statusMessage.empty())
        {
            ImGui::TextColored(ImVec4(0.32f, 0.94f, 0.65f, 1.0f), "%s", m_statusMessage.c_str());
        }

        ImGui::Separator();
        ImGui::TextUnformatted("装備武器 (WeaponBase データ駆動切替)");
        const auto& weapons = player.GetWeaponLibrary().GetAll();
        const std::string curWeaponId = player.GetEquippedWeapon() ? player.GetEquippedWeapon()->GetWeaponId() : "";
        for (const auto& def : weapons)
        {
            const bool equipped = (def.WeaponId == curWeaponId);
            if (ImGui::RadioButton((def.DisplayName + " (" + def.WeaponType + ")").c_str(), equipped))
            {
                player.EquipWeapon(def.WeaponId, world);
                m_statusMessage = "武器を切替ました: " + def.DisplayName;
            }
            ImGui::SameLine();
            ImGui::TextDisabled("[ATK x%.2f / SPD x%.2f / Combo %zu段]",
                def.DamageMultiplier, def.AttackSpeedMultiplier, def.ComboActions.size());
        }

        ImGui::Separator();
        ImGui::TextUnformatted("カメラ & ロックオン設定");
        if (ImGui::SliderFloat("カメラ回転感度", &data.CameraSensitivity, 0.8f, 12.0f, "%.2f")) changed = true;
        if (ImGui::Checkbox("カメラX軸反転", &data.InvertCameraX)) changed = true;
        ImGui::SameLine();
        if (ImGui::Checkbox("カメラY軸反転", &data.InvertCameraY)) changed = true;
        if (ImGui::Checkbox("ロックオン自動切替 (敵撃破時に次の敵へ)", &data.AutoSwitchLockOn)) changed = true;

        ImGui::Separator();
        ImGui::TextUnformatted("キー / マウス割り当て (ボタンをクリックして新しいキーを押下)");

        struct BindRow
        {
            const char* Label;
            std::string* Field;
        };
        BindRow rows[] = {
            { "前進 (MoveForward)",    &data.MoveForward },
            { "後退 (MoveBackward)",   &data.MoveBackward },
            { "左移動 (MoveLeft)",     &data.MoveLeft },
            { "右移動 (MoveRight)",    &data.MoveRight },
            { "ダッシュ (Sprint)",      &data.Sprint },
            { "回避 (Dodge)",          &data.Dodge },
            { "弱攻撃 (LightAttack)",  &data.LightAttack },
            { "強攻撃 (HeavyAttack)",  &data.HeavyAttack },
            { "ロックオン (LockOn)",    &data.LockOn },
            { "ジャンプ (Jump)",        &data.Jump },
            { "必殺技 (Ultimate)",      &data.Ultimate }
        };

        if (m_capturingBindingIndex >= 0 && m_capturingBindingIndex < IM_ARRAYSIZE(rows))
        {
            if ((::GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0)
            {
                m_capturingBindingIndex = -1;
            }
            else
            {
                std::string captured;
                if (Engine::Serialization::PlayerControlsConfig::PollAnyPressedKeyName(captured))
                {
                    *rows[m_capturingBindingIndex].Field = captured;
                    m_capturingBindingIndex = -1;
                    changed = true;
                }
            }
        }

        if (ImGui::BeginTable("##ControlsTable", 2, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg))
        {
            ImGui::TableSetupColumn("アクション", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("割り当てキー", ImGuiTableColumnFlags_WidthFixed, 170.0f);
            ImGui::TableHeadersRow();
            for (int i = 0; i < IM_ARRAYSIZE(rows); ++i)
            {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(rows[i].Label);
                ImGui::TableSetColumnIndex(1);
                ImGui::PushID(i);
                const bool capturing = (m_capturingBindingIndex == i);
                const std::string btnText = capturing ? "[キー入力待ち... ESC取消]" : (*rows[i].Field);
                if (ImGui::Button(btnText.c_str(), ImVec2(160.0f, 0.0f)))
                {
                    m_capturingBindingIndex = capturing ? -1 : i;
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }

        if (changed)
        {
            controlsConfig.ApplyToInput(inputManager);
            player.ApplyPlayerControls(data);
            controlsConfig.Save();
        }

        ImGui::End();
    }
} // namespace Editor

#endif // WITH_EDITOR
