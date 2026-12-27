#ifndef SCENE_RENDERER_H__INCLUDED
#define SCENE_RENDERER_H__INCLUDED

#include <deque>
#include <functional>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include <RHI/RHI.h>
#include <Render/Shaders/ShaderLibrary.h>
#include <Render/Texture/Image.h>

#include "Scene.h"
#include "LightClusters.h"
#include "ShadowAtlas.h"
#include "ShadowCascades.h"
#include "SkyLighting.h"

namespace TNgine
{
	// What the view shows (the editor's view modes, as Unreal's): the lit scene, or what the
	// renderer works from, or what it costs.
	enum class SceneViewMode : uint32
	{
		Lit, Unlit, Wireframe, LightingOnly,
		BaseColor, Normals, Roughness, Metallic, AmbientOcclusion,
		LightComplexity, Overdraw, ShadowCascades
	};
	const char* ToString(SceneViewMode mode);

	struct SceneRenderSettings
	{
		SceneViewMode ViewMode = SceneViewMode::Lit;
		glm::vec4 ClearColor = { 0.05f, 0.06f, 0.09f, 1.0f };   // linear

		// Editor / debug cameras can bypass the scene's primary camera.
		bool OverrideCamera = false;
		glm::mat4 View = glm::mat4(1.0f);
		glm::mat4 Projection = glm::mat4(1.0f);
		glm::vec3 CameraPosition = { 0.0f, 0.0f, 0.0f };

		// Shadows of the first directional light (its CastShadows / ShadowDistance apply too).
		bool Shadows = true;
		uint32 ShadowCascadeCount = 4;
		uint32 ShadowResolution = 2048;   // per cascade; the atlas is 2x2 cascades
		// Shadows of the spot (1 map) and point lights (6 maps) in view with CastShadows, nearest
		// first: 64 maps at most (an atlas of 4x4 maps this size, 8x8 when needed). A map is drawn
		// again only when its light or something it reaches changes.
		bool LocalShadows = true;
		uint32 LocalShadowResolution = 512;
		bool SoftShadows = true;          // sun shadows: 3x3 filtered taps (false: 2x2, for slow graphics cards)

		// What it costs (RenderQuality.h sets these for a kind of computer). They only take away from
		// what the scene asks for (SceneEnvironment).
		float RenderScale = 1.0f;         // the 3D picture is drawn at this part of the size (0.5..1), then enlarged
		bool AmbientOcclusion = true;
		bool SceneReflections = true;
		bool TemporalAntiAliasing = true; // false: a scene that asks for it gets FXAA
		uint32 BloomLevels = 6;           // at most (each one is half the size of the one before)
		bool FrontToBack = false;         // solid objects nearest first: fewer pixels drawn over

		bool AntiAliasing = true;         // as the scene says (SceneEnvironment::Smoothing); false: none
		bool SingleFrame = false;         // a picture on its own (thumbnails): FXAA in place of the temporal one
		bool CaptureHdr = false;          // the target is RGBA16F and gets the scene's light as it is (reflection probes)
	};

	// The font world text is drawn with (TextRenderComponent): an SDF atlas and its glyphs, given
	// by whoever owns a font (the engine's interface font), so the scene needs no UI module.
	struct WorldTextFont
	{
		struct Glyph
		{
			float Advance = 0.0f;            // at BaseSize, pixels
			float OffsetX = 0.0f, OffsetY = 0.0f, Width = 0.0f, Height = 0.0f;   // quad from the pen (Y down)
			float U0 = 0.0f, V0 = 0.0f, U1 = 0.0f, V1 = 0.0f;
			bool Visible = false;
		};
		uint32 Atlas = 0;                    // bindless texture (0: no font, no text drawn)
		float BaseSize = 40.0f;              // the glyph metrics' size
		float LineHeight = 48.0f;            // at BaseSize
		float Ascent = 36.0f;
		float EdgeValue = 180.0f / 255.0f;   // the atlas value on the outline
		std::function<bool(uint32 codepoint, Glyph& glyph)> GetGlyph;
		std::function<float(uint32 left, uint32 right)> GetKerning;   // optional
	};

