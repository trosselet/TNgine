#include "EditorLayer.h"

#include <algorithm>
#include <cmath>
#include <format>

#include <Core/Utils/Profiler.h>
#include <Engine/Application.h>
#include <UI/Native/UIRenderer.h>

using namespace TNgine;

// ------------------------------------------------------------------------------------------------
// Profiler window: where each frame's CPU time goes (Unity's Profiler, CPU part)
// ------------------------------------------------------------------------------------------------

namespace
{
	// A steady colour per section name (known ones first, the rest from a small palette).
	UI::Color SectionColor(const std::string& name)
	{
		struct Known { const char* Name; uint32 Hex; };
		static const Known known[] = {
			{ "Scripts", 0x5B9BF0 }, { "Physics", 0xF0A05B }, { "Animation", 0xC77DF0 }, { "Particles", 0xF06BA8 },
			{ "Audio", 0x5CD6A9 }, { "Scene render", 0xE8D45A }, { "UI", 0x8FA3BF }, { "Wait for GPU", 0x3E6E8E },
			{ "Present", 0x7A6A9A },
		};
		for (const Known& k : known)
		{
			if (name == k.Name) return UI::Color::Hex(k.Hex);
		}
		static const uint32 palette[] = { 0x6BD0E8, 0xB0E86B, 0xE8846B, 0xA88BE8, 0xE8C46B };
		size_t hash = 0;
		for (char c : name) hash = hash * 31 + static_cast<unsigned char>(c);
		return UI::Color::Hex(palette[hash % std::size(palette)]);
	}
}

