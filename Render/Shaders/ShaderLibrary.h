#ifndef SHADER_LIBRARY_H__INCLUDED
#define SHADER_LIBRARY_H__INCLUDED

#include <chrono>
#include <functional>
#include <future>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <RHI/RHI.h>
#include <Platform/FileSystem/Path.h>
#include "ShaderCompiler.h"

namespace TNgine
{
	class ShaderLibrary;

	// A shader that can change at runtime. Always fetch the current RHI object with Get().
	class ShaderAsset
	{
	public:
		const Ref<RHIShader>& Get() const { return m_Shader; }
		const std::string& GetPath() const { return m_VirtualPath; }
		ShaderStage GetStage() const { return m_Stage; }
		// Incremented on every successful reload.
		uint32 GetVersion() const { return m_Version; }
		bool IsValid() const { return m_Shader != nullptr; }

	private:
		friend class ShaderLibrary;

		std::string m_VirtualPath;
		FileSystem::Path m_DiskPath;
		ShaderStage m_Stage = ShaderStage::None;
		std::vector<std::string> m_Defines;
		Ref<RHIShader> m_Shader;
		uint32 m_Version = 0;
		std::vector<std::string> m_Dependencies; // normalized keys
	};

	// A graphics pipeline that is rebuilt automatically when one of its shaders is
	// hot reloaded. If the new version fails to compile/link, the previous one keeps
	// rendering, so a typo never crashes the running game.
	class ReloadablePipeline
	{
	public:
		RHIPipeline* Get() const { return m_Pipeline.get(); }
		const Ref<RHIPipeline>& GetRef() const { return m_Pipeline; }
		uint32 GetVersion() const { return m_Version; }
		bool IsValid() const { return m_Pipeline != nullptr; }

	private:
		friend class ShaderLibrary;

		GraphicsPipelineDesc m_Desc;
		Ref<ShaderAsset> m_VertexShader;
		Ref<ShaderAsset> m_FragmentShader;
		Ref<RHIPipeline> m_Pipeline;
		uint32 m_Version = 0;
	};

	struct ShaderReloadEvent
	{
		std::string Path;
		bool Success = false;
		std::string Log;
	};

	class ShaderLibrary
	{
	public:
		explicit ShaderLibrary(RHIDevice& device);
		~ShaderLibrary();

		ShaderLibrary(const ShaderLibrary&) = delete;
		ShaderLibrary& operator=(const ShaderLibrary&) = delete;

		// Loads (or returns the already loaded) shader for a virtual path, e.g. "Shaders://triangle.vert".
		// Source files are compiled at runtime; "<file>.spv" is used as a fallback when no compiler is available.
		Ref<ShaderAsset> Load(const std::string& virtualPath, const std::vector<std::string>& defines = {});

		// Pipeline whose VertexShader/FragmentShader come from the given assets.
		Ref<ReloadablePipeline> CreatePipeline(const GraphicsPipelineDesc& desc, const Ref<ShaderAsset>& vertex, const Ref<ShaderAsset>& fragment);

		// Shorthand: load both stages and build the pipeline.
		Ref<ReloadablePipeline> CreatePipeline(const GraphicsPipelineDesc& desc, const std::string& vertexPath, const std::string& fragmentPath);

		// ---- Hot reload ----

		void SetHotReloadEnabled(bool enabled) { m_HotReload = enabled; }
		bool IsHotReloadEnabled() const { return m_HotReload; }

		// Called with the absolute path of every changed file (wired to the FileWatcher by the Application).
		void OnFileChanged(const FileSystem::Path& path);

		// Recompiles every loaded shader (bound to F5 in the default application).
		void ReloadAll();

		// Main thread, once per frame: finishes async compilations and swaps shaders/pipelines.
		void Update();

		uint64 AddReloadListener(std::function<void(const ShaderReloadEvent&)> listener);
		void RemoveReloadListener(uint64 id);

	private:
		struct PendingCompile
		{
			std::weak_ptr<ShaderAsset> Asset;
			std::future<ShaderCompileResult> Result;
		};

		ShaderCompileResult CompileAsset(const ShaderAsset& asset) const;
		ShaderCompileRequest MakeRequest(const ShaderAsset& asset) const;
		bool ApplyResult(ShaderAsset& asset, ShaderCompileResult& result);
		void RebuildPipelinesUsing(const std::vector<Ref<ShaderAsset>>& assets);
		bool BuildPipeline(ReloadablePipeline& pipeline);
		void RegisterDependencies(const Ref<ShaderAsset>& asset, const std::vector<FileSystem::Path>& deps);
		void ScheduleCompile(const Ref<ShaderAsset>& asset);
		void Notify(const ShaderReloadEvent& event);
		static std::string MakeKey(const std::string& path);

	private:
		RHIDevice& m_Device;
		bool m_HotReload = true;

		std::unordered_map<std::string, std::weak_ptr<ShaderAsset>> m_Shaders;        // by virtual path (+defines)
		std::vector<std::weak_ptr<ReloadablePipeline>> m_Pipelines;
		std::unordered_map<std::string, std::vector<std::weak_ptr<ShaderAsset>>> m_DependencyMap; // file -> shaders

		// Debounce: editors often write a file several times per save.
		std::unordered_set<std::string> m_DirtyFiles;
		std::chrono::steady_clock::time_point m_LastChange;

		std::vector<PendingCompile> m_PendingCompiles;

		std::vector<std::pair<uint64, std::function<void(const ShaderReloadEvent&)>>> m_Listeners;
		uint64 m_NextListenerId = 1;
	};
}

#endif // !SHADER_LIBRARY_H__INCLUDED
