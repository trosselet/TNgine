#include "Navigation.h"

#include <algorithm>
#include <cmath>
#include <queue>

#include "Components.h"
#include "Physics.h"

namespace TNgine::Navigation
{
	namespace
	{
		// Static, solid shapes: what the level is made of (moving bodies and triggers are not).
		std::vector<Physics::Shape> StaticShapes(Scene& scene)
		{
			std::vector<Physics::Shape> shapes;
			std::vector<entt::entity> handles;
			for (auto handle : scene.View<BoxColliderComponent>()) handles.push_back(handle);
			for (auto handle : scene.View<SphereColliderComponent>()) handles.push_back(handle);
			for (auto handle : scene.View<CapsuleColliderComponent>()) handles.push_back(handle);
			for (auto handle : scene.View<TerrainComponent>()) handles.push_back(handle);
			for (auto handle : scene.View<MeshColliderComponent>()) handles.push_back(handle);
			std::sort(handles.begin(), handles.end());
			handles.erase(std::unique(handles.begin(), handles.end()), handles.end());
			for (entt::entity handle : handles)
			{
				Entity entity = scene.Wrap(handle);
				if (!scene.IsActive(entity) || entity.HasComponent<CharacterControllerComponent>()) continue;
				if (const auto* body = entity.TryGetComponent<RigidbodyComponent>(); body && body->Type != BodyType::Static) continue;
				Physics::Shape out[4];
				const int count = Physics::GetShapes(scene, entity, out);
				for (int i = 0; i < count; ++i)
				{
					if (!out[i].IsTrigger) shapes.push_back(out[i]);
				}
			}
			return shapes;
		}

		size_t Index(const NavGrid& grid, int x, int z) { return size_t(z) * size_t(grid.Width) + size_t(x); }

		// Two neighbouring cells connect: both walkable, the step between them small enough.
		bool Connected(const NavGrid& grid, int ax, int az, int bx, int bz)
		{
			if (!grid.IsWalkable(ax, az) || !grid.IsWalkable(bx, bz)) return false;
			return std::abs(grid.Heights[Index(grid, ax, az)] - grid.Heights[Index(grid, bx, bz)]) <= grid.Settings.StepHeight;
		}

		// A straight walk between two cells stays on connected walkable cells (path smoothing).
		bool StraightWalk(const NavGrid& grid, int ax, int az, int bx, int bz)
		{
			const int dx = bx - ax, dz = bz - az;
			const int steps = std::max(std::abs(dx), std::abs(dz)) * 2;
			int px = ax, pz = az;
			for (int i = 1; i <= steps; ++i)
			{
				const float t = float(i) / float(steps);
				const int x = int(std::floor(float(ax) + 0.5f + float(dx) * t));
				const int z = int(std::floor(float(az) + 0.5f + float(dz) * t));
				if (x == px && z == pz) continue;
				// A diagonal move must not cut a blocked corner.
				if (x != px && z != pz && (!Connected(grid, px, pz, x, pz) || !Connected(grid, px, pz, px, z))) return false;
				if (!Connected(grid, px, pz, x, z)) return false;
				px = x;
				pz = z;
			}
			return true;
		}
	}

	size_t NavGrid::WalkableCount() const
	{
		return static_cast<size_t>(std::count(Walkable.begin(), Walkable.end(), uint8_t(1)));
	}

	bool NavGrid::CellOf(const glm::vec3& position, int& x, int& z) const
	{
		x = int(std::floor((position.x - Origin.x) / Settings.CellSize));
		z = int(std::floor((position.z - Origin.z) / Settings.CellSize));
		return x >= 0 && z >= 0 && x < Width && z < Depth;
	}

	glm::vec3 NavGrid::CellCenter(int x, int z) const
	{
		return { Origin.x + (float(x) + 0.5f) * Settings.CellSize, Heights[size_t(z) * size_t(Width) + size_t(x)], Origin.z + (float(z) + 0.5f) * Settings.CellSize };
	}

