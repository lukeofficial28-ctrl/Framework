#include "Application/Scripts/Character/WeaponBase.h"
#include "System/Core/Logger.h"
#include "System/Serialization/JsonCodec.h"

#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>

#include <algorithm>
#include <fstream>

namespace Game
{
    namespace
    {
        System::Math::Vector3 ReadVec3(
            const rapidjson::Value& obj,
            const char* key,
            const System::Math::Vector3& fallback)
        {
            if (obj.HasMember(key) && obj[key].IsArray() && obj[key].Size() >= 3)
            {
                const auto& a = obj[key];
                return { a[0].GetFloat(), a[1].GetFloat(), a[2].GetFloat() };
            }
            return fallback;
        }
    } // namespace

    WeaponBase::WeaponBase(WeaponDefinition def)
        : m_def(std::move(def))
    {
    }

    void WeaponBase::OnEquipped(Engine::Scene::EntityRecord& owner, Engine::Scene::World& world)
    {
        owner.Combat.IncomingDamageMultiplier = std::clamp(m_def.IncomingDamageMultiplier, 0.25f, 3.0f);
        if (m_def.ModelAssetPath.empty())
        {
            return;
        }

        const std::string weaponEntName = owner.Name + "_Weapon";
        auto* weaponEnt = world.FindEntityByName(weaponEntName);
        if (!weaponEnt)
        {
            const auto id = world.CreateEntity(weaponEntName);
            weaponEnt = world.FindEntity(id);
        }
        if (weaponEnt)
        {
            const bool isDual = (m_def.WeaponType == "DualBlades");
            weaponEnt->MeshRenderer.Enabled = true;
            weaponEnt->MeshRenderer.MeshAssetPath = m_def.ModelAssetPath;
            weaponEnt->MeshRenderer.EmissiveTint = isDual
                ? System::Math::Vector3{ 1.00f, 0.72f, 0.18f }
                : System::Math::Vector3{ 0.22f, 0.88f, 1.00f };
            weaponEnt->MeshRenderer.EmissiveMapIntensity = isDual ? 3.2f : 2.6f;
            weaponEnt->Transform.Scale = isDual
                ? System::Math::Vector3{ 0.84f, 0.88f, 0.84f }
                : System::Math::Vector3{ 1.12f, 1.08f, 1.12f };
            weaponEnt->Transform.AttachParentName = owner.Name;
            weaponEnt->Transform.AttachBoneName = m_def.AttachBone.empty() ? "hand_r" : m_def.AttachBone;
            weaponEnt->Transform.Dirty = true;
        }
    }

    std::string WeaponBase::ResolveComboActionId(
        Engine::i32 stepIndex,
        const std::vector<std::string>& fallbackArchetypeCombos) const
    {
        const auto& list = !m_def.ComboActions.empty() ? m_def.ComboActions : fallbackArchetypeCombos;
        if (list.empty() || stepIndex < 0)
        {
            return {};
        }
        const std::size_t idx = static_cast<std::size_t>(stepIndex) % list.size();
        return list[idx];
    }

    GreatSwordWeapon::GreatSwordWeapon(WeaponDefinition def)
        : WeaponBase(std::move(def))
    {
    }

    DualBladesWeapon::DualBladesWeapon(WeaponDefinition def)
        : WeaponBase(std::move(def))
    {
    }

    void WeaponLibrary::Initialize(const std::filesystem::path& projectRoot)
    {
        m_weaponsDir = projectRoot / "Assets" / "Data" / "Characters" / "Player" / "Player.Character.json";
        Refresh();
    }

