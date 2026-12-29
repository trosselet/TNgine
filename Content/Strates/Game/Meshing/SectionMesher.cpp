#include "SectionMesher.h"

#include <algorithm>
#include <cstring>

#include <Game/Base/Noise.h>

#include <Game/Blocks/FluidBlock.h>

#include "ShapeBuilder.h"

namespace Strates
{
	namespace
	{
		// The section and one cell all around it.
		constexpr int kPadded = kSectionSize + 2;
		constexpr int kStepX = 1, kStepZ = kPadded, kStepY = kPadded * kPadded;
		constexpr int Padded(int x, int y, int z) { return (x + 1) * kStepX + (z + 1) * kStepZ + (y + 1) * kStepY; }

		struct Workspace
		{
			std::array<BlockId, kPadded * kPadded * kPadded> Ids;
			std::array<std::uint8_t, kPadded * kPadded * kPadded> Meta;
			std::array<std::uint8_t, kPadded * kPadded * kPadded> Light;
		};

		void Gather(const ColumnNeighbourhood& around, int section, Workspace& work)
		{
			for (int y = -1; y <= kSectionSize; ++y)
			{
				const int worldY = section * kSectionSize + y;
				for (int z = -1; z <= kSectionSize; ++z)
				{
					BlockId* ids = &work.Ids[std::size_t(Padded(-1, y, z))];
					std::uint8_t* meta = &work.Meta[std::size_t(Padded(-1, y, z))];
					std::uint8_t* light = &work.Light[std::size_t(Padded(-1, y, z))];
					if (worldY < 0 || worldY >= kWorldHeight)
					{
						std::memset(ids, 0, kPadded * sizeof(BlockId));
						std::memset(meta, 0, kPadded);
						std::memset(light, worldY < 0 ? 0 : kMaxLight << 4, kPadded);
						continue;
					}
					const std::size_t s = std::size_t(worldY >> kSectionBits);
					const int row = z < 0 ? 0 : z >= kSectionSize ? 2 : 1;
					const int localY = worldY & kSectionMask, localZ = z & kSectionMask;
					const ColumnData* columns = &around[std::size_t(row * 3)];
					ids[0] = columns[0].Blocks[s]->Ids[std::size_t(CellIndex(kSectionMask, localY, localZ))];
					meta[0] = columns[0].Blocks[s]->Meta[std::size_t(CellIndex(kSectionMask, localY, localZ))];
					meta[kPadded - 1] = columns[2].Blocks[s]->Meta[std::size_t(CellIndex(0, localY, localZ))];
					std::memcpy(meta + 1, &columns[1].Blocks[s]->Meta[std::size_t(CellIndex(0, localY, localZ))], kSectionSize);
					light[0] = (*columns[0].Light[s])[std::size_t(CellIndex(kSectionMask, localY, localZ))];
					std::memcpy(ids + 1, &columns[1].Blocks[s]->Ids[std::size_t(CellIndex(0, localY, localZ))], kSectionSize * sizeof(BlockId));
					std::memcpy(light + 1, &(*columns[1].Light[s])[std::size_t(CellIndex(0, localY, localZ))], kSectionSize);
					ids[kPadded - 1] = columns[2].Blocks[s]->Ids[std::size_t(CellIndex(0, localY, localZ))];
					light[kPadded - 1] = (*columns[2].Light[s])[std::size_t(CellIndex(0, localY, localZ))];
				}
			}
		}

		// The height of a fluid at the four corners of a cell: what the cells around each corner have on
		// average, so that a slope has no steps.
		std::array<float, 4> FluidRise(const Workspace& work, int at)
		{
			const BlockId fluid = work.Ids[std::size_t(at)];
			std::array<float, 4> rise;
			for (int corner = 0; corner < 4; ++corner)
			{
				const int x = corner & 1 ? kStepX : -kStepX, z = corner & 2 ? kStepZ : -kStepZ;
				float sum = 0.0f, count = 0.0f, most = 0.0f;
				for (const int cell : { at, at + x, at + z, at + x + z })
				{
					if (work.Ids[std::size_t(cell)] != fluid) continue;
					if (work.Ids[std::size_t(cell + kStepY)] == fluid) most = 1.0f;
					sum += std::min(FluidBlock::Level(work.Meta[std::size_t(cell)]), 0.875f);
					count += 1.0f;
				}
				rise[std::size_t(corner)] = std::max(most, sum / count);
			}
			return rise;
		}

		// For each face and corner: the steps to the two cells beside the corner, in the layer in front.
		struct CornerSteps { int Front; int Side[4][2]; };
		const std::array<CornerSteps, kFaces>& Steps()
		{
			static const auto steps = []
			{
				std::array<CornerSteps, kFaces> all{};
				for (int face = 0; face < kFaces; ++face)
				{
					const glm::ivec3 n = FaceNormal(face);
					all[std::size_t(face)].Front = n.x * kStepX + n.y * kStepY + n.z * kStepZ;
					const int axis = face / 2;
					for (std::size_t corner = 0; corner < 4; ++corner)
					{
						const glm::ivec3 side = FaceCorners(face)[corner] * 2 - 1;
						const int along[3] = { side.x * kStepX, side.y * kStepY, side.z * kStepZ };
						all[std::size_t(face)].Side[corner][0] = along[(axis + 1) % 3];
						all[std::size_t(face)].Side[corner][1] = along[(axis + 2) % 3];
					}
				}
				return all;
			}();
			return steps;
		}
	}

