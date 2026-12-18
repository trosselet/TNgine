#include "ReflectionProbes.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

#include <Platform/FileSystem/VirtualFileSystem.h>

namespace TNgine::ReflectionProbes
{
	void FaceAxes(int face, glm::vec3& forward, glm::vec3& up)
	{
		static const glm::vec3 forwards[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
		static const glm::vec3 ups[6] = { { 0, 1, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }, { 0, 1, 0 }, { 0, 1, 0 } };
		forward = forwards[face];
		up = ups[face];
	}

	FloatImage Panorama(const FloatImage (&faces)[6], uint32 width)
	{
		FloatImage out;
		out.Width = std::max(width, 8u);
		out.Height = out.Width / 2;
		out.Pixels.assign(size_t(out.Width) * out.Height * 4, 0.0f);
		for (const FloatImage& face : faces) if (!face.IsValid()) return out;
		for (uint32 y = 0; y < out.Height; ++y)
		{
			const float theta = (static_cast<float>(y) + 0.5f) / static_cast<float>(out.Height) * 3.14159265f;
			for (uint32 x = 0; x < out.Width; ++x)
			{
				// The inverse of SkyLighting::PanoramaUV.
				const float phi = ((static_cast<float>(x) + 0.5f) / static_cast<float>(out.Width) - 0.5f) * 6.2831853f;
				const glm::vec3 d(std::sin(theta) * std::sin(phi), std::cos(theta), -std::sin(theta) * std::cos(phi));
				// The face it looks through: the largest axis.
				const glm::vec3 a = glm::abs(d);
				const int face = a.x >= a.y && a.x >= a.z ? (d.x > 0.0f ? 0 : 1) : a.y >= a.z ? (d.y > 0.0f ? 2 : 3) : (d.z > 0.0f ? 4 : 5);
				glm::vec3 forward, up;
				FaceAxes(face, forward, up);
				const glm::vec3 right = glm::cross(forward, up);
				const float along = glm::dot(d, forward);
				const float u = (glm::dot(d, right) / along + 1.0f) * 0.5f, v = (1.0f - glm::dot(d, up) / along) * 0.5f;
				// Bilinear, inside the face.
				const FloatImage& image = faces[face];
				const float fx = std::clamp(u * static_cast<float>(image.Width) - 0.5f, 0.0f, static_cast<float>(image.Width - 1));
				const float fy = std::clamp(v * static_cast<float>(image.Height) - 0.5f, 0.0f, static_cast<float>(image.Height - 1));
				const uint32 x0 = static_cast<uint32>(fx), y0 = static_cast<uint32>(fy);
				const uint32 x1 = std::min(x0 + 1, image.Width - 1), y1 = std::min(y0 + 1, image.Height - 1);
				const float tx = fx - static_cast<float>(x0), ty = fy - static_cast<float>(y0);
				for (int c = 0; c < 4; ++c)
				{
					auto at = [&](uint32 px, uint32 py) { return image.Pixels[(size_t(py) * image.Width + px) * 4 + size_t(c)]; };
					const float top = at(x0, y0) + (at(x1, y0) - at(x0, y0)) * tx, bottom = at(x0, y1) + (at(x1, y1) - at(x0, y1)) * tx;
					out.Pixels[(size_t(y) * out.Width + x) * 4 + size_t(c)] = c == 3 ? 1.0f : std::max(top + (bottom - top) * ty, 0.0f);
				}
			}
		}
		return out;
	}

	bool WriteHdr(const std::string& path, const FloatImage& image)
	{
		if (!image.IsValid()) return false;
		std::filesystem::path disk(path);
		if (path.find("://") != std::string::npos)
		{
			const auto resolved = FileSystem::VirtualFileSystem::Instance().ResolveWritePath(FileSystem::Path(path));
			if (!resolved) return false;
			disk = std::filesystem::path(resolved->String());
		}
		std::error_code error;
		std::filesystem::create_directories(disk.parent_path(), error);
		std::ofstream file(disk, std::ios::binary);
		if (!file) return false;
		file << "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y " << image.Height << " +X " << image.Width << "\n";
		// Flat scanlines (no run-length encoding): each pixel a shared exponent and three mantissas.
		std::vector<unsigned char> row(size_t(image.Width) * 4);
		for (uint32 y = 0; y < image.Height; ++y)
		{
			for (uint32 x = 0; x < image.Width; ++x)
			{
				const float* p = &image.Pixels[(size_t(y) * image.Width + x) * 4];
				const float largest = std::max({ p[0], p[1], p[2] });
				unsigned char* out = &row[size_t(x) * 4];
				if (largest < 1e-32f) { out[0] = out[1] = out[2] = out[3] = 0; continue; }
				int exponent = 0;
				const float scale = std::frexp(largest, &exponent) * 256.0f / largest;
				for (int c = 0; c < 3; ++c) out[c] = static_cast<unsigned char>(std::clamp(p[c] * scale, 0.0f, 255.0f));
				out[3] = static_cast<unsigned char>(exponent + 128);
			}
			file.write(reinterpret_cast<const char*>(row.data()), static_cast<std::streamsize>(row.size()));
		}
		return static_cast<bool>(file);
	}

	std::string BakedPath(const std::string& scenePath, uint64 probe)
	{
		std::string name = scenePath;
		const size_t slash = name.find_last_of("/\\:");
		if (slash != std::string::npos) name = name.substr(slash + 1);
		if (const size_t dot = name.rfind('.'); dot != std::string::npos) name = name.substr(0, dot);
		if (name.empty()) name = "Scene";
		return "Textures://Probes/" + name + "_" + std::to_string(probe) + ".hdr";
	}
}
