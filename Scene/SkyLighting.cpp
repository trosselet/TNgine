#include "SkyLighting.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <sstream>
#include <thread>

#include <glm/gtc/packing.hpp>

#include <Core/Utils/Utils.hpp>
#include <Render/Assets/AssetFile.h>

namespace TNgine
{
	namespace
	{
		constexpr float kPi = 3.14159265f;

		glm::vec3 ToLinear(const glm::vec3& c)
		{
			auto one = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
			return { one(c.r), one(c.g), one(c.b) };
		}
		float Luma(const glm::vec3& c) { return glm::dot(c, glm::vec3(0.2126f, 0.7152f, 0.0722f)); }

		// Evenly spread points of the unit square.
		glm::vec2 Hammersley(uint32 i, uint32 count)
		{
			uint32 bits = i;
			bits = (bits << 16u) | (bits >> 16u);
			bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
			bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
			bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
			bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
			return { (static_cast<float>(i) + 0.5f) / static_cast<float>(count), static_cast<float>(bits) * 2.3283064365386963e-10f };
		}

		// Directions a rough mirror facing +Z (seen from +Z) reflects, with their weight and density.
		struct LobeSample { glm::vec3 Direction; float Weight; float Density; };
		std::vector<LobeSample> MakeLobe(float roughness, uint32 count)
		{
			std::vector<LobeSample> lobe;
			const float a = std::max(roughness * roughness, 1e-3f), a2 = a * a;
			float total = 0.0f;
			for (uint32 i = 0; i < count; ++i)
			{
				const glm::vec2 u = Hammersley(i, count);
				const float cosT = std::sqrt((1.0f - u.x) / (1.0f + (a2 - 1.0f) * u.x));
				const float sinT = std::sqrt(std::max(1.0f - cosT * cosT, 0.0f));
				const glm::vec3 h(std::cos(2.0f * kPi * u.y) * sinT, std::sin(2.0f * kPi * u.y) * sinT, cosT);
				const glm::vec3 l = 2.0f * h.z * h - glm::vec3(0.0f, 0.0f, 1.0f);
				if (l.z <= 0.0f) continue;
				const float d = cosT * cosT * (a2 - 1.0f) + 1.0f;
				lobe.push_back({ l, l.z, a2 / (kPi * d * d) * 0.25f });
				total += l.z;
			}
			for (LobeSample& s : lobe) s.Weight /= total;
			return lobe;
		}

		float RowElevation(uint32 column)   // the table's column -> the direction's y
		{
			const float u = static_cast<float>(column) / static_cast<float>(SkyLighting::kElevations - 1) * 2.0f - 1.0f;
			return u * std::abs(u);
		}

		glm::vec3 Texel(const FloatImage& image, int x, int y)
		{
			const int w = static_cast<int>(image.Width), h = static_cast<int>(image.Height);
			x = ((x % w) + w) % w;   // all around
			y = std::clamp(y, 0, h - 1);
			const float* p = &image.Pixels[(static_cast<size_t>(y) * image.Width + static_cast<size_t>(x)) * 4];
			return { p[0], p[1], p[2] };
		}

		glm::vec3 Sample(const FloatImage& image, const glm::vec2& uv)
		{
			const float x = uv.x * static_cast<float>(image.Width) - 0.5f, y = uv.y * static_cast<float>(image.Height) - 0.5f;
			const float fx = std::floor(x), fy = std::floor(y);
			const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
			return glm::mix(glm::mix(Texel(image, ix, iy), Texel(image, ix + 1, iy), x - fx),
				glm::mix(Texel(image, ix, iy + 1), Texel(image, ix + 1, iy + 1), x - fx), y - fy);
		}

		FloatImage MakeImage(uint32 width, uint32 height)
		{
			FloatImage image;
			image.Width = width;
			image.Height = height;
			image.Pixels.assign(static_cast<size_t>(width) * height * 4, 1.0f);
			return image;
		}