	struct SceneRenderStats
	{
		uint32 DrawCalls = 0;
		uint32 Instanced = 0;           // objects drawn as extra instances of a batch (saved draw calls)
		uint32 Entities = 0;
		uint32 ShadowDrawCalls = 0;
		uint32 Lights = 0;              // point + spot lights in view
		uint32 MostLightsPerCell = 0;   // in one cell of the light grid: the most a pixel shades
		uint32 ShadowedLights = 0;      // of them, with shadows
		uint32 LocalShadowMaps = 0;     // spot / point shadow maps drawn again this frame
		uint32 PostPasses = 0;          // bloom + tone mapping
		uint32 Particles = 0;           // drawn this frame
		uint32 TrailSegments = 0;
		uint32 TextGlyphs = 0;
		uint32 Foliage = 0;             // plants drawn
		uint32 Culled = 0;              // objects out of the camera's view: not drawn (frustum culling)
		uint32 ShadowCulled = 0;        // object draws skipped by the shadow maps (out of their reach)
	};

	// Draws every (Transform + MeshRenderer) entity of a Scene.
	// Per-frame data (camera, light, shadow cascades) and per-object data (matrices, PBR material)
	// live in bindless storage buffers; each draw only pushes a few indices.
	// The first directional light casts cascaded shadows, rendered first into a depth atlas.
	// The scene is lit in HDR (RGBA16F), then bloom and tone mapping (Scene::GetEnvironment())
	// write the final picture (through FXAA when on); debug lines are drawn last, over it.
	class SceneRenderer
	{
	public:
		SceneRenderer(RHIDevice& device, ShaderLibrary& shaders);

		// target == nullptr: current back buffer. size: render target size in pixels.
		void Render(Scene& scene, RHICommandList& cmd, RHITexture* target, Extent2D size, const SceneRenderSettings& settings = {});

		// The font for TextRenderComponents (none set: they are not drawn).
		void SetTextFont(WorldTextFont font) { m_TextFont = std::move(font); }

		const SceneRenderStats& GetStats() const { return m_Stats; }

		// Reflection probes: the six captures of a probe at `position` (each `size` pixels square), into
		// this renderer's own textures, on `cmd`. Once the GPU has done them (next frame, or after
		// WaitIdle), ReadProbe puts them together as a panorama (`width` wide).
		void CaptureProbe(Scene& scene, RHICommandList& cmd, const glm::vec3& position, uint32 size);
		bool ReadProbe(FloatImage& panorama, uint32 width);

		// Debug lines, queued for the next Render() and then cleared (call them every frame).
		// Colours are sRGB with alpha; lines are depth tested against the scene.
		void DrawLine(const glm::vec3& a, const glm::vec3& b, const glm::vec4& color);
		void DrawBox(const glm::mat4& transform, const glm::vec3& boxMin, const glm::vec3& boxMax, const glm::vec4& color);
		// Square grid on the XZ plane centred on `center` (snapped to the step), fading out at the border.
		void DrawGrid(const glm::vec3& center, float halfSize, float step, const glm::vec4& color);

		// Shape-aware helpers (editor selection, debug views):
		void DrawMeshOutline(const glm::mat4& transform, const Mesh& mesh, const glm::vec4& color);   // feature edges
		void DrawCameraFrustum(const glm::mat4& transform, float fovY, float aspect, float nearPlane, float length, const glm::vec4& color);
		void DrawDirectionalLight(const glm::mat4& transform, const glm::vec4& color);              // sun disc + rays along -Z
		void DrawPointLight(const glm::vec3& position, float range, const glm::vec4& color);        // bulb + range circle
		void DrawSpotLight(const glm::mat4& transform, float range, float outerAngle, const glm::vec4& color);   // cone along -Z
		void DrawCircle(const glm::vec3& center, const glm::vec3& axisU, const glm::vec3& axisV, float radius, const glm::vec4& color, int segments = 32);

		// Draws an entity by what it is: mesh outline, camera frustum, light symbol, or a small cross.
		// aspect: of the view, for camera frustums.
		void DrawEntityShape(Scene& scene, Entity entity, const glm::vec4& color, float aspect);

		// While on, the Draw* calls above go to an overlay drawn over the scene without depth test
		// (gizmos, handles). Turn it back off afterwards.
		void SetLinesOverlay(bool overlay) { m_Overlay = overlay; }

	private:
		struct alignas(16) LineVertex
		{
			glm::vec4 Position;
			glm::vec4 Color;
		};

