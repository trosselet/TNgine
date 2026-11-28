#ifndef SHADER_COMPILER_H__INCLUDED
#define SHADER_COMPILER_H__INCLUDED

#include <string>
#include <vector>

#include <RHI/RHIEnums.h>
#include <Platform/FileSystem/Path.h>

namespace TNgine
{
	struct ShaderCompileRequest
	{
		FileSystem::Path SourcePath;            // on disk
		ShaderStage Stage = ShaderStage::None;  // None = deduced from the extension
		ShaderFormat Target = ShaderFormat::SPIRV;
		std::vector<std::string> Defines;       // "NAME" or "NAME=VALUE"
		std::vector<FileSystem::Path> IncludeDirectories;
		bool DebugInfo = false;
		bool Optimize = true;
	};

	struct ShaderCompileResult
	{
		bool Success = false;
		std::vector<byte> ByteCode;
		std::string Log;
		// Every file read to produce the bytecode (source + #includes): hot reload watches all of them.
		std::vector<FileSystem::Path> Dependencies;
		bool FromCache = false;
	};

	// Offline-quality shader compilation at runtime.
	// GLSL -> SPIR-V through glslc (shipped with the Vulkan SDK), with an on-disk cache
	// so unchanged shaders are not recompiled at startup.
	// Other targets (DXIL for D3D12, MSL for Metal) plug in here.
	class ShaderCompiler
	{
	public:
		static ShaderStage StageFromExtension(const FileSystem::Path& path);

		static bool IsAvailable(ShaderFormat target);

		static void SetCacheDirectory(const FileSystem::Path& directory);

		// Thread safe: may be called from worker threads.
		static ShaderCompileResult Compile(const ShaderCompileRequest& request);

	private:
		static std::string FindGlslc();
	};
}

#endif // !SHADER_COMPILER_H__INCLUDED
