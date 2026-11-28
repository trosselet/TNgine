#ifndef TIMESTEP_H__INCLUDED
#define TIMESTEP_H__INCLUDED

#include <Core/PrimitivesTypes.h>

namespace TNgine
{
	// Frame delta time in seconds.
	class Timestep
	{
	public:
		Timestep(float32 seconds = 0.0f) : m_Seconds(seconds) {}

		operator float32() const { return m_Seconds; }

		float32 GetSeconds() const { return m_Seconds; }
		float32 GetMilliseconds() const { return m_Seconds * 1000.0f; }

	private:
		float32 m_Seconds;
	};
}

#endif // !TIMESTEP_H__INCLUDED