	bool NavGrid::NearestWalkable(const glm::vec3& position, int& outX, int& outZ, float searchRadius) const
	{
		if (!IsValid()) return false;
		int cx = int(std::floor((position.x - Origin.x) / Settings.CellSize));
		int cz = int(std::floor((position.z - Origin.z) / Settings.CellSize));
		const int reach = std::max(1, int(std::ceil(searchRadius / Settings.CellSize)));
		float best = 1e30f;
		bool found = false;
		for (int z = cz - reach; z <= cz + reach; ++z)
		{
			for (int x = cx - reach; x <= cx + reach; ++x)
			{
				if (!IsWalkable(x, z)) continue;
				const glm::vec3 c = CellCenter(x, z);
				// Mostly by ground distance; the height decides between floors.
				const float d = glm::length(glm::vec2(c.x - position.x, c.z - position.z)) + std::abs(c.y - position.y) * 0.5f;
				if (d < best) { best = d; outX = x; outZ = z; found = true; }
			}
		}
		return found;
	}

	NavGrid Bake(Scene& scene, const BakeSettings& settings)
	{
		NavGrid grid;
		grid.Settings = settings;
		grid.Settings.CellSize = std::max(settings.CellSize, 0.05f);
		const std::vector<Physics::Shape> shapes = StaticShapes(scene);
		if (shapes.empty()) return grid;

		glm::vec3 lo = settings.BoundsMin, hi = settings.BoundsMax;
		if (lo.x > hi.x || lo.z > hi.z)
		{
			lo = glm::vec3(1e30f);
			hi = glm::vec3(-1e30f);
			for (const Physics::Shape& shape : shapes)
			{
				lo = glm::min(lo, shape.BoundsMin());
				hi = glm::max(hi, shape.BoundsMax());
			}
		}
		const float cell = grid.Settings.CellSize;
		grid.Width = std::clamp(int(std::ceil((hi.x - lo.x) / cell)), 0, 1024);
		grid.Depth = std::clamp(int(std::ceil((hi.z - lo.z) / cell)), 0, 1024);
		grid.Origin = lo;
		grid.Heights.assign(size_t(grid.Width) * size_t(grid.Depth), lo.y);
		grid.Walkable.assign(grid.Heights.size(), 0);

		// Shapes binned by area (2 m buckets): each cell only tests the shapes over it.
		const float bucketSize = 2.0f;
		const int bucketsX = std::max(1, int(std::ceil((hi.x - lo.x) / bucketSize))), bucketsZ = std::max(1, int(std::ceil((hi.z - lo.z) / bucketSize)));
		std::vector<std::vector<uint32_t>> buckets(size_t(bucketsX) * size_t(bucketsZ));
		const float margin = std::max(settings.AgentRadius, 0.05f) + 0.1f;   // the agent's capsule reaches this far round a cell
		for (uint32_t s = 0; s < shapes.size(); ++s)
		{
			const glm::vec3 smin = shapes[s].BoundsMin() - margin, smax = shapes[s].BoundsMax() + margin;
			const int x0 = std::clamp(int((smin.x - lo.x) / bucketSize), 0, bucketsX - 1), x1 = std::clamp(int((smax.x - lo.x) / bucketSize), 0, bucketsX - 1);
			const int z0 = std::clamp(int((smin.z - lo.z) / bucketSize), 0, bucketsZ - 1), z1 = std::clamp(int((smax.z - lo.z) / bucketSize), 0, bucketsZ - 1);
			for (int bz = z0; bz <= z1; ++bz)
				for (int bx = x0; bx <= x1; ++bx) buckets[size_t(bz) * size_t(bucketsX) + size_t(bx)].push_back(s);
		}

		const float slopeCos = std::cos(glm::radians(std::clamp(settings.MaxSlope, 0.0f, 89.0f)));
		const float radius = std::max(settings.AgentRadius, 0.05f);
		const float height = std::max(settings.AgentHeight, radius * 2.0f);
		const float top = hi.y + 1.0f;
		for (int z = 0; z < grid.Depth; ++z)
		{
			for (int x = 0; x < grid.Width; ++x)
			{
				const glm::vec3 above(lo.x + (float(x) + 0.5f) * cell, top, lo.z + (float(z) + 0.5f) * cell);
				const std::vector<uint32_t>& nearby = buckets[size_t(std::clamp(int((above.z - lo.z) / bucketSize), 0, bucketsZ - 1)) * size_t(bucketsX) +
					size_t(std::clamp(int((above.x - lo.x) / bucketSize), 0, bucketsX - 1))];
				// The topmost surface below the cell's centre.
				float best = top - lo.y + 1.0f;
				glm::vec3 normal(0.0f), bestNormal(0.0f);
				bool hit = false;
				for (uint32_t s : nearby)
				{
					float t = 0.0f;
					if (Physics::RaycastShape(shapes[s], above, glm::vec3(0.0f, -1.0f, 0.0f), best, t, normal)) { best = t; bestNormal = normal; hit = true; }
				}
				if (!hit) continue;
				const size_t i = Index(grid, x, z);
				grid.Heights[i] = top - best;
				if (bestNormal.y < slopeCos) continue;   // too steep

				// Room for the agent: its capsule standing there touches nothing.
				// From a step above the surface (kerbs and slopes under its feet do not count) to its height.
				const float lift = std::min(settings.StepHeight + 0.05f, height - radius * 2.0f);
				Physics::Shape agent;
				agent.Type = Physics::Shape::Kind::Capsule;
				agent.Radius = radius;
				agent.Center = glm::vec3(above.x, grid.Heights[i] + (lift + height) * 0.5f, above.z);
				agent.HalfSegment = std::max((height - lift) * 0.5f - radius, 0.0f);
				bool blocked = false;
				for (uint32_t s : nearby)
				{
					Physics::Contact contact;
					if (Physics::Collide(agent, shapes[s], contact) && contact.Depth > 1e-3f) { blocked = true; break; }
				}
				grid.Walkable[i] = blocked ? 0 : 1;
			}
		}
		return grid;
	}