		// Each texel: the average of what it covers.
		FloatImage Resize(const FloatImage& source, uint32 width, uint32 height)
		{
			FloatImage result = MakeImage(width, height);
			for (uint32 y = 0; y < height; ++y)
			{
				const uint32 y0 = static_cast<uint32>(static_cast<uint64>(y) * source.Height / height);
				const uint32 y1 = std::max(static_cast<uint32>(static_cast<uint64>(y + 1) * source.Height / height), y0 + 1);
				for (uint32 x = 0; x < width; ++x)
				{
					const uint32 x0 = static_cast<uint32>(static_cast<uint64>(x) * source.Width / width);
					const uint32 x1 = std::max(static_cast<uint32>(static_cast<uint64>(x + 1) * source.Width / width), x0 + 1);
					glm::vec3 sum(0.0f);
					for (uint32 sy = y0; sy < y1; ++sy)
						for (uint32 sx = x0; sx < x1; ++sx) sum += Texel(source, static_cast<int>(sx), static_cast<int>(sy));
					sum /= static_cast<float>((y1 - y0) * (x1 - x0));
					float* out = &result.Pixels[(static_cast<size_t>(y) * width + x) * 4];
					out[0] = sum.r; out[1] = sum.g; out[2] = sum.b;
				}
			}
			return result;
		}

		glm::vec3 PanoramaDirection(uint32 x, uint32 y, const FloatImage& image)   // of a texel's middle
		{
			const float turn = ((static_cast<float>(x) + 0.5f) / static_cast<float>(image.Width) - 0.5f) * 2.0f * kPi;
			const float down = (static_cast<float>(y) + 0.5f) / static_cast<float>(image.Height) * kPi;
			return { std::sin(turn) * std::sin(down), std::cos(down), -std::cos(turn) * std::sin(down) };
		}

		// Rows shared out between the processor's cores.
		template<typename Function>
		void ForEachRow(uint32 rows, Function&& function)
		{
			std::atomic<uint32> next{ 0 };
			auto work = [&] { for (uint32 row; (row = next.fetch_add(1)) < rows;) function(row); };
			std::vector<std::thread> threads;
			const uint32 count = std::min(std::max(std::thread::hardware_concurrency(), 1u), rows);
			for (uint32 i = 1; i < count; ++i) threads.emplace_back(work);
			work();
			for (std::thread& thread : threads) thread.join();
		}

		std::array<float, 9> Harmonic(const glm::vec3& d)
		{
			return { 0.282095f, 0.488603f * d.y, 0.488603f * d.z, 0.488603f * d.x, 1.092548f * d.x * d.y, 1.092548f * d.y * d.z,
				0.315392f * (3.0f * d.z * d.z - 1.0f), 1.092548f * d.x * d.z, 0.546274f * (d.x * d.x - d.y * d.y) };
		}

		Ref<RHITexture> Upload(RHIDevice& device, const std::vector<const FloatImage*>& levels, const std::string& name)
		{
			auto pack = [](const FloatImage& image)
			{
				std::vector<uint64> texels(static_cast<size_t>(image.Width) * image.Height);
				for (size_t i = 0; i < texels.size(); ++i)
				{
					const float* p = &image.Pixels[i * 4];
					texels[i] = glm::packHalf4x16(glm::min(glm::vec4(p[0], p[1], p[2], 1.0f), glm::vec4(60000.0f)));
				}
				return texels;
			};
			const std::vector<uint64> first = pack(*levels[0]);
			TextureDesc desc;
			desc.Width = levels[0]->Width;
			desc.Height = levels[0]->Height;
			desc.MipLevels = static_cast<uint32>(levels.size());
			desc.Format = RHIFormat::RGBA16_FLOAT;
			desc.Usage = TextureUsage::Sampled;
			desc.InitialData = first.data();
			desc.DebugName = name;
			Ref<RHITexture> texture = device.CreateTexture(desc);
			for (uint32 i = 1; texture && i < levels.size(); ++i)
			{
				TextureRegion region;
				region.MipLevel = i;
				device.UploadTexture(texture.get(), pack(*levels[i]).data(), region);
			}
			return texture;
		}
	}

