#include "StratesLayer.h"

#include <algorithm>
#include <format>
#include <numeric>

#include <Core/Logging/Logging.h>
#include <Core/Utils/Profiler.h>
#include <Engine/Application.h>
#include <Platform/FileSystem/VirtualFileSystem.h>
#include <UI/Native/UIContext.h>
#include <Platform/Input/Input.h>
#include <Platform/OS/PlatformUtils.h>

using namespace TNgine;

namespace Strates
{
	namespace { constexpr float kWarmUp = 6.0f; }   // seconds of the tour that do not count: the first loading

	StratesLayer::StratesLayer(GameSettings settings, GameOptions options, float tourSeconds, float photoEvery)
		: GameLayer(std::move(settings)), m_PhotoEvery(photoEvery), m_TourSeconds(tourSeconds)
	{
		m_Services.Options = std::move(options);
	}

	void StratesLayer::OnAttach()
	{
		Application& app = Application::Get();
		m_Platform = std::make_unique<GamePlatform>(app, m_Services.Options.Worlds);
		m_Services.Likes = Settings::Load(m_Platform->SettingsFile());
		LoadLetters(app);
		m_Voxels = std::make_unique<VoxelRenderer>(app.GetDevice(), app.GetShaderLibrary());
		m_Photo = std::make_unique<Photo>(app.GetDevice(), app.GetShaderLibrary());
		if (m_Services.Options.Silent) app.GetAudio().SetMuted(true);
		m_Sounds = std::make_unique<SoundPlayer>(app.GetAudio());
		m_Services.Sounds = m_Sounds.get();
		m_Services.Renderer = m_Voxels.get();
		m_Services.Platform = m_Platform.get();
		m_Platform->Apply(m_Services.Likes);
		GetScene().GetRegistry().ctx().insert_or_assign(m_Services);
		GameLayer::OnAttach();
	}

	void StratesLayer::OnDetach()
	{
		GameLayer::OnDetach();   // the scripts save and stop first
		m_Sounds.reset();
		m_Photo.reset();
		m_Voxels.reset();
		m_Platform.reset();
		if (UI::Context* ui = Application::Get().GetUI(); ui && m_Letters) ui->SetFont(m_EngineLetters);
		m_Letters.reset();
	}

	void StratesLayer::LoadLetters(Application& app)
	{
		UI::Context* ui = app.GetUI();
		if (!ui) return;
		std::vector<byte> file;
		if (!FileSystem::VirtualFileSystem::Instance().ReadAll(FileSystem::Path("Strates://Fonts/Strates.ttf"), file)) { CLOG_ERROR("the letters of the game are missing: those of the engine are used"); return; }
		m_Letters = std::make_unique<UI::Font>();
		if (!m_Letters->Load(app.GetDevice(), std::move(file), "Strates letters")) { m_Letters.reset(); return; }
		m_EngineLetters = ui->GetFont();
		ui->SetFont(m_Letters.get());
	}

	void StratesLayer::OnUpdate(Timestep dt)
	{
		m_Platform->Update();
		UpdatePhoto(dt);
		if (m_TourSeconds > 0.0f) Measure(dt);
		GameLayer::OnUpdate(dt);
	}

	void StratesLayer::OnRender(RHICommandList& cmd)
	{
		Application& app = Application::Get();
		const Extent2D size = app.GetDevice().GetSwapchainExtent();
		if (m_PhotoAsked) m_Photo->Take(cmd, *m_Voxels, m_PhotoEvery > 0.0f && app.GetUI() ? &app.GetUI()->GetDrawList() : nullptr, size);
		m_PhotoAsked = false;
		if (!m_Voxels->Render(cmd, size)) GameLayer::OnRender(cmd);
	}

	void StratesLayer::UpdatePhoto(float dt)
	{
		if (m_Photo->IsPending())
		{
			const std::string path = (Platform::GetExecutableDirectory() / "Photos" / ("strates-" + std::to_string(++m_PhotoCount) + ".bmp")).String();
			if (m_Photo->Write(path)) CLOG_INFO("photo written: {}", path);
			else CLOG_ERROR("the photo could not be written: {}", path);
		}
		if (Input::IsKeyDown(Key::F2)) m_PhotoAsked = true;
		if (m_PhotoEvery > 0.0f && (m_PhotoTime += dt) >= m_PhotoEvery) { m_PhotoTime = 0.0f; m_PhotoAsked = true; }
	}

	void StratesLayer::Measure(float dt)
	{
		m_Elapsed += dt;
		if (m_Elapsed < kWarmUp) return;
		m_FrameTimes.push_back(dt * 1000.0f);
		if (const Profiler& profiler = Profiler::Get(); dt > 0.020f && profiler.GetFrameCount() > 0)
		{
			const Profiler::Frame& frame = profiler.GetFrame(profiler.GetFrameCount() - 1);
			std::string parts;
			for (std::size_t i = 0; i < frame.Sections.size(); ++i)
				if (frame.Sections[i] > 1.0f) parts += std::format(" {} {:.1f}", profiler.GetSectionNames()[i], frame.Sections[i]);
			CLOG_INFO("[Tour] late: {:.1f} ms at {:.1f} s:{}", dt * 1000.0f, m_Elapsed, parts);
		}
		m_GpuTime += Application::Get().GetDevice().GetGpuFrameTime();
		if (m_Elapsed < kWarmUp + m_TourSeconds) return;

		std::vector<float> sorted = m_FrameTimes;
		std::sort(sorted.begin(), sorted.end());
		const double total = std::accumulate(sorted.begin(), sorted.end(), 0.0);
		const std::size_t count = sorted.size();
		const std::size_t late = std::size_t(sorted.end() - std::upper_bound(sorted.begin(), sorted.end(), 20.0f));
		const VoxelStats stats = m_Voxels->Stats();
		CLOG_INFO("[Tour] {} frames, {:.1f} fps on average, 99% above {:.1f} fps, 99.9% above {:.1f} fps, worst frame {:.1f} ms, {} frames missed (over 20 ms), graphics {:.1f} ms",
			count, double(count) * 1000.0 / total, 1000.0f / sorted[count * 99 / 100], 1000.0f / sorted[count * 999 / 1000], sorted.back(), late, m_GpuTime / double(count));
		CLOG_INFO("[Tour] median {:.2f} ms, 25% under {:.2f} ms, 25% over {:.2f} ms, 5% over {:.2f} ms", sorted[count / 2], sorted[count / 4], sorted[count * 3 / 4], sorted[count * 95 / 100]);
		CLOG_INFO("[Tour] last frame: {} draws of {} sections, {} triangles, {} MB of vertices", stats.Drawn, stats.Sections, stats.Triangles, stats.Bytes >> 20);
		m_TourSeconds = 0.0f;
		Application::Get().Close();
	}
}
