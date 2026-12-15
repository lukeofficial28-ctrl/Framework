#include "Engine/AI/StateTree/StateTreeAsset.h"
#include "System/Core/Logger.h"
#include "System/Serialization/JsonCodec.h"

#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>

#include <algorithm>
#include <fstream>

namespace Engine::AI
{
    void StateTreeAsset::BuildHierarchy()
    {
        for (auto& node : Nodes)
        {
            node.ParentIndex = -1;
            node.ChildIndices.clear();
        }

        for (i32 i = 0; i < static_cast<i32>(Nodes.size()); ++i)
        {
            if (Nodes[static_cast<std::size_t>(i)].ParentId.empty())
            {
                continue;
            }
            const i32 pIdx = FindNodeIndex(Nodes[static_cast<std::size_t>(i)].ParentId);
            if (pIdx >= 0 && pIdx != i)
            {
                Nodes[static_cast<std::size_t>(i)].ParentIndex = pIdx;
                Nodes[static_cast<std::size_t>(pIdx)].ChildIndices.push_back(i);
            }
        }
    }

    i32 StateTreeAsset::FindNodeIndex(const std::string& id) const noexcept
    {
        for (i32 i = 0; i < static_cast<i32>(Nodes.size()); ++i)
        {
            if (Nodes[static_cast<std::size_t>(i)].Id == id)
            {
                return i;
            }
        }
        return -1;
    }

    i32 StateTreeAsset::FindRootIndex() const noexcept
    {
        for (i32 i = 0; i < static_cast<i32>(Nodes.size()); ++i)
        {
            if (Nodes[static_cast<std::size_t>(i)].ParentIndex < 0)
            {
                return i;
            }
        }
        return Nodes.empty() ? -1 : 0;
    }