		// Mirrors of the GLSL structs in Shaders/Engine/mesh.glsl (std430).
		struct alignas(16) FrameData
		{
			glm::mat4 ViewProjection;
			glm::vec4 CameraPosition;
			glm::vec4 LightDirection;   // xyz: direction the light travels, w: intensity
			glm::vec4 LightColor;       // rgb: colour, a: ambient
			glm::mat4 ShadowMatrices[kMaxShadowCascades];   // world -> light clip space
			glm::vec4 CascadeSplits;    // view depth where each cascade ends
			glm::vec4 CascadeTexels;    // world size of a shadow texel, per cascade
			glm::vec4 CameraForward;    // xyz
			glm::uvec4 Shadow;          // x: shadow atlas (0 = no shadows), y: compare sampler, z: cascades, w: texels per cascade
			glm::uvec4 Lights;          // x: light buffer, y: light count, z: light grid (LightClusters)
			glm::mat4 InverseViewProjection;   // clip -> world (the sky's view rays)
			glm::vec4 SkyTop;           // rgb sRGB, a: intensity
			glm::vec4 SkyHorizon;       // rgb sRGB, a: sun on (1) / off (0)
			glm::vec4 SkyGround;        // rgb sRGB, a: cos(sun radius)
			glm::vec4 Fog;              // rgb sRGB, a: density (0: no fog)
			glm::vec4 FogParams;        // x: start distance, y: sun intensity, z: seconds (wind)
			glm::uvec4 LocalShadows;    // x: spot / point shadow atlas (0 = none), y: tile buffer, z: tiles per row, w: texels per tile
			glm::uvec4 Sky;             // x: sky light buffer, y: sky image (0 = gradient), z: its blurred levels, w: sampler
			glm::vec4 SkyParams;        // x: reflection intensity, y: cos, z: sin of the image's turn, w: last blurred level
			glm::vec4 Clusters;         // the light grid (LightClusters::GetParams)
			glm::mat4 SteadyViewProjection;     // ViewProjection without the temporal anti-aliasing's jitter
			glm::mat4 PreviousViewProjection;   // the previous frame's (without jitter)
			glm::uvec4 Reflections;     // the previous frame: x: picture (0: no reflections of the scene), y: depth, z: point, w: linear sampler
			glm::vec4 ReflectionParams; // x, y: distance = y / (depth - x), z: the rays' length in metres
			glm::uvec4 Debug;           // x: view mode, y: 1 = cheaper sun shadow filter
			glm::uvec4 Probes;          // x: probe buffer, y: probes, z: sampler
		};

		// One map of the spot / point shadow atlas (mesh.glsl ShadowTile).
		struct alignas(16) ShadowTile
		{
			glm::mat4 ViewProjection;   // world -> the map's clip space
			glm::vec4 Params;           // x: world size of a texel 1 m away (normal offset)
		};

		struct alignas(16) LightData
		{
			glm::vec4 Position;         // xyz, w: range
			glm::vec4 Color;            // rgb, a: intensity
			glm::vec4 Direction;        // xyz: direction the light travels (spot), w: 0 point, 1 spot
			glm::vec4 Spot;             // x: cos(outer angle), y: 1 / (cos(inner) - cos(outer)), z: first shadow tile + 1 (0: none)
		};

		struct alignas(16) ObjectData
		{
			glm::mat4 Model;
			glm::mat4 Normal;           // inverse-transpose of Model (upper 3x3 used)
			glm::vec4 Color;            // base colour, sRGB + alpha
			glm::vec4 Emissive;         // rgb: sRGB colour, a: strength
			glm::vec4 Surface;          // x: metallic, y: roughness, z: normal scale, w: occlusion strength
			glm::uvec4 Textures0;       // x: base colour, y: sampler, z: normal (0 = none), w: metallic-roughness
			glm::uvec4 Textures1;       // x: occlusion, y: emissive, z: alpha mode | double-sided, w: cutoff bits
			glm::uvec4 Skin;            // x: skin vertex buffer, y: joint matrix buffer, z: first joint matrix, w: 1 = skinned
			glm::uvec4 Terrain;   // painted ground: x: paint map, y: layer buffer, z: first layer, w: layers (0: none)
			glm::uvec4 Morph;     // x: morph target buffer, y: weight buffer, z: first weight, w: weights (0: none)
		};
		static_assert(sizeof(ObjectData) == 256, "ObjectData must match mesh.glsl (std430)");

		struct PushConstants
		{
			uint32 FrameBuffer;
			uint32 ObjectBuffer;
			uint32 ObjectIndex;
			uint32 Cascade;             // shadow pass only
		};