	bool FindPath(const NavGrid& grid, const glm::vec3& from, const glm::vec3& to, std::vector<glm::vec3>& path)
	{
		path.clear();
		int sx, sz, gx, gz;
		if (!grid.NearestWalkable(from, sx, sz) || !grid.NearestWalkable(to, gx, gz)) return false;
		const size_t cells = grid.Heights.size();
		const size_t start = Index(grid, sx, sz), goal = Index(grid, gx, gz);

		// A* over the 8 neighbours (no cutting corners).
		std::vector<float> cost(cells, 1e30f);
		std::vector<int> parent(cells, -1);
		std::vector<uint8_t> closed(cells, 0);
		using Item = std::pair<float, size_t>;
		std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
		auto heuristic = [&](int x, int z)
		{
			const float dx = float(std::abs(x - gx)), dz = float(std::abs(z - gz));
			return (dx + dz + (1.41421356f - 2.0f) * std::min(dx, dz)) * grid.Settings.CellSize;
		};
		cost[start] = 0.0f;
		open.push({ heuristic(sx, sz), start });
		bool reached = false;
		while (!open.empty())
		{
			const size_t current = open.top().second;
			open.pop();
			if (closed[current]) continue;
			closed[current] = 1;
			if (current == goal) { reached = true; break; }
			const int cx = int(current % size_t(grid.Width)), cz = int(current / size_t(grid.Width));
			for (int dz = -1; dz <= 1; ++dz)
			{
				for (int dx = -1; dx <= 1; ++dx)
				{
					if (!dx && !dz) continue;
					const int nx = cx + dx, nz = cz + dz;
					if (!Connected(grid, cx, cz, nx, nz)) continue;
					if (dx && dz && (!Connected(grid, cx, cz, nx, cz) || !Connected(grid, cx, cz, cx, nz))) continue;
					const size_t next = Index(grid, nx, nz);
					if (closed[next]) continue;
					const float rise = grid.Heights[next] - grid.Heights[current];
					const float step = glm::length(glm::vec3(float(dx) * grid.Settings.CellSize, rise, float(dz) * grid.Settings.CellSize));
					if (cost[current] + step < cost[next])
					{
						cost[next] = cost[current] + step;
						parent[next] = int(current);
						open.push({ cost[next] + heuristic(nx, nz), next });
					}
				}
			}
		}
		if (!reached) return false;

		std::vector<size_t> cellsOnPath;
		for (int c = int(goal); c >= 0; c = parent[size_t(c)]) cellsOnPath.push_back(size_t(c));
		std::reverse(cellsOnPath.begin(), cellsOnPath.end());

		// Smoothed: from each kept cell, straight to the furthest one still in a straight walk.
		std::vector<size_t> kept{ cellsOnPath.front() };
		size_t anchor = 0;
		while (anchor + 1 < cellsOnPath.size())
		{
			size_t furthest = anchor + 1;
			const int ax = int(cellsOnPath[anchor] % size_t(grid.Width)), az = int(cellsOnPath[anchor] / size_t(grid.Width));
			for (size_t j = cellsOnPath.size() - 1; j > anchor + 1; --j)
			{
				const int bx = int(cellsOnPath[j] % size_t(grid.Width)), bz = int(cellsOnPath[j] / size_t(grid.Width));
				if (StraightWalk(grid, ax, az, bx, bz)) { furthest = j; break; }
			}
			kept.push_back(cellsOnPath[furthest]);
			anchor = furthest;
		}
		for (size_t c : kept) path.push_back(grid.CellCenter(int(c % size_t(grid.Width)), int(c / size_t(grid.Width))));
		// The exact goal at the end when it stands on the grid's surface (not inside a wall).
		if (glm::length(glm::vec2(to.x - path.back().x, to.z - path.back().z)) < grid.Settings.CellSize) path.back() = glm::vec3(to.x, path.back().y, to.z);
		return true;
	}

