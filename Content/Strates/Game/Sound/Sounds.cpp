#include "Sounds.h"

#include <algorithm>
#include <cmath>

#include <Game/Base/Noise.h>

namespace Strates
{
	namespace
	{
		constexpr float kTurn = 6.2831853f;

		// A sound being made: layers added one over the other.
		class Tape
		{
		public:
			Tape(float seconds, int rate, std::uint64_t seed) : m_Rate(float(rate)), m_Out(std::size_t(seconds * float(rate))), m_Dice(seed) {}

			// Noise between two frequencies, dying away.
			Tape& Hiss(float at, float fade, float low, float high, float volume)
			{
				const float a = 1.0f - std::exp(-kTurn * high / m_Rate), b = 1.0f - std::exp(-kTurn * low / m_Rate);
				float top = 0.0f, bottom = 0.0f;
				Each(at, fade, [&](float, float gone)
				{
					top += (m_Dice.Unit() * 2.0f - 1.0f - top) * a;
					bottom += (top - bottom) * b;
					return (top - bottom) * volume * gone;
				});
				return *this;
			}

			// A pure tone sliding from one frequency to another.
			Tape& Tone(float at, float fade, float from, float to, float volume)
			{
				float phase = 0.0f;
				Each(at, fade, [&](float t, float gone)
				{
					phase += kTurn * (to + (from - to) * std::exp(-t / (fade * 0.5f))) / m_Rate;
					return std::sin(phase) * volume * gone;
				});
				return *this;
			}

			// Many small bursts: something that crumbles.
			Tape& Crumble(int grains, float over, float low, float high, float volume)
			{
				for (int i = 0; i < grains; ++i) Hiss(over * float(i) / float(grains) * (0.7f + 0.6f * m_Dice.Unit()), 0.018f + 0.03f * m_Dice.Unit(), low, high, volume * (1.0f - 0.6f * float(i) / float(grains)));
				return *this;
			}

			// A plucked string: a burst that goes round and softens.
			Tape& Pluck(float frequency, float volume)
			{
				std::vector<float> string(std::size_t(m_Rate / frequency));
				float soft = 0.0f;
				for (float& s : string) { soft += (m_Dice.Unit() * 2.0f - 1.0f - soft) * 0.35f; s = soft; }
				for (std::size_t i = 0; i < m_Out.size(); ++i)
				{
					float& s = string[i % string.size()];
					m_Out[i] += s * volume;
					s = (s + string[(i + 1) % string.size()]) * 0.4985f;
				}
				return *this;
			}

			// Ends where it starts, for a loop: the last part melts into the first.
			std::vector<float> Loop(float melt)
			{
				const std::size_t n = std::size_t(melt * m_Rate), length = m_Out.size() - n;
				for (std::size_t i = 0; i < n; ++i)
				{
					const float in = float(i) / float(n);
					m_Out[i] = m_Out[i] * std::sqrt(in) + m_Out[length + i] * std::sqrt(1.0f - in);
				}
				m_Out.resize(length);
				return Take(false);
			}

			std::vector<float> Take(bool fade = true)
			{
				float loudest = 0.0f;
				for (const float s : m_Out) loudest = std::max(loudest, std::abs(s));
				const float gain = loudest > 0.0f ? 0.85f / loudest : 0.0f;
				const std::size_t end = std::min<std::size_t>(m_Out.size(), std::size_t(m_Rate * 0.01f));
				for (float& s : m_Out) s *= gain;
				for (std::size_t i = 0; fade && i < end; ++i) m_Out[m_Out.size() - 1 - i] *= float(i) / float(end);   // no click
				return std::move(m_Out);
			}

			// Swells slowly, for the wind.
			Tape& Breathe(float period, float depth)
			{
				for (std::size_t i = 0; i < m_Out.size(); ++i) m_Out[i] *= 1.0f - depth * (0.5f + 0.5f * std::sin(kTurn * float(i) / m_Rate / period));
				return *this;
			}

		private:
			template<typename F> void Each(float at, float fade, F&& sample)
			{
				for (std::size_t i = std::size_t(at * m_Rate); i < m_Out.size(); ++i)
				{
					const float t = float(i) / m_Rate - at, gone = std::exp(-t / fade);
					if (gone < 0.0005f) break;
					m_Out[i] += sample(t, gone * std::min(1.0f, t * 700.0f));
				}
			}

			float m_Rate;
			std::vector<float> m_Out;
			Random m_Dice;
		};
	}

	Sound StepOn(Matter matter) { return matter == Matter::Rock ? Sound::StepRock : matter == Matter::Fibre ? Sound::StepFibre : Sound::StepEarth; }
	Sound BreakOf(Matter matter) { return matter == Matter::Fibre ? Sound::BreakFibre : matter == Matter::Earth ? Sound::BreakEarth : Sound::BreakRock; }