    StateTreeAsset StateTreeAsset::CreateDefaultEnemyWarriorTree()
    {
        StateTreeAsset asset{};
        asset.Name = "ST_EnemyWarrior";

        StateTreeNode root{};
        root.Id = "Root";
        root.Name = "Root";
        root.SelectionBehavior = EStateTreeSelectionBehavior::TrySelectChildrenInOrder;
        root.Transitions.push_back({ EStateTreeTransitionTrigger::OnEvent, "OnDeath", "Dead", 100, {} });
        root.Transitions.push_back({ EStateTreeTransitionTrigger::OnEvent, "OnStaggered", "Staggered", 90, {} });
        asset.Nodes.push_back(root);

        StateTreeNode dead{};
        dead.Id = "Dead"; dead.Name = "Dead"; dead.ParentId = "Root";
        dead.EnterConditions.push_back({ "IsDead", false, 0.0f, false, "" });
        dead.Tasks.push_back({ "Dead", 1.0f, 0.0f, 1.0f, 8.0f, "" });
        asset.Nodes.push_back(dead);

        StateTreeNode staggered{};
        staggered.Id = "Staggered"; staggered.Name = "Staggered"; staggered.ParentId = "Root";
        staggered.EnterConditions.push_back({ "IsStaggered", false, 0.0f, false, "" });
        staggered.Tasks.push_back({ "Stagger", 1.0f, 0.0f, 1.0f, 8.0f, "" });
        staggered.Transitions.push_back({ EStateTreeTransitionTrigger::OnStateCompleted, "", "Root", 50, {} });
        asset.Nodes.push_back(staggered);

        StateTreeNode combat{};
        combat.Id = "Combat"; combat.Name = "Combat"; combat.ParentId = "Root";
        combat.SelectionBehavior = EStateTreeSelectionBehavior::TrySelectChildrenInOrder;
        combat.EnterConditions.push_back({ "HasTarget", false, 0.0f, false, "" });
        combat.EnterConditions.push_back({ "DistanceLessThan", false, 0.0f, false, "AggroRange" });
        asset.Nodes.push_back(combat);

        StateTreeNode atkSlash{};
        atkSlash.Id = "Attack_Slash"; atkSlash.Name = "Attack_Slash"; atkSlash.ParentId = "Combat";
        atkSlash.EnterConditions.push_back({ "CooldownReady", false, 0.0f, false, "" });
        atkSlash.EnterConditions.push_back({ "DistanceLessThan", false, 0.0f, false, "AttackRange" });
        atkSlash.EnterConditions.push_back({ "HasCombatToken", false, 0.0f, false, "" });
        atkSlash.Tasks.push_back({ "RotateToTarget", 1.0f, 0.0f, 1.0f, 8.0f, "" });
        atkSlash.Tasks.push_back({ "PlayMontageAndWait", 1.0f, 0.0f, 1.0f, 8.0f, "Slash" });
        atkSlash.Transitions.push_back({ EStateTreeTransitionTrigger::OnStateCompleted, "", "Strafe", 50, {} });
        asset.Nodes.push_back(atkSlash);

        StateTreeNode chase{};
        chase.Id = "Chase"; chase.Name = "Chase"; chase.ParentId = "Combat";
        chase.EnterConditions.push_back({ "DistanceGreaterThan", false, 0.0f, false, "AttackRange" });
        chase.Tasks.push_back({ "MoveToTarget", 1.0f, 0.0f, 1.0f, 8.0f, "" });
        chase.Tasks.push_back({ "RotateToTarget", 1.0f, 0.0f, 1.0f, 9.0f, "" });
        chase.Transitions.push_back({ EStateTreeTransitionTrigger::OnStateSucceeded, "", "Combat", 25, {} });
        asset.Nodes.push_back(chase);

        StateTreeNode strafe{};
        strafe.Id = "Strafe"; strafe.Name = "Strafe"; strafe.ParentId = "Combat";
        strafe.Tasks.push_back({ "Strafe", 0.58f, 0.0f, 1.0f, 8.0f, "" });
        strafe.Tasks.push_back({ "RotateToTarget", 1.0f, 0.0f, 1.0f, 8.0f, "" });
        strafe.Tasks.push_back({ "Wait", 1.0f, 0.0f, 0.55f, 8.0f, "" });
        strafe.Transitions.push_back({ EStateTreeTransitionTrigger::OnStateCompleted, "", "Combat", 15, {} });
        asset.Nodes.push_back(strafe);

        StateTreeNode idle{};
        idle.Id = "Idle"; idle.Name = "Idle"; idle.ParentId = "Root";
        idle.Tasks.push_back({ "Idle", 1.0f, 0.0f, 1.0f, 8.0f, "" });
        idle.Transitions.push_back({
            EStateTreeTransitionTrigger::OnTick, "", "Combat", 30,
            { { "HasTarget", false, 0.0f, false, "" }, { "DistanceLessThan", false, 0.0f, false, "AggroRange" } }
        });
        asset.Nodes.push_back(idle);

        asset.BuildHierarchy();
        return asset;
    }

    namespace
    {
        StateTreeConditionDesc ReadCondition(const rapidjson::Value& v)
        {
            StateTreeConditionDesc c{};
            if (v.HasMember("type") && v["type"].IsString()) c.Type = v["type"].GetString();
            if (v.HasMember("invert") && v["invert"].IsBool()) c.Invert = v["invert"].GetBool();
            if (v.HasMember("threshold") && v["threshold"].IsNumber()) c.Threshold = v["threshold"].GetFloat();
            if (v.HasMember("boolParam") && v["boolParam"].IsBool()) c.BoolParam = v["boolParam"].GetBool();
            if (v.HasMember("stringParam") && v["stringParam"].IsString()) c.StringParam = v["stringParam"].GetString();
            return c;
        }

        void WriteCondition(rapidjson::PrettyWriter<rapidjson::StringBuffer>& w, const StateTreeConditionDesc& c)
        {
            w.StartObject();
            w.Key("type"); w.String(c.Type);
            w.Key("invert"); w.Bool(c.Invert);
            if (c.Threshold != 0.0f) { w.Key("threshold"); w.Double(c.Threshold); }
            if (c.BoolParam) { w.Key("boolParam"); w.Bool(c.BoolParam); }
            if (!c.StringParam.empty()) { w.Key("stringParam"); w.String(c.StringParam); }
            w.EndObject();
        }
    } // namespace

