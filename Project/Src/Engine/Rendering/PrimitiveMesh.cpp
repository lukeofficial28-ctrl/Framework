#include "Engine/Rendering/PrimitiveMesh.h"
#include "Engine/Animation/DefaultAnimations.h"

#include <cmath>
#include <numbers>

namespace Engine::Rendering
{
    namespace
    {
        void AppendBox(
            MeshData& mesh,
            const System::Math::Vector3& center,
            const System::Math::Vector3& halfExtents,
            const System::Math::Vector4& color,
            u32 boneIndex = 0)
        {
            struct FaceDef
            {
                System::Math::Vector3 Normal;
                System::Math::Vector3 Corners[4];
            };

            const f32 hx = halfExtents.X;
            const f32 hy = halfExtents.Y;
            const f32 hz = halfExtents.Z;

            // Left-handed clockwise winding when viewed from outside
            const FaceDef faces[6] =
            {
                // Front (-Z)
                { { 0.0f, 0.0f, -1.0f }, { { -hx, -hy, -hz }, { -hx,  hy, -hz }, {  hx,  hy, -hz }, {  hx, -hy, -hz } } },
                // Back (+Z)
                { { 0.0f, 0.0f,  1.0f }, { {  hx, -hy,  hz }, {  hx,  hy,  hz }, { -hx,  hy,  hz }, { -hx, -hy,  hz } } },
                // Left (-X)
                { { -1.0f, 0.0f, 0.0f }, { { -hx, -hy,  hz }, { -hx,  hy,  hz }, { -hx,  hy, -hz }, { -hx, -hy, -hz } } },
                // Right (+X)
                { {  1.0f, 0.0f, 0.0f }, { {  hx, -hy, -hz }, {  hx,  hy, -hz }, {  hx,  hy,  hz }, {  hx, -hy,  hz } } },
                // Top (+Y)
                { { 0.0f,  1.0f, 0.0f }, { { -hx,  hy, -hz }, { -hx,  hy,  hz }, {  hx,  hy,  hz }, {  hx,  hy, -hz } } },
                // Bottom (-Y)
                { { 0.0f, -1.0f, 0.0f }, { { -hx, -hy,  hz }, { -hx, -hy, -hz }, {  hx, -hy, -hz }, {  hx, -hy,  hz } } }
            };

            const System::Math::Vector2 uvs[4] =
            {
                { 0.0f, 1.0f }, { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }
            };

            for (const auto& face : faces)
            {
                const u32 baseVertex = static_cast<u32>(mesh.Vertices.size());
                for (int i = 0; i < 4; ++i)
                {
                    Vertex3D v{};
                    v.Position = {
                        center.X + face.Corners[i].X,
                        center.Y + face.Corners[i].Y,
                        center.Z + face.Corners[i].Z
                    };
                    v.Normal = face.Normal;
                    v.TexCoord = uvs[i];
                    v.Color = color;
                    v.Joints = { boneIndex, 0, 0, 0 };
                    v.Weights = { 1.0f, 0.0f, 0.0f, 0.0f };
                    mesh.Vertices.push_back(v);
                }

                mesh.Indices.push_back(baseVertex + 0);
                mesh.Indices.push_back(baseVertex + 1);
                mesh.Indices.push_back(baseVertex + 2);
                mesh.Indices.push_back(baseVertex + 0);
                mesh.Indices.push_back(baseVertex + 2);
                mesh.Indices.push_back(baseVertex + 3);
            }
        }

        void FinalizeSingleSubMesh(MeshData& mesh, const std::string& name)
        {
            mesh.Name = name;
            SubMesh sub{};
            sub.IndexOffset = 0;
            sub.IndexCount = static_cast<u32>(mesh.Indices.size());
            sub.BaseColor = { 1.0f, 1.0f, 1.0f, 1.0f };
            sub.MaterialName = name + "_Mat";
            mesh.SubMeshes.clear();
            mesh.SubMeshes.push_back(sub);
        }
    } // namespace

    MeshData PrimitiveMeshGenerator::CreateCube(f32 size)
    {
        MeshData mesh{};
        const f32 h = size * 0.5f;
        AppendBox(mesh, { 0.0f, 0.0f, 0.0f }, { h, h, h }, { 1.0f, 1.0f, 1.0f, 1.0f });
        FinalizeSingleSubMesh(mesh, "Primitive:Cube");
        return mesh;
    }

