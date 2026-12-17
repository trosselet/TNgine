#ifndef TEXTURE_COMPRESSION_H__INCLUDED
#define TEXTURE_COMPRESSION_H__INCLUDED

#include <filesystem>
#include <vector>

#include "Image.h"

namespace TNgine
{
	// Block compression: the graphics card reads BC7 directly, so a texture takes a quarter of the
	// memory (and of the bandwidth). Made on the CPU the first time, then kept on disk.
	namespace TextureCompression
	{
		// BC7 blocks (16 bytes for each 4 x 4 pixels, row by row; the borders repeat), on all cores.
		// Mode 6 only: one line of colours with alpha and 16 steps along it, which suits most pictures.
		std::vector<uint8> CompressBC7(const Image& image);
		// Back to pixels (blocks of mode 6).
		Image DecompressBC7(const std::vector<uint8>& blocks, uint32 width, uint32 height);
		// How close two images of the same size are, in decibels (higher: closer; 99: the same).
		float Psnr(const Image& a, const Image& b);

		// Pictures that come out worse than this stay as they are.
		constexpr float kWorst = 36.0f, kWorstData = 40.0f;   // data: normals, roughness

		// A texture ready for the graphics card: all its mip levels.
		struct Baked
		{
			uint32 Width = 0, Height = 0;
			bool Compressed = false;
			std::vector<std::vector<uint8>> Levels;   // BC7 blocks, or RGBA pixels
			bool IsValid() const { return Width > 0 && Height > 0 && !Levels.empty(); }
		};
		Baked Bake(const Image& image, bool srgb, bool compress = true);

		// What was baked, by the content it was made from: the next start does not even decode it.
		void SetCacheDirectory(const std::filesystem::path& directory);   // empty: none is kept
		uint64 Hash(const void* data, size_t size, uint64 seed = 14695981039346656037ull);
		bool LoadCached(uint64 key, Baked& out);
		void SaveCached(uint64 key, const Baked& baked);
	}
}

#endif // !TEXTURE_COMPRESSION_H__INCLUDED