    void WeaponLibrary::Refresh()
    {
        m_definitions.clear();
        std::error_code ec;
        if (!std::filesystem::exists(m_weaponsDir, ec))
        {
            return;
        }

        System::Serialization::JsonDocument doc;
        if (doc.LoadFromFile(m_weaponsDir) && doc.Raw().IsObject() &&
            doc.Raw().HasMember("weapons") && doc.Raw()["weapons"].IsArray())
        {
            for (const auto& r : doc.Raw()["weapons"].GetArray())
            {
                if (!r.IsObject()) continue;
                WeaponDefinition def{};
                if (r.HasMember("weaponId") && r["weaponId"].IsString()) def.WeaponId = r["weaponId"].GetString();
                if (r.HasMember("displayName") && r["displayName"].IsString()) def.DisplayName = r["displayName"].GetString();
                if (r.HasMember("weaponType") && r["weaponType"].IsString()) def.WeaponType = r["weaponType"].GetString();
                if (r.HasMember("modelAssetPath") && r["modelAssetPath"].IsString()) def.ModelAssetPath = r["modelAssetPath"].GetString();
                if (r.HasMember("attachBone") && r["attachBone"].IsString()) def.AttachBone = r["attachBone"].GetString();
                def.TrailBaseOffset = ReadVec3(r, "trailBaseOffset", def.TrailBaseOffset);
                def.TrailTipOffset = ReadVec3(r, "trailTipOffset", def.TrailTipOffset);
                if (r.HasMember("damageMultiplier") && r["damageMultiplier"].IsNumber()) def.DamageMultiplier = r["damageMultiplier"].GetFloat();
                if (r.HasMember("attackSpeedMultiplier") && r["attackSpeedMultiplier"].IsNumber()) def.AttackSpeedMultiplier = r["attackSpeedMultiplier"].GetFloat();
                if (r.HasMember("reachMultiplier") && r["reachMultiplier"].IsNumber()) def.ReachMultiplier = r["reachMultiplier"].GetFloat();
                if (r.HasMember("poiseDamageMultiplier") && r["poiseDamageMultiplier"].IsNumber()) def.PoiseDamageMultiplier = r["poiseDamageMultiplier"].GetFloat();
                if (r.HasMember("ultChargeMultiplier") && r["ultChargeMultiplier"].IsNumber()) def.UltChargeMultiplier = r["ultChargeMultiplier"].GetFloat();
                if (r.HasMember("incomingDamageMultiplier") && r["incomingDamageMultiplier"].IsNumber()) def.IncomingDamageMultiplier = r["incomingDamageMultiplier"].GetFloat();
                if (r.HasMember("heavyAttackAction") && r["heavyAttackAction"].IsString()) def.HeavyAttackAction = r["heavyAttackAction"].GetString();
                if (r.HasMember("dashAttackAction") && r["dashAttackAction"].IsString()) def.DashAttackAction = r["dashAttackAction"].GetString();
                if (r.HasMember("flashCounterAction") && r["flashCounterAction"].IsString()) def.FlashCounterAction = r["flashCounterAction"].GetString();
                if (r.HasMember("skillAction") && r["skillAction"].IsString()) def.SkillAction = r["skillAction"].GetString();
                if (r.HasMember("comboActions") && r["comboActions"].IsArray())
                {
                    def.ComboActions.clear();
                    for (const auto& c : r["comboActions"].GetArray())
                    {
                        if (c.IsString()) def.ComboActions.push_back(c.GetString());
                    }
                }
                if (!def.WeaponId.empty())
                {
                    m_definitions.push_back(std::move(def));
                }
            }
        }

        std::sort(m_definitions.begin(), m_definitions.end(), [](const WeaponDefinition& a, const WeaponDefinition& b)
        {
            return a.WeaponId < b.WeaponId;
        });

        ENGINE_LOG_INFO("Weapons", "Loaded " + std::to_string(m_definitions.size()) + " weapon definitions from Player.Character.json.");
    }

    bool WeaponLibrary::LoadFile(const std::filesystem::path& path, WeaponDefinition& outDef) const
    {
        System::Serialization::JsonDocument doc;
        if (!doc.LoadFromFile(path))
        {
            return false;
        }
        const auto& r = doc.Raw();
        if (!r.IsObject())
        {
            return false;
        }

        outDef.WeaponId = doc.GetString("weaponId", path.stem().string());
        outDef.DisplayName = doc.GetString("displayName", outDef.WeaponId);
        outDef.WeaponType = doc.GetString("weaponType", "GreatSword");
        outDef.ModelAssetPath = doc.GetString("modelAssetPath", outDef.ModelAssetPath);
        outDef.AttachBone = doc.GetString("attachBone", outDef.AttachBone);
        outDef.TrailBaseOffset = ReadVec3(r, "trailBaseOffset", outDef.TrailBaseOffset);
        outDef.TrailTipOffset = ReadVec3(r, "trailTipOffset", outDef.TrailTipOffset);

        outDef.DamageMultiplier = std::max(0.1f, doc.GetFloat("damageMultiplier", 1.0f));
        outDef.AttackSpeedMultiplier = std::clamp(doc.GetFloat("attackSpeedMultiplier", 1.0f), 0.35f, 3.0f);
        outDef.ReachMultiplier = std::clamp(doc.GetFloat("reachMultiplier", 1.0f), 0.4f, 2.5f);
        outDef.PoiseDamageMultiplier = std::max(0.1f, doc.GetFloat("poiseDamageMultiplier", 1.0f));
        outDef.UltChargeMultiplier = std::max(0.1f, doc.GetFloat("ultChargeMultiplier", 1.0f));

        if (r.HasMember("comboActions") && r["comboActions"].IsArray())
        {
            outDef.ComboActions.clear();
            for (const auto& item : r["comboActions"].GetArray())
            {
                if (item.IsString())
                {
                    outDef.ComboActions.emplace_back(item.GetString());
                }
            }
        }
        outDef.HeavyAttackAction = doc.GetString("heavyAttackAction", outDef.HeavyAttackAction);
        outDef.DashAttackAction = doc.GetString("dashAttackAction", outDef.DashAttackAction);
        outDef.FlashCounterAction = doc.GetString("flashCounterAction", outDef.FlashCounterAction);
        outDef.SkillAction = doc.GetString("skillAction", outDef.SkillAction);
        return true;
    }

