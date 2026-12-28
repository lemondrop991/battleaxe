#include "NavMesh.h"

#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

#include "Recast.h"
#include "DetourAlloc.h"
#include "DetourCommon.h"
#include "DetourNavMesh.h"
#include "DetourNavMeshBuilder.h"
#include "DetourNavMeshQuery.h"

namespace
{
	float RandomUnit(void) { return static_cast<float>(rand()) / (static_cast<float>(RAND_MAX) + 1.0f); }

	// GoldSrc movement limits, in units.
	// Slightly wider than the default 16-unit NPC half-width so Detour's
	// funnel points leave room for the complete collision box at corners.
	const float AGENT_RADIUS = 20.0f;
	const float STAND_HEIGHT = 72.0f;
	const float CROUCH_HEIGHT = 36.0f;
	const float MAX_CLIMB = 17.0f;
	const float MAX_SLOPE = 46.0f;
	const float CELL_HEIGHT = 4.0f;

	const unsigned char AREA_STAND = 1;
	const unsigned char AREA_CROUCH = 2;

	const int MAX_PATH_POLYS = 512;

	// ---- BSP version 30 ------------------------------------------------------
	enum { LUMP_ENTITIES = 0, LUMP_PLANES = 1, LUMP_TEXTURES = 2, LUMP_VERTEXES = 3, LUMP_TEXINFO = 6,
		LUMP_FACES = 7, LUMP_EDGES = 12, LUMP_SURFEDGES = 13, LUMP_MODELS = 14, LUMP_COUNT = 15 };

	struct Lump { int offset, length; };
	struct Header { int version; Lump lumps[LUMP_COUNT]; };
	struct Plane { float normal[3]; float dist; int type; };
	struct Face { short plane, side; int firstEdge; short numEdges, texInfo; unsigned char styles[4]; int lightOffset; };
	struct Edge { unsigned short v[2]; };
	struct TexInfo { float vecs[2][4]; int mipTex, flags; };
	struct Model { float mins[3], maxs[3], origin[3]; int headNode[4]; int visLeafs, firstFace, numFaces; };

	struct Geometry
	{
		std::vector<float> verts; // Recast coordinates (Y up)
		std::vector<int> tris;
	};

	// A rotation, not a mirror, so triangle winding is preserved.
	void ToRecast(const float *gold, float *out)
	{
		out[0] = gold[0];
		out[1] = gold[2];
		out[2] = -gold[1];
	}

	swnav::Point ToGold(const float *rc)
	{
		swnav::Point p = { rc[0], -rc[2], rc[1] };
		return p;
	}

	template <class T> const T *LumpData(const unsigned char *bsp, const Header &header, int lump, int &count)
	{
		count = header.lumps[lump].length / static_cast<int>(sizeof(T));
		return reinterpret_cast<const T *>(bsp + header.lumps[lump].offset);
	}

	bool SkipTexture(const unsigned char *bsp, const Header &header, int mipTex)
	{
		const Lump &lump = header.lumps[LUMP_TEXTURES];
		if (lump.length < 4)
			return false;

		int count, offset;
		memcpy(&count, bsp + lump.offset, 4);
		if (mipTex < 0 || mipTex >= count || 8 + mipTex * 4 > lump.length)
			return false;

		memcpy(&offset, bsp + lump.offset + 4 + mipTex * 4, 4);
		if (offset < 0 || offset + 16 > lump.length)
			return false;

		char name[17] = { 0 };
		memcpy(name, bsp + lump.offset + offset, 16);
		for (int i = 0; i < 16; i++)
		{
			if (name[i] >= 'A' && name[i] <= 'Z')
				name[i] = static_cast<char>(name[i] - 'A' + 'a');
		}

		// Sky, triggers and liquid surfaces are not floors or walls.
		return strncmp(name, "sky", 3) == 0 || strcmp(name, "aaatrigger") == 0 || name[0] == '!';
	}