    MeshData PrimitiveMeshGenerator::CreateSphere(f32 radius, u32 slices, u32 stacks)
    {
        MeshData mesh{};
        constexpr f32 kPi = std::numbers::pi_v<f32>;

        for (u32 stack = 0; stack <= stacks; ++stack)
        {
            const f32 v = static_cast<f32>(stack) / static_cast<f32>(stacks);
            const f32 phi = v * kPi;
            const f32 sinPhi = std::sin(phi);
            const f32 cosPhi = std::cos(phi);

            for (u32 slice = 0; slice <= slices; ++slice)
            {
                const f32 u = static_cast<f32>(slice) / static_cast<f32>(slices);
                const f32 theta = u * 2.0f * kPi;
                const f32 sinTheta = std::sin(theta);
                const f32 cosTheta = std::cos(theta);

                const f32 nx = sinPhi * cosTheta;
                const f32 ny = cosPhi;
                const f32 nz = sinPhi * sinTheta;

                Vertex3D vert{};
                vert.Position = { nx * radius, ny * radius, nz * radius };
                vert.Normal = { nx, ny, nz };
                vert.TexCoord = { u, v };
                mesh.Vertices.push_back(vert);
            }
        }

        const u32 stride = slices + 1;
        for (u32 stack = 0; stack < stacks; ++stack)
        {
            for (u32 slice = 0; slice < slices; ++slice)
            {
                const u32 i0 = stack * stride + slice;
                const u32 i1 = i0 + 1;
                const u32 i2 = (stack + 1) * stride + slice;
                const u32 i3 = i2 + 1;

                mesh.Indices.push_back(i0);
                mesh.Indices.push_back(i1);
                mesh.Indices.push_back(i2);

                mesh.Indices.push_back(i1);
                mesh.Indices.push_back(i3);
                mesh.Indices.push_back(i2);
            }
        }

        FinalizeSingleSubMesh(mesh, "Primitive:Sphere");
        return mesh;
    }

    MeshData PrimitiveMeshGenerator::CreateCapsule(f32 radius, f32 cylinderHeight, u32 slices, u32 hemisphereRings)
    {
        MeshData mesh{};
        constexpr f32 kPi = std::numbers::pi_v<f32>;
        constexpr f32 kHalfPi = kPi * 0.5f;

        const f32 halfCyl = cylinderHeight * 0.5f;
        const f32 yOffset = radius + halfCyl; // Grounded at Y = 0

        auto pushRing = [&](f32 y, f32 ringRadius, f32 ny, f32 radialScale, f32 vCoord)
        {
            for (u32 slice = 0; slice <= slices; ++slice)
            {
                const f32 u = static_cast<f32>(slice) / static_cast<f32>(slices);
                const f32 theta = u * 2.0f * kPi;
                const f32 cosT = std::cos(theta);
                const f32 sinT = std::sin(theta);

                Vertex3D vert{};
                vert.Position = { cosT * ringRadius, y + yOffset, sinT * ringRadius };
                vert.Normal = { cosT * radialScale, ny, sinT * radialScale };
                vert.TexCoord = { u, vCoord };
                mesh.Vertices.push_back(vert);
            }
        };

        u32 totalRings = 0;

        // Top hemisphere (pole -> equator)
        for (u32 r = 0; r <= hemisphereRings; ++r)
        {
            const f32 t = static_cast<f32>(r) / static_cast<f32>(hemisphereRings);
            const f32 phi = t * kHalfPi;
            const f32 sinPhi = std::sin(phi);
            const f32 cosPhi = std::cos(phi);
            pushRing(halfCyl + radius * cosPhi, radius * sinPhi, cosPhi, sinPhi, t * 0.35f);
            ++totalRings;
        }

        // Bottom hemisphere (equator -> pole)
        for (u32 r = 0; r <= hemisphereRings; ++r)
        {
            const f32 t = static_cast<f32>(r) / static_cast<f32>(hemisphereRings);
            const f32 phi = kHalfPi + t * kHalfPi;
            const f32 sinPhi = std::sin(phi);
            const f32 cosPhi = std::cos(phi);
            pushRing(-halfCyl + radius * cosPhi, radius * sinPhi, cosPhi, sinPhi, 0.65f + t * 0.35f);
            ++totalRings;
        }

        const u32 stride = slices + 1;
        for (u32 ring = 0; ring + 1 < totalRings; ++ring)
        {
            for (u32 slice = 0; slice < slices; ++slice)
            {
                const u32 i0 = ring * stride + slice;
                const u32 i1 = i0 + 1;
                const u32 i2 = (ring + 1) * stride + slice;
                const u32 i3 = i2 + 1;

                mesh.Indices.push_back(i0);
                mesh.Indices.push_back(i1);
                mesh.Indices.push_back(i2);

                mesh.Indices.push_back(i1);
                mesh.Indices.push_back(i3);
                mesh.Indices.push_back(i2);
            }
        }

        FinalizeSingleSubMesh(mesh, "Primitive:Capsule");
        return mesh;
    }

