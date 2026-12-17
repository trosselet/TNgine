#include "TextureCompression.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <thread>

namespace TNgine::TextureCompression
{
	namespace
	{
		using Color = std::array<float, 4>;

		constexpr int kWeights[16] = { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };

		std::filesystem::path s_Cache;

		float Dot(const Color& a, const Color& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]; }

		// An end of the line as it is stored: 7 bits for each channel and a last bit they share.
		struct End
		{
			int Bits[4] = {};
			int Low = 0;
			int Value(int c) const { return (Bits[c] << 1) | Low; }
		};

		End Quantize(const Color& color, bool opaque)
		{
			End best;
			float bestError = 1e30f;
			for (int low = opaque ? 1 : 0; low < 2; ++low)   // opaque: 255 exactly
			{
				End end;
				end.Low = low;
				float error = 0.0f;
				for (int c = 0; c < 4; ++c)
				{
					end.Bits[c] = std::clamp(static_cast<int>(std::lround((color[c] - static_cast<float>(low)) * 0.5f)), 0, 127);
					const float d = color[c] - static_cast<float>(end.Value(c));
					error += d * d;
				}
				if (error < bestError) { bestError = error; best = end; }
			}
			return best;
		}

		struct Block
		{
			End From, To;
			int Steps[16] = {};
			float Error = 1e30f;
		};

		// The step along the line nearest to each pixel.
		void Fit(const Color (&pixels)[16], Block& block)
		{
			float line[16][4];
			for (int s = 0; s < 16; ++s)
			{
				for (int c = 0; c < 4; ++c) line[s][c] = static_cast<float>(((64 - kWeights[s]) * block.From.Value(c) + kWeights[s] * block.To.Value(c) + 32) >> 6);
			}
			Color axis;
			for (int c = 0; c < 4; ++c) axis[c] = line[15][c] - line[0][c];
			const float length2 = Dot(axis, axis);
			block.Error = 0.0f;
			for (int p = 0; p < 16; ++p)
			{
				Color to;
				for (int c = 0; c < 4; ++c) to[c] = pixels[p][c] - line[0][c];
				const int guess = length2 > 0.0f ? std::clamp(static_cast<int>(std::lround(Dot(to, axis) / length2 * 15.0f)), 0, 15) : 0;
				float nearest = 1e30f;
				for (int s = std::max(guess - 1, 0); s <= std::min(guess + 1, 15); ++s)
				{
					float error = 0.0f;
					for (int c = 0; c < 4; ++c) { const float d = pixels[p][c] - line[s][c]; error += d * d; }
					if (error < nearest) { nearest = error; block.Steps[p] = s; }
				}
				block.Error += nearest;
			}
		}

		void Write(uint8* out, uint32& at, uint32 value, uint32 bits)
		{
			for (uint32 b = 0; b < bits; ++b, ++at) out[at >> 3] |= static_cast<uint8>(((value >> b) & 1u) << (at & 7u));
		}

		uint32 Read(const uint8* in, uint32& at, uint32 bits)
		{
			uint32 value = 0;
			for (uint32 b = 0; b < bits; ++b, ++at) value |= ((in[at >> 3] >> (at & 7u)) & 1u) << b;
			return value;
		}

