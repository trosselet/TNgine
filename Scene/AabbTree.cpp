#include "AabbTree.h"

#include <algorithm>
#include <cmath>

namespace TNgine
{
	int32_t AabbTree::AllocateNode()
	{
		if (m_FreeList == Null)
		{
			m_Nodes.emplace_back();
			const int32_t id = static_cast<int32_t>(m_Nodes.size() - 1);
			m_Nodes.back() = Node{};
			return id;
		}
		const int32_t id = m_FreeList;
		m_FreeList = m_Nodes[static_cast<size_t>(id)].Parent;
		m_Nodes[static_cast<size_t>(id)] = Node{};
		return id;
	}

	void AabbTree::FreeNode(int32_t id)
	{
		Node& node = m_Nodes[static_cast<size_t>(id)];
		node.Parent = m_FreeList;
		node.Child1 = node.Child2 = Null;
		node.Height = -1;
		m_FreeList = id;
	}

	void AabbTree::Clear()
	{
		m_Nodes.clear();
		m_Root = Null;
		m_FreeList = Null;
		m_ProxyCount = 0;
	}

	int32_t AabbTree::CreateProxy(const Aabb& box, int32_t userData)
	{
		const int32_t id = AllocateNode();
		Node& node = m_Nodes[static_cast<size_t>(id)];
		node.Box = { box.Min - glm::vec3(m_Margin), box.Max + glm::vec3(m_Margin) };
		node.UserData = userData;
		node.Height = 0;
		InsertLeaf(id);
		++m_ProxyCount;
		return id;
	}

	void AabbTree::DestroyProxy(int32_t proxy)
	{
		RemoveLeaf(proxy);
		FreeNode(proxy);
		--m_ProxyCount;
	}

	bool AabbTree::MoveProxy(int32_t proxy, const Aabb& box, const glm::vec3& displacement)
	{
		Node& node = m_Nodes[static_cast<size_t>(proxy)];
		if (node.Box.Contains(box))
		{
			// Still inside, unless the fat box has grown far too big for it (it then searches badly).
			const Aabb huge{ box.Min - glm::vec3(4.0f * m_Margin) - glm::abs(displacement) * 4.0f, box.Max + glm::vec3(4.0f * m_Margin) + glm::abs(displacement) * 4.0f };
			if (huge.Contains(node.Box)) return false;
		}

		RemoveLeaf(proxy);
		Aabb fat{ box.Min - glm::vec3(m_Margin), box.Max + glm::vec3(m_Margin) };
		// Stretched where it is going: it lasts a few steps.
		const glm::vec3 ahead = displacement * 2.0f;
		fat.Min += glm::min(ahead, glm::vec3(0.0f));
		fat.Max += glm::max(ahead, glm::vec3(0.0f));
		m_Nodes[static_cast<size_t>(proxy)].Box = fat;
		InsertLeaf(proxy);
		return true;
	}

	void AabbTree::InsertLeaf(int32_t leaf)
	{
		if (m_Root == Null)
		{
			m_Root = leaf;
			m_Nodes[static_cast<size_t>(leaf)].Parent = Null;
			return;
		}

		// The best sibling: going down, the cost of putting it here (the new parent's surface plus
		// what every ancestor grows by) against the least it could cost further down.
		const Aabb leafBox = m_Nodes[static_cast<size_t>(leaf)].Box;
		int32_t index = m_Root;
		while (!m_Nodes[static_cast<size_t>(index)].IsLeaf())
		{
			const Node& node = m_Nodes[static_cast<size_t>(index)];
			const float area = node.Box.SurfaceArea();
			const float combinedArea = Aabb::Union(node.Box, leafBox).SurfaceArea();
			const float cost = 2.0f * combinedArea;               // a new parent here
			const float inheritance = 2.0f * (combinedArea - area); // what the ancestors grow by below here

			auto childCost = [&](int32_t child)
			{
				const Node& c = m_Nodes[static_cast<size_t>(child)];
				const Aabb merged = Aabb::Union(leafBox, c.Box);
				if (c.IsLeaf()) return merged.SurfaceArea() + inheritance;
				return merged.SurfaceArea() - c.Box.SurfaceArea() + inheritance;
			};
			const float cost1 = childCost(node.Child1);
			const float cost2 = childCost(node.Child2);
			if (cost < cost1 && cost < cost2) break;
			index = cost1 < cost2 ? node.Child1 : node.Child2;
		}

		const int32_t sibling = index;
		const int32_t oldParent = m_Nodes[static_cast<size_t>(sibling)].Parent;
		const int32_t newParent = AllocateNode();
		{
			Node& parent = m_Nodes[static_cast<size_t>(newParent)];
			parent.Parent = oldParent;
			parent.Box = Aabb::Union(leafBox, m_Nodes[static_cast<size_t>(sibling)].Box);
			parent.Height = m_Nodes[static_cast<size_t>(sibling)].Height + 1;
			parent.Child1 = sibling;
			parent.Child2 = leaf;
		}
		if (oldParent != Null)
		{
			Node& old = m_Nodes[static_cast<size_t>(oldParent)];
			if (old.Child1 == sibling) old.Child1 = newParent;
			else old.Child2 = newParent;
		}
		else
		{
			m_Root = newParent;
		}
		m_Nodes[static_cast<size_t>(sibling)].Parent = newParent;
		m_Nodes[static_cast<size_t>(leaf)].Parent = newParent;

		// Back up: balance, fix the heights and boxes.
		index = m_Nodes[static_cast<size_t>(leaf)].Parent;
		while (index != Null)
		{
			index = Balance(index);
			Node& node = m_Nodes[static_cast<size_t>(index)];
			const Node& c1 = m_Nodes[static_cast<size_t>(node.Child1)];
			const Node& c2 = m_Nodes[static_cast<size_t>(node.Child2)];
			node.Height = 1 + std::max(c1.Height, c2.Height);
			node.Box = Aabb::Union(c1.Box, c2.Box);
			index = node.Parent;
		}
	}