void EditorLayer::DrawProfilerWindow(UI::Context& ui)
{
	if (!m_ShowProfiler) return;

	UI::WindowOptions options;
	options.Position = { 560.0f, 90.0f };
	options.Width = 560.0f;
	options.MaxHeight = 640.0f;
	if (!BeginPanel(ui, "Profiler", &m_ShowProfiler, options)) return;

	Profiler& profiler = Profiler::Get();
	const std::vector<Profiler::Summary> summary = profiler.Summarize();
	const std::vector<std::string>& names = profiler.GetSectionNames();

	// ---- Header: the frame now, pause / clear ----
	ui.BeginRow();
	if (!summary.empty() && profiler.GetFrameCount() > 0)
	{
		const Profiler::Summary& frame = summary[0];
		ui.Text(std::format("{:.2f} ms", frame.Last), 17.0f, ui.GetTheme().Text);
		ui.LabelDim(std::format("avg {:.2f}  max {:.2f}  ({:.0f} FPS)", frame.Average, frame.Max, frame.Average > 0.0f ? 1000.0f / frame.Average : 0.0f));
	}
	else
	{
		ui.LabelDim("No frame yet");
	}
	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	if (ui.Button(profiler.IsPaused() ? "Resume###profiler_pause" : "Pause###profiler_pause", { .Height = 24.0f })) profiler.SetPaused(!profiler.IsPaused());
	ui.SetTooltip("Pause: the graph stops so you can look at a spike");
	if (ui.Button("Clear###profiler_clear", { .Height = 24.0f })) profiler.Clear();
	ui.EndRow();

	// ---- Graph: the last frames, each a bar stacked by section (the rest of the frame on top) ----
	const size_t shown = std::min<size_t>(profiler.GetFrameCount(), 160);
	const size_t first = profiler.GetFrameCount() - shown;
	float peak = 1000.0f / 60.0f;
	for (size_t i = first; i < profiler.GetFrameCount(); ++i) peak = std::max(peak, profiler.GetFrame(i).Total);
	const float scale = std::ceil(peak / (1000.0f / 60.0f)) * (1000.0f / 60.0f);   // whole 60 FPS frames
	const float graphHeight = 140.0f;
	// As many bars as fit, 3 pixels wide or more: a wide panel shows the same frames, wider.
	UI::Rect area;
	const float barWidth = ui.GetBoxRect("##profiler_graph", area) ? std::max(3.0f, std::floor(area.W / 160.0f)) : 3.0f;

	UI::BoxStyle graph;
	graph.Dir = UI::Direction::Row;
	graph.Width = UI::Size::Grow();
	graph.Height = UI::Size::Fixed(graphHeight);
	graph.CrossAlign = UI::Align::End;
	graph.MainJustify = UI::Justify::End;   // the newest frame on the right
	graph.Background = UI::Color::Hex(0x0B0D12, 0.6f);
	graph.Radius = 4.0f;
	graph.ClipChildren = true;
	ui.BeginBox("##profiler_graph", graph);
	for (size_t i = first; i < profiler.GetFrameCount(); ++i)
	{
		const Profiler::Frame& frame = profiler.GetFrame(i);
		ui.PushID(static_cast<int32>(i - first));
		UI::BoxStyle bar;
		bar.Dir = UI::Direction::Column;
		bar.Width = UI::Size::Fixed(barWidth);
		bar.Height = UI::Size::Fixed(std::max(1.0f, graphHeight * std::min(frame.Total / scale, 1.0f)));
		bar.Background = UI::Color::Hex(0x2A2E38);   // the part of the frame no section covers
		bar.MainJustify = UI::Justify::End;
		ui.BeginBox("##bar", bar);
		// Bottom up: the sections in their order (the column fills top down, so reversed).
		for (size_t s = frame.Sections.size(); s-- > 0;)
		{
			const float ms = frame.Sections[s];
			// Under a pixel tall: not drawn (it stays in the bar's background, the rest of the frame).
			if (graphHeight * ms / scale < 1.0f) continue;
			UI::BoxStyle part;
			part.Width = UI::Size::Grow();
			part.Height = UI::Size::Fixed(graphHeight * std::min(ms / scale, 1.0f));
			part.Background = SectionColor(names[s]);
			ui.BeginBox(std::format("##s{}", s), part);
			ui.EndBox();
		}
		ui.EndBox();
		ui.PopID();
	}
	// The 60 FPS line (16.7 ms) and, above it, 30 FPS when the scale reaches it.
	for (float line : { 1000.0f / 60.0f, 1000.0f / 30.0f })
	{
		if (line > scale) continue;
		UI::BoxStyle mark;
		mark.Floating = true;
		mark.Anchor = { 0.0f, 1.0f };
		mark.Pivot = { 0.0f, 1.0f };
		mark.Offset = { 0.0f, -graphHeight * line / scale };
		mark.Width = UI::Size::Grow();
		mark.Height = UI::Size::Fixed(1.0f);
		mark.Background = UI::Color::Hex(0xFFFFFF, 0.25f);
		ui.BeginBox(line < 20.0f ? "##line60" : "##line30", mark);
		ui.EndBox();
	}
	ui.EndBox();
	ui.LabelDim(std::format("Top: {:.1f} ms   -   lines: 60 FPS (16.7 ms){}", scale, scale >= 33.3f ? ", 30 FPS (33.3 ms)" : ""));

	// ---- Table: each section, its colour, the last / average / worst time ----
	ui.Separator();
	ui.BeginRow();
	ui.Spacer(UI::Size::Fixed(14.0f), UI::Size::Fixed(1.0f));
	ui.Text("Section", 13.0f, UI::Color::Hex(0x8A93A6));
	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	ui.Text("     last      avg      max", 13.0f, UI::Color::Hex(0x8A93A6));
	ui.EndRow();
	for (size_t s = 1; s < summary.size(); ++s)
	{
		const Profiler::Summary& row = summary[s];
		ui.PushID(static_cast<int32>(s));
		ui.BeginRow();
		UI::BoxStyle swatch;
		swatch.Width = UI::Size::Fixed(10.0f);
		swatch.Height = UI::Size::Fixed(10.0f);
		swatch.Radius = 2.0f;
		swatch.Background = SectionColor(row.Name);
		ui.BeginBox("##swatch", swatch);
		ui.EndBox();
		ui.Label(row.Name);
		ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
		ui.Text(std::format("{:8.2f} {:8.2f} {:8.2f}", row.Last, row.Average, row.Max), 13.0f,
			row.Average > 4.0f ? UI::Color::Hex(0xFFB35C) : UI::Color::Hex(0xD0D6E2));
		ui.EndRow();
		ui.PopID();
	}
	// ---- GPU: each TNGINE_GPU_SCOPE of the last finished frame (timestamp queries) ----
	{
		RHIDevice& device = Application::Get().GetDevice();
		ui.Separator();
		if (!device.GetCapabilities().Timestamps)
		{
			ui.LabelDim("GPU: this device has no timestamp queries");
		}
		else
		{
			// Smoothed: one frame's GPU times jump around too much to read.
			if (!profiler.IsPaused())
			{
				const float blend = 0.1f;
				const float frameMs = device.GetGpuFrameTime();
				m_GpuFrameAverage = m_GpuFrameAverage <= 0.0f ? frameMs : m_GpuFrameAverage + (frameMs - m_GpuFrameAverage) * blend;
				for (GpuSectionTime& entry : m_GpuTimes) entry.Last = 0.0f;
				for (const GpuTiming& timing : device.GetGpuTimings())
				{
					auto it = std::find_if(m_GpuTimes.begin(), m_GpuTimes.end(), [&](const GpuSectionTime& e) { return e.Name == timing.Name && e.Depth == timing.Depth; });
					if (it == m_GpuTimes.end())
					{
						m_GpuTimes.push_back({ timing.Name, timing.Depth, timing.Milliseconds, 0.0f, 0 });
						it = std::prev(m_GpuTimes.end());
					}
					it->Last += timing.Milliseconds;   // a scope may run more than once (one per view)
				}
				for (GpuSectionTime& entry : m_GpuTimes)
				{
					entry.Average += (entry.Last - entry.Average) * blend;
					entry.Seen = entry.Last > 0.0f ? 0 : entry.Seen + 1;
				}
				std::erase_if(m_GpuTimes, [](const GpuSectionTime& e) { return e.Seen > 300; });   // gone for 5 s
			}

			ui.BeginRow();
			ui.Text("GPU", 13.0f, UI::Color::Hex(0x8A93A6));
			ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
			ui.Text(std::format("frame {:.2f} ms", m_GpuFrameAverage), 13.0f, UI::Color::Hex(0xD0D6E2));
			ui.EndRow();
			int32 index = 0;
			for (const GpuSectionTime& entry : m_GpuTimes)
			{
				ui.PushID(1000 + index++);
				ui.BeginRow();
				ui.Spacer(UI::Size::Fixed(14.0f + 12.0f * static_cast<float>(entry.Depth)), UI::Size::Fixed(1.0f));
				ui.Label(entry.Name);
				ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
				// A bar for the share of the GPU frame.
				UI::BoxStyle track;
				track.Width = UI::Size::Fixed(120.0f);
				track.Height = UI::Size::Fixed(6.0f);
				track.Radius = 3.0f;
				track.Background = UI::Color::Hex(0x2A2E38);
				ui.BeginBox("##gpu_track", track);
				UI::BoxStyle fill;
				fill.Width = UI::Size::Fixed(120.0f * std::clamp(m_GpuFrameAverage > 0.0f ? entry.Average / m_GpuFrameAverage : 0.0f, 0.0f, 1.0f));
				fill.Height = UI::Size::Grow();
				fill.Radius = 3.0f;
				fill.Background = UI::Color::Hex(0x6BD0E8);
				ui.BeginBox("##gpu_fill", fill);
				ui.EndBox();
				ui.EndBox();
				ui.Text(std::format("{:8.2f}", entry.Average), 13.0f, entry.Average > 4.0f ? UI::Color::Hex(0xFFB35C) : UI::Color::Hex(0xD0D6E2));
				ui.EndRow();
				ui.PopID();
			}
		}
	}

	if (UI::UIRenderer* uiRenderer = Application::Get().GetUIRenderer())
	{
		const auto& stats = uiRenderer->GetStats();
		if (!stats.Cached) ui.LabelDim("Interface: drawn every frame (cache off in Settings)");
		else if (stats.LastFrames > 0)
			ui.LabelDim(std::format("Interface cache: {} of the last {} frames drew into it ({} in full), {:.1f}% of the screen redrawn per frame",
				stats.LastRedraws, stats.LastFrames, stats.LastFullRedraws, stats.LastDamagedShare * 100.0f));
	}
	if (IsPlaying()) ui.LabelDim(std::format("Physics: {} bod{} asleep (at rest: skipped until woken)", GetPhysics().GetSleepingCount(), GetPhysics().GetSleepingCount() == 1 ? "y" : "ies"));
	if (IsPlaying())
	{
		const auto& broad = GetPhysics().GetBroadPhaseStats();
		ui.LabelDim(std::format("Collisions: {} shapes in a tree {} levels deep, {} pairs to test, {} nodes visited, {} moved in the tree",
			broad.Shapes, broad.TreeHeight, broad.Pairs, broad.NodesVisited, broad.Reinserted));
	}
	ui.LabelDim("CPU times in ms; game sections run while playing. Code adds its own with TNGINE_PROFILE(\"Name\") (CPU) and TNGINE_GPU_SCOPE(cmd, \"Name\") (GPU).");
	EndPanel(ui);
}
