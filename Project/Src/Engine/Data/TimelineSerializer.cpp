#include "Engine/Data/TimelineSerializer.h"
#include "System/Core/Logger.h"
#include "System/Serialization/JsonCodec.h"

namespace Engine::Serialization
{
    namespace
    {
        const char* NotifyTypeToString(Animation::NotifyTrackType type) noexcept
        {
            switch (type)
            {
            case Animation::NotifyTrackType::HitBox:      return "HitBox";
            case Animation::NotifyTrackType::VFX:         return "VFX";
            case Animation::NotifyTrackType::Audio:       return "Audio";
            case Animation::NotifyTrackType::CustomEvent: return "CustomEvent";
            default:                                      return "HitBox";
            }
        }

        Animation::NotifyTrackType StringToNotifyType(std::string_view str) noexcept
        {
            if (str == "HitBox")      return Animation::NotifyTrackType::HitBox;
            if (str == "VFX")         return Animation::NotifyTrackType::VFX;
            if (str == "Audio")       return Animation::NotifyTrackType::Audio;
            return Animation::NotifyTrackType::CustomEvent;
        }

        const char* HitBoxShapeToString(Animation::HitBoxShape shape) noexcept
        {
            switch (shape)
            {
            case Animation::HitBoxShape::Sphere:  return "Sphere";
            case Animation::HitBoxShape::Capsule: return "Capsule";
            case Animation::HitBoxShape::Box:     return "Box";
            case Animation::HitBoxShape::Fan:     return "Fan";
            default:                              return "Capsule";
            }
        }

        Animation::HitBoxShape StringToHitBoxShape(std::string_view str) noexcept
        {
            if (str == "Sphere")  return Animation::HitBoxShape::Sphere;
            if (str == "Box")     return Animation::HitBoxShape::Box;
            if (str == "Fan")     return Animation::HitBoxShape::Fan;
            return Animation::HitBoxShape::Capsule;
        }

        rapidjson::Value MakeVec3Array(const System::Math::Vector3& v, rapidjson::Document::AllocatorType& alloc)
        {
            rapidjson::Value arr(rapidjson::kArrayType);
            arr.PushBack(v.X, alloc).PushBack(v.Y, alloc).PushBack(v.Z, alloc);
            return arr;
        }

        System::Math::Vector3 ReadVec3Array(const rapidjson::Value& obj, const char* key, const System::Math::Vector3& fallback)
        {
            if (obj.HasMember(key) && obj[key].IsArray() && obj[key].Size() >= 3)
            {
                const auto& a = obj[key];
                return { a[0].GetFloat(), a[1].GetFloat(), a[2].GetFloat() };
            }
            return fallback;
        }

        rapidjson::Value MakeVec4Array(const System::Math::Vector4& v, rapidjson::Document::AllocatorType& alloc)
        {
            rapidjson::Value arr(rapidjson::kArrayType);
            arr.PushBack(v.X, alloc).PushBack(v.Y, alloc).PushBack(v.Z, alloc).PushBack(v.W, alloc);
            return arr;
        }

        System::Math::Vector4 ReadVec4Array(const rapidjson::Value& obj, const char* key, const System::Math::Vector4& fallback)
        {
            if (obj.HasMember(key) && obj[key].IsArray() && obj[key].Size() >= 4)
            {
                const auto& a = obj[key];
                return { a[0].GetFloat(), a[1].GetFloat(), a[2].GetFloat(), a[3].GetFloat() };
            }
            return fallback;
        }
    } // namespace

