#include "ShaderLibrary.h"

#include <Core/Utils/Utils.hpp>
#include <Platform/FileSystem/VirtualFileSystem.h>

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace fs = std::filesystem;

namespace
{
	constexpr auto kDebounce = std::chrono::milliseconds(120);
}

TNgine::ShaderLibrary::ShaderLibrary(RHIDevice& device) : m_Device(device)
{
}

TNgine::ShaderLibrary::~ShaderLibrary()
{
	// Never leave detached compiler processes behind.
	for (PendingCompile& pending : m_PendingCompiles)
	{
		if (pending.Result.valid())
		{
			pending.Result.wait();
		}
	}
}

std::string TNgine::ShaderLibrary::MakeKey(const std::string& path)
{
	std::string key = fs::path(path).lexically_normal().generic_string();
#if defined(TNGINE_OS_WINDOWS) || defined(TNGINE_OS_MAC)
	// Case-insensitive file systems.
	std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
#endif
	return key;
}

TNgine::ShaderCompileRequest TNgine::ShaderLibrary::MakeRequest(const ShaderAsset& asset) const
{
	ShaderCompileRequest request;
	request.SourcePath = asset.m_DiskPath;
	request.Stage = asset.m_Stage;
	request.Target = m_Device.GetShaderFormat();
	request.Defines = asset.m_Defines;
#if defined(TNGINE_DEBUG)
	request.DebugInfo = true;   // readable shaders in RenderDoc / Nsight
	request.Optimize = false;
#endif
	return request;
}

TNgine::ShaderCompileResult TNgine::ShaderLibrary::CompileAsset(const ShaderAsset& asset) const
{
	if (!asset.m_DiskPath.Empty() && ShaderCompiler::IsAvailable(m_Device.GetShaderFormat()))
	{
		return ShaderCompiler::Compile(MakeRequest(asset));
	}

	// No compiler (shipping build / no SDK): use bytecode compiled at build time.
	ShaderCompileResult result;
	const std::string fallback = asset.m_VirtualPath + ".spv";
	if (FileSystem::VirtualFileSystem::Instance().ReadAll(fallback, result.ByteCode))
	{
		result.Success = true;
		if (auto disk = FileSystem::VirtualFileSystem::Instance().ResolveDiskPath(fallback))
		{
			result.Dependencies.push_back(*disk);
		}
	}
	else
	{
		result.Log = "no shader compiler available and no precompiled " + fallback;
	}
	return result;
}

TNgine::Ref<TNgine::ShaderAsset> TNgine::ShaderLibrary::Load(const std::string& virtualPath, const std::vector<std::string>& defines)
{
	std::string cacheKey = virtualPath;
	for (const std::string& d : defines) cacheKey += "|" + d;

	if (auto it = m_Shaders.find(cacheKey); it != m_Shaders.end())
	{
		if (Ref<ShaderAsset> existing = it->second.lock())
		{
			return existing;
		}
	}

	auto asset = std::make_shared<ShaderAsset>();
	asset->m_VirtualPath = virtualPath;
	asset->m_Defines = defines;
	asset->m_Stage = ShaderCompiler::StageFromExtension(FileSystem::Path(virtualPath));

	if (auto disk = FileSystem::VirtualFileSystem::Instance().ResolveDiskPath(virtualPath))
	{
		asset->m_DiskPath = *disk;
	}
	else if (!FileSystem::VirtualFileSystem::Instance().Exists(virtualPath + ".spv"))
	{
		CLOG_ERROR("[Shaders] '{}' not found", virtualPath);
		return nullptr;
	}

	ShaderCompileResult result = CompileAsset(*asset);

	if (!result.Success && !asset->m_DiskPath.Empty())
	{
		CLOG_ERROR("[Shaders] {} failed to compile:\n{}", virtualPath, result.Log);

		// Try the build-time bytecode so the app can still start.
		ShaderCompileResult fallback;
		if (FileSystem::VirtualFileSystem::Instance().ReadAll(virtualPath + ".spv", fallback.ByteCode))
		{
			fallback.Success = true;
			fallback.Dependencies = result.Dependencies;
			CLOG_WARN("[Shaders] using precompiled {}.spv until the source is fixed", virtualPath);
			result = std::move(fallback);
		}
	}

	m_Shaders[cacheKey] = asset;
	RegisterDependencies(asset, result.Dependencies);

	if (!ApplyResult(*asset, result))
	{
		// Keep the asset registered anyway: fixing the file will hot reload it.
		CLOG_ERROR("[Shaders] {} is not usable yet", virtualPath);
	}
	else
	{
		CLOG_INFO("[Shaders] loaded {}{}", virtualPath, result.FromCache ? " (cache)" : "");
	}

	return asset;
}