    const WeaponDefinition* WeaponLibrary::FindById(const std::string& weaponId) const noexcept
    {
        for (const auto& def : m_definitions)
        {
            if (def.WeaponId == weaponId)
            {
                return &def;
            }
        }
        return nullptr;
    }

    std::unique_ptr<WeaponBase> WeaponLibrary::CreateWeapon(const std::string& weaponId) const
    {
        WeaponDefinition def{};
        if (const auto* found = FindById(weaponId))
        {
            def = *found;
        }
        else if (!m_definitions.empty())
        {
            def = m_definitions.front();
        }

        if (def.WeaponType == "DualBlades")
        {
            return std::make_unique<DualBladesWeapon>(std::move(def));
        }
        return std::make_unique<GreatSwordWeapon>(std::move(def));
    }

    bool WeaponLibrary::SaveDefinition(const WeaponDefinition& def)
    {
        if (m_weaponsDir.empty() || def.WeaponId.empty())
        {
            return false;
        }
        std::error_code ec;
        const std::filesystem::path saveDir = (m_weaponsDir.extension() == ".json")
            ? (m_weaponsDir.parent_path() / "Weapons")
            : m_weaponsDir;
        std::filesystem::create_directories(saveDir, ec);

        rapidjson::StringBuffer sb;
        rapidjson::PrettyWriter<rapidjson::StringBuffer> w(sb);
        w.SetIndent(' ', 2);
        w.StartObject();
        w.Key("weaponId"); w.String(def.WeaponId);
        w.Key("displayName"); w.String(def.DisplayName);
        w.Key("weaponType"); w.String(def.WeaponType);
        w.Key("modelAssetPath"); w.String(def.ModelAssetPath);
        w.Key("attachBone"); w.String(def.AttachBone);

        w.Key("trailBaseOffset"); w.StartArray(); w.Double(def.TrailBaseOffset.X); w.Double(def.TrailBaseOffset.Y); w.Double(def.TrailBaseOffset.Z); w.EndArray();
        w.Key("trailTipOffset");  w.StartArray(); w.Double(def.TrailTipOffset.X);  w.Double(def.TrailTipOffset.Y);  w.Double(def.TrailTipOffset.Z);  w.EndArray();

        w.Key("damageMultiplier"); w.Double(def.DamageMultiplier);
        w.Key("attackSpeedMultiplier"); w.Double(def.AttackSpeedMultiplier);
        w.Key("reachMultiplier"); w.Double(def.ReachMultiplier);
        w.Key("poiseDamageMultiplier"); w.Double(def.PoiseDamageMultiplier);
        w.Key("ultChargeMultiplier"); w.Double(def.UltChargeMultiplier);

        w.Key("comboActions"); w.StartArray();
        for (const auto& a : def.ComboActions) { w.String(a); }
        w.EndArray();
        w.Key("heavyAttackAction"); w.String(def.HeavyAttackAction);
        w.Key("dashAttackAction"); w.String(def.DashAttackAction);
        w.Key("flashCounterAction"); w.String(def.FlashCounterAction);
        w.Key("skillAction"); w.String(def.SkillAction);
        w.EndObject();

        const auto filePath = saveDir / (def.WeaponId + ".json");
        std::ofstream ofs(filePath, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open())
        {
            return false;
        }
        ofs.write(sb.GetString(), static_cast<std::streamsize>(sb.GetSize()));
        Refresh();
        return true;
    }
} // namespace Game
