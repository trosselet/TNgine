#ifndef SPLINE_H__INCLUDED
#define SPLINE_H__INCLUDED

#include <vector>

#include <glm/glm.hpp>

namespace TNgine
{
	struct SplineComponent;

	// A smooth curve through points (Catmull-Rom: it passes through every point), in the
	// spline entity's space; open (first to last) or closed (back to the first).
	namespace Spline
	{
		// Number of segments (points - 1, or points when closed).
		int SegmentCount(const SplineComponent& spline);
		// The point at `t` along the curve: 0 = the start, SegmentCount() = the end (local space).
		glm::vec3 Evaluate(const SplineComponent& spline, float t);
		// Its direction there (not normalized; zero for fewer than 2 points).
		glm::vec3 Tangent(const SplineComponent& spline, float t);
		// Length, measured over `samples` steps per segment.
		float Length(const SplineComponent& spline, int samples = 16);
		// The `t` that lies `distance` metres along the curve (clamped to it).
		float ParameterAtDistance(const SplineComponent& spline, float distance, int samples = 16);
		// Points along the curve for drawing (local space).
		std::vector<glm::vec3> Sample(const SplineComponent& spline, int perSegment = 16);
	}
}

#endif // !SPLINE_H__INCLUDED