    bool StateTreeSerializer::LoadFromFile(const std::filesystem::path& path, StateTreeAsset& outAsset)
    {
        System::Serialization::JsonDocument doc;
        if (!doc.LoadFromFile(path))
        {
            return false;
        }
        const auto& r = doc.Raw();
        if (!r.IsObject() || !r.HasMember("nodes") || !r["nodes"].IsArray())
        {
            return false;
        }

        outAsset = StateTreeAsset{};
        outAsset.AssetPath = path;
        outAsset.Name = doc.GetString("name", path.stem().string());

        for (const auto& nv : r["nodes"].GetArray())
        {
            if (!nv.IsObject()) continue;
            StateTreeNode node{};
            if (nv.HasMember("id") && nv["id"].IsString()) node.Id = nv["id"].GetString();
            if (nv.HasMember("name") && nv["name"].IsString()) node.Name = nv["name"].GetString();
            else node.Name = node.Id;
            if (nv.HasMember("parentId") && nv["parentId"].IsString()) node.ParentId = nv["parentId"].GetString();
            if (nv.HasMember("selectionBehavior") && nv["selectionBehavior"].IsString())
            {
                node.SelectionBehavior = StringToSelectionBehavior(nv["selectionBehavior"].GetString());
            }

            if (nv.HasMember("enterConditions") && nv["enterConditions"].IsArray())
            {
                for (const auto& cv : nv["enterConditions"].GetArray())
                {
                    if (cv.IsObject()) node.EnterConditions.push_back(ReadCondition(cv));
                }
            }

            if (nv.HasMember("tasks") && nv["tasks"].IsArray())
            {
                for (const auto& tv : nv["tasks"].GetArray())
                {
                    if (!tv.IsObject()) continue;
                    StateTreeTaskDesc t{};
                    if (tv.HasMember("type") && tv["type"].IsString()) t.Type = tv["type"].GetString();
                    if (tv.HasMember("speedMultiplier") && tv["speedMultiplier"].IsNumber()) t.SpeedMultiplier = tv["speedMultiplier"].GetFloat();
                    if (tv.HasMember("acceptanceRadius") && tv["acceptanceRadius"].IsNumber()) t.AcceptanceRadius = tv["acceptanceRadius"].GetFloat();
                    if (tv.HasMember("durationSec") && tv["durationSec"].IsNumber()) t.DurationSec = tv["durationSec"].GetFloat();
                    if (tv.HasMember("turnSpeed") && tv["turnSpeed"].IsNumber()) t.TurnSpeed = tv["turnSpeed"].GetFloat();
                    if (tv.HasMember("stringParam") && tv["stringParam"].IsString()) t.StringParam = tv["stringParam"].GetString();
                    node.Tasks.push_back(std::move(t));
                }
            }

            if (nv.HasMember("transitions") && nv["transitions"].IsArray())
            {
                for (const auto& trv : nv["transitions"].GetArray())
                {
                    if (!trv.IsObject()) continue;
                    StateTreeTransition tr{};
                    if (trv.HasMember("trigger") && trv["trigger"].IsString()) tr.Trigger = StringToTrigger(trv["trigger"].GetString());
                    if (trv.HasMember("eventTag") && trv["eventTag"].IsString()) tr.EventTag = trv["eventTag"].GetString();
                    if (trv.HasMember("targetStateId") && trv["targetStateId"].IsString()) tr.TargetStateId = trv["targetStateId"].GetString();
                    if (trv.HasMember("priority") && trv["priority"].IsInt()) tr.Priority = trv["priority"].GetInt();
                    if (trv.HasMember("conditions") && trv["conditions"].IsArray())
                    {
                        for (const auto& cv : trv["conditions"].GetArray())
                        {
                            if (cv.IsObject()) tr.Conditions.push_back(ReadCondition(cv));
                        }
                    }
                    node.Transitions.push_back(std::move(tr));
                }
            }

            outAsset.Nodes.push_back(std::move(node));
        }

        outAsset.BuildHierarchy();
        return !outAsset.Nodes.empty();
    }

