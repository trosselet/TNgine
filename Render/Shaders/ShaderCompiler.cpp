#include "ShaderCompiler.h"

#include <Core/Utils/Utils.hpp>
#include <Platform/OS/PlatformUtils.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>

namespace fs = std::filesystem;

namespace TNgine
{
	namespace
	{
		std::mutex s_Mutex;
		fs::path s_CacheDirectory;

		const char* StageFlag(ShaderStage stage)
		{
			switch (stage)
			{
			case ShaderStage::Vertex:         return "vert";
			case ShaderStage::Fragment:       return "frag";
			case ShaderStage::Compute:        return "comp";
			case ShaderStage::Geometry:       return "geom";
			case ShaderStage::TessControl:    return "tesc";
			case ShaderStage::TessEvaluation: return "tese";
			default:                          return nullptr;
			}
		}

		std::string Quote(const std::string& s)
		{
			return "\"" + s + "\"";
		}

		uint64 HashString(const std::string& s)
		{
			// FNV-1a 64
			uint64 hash = 1469598103934665603ull;
			for (unsigned char c : s)
			{
				hash ^= c;
				hash *= 1099511628211ull;
			}
			return hash;
		}

		bool ReadBinary(const fs::path& path, std::vector<byte>& out)
		{
			std::ifstream file(path, std::ios::binary | std::ios::ate);
			if (!file)
			{
				return false;
			}
			out.resize(static_cast<size_t>(file.tellg()));
			file.seekg(0);
			file.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
			return static_cast<bool>(file);
		}

		// Parses a Makefile-style dependency file produced by `glslc -MD -MF`.
		std::vector<FileSystem::Path> ParseDepFile(const fs::path& depFile)
		{
			std::ifstream file(depFile);
			if (!file)
			{
				return {};
			}

			std::stringstream ss;
			ss << file.rdbuf();
			const std::string content = ss.str();

			std::vector<std::string> tokens;
			std::string current;
			for (size_t i = 0; i < content.size(); ++i)
			{
				const char c = content[i];
				if (c == '\\' && i + 1 < content.size())
				{
					const char next = content[i + 1];
					if (next == ' ') { current += ' '; ++i; continue; }
					if (next == '\n' || next == '\r') { ++i; continue; }
				}
				if (c == ' ' || c == '\n' || c == '\r' || c == '\t')
				{
					if (!current.empty()) { tokens.push_back(current); current.clear(); }
					continue;
				}
				current += c;
			}
			if (!current.empty())
			{
				tokens.push_back(current);
			}

			std::vector<FileSystem::Path> deps;
			bool afterTarget = false;
			for (const std::string& token : tokens)
			{
				if (!afterTarget)
				{
					// The target ends with ':' (also works with "C:/..." drive letters).
					if (token.back() == ':') afterTarget = true;
					continue;
				}
				deps.emplace_back(fs::path(token).lexically_normal().generic_string());
			}
			return deps;
		}

		bool IsCacheValid(const fs::path& spv, const std::vector<FileSystem::Path>& deps)
		{
			std::error_code ec;
			const auto spvTime = fs::last_write_time(spv, ec);
			if (ec || deps.empty())
			{
				return false;
			}

			for (const FileSystem::Path& dep : deps)
			{
				const auto depTime = fs::last_write_time(fs::path(dep.String()), ec);
				if (ec || depTime > spvTime)
				{
					return false;
				}
			}
			return true;
		}
	}
}

TNgine::ShaderStage TNgine::ShaderCompiler::StageFromExtension(const FileSystem::Path& path)
{
	std::string ext = path.Extension();
	if (ext == ".glsl" || ext == ".hlsl")
	{
		// shader.vert.glsl style
		ext = fs::path(path.Stem()).extension().generic_string();
	}

	if (ext == ".vert") return ShaderStage::Vertex;
	if (ext == ".frag") return ShaderStage::Fragment;
	if (ext == ".comp") return ShaderStage::Compute;
	if (ext == ".geom") return ShaderStage::Geometry;
	if (ext == ".tesc") return ShaderStage::TessControl;
	if (ext == ".tese") return ShaderStage::TessEvaluation;
	return ShaderStage::None;
}

void TNgine::ShaderCompiler::SetCacheDirectory(const FileSystem::Path& directory)
{
	std::lock_guard<std::mutex> lock(s_Mutex);
	s_CacheDirectory = fs::path(directory.String());
	std::error_code ec;
	fs::create_directories(s_CacheDirectory, ec);
}