	SectionMesh BuildSectionMesh(const ColumnNeighbourhood& around, int section, const BlockRegistry& blocks)
	{
		SectionMesh mesh;
		const ColumnData& column = around[4];
		const auto& cells = column.Blocks[std::size_t(section)];
		if (cells == EmptySection()) return mesh;

		thread_local Workspace work;
		Gather(around, section, work);
		const BlockTraits* traits = blocks.TraitsTable();
		const auto& steps = Steps();
		ShapeBuilder shape(mesh);

		for (int y = 0; y < kSectionSize; ++y)
			for (int z = 0; z < kSectionSize; ++z)
				for (int x = 0; x < kSectionSize; ++x)
				{
					const int at = Padded(x, y, z);
					const BlockId id = work.Ids[std::size_t(at)];
					if (id == kAir) continue;
					const BlockTraits& own = traits[id];
					if (!own.Visible) continue;

					std::array<bool, kFaces> open;
					bool any = false;
					for (std::size_t face = 0; face < kFaces; ++face)
					{
						const BlockId other = work.Ids[std::size_t(at + steps[face].Front)];
						open[face] = !traits[other].HidesNeighbours && !(own.HidesItself && (other == id || (own.Fluid && traits[other].Fluid)));
						any |= open[face];
					}
					if (section == 0 && y == 0) open[std::size_t(Face::Down)] = false;   // the bottom of the world is never seen
					if (!any) continue;

					const std::uint16_t color = own.Tinted ? (*column.Tint)[std::size_t(x + z * kSectionSize)] : kWhite;
					const std::uint8_t meta = cells->Meta[std::size_t(CellIndex(x, y, z))];
					const Block& block = blocks.Get(id);

					if (!own.FullCube)
					{
						ShapeBuilder::Cell cell;
						cell.Local = { x, y, z };
						cell.Seed = HashCell(x, y, z, 5);
						cell.Root = HashCell(x, 0, z, 5);
						cell.Under = work.Ids[std::size_t(at - kStepY)] == id;
						cell.Over = work.Ids[std::size_t(at + kStepY)] == id;
						cell.Light = work.Light[std::size_t(at)];
						cell.Color = color;
						cell.Open = open;
						if (own.Fluid)
						{
							cell.Rise = FluidRise(work, at);
							// Lit by the air around it; a fall is thin and always catches some light.
							int sky = meta == FluidBlock::kFalling ? 15 : 0, glow = meta == FluidBlock::kFalling ? 7 : 0;
							for (const int cellAt : { at, at + kStepX, at - kStepX, at + kStepY, at + kStepZ, at - kStepZ })
							{
								sky = std::max(sky, work.Light[std::size_t(cellAt)] >> 4);
								glow = std::max(glow, work.Light[std::size_t(cellAt)] & 15);
							}
							cell.Light = std::uint8_t((sky << 4) | glow);
						}
						shape.Begin(cell, own.Pass);
						block.BuildShape(shape, meta);
						continue;
					}

					auto& out = mesh.Of(own.Pass);
					for (int face = 0; face < kFaces; ++face)
					{
						if (!open[std::size_t(face)]) continue;
						const CornerSteps& step = steps[std::size_t(face)];
						const int front = at + step.Front;
						const std::uint16_t tile = block.FaceTile(face, meta);
						// The soil under a cover keeps its own colour: its tile says where it is.
						const std::uint16_t faceColor = own.Pass == RenderPass::Opaque && face == int(Face::Down) ? kWhite : color;
						const std::uint32_t flags = own.LightEmitted ? VoxelGlows : 0u;

						const std::uint32_t turn = own.Turned >> face & 1 ? HashCell(x, y + section * kSectionSize, z, 90u + std::uint32_t(face)) : 0u;

						std::array<VoxelVertex, 4> quad;
						std::array<int, 4> shade{}, brightness{};
						for (std::size_t corner = 0; corner < 4; ++corner)
						{
							const int sideA = front + step.Side[corner][0], sideB = front + step.Side[corner][1];
							const int diagonal = sideA + step.Side[corner][1];
							const bool wallA = traits[work.Ids[std::size_t(sideA)]].HidesNeighbours, wallB = traits[work.Ids[std::size_t(sideB)]].HidesNeighbours;
							const bool wallC = traits[work.Ids[std::size_t(diagonal)]].HidesNeighbours;
							shade[corner] = wallA && wallB ? 0 : 3 - int(wallA) - int(wallB) - int(wallC);

							int sky = work.Light[std::size_t(front)] >> 4, glow = work.Light[std::size_t(front)] & 15, count = 1;
							auto mix = [&](int cell, bool wall) { if (wall) return; sky += work.Light[std::size_t(cell)] >> 4; glow += work.Light[std::size_t(cell)] & 15; ++count; };
							mix(sideA, wallA);
							mix(sideB, wallB);
							mix(diagonal, wallC || (wallA && wallB));
							sky = sky * 17 / count;
							glow = glow * 17 / count;
							brightness[corner] = std::max(sky, glow) + shade[corner] * 60;

							const glm::ivec3& c = FaceCorners(face)[corner];
							int u = face / 2 == 1 ? c.x * 16 : (corner == 1 || corner == 2) ? 16 : 0;
							int v = face / 2 == 1 ? c.z * 16 : (1 - c.y) * 16;
							if (turn & 1) u = 16 - u;
							if (turn & 2) v = 16 - v;
							if (turn & 4) std::swap(u, v);
							quad[corner] = MakeVertex((x + c.x) * 16, (y + c.y) * 16, (z + c.z) * 16, shade[corner], tile, u, v, face, flags, sky, glow, faceColor);
						}
						// Split along the diagonal that keeps the shading smooth.
						const std::size_t first = brightness[0] + brightness[2] < brightness[1] + brightness[3] ? 1 : 0;
						for (std::size_t i = 0; i < 4; ++i) out.push_back(quad[(i + first) % 4]);
					}
				}
		return mesh;
	}
}