	void AabbTree::RemoveLeaf(int32_t leaf)
	{
		if (leaf == m_Root)
		{
			m_Root = Null;
			return;
		}

		const int32_t parent = m_Nodes[static_cast<size_t>(leaf)].Parent;
		const int32_t grandParent = m_Nodes[static_cast<size_t>(parent)].Parent;
		const int32_t sibling = m_Nodes[static_cast<size_t>(parent)].Child1 == leaf ? m_Nodes[static_cast<size_t>(parent)].Child2 : m_Nodes[static_cast<size_t>(parent)].Child1;

		if (grandParent != Null)
		{
			// The sibling takes the parent's place.
			Node& grand = m_Nodes[static_cast<size_t>(grandParent)];
			if (grand.Child1 == parent) grand.Child1 = sibling;
			else grand.Child2 = sibling;
			m_Nodes[static_cast<size_t>(sibling)].Parent = grandParent;
			FreeNode(parent);

			int32_t index = grandParent;
			while (index != Null)
			{
				index = Balance(index);
				Node& node = m_Nodes[static_cast<size_t>(index)];
				const Node& c1 = m_Nodes[static_cast<size_t>(node.Child1)];
				const Node& c2 = m_Nodes[static_cast<size_t>(node.Child2)];
				node.Box = Aabb::Union(c1.Box, c2.Box);
				node.Height = 1 + std::max(c1.Height, c2.Height);
				index = node.Parent;
			}
		}
		else
		{
			m_Root = sibling;
			m_Nodes[static_cast<size_t>(sibling)].Parent = Null;
			FreeNode(parent);
		}
	}

	// Rotates node A up or down when one side is two levels taller than the other (an AVL
	// rotation). Returns the node now at A's place.
	int32_t AabbTree::Balance(int32_t iA)
	{
		Node& A = m_Nodes[static_cast<size_t>(iA)];
		if (A.IsLeaf() || A.Height < 2) return iA;

		const int32_t iB = A.Child1;
		const int32_t iC = A.Child2;
		const int32_t balance = m_Nodes[static_cast<size_t>(iC)].Height - m_Nodes[static_cast<size_t>(iB)].Height;

		// One side taller: its child goes up, A goes down under it.
		auto rotate = [&](int32_t iUp, int32_t iOther, bool upIsChild2) -> int32_t
		{
			Node& Up = m_Nodes[static_cast<size_t>(iUp)];
			const int32_t iF = Up.Child1;
			const int32_t iG = Up.Child2;
			Node& F = m_Nodes[static_cast<size_t>(iF)];
			Node& G = m_Nodes[static_cast<size_t>(iG)];

			Up.Child1 = iA;
			Up.Parent = A.Parent;
			A.Parent = iUp;
			if (Up.Parent != Null)
			{
				Node& p = m_Nodes[static_cast<size_t>(Up.Parent)];
				if (p.Child1 == iA) p.Child1 = iUp;
				else p.Child2 = iUp;
			}
			else
			{
				m_Root = iUp;
			}

			const Node& other = m_Nodes[static_cast<size_t>(iOther)];
			// The taller grandchild stays with Up, the other goes to A.
			if (F.Height > G.Height)
			{
				Up.Child2 = iF;
				if (upIsChild2) A.Child2 = iG; else A.Child1 = iG;
				G.Parent = iA;
				A.Box = Aabb::Union(other.Box, G.Box);
				Up.Box = Aabb::Union(A.Box, F.Box);
				A.Height = 1 + std::max(other.Height, G.Height);
				Up.Height = 1 + std::max(A.Height, F.Height);
			}
			else
			{
				Up.Child2 = iG;
				if (upIsChild2) A.Child2 = iF; else A.Child1 = iF;
				F.Parent = iA;
				A.Box = Aabb::Union(other.Box, F.Box);
				Up.Box = Aabb::Union(A.Box, G.Box);
				A.Height = 1 + std::max(other.Height, F.Height);
				Up.Height = 1 + std::max(A.Height, G.Height);
			}
			return iUp;
		};

		if (balance > 1) return rotate(iC, iB, true);
		if (balance < -1) return rotate(iB, iC, false);
		return iA;
	}

	bool AabbTree::ValidateNode(int32_t id) const
	{
		const Node& node = m_Nodes[static_cast<size_t>(id)];
		if (node.IsLeaf()) return node.Height == 0 && node.Child2 == Null;
		if (node.Child2 == Null) return false;
		const Node& c1 = m_Nodes[static_cast<size_t>(node.Child1)];
		const Node& c2 = m_Nodes[static_cast<size_t>(node.Child2)];
		if (c1.Parent != id || c2.Parent != id) return false;
		if (node.Height != 1 + std::max(c1.Height, c2.Height)) return false;
		if (!node.Box.Contains(c1.Box) || !node.Box.Contains(c2.Box)) return false;
		return ValidateNode(node.Child1) && ValidateNode(node.Child2);
	}

	bool AabbTree::Validate() const
	{
		if (m_Root == Null) return m_ProxyCount == 0;
		if (m_Nodes[static_cast<size_t>(m_Root)].Parent != Null) return false;
		return ValidateNode(m_Root);
	}
}