	void AddModel(const unsigned char *bsp, const Header &header, int modelIndex, const float *offset, Geometry &out)
	{
		int numModels, numFaces, numPlanes, numVerts, numEdges, numSurfEdges, numTexInfo;
		const Model *models = LumpData<Model>(bsp, header, LUMP_MODELS, numModels);
		const Face *faces = LumpData<Face>(bsp, header, LUMP_FACES, numFaces);
		const Plane *planes = LumpData<Plane>(bsp, header, LUMP_PLANES, numPlanes);
		const float *verts = reinterpret_cast<const float *>(bsp + header.lumps[LUMP_VERTEXES].offset);
		numVerts = header.lumps[LUMP_VERTEXES].length / 12;
		const Edge *edges = LumpData<Edge>(bsp, header, LUMP_EDGES, numEdges);
		const int *surfEdges = LumpData<int>(bsp, header, LUMP_SURFEDGES, numSurfEdges);
		const TexInfo *texInfo = LumpData<TexInfo>(bsp, header, LUMP_TEXINFO, numTexInfo);

		if (modelIndex < 0 || modelIndex >= numModels)
			return;

		const Model &model = models[modelIndex];
		for (int f = model.firstFace; f < model.firstFace + model.numFaces; f++)
		{
			if (f < 0 || f >= numFaces)
				continue;

			const Face &face = faces[f];
			const int planeIndex = static_cast<unsigned short>(face.plane);
			if (planeIndex >= numPlanes || face.numEdges < 3)
				continue;

			if (face.texInfo >= 0 && face.texInfo < numTexInfo && SkipTexture(bsp, header, texInfo[face.texInfo].mipTex))
				continue;

			const int base = static_cast<int>(out.verts.size() / 3);
			int added = 0;
			for (int e = 0; e < face.numEdges; e++)
			{
				const int s = face.firstEdge + e;
				if (s < 0 || s >= numSurfEdges)
					break;

				const int edge = surfEdges[s] >= 0 ? surfEdges[s] : -surfEdges[s];
				if (edge >= numEdges)
					break;

				const int v = edges[edge].v[surfEdges[s] >= 0 ? 0 : 1];
				if (v >= numVerts)
					break;

				const float gold[3] = { verts[v * 3] + offset[0], verts[v * 3 + 1] + offset[1], verts[v * 3 + 2] + offset[2] };
				float rc[3];
				ToRecast(gold, rc);
				out.verts.insert(out.verts.end(), rc, rc + 3);
				added++;
			}

			// The face's plane says which way it points; wind triangles to match,
			// because Recast decides walkability from the winding.
			const float sign = face.side ? -1.0f : 1.0f;
			const float goldNormal[3] = { planes[planeIndex].normal[0] * sign,
				planes[planeIndex].normal[1] * sign, planes[planeIndex].normal[2] * sign };
			float normal[3];
			ToRecast(goldNormal, normal);

			for (int i = 1; i + 1 < added; i++)
			{
				int a = base, b = base + i, c = base + i + 1;
				const float *va = &out.verts[a * 3], *vb = &out.verts[b * 3], *vc = &out.verts[c * 3];
				const float u[3] = { vb[0] - va[0], vb[1] - va[1], vb[2] - va[2] };
				const float w[3] = { vc[0] - va[0], vc[1] - va[1], vc[2] - va[2] };
				const float dot = (u[1] * w[2] - u[2] * w[1]) * normal[0] +
					(u[2] * w[0] - u[0] * w[2]) * normal[1] + (u[0] * w[1] - u[1] * w[0]) * normal[2];

				if (dot < 0.0f)
				{
					const int swap = b;
					b = c;
					c = swap;
				}

				out.tris.push_back(a);
				out.tris.push_back(b);
				out.tris.push_back(c);
			}
		}
	}

	bool NextQuoted(const char *&p, const char *end, std::string &out)
	{
		while (p < end && *p != '"' && *p != '}')
			p++;

		if (p >= end || *p != '"')
			return false;

		const char *start = ++p;
		while (p < end && *p != '"')
			p++;

		out.assign(start, p);
		if (p < end)
			p++;

		return true;
	}

	// Brush entities that are solid and stay put. Doors are left open.
	void AddSolidEntities(const unsigned char *bsp, const Header &header, Geometry &out)
	{
		const char *p = reinterpret_cast<const char *>(bsp + header.lumps[LUMP_ENTITIES].offset);
		const char *end = p + header.lumps[LUMP_ENTITIES].length;

		while (p < end)
		{
			while (p < end && *p != '{')
				p++;

			if (p >= end)
				break;

			p++;

			std::string key, value, className, model;
			float origin[3] = { 0.0f, 0.0f, 0.0f };
			while (NextQuoted(p, end, key) && NextQuoted(p, end, value))
			{
				if (key == "classname")
					className = value;
				else if (key == "model")
					model = value;
				else if (key == "origin")
					sscanf_s(value.c_str(), "%f %f %f", &origin[0], &origin[1], &origin[2]);
			}

			if (model.size() > 1 && model[0] == '*' &&
				(className == "func_wall" || className == "func_wall_toggle"))
				AddModel(bsp, header, atoi(model.c_str() + 1), origin, out);
		}
	}

	struct GapFill
	{
		int x, z;
		unsigned short floor;
	};

