#include "textureloader_png.h"
#include "DirectXTex.h"
#include "d3dconvert.h"

namespace vkr::Render
{

	TextureLoader_PNG::TextureLoader_PNG()
		: TextureLoader(Type::PNG)
	{

	}

	bool TextureLoader_PNG::LoadTexture(TextureDesc& outTextureDesc, TextureData& outTextureData, const std::filesystem::path& filepath)
	{
		// WIC requires COM on the calling thread. Safe to call repeatedly (S_FALSE if already initialized).
		CoInitializeEx(nullptr, COINIT_MULTITHREADED);

		DirectX::TexMetadata metaData;
		DirectX::ScratchImage scratch;
		HRESULT hr = DirectX::LoadFromWICFile(filepath.c_str(), DirectX::WIC_FLAGS_IGNORE_SRGB, &metaData, scratch);
		if (FAILED(hr))
			return false;

		// Normalize to 8-bit RGBA so every PNG has a format the renderer supports
		if (metaData.format != DXGI_FORMAT_R8G8B8A8_UNORM)
		{
			DirectX::ScratchImage converted;
			hr = DirectX::Convert(scratch.GetImages(), scratch.GetImageCount(), scratch.GetMetadata(), DXGI_FORMAT_R8G8B8A8_UNORM, DirectX::TEX_FILTER_DEFAULT, DirectX::TEX_THRESHOLD_DEFAULT, converted);
			if (FAILED(hr))
				return false;
			scratch = std::move(converted);
			metaData = scratch.GetMetadata();
		}

		const DirectX::Image& image = *scratch.GetImage(0, 0, 0);
		outTextureDesc.m_Dimension = ResourceDimension::Texture2D;
		outTextureDesc.m_Size = Vector3u(uint32_t(image.width), uint32_t(image.height), 1);
		outTextureDesc.m_ArraySize = 1;
		outTextureDesc.m_MipLevels = 1;
		outTextureDesc.m_Format = D3DConvertFormat(image.format);
		outTextureDesc.m_Writable = false;

		TextureData::Subresource sub;
		sub.m_RowPitch = image.rowPitch;
		sub.m_SlicePitch = image.slicePitch;
		sub.m_Data.resize(image.slicePitch);
		memcpy(sub.m_Data.data(), image.pixels, image.slicePitch);
		outTextureData.m_Subresources.push_back(std::move(sub));
		return true;
	}
}