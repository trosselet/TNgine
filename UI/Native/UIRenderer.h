#ifndef UI_RENDERER_H__INCLUDED
#define UI_RENDERER_H__INCLUDED

#include <vector>

#include <RHI/RHI.h>
#include <Render/Shaders/ShaderLibrary.h>

#include "DrawList.h"

namespace TNgine::UI
{
	// Draws a DrawList on top of the back buffer, RHI only (works on every backend).
	//
	// Cached: the UI is kept in a texture and put over the frame in one draw. Only what changed is
	// drawn again: each element (quad) has a fingerprint, and the elements that appeared, went or
	// changed since the last frame make a damaged rectangle; that rectangle alone is cleared and
	// redrawn (with only the commands that reach it). A frame where nothing changed draws nothing
	// into the cache. Live images (a viewport redrawn every frame) leave a hole in the cache and
	// are drawn under it every frame.
	class UIRenderer
	{
	public:
		UIRenderer(RHIDevice& device, ShaderLibrary& shaders);

		void Render(const DrawList& drawList, RHICommandList& cmd);

		struct Stats
		{
			uint32 Frames = 0;           // since the last reset (every 120 frames)
			uint32 Redraws = 0;          // of them, frames that drew into the cache (all or a part)
			uint32 FullRedraws = 0;      // of them, the whole UI
			double DamagedArea = 0.0;    // summed share of the screen redrawn
			uint32 LastRedraws = 0;      // the previous window of 120 frames
			uint32 LastFullRedraws = 0;
			uint32 LastFrames = 0;
			float LastDamagedShare = 0.0f;   // average share of the screen redrawn per frame
			bool Cached = true;          // off: drawn straight to the screen every frame
		};
		const Stats& GetStats() const { return m_Stats; }
		void SetCaching(bool enabled) { m_Stats.Cached = enabled; m_CacheValid = false; }
		void Invalidate() { m_CacheValid = false; }   // something the cache shows changed (a texture)

	private:
		struct FrameBuffers
		{
			Ref<RHIBuffer> Vertices;
			Ref<RHIBuffer> Indices;
		};

		struct PushConstants
		{
			float32 ScreenSize[2];
			uint32 Sampler;
			uint32 Flags;
		};

		struct CompositeConstants
		{
			uint32 Source;
			uint32 Sampler;
			uint32 Padding[14];   // the post-processing layout's size (fullscreen.vert reads nothing)
		};

		// An element's fingerprint and where it lands (clipped), for the damaged rectangle.
		struct QuadKey
		{
			uint64 Hash = 0;
			Rect Box;
		};

		bool SameAsLast(const DrawList& drawList) const;
		void ComputeQuads(const DrawList& drawList, std::vector<QuadKey>& out) const;
		void DrawCommands(const DrawList& drawList, RHICommandList& cmd, bool live, uint32 flags);
		void DrawCommandRange(const DrawList& drawList, RHICommandList& cmd, size_t index, uint32 flags, const Rect* within = nullptr);

	private:
		RHIDevice& m_Device;
		Ref<ReloadablePipeline> m_Pipeline;            // straight to the screen (live images, cache off)
		Ref<ReloadablePipeline> m_CachePipeline;       // into the cache, premultiplied
		Ref<ReloadablePipeline> m_HolePipeline;        // a live image's hole in the cache
		Ref<ReloadablePipeline> m_CompositePipeline;   // the cache over the frame
		Ref<RHISampler> m_Sampler;
		std::vector<FrameBuffers> m_Frames;

		Ref<RHITexture> m_Cache;
		bool m_CacheValid = false;
		uint32 m_FramesSinceRedraw = 0;
		std::vector<UIVertex> m_LastVertices;
		std::vector<uint32> m_LastIndices;
		std::vector<UIDrawCmd> m_LastCommands;
		Vec2 m_LastSize;
		std::vector<QuadKey> m_LastQuads;   // sorted by hash
		std::vector<QuadKey> m_Quads;
		Stats m_Stats;
	};
}

#endif // !UI_RENDERER_H__INCLUDED
