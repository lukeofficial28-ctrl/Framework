#include "System/RHI/TextureLoader.h"
#include "System/Core/Logger.h"

#include <algorithm>
#include <cwctype>

namespace System::RHI
{
    bool TextureLoader::LoadFromFile(const std::filesystem::path& path, LoadedTextureImage& outImage)
    {
        std::wstring ext = path.extension().wstring();
        std::transform(ext.begin(), ext.end(), ext.begin(),
            [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });

        HRESULT hr = E_FAIL;
        if (ext == L".dds")
        {
            hr = DirectX::LoadFromDDSFile(path.c_str(), DirectX::DDS_FLAGS_NONE, &outImage.Metadata, outImage.Image);
        }
        else if (ext == L".tga")
        {
            hr = DirectX::LoadFromTGAFile(path.c_str(), &outImage.Metadata, outImage.Image);
        }
        else if (ext == L".hdr")
        {
            hr = DirectX::LoadFromHDRFile(path.c_str(), &outImage.Metadata, outImage.Image);
        }
        else
        {
            hr = DirectX::LoadFromWICFile(path.c_str(), DirectX::WIC_FLAGS_NONE, &outImage.Metadata, outImage.Image);
        }

        if (FAILED(hr))
        {
            ENGINE_LOG_ERROR("TextureLoader", "Failed to load texture via DirectXTex: " + path.string());
            return false;
        }

        return true;
    }
} // namespace System::RHI