	bool HasWalkableSpanAtHeight(const rcHeightfield &heightfield, int x, int z, int floor)
	{
		if (x < 0 || z < 0 || x >= heightfield.width || z >= heightfield.height)
			return false;

		for (const rcSpan *span = heightfield.spans[x + z * heightfield.width]; span; span = span->next)
		{
			if (span->area != RC_NULL_AREA && abs((int)span->smax - floor) <= 2)
				return true;
		}
		return false;
	}

	// Only use straight edge cells as bridge endpoints. Cells with two or more
	// missing neighbours are corners; pairing from them creates diagonal
	// shortcuts around the end of a bridge.
	bool GetFacingBoundaryDirection(const rcHeightfield &heightfield, int x, int z, int floor,
		int &directionX, int &directionZ)
	{
		const int offsets[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
		int missing = 0;
		directionX = 0;
		directionZ = 0;

		for (int d = 0; d < 4; d++)
		{
			if (!HasWalkableSpanAtHeight(heightfield, x + offsets[d][0],
				z + offsets[d][1], floor))
			{
				missing++;
				directionX = offsets[d][0];
				directionZ = offsets[d][1];
			}
		}

		return missing == 1;
	}

	// Stage a synthetic floor cell only when there is no walkable floor there
	// already and the full crouch-height clearance above it is unobstructed.
	bool QueueGapFillCell(const rcHeightfield &heightfield, int x, int z, int floor,
		int walkableHeight, std::vector<GapFill> &pending)
	{
		if (x < 0 || z < 0 || x >= heightfield.width || z >= heightfield.height)
			return false;

		if (HasWalkableSpanAtHeight(heightfield, x, z, floor))
			return true;

		for (const rcSpan *span = heightfield.spans[x + z * heightfield.width]; span; span = span->next)
		{
			// Do not bridge through a solid span or place floor inside a ceiling.
			if ((int)span->smin < floor + walkableHeight && (int)span->smax > floor)
				return false;
		}

		GapFill fill = { x, z, static_cast<unsigned short>(floor > 0 ? floor : 1) };
		pending.push_back(fill);
		return true;
	}

	// Build a supercover line between two real walkable supports. Supercover
	// cells keep the synthetic connection 4-neighbour connected in Recast's
	// compact heightfield, including when the planks meet at a diagonal.
	bool QueueGapConnection(const rcHeightfield &heightfield, int x0, int z0, int x1, int z1,
		int floor0, int floor1, int walkableHeight, std::vector<GapFill> &pending,
		std::vector<GapFill> &lineFills)
	{
		lineFills.clear();
		const int dx = x1 - x0;
		const int dz = z1 - z0;
		const int nx = abs(dx);
		const int nz = abs(dz);
		const int stepX = dx > 0 ? 1 : (dx < 0 ? -1 : 0);
		const int stepZ = dz > 0 ? 1 : (dz < 0 ? -1 : 0);
		const int floor = (floor0 + floor1 + 1) / 2;
		int x = x0, z = z0;
		int ix = 0, iz = 0;

		while (ix < nx || iz < nz)
		{
			const int decision = (1 + 2 * ix) * nz - (1 + 2 * iz) * nx;
			if (decision == 0)
			{
				// The segment crosses a grid corner. Include both side cells so
				// the resulting floor cannot be connected by diagonal contact alone.
				if (!QueueGapFillCell(heightfield, x + stepX, z, floor, walkableHeight, lineFills) ||
					!QueueGapFillCell(heightfield, x, z + stepZ, floor, walkableHeight, lineFills))
					return false;

				x += stepX;
				z += stepZ;
				ix++;
				iz++;
			}
			else if (decision < 0)
			{
				x += stepX;
				ix++;
			}
			else
			{
				z += stepZ;
				iz++;
			}

			if (x != x1 || z != z1)
			{
				if (!QueueGapFillCell(heightfield, x, z, floor, walkableHeight, lineFills))
					return false;
			}
		}

		pending.insert(pending.end(), lineFills.begin(), lineFills.end());
		return true;
	}

	// Connect nearby, nearly level opposing straight edges regardless of their angle.
	// Corner cells are excluded so synthetic spans cannot round off bridge entrances.
	// Only original filtered spans may act as endpoints; every connection is
	// clearance-checked and limited to 64 world units between real supports.
	struct BoundaryEndpoint
	{
		int x, z;
		int floor;
		int directionX, directionZ;
		int bestPartner;
		int bestDistanceSquared;
	};

	bool EndpointComesBefore(const BoundaryEndpoint &a, const BoundaryEndpoint &b)
	{
		if (a.z != b.z) return a.z < b.z;
		if (a.x != b.x) return a.x < b.x;
		return a.floor < b.floor;
	}

	// Connect opposing straight edges with one-to-one nearest-neighbour pairs.
	// A boundary cell can no longer generate several competing synthetic bridges
	// across the same seam, which previously made the resulting contour messy.
	void FillNarrowWalkableGaps(rcContext *context, rcHeightfield &heightfield,
		int walkableClimb, int walkableHeight, float cellSize)
	{
		std::vector<BoundaryEndpoint> endpoints;
		std::vector<GapFill> fills;
		std::vector<GapFill> lineFills;
		lineFills.reserve(32);

		const float maxGapCells = 64.0f / cellSize;
		const float maxGapDistanceSquared = maxGapCells * maxGapCells;
		const int maxGapSearchCells = static_cast<int>(ceilf(maxGapCells));

		// Collect only exposed straight edges. Corners and interior cells are
		// intentionally excluded so the bridge footprint does not grow diagonally.
		for (int z = 0; z < heightfield.height; z++)
		{
			for (int x = 0; x < heightfield.width; x++)
			{
				for (const rcSpan *span = heightfield.spans[x + z * heightfield.width]; span; span = span->next)
				{
					if (span->area == RC_NULL_AREA)
						continue;

					int directionX = 0, directionZ = 0;
					if (!GetFacingBoundaryDirection(heightfield, x, z, span->smax, directionX, directionZ))
						continue;

					BoundaryEndpoint endpoint = {
						x, z, (int)span->smax, directionX, directionZ, -1,
						static_cast<int>(maxGapDistanceSquared) + 1
					};
					endpoints.push_back(endpoint);
				}
			}
		}

		std::sort(endpoints.begin(), endpoints.end(), EndpointComesBefore);

		// Each endpoint selects its single nearest valid opposing edge. Search
		// spatially in the sorted endpoint list instead of comparing every pair.
		for (size_t i = 0; i < endpoints.size(); i++)
		{
			BoundaryEndpoint &left = endpoints[i];

			for (int dz = -maxGapSearchCells; dz <= maxGapSearchCells; dz++)
			{
				for (int dx = -maxGapSearchCells; dx <= maxGapSearchCells; dx++)
				{
					const int distanceSquared = dx * dx + dz * dz;
					if (distanceSquared <= 1 || static_cast<float>(distanceSquared) > maxGapDistanceSquared)
						continue;

					const int nx = left.x + dx;
					const int nz = left.z + dz;
					if (nx < 0 || nz < 0 || nx >= heightfield.width || nz >= heightfield.height)
						continue;

					BoundaryEndpoint key = { nx, nz, 0, 0, 0, -1, 0 };
					std::vector<BoundaryEndpoint>::iterator candidate =
						std::lower_bound(endpoints.begin(), endpoints.end(), key, EndpointComesBefore);

					for (; candidate != endpoints.end() && candidate->x == nx && candidate->z == nz; ++candidate)
					{
						const size_t j = static_cast<size_t>(candidate - endpoints.begin());
						if (j == i || abs(left.floor - candidate->floor) > 2)
							continue;

						// The straight boundary normals must face toward one another.
						const float distance = sqrtf(static_cast<float>(distanceSquared));
						const float alignment = 0.65f * distance;
						if (left.directionX * dx + left.directionZ * dz < alignment ||
							candidate->directionX * -dx + candidate->directionZ * -dz < alignment)
							continue;

						if (distanceSquared < left.bestDistanceSquared ||
							(distanceSquared == left.bestDistanceSquared && (left.bestPartner < 0 || j < (size_t)left.bestPartner)))
						{
							left.bestDistanceSquared = distanceSquared;
							left.bestPartner = static_cast<int>(j);
						}
					}
				}
			}
		}

		// Accept only reciprocal choices. This prevents one edge segment from
		// fanning out to several partners and creating overlapping synthetic floor.
		for (size_t i = 0; i < endpoints.size(); i++)
		{
			const int partnerIndex = endpoints[i].bestPartner;
			if (partnerIndex < 0 || static_cast<size_t>(partnerIndex) <= i)
				continue;

			const BoundaryEndpoint &left = endpoints[i];
			const BoundaryEndpoint &right = endpoints[partnerIndex];
			if (right.bestPartner != static_cast<int>(i))
				continue;

			QueueGapConnection(heightfield, left.x, left.z, right.x, right.z,
				left.floor, right.floor, walkableHeight, fills, lineFills);
		}

		// Adjacent reciprocal pairs can still share raster cells. Merge those
		// duplicates before adding the spans to the heightfield.
		std::sort(fills.begin(), fills.end(), [](const GapFill &a, const GapFill &b)
		{
			if (a.z != b.z) return a.z < b.z;
			if (a.x != b.x) return a.x < b.x;
			return a.floor < b.floor;
		});
		fills.erase(std::unique(fills.begin(), fills.end(), [](const GapFill &a, const GapFill &b)
		{
			return a.x == b.x && a.z == b.z && a.floor == b.floor;
		}), fills.end());

		for (size_t i = 0; i < fills.size(); i++)
		{
			const GapFill &fill = fills[i];
			const unsigned short bottom = fill.floor > 0 ? fill.floor - 1 : 0;
			rcAddSpan(context, heightfield, fill.x, fill.z, bottom, fill.floor,
				RC_WALKABLE_AREA, walkableClimb);
		}
	}

	bool Fail(char *error, int errorSize, const char *text)
	{
		if (error != 0 && errorSize > 0)
		{
			strncpy_s(error, errorSize, text, _TRUNCATE);
		}

		return false;
	}

	// Owns the Recast working data so that every exit path frees it.
	struct BuildData
	{
		rcHeightfield *solid;
		rcCompactHeightfield *compact;
		rcContourSet *contours;
		rcPolyMesh *mesh;
		rcPolyMeshDetail *detail;

		BuildData() : solid(rcAllocHeightfield()), compact(rcAllocCompactHeightfield()),
			contours(rcAllocContourSet()), mesh(rcAllocPolyMesh()), detail(rcAllocPolyMeshDetail()) {}

		~BuildData()
		{
			rcFreeHeightField(solid);
			rcFreeCompactHeightfield(compact);
			rcFreeContourSet(contours);
			rcFreePolyMesh(mesh);
			rcFreePolyMeshDetail(detail);
		}
	};

	void PolyCentre(const dtMeshTile *tile, const dtPoly *poly, float *centre)
	{
		centre[0] = centre[1] = centre[2] = 0.0f;
		for (int i = 0; i < poly->vertCount; i++)
		{
			const float *v = &tile->verts[poly->verts[i] * 3];
			centre[0] += v[0] / poly->vertCount;
			centre[1] += v[1] / poly->vertCount;
			centre[2] += v[2] / poly->vertCount;
		}
	}
}

namespace swnav
{
	NavMesh::NavMesh(void) : m_mesh(0), m_query(0) {}

