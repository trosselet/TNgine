#include "Image.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <Core/Utils/Utils.hpp>
#include <Render/Assets/AssetFile.h>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO          // files come through the VFS
#define STBI_FAILURE_USERMSG
#include <stb_image.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

using namespace TNgine;

namespace
{
	float SrgbToLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
	float LinearToSrgb(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f; }

	const std::array<float, 256>& SrgbTable()
	{
		static const std::array<float, 256> table = []
		{
			std::array<float, 256> t{};
			for (int i = 0; i < 256; ++i) t[i] = SrgbToLinear(i / 255.0f);
			return t;
		}();
		return table;
	}

	uint8 ToByte(float v) { return static_cast<uint8>(std::clamp(v * 255.0f + 0.5f, 0.0f, 255.0f)); }
}

Image Image::Solid(uint32 width, uint32 height, uint8 r, uint8 g, uint8 b, uint8 a)
{
	Image image;
	image.Width = width;
	image.Height = height;
	image.Pixels.resize(size_t(width) * height * 4);
	for (size_t i = 0; i < image.Pixels.size(); i += 4)
	{
		image.Pixels[i + 0] = r;
		image.Pixels[i + 1] = g;
		image.Pixels[i + 2] = b;
		image.Pixels[i + 3] = a;
	}
	return image;
}

bool ImageLoader::Decode(const void* data, size_t size, Image& out, std::string* error)
{
	out = {};
	if (!data || size == 0 || size > size_t(INT32_MAX))
	{
		if (error) *error = "empty image data";
		return false;
	}

	int width = 0, height = 0, channels = 0;
	stbi_uc* pixels = stbi_load_from_memory(static_cast<const stbi_uc*>(data), static_cast<int>(size), &width, &height, &channels, 4);
	if (!pixels)
	{
		if (error) *error = stbi_failure_reason() ? stbi_failure_reason() : "unknown image format";
		return false;
	}

	out.Width = static_cast<uint32>(width);
	out.Height = static_cast<uint32>(height);
	out.Pixels.assign(pixels, pixels + size_t(width) * height * 4);
	stbi_image_free(pixels);
	return true;
}

bool ImageLoader::Load(const std::string& path, Image& out, std::string* error)
{
	std::vector<byte> bytes;
	if (!ReadAssetFile(path, bytes))
	{
		if (error) *error = "cannot read '" + path + "'";
		return false;
	}
	if (!Decode(bytes.data(), bytes.size(), out, error))
	{
		if (error) *error = "'" + path + "': " + *error;
		return false;
	}
	return true;
}

bool ImageLoader::DecodeFloat(const void* data, size_t size, FloatImage& out, std::string* error)
{
	out = {};
	if (!data || size == 0 || size > size_t(INT32_MAX))
	{
		if (error) *error = "empty image data";
		return false;
	}
	if (!stbi_is_hdr_from_memory(static_cast<const stbi_uc*>(data), static_cast<int>(size)))
	{
		Image image;
		if (!Decode(data, size, image, error)) return false;
		out.Width = image.Width;
		out.Height = image.Height;
		out.Pixels.resize(image.Pixels.size());
		for (size_t i = 0; i < image.Pixels.size(); ++i) out.Pixels[i] = i % 4 == 3 ? image.Pixels[i] / 255.0f : SrgbTable()[image.Pixels[i]];
		return true;
	}
	int width = 0, height = 0, channels = 0;
	float* pixels = stbi_loadf_from_memory(static_cast<const stbi_uc*>(data), static_cast<int>(size), &width, &height, &channels, 4);
	if (!pixels)
	{
		if (error) *error = stbi_failure_reason() ? stbi_failure_reason() : "unknown image format";
		return false;
	}
	out.Width = static_cast<uint32>(width);
	out.Height = static_cast<uint32>(height);
	out.Pixels.assign(pixels, pixels + size_t(width) * height * 4);
	stbi_image_free(pixels);
	return true;
}