    bool StateTreeSerializer::SaveToFile(const std::filesystem::path& path, const StateTreeAsset& asset)
    {
        std::error_code ec;
        if (path.has_parent_path())
        {
            std::filesystem::create_directories(path.parent_path(), ec);
        }

        rapidjson::StringBuffer sb;
        rapidjson::PrettyWriter<rapidjson::StringBuffer> w(sb);
        w.SetIndent(' ', 2);

        w.StartObject();
        w.Key("name"); w.String(asset.Name);
        w.Key("version"); w.Int(1);
        w.Key("nodes");
        w.StartArray();
        for (const auto& node : asset.Nodes)
        {
            w.StartObject();
            w.Key("id"); w.String(node.Id);
            w.Key("name"); w.String(node.Name);
            w.Key("parentId"); w.String(node.ParentId);
            w.Key("selectionBehavior"); w.String(SelectionBehaviorToString(node.SelectionBehavior));

            w.Key("enterConditions");
            w.StartArray();
            for (const auto& c : node.EnterConditions) WriteCondition(w, c);
            w.EndArray();

            w.Key("tasks");
            w.StartArray();
            for (const auto& t : node.Tasks)
            {
                w.StartObject();
                w.Key("type"); w.String(t.Type);
                if (t.SpeedMultiplier != 1.0f) { w.Key("speedMultiplier"); w.Double(t.SpeedMultiplier); }
                if (t.AcceptanceRadius != 0.0f) { w.Key("acceptanceRadius"); w.Double(t.AcceptanceRadius); }
                if (t.DurationSec != 1.0f) { w.Key("durationSec"); w.Double(t.DurationSec); }
                if (t.TurnSpeed != 8.0f) { w.Key("turnSpeed"); w.Double(t.TurnSpeed); }
                if (!t.StringParam.empty()) { w.Key("stringParam"); w.String(t.StringParam); }
                w.EndObject();
            }
            w.EndArray();

            w.Key("transitions");
            w.StartArray();
            for (const auto& tr : node.Transitions)
            {
                w.StartObject();
                w.Key("trigger"); w.String(TriggerToString(tr.Trigger));
                w.Key("eventTag"); w.String(tr.EventTag);
                w.Key("targetStateId"); w.String(tr.TargetStateId);
                w.Key("priority"); w.Int(tr.Priority);
                w.Key("conditions");
                w.StartArray();
                for (const auto& c : tr.Conditions) WriteCondition(w, c);
                w.EndArray();
                w.EndObject();
            }
            w.EndArray();

            w.EndObject();
        }
        w.EndArray();
        w.EndObject();

        std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open())
        {
            return false;
        }
        ofs.write(sb.GetString(), static_cast<std::streamsize>(sb.GetSize()));
        return true;
    }

    void StateTreeLibrary::Initialize(const std::filesystem::path& projectRoot)
    {
        m_projectRoot = projectRoot;
        m_assets.clear();
        (void)GetOrLoad("Assets/Data/AI/st_enemy_warrior.json");
    }

    std::shared_ptr<StateTreeAsset> StateTreeLibrary::GetOrLoad(const std::string& relativePath)
    {
        const std::string key = relativePath.empty() ? "Assets/Data/AI/st_enemy_warrior.json" : relativePath;
        if (const auto it = m_assets.find(key); it != m_assets.end())
        {
            return it->second;
        }

        auto asset = std::make_shared<StateTreeAsset>();
        const auto fullPath = m_projectRoot.empty() ? std::filesystem::path(key) : (m_projectRoot / key);
        if (std::filesystem::exists(fullPath) && StateTreeSerializer::LoadFromFile(fullPath, *asset))
        {
            ENGINE_LOG_INFO("StateTree", "Loaded StateTree JSON: " + fullPath.string() + " (" + std::to_string(asset->Nodes.size()) + " states)");
        }
        else
        {
            *asset = StateTreeAsset::CreateDefaultEnemyWarriorTree();
            asset->AssetPath = fullPath;
            StateTreeSerializer::SaveToFile(fullPath, *asset);
            ENGINE_LOG_INFO("StateTree", "Created default StateTree JSON: " + fullPath.string());
        }

        m_assets[key] = asset;
        return asset;
    }

    bool StateTreeLibrary::SaveAsset(const std::string& relativePath)
    {
        const auto it = m_assets.find(relativePath);
        if (it == m_assets.end() || !it->second)
        {
            return false;
        }
        it->second->BuildHierarchy();
        const auto fullPath = it->second->AssetPath.empty()
            ? (m_projectRoot / relativePath)
            : it->second->AssetPath;
        const bool ok = StateTreeSerializer::SaveToFile(fullPath, *it->second);
        if (ok)
        {
            ENGINE_LOG_INFO("StateTree", "Saved StateTree JSON: " + fullPath.string());
        }
        return ok;
    }
} // namespace Engine::AI