	NavMesh::~NavMesh(void)
	{
		Clear();
	}

	bool NavMesh::Save(const char *path) const
	{
		if (!IsLoaded() || !path)
			return false;

		const dtMeshTile *tile = static_cast<const dtNavMesh *>(m_mesh)->getTile(0);
		if (!tile || !tile->header || !tile->data || tile->dataSize <= 0)
			return false;

		const unsigned int magic = 0x4D4E5753; // "SWNM"
		const unsigned int version = 3;
		FILE *file = 0;
		fopen_s(&file, path, "wb");
		if (!file)
			return false;

		const bool ok = fwrite(&magic, sizeof(magic), 1, file) == 1 &&
			fwrite(&version, sizeof(version), 1, file) == 1 &&
			fwrite(&tile->dataSize, sizeof(tile->dataSize), 1, file) == 1 &&
			fwrite(tile->data, 1, tile->dataSize, file) == (size_t)tile->dataSize;
		fclose(file);
		return ok;
	}

	bool NavMesh::Load(const char *path)
	{
		Clear();
		if (!path)
			return false;

		FILE *file = 0;
		fopen_s(&file, path, "rb");
		if (!file)
			return false;

		unsigned int magic = 0, version = 0;
		int dataSize = 0;
		bool ok = fread(&magic, sizeof(magic), 1, file) == 1 &&
			fread(&version, sizeof(version), 1, file) == 1 &&
			fread(&dataSize, sizeof(dataSize), 1, file) == 1 &&
			magic == 0x4D4E5753 && version == 3 && dataSize > 0 && dataSize <= 64 * 1024 * 1024;

		unsigned char *data = ok ? (unsigned char *)dtAlloc(dataSize, DT_ALLOC_PERM) : 0;
		if (ok && (!data || fread(data, 1, dataSize, file) != (size_t)dataSize))
			ok = false;
		fclose(file);

		if (!ok)
		{
			if (data)
				dtFree(data);
			return false;
		}

		m_mesh = dtAllocNavMesh();
		if (!m_mesh || dtStatusFailed(m_mesh->init(data, dataSize, DT_TILE_FREE_DATA)))
		{
			if (m_mesh)
				dtFreeNavMesh(m_mesh);
			m_mesh = 0;
			dtFree(data);
			return false;
		}

		m_query = dtAllocNavMeshQuery();
		if (!m_query || dtStatusFailed(m_query->init(m_mesh, 8192)))
		{
			Clear();
			return false;
		}
		return true;
	}

