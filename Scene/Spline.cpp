#include "Spline.h"

#include <algorithm>
#include <cmath>

#include "Components.h"

namespace TNgine::Spline
{
	namespace
	{
		// The four points around segment `i` (clamped at the ends of an open curve, wrapped when closed).
		void Around(const SplineComponent& spline, int i, glm::vec3& p0, glm::vec3& p1, glm::vec3& p2, glm::vec3& p3)
		{
			const int n = static_cast<int>(spline.Points.size());
			auto at = [&](int k) -> const glm::vec3&
			{
				if (spline.Closed) return spline.Points[static_cast<size_t>(((k % n) + n) % n)];
				return spline.Points[static_cast<size_t>(std::clamp(k, 0, n - 1))];
			};
			p0 = at(i - 1);
			p1 = at(i);
			p2 = at(i + 1);
			p3 = at(i + 2);
		}

		void Locate(const SplineComponent& spline, float t, int& segment, float& local)
		{
			const int segments = SegmentCount(spline);
			t = std::clamp(t, 0.0f, static_cast<float>(segments));
			segment = std::min(static_cast<int>(std::floor(t)), segments - 1);
			local = t - static_cast<float>(segment);
		}
	}

	int SegmentCount(const SplineComponent& spline)
	{
		const int n = static_cast<int>(spline.Points.size());
		if (n < 2) return 0;
		return spline.Closed ? n : n - 1;
	}

	glm::vec3 Evaluate(const SplineComponent& spline, float t)
	{
		if (spline.Points.empty()) return glm::vec3(0.0f);
		if (spline.Points.size() == 1) return spline.Points[0];
		int segment;
		float u;
		Locate(spline, t, segment, u);
		glm::vec3 p0, p1, p2, p3;
		Around(spline, segment, p0, p1, p2, p3);
		const float u2 = u * u, u3 = u2 * u;
		return 0.5f * ((2.0f * p1) + (-p0 + p2) * u + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * u2 + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * u3);
	}

	glm::vec3 Tangent(const SplineComponent& spline, float t)
	{
		if (spline.Points.size() < 2) return glm::vec3(0.0f);
		int segment;
		float u;
		Locate(spline, t, segment, u);
		glm::vec3 p0, p1, p2, p3;
		Around(spline, segment, p0, p1, p2, p3);
		const float u2 = u * u;
		return 0.5f * ((-p0 + p2) + 2.0f * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * u + 3.0f * (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * u2);
	}

	float Length(const SplineComponent& spline, int samples)
	{
		const int segments = SegmentCount(spline);
		float length = 0.0f;
		glm::vec3 previous = Evaluate(spline, 0.0f);
		const int steps = segments * std::max(samples, 1);
		for (int i = 1; i <= steps; ++i)
		{
			const glm::vec3 p = Evaluate(spline, static_cast<float>(i) / static_cast<float>(steps) * static_cast<float>(segments));
			length += glm::length(p - previous);
			previous = p;
		}
		return length;
	}

	float ParameterAtDistance(const SplineComponent& spline, float distance, int samples)
	{
		const int segments = SegmentCount(spline);
		if (segments == 0 || distance <= 0.0f) return 0.0f;
		const int steps = segments * std::max(samples, 1);
		float walked = 0.0f;
		glm::vec3 previous = Evaluate(spline, 0.0f);
		for (int i = 1; i <= steps; ++i)
		{
			const float t = static_cast<float>(i) / static_cast<float>(steps) * static_cast<float>(segments);
			const glm::vec3 p = Evaluate(spline, t);
			const float step = glm::length(p - previous);
			if (walked + step >= distance)
			{
				const float back = step > 1e-6f ? (walked + step - distance) / step : 0.0f;
				return t - back * static_cast<float>(segments) / static_cast<float>(steps);
			}
			walked += step;
			previous = p;
		}
		return static_cast<float>(segments);
	}

	std::vector<glm::vec3> Sample(const SplineComponent& spline, int perSegment)
	{
		std::vector<glm::vec3> points;
		const int segments = SegmentCount(spline);
		const int steps = segments * std::max(perSegment, 1);
		for (int i = 0; i <= steps; ++i) points.push_back(Evaluate(spline, steps ? static_cast<float>(i) / static_cast<float>(steps) * static_cast<float>(segments) : 0.0f));
		return points;
	}
}