    MeshData PrimitiveMeshGenerator::CreatePlane(f32 width, f32 depth, u32 subdivisions)
    {
        MeshData mesh{};
        const u32 segs = (subdivisions > 0) ? subdivisions : 1;
        const f32 halfW = width * 0.5f;
        const f32 halfD = depth * 0.5f;

        for (u32 z = 0; z <= segs; ++z)
        {
            const f32 vz = static_cast<f32>(z) / static_cast<f32>(segs);
            const f32 posZ = -halfD + vz * depth;
            for (u32 x = 0; x <= segs; ++x)
            {
                const f32 ux = static_cast<f32>(x) / static_cast<f32>(segs);
                const f32 posX = -halfW + ux * width;

                Vertex3D vert{};
                vert.Position = { posX, 0.0f, posZ };
                vert.Normal = { 0.0f, 1.0f, 0.0f };
                vert.TexCoord = { ux, vz };
                mesh.Vertices.push_back(vert);
            }
        }

        const u32 stride = segs + 1;
        for (u32 z = 0; z < segs; ++z)
        {
            for (u32 x = 0; x < segs; ++x)
            {
                const u32 i0 = z * stride + x;
                const u32 i1 = (z + 1) * stride + x;
                const u32 i2 = (z + 1) * stride + x + 1;
                const u32 i3 = z * stride + x + 1;

                mesh.Indices.push_back(i0);
                mesh.Indices.push_back(i1);
                mesh.Indices.push_back(i2);

                mesh.Indices.push_back(i0);
                mesh.Indices.push_back(i2);
                mesh.Indices.push_back(i3);
            }
        }

        FinalizeSingleSubMesh(mesh, "Primitive:Plane");
        return mesh;
    }

    MeshData PrimitiveMeshGenerator::CreateHumanoidBlock()
    {
        using namespace Animation::HumanoidBoneIndex;

        MeshData mesh{};

        // Grounded at Y = 0, facing +Z, approx 1.80m tall, bound to 9-bone procedural skeleton
        const System::Math::Vector4 torsoColor{ 0.24f, 0.52f, 0.86f, 1.0f };
        const System::Math::Vector4 limbColor{ 0.30f, 0.34f, 0.42f, 1.0f };
        const System::Math::Vector4 headColor{ 0.90f, 0.85f, 0.78f, 1.0f };
        const System::Math::Vector4 visorColor{ 0.12f, 0.88f, 0.96f, 1.0f };
        const System::Math::Vector4 hiltColor{ 0.25f, 0.22f, 0.20f, 1.0f };
        const System::Math::Vector4 guardColor{ 0.88f, 0.72f, 0.26f, 1.0f };
        const System::Math::Vector4 bladeColor{ 0.82f, 0.88f, 0.95f, 1.0f };

        // Legs bound to LeftLeg / RightLeg
        AppendBox(mesh, { -0.14f, 0.40f, 0.00f }, { 0.10f, 0.40f, 0.11f }, limbColor, static_cast<u32>(kLeftLeg));
        AppendBox(mesh, {  0.14f, 0.40f, 0.00f }, { 0.10f, 0.40f, 0.11f }, limbColor, static_cast<u32>(kRightLeg));

        // Pelvis & Torso
        AppendBox(mesh, { 0.00f, 0.88f, 0.00f }, { 0.24f, 0.10f, 0.14f }, limbColor, static_cast<u32>(kPelvis));
        AppendBox(mesh, { 0.00f, 1.24f, 0.00f }, { 0.26f, 0.26f, 0.16f }, torsoColor, static_cast<u32>(kSpine));

        // Left & Right Arms
        AppendBox(mesh, { -0.36f, 1.16f, 0.00f }, { 0.09f, 0.28f, 0.10f }, limbColor, static_cast<u32>(kLeftArm));
        AppendBox(mesh, {  0.36f, 1.16f, 0.00f }, { 0.09f, 0.28f, 0.10f }, limbColor, static_cast<u32>(kRightArm));

        // RightHand + Sword (bound to RightHand so sword swings accurately with hand & HitBox!)
        AppendBox(mesh, { 0.38f, 0.96f, 0.06f }, { 0.07f, 0.07f, 0.08f }, headColor, static_cast<u32>(kRightHand));
        AppendBox(mesh, { 0.38f, 0.96f, 0.16f }, { 0.03f, 0.03f, 0.12f }, hiltColor, static_cast<u32>(kRightHand));
        AppendBox(mesh, { 0.38f, 0.96f, 0.28f }, { 0.11f, 0.035f, 0.025f }, guardColor, static_cast<u32>(kRightHand));
        AppendBox(mesh, { 0.38f, 0.96f, 0.72f }, { 0.022f, 0.055f, 0.42f }, bladeColor, static_cast<u32>(kRightHand));

        // Head & Forward Visor (+Z indicator)
        AppendBox(mesh, { 0.00f, 1.66f, 0.00f }, { 0.15f, 0.15f, 0.15f }, headColor, static_cast<u32>(kHead));
        AppendBox(mesh, { 0.00f, 1.68f, 0.15f }, { 0.12f, 0.045f, 0.025f }, visorColor, static_cast<u32>(kHead));

        mesh.Skeleton = Animation::ProceduralAnimationLibrary::CreateHumanoidSkeleton();
        mesh.Animations = Animation::ProceduralAnimationLibrary::CreateDefaultHumanoidClips();

        FinalizeSingleSubMesh(mesh, "Primitive:Humanoid");
        return mesh;
    }