	void NavMesh::Clear(void)
	{
		dtFreeNavMeshQuery(m_query);
		dtFreeNavMesh(m_mesh);
		m_query = 0;
		m_mesh = 0;
	}

	bool NavMesh::Build(const unsigned char *bsp, int size, float standClearance, float crouchClearance, char *error, int errorSize)
	{
		Clear();

		Header header;
		if (bsp == 0 || size < static_cast<int>(sizeof(Header)))
			return Fail(error, errorSize, "file too small");

		memcpy(&header, bsp, sizeof(Header));
		if (header.version != 30)
			return Fail(error, errorSize, "not a version 30 BSP");

		for (int i = 0; i < LUMP_COUNT; i++)
		{
			if (header.lumps[i].offset < 0 || header.lumps[i].length < 0 ||
				header.lumps[i].offset > size - header.lumps[i].length)
				return Fail(error, errorSize, "BSP lump out of bounds");
		}

		Geometry geometry;
		const float noOffset[3] = { 0.0f, 0.0f, 0.0f };
		AddModel(bsp, header, 0, noOffset, geometry);
		AddSolidEntities(bsp, header, geometry);

		if (geometry.tris.empty())
			return Fail(error, errorSize, "no geometry");

		const float *verts = &geometry.verts[0];
		const int *tris = &geometry.tris[0];
		const int numVerts = static_cast<int>(geometry.verts.size() / 3);
		const int numTris = static_cast<int>(geometry.tris.size() / 3);

		float bmin[3], bmax[3];
		rcCalcBounds(verts, numVerts, bmin, bmax);
		bmax[1] += STAND_HEIGHT;

		// Coarser cells on very large maps keep memory and build time bounded.
		float cellSize = 8.0f;
		int width = 0, height = 0;
		rcCalcGridSize(bmin, bmax, cellSize, &width, &height);
		if (static_cast<double>(width) * height > 2000000.0)
		{
			cellSize = 12.0f;
			rcCalcGridSize(bmin, bmax, cellSize, &width, &height);
		}

		const int walkableHeight = static_cast<int>(ceilf(CROUCH_HEIGHT / CELL_HEIGHT));
		const int walkableClimb = static_cast<int>(floorf(MAX_CLIMB / CELL_HEIGHT));
		const int standRadius = static_cast<int>(ceilf(standClearance / cellSize));
		const int crouchRadius = static_cast<int>(ceilf(crouchClearance / cellSize));

		rcContext context(false);
		BuildData data;
		if (!data.solid || !data.compact || !data.contours || !data.mesh || !data.detail ||
			!rcCreateHeightfield(&context, *data.solid, width, height, bmin, bmax, cellSize, CELL_HEIGHT))
			return Fail(error, errorSize, "out of memory");

		std::vector<unsigned char> areas(numTris, 0);
		rcMarkWalkableTriangles(&context, MAX_SLOPE, verts, numVerts, tris, numTris, &areas[0]);
		if (!rcRasterizeTriangles(&context, verts, numVerts, tris, &areas[0], numTris, *data.solid, walkableClimb))
			return Fail(error, errorSize, "rasterization failed");

		rcFilterLowHangingWalkableObstacles(&context, walkableClimb, *data.solid);
		rcFilterLedgeSpans(&context, walkableHeight, walkableClimb, *data.solid);
		rcFilterWalkableLowHeightSpans(&context, walkableHeight, *data.solid);

		// Fill only small seams after Recast's ledge/clearance filters. Keep the
		// generated contour conservative so it cannot cut across real openings.
		FillNarrowWalkableGaps(&context, *data.solid, walkableClimb, walkableHeight, cellSize);

		if (!rcBuildCompactHeightfield(&context, walkableHeight, walkableClimb, *data.solid, *data.compact))
			return Fail(error, errorSize, "compact heightfield failed");

		// Places too low to stand in become their own area.
		for (int i = 0; i < data.compact->spanCount; i++)
		{
			if (data.compact->areas[i] != RC_NULL_AREA)
				data.compact->areas[i] = data.compact->spans[i].h * CELL_HEIGHT < STAND_HEIGHT ? AREA_CROUCH : AREA_STAND;
		}

		// Keep the wider standing clearance without eroding away narrow
		// passages that are valid when crouching.
		if (!rcBuildDistanceField(&context, *data.compact))
			return Fail(error, errorSize, "distance field failed");

		for (int i = 0; i < data.compact->spanCount; i++)
		{
			const unsigned char area = data.compact->areas[i];
			if (area == RC_NULL_AREA)
				continue;

			const int radius = area == AREA_CROUCH ? crouchRadius : standRadius;
			if (radius > 0 && data.compact->dist[i] < radius * 2)
				data.compact->areas[i] = RC_NULL_AREA;
		}

		const int maxEdge = static_cast<int>(256.0f / cellSize);
		if (!rcBuildRegions(&context, *data.compact, 0, 16, 64) ||
			!rcBuildContours(&context, *data.compact, 1.3f, maxEdge, *data.contours) ||
			!rcBuildPolyMesh(&context, *data.contours, DT_VERTS_PER_POLYGON, *data.mesh) ||
			!rcBuildPolyMeshDetail(&context, *data.mesh, *data.compact, cellSize * 6.0f, CELL_HEIGHT, *data.detail))
			return Fail(error, errorSize, "navmesh generation failed");

		rcPolyMesh &mesh = *data.mesh;
		if (mesh.npolys <= 0)
			return Fail(error, errorSize, "no walkable area");

		if (mesh.nverts >= 0xffff)
			return Fail(error, errorSize, "map too large for a single navmesh tile");

		for (int i = 0; i < mesh.npolys; i++)
			mesh.flags[i] = 1;

		dtNavMeshCreateParams params;
		memset(&params, 0, sizeof(params));
		params.verts = mesh.verts;
		params.vertCount = mesh.nverts;
		params.polys = mesh.polys;
		params.polyAreas = mesh.areas;
		params.polyFlags = mesh.flags;
		params.polyCount = mesh.npolys;
		params.nvp = mesh.nvp;
		params.detailMeshes = data.detail->meshes;
		params.detailVerts = data.detail->verts;
		params.detailVertsCount = data.detail->nverts;
		params.detailTris = data.detail->tris;
		params.detailTriCount = data.detail->ntris;
		params.walkableHeight = CROUCH_HEIGHT;
		params.walkableRadius = AGENT_RADIUS;
		params.walkableClimb = MAX_CLIMB;
		rcVcopy(params.bmin, mesh.bmin);
		rcVcopy(params.bmax, mesh.bmax);
		params.cs = mesh.cs;
		params.ch = mesh.ch;
		params.buildBvTree = true;

		unsigned char *navData = 0;
		int navSize = 0;
		if (!dtCreateNavMeshData(&params, &navData, &navSize))
			return Fail(error, errorSize, "Detour data creation failed");

		m_mesh = dtAllocNavMesh();
		if (!m_mesh || dtStatusFailed(m_mesh->init(navData, navSize, DT_TILE_FREE_DATA)))
		{
			dtFree(navData);
			Clear();
			return Fail(error, errorSize, "Detour mesh init failed");
		}

		m_query = dtAllocNavMeshQuery();
		if (!m_query || dtStatusFailed(m_query->init(m_mesh, 8192)))
		{
			Clear();
			return Fail(error, errorSize, "Detour query init failed");
		}

		return true;
	}

