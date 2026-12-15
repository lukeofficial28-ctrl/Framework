#pragma once

#include <DirectXTex.h>
#include <filesystem>

namespace System::RHI
{
    struct LoadedTextureImage
    {
        DirectX::TexMetadata Metadata{};
        DirectX::ScratchImage Image{};

        [[nodiscard]] bool IsValid() const noexcept { return Image.GetImageCount() > 0; }
    };

    class TextureLoader final
    {
    public:
        static bool LoadFromFile(const std::filesystem::path& path, LoadedTextureImage& outImage);
    };
} // namespace System::RHI