	std::vector<float> MakeSound(Sound sound, int rate)
	{
		const auto tape = [&](float seconds) { return Tape(seconds, rate, 977u + std::uint64_t(sound) * 131u); };
		switch (sound)
		{
		case Sound::StepRock: return tape(0.16f).Hiss(0.0f, 0.018f, 300.0f, 2600.0f, 1.0f).Tone(0.0f, 0.02f, 210.0f, 120.0f, 0.25f).Take();
		case Sound::StepFibre: return tape(0.18f).Hiss(0.0f, 0.02f, 150.0f, 1200.0f, 0.8f).Tone(0.0f, 0.035f, 250.0f, 170.0f, 0.4f).Take();
		case Sound::StepEarth: return tape(0.2f).Hiss(0.0f, 0.04f, 60.0f, 700.0f, 1.0f).Hiss(0.03f, 0.03f, 900.0f, 2600.0f, 0.25f).Take();
		case Sound::BreakRock: return tape(0.5f).Crumble(9, 0.28f, 350.0f, 3800.0f, 1.0f).Tone(0.0f, 0.05f, 170.0f, 80.0f, 0.5f).Take();
		case Sound::BreakFibre: return tape(0.42f).Crumble(6, 0.2f, 200.0f, 1900.0f, 1.0f).Tone(0.0f, 0.05f, 330.0f, 190.0f, 0.45f).Tone(0.07f, 0.04f, 270.0f, 160.0f, 0.3f).Take();
		case Sound::BreakEarth: return tape(0.42f).Crumble(8, 0.22f, 80.0f, 900.0f, 1.0f).Take();
		case Sound::Build: return tape(0.24f).Tone(0.0f, 0.045f, 190.0f, 95.0f, 1.0f).Hiss(0.0f, 0.02f, 200.0f, 1800.0f, 0.7f).Take();
		case Sound::Strike: return tape(0.3f).Hiss(0.0f, 0.05f, 500.0f, 2400.0f, 0.5f).Tone(0.03f, 0.06f, 150.0f, 60.0f, 1.0f).Take();
		case Sound::Hurt: return tape(0.4f).Tone(0.0f, 0.12f, 240.0f, 80.0f, 1.0f).Hiss(0.0f, 0.05f, 100.0f, 900.0f, 0.5f).Take();
		case Sound::Splash: return tape(0.8f).Hiss(0.0f, 0.18f, 300.0f, 2200.0f, 1.0f).Crumble(12, 0.5f, 700.0f, 3500.0f, 0.4f).Take();
		case Sound::Eat: return tape(0.6f).Hiss(0.0f, 0.03f, 500.0f, 2600.0f, 1.0f).Hiss(0.17f, 0.03f, 400.0f, 2200.0f, 0.8f).Hiss(0.36f, 0.04f, 300.0f, 1800.0f, 0.6f).Take();
		case Sound::Throw: return tape(0.25f).Hiss(0.0f, 0.06f, 700.0f, 3200.0f, 1.0f).Tone(0.0f, 0.03f, 420.0f, 180.0f, 0.3f).Take();
		case Sound::Shatter: return tape(0.7f).Tone(0.0f, 0.09f, 2300.0f, 2250.0f, 0.4f).Tone(0.03f, 0.12f, 3100.0f, 3050.0f, 0.3f).Tone(0.07f, 0.10f, 1750.0f, 1700.0f, 0.3f).Crumble(6, 0.15f, 1500.0f, 7000.0f, 0.7f).Take();
		case Sound::Bell: return tape(5.0f).Tone(0.0f, 1.6f, 98.0f, 98.0f, 1.0f).Tone(0.0f, 1.1f, 236.0f, 235.0f, 0.55f).Tone(0.0f, 0.7f, 383.0f, 382.0f, 0.4f).Tone(0.0f, 0.3f, 641.0f, 640.0f, 0.3f).Hiss(0.0f, 0.02f, 300.0f, 2500.0f, 0.5f).Take();
		case Sound::Slam: return tape(1.4f).Tone(0.0f, 0.30f, 90.0f, 34.0f, 1.0f).Hiss(0.0f, 0.12f, 60.0f, 700.0f, 0.9f).Crumble(14, 0.8f, 150.0f, 1600.0f, 0.35f).Take();
		case Sound::Rise: return tape(1.6f).Tone(0.0f, 0.25f, 392.0f, 392.0f, 0.6f).Tone(0.14f, 0.25f, 494.0f, 494.0f, 0.6f).Tone(0.28f, 0.45f, 659.0f, 659.0f, 0.8f).Take();
		case Sound::Note: return tape(3.0f).Pluck(220.0f, 1.0f).Take();
		case Sound::Wind: return tape(10.0f).Hiss(0.0f, 1e6f, 60.0f, 420.0f, 1.0f).Breathe(3.0f, 0.6f).Loop(1.0f);
		case Sound::Rain: return tape(5.0f).Hiss(0.0f, 1e6f, 900.0f, 5200.0f, 1.0f).Loop(0.6f);
		default: return {};
		}
	}
}