	int NavMesh::PolyCount(void) const
	{
		if (!m_mesh)
			return 0;

		const dtMeshTile *tile = static_cast<const dtNavMesh *>(m_mesh)->getTile(0);
		return tile->header ? tile->header->polyCount : 0;
	}

	int NavMesh::FindPath(const Point &start, const Point &goal, PathPoint *out, int maxPoints, float cornerClearance, bool *partial) const
	{
		if (partial)
			*partial = false;

		if (!IsLoaded() || out == 0 || maxPoints < 2)
			return 0;

		const float goldStart[3] = { start.x, start.y, start.z };
		const float goldGoal[3] = { goal.x, goal.y, goal.z };
		float from[3], to[3], nearFrom[3], nearTo[3];
		ToRecast(goldStart, from);
		ToRecast(goldGoal, to);

		// GoldSrc Z becomes Recast Y. Tight vertical snapping prevents a player
		// on a ledge from attaching to a lower floor directly underneath.
		const float startExtents[3] = { 32.0f, 20.0f, 32.0f };
		const float goalExtents[3] = { 64.0f, 40.0f, 64.0f };
		const dtQueryFilter filter;
		dtPolyRef startRef = 0, goalRef = 0;
		m_query->findNearestPoly(from, startExtents, &filter, &startRef, nearFrom);
		m_query->findNearestPoly(to, goalExtents, &filter, &goalRef, nearTo);
		if (!startRef || !goalRef)
			return 0;

		dtPolyRef polys[MAX_PATH_POLYS];
		int numPolys = 0;
		m_query->findPath(startRef, goalRef, nearFrom, nearTo, &filter, polys, &numPolys, MAX_PATH_POLYS);
		if (numPolys <= 0)
			return 0;

		if (polys[numPolys - 1] != goalRef)
		{
			if (partial)
				*partial = true;

			m_query->closestPointOnPoly(polys[numPolys - 1], to, nearTo, 0);
		}

		float straight[64 * 3];
		unsigned char flags[64];
		dtPolyRef refs[64];
		int count = 0;
		m_query->findStraightPath(nearFrom, nearTo, polys, numPolys, straight, flags, refs, &count,
			maxPoints < 64 ? maxPoints : 64, DT_STRAIGHTPATH_AREA_CROSSINGS);

		for (int i = 0; i < count; i++)
		{
			out[i].pos = ToGold(&straight[i * 3]);
			unsigned char area = 0;
			if (refs[i])
				m_mesh->getPolyArea(refs[i], &area);

			out[i].crouch = area == AREA_CROUCH;

			// Keep the generated mesh permissive, but pull intermediate funnel
			// corners into the centre of their corridor polygon. This gives the
			// NPC hull turning room without deleting narrow walkable regions.
			if (cornerClearance > 0.0f && i > 0 && i < count - 1 && refs[i])
			{
				const dtMeshTile *tile = 0;
				const dtPoly *poly = 0;
				if (dtStatusSucceed(m_mesh->getTileAndPolyByRef(refs[i], &tile, &poly)))
				{
					float centre[3];
					PolyCentre(tile, poly, centre);
					const swnav::Point middle = ToGold(centre);
					const float dx = middle.x - out[i].pos.x;
					const float dy = middle.y - out[i].pos.y;
					const float distance = sqrtf(dx * dx + dy * dy);
					if (distance > 0.01f)
					{
						const float inset = cornerClearance < distance * 0.5f ? cornerClearance : distance * 0.5f;
						out[i].pos.x += dx / distance * inset;
						out[i].pos.y += dy / distance * inset;
					}
				}
			}
		}

		return count;
	}