    bool TimelineSerializer::SaveTimeline(
        const std::filesystem::path& path,
        const Animation::AnimationClipTimeline& timeline)
    {
        System::Serialization::JsonDocument doc;
        auto& root = doc.Raw();
        auto& alloc = root.GetAllocator();

        root.AddMember("schemaVersion", 2, alloc);
        root.AddMember("clipName", rapidjson::Value(timeline.ClipName, alloc), alloc);
        root.AddMember("frameRate", timeline.FrameRate, alloc);
        root.AddMember("totalFrames", timeline.TotalFrames, alloc);

        {
            rapidjson::Value phObj(rapidjson::kObjectType);
            phObj.AddMember("windupEndFrame", timeline.Phases.WindupEndFrame, alloc);
            phObj.AddMember("activeEndFrame", timeline.Phases.ActiveEndFrame, alloc);
            phObj.AddMember("stepStartFrame", timeline.Phases.StepStartFrame, alloc);
            phObj.AddMember("stepEndFrame", timeline.Phases.StepEndFrame, alloc);
            phObj.AddMember("stepSpeed", timeline.Phases.StepSpeed, alloc);
            phObj.AddMember("cancelStartFrame", timeline.Phases.CancelStartFrame, alloc);
            phObj.AddMember("cancelEndFrame", timeline.Phases.CancelEndFrame, alloc);
            phObj.AddMember("invincibleStartFrame", timeline.Phases.InvincibleStartFrame, alloc);
            phObj.AddMember("invincibleEndFrame", timeline.Phases.InvincibleEndFrame, alloc);
            root.AddMember("phases", phObj, alloc);
        }

        rapidjson::Value eventsArr(rapidjson::kArrayType);
        for (const auto& ev : timeline.Events)
        {
            rapidjson::Value evObj(rapidjson::kObjectType);
            evObj.AddMember("name", rapidjson::Value(ev.Name, alloc), alloc);
            evObj.AddMember("type", rapidjson::Value(NotifyTypeToString(ev.Type), alloc), alloc);
            evObj.AddMember("startFrame", ev.StartFrame, alloc);
            evObj.AddMember("endFrame", ev.EndFrame, alloc);

            if (ev.Type == Animation::NotifyTrackType::HitBox)
            {
                rapidjson::Value hbObj(rapidjson::kObjectType);
                hbObj.AddMember("boneName", rapidjson::Value(ev.HitBox.BoneName, alloc), alloc);
                hbObj.AddMember("attachToBone", ev.HitBox.AttachToBone, alloc);
                hbObj.AddMember("shape", rapidjson::Value(HitBoxShapeToString(ev.HitBox.Shape), alloc), alloc);
                hbObj.AddMember("localOffset", MakeVec3Array(ev.HitBox.LocalOffset, alloc), alloc);
                hbObj.AddMember("radius", ev.HitBox.Radius, alloc);
                hbObj.AddMember("capsuleHalfHeight", ev.HitBox.CapsuleHalfHeight, alloc);
                hbObj.AddMember("boxHalfExtents", MakeVec3Array(ev.HitBox.BoxHalfExtents, alloc), alloc);
                hbObj.AddMember("fanAngleDegrees", ev.HitBox.FanAngleDegrees, alloc);
                hbObj.AddMember("fanHeight", ev.HitBox.FanHeight, alloc);
                hbObj.AddMember("damageMultiplier", ev.HitBox.DamageMultiplier, alloc);
                hbObj.AddMember("hitStopSeconds", ev.HitBox.HitStopSeconds, alloc);
                hbObj.AddMember("knockbackForce", ev.HitBox.KnockbackForce, alloc);
                hbObj.AddMember("isUnblockable", ev.HitBox.IsUnblockable, alloc);
                evObj.AddMember("hitBox", hbObj, alloc);
            }
            else if (ev.Type == Animation::NotifyTrackType::VFX)
            {
                rapidjson::Value vfxObj(rapidjson::kObjectType);
                vfxObj.AddMember("boneName", rapidjson::Value(ev.VFX.BoneName, alloc), alloc);
                vfxObj.AddMember("localOffset", MakeVec3Array(ev.VFX.LocalOffset, alloc), alloc);
                vfxObj.AddMember("vfxAssetPath", rapidjson::Value(ev.VFX.VFXAssetPath, alloc), alloc);
                vfxObj.AddMember("enableWeaponTrail", ev.VFX.EnableWeaponTrail, alloc);
                vfxObj.AddMember("trailColor", MakeVec4Array(ev.VFX.TrailColor, alloc), alloc);
                vfxObj.AddMember("trailWidthScale", ev.VFX.TrailWidthScale, alloc);
                vfxObj.AddMember("trailEmissiveIntensity", ev.VFX.TrailEmissiveIntensity, alloc);
                evObj.AddMember("vfx", vfxObj, alloc);
            }
            else if (ev.Type == Animation::NotifyTrackType::Audio)
            {
                rapidjson::Value audObj(rapidjson::kObjectType);
                audObj.AddMember("audioAssetPath", rapidjson::Value(ev.Audio.AudioAssetPath, alloc), alloc);
                audObj.AddMember("volume", ev.Audio.Volume, alloc);
                evObj.AddMember("audio", audObj, alloc);
            }

            eventsArr.PushBack(evObj, alloc);
        }
        root.AddMember("events", eventsArr, alloc);

        if (!doc.SaveToFile(path, true))
        {
            return false;
        }

        ENGINE_LOG_INFO("TimelineSerializer", "Saved timeline to: " + path.string());
        return true;
    }

