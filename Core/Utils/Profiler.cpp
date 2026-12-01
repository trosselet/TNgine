#include "Profiler.h"

#include <algorithm>
#include <cstring>

namespace TNgine
{
	Profiler& Profiler::Get()
	{
		static Profiler instance;
		return instance;
	}

	void Profiler::BeginFrame()
	{
		m_Current.Total = 0.0f;
		std::fill(m_Current.Sections.begin(), m_Current.Sections.end(), 0.0f);
		m_FrameStart = std::chrono::steady_clock::now();
		m_InFrame = true;
	}

	void Profiler::EndFrame()
	{
		if (!m_InFrame) return;
		m_InFrame = false;
		if (m_Paused) return;
		m_Current.Total = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - m_FrameStart).count();
		m_Frames[m_Next] = m_Current;
		m_Next = (m_Next + 1) % kHistory;
		m_Count = std::min(m_Count + 1, kHistory);
	}

	size_t Profiler::SectionIndex(const char* name)
	{
		for (size_t i = 0; i < m_NamePointers.size(); ++i)
		{
			if (m_NamePointers[i] == name) return i;
		}
		for (size_t i = 0; i < m_Names.size(); ++i)
		{
			if (m_Names[i] == name) return i;   // the same name from another literal
		}
		m_Names.emplace_back(name);
		m_NamePointers.push_back(name);
		return m_Names.size() - 1;
	}

	void Profiler::Record(const char* name, float milliseconds)
	{
		if (!name) return;
		const size_t index = SectionIndex(name);
		if (m_Current.Sections.size() < m_Names.size()) m_Current.Sections.resize(m_Names.size(), 0.0f);
		m_Current.Sections[index] += std::max(milliseconds, 0.0f);
	}

	void Profiler::Clear()
	{
		m_Count = 0;
		m_Next = 0;
	}

	const Profiler::Frame& Profiler::GetFrame(size_t i) const
	{
		const size_t oldest = (m_Next + kHistory - m_Count) % kHistory;
		return m_Frames[(oldest + std::min(i, m_Count ? m_Count - 1 : 0)) % kHistory];
	}

	std::vector<Profiler::Summary> Profiler::Summarize() const
	{
		std::vector<Summary> out(m_Names.size() + 1);
		out[0].Name = "Frame";
		for (size_t s = 0; s < m_Names.size(); ++s) out[s + 1].Name = m_Names[s];
		for (size_t i = 0; i < m_Count; ++i)
		{
			const Frame& frame = GetFrame(i);
			for (size_t s = 0; s < out.size(); ++s)
			{
				const float value = s == 0 ? frame.Total : (s - 1 < frame.Sections.size() ? frame.Sections[s - 1] : 0.0f);
				out[s].Average += value;
				out[s].Max = std::max(out[s].Max, value);
				if (i + 1 == m_Count) out[s].Last = value;
			}
		}
		if (m_Count > 0)
		{
			for (Summary& summary : out) summary.Average /= static_cast<float>(m_Count);
		}
		return out;
	}
}