    MeshData PrimitiveMeshGenerator::CreateEnemyHumanoidBlock()
    {
        using namespace Animation::HumanoidBoneIndex;

        MeshData mesh{};

        // Distinct crimson/obsidian armored enemy with glowing red visor, twin horns, and heavy dark greatsword
        const System::Math::Vector4 armorColor{ 0.58f, 0.14f, 0.16f, 1.0f };
        const System::Math::Vector4 darkLimbColor{ 0.18f, 0.17f, 0.20f, 1.0f };
        const System::Math::Vector4 helmetColor{ 0.22f, 0.18f, 0.22f, 1.0f };
        const System::Math::Vector4 visorRed{ 1.00f, 0.12f, 0.12f, 1.0f };
        const System::Math::Vector4 hornColor{ 0.88f, 0.82f, 0.70f, 1.0f };
        const System::Math::Vector4 bladeColor{ 0.25f, 0.22f, 0.28f, 1.0f };
        const System::Math::Vector4 edgeCrimson{ 0.95f, 0.20f, 0.20f, 1.0f };

        // Legs
        AppendBox(mesh, { -0.15f, 0.40f, 0.00f }, { 0.11f, 0.40f, 0.12f }, darkLimbColor, static_cast<u32>(kLeftLeg));
        AppendBox(mesh, {  0.15f, 0.40f, 0.00f }, { 0.11f, 0.40f, 0.12f }, darkLimbColor, static_cast<u32>(kRightLeg));

        // Pelvis & Armored Torso + Shoulder Pauldrons
        AppendBox(mesh, {  0.00f, 0.88f, 0.00f }, { 0.26f, 0.11f, 0.15f }, darkLimbColor, static_cast<u32>(kPelvis));
        AppendBox(mesh, {  0.00f, 1.25f, 0.00f }, { 0.30f, 0.28f, 0.18f }, armorColor, static_cast<u32>(kSpine));
        AppendBox(mesh, { -0.34f, 1.44f, 0.00f }, { 0.13f, 0.09f, 0.14f }, armorColor, static_cast<u32>(kLeftArm));
        AppendBox(mesh, {  0.34f, 1.44f, 0.00f }, { 0.13f, 0.09f, 0.14f }, armorColor, static_cast<u32>(kRightArm));

        // Arms
        AppendBox(mesh, { -0.38f, 1.15f, 0.00f }, { 0.10f, 0.28f, 0.10f }, darkLimbColor, static_cast<u32>(kLeftArm));
        AppendBox(mesh, {  0.38f, 1.15f, 0.00f }, { 0.10f, 0.28f, 0.10f }, darkLimbColor, static_cast<u32>(kRightArm));

        // RightHand + Heavy Cleaver Greatsword
        AppendBox(mesh, { 0.38f, 0.96f, 0.06f }, { 0.08f, 0.08f, 0.08f }, darkLimbColor, static_cast<u32>(kRightHand));
        AppendBox(mesh, { 0.38f, 0.96f, 0.22f }, { 0.035f, 0.035f, 0.14f }, darkLimbColor, static_cast<u32>(kRightHand));
        AppendBox(mesh, { 0.38f, 0.96f, 0.78f }, { 0.035f, 0.085f, 0.46f }, bladeColor, static_cast<u32>(kRightHand));
        AppendBox(mesh, { 0.38f, 1.04f, 0.78f }, { 0.020f, 0.018f, 0.45f }, edgeCrimson, static_cast<u32>(kRightHand));

        // Helmet, Red Visor, and Twin Horns
        AppendBox(mesh, {  0.00f, 1.67f, 0.00f }, { 0.16f, 0.16f, 0.16f }, helmetColor, static_cast<u32>(kHead));
        AppendBox(mesh, {  0.00f, 1.68f, 0.16f }, { 0.13f, 0.045f, 0.025f }, visorRed, static_cast<u32>(kHead));
        AppendBox(mesh, { -0.14f, 1.88f, 0.04f }, { 0.035f, 0.12f, 0.035f }, hornColor, static_cast<u32>(kHead));
        AppendBox(mesh, {  0.14f, 1.88f, 0.04f }, { 0.035f, 0.12f, 0.035f }, hornColor, static_cast<u32>(kHead));

        mesh.Skeleton = Animation::ProceduralAnimationLibrary::CreateHumanoidSkeleton();
        mesh.Animations = Animation::ProceduralAnimationLibrary::CreateDefaultHumanoidClips();

        FinalizeSingleSubMesh(mesh, "Primitive:EnemyHumanoid");
        return mesh;
    }