bool TNgine::ShaderLibrary::ApplyResult(ShaderAsset& asset, ShaderCompileResult& result)
{
	if (!result.Success)
	{
		return false;
	}

	ShaderDesc desc;
	desc.Stage = asset.m_Stage;
	desc.ByteCode = std::move(result.ByteCode);
	desc.DebugName = asset.m_VirtualPath;

	Ref<RHIShader> shader = m_Device.CreateShader(desc);
	if (!shader)
	{
		return false;
	}

	// The previous RHI shader is released here; the backend defers its destruction
	// until no in-flight frame uses it.
	asset.m_Shader = std::move(shader);
	++asset.m_Version;
	return true;
}

void TNgine::ShaderLibrary::RegisterDependencies(const Ref<ShaderAsset>& asset, const std::vector<FileSystem::Path>& deps)
{
	// Remove old links (an #include may have been added or removed).
	for (const std::string& key : asset->m_Dependencies)
	{
		auto it = m_DependencyMap.find(key);
		if (it != m_DependencyMap.end())
		{
			std::erase_if(it->second, [&](const std::weak_ptr<ShaderAsset>& w)
			{
				Ref<ShaderAsset> locked = w.lock();
				return !locked || locked == asset;
			});
		}
	}
	asset->m_Dependencies.clear();

	std::vector<FileSystem::Path> all = deps;
	if (!asset->m_DiskPath.Empty())
	{
		all.push_back(asset->m_DiskPath);
	}

	for (const FileSystem::Path& dep : all)
	{
		const std::string key = MakeKey(dep.String());
		if (std::find(asset->m_Dependencies.begin(), asset->m_Dependencies.end(), key) != asset->m_Dependencies.end())
		{
			continue;
		}
		asset->m_Dependencies.push_back(key);
		m_DependencyMap[key].push_back(asset);
	}
}

TNgine::Ref<TNgine::ReloadablePipeline> TNgine::ShaderLibrary::CreatePipeline(const GraphicsPipelineDesc& desc, const std::string& vertexPath, const std::string& fragmentPath)
{
	Ref<ShaderAsset> vs = Load(vertexPath);
	Ref<ShaderAsset> fs = fragmentPath.empty() ? nullptr : Load(fragmentPath);
	return CreatePipeline(desc, vs, fs);
}

TNgine::Ref<TNgine::ReloadablePipeline> TNgine::ShaderLibrary::CreatePipeline(const GraphicsPipelineDesc& desc, const Ref<ShaderAsset>& vertex, const Ref<ShaderAsset>& fragment)
{
	if (!vertex)
	{
		CLOG_ERROR("[Shaders] CreatePipeline '{}': vertex shader missing", desc.DebugName);
		return nullptr;
	}

	auto pipeline = std::make_shared<ReloadablePipeline>();
	pipeline->m_Desc = desc;
	pipeline->m_VertexShader = vertex;
	pipeline->m_FragmentShader = fragment;

	BuildPipeline(*pipeline);

	m_Pipelines.push_back(pipeline);
	return pipeline;
}

bool TNgine::ShaderLibrary::BuildPipeline(ReloadablePipeline& pipeline)
{
	if (!pipeline.m_VertexShader || !pipeline.m_VertexShader->IsValid())
	{
		return false;
	}
	if (pipeline.m_FragmentShader && !pipeline.m_FragmentShader->IsValid())
	{
		return false;
	}

	GraphicsPipelineDesc desc = pipeline.m_Desc;
	desc.VertexShader = pipeline.m_VertexShader->Get();
	desc.FragmentShader = pipeline.m_FragmentShader ? pipeline.m_FragmentShader->Get() : nullptr;

	Ref<RHIPipeline> rebuilt = m_Device.CreateGraphicsPipeline(desc);
	if (!rebuilt)
	{
		return false;
	}

	pipeline.m_Pipeline = std::move(rebuilt);
	++pipeline.m_Version;
	return true;
}

void TNgine::ShaderLibrary::RebuildPipelinesUsing(const std::vector<Ref<ShaderAsset>>& assets)
{
	std::erase_if(m_Pipelines, [](const std::weak_ptr<ReloadablePipeline>& w) { return w.expired(); });

	for (const std::weak_ptr<ReloadablePipeline>& weak : m_Pipelines)
	{
		Ref<ReloadablePipeline> pipeline = weak.lock();
		if (!pipeline)
		{
			continue;
		}

		const bool uses = std::any_of(assets.begin(), assets.end(), [&](const Ref<ShaderAsset>& asset)
		{
			return pipeline->m_VertexShader == asset || pipeline->m_FragmentShader == asset;
		});
		if (!uses)
		{
			continue;
		}

		if (BuildPipeline(*pipeline))
		{
			CLOG_INFO("[Shaders] pipeline '{}' rebuilt (v{})", pipeline->m_Desc.DebugName, pipeline->m_Version);
		}
		else
		{
			CLOG_ERROR("[Shaders] pipeline '{}' rebuild failed, keeping previous version", pipeline->m_Desc.DebugName);
		}
	}
}