	namespace SkyLighting
	{
		glm::vec3 SkyColor(const SceneEnvironment& environment, float y)
		{
			const glm::vec3 horizon = ToLinear(environment.SkyHorizon);
			glm::vec3 color = y >= 0.0f ? glm::mix(horizon, ToLinear(environment.SkyTop), std::pow(y, 0.45f))
				: glm::mix(horizon, ToLinear(environment.SkyGround), std::pow(std::min(-y * 3.0f, 1.0f), 0.6f));
			color *= std::max(environment.SkyIntensity, 0.0f);
			if (environment.Fog && environment.FogDensity > 0.0f)
			{
				const float t = std::clamp(std::abs(y) / 0.25f, 0.0f, 1.0f);
				const float band = 1.0f - t * t * (3.0f - 2.0f * t);
				color = glm::mix(color, ToLinear(environment.FogColor), band * std::clamp(environment.FogDensity * 20.0f, 0.0f, 0.9f));
			}
			return color;
		}

		namespace
		{
			using Lobes = std::array<std::vector<LobeSample>, kRoughnessLevels + 1>;

			const Lobes& GetLobes()
			{
				static const Lobes lobes = []
				{
					Lobes all;
					for (uint32 i = 1; i < kRoughnessLevels; ++i) all[i] = MakeLobe(static_cast<float>(i) / static_cast<float>(kRoughnessLevels - 1), 256);
					// Diffuse: everything above the surface, by the cosine.
					for (uint32 i = 0; i < 256; ++i)
					{
						const glm::vec2 u = Hammersley(i, 256);
						const float r = std::sqrt(u.x);
						all[kRoughnessLevels].push_back({ { r * std::cos(2.0f * kPi * u.y), r * std::sin(2.0f * kPi * u.y), std::sqrt(1.0f - u.x) }, 1.0f / 256.0f, 0.0f });
					}
					return all;
				}();
				return lobes;
			}

			Table MakeRawTable(const SceneEnvironment& environment)
			{
				// The sky once, finely; the samples below only look it up.
				constexpr int kFine = 1024;
				std::vector<glm::vec3> sky(kFine + 1);
				for (int i = 0; i <= kFine; ++i)
				{
					const float u = static_cast<float>(i) / kFine * 2.0f - 1.0f;
					sky[static_cast<size_t>(i)] = SkyColor(environment, u * std::abs(u));
				}
				auto look = [&](float y)
				{
					const float u = std::copysign(std::sqrt(std::min(std::abs(y), 1.0f)), y);
					return sky[static_cast<size_t>((u * 0.5f + 0.5f) * kFine + 0.5f)];
				};

				Table table;
				for (uint32 column = 0; column < kElevations; ++column)
				{
					const float y = RowElevation(column), side = std::sqrt(std::max(1.0f - y * y, 0.0f));
					table[column] = glm::vec4(SkyColor(environment, y), 1.0f);
					for (uint32 row = 1; row <= kRoughnessLevels; ++row)
					{
						glm::vec3 sum(0.0f);
						for (const LobeSample& s : GetLobes()[row]) sum += look(y * s.Direction.z - side * s.Direction.x) * s.Weight;
						table[row * kElevations + column] = glm::vec4(sum, 1.0f);
					}
				}
				return table;
			}
		}

		float AmbientScale()
		{
			static const float scale = kAmbientReference / Luma(glm::vec3(MakeRawTable(SceneEnvironment())[kTableSize - 1]));
			return scale;
		}

		Table MakeTable(const SceneEnvironment& environment)
		{
			Table table = MakeRawTable(environment);
			for (uint32 column = 0; column < kElevations; ++column) table[kRoughnessLevels * kElevations + column] *= AmbientScale();
			return table;
		}

		glm::vec2 PanoramaUV(const glm::vec3& d)
		{
			return { std::atan2(d.x, -d.z) / (2.0f * kPi) + 0.5f, std::acos(std::clamp(d.y, -1.0f, 1.0f)) / kPi };
		}

		glm::vec3 EvaluateHarmonics(const std::array<glm::vec4, kHarmonics>& harmonics, const glm::vec3& normal)
		{
			const auto basis = Harmonic(normal);
			glm::vec3 sum(0.0f);
			for (size_t i = 0; i < kHarmonics; ++i) sum += glm::vec3(harmonics[i]) * basis[i];
			return glm::max(sum, glm::vec3(0.0f));
		}

