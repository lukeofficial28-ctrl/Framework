#include "Engine/Rendering/ModelLoader.h"
#include "System/Core/Logger.h"
#include "System/Serialization/BinarySerializer.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <DirectXMath.h>
#include <DirectXTex.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <thread>
#include <unordered_map>

namespace Engine::Rendering
{
    namespace
    {
        System::Math::Matrix4x4 ConvertGLTFMatrixToLeftHanded(const cgltf_float m[16])
        {
            DirectX::XMFLOAT4X4 raw{};
            raw._11 = m[0];  raw._12 = m[1];  raw._13 = m[2];  raw._14 = m[3];
            raw._21 = m[4];  raw._22 = m[5];  raw._23 = m[6];  raw._24 = m[7];
            raw._31 = m[8];  raw._32 = m[9];  raw._33 = m[10]; raw._34 = m[11];
            raw._41 = m[12]; raw._42 = m[13]; raw._43 = m[14]; raw._44 = m[15];

            // Z-axis reflection matches Assimp aiProcess_MakeLeftHanded (glTF RH -> DirectX LH)
            const DirectX::XMMATRIX flipZ = DirectX::XMMatrixScaling(1.0f, 1.0f, -1.0f);
            const DirectX::XMMATRIX mat = DirectX::XMLoadFloat4x4(&raw);
            return System::Math::Matrix4x4::FromXMMatrix(flipZ * mat * flipZ);
        }

        System::Math::Vector3 ConvertPositionRHToLH(const cgltf_float p[3]) noexcept
        {
            return { p[0], p[1], -p[2] };
        }

        System::Math::Quaternion ConvertQuatRHToLH(const cgltf_float q[4]) noexcept
        {
            // Z-axis reflection maps glTF RH quaternion (x, y, z, w) -> DirectX LH (-x, -y, z, w)
            return { -q[0], -q[1], q[2], q[3] };
        }

        const cgltf_accessor* FindAttribute(const cgltf_primitive& prim, cgltf_attribute_type type, cgltf_int index = 0)
        {
            for (cgltf_size i = 0; i < prim.attributes_count; ++i)
            {
                if (prim.attributes[i].type == type && prim.attributes[i].index == index)
                {
                    return prim.attributes[i].data;
                }
            }
            return nullptr;
        }

        bool DecodeImageToRGBA8(
            const cgltf_image* image,
            const std::filesystem::path& gltfDir,
            TextureDataRGBA8& outTex)
        {
            if (!image)
            {
                return false;
            }

            DirectX::TexMetadata meta{};
            DirectX::ScratchImage rawImg;
            HRESULT hr = E_FAIL;

            if (image->buffer_view && image->buffer_view->buffer && image->buffer_view->buffer->data)
            {
                const u8* bytes = static_cast<const u8*>(image->buffer_view->buffer->data) + image->buffer_view->offset;
                hr = DirectX::LoadFromWICMemory(bytes, image->buffer_view->size, DirectX::WIC_FLAGS_NONE, &meta, rawImg);
            }
            else if (image->uri && image->uri[0] != '\0')
            {
                const std::filesystem::path imgPath = gltfDir / image->uri;
                if (std::filesystem::exists(imgPath))
                {
                    hr = DirectX::LoadFromWICFile(imgPath.c_str(), DirectX::WIC_FLAGS_NONE, &meta, rawImg);
                }
            }

            if (FAILED(hr) || rawImg.GetImageCount() == 0)
            {
                return false;
            }

            DirectX::ScratchImage resizedImg;
            DirectX::ScratchImage rgbaImg;
            const DirectX::Image* finalImg = rawImg.GetImage(0, 0, 0);

            constexpr std::size_t kMaxTextureDim = 2048;
            if (finalImg->width > kMaxTextureDim || finalImg->height > kMaxTextureDim)
            {
                const std::size_t maxDim = std::max(finalImg->width, finalImg->height);
                const std::size_t targetW = std::max<std::size_t>(1, (finalImg->width * kMaxTextureDim) / maxDim);
                const std::size_t targetH = std::max<std::size_t>(1, (finalImg->height * kMaxTextureDim) / maxDim);
                if (SUCCEEDED(DirectX::Resize(
                        *finalImg,
                        targetW,
                        targetH,
                        DirectX::TEX_FILTER_LINEAR,
                        resizedImg)))
                {
                    finalImg = resizedImg.GetImage(0, 0, 0);
                }
            }

            if (finalImg->format != DXGI_FORMAT_R8G8B8A8_UNORM)
            {
                if (SUCCEEDED(DirectX::Convert(
                        *finalImg,
                        DXGI_FORMAT_R8G8B8A8_UNORM,
                        DirectX::TEX_FILTER_DEFAULT,
                        DirectX::TEX_THRESHOLD_DEFAULT,
                        rgbaImg)))
                {
                    finalImg = rgbaImg.GetImage(0, 0, 0);
                }
                else
                {
                    return false;
                }
            }

            outTex.Width = static_cast<u32>(finalImg->width);
            outTex.Height = static_cast<u32>(finalImg->height);
            outTex.Pixels.resize(static_cast<std::size_t>(outTex.Width) * outTex.Height * 4u);
            const std::size_t dstRowBytes = static_cast<std::size_t>(outTex.Width) * 4u;
            for (u32 y = 0; y < outTex.Height; ++y)
            {
                std::memcpy(
                    outTex.Pixels.data() + static_cast<std::size_t>(y) * dstRowBytes,
                    finalImg->pixels + static_cast<std::size_t>(y) * finalImg->rowPitch,
                    dstRowBytes);
            }
            return true;
        }