    bool TimelineSerializer::LoadTimeline(
        const std::filesystem::path& path,
        Animation::AnimationClipTimeline& outTimeline)
    {
        System::Serialization::JsonDocument doc;
        if (!doc.LoadFromFile(path))
        {
            return false;
        }

        const auto& root = doc.Raw();
        Animation::AnimationClipTimeline loaded{};
        loaded.ClipName = doc.GetString("clipName", "Player_Slash_01");
        loaded.FrameRate = doc.GetInt("frameRate", 60);
        loaded.TotalFrames = doc.GetInt("totalFrames", 60);

        if (root.HasMember("phases") && root["phases"].IsObject())
        {
            const auto& ph = root["phases"];
            if (ph.HasMember("windupEndFrame") && ph["windupEndFrame"].IsInt())         loaded.Phases.WindupEndFrame = ph["windupEndFrame"].GetInt();
            if (ph.HasMember("activeEndFrame") && ph["activeEndFrame"].IsInt())         loaded.Phases.ActiveEndFrame = ph["activeEndFrame"].GetInt();
            if (ph.HasMember("stepStartFrame") && ph["stepStartFrame"].IsInt())         loaded.Phases.StepStartFrame = ph["stepStartFrame"].GetInt();
            if (ph.HasMember("stepEndFrame") && ph["stepEndFrame"].IsInt())             loaded.Phases.StepEndFrame = ph["stepEndFrame"].GetInt();
            if (ph.HasMember("stepSpeed") && ph["stepSpeed"].IsNumber())                loaded.Phases.StepSpeed = ph["stepSpeed"].GetFloat();
            if (ph.HasMember("cancelStartFrame") && ph["cancelStartFrame"].IsInt())     loaded.Phases.CancelStartFrame = ph["cancelStartFrame"].GetInt();
            if (ph.HasMember("cancelEndFrame") && ph["cancelEndFrame"].IsInt())         loaded.Phases.CancelEndFrame = ph["cancelEndFrame"].GetInt();
            if (ph.HasMember("invincibleStartFrame") && ph["invincibleStartFrame"].IsInt()) loaded.Phases.InvincibleStartFrame = ph["invincibleStartFrame"].GetInt();
            if (ph.HasMember("invincibleEndFrame") && ph["invincibleEndFrame"].IsInt())     loaded.Phases.InvincibleEndFrame = ph["invincibleEndFrame"].GetInt();
        }

        if (root.HasMember("events") && root["events"].IsArray())
        {
            for (const auto& evObj : root["events"].GetArray())
            {
                if (!evObj.IsObject())
                {
                    continue;
                }

                Animation::AnimationNotifyEvent ev{};
                if (evObj.HasMember("name") && evObj["name"].IsString())
                {
                    ev.Name = evObj["name"].GetString();
                }
                if (evObj.HasMember("type") && evObj["type"].IsString())
                {
                    ev.Type = StringToNotifyType(evObj["type"].GetString());
                }
                if (evObj.HasMember("startFrame") && evObj["startFrame"].IsInt())
                {
                    ev.StartFrame = evObj["startFrame"].GetInt();
                }
                if (evObj.HasMember("endFrame") && evObj["endFrame"].IsInt())
                {
                    ev.EndFrame = evObj["endFrame"].GetInt();
                }

                if (evObj.HasMember("hitBox") && evObj["hitBox"].IsObject())
                {
                    const auto& hb = evObj["hitBox"];
                    if (hb.HasMember("boneName") && hb["boneName"].IsString())
                    {
                        ev.HitBox.BoneName = hb["boneName"].GetString();
                    }
                    if (hb.HasMember("attachToBone") && hb["attachToBone"].IsBool())
                    {
                        ev.HitBox.AttachToBone = hb["attachToBone"].GetBool();
                    }
                    if (hb.HasMember("shape") && hb["shape"].IsString())
                    {
                        ev.HitBox.Shape = StringToHitBoxShape(hb["shape"].GetString());
                    }
                    else if (hb.HasMember("capsuleHalfHeight") && hb["capsuleHalfHeight"].IsNumber())
                    {
                        ev.HitBox.Shape = (hb["capsuleHalfHeight"].GetFloat() > 1e-4f)
                            ? Animation::HitBoxShape::Capsule
                            : Animation::HitBoxShape::Sphere;
                    }
                    ev.HitBox.LocalOffset = ReadVec3Array(hb, "localOffset", ev.HitBox.LocalOffset);
                    if (hb.HasMember("radius") && hb["radius"].IsNumber())
                    {
                        ev.HitBox.Radius = hb["radius"].GetFloat();
                    }
                    if (hb.HasMember("capsuleHalfHeight") && hb["capsuleHalfHeight"].IsNumber())
                    {
                        ev.HitBox.CapsuleHalfHeight = hb["capsuleHalfHeight"].GetFloat();
                    }
                    ev.HitBox.BoxHalfExtents = ReadVec3Array(hb, "boxHalfExtents", ev.HitBox.BoxHalfExtents);
                    if (hb.HasMember("fanAngleDegrees") && hb["fanAngleDegrees"].IsNumber())
                    {
                        ev.HitBox.FanAngleDegrees = hb["fanAngleDegrees"].GetFloat();
                    }
                    if (hb.HasMember("fanHeight") && hb["fanHeight"].IsNumber())
                    {
                        ev.HitBox.FanHeight = hb["fanHeight"].GetFloat();
                    }
                    if (hb.HasMember("damageMultiplier") && hb["damageMultiplier"].IsNumber())
                    {
                        ev.HitBox.DamageMultiplier = hb["damageMultiplier"].GetFloat();
                    }
                    if (hb.HasMember("hitStopSeconds") && hb["hitStopSeconds"].IsNumber())
                    {
                        ev.HitBox.HitStopSeconds = hb["hitStopSeconds"].GetFloat();
                    }
                    if (hb.HasMember("knockbackForce") && hb["knockbackForce"].IsNumber())
                    {
                        ev.HitBox.KnockbackForce = hb["knockbackForce"].GetFloat();
                    }
                    if (hb.HasMember("isUnblockable") && hb["isUnblockable"].IsBool())
                    {
                        ev.HitBox.IsUnblockable = hb["isUnblockable"].GetBool();
                    }
                }

                if (evObj.HasMember("vfx") && evObj["vfx"].IsObject())
                {
                    const auto& vfx = evObj["vfx"];
                    if (vfx.HasMember("boneName") && vfx["boneName"].IsString())
                    {
                        ev.VFX.BoneName = vfx["boneName"].GetString();
                    }
                    ev.VFX.LocalOffset = ReadVec3Array(vfx, "localOffset", ev.VFX.LocalOffset);
                    if (vfx.HasMember("vfxAssetPath") && vfx["vfxAssetPath"].IsString())
                    {
                        ev.VFX.VFXAssetPath = vfx["vfxAssetPath"].GetString();
                    }
                    if (vfx.HasMember("enableWeaponTrail") && vfx["enableWeaponTrail"].IsBool())
                    {
                        ev.VFX.EnableWeaponTrail = vfx["enableWeaponTrail"].GetBool();
                    }
                    ev.VFX.TrailColor = ReadVec4Array(vfx, "trailColor", ev.VFX.TrailColor);
                    if (vfx.HasMember("trailWidthScale") && vfx["trailWidthScale"].IsNumber())
                    {
                        ev.VFX.TrailWidthScale = vfx["trailWidthScale"].GetFloat();
                    }
                    if (vfx.HasMember("trailEmissiveIntensity") && vfx["trailEmissiveIntensity"].IsNumber())
                    {
                        ev.VFX.TrailEmissiveIntensity = vfx["trailEmissiveIntensity"].GetFloat();
                    }
                }

                if (evObj.HasMember("audio") && evObj["audio"].IsObject())
                {
                    const auto& aud = evObj["audio"];
                    if (aud.HasMember("audioAssetPath") && aud["audioAssetPath"].IsString())
                    {
                        ev.Audio.AudioAssetPath = aud["audioAssetPath"].GetString();
                    }
                    if (aud.HasMember("volume") && aud["volume"].IsNumber())
                    {
                        ev.Audio.Volume = aud["volume"].GetFloat();
                    }
                }

                loaded.Events.push_back(std::move(ev));
            }
        }

        outTimeline = std::move(loaded);
        ENGINE_LOG_INFO(
            "TimelineSerializer",
            "Loaded timeline from: " + path.string() + " (" + std::to_string(outTimeline.Events.size()) + " events)");
        return true;
    }
} // namespace Engine::Serialization
