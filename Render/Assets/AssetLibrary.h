#ifndef ASSET_LIBRARY_H__INCLUDED
#define ASSET_LIBRARY_H__INCLUDED

#include <algorithm>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <RHI/RHITypes.h>

namespace TNgine
{
	// Named assets: scene files and scripts refer to assets by name ("cube",
	// "Textures://bricks.png", "Models://Table/table.gltf#0.0"), never by pointer.
	//
	// An optional loader is called when an unknown name is asked for (load on demand,
	// e.g. a scene that uses a model which is not loaded yet). What it returns is registered.
	template<typename T>
	class AssetLibrary
	{
	public:
		using Loader = std::function<Ref<T>(std::string_view name)>;

		void Register(const std::string& name, Ref<T> asset) { m_Assets[name] = std::move(asset); }
		void Remove(const std::string& name) { m_Assets.erase(name); }
		void SetLoader(Loader loader) { m_Loader = std::move(loader); }

		bool Contains(std::string_view name) const { return m_Assets.find(std::string(name)) != m_Assets.end(); }

		Ref<T> Get(std::string_view name) const
		{
			if (auto it = m_Assets.find(std::string(name)); it != m_Assets.end())
			{
				return it->second;
			}
			if (!m_Loader || name.empty())
			{
				return nullptr;
			}

			// The loader may register the asset itself (and others with it): look again after.
			Ref<T> loaded = m_Loader(name);
			if (auto it = m_Assets.find(std::string(name)); it != m_Assets.end())
			{
				return it->second;
			}
			if (loaded)
			{
				m_Assets[std::string(name)] = loaded;
			}
			return loaded;
		}

		// Reverse lookup (serialization). Empty if the asset was not registered.
		std::string FindName(const Ref<T>& asset) const
		{
			if (!asset) return {};
			for (const auto& [name, registered] : m_Assets)
			{
				if (registered == asset) return name;
			}
			return {};
		}

		// Sorted, for stable editor lists.
		std::vector<std::string> GetNames() const
		{
			std::vector<std::string> names;
			names.reserve(m_Assets.size());
			for (const auto& [name, asset] : m_Assets) names.push_back(name);
			std::sort(names.begin(), names.end());
			return names;
		}

		size_t Size() const { return m_Assets.size(); }

	private:
		// Mutable: Get() is logically const even when it loads on demand.
		mutable std::unordered_map<std::string, Ref<T>> m_Assets;
		Loader m_Loader;
	};
}

#endif // !ASSET_LIBRARY_H__INCLUDED