void TNgine::ShaderLibrary::OnFileChanged(const FileSystem::Path& path)
{
	if (!m_HotReload)
	{
		return;
	}

	const std::string key = MakeKey(path.String());
	if (m_DependencyMap.find(key) == m_DependencyMap.end())
	{
		return;
	}

	m_DirtyFiles.insert(key);
	m_LastChange = std::chrono::steady_clock::now();
}

void TNgine::ShaderLibrary::ReloadAll()
{
	for (auto& [path, weak] : m_Shaders)
	{
		if (Ref<ShaderAsset> asset = weak.lock())
		{
			ScheduleCompile(asset);
		}
	}
}

void TNgine::ShaderLibrary::ScheduleCompile(const Ref<ShaderAsset>& asset)
{
	// Already compiling: the newer request will be picked up by the next change event.
	for (const PendingCompile& pending : m_PendingCompiles)
	{
		if (pending.Asset.lock() == asset)
		{
			return;
		}
	}

	CLOG_INFO("[Shaders] recompiling {}...", asset->m_VirtualPath);

	// Compile off the main thread: the game keeps running while glslc works.
	ShaderCompileRequest request = MakeRequest(*asset);
	const bool canCompile = !asset->m_DiskPath.Empty() && ShaderCompiler::IsAvailable(request.Target);

	PendingCompile pending;
	pending.Asset = asset;

	if (canCompile)
	{
		pending.Result = std::async(std::launch::async, [request]() { return ShaderCompiler::Compile(request); });
	}
	else
	{
		std::promise<ShaderCompileResult> promise;
		promise.set_value(CompileAsset(*asset));
		pending.Result = promise.get_future();
	}

	m_PendingCompiles.push_back(std::move(pending));
}

void TNgine::ShaderLibrary::Update()
{
	// 1) Debounced file changes -> schedule compilations.
	if (!m_DirtyFiles.empty() && std::chrono::steady_clock::now() - m_LastChange >= kDebounce)
	{
		std::unordered_set<ShaderAsset*> scheduled;

		for (const std::string& file : m_DirtyFiles)
		{
			auto it = m_DependencyMap.find(file);
			if (it == m_DependencyMap.end())
			{
				continue;
			}

			for (const std::weak_ptr<ShaderAsset>& weak : it->second)
			{
				if (Ref<ShaderAsset> asset = weak.lock(); asset && scheduled.insert(asset.get()).second)
				{
					ScheduleCompile(asset);
				}
			}
		}

		m_DirtyFiles.clear();
	}

	// 2) Finished compilations -> swap shaders, then rebuild each affected pipeline once.
	std::vector<Ref<ShaderAsset>> reloaded;

	for (auto it = m_PendingCompiles.begin(); it != m_PendingCompiles.end();)
	{
		if (it->Result.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
		{
			++it;
			continue;
		}

		ShaderCompileResult result = it->Result.get();
		Ref<ShaderAsset> asset = it->Asset.lock();
		it = m_PendingCompiles.erase(it);

		if (!asset)
		{
			continue;
		}

		// Includes may have changed: refresh what we watch.
		if (!result.Dependencies.empty())
		{
			RegisterDependencies(asset, result.Dependencies);
		}

		ShaderReloadEvent event;
		event.Path = asset->m_VirtualPath;
		event.Log = result.Log;

		if (ApplyResult(*asset, result))
		{
			event.Success = true;
			CLOG_INFO("[Shaders] {} reloaded (v{})", asset->m_VirtualPath, asset->m_Version);
			reloaded.push_back(asset);
		}
		else
		{
			CLOG_ERROR("[Shaders] {} failed to compile, keeping previous version:\n{}", asset->m_VirtualPath, result.Log);
		}

		Notify(event);
	}

	if (!reloaded.empty())
	{
		RebuildPipelinesUsing(reloaded);
	}
}

uint64 TNgine::ShaderLibrary::AddReloadListener(std::function<void(const ShaderReloadEvent&)> listener)
{
	const uint64 id = m_NextListenerId++;
	m_Listeners.emplace_back(id, std::move(listener));
	return id;
}

void TNgine::ShaderLibrary::RemoveReloadListener(uint64 id)
{
	std::erase_if(m_Listeners, [id](const auto& entry) { return entry.first == id; });
}

void TNgine::ShaderLibrary::Notify(const ShaderReloadEvent& event)
{
	for (auto& [id, listener] : m_Listeners)
	{
		listener(event);
	}
}
