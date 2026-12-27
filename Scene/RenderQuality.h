#ifndef RENDER_QUALITY_H__INCLUDED
#define RENDER_QUALITY_H__INCLUDED

#include <string_view>

#include <RHI/RHI.h>

#include "SceneRenderer.h"

namespace TNgine
{
	enum class QualityLevel : uint32 { Auto, Low, Medium, High };

	inline constexpr float kSmallestRenderScale = 0.5f;

	// What a computer can afford. High draws everything a scene asks for; the others leave out or
	// shrink what costs most on a processor's own graphics (Low: Intel HD / UHD Graphics).
	//
	//   SceneRenderSettings settings;
	//   Application::Get().GetRenderQuality().Apply(settings);
	struct RenderQuality
	{
		QualityLevel Level = QualityLevel::High;
		float RenderScale = 1.0f;         // of the 3D picture (the interface stays at full size)
		uint32 ShadowCascades = 4;
		uint32 ShadowResolution = 2048;   // per cascade
		uint32 LocalShadowResolution = 512;
		bool SoftShadows = true;
		bool AmbientOcclusion = true;
		bool SceneReflections = true;
		bool TemporalAntiAliasing = true;
		uint32 BloomLevels = 6;
		bool FrontToBack = false;
		float PhysicsTime = 0.012f;       // seconds of physics per frame at most (PhysicsWorld::MaxStepTime)

		// The settings of a level (Auto: High's).
		static RenderQuality Get(QualityLevel level);
		void Apply(SceneRenderSettings& settings) const;
	};

	// Auto -> the level that suits this graphics card; the others stay as they are.
	QualityLevel ResolveQuality(QualityLevel wanted, const RHIAdapterInfo& adapter);

	const char* ToString(QualityLevel level);
	QualityLevel QualityLevelFromString(std::string_view name, QualityLevel fallback = QualityLevel::Auto);

	// The size the 3D picture is drawn at for a target of this size.
	Extent2D ScaledSize(Extent2D target, float scale);
}

#endif // !RENDER_QUALITY_H__INCLUDED