        void AppendPrimitive(
            const cgltf_primitive& prim,
            const DirectX::XMMATRIX& nodeWorldRh,
            bool isSkinned,
            const std::filesystem::path& gltfDir,
            std::unordered_map<const cgltf_image*, i32>& imageCache,
            MeshData& outMesh)
        {
            if (prim.type != cgltf_primitive_type_triangles)
            {
                return;
            }

            const cgltf_accessor* posAcc = FindAttribute(prim, cgltf_attribute_type_position, 0);
            if (!posAcc || posAcc->count == 0)
            {
                return;
            }

            const cgltf_accessor* normAcc = FindAttribute(prim, cgltf_attribute_type_normal, 0);
            const cgltf_accessor* uvAcc = FindAttribute(prim, cgltf_attribute_type_texcoord, 0);
            const cgltf_accessor* colAcc = FindAttribute(prim, cgltf_attribute_type_color, 0);
            const cgltf_accessor* jointAcc = FindAttribute(prim, cgltf_attribute_type_joints, 0);
            const cgltf_accessor* weightAcc = FindAttribute(prim, cgltf_attribute_type_weights, 0);

            // For skinned meshes, glTF specification states mesh node transform is ignored in favor of skin joints
            const DirectX::XMMATRIX transformMat = isSkinned ? DirectX::XMMatrixIdentity() : nodeWorldRh;
            DirectX::XMVECTOR det{};
            const DirectX::XMMATRIX normalMatRh = DirectX::XMMatrixTranspose(DirectX::XMMatrixInverse(&det, transformMat));

            const u32 baseVertex = static_cast<u32>(outMesh.Vertices.size());
            const u32 indexOffset = static_cast<u32>(outMesh.Indices.size());
            outMesh.Vertices.reserve(outMesh.Vertices.size() + posAcc->count);

            for (cgltf_size v = 0; v < posAcc->count; ++v)
            {
                Vertex3D vert{};

                cgltf_float p[3] = { 0.0f, 0.0f, 0.0f };
                cgltf_accessor_read_float(posAcc, v, p, 3);
                const DirectX::XMVECTOR pRh = DirectX::XMVector3TransformCoord(
                    DirectX::XMVectorSet(p[0], p[1], p[2], 1.0f), transformMat);
                DirectX::XMFLOAT3 pOut{};
                DirectX::XMStoreFloat3(&pOut, pRh);
                vert.Position = { pOut.x, pOut.y, -pOut.z };

                if (normAcc)
                {
                    cgltf_float n[3] = { 0.0f, 1.0f, 0.0f };
                    cgltf_accessor_read_float(normAcc, v, n, 3);
                    const DirectX::XMVECTOR nRh = DirectX::XMVector3Normalize(
                        DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(n[0], n[1], n[2], 0.0f), normalMatRh));
                    DirectX::XMFLOAT3 nOut{};
                    DirectX::XMStoreFloat3(&nOut, nRh);
                    vert.Normal = { nOut.x, nOut.y, -nOut.z };
                }

                if (uvAcc)
                {
                    cgltf_float uv[2] = { 0.0f, 0.0f };
                    cgltf_accessor_read_float(uvAcc, v, uv, 2);
                    vert.TexCoord = { uv[0], uv[1] };
                }

                if (colAcc)
                {
                    cgltf_float c[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
                    const cgltf_size comps = cgltf_num_components(colAcc->type);
                    cgltf_accessor_read_float(colAcc, v, c, comps > 4 ? 4 : comps);
                    vert.Color = { c[0], c[1], c[2], (comps >= 4) ? c[3] : 1.0f };
                }

                if (jointAcc)
                {
                    cgltf_uint j[4] = { 0, 0, 0, 0 };
                    cgltf_accessor_read_uint(jointAcc, v, j, 4);
                    vert.Joints = { j[0], j[1], j[2], j[3] };
                }

                if (weightAcc)
                {
                    cgltf_float w[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
                    cgltf_accessor_read_float(weightAcc, v, w, 4);
                    const f32 sum = w[0] + w[1] + w[2] + w[3];
                    if (sum > 1e-6f)
                    {
                        vert.Weights = { w[0] / sum, w[1] / sum, w[2] / sum, w[3] / sum };
                    }
                    else
                    {
                        vert.Weights = { 1.0f, 0.0f, 0.0f, 0.0f };
                    }
                }

                outMesh.Vertices.push_back(vert);
            }

            if (prim.indices)
            {
                const cgltf_size idxCount = prim.indices->count;
                outMesh.Indices.reserve(outMesh.Indices.size() + idxCount);
                for (cgltf_size i = 0; i + 2 < idxCount; i += 3)
                {
                    const u32 i0 = baseVertex + static_cast<u32>(cgltf_accessor_read_index(prim.indices, i + 0));
                    const u32 i1 = baseVertex + static_cast<u32>(cgltf_accessor_read_index(prim.indices, i + 1));
                    const u32 i2 = baseVertex + static_cast<u32>(cgltf_accessor_read_index(prim.indices, i + 2));
                    outMesh.Indices.push_back(i0);
                    outMesh.Indices.push_back(i2);
                    outMesh.Indices.push_back(i1);
                }
            }
            else
            {
                for (cgltf_size i = 0; i + 2 < posAcc->count; i += 3)
                {
                    outMesh.Indices.push_back(baseVertex + static_cast<u32>(i + 0));
                    outMesh.Indices.push_back(baseVertex + static_cast<u32>(i + 2));
                    outMesh.Indices.push_back(baseVertex + static_cast<u32>(i + 1));
                }
            }

            if (!normAcc)
            {
                for (std::size_t i = indexOffset; i + 2 < outMesh.Indices.size(); i += 3)
                {
                    auto& v0 = outMesh.Vertices[outMesh.Indices[i + 0]];
                    auto& v1 = outMesh.Vertices[outMesh.Indices[i + 1]];
                    auto& v2 = outMesh.Vertices[outMesh.Indices[i + 2]];
                    const DirectX::XMVECTOR e1 = DirectX::XMVectorSubtract(v1.Position.ToXMVector(), v0.Position.ToXMVector());
                    const DirectX::XMVECTOR e2 = DirectX::XMVectorSubtract(v2.Position.ToXMVector(), v0.Position.ToXMVector());
                    const System::Math::Vector3 n = System::Math::Vector3::FromXMVector(DirectX::XMVector3Normalize(DirectX::XMVector3Cross(e1, e2)));
                    v0.Normal = n;
                    v1.Normal = n;
                    v2.Normal = n;
                }
            }

            SubMesh sub{};
            sub.IndexOffset = indexOffset;
            sub.IndexCount = static_cast<u32>(outMesh.Indices.size()) - indexOffset;
            if (prim.material)
            {
                if (prim.material->name)
                {
                    sub.MaterialName = prim.material->name;
                }
                if (prim.material->has_pbr_metallic_roughness)
                {
                    const auto& pbr = prim.material->pbr_metallic_roughness;
                    sub.BaseColor = {
                        pbr.base_color_factor[0],
                        pbr.base_color_factor[1],
                        pbr.base_color_factor[2],
                        pbr.base_color_factor[3]
                    };
                    sub.Metallic = pbr.metallic_factor;
                    sub.Roughness = pbr.roughness_factor;

                    if (pbr.base_color_texture.texture && pbr.base_color_texture.texture->image)
                    {
                        const cgltf_image* img = pbr.base_color_texture.texture->image;
                        const auto it = imageCache.find(img);
                        if (it != imageCache.end())
                        {
                            sub.BaseColorTextureIndex = it->second;
                        }
                        else
                        {
                            TextureDataRGBA8 decoded{};
                            if (DecodeImageToRGBA8(img, gltfDir, decoded))
                            {
                                const i32 texIdx = static_cast<i32>(outMesh.Textures.size());
                                outMesh.Textures.push_back(std::move(decoded));
                                imageCache[img] = texIdx;
                                sub.BaseColorTextureIndex = texIdx;
                            }
                            else
                            {
                                imageCache[img] = -1;
                            }
                        }
                    }
                }

                sub.EmissiveFactor = {
                    prim.material->emissive_factor[0],
                    prim.material->emissive_factor[1],
                    prim.material->emissive_factor[2]
                };
                if (prim.material->emissive_texture.texture && prim.material->emissive_texture.texture->image)
                {
                    const cgltf_image* img = prim.material->emissive_texture.texture->image;
                    const auto it = imageCache.find(img);
                    if (it != imageCache.end())
                    {
                        sub.EmissiveTextureIndex = it->second;
                    }
                    else
                    {
                        TextureDataRGBA8 decoded{};
                        if (DecodeImageToRGBA8(img, gltfDir, decoded))
                        {
                            const i32 texIdx = static_cast<i32>(outMesh.Textures.size());
                            outMesh.Textures.push_back(std::move(decoded));
                            imageCache[img] = texIdx;
                            sub.EmissiveTextureIndex = texIdx;
                        }
                        else
                        {
                            imageCache[img] = -1;
                        }
                    }
                }
            }
            outMesh.SubMeshes.push_back(std::move(sub));
        }

        void ExtractSkeletonAndAnimations(
            const cgltf_data* data,
            Animation::Skeleton& outSkeleton,
            std::vector<Animation::AnimationClip>& outAnimations)
        {
            if (!data || data->skins_count == 0)
            {
                return;
            }

            const cgltf_skin& skin = data->skins[0];
            const cgltf_size jointCount = std::min<cgltf_size>(skin.joints_count, Animation::kMaxBones);
            outSkeleton.Bones.reserve(jointCount);

            std::unordered_map<const cgltf_node*, i32> nodeToBoneIndex;
            for (cgltf_size i = 0; i < jointCount; ++i)
            {
                nodeToBoneIndex[skin.joints[i]] = static_cast<i32>(i);
            }

            for (cgltf_size i = 0; i < jointCount; ++i)
            {
                const cgltf_node* jointNode = skin.joints[i];
                Animation::SkeletonBone bone{};
                bone.Name = (jointNode && jointNode->name) ? jointNode->name : ("Bone_" + std::to_string(i));

                if (jointNode && jointNode->parent)
                {
                    const auto it = nodeToBoneIndex.find(jointNode->parent);
                    if (it != nodeToBoneIndex.end())
                    {
                        bone.ParentIndex = it->second;
                    }
                }

                if (jointNode)
                {
                    if (jointNode->has_matrix)
                    {
                        const System::Math::Matrix4x4 localLH = ConvertGLTFMatrixToLeftHanded(jointNode->matrix);
                        DirectX::XMVECTOR s{}, r{}, t{};
                        if (DirectX::XMMatrixDecompose(&s, &r, &t, localLH.ToXMMatrix()))
                        {
                            bone.LocalBindPosition = System::Math::Vector3::FromXMVector(t);
                            bone.LocalBindScale = System::Math::Vector3::FromXMVector(s);
                            DirectX::XMFLOAT4 rf{};
                            DirectX::XMStoreFloat4(&rf, DirectX::XMQuaternionNormalize(r));
                            bone.LocalBindRotation = { rf.x, rf.y, rf.z, rf.w };
                        }
                    }
                    else
                    {
                        if (jointNode->has_translation)
                        {
                            bone.LocalBindPosition = ConvertPositionRHToLH(jointNode->translation);
                        }
                        if (jointNode->has_rotation)
                        {
                            bone.LocalBindRotation = ConvertQuatRHToLH(jointNode->rotation);
                        }
                        if (jointNode->has_scale)
                        {
                            bone.LocalBindScale = { jointNode->scale[0], jointNode->scale[1], jointNode->scale[2] };
                        }
                    }
                }

                if (skin.inverse_bind_matrices && i < skin.inverse_bind_matrices->count)
                {
                    cgltf_float ibm[16]{};
                    cgltf_accessor_read_float(skin.inverse_bind_matrices, i, ibm, 16);
                    bone.InverseBindMatrix = ConvertGLTFMatrixToLeftHanded(ibm);
                }

                outSkeleton.Bones.push_back(std::move(bone));
            }

            outSkeleton.RotateRoot180Y = true;

            // Append non-skin attachment socket nodes (e.g., Hand_R child of hand_r)
            // so weapon/VFX bone attachment uses the exact authoring socket transform.
            for (cgltf_size n = 0; n < data->nodes_count && outSkeleton.Bones.size() < Animation::kMaxBones; ++n)
            {
                const cgltf_node* node = &data->nodes[n];
                if (!node || node->mesh || nodeToBoneIndex.find(node) != nodeToBoneIndex.end())
                {
                    continue;
                }
                if (!node->parent)
                {
                    continue;
                }
                const auto parentIt = nodeToBoneIndex.find(node->parent);
                if (parentIt == nodeToBoneIndex.end())
                {
                    continue;
                }

                Animation::SkeletonBone socket{};
                socket.Name = node->name ? node->name : ("Socket_" + std::to_string(n));
                socket.ParentIndex = parentIt->second;
                socket.InverseBindMatrix = System::Math::Matrix4x4::Identity();

                if (node->has_matrix)
                {
                    const System::Math::Matrix4x4 localLH = ConvertGLTFMatrixToLeftHanded(node->matrix);
                    DirectX::XMVECTOR s{}, r{}, t{};
                    if (DirectX::XMMatrixDecompose(&s, &r, &t, localLH.ToXMMatrix()))
                    {
                        socket.LocalBindPosition = System::Math::Vector3::FromXMVector(t);
                        socket.LocalBindScale = System::Math::Vector3::FromXMVector(s);
                        DirectX::XMFLOAT4 rf{};
                        DirectX::XMStoreFloat4(&rf, DirectX::XMQuaternionNormalize(r));
                        socket.LocalBindRotation = { rf.x, rf.y, rf.z, rf.w };
                    }
                }
                else
                {
                    if (node->has_translation)
                    {
                        socket.LocalBindPosition = ConvertPositionRHToLH(node->translation);
                    }
                    if (node->has_rotation)
                    {
                        socket.LocalBindRotation = ConvertQuatRHToLH(node->rotation);
                    }
                    if (node->has_scale)
                    {
                        socket.LocalBindScale = { node->scale[0], node->scale[1], node->scale[2] };
                    }
                }

                const i32 socketIdx = static_cast<i32>(outSkeleton.Bones.size());
                nodeToBoneIndex[node] = socketIdx;
                outSkeleton.Bones.push_back(std::move(socket));
            }

            // Extract Animation Clips targeting skin joints
            for (cgltf_size a = 0; a < data->animations_count; ++a)
            {
                const cgltf_animation& anim = data->animations[a];
                Animation::AnimationClip clip{};
                clip.Name = anim.name ? anim.name : ("Anim_" + std::to_string(a));
                clip.FrameRate = 60.0f;
                clip.DurationSeconds = 0.0f;
                clip.Looping = true;

                std::unordered_map<i32, std::size_t> boneToChannelIdx;

                for (cgltf_size c = 0; c < anim.channels_count; ++c)
                {
                    const cgltf_animation_channel& ch = anim.channels[c];
                    if (!ch.target_node || !ch.sampler || !ch.sampler->input || !ch.sampler->output)
                    {
                        continue;
                    }

                    const auto boneIt = nodeToBoneIndex.find(ch.target_node);
                    if (boneIt == nodeToBoneIndex.end())
                    {
                        continue;
                    }

                    const i32 boneIndex = boneIt->second;
                    std::size_t chIdx = 0;
                    const auto existing = boneToChannelIdx.find(boneIndex);
                    if (existing != boneToChannelIdx.end())
                    {
                        chIdx = existing->second;
                    }
                    else
                    {
                        chIdx = clip.Channels.size();
                        boneToChannelIdx[boneIndex] = chIdx;
                        Animation::AnimationChannel newCh{};
                        newCh.BoneIndex = boneIndex;
                        newCh.BoneName = outSkeleton.Bones[static_cast<std::size_t>(boneIndex)].Name;
                        clip.Channels.push_back(std::move(newCh));
                    }

                    auto& dstCh = clip.Channels[chIdx];
                    const cgltf_accessor* inputAcc = ch.sampler->input;
                    const cgltf_accessor* outputAcc = ch.sampler->output;
                    const cgltf_size keyCount = std::min(inputAcc->count, outputAcc->count);

                    for (cgltf_size k = 0; k < keyCount; ++k)
                    {
                        cgltf_float timeVal = 0.0f;
                        cgltf_accessor_read_float(inputAcc, k, &timeVal, 1);
                        clip.DurationSeconds = std::max(clip.DurationSeconds, timeVal);

                        if (ch.target_path == cgltf_animation_path_type_translation)
                        {
                            cgltf_float v[3]{};
                            cgltf_accessor_read_float(outputAcc, k, v, 3);
                            dstCh.Positions.push_back({ timeVal, ConvertPositionRHToLH(v) });
                        }
                        else if (ch.target_path == cgltf_animation_path_type_rotation)
                        {
                            cgltf_float q[4]{ 0.0f, 0.0f, 0.0f, 1.0f };
                            cgltf_accessor_read_float(outputAcc, k, q, 4);
                            dstCh.Rotations.push_back({ timeVal, ConvertQuatRHToLH(q) });
                        }
                        else if (ch.target_path == cgltf_animation_path_type_scale)
                        {
                            cgltf_float s[3]{ 1.0f, 1.0f, 1.0f };
                            cgltf_accessor_read_float(outputAcc, k, s, 3);
                            dstCh.Scales.push_back({ timeVal, { s[0], s[1], s[2] } });
                        }
                    }
                }

                if (clip.DurationSeconds < 1.0f / 60.0f)
                {
                    clip.DurationSeconds = 1.0f / 60.0f;
                }
                clip.TotalFrames = std::max<i32>(1, static_cast<i32>(std::round(clip.DurationSeconds * clip.FrameRate)));
                outAnimations.push_back(std::move(clip));
            }
        }
        constexpr u32 kMeshBinMagic = 0x4248534Du; // 'MSHB'
        constexpr u32 kMeshBinVersion = 1u;

        u64 ComputeSourceTimestamp(const std::filesystem::path& path) noexcept
        {
            std::error_code ec;
            const auto wt = std::filesystem::last_write_time(path, ec);
            if (ec)
            {
                return 0;
            }
            return static_cast<u64>(wt.time_since_epoch().count());
        }

        bool LoadMeshBinaryCache(const std::filesystem::path& cachePath, u64 expectedTimestamp, MeshData& outMesh)
        {
            std::ifstream ifs(cachePath, std::ios::binary);
            if (!ifs.is_open())
            {
                return false;
            }

            System::Serialization::BinaryReader r(ifs);
            const u32 magic = r.Read<u32>();
            const u32 version = r.Read<u32>();
            const u64 savedTimestamp = r.Read<u64>();
            if (!r.IsGood() || magic != kMeshBinMagic || version != kMeshBinVersion || savedTimestamp != expectedTimestamp)
            {
                return false;
            }

            r.ReadString(outMesh.Name);
            r.ReadVector(outMesh.Vertices);
            r.ReadVector(outMesh.Indices);

            const u32 subMeshCount = r.Read<u32>();
            if (!r.IsGood() || subMeshCount > 65536u)
            {
                return false;
            }
            outMesh.SubMeshes.resize(subMeshCount);
            for (auto& sm : outMesh.SubMeshes)
            {
                r.Read(sm.IndexOffset);
                r.Read(sm.IndexCount);
                r.Read(sm.BaseColor);
                r.Read(sm.EmissiveFactor);
                r.Read(sm.Metallic);
                r.Read(sm.Roughness);
                r.Read(sm.BaseColorTextureIndex);
                r.Read(sm.EmissiveTextureIndex);
                r.ReadString(sm.MaterialName);
            }

            const u32 texCount = r.Read<u32>();
            if (!r.IsGood() || texCount > 4096u)
            {
                return false;
            }
            outMesh.Textures.resize(texCount);
            for (auto& tex : outMesh.Textures)
            {
                r.Read(tex.Width);
                r.Read(tex.Height);
                r.ReadVector(tex.Pixels);
            }

            outMesh.Skeleton.RotateRoot180Y = (r.Read<u8>() != 0);
            const u32 boneCount = r.Read<u32>();
            if (!r.IsGood() || boneCount > Animation::kMaxBones)
            {
                return false;
            }
            outMesh.Skeleton.Bones.resize(boneCount);
            for (auto& bone : outMesh.Skeleton.Bones)
            {
                r.ReadString(bone.Name);
                r.Read(bone.ParentIndex);
                r.Read(bone.InverseBindMatrix);
                r.Read(bone.LocalBindPosition);
                r.Read(bone.LocalBindRotation);
                r.Read(bone.LocalBindScale);
            }

            const u32 animCount = r.Read<u32>();
            if (!r.IsGood() || animCount > 1024u)
            {
                return false;
            }
            outMesh.Animations.resize(animCount);
            for (auto& clip : outMesh.Animations)
            {
                r.ReadString(clip.Name);
                r.Read(clip.FrameRate);
                r.Read(clip.DurationSeconds);
                r.Read(clip.TotalFrames);
                clip.Looping = (r.Read<u8>() != 0);
                const u32 chCount = r.Read<u32>();
                if (!r.IsGood() || chCount > 4096u)
                {
                    return false;
                }
                clip.Channels.resize(chCount);
                for (auto& ch : clip.Channels)
                {
                    r.Read(ch.BoneIndex);
                    r.ReadString(ch.BoneName);
                    r.ReadVector(ch.Positions);
                    r.ReadVector(ch.Rotations);
                    r.ReadVector(ch.Scales);
                }
            }

            return r.IsGood() && outMesh.IsValid();
        }

        void SaveMeshBinaryCache(const std::filesystem::path& cachePath, u64 sourceTimestamp, const MeshData& mesh)
        {
            const std::size_t tidHash = std::hash<std::thread::id>{}(std::this_thread::get_id());
            std::filesystem::path tmpPath = cachePath;
            tmpPath += "." + std::to_string(tidHash) + ".tmp";

            {
                std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
                if (!ofs.is_open())
                {
                    return;
                }

                System::Serialization::BinaryWriter w(ofs);
                w.Write(kMeshBinMagic);
                w.Write(kMeshBinVersion);
                w.Write(sourceTimestamp);

                w.WriteString(mesh.Name);
                w.WriteVector(mesh.Vertices);
                w.WriteVector(mesh.Indices);

                w.Write(static_cast<u32>(mesh.SubMeshes.size()));
                for (const auto& sm : mesh.SubMeshes)
                {
                    w.Write(sm.IndexOffset);
                    w.Write(sm.IndexCount);
                    w.Write(sm.BaseColor);
                    w.Write(sm.EmissiveFactor);
                    w.Write(sm.Metallic);
                    w.Write(sm.Roughness);
                    w.Write(sm.BaseColorTextureIndex);
                    w.Write(sm.EmissiveTextureIndex);
                    w.WriteString(sm.MaterialName);
                }

                w.Write(static_cast<u32>(mesh.Textures.size()));
                for (const auto& tex : mesh.Textures)
                {
                    w.Write(tex.Width);
                    w.Write(tex.Height);
                    w.WriteVector(tex.Pixels);
                }

                w.Write(static_cast<u8>(mesh.Skeleton.RotateRoot180Y ? 1u : 0u));
                w.Write(static_cast<u32>(mesh.Skeleton.Bones.size()));
                for (const auto& bone : mesh.Skeleton.Bones)
                {
                    w.WriteString(bone.Name);
                    w.Write(bone.ParentIndex);
                    w.Write(bone.InverseBindMatrix);
                    w.Write(bone.LocalBindPosition);
                    w.Write(bone.LocalBindRotation);
                    w.Write(bone.LocalBindScale);
                }

                w.Write(static_cast<u32>(mesh.Animations.size()));
                for (const auto& clip : mesh.Animations)
                {
                    w.WriteString(clip.Name);
                    w.Write(clip.FrameRate);
                    w.Write(clip.DurationSeconds);
                    w.Write(clip.TotalFrames);
                    w.Write(static_cast<u8>(clip.Looping ? 1u : 0u));
                    w.Write(static_cast<u32>(clip.Channels.size()));
                    for (const auto& ch : clip.Channels)
                    {
                        w.Write(ch.BoneIndex);
                        w.WriteString(ch.BoneName);
                        w.WriteVector(ch.Positions);
                        w.WriteVector(ch.Rotations);
                        w.WriteVector(ch.Scales);
                    }
                }

                if (!w.IsGood())
                {
                    ofs.close();
                    std::error_code ec;
                    std::filesystem::remove(tmpPath, ec);
                    return;
                }
            }

            std::error_code ec;
            std::filesystem::rename(tmpPath, cachePath, ec);
            if (ec)
            {
                std::filesystem::remove(tmpPath, ec);
            }
        }
    } // namespace