	bool NavMesh::RandomPointAround(const Point &centre, float radius, Point &out) const
	{
		if (!IsLoaded() || radius <= 0.0f)
			return false;

		const float gold[3] = { centre.x, centre.y, centre.z };
		float recast[3], nearest[3], randomPoint[3];
		ToRecast(gold, recast);
		const float extents[3] = { 64.0f, 64.0f, 64.0f };
		const dtQueryFilter filter;
		dtPolyRef startRef = 0, randomRef = 0;
		if (dtStatusFailed(m_query->findNearestPoly(recast, extents, &filter, &startRef, nearest)) || !startRef)
			return false;
		if (dtStatusFailed(m_query->findRandomPointAroundCircle(startRef, nearest, radius, &filter,
			RandomUnit, &randomRef, randomPoint)) || !randomRef)
			return false;

		out = ToGold(randomPoint);
		return true;
	}

	int NavMesh::Validate(PointTest test)
	{
		if (!IsLoaded() || !test)
			return 0;

		const dtMeshTile *tile = static_cast<const dtNavMesh *>(m_mesh)->getTile(0);
		const dtPolyRef base = m_mesh->getPolyRefBase(tile);
		int removed = 0;

		for (int i = 0; i < tile->header->polyCount; i++)
		{
			float centre[3], onSurface[3];
			PolyCentre(tile, &tile->polys[i], centre);
			if (dtStatusSucceed(m_query->closestPointOnPoly(base | i, centre, onSurface, 0)))
				dtVcopy(centre, onSurface);

			if (!test(ToGold(centre), tile->polys[i].getArea() == AREA_CROUCH))
			{
				m_mesh->setPolyFlags(base | i, 0);
				removed++;
			}
		}

		return removed;
	}

	void NavMesh::VisitEdgesNear(const Point &centre, float radius, int maxEdges, EdgeVisitor visit) const
	{
		if (!IsLoaded() || !visit)
			return;

		const dtMeshTile *tile = static_cast<const dtNavMesh *>(m_mesh)->getTile(0);
		int drawn = 0;

		for (int i = 0; i < tile->header->polyCount && drawn < maxEdges; i++)
		{
			const dtPoly &poly = tile->polys[i];
			float middle[3];
			PolyCentre(tile, &poly, middle);

			const Point p = ToGold(middle);
			const float dx = p.x - centre.x, dy = p.y - centre.y, dz = p.z - centre.z;
			if (poly.flags == 0 || dx * dx + dy * dy + dz * dz > radius * radius)
				continue;

			for (int j = 0; j < poly.vertCount && drawn < maxEdges; j++, drawn++)
			{
				visit(ToGold(&tile->verts[poly.verts[j] * 3]),
					ToGold(&tile->verts[poly.verts[(j + 1) % poly.vertCount] * 3]), poly.getArea() == AREA_CROUCH);
			}
		}
	}
}
