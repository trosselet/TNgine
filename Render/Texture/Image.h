#ifndef IMAGE_H__INCLUDED
#define IMAGE_H__INCLUDED

#include <string>
#include <vector>

#include <RHI/RHI.h>

namespace TNgine
{
	// 8-bit RGBA pixels on the CPU, rows top to bottom.
	struct Image
	{
		uint32 Width = 0;
		uint32 Height = 0;
		std::vector<uint8> Pixels;   // Width * Height * 4

		bool IsValid() const { return Width > 0 && Height > 0 && Pixels.size() == size_t(Width) * Height * 4; }

		// Solid colour image (placeholders, tests).
		static Image Solid(uint32 width, uint32 height, uint8 r, uint8 g, uint8 b, uint8 a = 255);
	};

	// Linear RGBA floats (HDR pictures, colour tables), rows top to bottom.
	struct FloatImage
	{
		uint32 Width = 0;
		uint32 Height = 0;
		std::vector<float> Pixels;   // Width * Height * 4

		bool IsValid() const { return Width > 0 && Height > 0 && Pixels.size() == size_t(Width) * Height * 4; }
	};

	struct TextureLoadOptions
	{
		bool SRGB = true;        // colour data (albedo); false for data maps (normals, roughness...)
		bool Mipmaps = true;     // full mip chain, generated on the CPU
		bool Compress = true;    // BC7, when it looks the same (TextureCompression); with mipmaps only
	};

	class ImageLoader
	{
	public:
		// PNG, JPEG, TGA, BMP, PSD, GIF (first frame), HDR (tone clamped), PIC, PNM.
		static bool Decode(const void* data, size_t size, Image& out, std::string* error = nullptr);
		// Virtual ("Textures://bricks.png") or disk path.
		static bool Load(const std::string& path, Image& out, std::string* error = nullptr);

		// Linear values: .hdr files as they are, 8-bit images decoded from sRGB.
		static bool DecodeFloat(const void* data, size_t size, FloatImage& out, std::string* error = nullptr);
		static bool LoadFloat(const std::string& path, FloatImage& out, std::string* error = nullptr);

		static uint32 MipCount(uint32 width, uint32 height);
		// Next mip level: 2x2 box filter (handles odd sizes); averaged in linear space when srgb.
		static Image Downsample(const Image& image, bool srgb);

		// GPU texture (sampled, bindless). Returns nullptr when the image is invalid.
		static Ref<RHITexture> CreateTexture(RHIDevice& device, const Image& image, const TextureLoadOptions& options, const std::string& name);
		// Load + CreateTexture. Read from the cache of compressed textures when the file is in it.
		static Ref<RHITexture> LoadTexture(RHIDevice& device, const std::string& path, const TextureLoadOptions& options = {});
	};
}

#endif // !IMAGE_H__INCLUDED
