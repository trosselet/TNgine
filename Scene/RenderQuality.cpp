#include "RenderQuality.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace TNgine
{
	RenderQuality RenderQuality::Get(QualityLevel level)
	{
		RenderQuality quality;
		quality.Level = level == QualityLevel::Auto ? QualityLevel::High : level;
		if (level == QualityLevel::Medium)
		{
			quality.ShadowCascades = 3;
			quality.ShadowResolution = 1024;
			quality.SceneReflections = false;
			quality.FrontToBack = true;
		}
		else if (level == QualityLevel::Low)
		{
			quality.RenderScale = 0.75f;
			quality.ShadowCascades = 2;
			quality.ShadowResolution = 1024;
			quality.LocalShadowResolution = 256;
			quality.SoftShadows = false;
			quality.AmbientOcclusion = false;
			quality.SceneReflections = false;
			quality.TemporalAntiAliasing = false;
			quality.BloomLevels = 3;
			quality.FrontToBack = true;
			quality.PhysicsTime = 0.008f;
		}
		return quality;
	}

	void RenderQuality::Apply(SceneRenderSettings& settings) const
	{
		settings.RenderScale = RenderScale;
		settings.ShadowCascadeCount = ShadowCascades;
		settings.ShadowResolution = ShadowResolution;
		settings.LocalShadowResolution = LocalShadowResolution;
		settings.SoftShadows = SoftShadows;
		settings.AmbientOcclusion = AmbientOcclusion;
		settings.SceneReflections = SceneReflections;
		settings.TemporalAntiAliasing = TemporalAntiAliasing;
		settings.BloomLevels = BloomLevels;
		settings.FrontToBack = FrontToBack;
	}

	QualityLevel ResolveQuality(QualityLevel wanted, const RHIAdapterInfo& adapter)
	{
		if (wanted != QualityLevel::Auto) return wanted;
		switch (adapter.Type)
		{
		case AdapterType::CPU:
		case AdapterType::Virtual:
			return QualityLevel::Low;
		case AdapterType::Integrated:
		{
			// "Intel(R) HD Graphics 520", "Intel(R) UHD Graphics 620": Low. Iris, Radeon, Apple: Medium.
			constexpr uint32 kIntel = 0x8086;
			return adapter.VendorID == kIntel && adapter.Name.find("HD Graphics") != std::string::npos ? QualityLevel::Low : QualityLevel::Medium;
		}
		default:
			return QualityLevel::High;
		}
	}

	const char* ToString(QualityLevel level)
	{
		switch (level)
		{
		case QualityLevel::Auto: return "auto";
		case QualityLevel::Low: return "low";
		case QualityLevel::Medium: return "medium";
		case QualityLevel::High: return "high";
		}
		return "auto";
	}

	QualityLevel QualityLevelFromString(std::string_view name, QualityLevel fallback)
	{
		std::string lower(name);
		std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		for (QualityLevel level : { QualityLevel::Auto, QualityLevel::Low, QualityLevel::Medium, QualityLevel::High })
		{
			if (lower == ToString(level)) return level;
		}
		return fallback;
	}

	Extent2D ScaledSize(Extent2D target, float scale)
	{
		if (target.Width == 0 || target.Height == 0) return target;
		scale = std::clamp(scale, kSmallestRenderScale, 1.0f);
		const auto side = [scale](uint32 size) { return std::max(static_cast<uint32>(static_cast<float>(size) * scale + 0.5f), 1u); };
		return { side(target.Width), side(target.Height) };
	}
}