std::string TNgine::ShaderCompiler::FindGlslc()
{
	static std::once_flag once;
	static std::string glslc;

	std::call_once(once, []()
	{
#if defined(TNGINE_OS_WINDOWS)
		const char* exe = "glslc.exe";
#else
		const char* exe = "glslc";
#endif
		std::vector<fs::path> candidates;

		if (std::string env = Platform::GetEnv("TNGINE_GLSLC"); !env.empty())
		{
			candidates.emplace_back(env);
		}
#if defined(TNGINE_GLSLC_PATH)
		candidates.emplace_back(TNGINE_GLSLC_PATH);
#endif
		if (std::string sdk = Platform::GetEnv("VULKAN_SDK"); !sdk.empty())
		{
			candidates.emplace_back(fs::path(sdk) / "Bin" / exe);
			candidates.emplace_back(fs::path(sdk) / "bin" / exe);
		}

		for (const fs::path& candidate : candidates)
		{
			std::error_code ec;
			if (fs::is_regular_file(candidate, ec))
			{
				glslc = candidate.generic_string();
				return;
			}
		}

		// Last resort: PATH lookup.
		std::string output;
		if (Platform::RunProcess("glslc --version", output) == 0)
		{
			glslc = "glslc";
		}
	});

	return glslc;
}

bool TNgine::ShaderCompiler::IsAvailable(ShaderFormat target)
{
	switch (target)
	{
	case ShaderFormat::SPIRV: return !FindGlslc().empty();
	default:                  return false;
	}
}

TNgine::ShaderCompileResult TNgine::ShaderCompiler::Compile(const ShaderCompileRequest& request)
{
	ShaderCompileResult result;

	if (request.Target != ShaderFormat::SPIRV)
	{
		result.Log = "Only SPIR-V output is implemented (add DXC for DXIL / SPIRV-Cross for MSL)";
		return result;
	}

	const std::string glslc = FindGlslc();
	if (glslc.empty())
	{
		result.Log = "glslc not found (install the Vulkan SDK or set TNGINE_GLSLC)";
		return result;
	}

	const ShaderStage stage = request.Stage != ShaderStage::None ? request.Stage : StageFromExtension(request.SourcePath);
	const char* stageFlag = StageFlag(stage);
	if (!stageFlag)
	{
		result.Log = "Unknown shader stage for " + request.SourcePath.String();
		return result;
	}

	const fs::path source = fs::path(request.SourcePath.String());

	// Cache key: everything that changes the output.
	std::string key = source.lexically_normal().generic_string() + "|" + stageFlag + (request.DebugInfo ? "|g" : "") + (request.Optimize ? "|O" : "");
	for (const std::string& define : request.Defines) key += "|D" + define;
	for (const FileSystem::Path& inc : request.IncludeDirectories) key += "|I" + inc.String();

	fs::path cacheDir;
	{
		std::lock_guard<std::mutex> lock(s_Mutex);
		cacheDir = s_CacheDirectory.empty() ? fs::temp_directory_path() / "TNgineShaderCache" : s_CacheDirectory;
	}
	std::error_code ec;
	fs::create_directories(cacheDir, ec);

	char hashText[17];
	std::snprintf(hashText, sizeof(hashText), "%016llx", static_cast<unsigned long long>(HashString(key)));

	const std::string baseName = source.filename().generic_string() + "." + hashText;
	const fs::path spvPath = cacheDir / (baseName + ".spv");
	const fs::path depPath = cacheDir / (baseName + ".d");

	// Up-to-date cached bytecode: skip the compiler entirely.
	{
		std::vector<FileSystem::Path> deps = ParseDepFile(depPath);
		if (IsCacheValid(spvPath, deps) && ReadBinary(spvPath, result.ByteCode))
		{
			result.Success = true;
			result.FromCache = true;
			result.Dependencies = std::move(deps);
			return result;
		}
	}

	std::string command = Quote(glslc);
	command += std::string(" -fshader-stage=") + stageFlag;
	command += " --target-env=vulkan1.2";
	command += request.DebugInfo ? " -g" : "";
	command += request.Optimize ? " -O" : " -O0";
	command += " -I " + Quote(source.parent_path().generic_string());
	for (const FileSystem::Path& inc : request.IncludeDirectories)
	{
		command += " -I " + Quote(inc.String());
	}
	for (const std::string& define : request.Defines)
	{
		command += " -D" + define;
	}
	command += " -MD -MF " + Quote(depPath.generic_string());
	command += " -o " + Quote(spvPath.generic_string());
	command += " " + Quote(source.generic_string());

	const int exitCode = Platform::RunProcess(command, result.Log);

	if (exitCode != 0)
	{
		if (exitCode == -1)
		{
			result.Log = "failed to start glslc: " + command;
		}
		// Still report what the source includes, so a fix in an included file triggers a retry.
		result.Dependencies = ParseDepFile(depPath);
		if (result.Dependencies.empty())
		{
			result.Dependencies.emplace_back(source.lexically_normal().generic_string());
		}
		fs::remove(spvPath, ec);
		return result;
	}

	if (!ReadBinary(spvPath, result.ByteCode))
	{
		result.Log += "\ncould not read compiler output " + spvPath.generic_string();
		return result;
	}

	result.Dependencies = ParseDepFile(depPath);
	if (result.Dependencies.empty())
	{
		result.Dependencies.emplace_back(source.lexically_normal().generic_string());
	}

	result.Success = true;
	return result;
}