		// Mirror of post.glsl (post-processing passes).
		struct PostConstants
		{
			uint32 Source;
			uint32 Sampler;
			uint32 Bloom;               // bloom texture (tone map pass), 0 = none
			uint32 Mode;                // tone map: ToneMapping; bloom: 1 = first downsample
			glm::vec2 TexelSize;        // of the source
			float Exposure;
			float BloomIntensity;
			float Threshold;
			// Colour grading (tone map pass).
			float Temperature;
			float Tint;
			float Contrast;
			float Saturation;
			float Vignette;
			uint32 Occlusion;           // ambient occlusion texture (tone map pass), 0 = none
			uint32 AutoExposure;        // 1 x 1 exposure texture (tone map pass), 0 = none
			uint32 Lut;                 // colour table (tone map pass), 0 = none
			float LutStrength;
			float Sharpen;
			float Padding;
		};

		// Mirror of ssao.glsl (ambient occlusion passes).
		struct AoConstants
		{
			uint32 FrameBuffer;
			uint32 Depth;
			uint32 Sampler;
			uint32 Source;
			glm::vec2 DepthTexel;
			glm::vec2 TargetTexel;
			float Radius;
			float Intensity;
		};

		// Mirror of taa.frag.
		struct TaaConstants
		{
			uint32 FrameBuffer, Color, Depth, Velocity, History, Occlusion, PointSampler, LinearSampler;
			glm::vec2 Texel, Jitter;
			float Blend;
		};

		// Mirrors of velocity.glsl.
		struct alignas(16) Motion
		{
			glm::mat4 Model;
			glm::uvec4 Pose;            // x: first joint matrix, y: first morph weight, z: morph weights
		};
		struct VelocityConstants
		{
			uint32 FrameBuffer, ObjectBuffer, ObjectIndex, MotionBuffer, MotionIndex;
		};

		struct FrameResources
		{
			Ref<RHIBuffer> Motions;     // objects that moved since the previous frame
			Ref<RHIBuffer> Probes;
			uint32 MotionCapacity = 0;
			Ref<RHIBuffer> Frame;
			Ref<RHIBuffer> Objects;
			uint32 ObjectCapacity = 0;
			Ref<RHIBuffer> Lights;
			uint32 LightCapacity = 0;
			Ref<RHIBuffer> LightGrid;   // LightClusters::GetData
			uint32 LightGridCapacity = 0;
			Ref<RHIBuffer> TerrainLayers;
			Ref<RHIBuffer> Water;
			Ref<RHIBuffer> Sky;         // SkyLighting table and harmonics
			uint32 SkyVersion = 0;      // of what it holds (m_SkyVersion)
			uint32 WaterCapacity = 0;
			uint32 TerrainLayerCapacity = 0;
			Ref<RHIBuffer> Lines;
			uint32 LineCapacity = 0;   // in vertices
			Ref<RHIBuffer> Particles;
			uint32 ParticleCapacity = 0;
			Ref<RHIBuffer> Trails;
			uint32 TrailCapacity = 0;   // in vertices
			Ref<RHIBuffer> Texts;
			uint32 TextCapacity = 0;    // in vertices
			Ref<RHIBuffer> ShadowTiles;
			Ref<RHIBuffer> Joints;      // skinning matrices of this frame
			uint32 JointCapacity = 0;
			Ref<RHIBuffer> MorphWeights;   // of this frame's morphed meshes
			uint32 MorphCapacity = 0;
		};

		// Mirror of trail.vert: one vertex of a ribbon triangle.
		struct alignas(16) TrailVertex
		{
			glm::vec4 Position;   // xyz world, w: across the ribbon (-1..1)
			glm::vec4 Color;      // linear rgb x intensity, a: alpha
			glm::vec4 Params;     // x: 1 additive / 0 alpha blended
		};

		// Mirror of text.vert: one vertex of a glyph quad.
		struct alignas(16) TextVertex
		{
			glm::vec4 Position;   // xyz world
			glm::vec4 UV;         // xy atlas
			glm::vec4 Color;      // linear rgb x intensity, a: alpha
		};

		// Mirror of particles.vert.
		struct alignas(16) ParticleData
		{
			glm::vec4 PositionSize;
			glm::vec4 Color;
			glm::vec4 Params;   // rotation, intensity, additive
		};

