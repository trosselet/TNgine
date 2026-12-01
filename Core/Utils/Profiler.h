#ifndef PROFILER_H__INCLUDED
#define PROFILER_H__INCLUDED

#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

namespace TNgine
{
	// Where the CPU time of each frame goes (Unity's Profiler, CPU part). Code marks its sections:
	//
	//   { TNGINE_PROFILE("Physics"); world.Step(...); }
	//
	// The application wraps each frame in BeginFrame / EndFrame; the last kHistory frames are
	// kept, each with its total and the time of every section. Sections may nest (a section's
	// time includes the ones inside it). Main thread only.
	class Profiler
	{
	public:
		static constexpr size_t kHistory = 240;

		struct Frame
		{
			float Total = 0.0f;                  // ms, BeginFrame to EndFrame
			std::vector<float> Sections;         // ms, indexed like GetSectionNames()
		};

		struct Summary
		{
			std::string Name;
			float Last = 0.0f;                   // ms, the newest frame
			float Average = 0.0f;                // over the frames kept
			float Max = 0.0f;
		};

		static Profiler& Get();

		void BeginFrame();
		void EndFrame();
		// Adds time to a section of the current frame (sections are created by name on first use).
		void Record(const char* name, float milliseconds);

		void SetPaused(bool paused) { m_Paused = paused; }   // keeps the history still to look at it
		bool IsPaused() const { return m_Paused; }
		void Clear();

		const std::vector<std::string>& GetSectionNames() const { return m_Names; }
		size_t GetFrameCount() const { return m_Count; }
		// i = 0: the oldest frame kept; GetFrameCount() - 1: the newest.
		const Frame& GetFrame(size_t i) const;
		// Totals first ("Frame"), then each section, over the frames kept.
		std::vector<Summary> Summarize() const;

		class Scope
		{
		public:
			explicit Scope(const char* name) : m_Name(name), m_Start(std::chrono::steady_clock::now()) {}
			~Scope()
			{
				Profiler::Get().Record(m_Name, std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - m_Start).count());
			}
			Scope(const Scope&) = delete;
			Scope& operator=(const Scope&) = delete;

		private:
			const char* m_Name;
			std::chrono::steady_clock::time_point m_Start;
		};

	private:
		size_t SectionIndex(const char* name);

		std::vector<std::string> m_Names;
		std::vector<const char*> m_NamePointers;   // fast path: the same literal every frame
		Frame m_Current;
		std::vector<Frame> m_Frames = std::vector<Frame>(kHistory);
		size_t m_Next = 0;     // ring position of the next frame
		size_t m_Count = 0;
		bool m_InFrame = false;
		bool m_Paused = false;
		std::chrono::steady_clock::time_point m_FrameStart;
	};
}

#define TNGINE_PROFILE_CONCAT2(a, b) a##b
#define TNGINE_PROFILE_CONCAT(a, b) TNGINE_PROFILE_CONCAT2(a, b)
#define TNGINE_PROFILE(name) ::TNgine::Profiler::Scope TNGINE_PROFILE_CONCAT(tngineProfile, __LINE__)(name)

#endif // !PROFILER_H__INCLUDED
