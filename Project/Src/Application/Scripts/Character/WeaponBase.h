#pragma once

#include "System/Core/CoreTypes.h"
#include "System/Core/Math.h"
#include "Engine/Scene/World.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Game
{
    struct WeaponDefinition
    {
        std::string WeaponId = "weapon_greatsword";
        std::string DisplayName = "Astral GreatSword";
        std::string WeaponType = "GreatSword"; // "GreatSword" | "DualBlades"
        std::string ModelAssetPath = "Assets/Art/Weapons/Sword/Sword.gltf";
        std::string AttachBone = "Hand_R";
        System::Math::Vector3 TrailBaseOffset{ -0.035f, 0.0f, 0.0f };
        System::Math::Vector3 TrailTipOffset{ -0.92f, -0.02f, 0.0f };

        Engine::f32 DamageMultiplier = 1.0f;
        Engine::f32 AttackSpeedMultiplier = 1.0f;
        Engine::f32 ReachMultiplier = 1.0f;
        Engine::f32 PoiseDamageMultiplier = 1.0f;
        Engine::f32 UltChargeMultiplier = 1.0f;
        Engine::f32 IncomingDamageMultiplier = 1.0f;

        std::vector<std::string> ComboActions{ "Sword_Combo_01", "Sword_Combo_02", "Sword_Combo_03", "Sword_Combo_04" };
        std::string HeavyAttackAction = "Sword_Combo_04";
        std::string DashAttackAction = "Sword_Combo_01";
        std::string FlashCounterAction = "Sword_Combo_04";
        std::string SkillAction = "SpecialSkill";
    };

    // Polymorphic data-driven weapon component owned by PlayerBase.
    // Swapping WeaponBase subclasses or JSON definitions dynamically alters combo routes,
    // attack speed, reach, damage scaling, skill behavior, and attached 3D weapon model.
    class WeaponBase
    {
    public:
        explicit WeaponBase(WeaponDefinition def);
        virtual ~WeaponBase() = default;

        [[nodiscard]] const WeaponDefinition& GetDefinition() const noexcept { return m_def; }
        [[nodiscard]] const std::string& GetWeaponId() const noexcept { return m_def.WeaponId; }
        [[nodiscard]] const std::string& GetDisplayName() const noexcept { return m_def.DisplayName; }
        [[nodiscard]] const std::string& GetWeaponType() const noexcept { return m_def.WeaponType; }
        [[nodiscard]] const std::vector<std::string>& GetComboActions() const noexcept { return m_def.ComboActions; }
        [[nodiscard]] const std::string& GetHeavyAttackAction() const noexcept { return m_def.HeavyAttackAction; }
        [[nodiscard]] const std::string& GetDashAttackAction() const noexcept { return m_def.DashAttackAction; }
        [[nodiscard]] const std::string& GetFlashCounterAction() const noexcept { return m_def.FlashCounterAction; }
        [[nodiscard]] const std::string& GetSkillAction() const noexcept { return m_def.SkillAction; }

        [[nodiscard]] virtual Engine::f32 GetDamageMultiplier() const noexcept { return m_def.DamageMultiplier; }
        [[nodiscard]] virtual Engine::f32 GetAttackSpeedMultiplier() const noexcept { return m_def.AttackSpeedMultiplier; }
        [[nodiscard]] virtual Engine::f32 GetReachMultiplier() const noexcept { return m_def.ReachMultiplier; }
        [[nodiscard]] virtual Engine::f32 GetPoiseDamageMultiplier() const noexcept { return m_def.PoiseDamageMultiplier; }
        [[nodiscard]] virtual Engine::f32 GetUltChargeMultiplier() const noexcept { return m_def.UltChargeMultiplier; }
        [[nodiscard]] virtual Engine::f32 GetIncomingDamageMultiplier() const noexcept { return m_def.IncomingDamageMultiplier; }

        // Synchronizes attached 3D weapon entity mesh & bone socket when equipped onto an owner entity.
        virtual void OnEquipped(Engine::Scene::EntityRecord& owner, Engine::Scene::World& world);

        // Resolves combo action ID for a given 0-based combo step index.
        [[nodiscard]] virtual std::string ResolveComboActionId(
            Engine::i32 stepIndex,
            const std::vector<std::string>& fallbackArchetypeCombos) const;

    protected:
        WeaponDefinition m_def{};
    };

    class GreatSwordWeapon final : public WeaponBase
    {
    public:
        explicit GreatSwordWeapon(WeaponDefinition def);
    };

    class DualBladesWeapon final : public WeaponBase
    {
    public:
        explicit DualBladesWeapon(WeaponDefinition def);
    };

    // RapidJSON-backed repository of Assets/Data/Weapons/*.json
    class WeaponLibrary final
    {
    public:
        void Initialize(const std::filesystem::path& projectRoot);
        void Refresh();

        [[nodiscard]] const WeaponDefinition* FindById(const std::string& weaponId) const noexcept;
        [[nodiscard]] const std::vector<WeaponDefinition>& GetAll() const noexcept { return m_definitions; }
        [[nodiscard]] std::unique_ptr<WeaponBase> CreateWeapon(const std::string& weaponId) const;
        bool SaveDefinition(const WeaponDefinition& def);

    private:
        bool LoadFile(const std::filesystem::path& path, WeaponDefinition& outDef) const;

        std::filesystem::path m_weaponsDir;
        std::vector<WeaponDefinition> m_definitions;
    };
} // namespace Game