		Panorama MakePanorama(FloatImage image)
		{
			Panorama result;
			if (!image.IsValid()) return result;
			for (float& v : image.Pixels) v = std::isfinite(v) ? std::max(v, 0.0f) : 0.0f;

			// The light comes from a copy without extreme pixels: the sun is the directional light's
			// part, and its few texels would only make bright specks.
			constexpr uint32 kWidth = 1024;
			constexpr float kPeak = 40.0f;
			std::vector<FloatImage> sources;
			sources.push_back(Resize(image, kWidth, kWidth / 2));
			for (size_t i = 0; i < sources[0].Pixels.size(); i += 4)
			{
				float* p = &sources[0].Pixels[i];
				const float peak = std::max({ p[0], p[1], p[2] });
				if (peak > kPeak) for (int c = 0; c < 3; ++c) p[c] *= kPeak / peak;
			}
			while (sources.back().Width > 8)
			{
				FloatImage half = Resize(sources.back(), sources.back().Width / 2, sources.back().Height / 2);
				sources.push_back(std::move(half));
			}

			// Diffuse light: second-order spherical harmonics, the cosine applied.
			const FloatImage& coarse = sources[2];
			for (uint32 y = 0; y < coarse.Height; ++y)
			{
				const float step = kPi / static_cast<float>(coarse.Height);   // 2:1: the same both ways
				const float solid = std::sin((static_cast<float>(y) + 0.5f) * step) * step * step;
				for (uint32 x = 0; x < coarse.Width; ++x)
				{
					const glm::vec3 light = Texel(coarse, static_cast<int>(x), static_cast<int>(y)) * solid;
					const auto basis = Harmonic(PanoramaDirection(x, y, coarse));
					for (size_t i = 0; i < kHarmonics; ++i) result.Harmonics[i] += glm::vec4(light * basis[i], 0.0f);
				}
			}
			for (size_t i = 0; i < kHarmonics; ++i) result.Harmonics[i] *= (i == 0 ? 1.0f : i < 4 ? 2.0f / 3.0f : 0.25f) * AmbientScale();

			// Reflections: one level per roughness, each half the size of the one before.
			constexpr uint32 kLevels = 7;
			result.Reflections.push_back(sources[0]);
			for (uint32 level = 1; level < kLevels; ++level)
			{
				FloatImage blurred = MakeImage(kWidth >> level, (kWidth / 2) >> level);
				const std::vector<LobeSample> lobe = MakeLobe(static_cast<float>(level) / static_cast<float>(kLevels - 1), 64);
				// Each sample reads the source at the size it stands for (64 samples, no noise).
				std::vector<const FloatImage*> from;
				for (const LobeSample& s : lobe)
				{
					const float texel = 4.0f * kPi / static_cast<float>(kWidth * (kWidth / 2));
					const float mip = 0.5f * std::log2(1.0f / (static_cast<float>(lobe.size()) * s.Density * texel)) + 0.5f;
					from.push_back(&sources[static_cast<size_t>(std::clamp(mip, 0.0f, static_cast<float>(sources.size() - 1)))]);
				}
				ForEachRow(blurred.Height, [&](uint32 y)
				{
					for (uint32 x = 0; x < blurred.Width; ++x)
					{
						const glm::vec3 n = PanoramaDirection(x, y, blurred);
						const glm::vec3 t = glm::normalize(glm::cross(std::abs(n.y) < 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0), n)), b = glm::cross(n, t);
						glm::vec3 sum(0.0f);
						for (size_t i = 0; i < lobe.size(); ++i)
						{
							const glm::vec3& l = lobe[i].Direction;
							sum += Sample(*from[i], PanoramaUV(t * l.x + b * l.y + n * l.z)) * lobe[i].Weight;
						}
						float* out = &blurred.Pixels[(static_cast<size_t>(y) * blurred.Width + x) * 4];
						out[0] = sum.r; out[1] = sum.g; out[2] = sum.b;
					}
				});
				result.Reflections.push_back(std::move(blurred));
			}

			result.Background = image.Width > 4096 ? Resize(image, 4096, 2048) : std::move(image);
			return result;
		}

		EnvironmentMap MakeEnvironmentMap(RHIDevice& device, FloatImage image, const std::string& name)
		{
			EnvironmentMap map;
			const Panorama panorama = MakePanorama(std::move(image));
			std::vector<const FloatImage*> levels;
			for (const FloatImage& level : panorama.Reflections) levels.push_back(&level);
			map.Background = Upload(device, { &panorama.Background }, "Sky " + name);
			map.Reflections = Upload(device, levels, "Sky Reflections " + name);
			map.Harmonics = panorama.Harmonics;
			return map;
		}