		void EnsureDepth(Extent2D size);
		void EnsureHdr(Extent2D size);
		void UpdateSky(const SceneEnvironment& environment, FrameResources& frame, FrameData& frameData);
		uint32 UpdateExposure(RHICommandList& cmd, const SceneEnvironment& environment);   // -> its texture (0: off)
		void RenderBloom(RHICommandList& cmd, const SceneEnvironment& environment, uint32 levels);
		void EnsureShadowMap(uint32 resolution);
		void EnsureObjectCapacity(FrameResources& frame, uint32 count);

	private:
		RHIDevice& m_Device;
		Ref<ReloadablePipeline> m_Pipeline;
		Ref<ReloadablePipeline> m_PipelineTwoSided;       // double-sided materials (no culling)
		Ref<ReloadablePipeline> m_WireframePipeline;      // view modes: the edges of the triangles
		Ref<ReloadablePipeline> m_OverdrawPipeline;       // every layer added up, nothing hidden
		Ref<ReloadablePipeline> m_BlendPipeline;          // see-through materials (blended, no depth writes)
		Ref<ReloadablePipeline> m_BlendPipelineTwoSided;
		Ref<ReloadablePipeline> m_ShadowPipeline;
		Ref<ReloadablePipeline> m_ShadowMaskPipeline;     // cut-out casters (alpha tested, both faces)
		Ref<ReloadablePipeline> m_BloomDownPipeline;
		Ref<ReloadablePipeline> m_BloomUpPipeline;
		Ref<ReloadablePipeline> m_TonemapPipeline;      // into the target (shares the debug lines pass)
		Ref<ReloadablePipeline> m_TonemapLdrPipeline;   // into m_LdrColor, before FXAA
		Ref<ReloadablePipeline> m_TonemapHdrPipeline;   // into an RGBA16F target, the light as it is (probe captures)
		Ref<RHITexture> m_ProbeFaces[6];
		// Baked probes in use: their maps, by file, made again when the probe is baked again.
		struct ProbeMap { SkyLighting::EnvironmentMap Map; uint32 Version = 0; bool Failed = false; };
		std::unordered_map<std::string, ProbeMap> m_ProbeMaps;
		struct alignas(16) ProbeData
		{
			glm::vec4 Min;              // xyz: the box, w: blend distance
			glm::vec4 Max;              // xyz, w: intensity
			glm::vec4 Center;           // xyz: where it was captured, w: its last blurred level
			glm::uvec4 Texture;         // x: its blurred panorama
		};
		std::vector<ProbeData> m_ProbeData;
		Ref<ReloadablePipeline> m_FxaaPipeline;
		Ref<ReloadablePipeline> m_UpscalePipeline;      // the finished smaller picture onto the target
		Ref<RHITexture> m_ScaledOutput;                 // that picture (RenderScale under 1)
		// Temporal anti-aliasing: the picture of the previous frames and this one's, in turn.
		Ref<ReloadablePipeline> m_VelocityPipeline;
		Ref<ReloadablePipeline> m_TaaPipeline;
		Ref<RHITexture> m_Velocity;
		Ref<RHITexture> m_History[2];
		uint32 m_HistoryIndex = 0;
		bool m_HistoryValid = false;
		uint32 m_JitterIndex = 0;
		const Scene* m_LastScene = nullptr;
		glm::mat4 m_LastViewProjection = glm::mat4(1.0f);
		glm::vec3 m_LastCameraPosition = glm::vec3(0.0f);
		glm::vec3 m_LastCameraForward = glm::vec3(0.0f);
		struct LastPose                               // of an object drawn in the previous frame
		{
			glm::mat4 Model;
			const Mesh* MeshAsset;
			uint32 FirstJoint, Joints, FirstMorph, Morphs;   // in m_LastJoints, m_LastMorphs
		};
		std::unordered_map<uint32, LastPose> m_LastPoses, m_Poses;   // by entity handle
		std::vector<glm::mat4> m_LastJoints;
		std::vector<Motion> m_Motions;
		// The previous frame, for the reflections: kept by drawing this one in other textures.
		Ref<RHITexture> m_LastColor, m_LastDepth;
		Ref<RHITexture> m_SpareColor, m_SpareDepth;
		uint32 m_NoiseIndex = 0;
		RHITexture* m_SceneColor = nullptr;           // what bloom, exposure and tone mapping read
		Ref<RHISampler> m_PostSampler;
		Ref<RHITexture> m_HdrColor;                  // the scene, lit, before tone mapping
		Ref<RHITexture> m_LdrColor;                  // tone-mapped, before FXAA (target format)
		std::vector<Ref<RHITexture>> m_BloomChain;   // half, quarter, ... resolution
		Ref<RHITexture> m_Occlusion;                 // ambient occlusion, half resolution: raw
		Ref<RHITexture> m_OcclusionBlurred;          // and blurred
		Ref<RHISampler> m_PointSampler;              // depth reads (not filtered)
		Ref<ReloadablePipeline> m_OcclusionPipeline;
		Ref<ReloadablePipeline> m_OcclusionBlurPipeline;
		Ref<RHISampler> m_ShadowSampler;
		Ref<RHITexture> m_ShadowMap;   // 2x2 atlas of cascades
		Ref<RHITexture> m_LocalShadowMap;   // atlas of spot / point light maps, kept from frame to frame
		ShadowAtlas m_ShadowAtlas;
		Ref<ReloadablePipeline> m_ShadowClearPipeline;   // one map of the atlas back to "nothing in the way"
		LightClusters m_LightClusters;
		std::vector<LightClusters::Light> m_ClusterLights;   // as m_LightData
		uint64 m_FrameNumber = 0;
		Ref<ReloadablePipeline> m_LinePipeline;
		Ref<ReloadablePipeline> m_ParticlePipeline;
		Ref<ReloadablePipeline> m_SkyPipeline;
		// The sky's light: made again when the environment changes.
		std::vector<glm::vec4> m_SkyData;
		std::vector<float> m_SkyKey;                  // the settings the table was made for
		uint32 m_SkyVersion = 0;
		std::string m_SkyImagePath;
		SkyLighting::EnvironmentMap m_SkyImage;
		Ref<RHISampler> m_SkySampler;                 // around the horizon, clamped at the poles
		std::string m_LutPath;
		Ref<RHITexture> m_Lut;
		// Automatic exposure: last frame's value and this one's, in turn.
		Ref<ReloadablePipeline> m_ExposurePipeline;
		Ref<RHITexture> m_Exposure[2];
		uint32 m_ExposureIndex = 0;
		bool m_ExposureValid = false;
		float m_ExposureTime = 0.0f;
		std::vector<ParticleData> m_Particles;
		std::vector<TrailVertex> m_TrailVertices;
		Ref<ReloadablePipeline> m_TrailPipeline;
		std::vector<TextVertex> m_TextVertices;
		Ref<ReloadablePipeline> m_TextPipeline;
		WorldTextFont m_TextFont;
		struct MorphWeight { uint32 Offset; float Weight; };   // mirror of mesh.glsl
		std::vector<MorphWeight> m_MorphWeights;      // this frame's, all morphed meshes
		std::vector<MorphWeight> m_LastMorphs;
		std::vector<glm::mat4> m_Joints;              // this frame's skinning matrices, all skinned meshes
		Ref<ReloadablePipeline> m_OverlayLinePipeline;
		std::vector<LineVertex> m_Lines;
		std::vector<LineVertex> m_OverlayLines;
		bool m_Overlay = false;
		Ref<RHISampler> m_Sampler;
		Ref<RHITexture> m_Depth;
		std::deque<FrameResources> m_Frames;   // (a deque: growing keeps the others where they are)
		uint64 m_LastFrameIndex = ~0ull;
		uint32 m_PassInFrame = 0;
		void EnsureFrames(uint32 passes);
		std::vector<ObjectData> m_Objects;
		// Foliage: its instances as a GPU buffer of objects, made again when what they follow changes.
		void UpdateFoliage(Scene& scene);
		// Mirror of water.glsl.
		struct WaterData
		{
			glm::vec4 Origin, Placement, Shallow, Deep, Waves;
			glm::uvec4 Scene;
			glm::vec4 Target;
		};
		std::vector<WaterData> m_Water;
		Ref<ReloadablePipeline> m_WaterPipeline;
		struct FoliageDraw { const FoliageComponent::Type* Type; glm::mat4 World; };
		std::vector<FoliageDraw> m_Foliage;
		struct TerrainLayerData
		{
			glm::vec4 Color;    // rgb: sRGB, a: roughness
			glm::vec4 Params;   // x: texture index (uint bits), y: layer UV per mesh UV, z: paint map UV per mesh UV, w: metres per mesh UV
		};
		std::vector<TerrainLayerData> m_TerrainLayers;
		std::vector<LightData> m_LightData;
		SceneRenderStats m_Stats;
	};
}

#endif // !SCENE_RENDERER_H__INCLUDED