		void Encode(const Color (&pixels)[16], uint8* out)
		{
			// The line the colours spread along the most, through their average.
			Color mean{}, low = pixels[0], high = pixels[0];
			bool opaque = true;
			for (const Color& p : pixels)
			{
				for (int c = 0; c < 4; ++c)
				{
					mean[c] += p[c] / 16.0f;
					low[c] = std::min(low[c], p[c]);
					high[c] = std::max(high[c], p[c]);
				}
				opaque = opaque && p[3] == 255.0f;
			}
			float covariance[4][4] = {};
			for (const Color& p : pixels)
			{
				for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) covariance[i][j] += (p[i] - mean[i]) * (p[j] - mean[j]);
			}
			Color axis;
			for (int c = 0; c < 4; ++c) axis[c] = high[c] - low[c] + 1e-3f;
			for (int round = 0; round < 6; ++round)
			{
				Color next{};
				for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) next[i] += covariance[i][j] * axis[j];
				const float length = std::sqrt(Dot(next, next));
				if (length < 1e-6f) break;
				for (int c = 0; c < 4; ++c) axis[c] = next[c] / length;
			}
			const float length = std::sqrt(std::max(Dot(axis, axis), 1e-12f));
			float first = 1e30f, last = -1e30f;
			for (const Color& p : pixels)
			{
				Color to;
				for (int c = 0; c < 4; ++c) to[c] = p[c] - mean[c];
				const float t = Dot(to, axis) / length;
				first = std::min(first, t);
				last = std::max(last, t);
			}
			Color from, to;
			for (int c = 0; c < 4; ++c)
			{
				from[c] = mean[c] + axis[c] / length * first;
				to[c] = mean[c] + axis[c] / length * last;
			}

			Block best;
			for (int round = 0; round < 3; ++round)
			{
				Block block;
				block.From = Quantize(from, opaque);
				block.To = Quantize(to, opaque);
				Fit(pixels, block);
				if (block.Error >= best.Error) break;
				best = block;
				if (best.Error == 0.0f) break;
				// The ends that suit these steps the best (least squares).
				float aa = 0.0f, ab = 0.0f, bb = 0.0f;
				Color ax{}, bx{};
				for (int p = 0; p < 16; ++p)
				{
					const float b = static_cast<float>(kWeights[best.Steps[p]]) / 64.0f, a = 1.0f - b;
					aa += a * a;
					ab += a * b;
					bb += b * b;
					for (int c = 0; c < 4; ++c) { ax[c] += a * pixels[p][c]; bx[c] += b * pixels[p][c]; }
				}
				const float determinant = aa * bb - ab * ab;
				if (std::abs(determinant) < 1e-6f) break;
				for (int c = 0; c < 4; ++c)
				{
					from[c] = (ax[c] * bb - bx[c] * ab) / determinant;
					to[c] = (bx[c] * aa - ax[c] * ab) / determinant;
				}
			}

			// The first pixel's step is stored without its high bit: the ends swap when it has one.
			if (best.Steps[0] >= 8)
			{
				std::swap(best.From, best.To);
				for (int& step : best.Steps) step = 15 - step;
			}
			std::memset(out, 0, 16);
			uint32 at = 0;
			Write(out, at, 1u << 6, 7);   // mode 6
			for (int c = 0; c < 4; ++c)
			{
				Write(out, at, static_cast<uint32>(best.From.Bits[c]), 7);
				Write(out, at, static_cast<uint32>(best.To.Bits[c]), 7);
			}
			Write(out, at, static_cast<uint32>(best.From.Low), 1);
			Write(out, at, static_cast<uint32>(best.To.Low), 1);
			for (int p = 0; p < 16; ++p) Write(out, at, static_cast<uint32>(best.Steps[p]), p == 0 ? 3 : 4);
		}
	}

	std::vector<uint8> CompressBC7(const Image& image)
	{
		std::vector<uint8> blocks;
		if (!image.IsValid()) return blocks;
		const uint32 columns = (image.Width + 3) / 4, rows = (image.Height + 3) / 4;
		blocks.resize(size_t(columns) * rows * 16);
		auto work = [&](uint32 begin, uint32 end)
		{
			Color pixels[16];
			for (uint32 row = begin; row < end; ++row)
			{
				for (uint32 column = 0; column < columns; ++column)
				{
					for (uint32 p = 0; p < 16; ++p)
					{
						const uint32 x = std::min(column * 4 + (p & 3), image.Width - 1), y = std::min(row * 4 + (p >> 2), image.Height - 1);
						const uint8* source = &image.Pixels[(size_t(y) * image.Width + x) * 4];
						for (int c = 0; c < 4; ++c) pixels[p][c] = static_cast<float>(source[c]);
					}
					Encode(pixels, &blocks[(size_t(row) * columns + column) * 16]);
				}
			}
		};
		const uint32 threads = rows < 16 ? 1u : std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
		std::vector<std::thread> workers;
		for (uint32 t = 1; t < threads; ++t) workers.emplace_back(work, rows * t / threads, rows * (t + 1) / threads);
		work(0, rows / threads);
		for (std::thread& worker : workers) worker.join();
		return blocks;
	}

	Image DecompressBC7(const std::vector<uint8>& blocks, uint32 width, uint32 height)
	{
		Image image;
		const uint32 columns = (width + 3) / 4, rows = (height + 3) / 4;
		if (blocks.size() < size_t(columns) * rows * 16) return image;
		image.Width = width;
		image.Height = height;
		image.Pixels.resize(size_t(width) * height * 4);
		for (uint32 row = 0; row < rows; ++row)
		{
			for (uint32 column = 0; column < columns; ++column)
			{
				const uint8* block = &blocks[(size_t(row) * columns + column) * 16];
				uint32 at = 0;
				if (Read(block, at, 7) != 1u << 6) continue;   // another mode
				uint32 ends[2][4];
				for (int c = 0; c < 4; ++c) for (auto& end : ends) end[c] = Read(block, at, 7) << 1;
				for (auto& end : ends)
				{
					const uint32 low = Read(block, at, 1);
					for (uint32& value : end) value |= low;
				}
				for (uint32 p = 0; p < 16; ++p)
				{
					const uint32 weight = static_cast<uint32>(kWeights[Read(block, at, p == 0 ? 3 : 4)]);
					const uint32 x = column * 4 + (p & 3), y = row * 4 + (p >> 2);
					if (x >= width || y >= height) continue;
					for (int c = 0; c < 4; ++c) image.Pixels[(size_t(y) * width + x) * 4 + size_t(c)] = static_cast<uint8>(((64 - weight) * ends[0][c] + weight * ends[1][c] + 32) >> 6);
				}
			}
		}
		return image;
	}

	float Psnr(const Image& a, const Image& b)
	{
		if (a.Pixels.size() != b.Pixels.size() || a.Pixels.empty()) return 0.0f;
		double sum = 0.0;
		for (size_t i = 0; i < a.Pixels.size(); ++i)
		{
			const double d = double(a.Pixels[i]) - double(b.Pixels[i]);
			sum += d * d;
		}
		if (sum <= 0.0) return 99.0f;
		return static_cast<float>(std::min(99.0, 10.0 * std::log10(255.0 * 255.0 * double(a.Pixels.size()) / sum)));
	}

	Baked Bake(const Image& image, bool srgb, bool compress)
	{
		Baked baked;
		if (!image.IsValid()) return baked;
		baked.Width = image.Width;
		baked.Height = image.Height;
		if (compress)
		{
			std::vector<uint8> blocks = CompressBC7(image);
			if (Psnr(image, DecompressBC7(blocks, image.Width, image.Height)) >= (srgb ? kWorst : kWorstData))
			{
				baked.Compressed = true;
				baked.Levels.push_back(std::move(blocks));
			}
		}
		if (!baked.Compressed) baked.Levels.push_back(image.Pixels);
		Image level = image;
		const uint32 count = ImageLoader::MipCount(image.Width, image.Height);
		for (uint32 mip = 1; mip < count; ++mip)
		{
			level = ImageLoader::Downsample(level, srgb);
			baked.Levels.push_back(baked.Compressed ? CompressBC7(level) : level.Pixels);
		}
		return baked;
	}

	// --------------------------------------------------------------------------------------------
	// On disk: "TNTX", version, width, height, compressed, levels, then each level's size and bytes.
	// --------------------------------------------------------------------------------------------

	namespace
	{
		constexpr uint32 kMagic = 0x58544E54u, kVersion = 1u;

		std::filesystem::path FileOf(uint64 key)
		{
			char name[32];
			std::snprintf(name, sizeof(name), "%016llx.tntx", static_cast<unsigned long long>(key));
			return s_Cache / name;
		}
	}

	void SetCacheDirectory(const std::filesystem::path& directory)
	{
		s_Cache = directory;
		std::error_code error;
		if (!directory.empty()) std::filesystem::create_directories(directory, error);
	}

	uint64 Hash(const void* data, size_t size, uint64 seed)
	{
		const auto* bytes = static_cast<const uint8*>(data);
		uint64 hash = seed ^ size;
		size_t i = 0;
		for (; i + 8 <= size; i += 8)
		{
			uint64 word;
			std::memcpy(&word, bytes + i, 8);
			hash = (hash ^ word) * 0x9E3779B97F4A7C15ull;
			hash ^= hash >> 32;
		}
		for (; i < size; ++i) hash = (hash ^ bytes[i]) * 1099511628211ull;
		return hash ^ (hash >> 29);
	}

	bool LoadCached(uint64 key, Baked& out)
	{
		out = {};
		if (s_Cache.empty()) return false;
		std::ifstream file(FileOf(key), std::ios::binary);
		uint32 header[6] = {};
		if (!file || !file.read(reinterpret_cast<char*>(header), sizeof(header)) || header[0] != kMagic || header[1] != kVersion) return false;
		const uint32 width = header[2], height = header[3];
		if (width == 0 || height == 0 || width > 32768 || height > 32768 || header[5] != ImageLoader::MipCount(width, height)) return false;
		out.Compressed = header[4] != 0;
		for (uint32 level = 0; level < header[5]; ++level)
		{
			const size_t w = std::max(width >> level, 1u), h = std::max(height >> level, 1u);
			std::vector<uint8> bytes(out.Compressed ? ((w + 3) / 4) * ((h + 3) / 4) * 16 : w * h * 4);
			if (!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
			{
				out = {};
				return false;   // cut short: made again
			}
			out.Levels.push_back(std::move(bytes));
		}
		out.Width = width;
		out.Height = height;
		return true;
	}

	void SaveCached(uint64 key, const Baked& baked)
	{
		if (s_Cache.empty() || !baked.IsValid()) return;
		// Under another name first: a program reading it at the same time never sees half a file.
		const std::filesystem::path path = FileOf(key);
		std::filesystem::path temporary = path;
		temporary += "." + std::to_string(std::hash<std::thread::id>()(std::this_thread::get_id())) + ".tmp";
		{
			std::ofstream file(temporary, std::ios::binary);
			const uint32 header[6] = { kMagic, kVersion, baked.Width, baked.Height, baked.Compressed ? 1u : 0u, static_cast<uint32>(baked.Levels.size()) };
			file.write(reinterpret_cast<const char*>(header), sizeof(header));
			for (const std::vector<uint8>& level : baked.Levels) file.write(reinterpret_cast<const char*>(level.data()), static_cast<std::streamsize>(level.size()));
			if (!file) return;
		}
		std::error_code error;
		std::filesystem::rename(temporary, path, error);
		if (error) std::filesystem::remove(temporary, error);
	}
}