bool ImageLoader::LoadFloat(const std::string& path, FloatImage& out, std::string* error)
{
	std::vector<byte> bytes;
	if (!ReadAssetFile(path, bytes))
	{
		if (error) *error = "cannot read '" + path + "'";
		return false;
	}
	if (!DecodeFloat(bytes.data(), bytes.size(), out, error))
	{
		if (error) *error = "'" + path + "': " + *error;
		return false;
	}
	return true;
}

uint32 ImageLoader::MipCount(uint32 width, uint32 height)
{
	uint32 count = 1;
	for (uint32 size = std::max(width, height); size > 1; size >>= 1) ++count;
	return count;
}

Image ImageLoader::Downsample(const Image& image, bool srgb)
{
	Image result;
	if (!image.IsValid())
	{
		return result;
	}

	result.Width = std::max(1u, image.Width / 2);
	result.Height = std::max(1u, image.Height / 2);
	result.Pixels.resize(size_t(result.Width) * result.Height * 4);
	const auto& table = SrgbTable();

	for (uint32 y = 0; y < result.Height; ++y)
	{
		// Source rows/columns covered by this texel (odd sizes: the last one also takes the extra).
		const uint32 y0 = std::min(y * 2, image.Height - 1);
		const uint32 y1 = std::min(y * 2 + 1, image.Height - 1);
		for (uint32 x = 0; x < result.Width; ++x)
		{
			const uint32 x0 = std::min(x * 2, image.Width - 1);
			const uint32 x1 = std::min(x * 2 + 1, image.Width - 1);
			const uint8* samples[4] = {
				&image.Pixels[(size_t(y0) * image.Width + x0) * 4], &image.Pixels[(size_t(y0) * image.Width + x1) * 4],
				&image.Pixels[(size_t(y1) * image.Width + x0) * 4], &image.Pixels[(size_t(y1) * image.Width + x1) * 4] };

			uint8* dst = &result.Pixels[(size_t(y) * result.Width + x) * 4];
			for (int c = 0; c < 4; ++c)
			{
				float sum = 0.0f;
				for (const uint8* s : samples)
				{
					sum += (srgb && c < 3) ? table[s[c]] : s[c] / 255.0f;   // alpha is always linear
				}
				const float average = sum * 0.25f;
				dst[c] = ToByte((srgb && c < 3) ? LinearToSrgb(average) : average);
			}
		}
	}
	return result;
}

Ref<RHITexture> ImageLoader::CreateTexture(RHIDevice& device, const Image& image, const TextureLoadOptions& options, const std::string& name)
{
	if (!image.IsValid())
	{
		return nullptr;
	}

	TextureDesc desc;
	desc.Width = image.Width;
	desc.Height = image.Height;
	desc.Format = options.SRGB ? RHIFormat::RGBA8_SRGB : RHIFormat::RGBA8_UNORM;
	desc.MipLevels = options.Mipmaps ? MipCount(image.Width, image.Height) : 1;
	desc.Usage = TextureUsage::Sampled;
	desc.InitialData = image.Pixels.data();
	desc.DebugName = name;

	Ref<RHITexture> texture = device.CreateTexture(desc);
	if (!texture)
	{
		return nullptr;
	}

	Image level = image;
	for (uint32 mip = 1; mip < desc.MipLevels; ++mip)
	{
		level = Downsample(level, options.SRGB);
		TextureRegion region;
		region.MipLevel = mip;
		device.UploadTexture(texture.get(), level.Pixels.data(), region);
	}
	return texture;
}

Ref<RHITexture> ImageLoader::LoadTexture(RHIDevice& device, const std::string& path, const TextureLoadOptions& options)
{
	Image image;
	std::string error;
	if (!Load(path, image, &error))
	{
		CLOG_ERROR("[Texture] {}", error);
		return nullptr;
	}
	return CreateTexture(device, image, options, path);
}