    bool GLTFLoader::LoadFromFile(const std::filesystem::path& path, MeshData& outMesh)
    {
        outMesh = {};
        outMesh.Name = path.stem().string();
        outMesh.SourcePath = path.string();

        const u64 sourceTimestamp = ComputeSourceTimestamp(path);
        const std::filesystem::path cachePath = path.parent_path() / (path.filename().string() + ".meshbin");
        if (sourceTimestamp != 0 && std::filesystem::exists(cachePath))
        {
            if (LoadMeshBinaryCache(cachePath, sourceTimestamp, outMesh))
            {
                outMesh.SourcePath = path.string();
                ENGINE_LOG_INFO("GLTFLoader", "Fast binary cache hit: " + cachePath.filename().string());
                return true;
            }
            outMesh = {};
            outMesh.Name = path.stem().string();
            outMesh.SourcePath = path.string();
        }

        const std::string pathUtf8 = path.string();
        cgltf_options options{};
        cgltf_data* data = nullptr;

        cgltf_result parseResult = cgltf_parse_file(&options, pathUtf8.c_str(), &data);
        if (parseResult != cgltf_result_success || !data)
        {
            ENGINE_LOG_ERROR("GLTFLoader", "Failed to parse glTF/GLB file: " + pathUtf8);
            return false;
        }

        const cgltf_result bufferResult = cgltf_load_buffers(&options, data, pathUtf8.c_str());
        if (bufferResult != cgltf_result_success)
        {
            ENGINE_LOG_ERROR("GLTFLoader", "Failed to load glTF external/embedded buffers: " + pathUtf8);
            cgltf_free(data);
            return false;
        }

        const std::filesystem::path gltfDir = path.parent_path();
        std::unordered_map<const cgltf_image*, i32> imageCache;

        bool loadedAnyNodeMesh = false;
        for (cgltf_size n = 0; n < data->nodes_count; ++n)
        {
            const cgltf_node* node = &data->nodes[n];
            if (!node->mesh)
            {
                continue;
            }
            loadedAnyNodeMesh = true;

            cgltf_float worldRhRaw[16]{};
            cgltf_node_transform_world(node, worldRhRaw);
            DirectX::XMFLOAT4X4 matF{};
            matF._11 = worldRhRaw[0];  matF._12 = worldRhRaw[1];  matF._13 = worldRhRaw[2];  matF._14 = worldRhRaw[3];
            matF._21 = worldRhRaw[4];  matF._22 = worldRhRaw[5];  matF._23 = worldRhRaw[6];  matF._24 = worldRhRaw[7];
            matF._31 = worldRhRaw[8];  matF._32 = worldRhRaw[9];  matF._33 = worldRhRaw[10]; matF._34 = worldRhRaw[11];
            matF._41 = worldRhRaw[12]; matF._42 = worldRhRaw[13]; matF._43 = worldRhRaw[14]; matF._44 = worldRhRaw[15];
            const DirectX::XMMATRIX worldRh = DirectX::XMLoadFloat4x4(&matF);
            const bool isSkinned = (node->skin != nullptr);

            for (cgltf_size p = 0; p < node->mesh->primitives_count; ++p)
            {
                AppendPrimitive(node->mesh->primitives[p], worldRh, isSkinned, gltfDir, imageCache, outMesh);
            }
        }

        if (!loadedAnyNodeMesh)
        {
            const DirectX::XMMATRIX identity = DirectX::XMMatrixIdentity();
            for (cgltf_size m = 0; m < data->meshes_count; ++m)
            {
                for (cgltf_size p = 0; p < data->meshes[m].primitives_count; ++p)
                {
                    AppendPrimitive(data->meshes[m].primitives[p], identity, false, gltfDir, imageCache, outMesh);
                }
            }
        }

        ExtractSkeletonAndAnimations(data, outMesh.Skeleton, outMesh.Animations);
        cgltf_free(data);

        if (!outMesh.IsValid())
        {
            ENGINE_LOG_ERROR("GLTFLoader", "glTF/GLB contained no valid triangle geometry: " + pathUtf8);
            return false;
        }

        if (sourceTimestamp != 0)
        {
            SaveMeshBinaryCache(cachePath, sourceTimestamp, outMesh);
        }

        ENGINE_LOG_INFO(
            "GLTFLoader",
            "Loaded glTF/GLB (+saved .meshbin): " + pathUtf8 +
            " (Vertices: " + std::to_string(outMesh.Vertices.size()) +
            ", Indices: " + std::to_string(outMesh.Indices.size()) +
            ", SubMeshes: " + std::to_string(outMesh.SubMeshes.size()) +
            ", Bones: " + std::to_string(outMesh.Skeleton.Bones.size()) +
            ", Animations: " + std::to_string(outMesh.Animations.size()) + ")");

        return true;
    }
} // namespace Engine::Rendering