    namespace
    {
        void AppendRotatedBox(
            MeshData& mesh,
            const System::Math::Vector3& center,
            const System::Math::Vector3& halfExtents,
            const System::Math::Vector3& rotEulerRad,
            const System::Math::Vector4& color)
        {
            const std::size_t startVert = mesh.Vertices.size();
            AppendBox(mesh, { 0.0f, 0.0f, 0.0f }, halfExtents, color, 0u);
            const DirectX::XMMATRIX rot = DirectX::XMMatrixRotationRollPitchYaw(rotEulerRad.X, rotEulerRad.Y, rotEulerRad.Z);
            for (std::size_t i = startVert; i < mesh.Vertices.size(); ++i)
            {
                auto& v = mesh.Vertices[i];
                const DirectX::XMVECTOR p = DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(v.Position.X, v.Position.Y, v.Position.Z, 0.0f), rot);
                const DirectX::XMVECTOR n = DirectX::XMVector3Normalize(DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(v.Normal.X, v.Normal.Y, v.Normal.Z, 0.0f), rot));
                const auto rp = System::Math::Vector3::FromXMVector(p);
                v.Position = { rp.X + center.X, rp.Y + center.Y, rp.Z + center.Z };
                v.Normal = System::Math::Vector3::FromXMVector(n);
            }
        }
    } // namespace

    MeshData PrimitiveMeshGenerator::CreateConcreteBarricade()
    {
        MeshData mesh{};
        // Ruined cyber-industrial Jersey concrete defense barricade (3.2m W x 1.35m H x 1.05m D)
        const System::Math::Vector4 concreteDark{ 0.30f, 0.30f, 0.31f, 1.0f };
        const System::Math::Vector4 concreteMid{ 0.39f, 0.38f, 0.37f, 1.0f };
        const System::Math::Vector4 concreteLight{ 0.46f, 0.44f, 0.42f, 1.0f };
        const System::Math::Vector4 rustedSteel{ 0.20f, 0.16f, 0.15f, 1.0f };
        const System::Math::Vector4 hazardAmber{ 0.62f, 0.42f, 0.12f, 1.0f };

        // Wide heavy splayed base plinth
        AppendBox(mesh, { 0.0f, 0.16f, 0.0f }, { 1.62f, 0.16f, 0.54f }, concreteDark);
        // Sloped mid-body concrete step
        AppendBox(mesh, { 0.0f, 0.48f, 0.0f }, { 1.54f, 0.18f, 0.41f }, concreteMid);
        // Upper tactical chest-high concrete wall
        AppendBox(mesh, { 0.0f, 0.94f, 0.0f }, { 1.48f, 0.30f, 0.27f }, concreteLight);
        // Chipped top cap (asymmetric damaged look)
        AppendBox(mesh, { -0.35f, 1.28f, 0.0f }, { 0.95f, 0.06f, 0.24f }, concreteMid);
        AppendBox(mesh, {  0.88f, 1.25f, 0.02f }, { 0.42f, 0.04f, 0.20f }, concreteDark);

        // Heavy rusted steel reinforcement end-caps & vertical ribs
        AppendBox(mesh, { -1.52f, 0.64f, 0.0f }, { 0.10f, 0.62f, 0.36f }, rustedSteel);
        AppendBox(mesh, {  1.52f, 0.64f, 0.0f }, { 0.10f, 0.62f, 0.36f }, rustedSteel);
        AppendBox(mesh, { -0.52f, 0.68f, 0.0f }, { 0.06f, 0.56f, 0.32f }, rustedSteel);
        AppendBox(mesh, {  0.52f, 0.68f, 0.0f }, { 0.06f, 0.56f, 0.32f }, rustedSteel);

        // Weathered industrial hazard stripe bands along front & back upper face
        for (int i = -2; i <= 2; ++i)
        {
            const f32 x = static_cast<f32>(i) * 0.48f;
            AppendBox(mesh, { x, 1.06f, -0.28f }, { 0.15f, 0.045f, 0.015f }, (i % 2 == 0) ? hazardAmber : rustedSteel);
            AppendBox(mesh, { x, 1.06f,  0.28f }, { 0.15f, 0.045f, 0.015f }, (i % 2 == 0) ? hazardAmber : rustedSteel);
        }

        // Protruding damaged rebar stubs on chipped right corner
        AppendRotatedBox(mesh, { 1.18f, 1.38f, -0.05f }, { 0.025f, 0.20f, 0.025f }, { 0.18f, 0.0f, -0.24f }, rustedSteel);
        AppendRotatedBox(mesh, { 1.30f, 1.33f,  0.07f }, { 0.022f, 0.15f, 0.022f }, { -0.14f, 0.0f, -0.35f }, rustedSteel);

        FinalizeSingleSubMesh(mesh, "Primitive:ConcreteBarricade");
        return mesh;
    }

    MeshData PrimitiveMeshGenerator::CreateRuinedPillar()
    {
        MeshData mesh{};
        // Broken industrial rooftop support monolith (1.7m W x 3.35m H x 1.7m D)
        const System::Math::Vector4 concreteDark{ 0.27f, 0.28f, 0.30f, 1.0f };
        const System::Math::Vector4 concreteMid{ 0.37f, 0.36f, 0.35f, 1.0f };
        const System::Math::Vector4 concreteLight{ 0.44f, 0.42f, 0.40f, 1.0f };
        const System::Math::Vector4 rustedSteel{ 0.19f, 0.15f, 0.14f, 1.0f };
        const System::Math::Vector4 cyberTrim{ 0.14f, 0.36f, 0.46f, 1.0f };

        // Stepped heavy foundation plinth
        AppendBox(mesh, { 0.0f, 0.20f, 0.0f }, { 0.92f, 0.20f, 0.92f }, concreteDark);
        AppendBox(mesh, { 0.0f, 0.48f, 0.0f }, { 0.78f, 0.10f, 0.78f }, concreteMid);

        // Main reinforced concrete column core
        AppendBox(mesh, { 0.0f, 1.62f, 0.0f }, { 0.62f, 1.12f, 0.62f }, concreteLight);

        // 4 corner rusted steel girder buttresses
        AppendBox(mesh, { -0.60f, 1.48f, -0.60f }, { 0.11f, 1.06f, 0.11f }, rustedSteel);
        AppendBox(mesh, {  0.60f, 1.48f, -0.60f }, { 0.11f, 1.06f, 0.11f }, rustedSteel);
        AppendBox(mesh, { -0.60f, 1.48f,  0.60f }, { 0.11f, 1.06f, 0.11f }, rustedSteel);
        AppendBox(mesh, {  0.60f, 1.48f,  0.60f }, { 0.11f, 1.06f, 0.11f }, rustedSteel);

        // Mid-height structural steel collar + subtle cyber-steel recessed accent band
        AppendBox(mesh, { 0.0f, 1.45f, 0.0f }, { 0.70f, 0.12f, 0.70f }, rustedSteel);
        AppendBox(mesh, { 0.0f, 1.45f, 0.0f }, { 0.72f, 0.035f, 0.72f }, cyberTrim);

        // Jagged fractured ruined upper chunks (stepped broken top)
        AppendBox(mesh, { -0.22f, 2.86f, -0.18f }, { 0.36f, 0.28f, 0.38f }, concreteMid);
        AppendBox(mesh, {  0.24f, 2.74f,  0.20f }, { 0.32f, 0.18f, 0.34f }, concreteDark);
        AppendBox(mesh, { -0.26f, 3.12f, -0.22f }, { 0.22f, 0.14f, 0.22f }, concreteDark);

        // Protruding bent steel rebar / I-beam stubs
        AppendRotatedBox(mesh, {  0.26f, 3.16f,  0.18f }, { 0.045f, 0.34f, 0.045f }, {  0.15f, 0.2f, -0.22f }, rustedSteel);
        AppendRotatedBox(mesh, { -0.18f, 3.42f, -0.22f }, { 0.032f, 0.28f, 0.032f }, { -0.18f, 0.1f,  0.16f }, rustedSteel);
        AppendRotatedBox(mesh, {  0.04f, 3.05f, -0.30f }, { 0.030f, 0.26f, 0.030f }, { -0.26f, 0.0f,  0.12f }, rustedSteel);

        // Fallen rubble debris around base plinth
        AppendRotatedBox(mesh, { -0.96f, 0.16f,  0.42f }, { 0.26f, 0.16f, 0.22f }, { 0.10f, 0.45f, 0.08f }, concreteDark);
        AppendRotatedBox(mesh, {  0.88f, 0.14f, -0.58f }, { 0.22f, 0.13f, 0.28f }, { -0.08f, -0.35f, 0.12f }, concreteMid);

        FinalizeSingleSubMesh(mesh, "Primitive:RuinedPillar");
        return mesh;
    }

    MeshData PrimitiveMeshGenerator::CreateRubbleBlock()
    {
        MeshData mesh{};
        // Fallen skyscraper concrete debris & exposed steel girder cluster (2.4m W x 1.3m H x 1.9m D)
        const System::Math::Vector4 concreteDark{ 0.28f, 0.28f, 0.29f, 1.0f };
        const System::Math::Vector4 concreteMid{ 0.37f, 0.36f, 0.34f, 1.0f };
        const System::Math::Vector4 concreteLight{ 0.45f, 0.43f, 0.40f, 1.0f };
        const System::Math::Vector4 rustedSteel{ 0.22f, 0.15f, 0.13f, 1.0f };

        // Base heavy broken masonry blocks
        AppendRotatedBox(mesh, { -0.25f, 0.32f,  0.10f }, { 0.85f, 0.32f, 0.65f }, { 0.04f,  0.18f, -0.05f }, concreteDark);
        AppendRotatedBox(mesh, {  0.48f, 0.26f, -0.22f }, { 0.65f, 0.26f, 0.56f }, { -0.06f, -0.32f, 0.07f }, concreteMid);

        // Large tilted fractured building floor slab resting across the mound
        AppendRotatedBox(mesh, {  0.02f, 0.72f,  0.05f }, { 0.96f, 0.18f, 0.68f }, { 0.22f,  0.15f, -0.26f }, concreteLight);
        AppendRotatedBox(mesh, { -0.45f, 0.78f, -0.26f }, { 0.48f, 0.24f, 0.42f }, { -0.14f, 0.42f,  0.16f }, concreteMid);

        // Exposed rusted steel girder piercing through the rubble
        AppendRotatedBox(mesh, {  0.18f, 0.86f, -0.08f }, { 1.24f, 0.08f, 0.10f }, { 0.12f, -0.38f,  0.28f }, rustedSteel);
        AppendRotatedBox(mesh, { -0.12f, 0.96f,  0.22f }, { 0.06f, 0.32f, 0.06f }, { 0.25f,  0.10f, -0.32f }, rustedSteel);

        // Smaller scattered chunks around the skirt
        AppendRotatedBox(mesh, { -0.96f, 0.16f, -0.48f }, { 0.30f, 0.16f, 0.24f }, { 0.08f,  0.55f,  0.10f }, concreteMid);
        AppendRotatedBox(mesh, {  0.94f, 0.14f,  0.48f }, { 0.28f, 0.14f, 0.26f }, { -0.10f, -0.48f, 0.08f }, concreteDark);
        AppendRotatedBox(mesh, {  0.10f, 0.14f,  0.84f }, { 0.34f, 0.14f, 0.22f }, { 0.12f,  0.22f, -0.06f }, concreteLight);

        FinalizeSingleSubMesh(mesh, "Primitive:RubbleBlock");
        return mesh;
    }

    MeshData PrimitiveMeshGenerator::CreateBrokenConduitPylon()
    {
        MeshData mesh{};
        // Snapped, leaning ruined cyber-city power conduit pylon (~4.1m tall)
        const System::Math::Vector4 darkSteel{ 0.16f, 0.18f, 0.21f, 1.0f };
        const System::Math::Vector4 rustedIron{ 0.24f, 0.16f, 0.14f, 1.0f };
        const System::Math::Vector4 concreteBase{ 0.32f, 0.31f, 0.30f, 1.0f };
        const System::Math::Vector4 cyanCore{ 0.24f, 0.88f, 1.00f, 1.0f };
        const System::Math::Vector4 amberWarning{ 0.86f, 0.48f, 0.12f, 1.0f };

        // Cracked concrete anchor base + steel flange
        AppendBox(mesh, { 0.0f, 0.18f, 0.0f }, { 0.72f, 0.18f, 0.72f }, concreteBase);
        AppendBox(mesh, { 0.0f, 0.42f, 0.0f }, { 0.46f, 0.08f, 0.46f }, darkSteel);

        // Lower intact mast leaning slightly
        AppendRotatedBox(mesh, { 0.05f, 1.32f, 0.0f }, { 0.18f, 0.92f, 0.18f }, { 0.04f, 0.0f, -0.07f }, darkSteel);
        // Side armor rib fins
        AppendRotatedBox(mesh, { -0.18f, 1.25f, 0.0f }, { 0.05f, 0.72f, 0.26f }, { 0.04f, 0.0f, -0.07f }, rustedIron);
        AppendRotatedBox(mesh, {  0.28f, 1.25f, 0.0f }, { 0.05f, 0.72f, 0.26f }, { 0.04f, 0.0f, -0.07f }, rustedIron);

        // Damaged power junction box with glowing short-circuit core strips
        AppendRotatedBox(mesh, { 0.14f, 2.28f, 0.0f }, { 0.32f, 0.34f, 0.32f }, { 0.08f, 0.12f, -0.16f }, darkSteel);
        AppendRotatedBox(mesh, { 0.14f, 2.28f, -0.33f }, { 0.20f, 0.08f, 0.03f }, { 0.08f, 0.12f, -0.16f }, cyanCore);
        AppendRotatedBox(mesh, { 0.14f, 2.28f,  0.33f }, { 0.20f, 0.08f, 0.03f }, { 0.08f, 0.12f, -0.16f }, cyanCore);
        AppendRotatedBox(mesh, { 0.16f, 2.58f,  0.00f }, { 0.28f, 0.05f, 0.28f }, { 0.08f, 0.12f, -0.16f }, amberWarning);

        // Snapped bent upper spire & dangling cross-arm
        AppendRotatedBox(mesh, { 0.42f, 3.25f, 0.06f }, { 0.12f, 0.78f, 0.12f }, { 0.12f, 0.0f, -0.34f }, rustedIron);
        AppendRotatedBox(mesh, { 0.78f, 3.56f, 0.10f }, { 0.68f, 0.06f, 0.08f }, { 0.10f, 0.18f, -0.52f }, darkSteel);

        // Hanging snapped power cables
        AppendRotatedBox(mesh, { 1.18f, 2.86f, 0.18f }, { 0.024f, 0.55f, 0.024f }, { 0.16f, 0.0f, 0.22f }, rustedIron);
        AppendRotatedBox(mesh, { -0.24f, 2.65f, -0.14f }, { 0.024f, 0.42f, 0.024f }, { -0.22f, 0.0f, -0.28f }, rustedIron);

        FinalizeSingleSubMesh(mesh, "Primitive:BrokenConduitPylon");
        return mesh;
    }

    MeshData PrimitiveMeshGenerator::CreateShatteredDebrisField()
    {
        MeshData mesh{};
        // Low walkable ground dressing: scattered fractured concrete slabs, pebbles & bent rebar (max height ~0.18m)
        const System::Math::Vector4 concreteDark{ 0.24f, 0.24f, 0.26f, 1.0f };
        const System::Math::Vector4 concreteMid{ 0.34f, 0.33f, 0.32f, 1.0f };
        const System::Math::Vector4 concreteDust{ 0.43f, 0.40f, 0.37f, 1.0f };
        const System::Math::Vector4 rustedSteel{ 0.22f, 0.14f, 0.12f, 1.0f };

        AppendRotatedBox(mesh, { -0.85f, 0.055f, -0.42f }, { 0.42f, 0.055f, 0.30f }, {  0.06f,  0.35f, -0.05f }, concreteMid);
        AppendRotatedBox(mesh, {  0.62f, 0.070f,  0.35f }, { 0.36f, 0.070f, 0.28f }, { -0.08f, -0.52f,  0.06f }, concreteDark);
        AppendRotatedBox(mesh, { -0.12f, 0.045f,  0.78f }, { 0.48f, 0.045f, 0.24f }, {  0.04f,  0.18f,  0.04f }, concreteDust);
        AppendRotatedBox(mesh, {  0.96f, 0.050f, -0.68f }, { 0.28f, 0.050f, 0.22f }, { -0.05f,  0.85f, -0.07f }, concreteMid);
        AppendRotatedBox(mesh, { -1.15f, 0.040f,  0.54f }, { 0.22f, 0.040f, 0.18f }, {  0.08f, -0.25f,  0.05f }, concreteDark);
        AppendRotatedBox(mesh, {  0.18f, 0.065f, -0.22f }, { 0.30f, 0.065f, 0.24f }, {  0.10f,  0.62f, -0.08f }, concreteDark);

        // Exposed low bent rusted steel girder / pipe lying flat on concrete
        AppendRotatedBox(mesh, { -0.28f, 0.050f, -0.05f }, { 0.92f, 0.032f, 0.045f }, { 0.03f,  0.48f,  0.04f }, rustedSteel);
        AppendRotatedBox(mesh, {  0.48f, 0.040f,  0.12f }, { 0.65f, 0.025f, 0.028f }, { -0.02f, -0.62f,  0.03f }, rustedSteel);

        FinalizeSingleSubMesh(mesh, "Primitive:ShatteredDebrisField");
        return mesh;
    }
} // namespace Engine::Rendering
