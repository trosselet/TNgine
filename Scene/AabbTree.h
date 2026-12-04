#ifndef SCENE_AABB_TREE_H__INCLUDED
#define SCENE_AABB_TREE_H__INCLUDED

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

namespace TNgine
{
	struct Aabb
	{
		glm::vec3 Min = glm::vec3(0.0f);
		glm::vec3 Max = glm::vec3(0.0f);

		bool Overlaps(const Aabb& o) const
		{
			return Min.x <= o.Max.x && o.Min.x <= Max.x && Min.y <= o.Max.y && o.Min.y <= Max.y && Min.z <= o.Max.z && o.Min.z <= Max.z;
		}
		bool Contains(const Aabb& o) const
		{
			return Min.x <= o.Min.x && Min.y <= o.Min.y && Min.z <= o.Min.z && o.Max.x <= Max.x && o.Max.y <= Max.y && o.Max.z <= Max.z;
		}
		float SurfaceArea() const
		{
			const glm::vec3 d = Max - Min;
			return 2.0f * (d.x * d.y + d.y * d.z + d.z * d.x);
		}
		static Aabb Union(const Aabb& a, const Aabb& b) { return { glm::min(a.Min, b.Min), glm::max(a.Max, b.Max) }; }
	};

	// Dynamic bounding volume hierarchy (a binary tree of boxes, like Box2D's and Bullet's broad
	// phase). Each object (a proxy) is a leaf holding a slightly enlarged ("fat") box, so an object
	// that moves a little stays inside it and costs nothing; one that leaves it is taken out and put
	// back where it adds the least surface (the cheapest place to search), and the tree is kept
	// balanced by rotations. Finding what overlaps a box, or what a ray crosses, then visits only
	// the branches whose boxes it touches: about log(n) nodes instead of every object.
	class AabbTree
	{
	public:
		static constexpr int32_t Null = -1;

		explicit AabbTree(float margin = 0.1f) : m_Margin(margin) {}

		// A new leaf for `box` (enlarged by the margin). Returns its proxy id.
		int32_t CreateProxy(const Aabb& box, int32_t userData);
		void DestroyProxy(int32_t proxy);
		// The object is now at `box`, moving by `displacement` per step (the fat box is stretched that
		// way so it lasts). False when it still fits in its fat box (nothing done).
		bool MoveProxy(int32_t proxy, const Aabb& box, const glm::vec3& displacement = glm::vec3(0.0f));

		int32_t GetUserData(int32_t proxy) const { return m_Nodes[static_cast<size_t>(proxy)].UserData; }
		void SetUserData(int32_t proxy, int32_t userData) { m_Nodes[static_cast<size_t>(proxy)].UserData = userData; }
		const Aabb& GetFatBox(int32_t proxy) const { return m_Nodes[static_cast<size_t>(proxy)].Box; }

		// Calls fn(proxy) for every leaf whose fat box overlaps `box`; fn returns false to stop.
		template<typename Fn>
		void Query(const Aabb& box, Fn&& fn) const
		{
			if (m_Root == Null) return;
			std::vector<int32_t>& stack = m_Stack;
			stack.clear();
			stack.push_back(m_Root);
			while (!stack.empty())
			{
				const int32_t id = stack.back();
				stack.pop_back();
				const Node& node = m_Nodes[static_cast<size_t>(id)];
				++m_Visited;
				if (!node.Box.Overlaps(box)) continue;
				if (node.IsLeaf())
				{
					if (!fn(id)) return;
				}
				else
				{
					stack.push_back(node.Child1);
					stack.push_back(node.Child2);
				}
			}
		}

		// Calls fn(proxy, maxDistance) for every leaf whose fat box the ray crosses before maxDistance
		// (direction normalized). fn returns the new maxDistance (a hit: its distance, clipping the
		// rest), 0 to stop, or maxDistance unchanged to go on.
		template<typename Fn>
		void Raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance, Fn&& fn) const
		{
			if (m_Root == Null) return;
			const glm::vec3 inverse(SafeInverse(direction.x), SafeInverse(direction.y), SafeInverse(direction.z));
			std::vector<int32_t>& stack = m_Stack;
			stack.clear();
			stack.push_back(m_Root);
			while (!stack.empty())
			{
				const int32_t id = stack.back();
				stack.pop_back();
				const Node& node = m_Nodes[static_cast<size_t>(id)];
				++m_Visited;
				if (!RayHitsBox(origin, inverse, node.Box, maxDistance)) continue;
				if (node.IsLeaf())
				{
					const float next = fn(id, maxDistance);
					if (next <= 0.0f) return;
					maxDistance = next;
				}
				else
				{
					stack.push_back(node.Child1);
					stack.push_back(node.Child2);
				}
			}
		}

		void Clear();
		int32_t GetProxyCount() const { return m_ProxyCount; }
		int32_t GetHeight() const { return m_Root == Null ? 0 : m_Nodes[static_cast<size_t>(m_Root)].Height; }
		// Nodes visited by queries since the last reset (to measure the gain).
		uint64_t GetVisited() const { return m_Visited; }
		void ResetVisited() { m_Visited = 0; }
		// Every parent's box holds its children and heights add up (tests).
		bool Validate() const;

	private:
		struct Node
		{
			Aabb Box;
			int32_t Parent = Null;   // also the next free node when unused
			int32_t Child1 = Null;
			int32_t Child2 = Null;
			int32_t Height = 0;      // leaf 0, free -1
			int32_t UserData = 0;
			bool IsLeaf() const { return Child1 == Null; }
		};

		static float SafeInverse(float v) { return v != 0.0f ? 1.0f / v : 1e30f; }
		static bool RayHitsBox(const glm::vec3& origin, const glm::vec3& inverse, const Aabb& box, float maxDistance)
		{
			const glm::vec3 t0 = (box.Min - origin) * inverse;
			const glm::vec3 t1 = (box.Max - origin) * inverse;
			const glm::vec3 lo = glm::min(t0, t1), hi = glm::max(t0, t1);
			const float enter = glm::max(glm::max(lo.x, lo.y), glm::max(lo.z, 0.0f));
			const float leave = glm::min(glm::min(hi.x, hi.y), glm::min(hi.z, maxDistance));
			return enter <= leave;
		}

		int32_t AllocateNode();
		void FreeNode(int32_t id);
		void InsertLeaf(int32_t leaf);
		void RemoveLeaf(int32_t leaf);
		int32_t Balance(int32_t a);
		bool ValidateNode(int32_t id) const;

		std::vector<Node> m_Nodes;
		int32_t m_Root = Null;
		int32_t m_FreeList = Null;
		int32_t m_ProxyCount = 0;
		float m_Margin = 0.1f;
		mutable std::vector<int32_t> m_Stack;
		mutable uint64_t m_Visited = 0;
	};
}

#endif // !SCENE_AABB_TREE_H__INCLUDED