		EnvironmentMap LoadEnvironmentMap(RHIDevice& device, const std::string& path)
		{
			EnvironmentMap map;
			const auto start = std::chrono::steady_clock::now();
			FloatImage image;
			std::string error;
			if (!ImageLoader::LoadFloat(path, image, &error))
			{
				CLOG_ERROR("[Sky] {}", error);
				return map;
			}
			map = MakeEnvironmentMap(device, std::move(image), path);
			CLOG_INFO("[Sky] '{}' ready in {} ms", path, std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
			return map;
		}
	}

	namespace ColorLut
	{
		bool IsLutFile(std::string_view path)
		{
			if (path.size() < 5) return false;
			std::string end(path.substr(path.size() - 5));
			std::transform(end.begin(), end.end(), end.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return end == ".cube";
		}

		bool ParseCube(const std::string& text, FloatImage& strip, std::string* error)
		{
			auto fail = [&](const char* why)
			{
				if (error) *error = why;
				strip = {};
				return false;
			};
			strip = {};
			size_t size = 0, count = 0;
			std::istringstream lines(text);
			for (std::string line; std::getline(lines, line);)
			{
				std::istringstream words(line);
				std::string word;
				if (!(words >> word) || word[0] == '#') continue;
				if (word == "LUT_3D_SIZE")
				{
					if (!(words >> size) || size < 2 || size > 64) return fail("LUT_3D_SIZE must be 2 to 64");
					strip = MakeImage(static_cast<uint32>(size * size), static_cast<uint32>(size));
					continue;
				}
				if (word == "LUT_1D_SIZE") return fail("1D tables are not supported (3D only)");
				if (word == "DOMAIN_MIN" || word == "DOMAIN_MAX")
				{
					const float wanted = word == "DOMAIN_MIN" ? 0.0f : 1.0f;
					for (float v; words >> v;) if (std::abs(v - wanted) > 1e-4f) return fail("only the 0..1 domain is supported");
					continue;
				}
				if (std::isalpha(static_cast<unsigned char>(word[0]))) continue;   // TITLE...
				std::istringstream numbers(line);
				glm::vec3 c;
				if (!(numbers >> c.r >> c.g >> c.b)) return fail("a line is not three numbers");
				if (size == 0) return fail("LUT_3D_SIZE is missing");
				if (count >= size * size * size) return fail("too many colours");
				// Red changes fastest, then green, then blue.
				const size_t r = count % size, g = count / size % size, b = count / size / size;
				float* out = &strip.Pixels[(g * strip.Width + b * size + r) * 4];
				out[0] = c.r; out[1] = c.g; out[2] = c.b;
				++count;
			}
			if (size == 0) return fail("LUT_3D_SIZE is missing");
			if (count != size * size * size) return fail("colours are missing");
			return true;
		}

		Ref<RHITexture> Load(RHIDevice& device, const std::string& path)
		{
			std::string error;
			if (!IsLutFile(path))
			{
				Image image;
				if (!ImageLoader::Load(path, image, &error))
				{
					CLOG_ERROR("[LUT] {}", error);
					return nullptr;
				}
				if (image.Height < 2 || image.Width != image.Height * image.Height)
				{
					CLOG_ERROR("[LUT] '{}': an image of N slices side by side is expected (N*N x N pixels, e.g. 1024 x 32)", path);
					return nullptr;
				}
				TextureLoadOptions options;
				options.SRGB = false;
				options.Mipmaps = false;
				return ImageLoader::CreateTexture(device, image, options, "LUT " + path);
			}
			std::vector<byte> bytes;
			FloatImage strip;
			if (!ReadAssetFile(path, bytes))
			{
				CLOG_ERROR("[LUT] cannot read '{}'", path);
				return nullptr;
			}
			if (!ParseCube(std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size()), strip, &error))
			{
				CLOG_ERROR("[LUT] '{}': {}", path, error);
				return nullptr;
			}
			return Upload(device, { &strip }, "LUT " + path);
		}
	}
}