	void UpdateAgents(Scene& scene, const NavGrid& grid, float dt)
	{
		for (auto [handle, agent] : scene.View<NavAgentComponent>().each())
		{
			Entity entity = scene.Wrap(handle);
			if (!scene.IsActive(entity)) continue;
			const glm::vec3 position = scene.GetWorldPosition(entity);

			// Where to: a followed entity (re-planned when it has moved away from the planned goal), or a point.
			bool hasGoal = agent.HasDestination;
			glm::vec3 goal = agent.Destination;
			if (agent.Follow)
			{
				if (Entity target = scene.FindEntityByUUID(agent.Follow))
				{
					goal = scene.GetWorldPosition(target);
					hasGoal = true;
					agent.RepathTimer -= dt;
					if (agent.RepathTimer <= 0.0f && glm::length(goal - agent.PlannedGoal) > grid.Settings.CellSize)
					{
						agent.Dirty = true;
						agent.RepathTimer = 0.25f;
					}
				}
			}
			if (!hasGoal || !grid.IsValid()) { agent.Path.clear(); continue; }
			if (agent.Dirty)
			{
				agent.Dirty = false;
				agent.PlannedGoal = goal;
				agent.Next = 1;
				agent.PathFailed = !FindPath(grid, position, goal, agent.Path);
				agent.Arrived = false;
			}

			// Along the path: towards its next point, the next one once close.
			glm::vec3 velocity(0.0f);
			const float arrive = std::max(agent.StoppingDistance, 0.05f);
			const bool close = glm::length(glm::vec2(goal.x - position.x, goal.z - position.z)) <= arrive;
			if (!agent.Path.empty() && !close)
			{
				while (agent.Next < agent.Path.size() &&
					glm::length(glm::vec2(agent.Path[agent.Next].x - position.x, agent.Path[agent.Next].z - position.z)) < grid.Settings.CellSize * 0.6f)
				{
					++agent.Next;
				}
				if (agent.Next < agent.Path.size())
				{
					glm::vec3 toward = agent.Path[agent.Next] - position;
					toward.y = 0.0f;
					const float distance = glm::length(toward);
					if (distance > 1e-4f) velocity = toward / distance * agent.Speed;
				}
			}
			agent.Arrived = close || (agent.Next >= agent.Path.size() && !agent.Path.empty());
			if (agent.Arrived && !agent.Follow) agent.HasDestination = false;

			// Moving: through the character controller (gravity included), or straight along the surface.
			if (auto* controller = entity.TryGetComponent<CharacterControllerComponent>())
			{
				agent.Vertical = controller->Grounded ? -2.0f : agent.Vertical - 20.0f * dt;
				Physics::MoveCharacter(scene, entity, (velocity + glm::vec3(0.0f, agent.Vertical, 0.0f)) * dt);
			}
			else if (glm::length(velocity) > 0.0f)
			{
				glm::vec3 next = position + velocity * dt;
				int cx, cz;
				if (grid.CellOf(next, cx, cz) && grid.IsWalkable(cx, cz)) next.y = grid.Heights[size_t(cz) * size_t(grid.Width) + size_t(cx)];
				TransformComponent& transform = entity.GetTransform();
				const glm::vec3 delta = next - position;
				if (Entity parent = entity.GetParent()) transform.Position += glm::vec3(glm::inverse(scene.GetWorldMatrix(parent)) * glm::vec4(delta, 0.0f));
				else transform.Position += delta;
			}

			// Turned towards where it goes (forward is -Z).
			if (glm::length(velocity) > 0.05f && agent.TurnSpeed > 0.0f)
			{
				const float target = std::atan2(-velocity.x, -velocity.z);
				float& yaw = entity.GetTransform().Rotation.y;
				yaw += std::remainder(target - yaw, 6.2831853f) * std::min(1.0f, agent.TurnSpeed * dt);
			}
		}
	}
}
