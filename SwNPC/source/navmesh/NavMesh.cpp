#include "NavMesh.h"

#include <algorithm>
#include <queue>
#include <float.h>
#include <math.h>
#include <map>
#include <tuple>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <time.h>
#include <unordered_map>
#include <unordered_set>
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
	const float PLAYER_HALF_WIDTH = 16.0f;
	const float STEP_HEIGHT = 18.0f; // sv_stepsize default.
	const int CONTENTS_SOLID_LEAF = -2;
	const int MAX_CLIP_HULL_VISITS = 100000;
	const float CROUCH_CELL_SIZE = 16.0f;
	const float DIRECT_FLOAT_NAVMESH_GROUND_OFFSET = 2.0f;
	const int MAX_CROUCH_SAMPLES = 1000000;
	const int MAX_CROUCH_REGIONS = 100000;
	const int MAX_CROUCH_CEILINGS = 100000;
	const int MAX_CROUCH_BROAD_CEILINGS = 16;
	const int MAX_CROUCH_CANDIDATE_CHECKS = 20000000;
	const size_t MAX_CROUCH_GRID_REFERENCES = 750000;
	const float MAX_CLIMB = 17.0f;
	const int SF_BREAK_TRIGGER_ONLY = 1;

	unsigned int ElapsedMilliseconds(clock_t start)
	{
		const clock_t elapsed = clock() - start;
		return elapsed > 0 ? static_cast<unsigned int>(
			(static_cast<double>(elapsed) * 1000.0) / CLOCKS_PER_SEC) : 0;
	}

	const unsigned char AREA_STAND = 1;
	const unsigned char AREA_CROUCH = 2;

	// Direct BSP meshes retain many more polygons than Recast contours.
	const int MAX_PATH_POLYS = 4096;
	const int MAX_JUMP_ROUTE_CANDIDATES = 128;

	const float MIN_DROP_HEIGHT = 18.0f;   // Anything lower is a step.
	const float MIN_DROP_SAVING = 32.0f;   // Don't leave a walking route for less.
	const float DROP_TAKEOFF_INSET = 20.0f;
	const int MAX_DROP_LANDING_TESTS = 48; // Game traces per search.

	// ---- BSP version 30 ------------------------------------------------------
	enum { LUMP_ENTITIES = 0, LUMP_PLANES = 1, LUMP_TEXTURES = 2, LUMP_VERTEXES = 3, LUMP_NODES = 5,
		LUMP_TEXINFO = 6, LUMP_FACES = 7, LUMP_CLIPNODES = 9, LUMP_LEAFS = 10, LUMP_EDGES = 12,
		LUMP_SURFEDGES = 13, LUMP_MODELS = 14, LUMP_COUNT = 15 };

	struct Lump { int offset, length; };
	struct Header { int version; Lump lumps[LUMP_COUNT]; };
	struct Plane { float normal[3]; float dist; int type; };
	struct Node { int plane; short children[2]; short mins[3], maxs[3]; unsigned short firstFace, numFaces; };
	struct ClipNode { int plane; short children[2]; };
	struct Leaf { int contents, visofs; short mins[3], maxs[3]; unsigned short firstMarkSurface, numMarkSurfaces; unsigned char ambient[4]; };
	struct Face { short plane, side; int firstEdge; short numEdges, texInfo; unsigned char styles[4]; int lightOffset; };
	struct Edge { unsigned short v[2]; };
	struct TexInfo { float vecs[2][4]; int mipTex, flags; };
	struct Model { float mins[3], maxs[3], origin[3]; int headNode[4]; int visLeafs, firstFace, numFaces; };

	struct DirectObstacle
	{
		std::vector<float> footprint; // Recast XZ pairs; orientation is checked during clipping.
		float minZ, maxZ;
		int ownerId;
		float padding;
		bool hasTopPlane;
		float topHeightX, topHeightZ, topHeightOffset;
		bool hasBottomPlane;
		float bottomHeightX, bottomHeightZ, bottomHeightOffset;
		bool carvesWorldspawn;
		DirectObstacle(void) : minZ(0.0f), maxZ(0.0f), ownerId(0), padding(-1.0f),
			hasTopPlane(false), topHeightX(0.0f), topHeightZ(0.0f), topHeightOffset(0.0f),
			hasBottomPlane(false), bottomHeightX(0.0f), bottomHeightZ(0.0f), bottomHeightOffset(0.0f),
			carvesWorldspawn(false) {}
	};

	// One convex piece of a liquid volume, in Recast coordinates.
	struct WaterCell
	{
		std::vector<float> planes; // nx, ny, nz, d; inside is n.p <= d.
		float top, surface, centre[3];
	};

	// Floor of one triangle that lies under deep water.
	struct DeepRegion
	{
		std::vector<float> footprint; // Recast XZ pairs.
		float minY, maxY, surface;
	};

	struct DebugWall
	{
		int ownerId;
		float normal[3];
		std::vector<float> vertices; // GoldSrc XYZ triples, one source BSP face.
	};

	struct Geometry
	{
		std::vector<DebugWall> walls;
		std::vector<float> verts; // Recast coordinates (Y up)
		std::vector<int> tris;
		std::vector<int> triOwners; // Brush-model owner for each triangle; zero is worldspawn.
		std::vector<DirectObstacle> directObstacles;
		std::unordered_set<int> buttonOwners;
		std::vector<WaterCell> water;
		std::vector<std::vector<DeepRegion> > deep; // Per triangle.
		// World model's crouching-player collision hull. Invisible clip brushes
		// have no faces, so they are only found here.
		const ClipNode *clipNodes;
		const Plane *clipPlanes;
		int clipNodeCount, clipPlaneCount, clipRoot;
		Geometry(void) : clipNodes(0), clipPlanes(0), clipNodeCount(0), clipPlaneCount(0), clipRoot(-1) {}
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

	const int CONTENTS_EMPTY_LEAF = -1;
	const int CONTENTS_WATER_LEAF = -3;
	// Deeper than a standing player's waist, where swimming starts.
	const float DEEP_WATER_DEPTH = 36.0f;

	// Turns the half-spaces around a liquid leaf into a cell, unless it is empty.
	void AddWaterCell(const std::vector<float> &planes, Geometry &out)
	{
		const int count = static_cast<int>(planes.size() / 4);
		WaterCell cell;
		cell.top = -1.0e30f;
		float sum[3] = { 0, 0, 0 };
		int corners = 0;
		for (int i = 0; i < count; i++)
			for (int j = i + 1; j < count; j++)
				for (int k = j + 1; k < count; k++)
				{
					const float *a = &planes[i * 4], *b = &planes[j * 4], *d = &planes[k * 4];
					const float bd[3] = { b[1] * d[2] - b[2] * d[1], b[2] * d[0] - b[0] * d[2], b[0] * d[1] - b[1] * d[0] };
					const float da[3] = { d[1] * a[2] - d[2] * a[1], d[2] * a[0] - d[0] * a[2], d[0] * a[1] - d[1] * a[0] };
					const float ab[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
					const float det = a[0] * bd[0] + a[1] * bd[1] + a[2] * bd[2];
					if (fabsf(det) < 0.0001f)
						continue;
					float p[3];
					for (int axis = 0; axis < 3; axis++)
						p[axis] = (a[3] * bd[axis] + b[3] * da[axis] + d[3] * ab[axis]) / det;
					bool inside = true;
					for (int n = 0; inside && n < count; n++)
						inside = planes[n * 4] * p[0] + planes[n * 4 + 1] * p[1] +
							planes[n * 4 + 2] * p[2] <= planes[n * 4 + 3] + 0.05f;
					if (!inside)
						continue;
					for (int axis = 0; axis < 3; axis++)
						sum[axis] += p[axis];
					corners++;
					cell.top = fmaxf(cell.top, p[1]);
				}
		if (corners < 4)
			return;
		for (int axis = 0; axis < 3; axis++)
			cell.centre[axis] = sum[axis] / corners;
		cell.surface = cell.top;
		cell.planes = planes;
		out.water.push_back(cell);
	}

	// Walks a model's visible BSP tree collecting its liquid leaves. A water
	// entity counts everything that is not empty, as the engine does.
	void CollectWater(const unsigned char *bsp, const Header &header, int node, bool entity,
		const float *offset, std::vector<float> &planes, Geometry &out, int depth)
	{
		int nodeCount, leafCount, planeCount;
		const Node *nodes = LumpData<Node>(bsp, header, LUMP_NODES, nodeCount);
		const Leaf *leaves = LumpData<Leaf>(bsp, header, LUMP_LEAFS, leafCount);
		const Plane *bspPlanes = LumpData<Plane>(bsp, header, LUMP_PLANES, planeCount);
		if (node < 0)
		{
			const int leaf = -1 - node;
			if (leaf < leafCount && (entity ? leaves[leaf].contents != CONTENTS_EMPTY_LEAF :
				leaves[leaf].contents == CONTENTS_WATER_LEAF))
				AddWaterCell(planes, out);
			return;
		}
		if (node >= nodeCount || depth > 512 || nodes[node].plane < 0 || nodes[node].plane >= planeCount)
			return;
		const Plane &plane = bspPlanes[nodes[node].plane];
		const float *n = plane.normal;
		const float d = plane.dist + n[0] * offset[0] + n[1] * offset[1] + n[2] * offset[2];
		for (int side = 0; side < 2; side++)
		{
			const float sign = side == 0 ? -1.0f : 1.0f; // Child 0 is in front.
			const float half[4] = { sign * n[0], sign * n[2], -sign * n[1], sign * d };
			planes.insert(planes.end(), half, half + 4);
			CollectWater(bsp, header, nodes[node].children[side], entity, offset, planes, out, depth + 1);
			planes.resize(planes.size() - 4);
		}
	}

	void AddWaterModel(const unsigned char *bsp, const Header &header, int modelIndex,
		const float *offset, bool entity, Geometry &out)
	{
		int modelCount, nodeCount;
		const Model *models = LumpData<Model>(bsp, header, LUMP_MODELS, modelCount);
		LumpData<Node>(bsp, header, LUMP_NODES, nodeCount);
		if (modelIndex < 0 || modelIndex >= modelCount || nodeCount <= 0)
			return;
		const Model &model = models[modelIndex];
		// Bound the leaves at the edge of the model.
		float mins[3], maxs[3];
		for (int axis = 0; axis < 3; axis++)
		{
			const bool known = model.maxs[axis] > model.mins[axis];
			mins[axis] = (known ? model.mins[axis] - 1.0f : -32768.0f) + offset[axis];
			maxs[axis] = (known ? model.maxs[axis] + 1.0f : 32768.0f) + offset[axis];
		}
		const float box[24] = { 1, 0, 0, maxs[0], -1, 0, 0, -mins[0],
			0, 1, 0, maxs[2], 0, -1, 0, -mins[2],
			0, 0, 1, -mins[1], 0, 0, -1, maxs[1] };
		std::vector<float> planes(box, box + 24);
		CollectWater(bsp, header, model.headNode[0], entity, offset, planes, out, 0);
	}

	// Cuts a convex XZ polygon down to the side where a*x + b*z <= limit.
	void ClipHalfPlane(std::vector<float> &polygon, float a, float b, float limit)
	{
		std::vector<float> kept;
		const size_t count = polygon.size() / 2;
		for (size_t i = 0; i < count; i++)
		{
			const float *p = &polygon[i * 2], *q = &polygon[(i + 1) % count * 2];
			const float dp = a * p[0] + b * p[1] - limit, dq = a * q[0] + b * q[1] - limit;
			if (dp <= 0.001f)
				kept.insert(kept.end(), p, p + 2);
			if ((dp < -0.001f && dq > 0.001f) || (dp > 0.001f && dq < -0.001f))
			{
				const float t = dp / (dp - dq);
				kept.push_back(p[0] + (q[0] - p[0]) * t);
				kept.push_back(p[1] + (q[1] - p[1]) * t);
			}
		}
		polygon.swap(kept);
	}

	void FindDeepWaterFloor(Geometry &geometry)
	{
		if (geometry.water.empty())
			return;
		// Stacked cells take the height of the water above them.
		for (size_t i = 0; i < geometry.water.size(); i++)
		{
			WaterCell &cell = geometry.water[i];
			bool rose = true;
			for (int climb = 0; rose && climb < 64; climb++)
			{
				rose = false;
				const float probe[3] = { cell.centre[0], cell.surface + 1.5f, cell.centre[2] };
				for (size_t j = 0; !rose && j < geometry.water.size(); j++)
				{
					const WaterCell &other = geometry.water[j];
					if (other.top <= cell.surface + 1.5f)
						continue;
					bool inside = true;
					for (size_t n = 0; inside && n < other.planes.size(); n += 4)
						inside = other.planes[n] * probe[0] + other.planes[n + 1] * probe[1] +
							other.planes[n + 2] * probe[2] <= other.planes[n + 3] + 0.05f;
					if (inside)
					{
						cell.surface = other.top;
						rose = true;
					}
				}
			}
		}

		geometry.deep.resize(geometry.tris.size() / 3);
		for (size_t t = 0; t < geometry.deep.size(); t++)
		{
			const float *p = &geometry.verts[geometry.tris[t * 3] * 3];
			const float *q = &geometry.verts[geometry.tris[t * 3 + 1] * 3];
			const float *r = &geometry.verts[geometry.tris[t * 3 + 2] * 3];
			const float ux = q[0] - p[0], uy = q[1] - p[1], uz = q[2] - p[2];
			const float vx = r[0] - p[0], vy = r[1] - p[1], vz = r[2] - p[2];
			const float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
			const float length = sqrtf(nx * nx + ny * ny + nz * nz);
			if (length <= 0.001f || ny / length < 0.5f)
				continue; // Not a floor.
			const float heightX = -nx / ny, heightZ = -nz / ny;
			const float base = p[1] - heightX * p[0] - heightZ * p[2];
			for (size_t i = 0; i < geometry.water.size(); i++)
			{
				const WaterCell &cell = geometry.water[i];
				const float corners[6] = { p[0], p[2], q[0], q[2], r[0], r[2] };
				std::vector<float> polygon(corners, corners + 6);
				// Where the floor is far enough under the surface...
				ClipHalfPlane(polygon, heightX, heightZ, cell.surface - DEEP_WATER_DEPTH - 0.5f - base);
				// ...and the space just above it is this water.
				for (size_t n = 0; n < cell.planes.size() && polygon.size() >= 6; n += 4)
				{
					const float *plane = &cell.planes[n];
					ClipHalfPlane(polygon, plane[0] + plane[1] * heightX,
						plane[2] + plane[1] * heightZ, plane[3] - plane[1] * (base + 1.0f));
				}
				if (polygon.size() < 6)
					continue;
				float area = 0.0f;
				for (size_t v = 0; v < polygon.size(); v += 2)
				{
					const size_t w = (v + 2) % polygon.size();
					area += polygon[v] * polygon[w + 1] - polygon[w] * polygon[v + 1];
				}
				if (fabsf(area) < 2.0f)
					continue;
				DeepRegion region;
				region.footprint = polygon;
				region.surface = cell.surface;
				region.minY = 1.0e30f;
				region.maxY = -1.0e30f;
				for (size_t v = 0; v < polygon.size(); v += 2)
				{
					const float y = base + heightX * polygon[v] + heightZ * polygon[v + 1];
					region.minY = fminf(region.minY, y);
					region.maxY = fmaxf(region.maxY, y);
				}
				geometry.deep[t].push_back(region);
			}
		}
	}

	bool InsideFootprint(const std::vector<float> &polygon, float x, float z)
	{
		bool positive = false, negative = false;
		for (size_t i = 0; i < polygon.size(); i += 2)
		{
			const size_t j = (i + 2) % polygon.size();
			const float side = (polygon[j] - polygon[i]) * (z - polygon[i + 1]) -
				(polygon[j + 1] - polygon[i + 1]) * (x - polygon[i]);
			positive = positive || side > 0.001f;
			negative = negative || side < -0.001f;
		}
		return !(positive && negative);
	}

	// Outline of the union of the deep regions at each water surface, so the
	// debug view shows pools rather than triangle pieces.
	void BuildDeepWaterOutline(const Geometry &geometry, std::vector<swnav::Point> &out)
	{
		out.clear();
		std::vector<const DeepRegion *> regions;
		for (size_t t = 0; t < geometry.deep.size(); t++)
			for (size_t i = 0; i < geometry.deep[t].size(); i++)
				regions.push_back(&geometry.deep[t][i]);

		for (size_t r = 0; r < regions.size() && out.size() < 65536; r++)
		{
			const std::vector<float> &polygon = regions[r]->footprint;
			for (size_t i = 0; i < polygon.size(); i += 2)
			{
				const size_t j = (i + 2) % polygon.size();
				const float ax = polygon[i], az = polygon[i + 1];
				const float dx = polygon[j] - ax, dz = polygon[j + 1] - az;
				const float length = sqrtf(dx * dx + dz * dz);
				if (length < 0.5f)
					continue;
				// Split where other regions' corners touch this edge.
				std::vector<float> splits(1, 0.0f);
				splits.push_back(1.0f);
				for (size_t o = 0; o < regions.size(); o++)
					for (size_t v = 0; v < regions[o]->footprint.size(); v += 2)
					{
						const float px = regions[o]->footprint[v] - ax, pz = regions[o]->footprint[v + 1] - az;
						const float t = (px * dx + pz * dz) / (length * length);
						if (t > 0.001f && t < 0.999f && fabsf(px * dz - pz * dx) / length < 0.1f)
							splits.push_back(t);
					}
				std::sort(splits.begin(), splits.end());
				for (size_t k = 0; k + 1 < splits.size(); k++)
				{
					if ((splits[k + 1] - splits[k]) * length < 0.5f)
						continue;
					const float middle = (splits[k] + splits[k + 1]) * 0.5f;
					// Deep water on both sides means an internal seam.
					int covered = 0;
					for (int side = -1; side <= 1; side += 2)
					{
						const float x = ax + dx * middle - dz / length * 0.25f * side;
						const float z = az + dz * middle + dx / length * 0.25f * side;
						for (size_t o = 0; o < regions.size(); o++)
							if (fabsf(regions[o]->surface - regions[r]->surface) < 1.0f &&
								InsideFootprint(regions[o]->footprint, x, z))
							{
								covered++;
								break;
							}
					}
					if (covered > 1)
						continue;
					for (int end = 0; end < 2; end++)
					{
						const float t = splits[k + end];
						const float rc[3] = { ax + dx * t, regions[r]->surface, az + dz * t };
						out.push_back(ToGold(rc));
					}
				}
			}
		}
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

		// Sky, trigger, origin and liquid surfaces are not navigation floors.
		// Do not discard every animated (!-prefixed) texture: animated solid
		// platforms and stair faces are still real BSP collision geometry.
		const char *material = name;
		if (material[0] == '!' || material[0] == '*')
			material++;
		const bool liquid = strncmp(material, "water", 5) == 0 ||
			strncmp(material, "lava", 4) == 0 || strncmp(material, "slime", 5) == 0;
		return strncmp(material, "sky", 3) == 0 || strcmp(material, "aaatrigger") == 0 ||
			strcmp(material, "origin") == 0 || liquid;
	}

	void RotateGoldVector(const float *input, const float *angles, float *output)
	{
		const float pitch = angles[0] * 0.01745329251994329577f;
		const float yaw = angles[1] * 0.01745329251994329577f;
		const float roll = angles[2] * 0.01745329251994329577f;
		const float sp = sinf(pitch), cp = cosf(pitch);
		const float sy = sinf(yaw), cy = cosf(yaw);
		const float sr = sinf(roll), cr = cosf(roll);

		// GoldSrc AngleVectors basis: forward, -right, up.
		const float forward[3] = { cp * cy, cp * sy, -sp };
		const float right[3] = { -sr * sp * cy + cr * sy,
			-sr * sp * sy - cr * cy, -sr * cp };
		const float up[3] = { cr * sp * cy + sr * sy,
			cr * sp * sy - sr * cy, cr * cp };
		for (int axis = 0; axis < 3; axis++)
			output[axis] = input[0] * forward[axis] -
				input[1] * right[axis] + input[2] * up[axis];
	}

	void AddModel(const unsigned char *bsp, const Header &header, int modelIndex,
		const float *offset, Geometry &out, const float *angles = 0, int ownerId = 0)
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

				const float local[3] = { verts[v * 3], verts[v * 3 + 1], verts[v * 3 + 2] };
				float transformed[3];
				if (angles)
					RotateGoldVector(local, angles, transformed);
				else
					memcpy(transformed, local, sizeof(transformed));
				const float gold[3] = { transformed[0] + offset[0],
					transformed[1] + offset[1], transformed[2] + offset[2] };
				float rc[3];
				ToRecast(gold, rc);
				out.verts.insert(out.verts.end(), rc, rc + 3);
				added++;
			}

			// The face's plane says which way it points; wind triangles to match,
			// because Recast decides walkability from the winding.
			const float sign = face.side ? -1.0f : 1.0f;
			const float localNormal[3] = { planes[planeIndex].normal[0] * sign,
				planes[planeIndex].normal[1] * sign, planes[planeIndex].normal[2] * sign };
			float goldNormal[3];
			if (angles)
				RotateGoldVector(localNormal, angles, goldNormal);
			else
				memcpy(goldNormal, localNormal, sizeof(goldNormal));
			float normal[3];
			ToRecast(goldNormal, normal);

			// Preserve original steep BSP faces for the diagnostic export only.
			const float normalLength = sqrtf(goldNormal[0] * goldNormal[0] +
				goldNormal[1] * goldNormal[1] + goldNormal[2] * goldNormal[2]);
			if (added >= 3 && normalLength > 0.001f &&
				fabsf(goldNormal[2]) / normalLength < 0.70710678f)
			{
				DebugWall wall;
				wall.ownerId = ownerId;
				for (int axis = 0; axis < 3; axis++)
					wall.normal[axis] = goldNormal[axis] / normalLength;
				wall.vertices.reserve(static_cast<size_t>(added) * 3);
				for (int vertex = 0; vertex < added; vertex++)
				{
					const swnav::Point point = ToGold(&out.verts[(base + vertex) * 3]);
					wall.vertices.push_back(point.x);
					wall.vertices.push_back(point.y);
					wall.vertices.push_back(point.z);
				}
				out.walls.push_back(wall);
			}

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
				out.triOwners.push_back(ownerId);
			}
		}
	}


	struct ButtonClipPoint
	{
		float x, y;
	};

	float ButtonClipSignedArea(const std::vector<ButtonClipPoint> &polygon)
	{
		double area = 0.0;
		for (size_t i = 0; i < polygon.size(); i++)
		{
			const ButtonClipPoint &a = polygon[i];
			const ButtonClipPoint &b = polygon[(i + 1) % polygon.size()];
			area += static_cast<double>(a.x) * b.y - static_cast<double>(b.x) * a.y;
		}
		return static_cast<float>(area * 0.5);
	}

	void AppendButtonClipPoint(std::vector<ButtonClipPoint> &polygon, const ButtonClipPoint &point)
	{
		if (!polygon.empty())
		{
			const ButtonClipPoint &last = polygon.back();
			const float dx = last.x - point.x, dy = last.y - point.y;
			if (dx * dx + dy * dy <= 0.00000001f)
				return;
		}
		polygon.push_back(point);
	}

	void CleanButtonClipPolygon(std::vector<ButtonClipPoint> &polygon)
	{
		if (polygon.size() > 1)
		{
			const ButtonClipPoint &first = polygon.front();
			const ButtonClipPoint &last = polygon.back();
			const float dx = first.x - last.x, dy = first.y - last.y;
			if (dx * dx + dy * dy <= 0.00000001f)
				polygon.pop_back();
		}

		bool changed = true;
		while (changed && polygon.size() > 3)
		{
			changed = false;
			for (size_t i = 0; i < polygon.size(); i++)
			{
				const ButtonClipPoint &a = polygon[(i + polygon.size() - 1) % polygon.size()];
				const ButtonClipPoint &b = polygon[i];
				const ButtonClipPoint &c = polygon[(i + 1) % polygon.size()];
				const float abx = b.x - a.x, aby = b.y - a.y;
				const float bcx = c.x - b.x, bcy = c.y - b.y;
				const float cross = abx * bcy - aby * bcx;
				const float dot = abx * bcx + aby * bcy;
				const float scale = sqrtf((abx * abx + aby * aby) * (bcx * bcx + bcy * bcy));
				if (fabsf(cross) <= 0.00001f * (scale + 1.0f) && dot >= -0.0001f)
				{
					polygon.erase(polygon.begin() + i);
					changed = true;
					break;
				}
			}
		}
	}

	void ClipButtonPolygonToNodePlane(const std::vector<ButtonClipPoint> &source,
		const Plane &plane, float top, bool keepFront, std::vector<ButtonClipPoint> &output)
	{
		output.clear();
		if (source.size() < 3)
			return;

		for (size_t i = 0; i < source.size(); i++)
		{
			const ButtonClipPoint &a = source[i];
			const ButtonClipPoint &b = source[(i + 1) % source.size()];
			const float distanceA = a.x * plane.normal[0] + a.y * plane.normal[1] +
				top * plane.normal[2] - plane.dist;
			const float distanceB = b.x * plane.normal[0] + b.y * plane.normal[1] +
				top * plane.normal[2] - plane.dist;
			const bool insideA = keepFront ? distanceA >= 0.0f : distanceA <= 0.0f;
			const bool insideB = keepFront ? distanceB >= 0.0f : distanceB <= 0.0f;

			if (insideA != insideB)
			{
				const float denominator = distanceA - distanceB;
				if (fabsf(denominator) > 0.000001f)
				{
					const float fraction = distanceA / denominator;
					ButtonClipPoint intersection = {
						a.x + (b.x - a.x) * fraction,
						a.y + (b.y - a.y) * fraction
					};
					AppendButtonClipPoint(output, intersection);
				}
			}
			if (insideB)
				AppendButtonClipPoint(output, b);
		}

		CleanButtonClipPolygon(output);
		if (output.size() < 3 || fabsf(ButtonClipSignedArea(output)) <= 0.001f)
			output.clear();
	}

	struct ButtonClipWork
	{
		int child;
		int depth;
		std::vector<ButtonClipPoint> polygon;
	};

	// Walk the actual world hull-0 BSP tree. Each node plane clips the button's
	// top footprint into exact front/back polygons; solid leaves are discarded.
	// Unlike point-sampled cells, this preserves diagonal and oblique boundaries.
	bool ClipButtonBoundsAgainstWorld(const Node *nodes, int nodeCount,
		const Leaf *leaves, int leafCount, const Plane *planes, int planeCount,
		int worldHeadNode, float top, const std::vector<ButtonClipPoint> &bounds,
		std::vector<std::vector<ButtonClipPoint> > &walkable)
	{
		if (!leaves || leafCount <= 0 || bounds.size() < 3)
			return false;

		const int MAX_CLIP_VISITS = 100000;
		const size_t MAX_CLIP_FRAGMENTS = 8192;
		std::vector<ButtonClipWork> pending;
		ButtonClipWork first;
		first.child = worldHeadNode;
		first.depth = 0;
		first.polygon = bounds;
		pending.push_back(first);

		int visits = 0;
		while (!pending.empty())
		{
			ButtonClipWork work;
			work.child = pending.back().child;
			work.depth = pending.back().depth;
			work.polygon.swap(pending.back().polygon);
			pending.pop_back();

			if (++visits > MAX_CLIP_VISITS || work.depth > nodeCount + 1)
				return false;
			if (work.polygon.size() < 3)
				continue;

			if (work.child < 0)
			{
				const int leafIndex = -1 - work.child;
				if (leafIndex < 0 || leafIndex >= leafCount)
					return false;
				if (leaves[leafIndex].contents != -2 &&
					fabsf(ButtonClipSignedArea(work.polygon)) > 0.001f)
				{
					if (walkable.size() >= MAX_CLIP_FRAGMENTS)
						return false;
					walkable.push_back(work.polygon);
				}
				continue;
			}

			if (!nodes || work.child >= nodeCount || !planes)
				return false;
			const Node &node = nodes[work.child];
			if (node.plane < 0 || node.plane >= planeCount)
				return false;
			const Plane &plane = planes[node.plane];

			float minimumDistance = FLT_MAX;
			float maximumDistance = -FLT_MAX;
			for (size_t i = 0; i < work.polygon.size(); i++)
			{
				const ButtonClipPoint &point = work.polygon[i];
				const float distance = point.x * plane.normal[0] +
					point.y * plane.normal[1] + top * plane.normal[2] - plane.dist;
				if (distance < minimumDistance) minimumDistance = distance;
				if (distance > maximumDistance) maximumDistance = distance;
			}

			if (minimumDistance >= -0.0001f)
			{
				ButtonClipWork next;
				next.child = node.children[0];
				next.depth = work.depth + 1;
				next.polygon.swap(work.polygon);
				pending.push_back(next);
			}
			else if (maximumDistance <= 0.0001f)
			{
				ButtonClipWork next;
				next.child = node.children[1];
				next.depth = work.depth + 1;
				next.polygon.swap(work.polygon);
				pending.push_back(next);
			}
			else
			{
				std::vector<ButtonClipPoint> front, back;
				ClipButtonPolygonToNodePlane(work.polygon, plane, top, true, front);
				ClipButtonPolygonToNodePlane(work.polygon, plane, top, false, back);
				if (!front.empty())
				{
					ButtonClipWork next;
					next.child = node.children[0];
					next.depth = work.depth + 1;
					next.polygon.swap(front);
					pending.push_back(next);
				}
				if (!back.empty())
				{
					ButtonClipWork next;
					next.child = node.children[1];
					next.depth = work.depth + 1;
					next.polygon.swap(back);
					pending.push_back(next);
				}
			}
			if (pending.size() + walkable.size() > MAX_CLIP_FRAGMENTS)
				return false;
		}
		return true;
	}

	void AddButtonBoundsFloor(const unsigned char *bsp, const Header &header,
		int modelIndex, const float *offset, int ownerId, Geometry &out)
	{
		int modelCount = 0;
		const Model *models = LumpData<Model>(bsp, header, LUMP_MODELS, modelCount);
		if (modelIndex < 0 || modelIndex >= modelCount)
			return;

		const Model &model = models[modelIndex];
		const float width = model.maxs[0] - model.mins[0];
		const float depth = model.maxs[1] - model.mins[1];
		const float height = model.maxs[2] - model.mins[2];
		if (width <= 1.0f || depth <= 1.0f || height < 1.0f)
			return;

		const float top = offset[2] + model.maxs[2];
		bool hasTopFace = false;
		for (size_t triangle = 0; triangle < out.triOwners.size(); triangle++)
		{
			if (out.triOwners[triangle] != ownerId)
				continue;
			const int a = out.tris[triangle * 3];
			const int b = out.tris[triangle * 3 + 1];
			const int c = out.tris[triangle * 3 + 2];
			const float *pa = &out.verts[a * 3];
			const float *pb = &out.verts[b * 3];
			const float *pc = &out.verts[c * 3];
			if (fabsf(pa[1] - top) > 0.01f ||
				fabsf(pb[1] - top) > 0.01f ||
				fabsf(pc[1] - top) > 0.01f)
				continue;

			const float abx = pb[0] - pa[0], abz = pb[2] - pa[2];
			const float acx = pc[0] - pa[0], acz = pc[2] - pa[2];
			if (abz * acx - abx * acz > 0.001f)
			{
				hasTopFace = true;
				break;
			}
		}
		if (hasTopFace)
			return;

		const float minsX = model.mins[0], maxsX = model.maxs[0];
		const float minsY = model.mins[1], maxsY = model.maxs[1];
		std::vector<ButtonClipPoint> bounds;
		bounds.push_back(ButtonClipPoint{ minsX + offset[0], minsY + offset[1] });
		bounds.push_back(ButtonClipPoint{ maxsX + offset[0], minsY + offset[1] });
		bounds.push_back(ButtonClipPoint{ maxsX + offset[0], maxsY + offset[1] });
		bounds.push_back(ButtonClipPoint{ minsX + offset[0], maxsY + offset[1] });

		std::vector<std::vector<ButtonClipPoint> > walkable;
		int nodeCount = 0, leafCount = 0, planeCount = 0, worldModelCount = 0;
		const Node *nodes = LumpData<Node>(bsp, header, LUMP_NODES, nodeCount);
		const Leaf *leaves = LumpData<Leaf>(bsp, header, LUMP_LEAFS, leafCount);
		const Plane *planes = LumpData<Plane>(bsp, header, LUMP_PLANES, planeCount);
		const Model *worldModels = LumpData<Model>(bsp, header, LUMP_MODELS, worldModelCount);
		const bool clippedByWorld = worldModelCount > 0 && leafCount > 0 &&
			ClipButtonBoundsAgainstWorld(nodes, nodeCount, leaves, leafCount, planes,
				planeCount, worldModels[0].headNode[0], top, bounds, walkable);
		if (!clippedByWorld)
			walkable.push_back(bounds); // Keep the fallback walkable if the BSP tree is absent or malformed.

		for (size_t fragment = 0; fragment < walkable.size(); fragment++)
		{
			std::vector<ButtonClipPoint> polygon = walkable[fragment];
			CleanButtonClipPolygon(polygon);
			if (polygon.size() < 3)
				continue;
			if (ButtonClipSignedArea(polygon) < 0.0f)
				std::reverse(polygon.begin(), polygon.end());

			const int base = static_cast<int>(out.verts.size() / 3);
			for (size_t vertex = 0; vertex < polygon.size(); vertex++)
			{
				const float gold[3] = { polygon[vertex].x, polygon[vertex].y, top };
				float point[3];
				ToRecast(gold, point);
				out.verts.insert(out.verts.end(), point, point + 3);
			}
			for (size_t corner = 1; corner + 1 < polygon.size(); corner++)
			{
				out.tris.push_back(base);
				out.tris.push_back(base + static_cast<int>(corner));
				out.tris.push_back(base + static_cast<int>(corner + 1));
				out.triOwners.push_back(ownerId);
			}
		}
	}


	struct ObstaclePoint
	{
		float x, y;
	};

	float ObstacleCross(const ObstaclePoint &a, const ObstaclePoint &b, const ObstaclePoint &c)
	{
		return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
	}

	// Counter-clockwise convex hull; leaves 'hull' empty for degenerate input.
	// Sorts 'points' in place.
	void BuildConvexHull(std::vector<ObstaclePoint> &points, std::vector<ObstaclePoint> &hull)
	{
		hull.clear();
		std::sort(points.begin(), points.end(), [](const ObstaclePoint &a, const ObstaclePoint &b)
		{
			return a.x < b.x || (a.x == b.x && a.y < b.y);
		});
		std::vector<ObstaclePoint> unique;
		unique.reserve(points.size());
		for (size_t i = 0; i < points.size(); i++)
		{
			if (unique.empty() || fabsf(points[i].x - unique.back().x) > 0.001f ||
				fabsf(points[i].y - unique.back().y) > 0.001f)
				unique.push_back(points[i]);
		}
		if (unique.size() < 3)
			return;

		hull.reserve(unique.size() * 2);
		for (size_t i = 0; i < unique.size(); i++)
		{
			while (hull.size() >= 2 &&
				ObstacleCross(hull[hull.size() - 2], hull[hull.size() - 1], unique[i]) <= 0.001f)
				hull.pop_back();
			hull.push_back(unique[i]);
		}
		const size_t lowerSize = hull.size() + 1;
		for (size_t i = unique.size() - 1; i > 0; i--)
		{
			const ObstaclePoint &point = unique[i - 1];
			while (hull.size() >= lowerSize &&
				ObstacleCross(hull[hull.size() - 2], hull[hull.size() - 1], point) <= 0.001f)
				hull.pop_back();
			hull.push_back(point);
		}
		if (hull.size() > 1)
			hull.pop_back();
	}




	// Solid brush entities occupy collision volume as well as exposing walkable
	// top faces. Build a convex XY footprint so direct BSP generation clips
	// other floors passing through the solid volume. The owner's own faces
	// remain walkable and are exempt from their own obstacle.
	void AddBrushObstacle(const unsigned char *bsp, const Header &header, int modelIndex,
		const float *offset, const float *angles, int ownerId, bool carveWorldspawn, Geometry &out)
	{
		int numModels, numFaces, numVerts, numEdges, numSurfEdges;
		const Model *models = LumpData<Model>(bsp, header, LUMP_MODELS, numModels);
		const Face *faces = LumpData<Face>(bsp, header, LUMP_FACES, numFaces);
		const float *verts = reinterpret_cast<const float *>(bsp + header.lumps[LUMP_VERTEXES].offset);
		numVerts = header.lumps[LUMP_VERTEXES].length / 12;
		const Edge *edges = LumpData<Edge>(bsp, header, LUMP_EDGES, numEdges);
		const int *surfEdges = LumpData<int>(bsp, header, LUMP_SURFEDGES, numSurfEdges);
		if (modelIndex < 0 || modelIndex >= numModels)
			return;

		const Model &model = models[modelIndex];
		std::vector<ObstaclePoint> points;
		float minZ = FLT_MAX, maxZ = -FLT_MAX;
		for (int f = model.firstFace; f < model.firstFace + model.numFaces; f++)
		{
			if (f < 0 || f >= numFaces)
				continue;
			const Face &face = faces[f];
			for (int e = 0; e < face.numEdges; e++)
			{
				const int surf = face.firstEdge + e;
				if (surf < 0 || surf >= numSurfEdges)
					break;
				const int edge = surfEdges[surf] >= 0 ? surfEdges[surf] : -surfEdges[surf];
				if (edge < 0 || edge >= numEdges)
					break;
				const int vertex = edges[edge].v[surfEdges[surf] >= 0 ? 0 : 1];
				if (vertex < 0 || vertex >= numVerts)
					break;

				const float local[3] = { verts[vertex * 3], verts[vertex * 3 + 1], verts[vertex * 3 + 2] };
				float transformed[3];
				if (angles)
					RotateGoldVector(local, angles, transformed);
				else
					memcpy(transformed, local, sizeof(transformed));
				const float x = transformed[0] + offset[0];
				const float y = transformed[1] + offset[1];
				const float z = transformed[2] + offset[2];
				ObstaclePoint point = { x, y };
				points.push_back(point);
				if (z < minZ) minZ = z;
				if (z > maxZ) maxZ = z;
			}
		}

		if (points.size() < 4 || maxZ - minZ < 1.0f)
			return;

		std::vector<ObstaclePoint> hull;
		BuildConvexHull(points, hull);
		if (hull.size() < 3)
			return;


		DirectObstacle obstacle;
		obstacle.minZ = minZ;
		obstacle.maxZ = maxZ;
		obstacle.ownerId = ownerId;
		obstacle.padding = -1.0f;
		obstacle.carvesWorldspawn = carveWorldspawn;
		obstacle.hasTopPlane = false;
		obstacle.topHeightX = obstacle.topHeightZ = obstacle.topHeightOffset = 0.0f;
		for (size_t i = 0; i < hull.size(); i++)
		{
			obstacle.footprint.push_back(hull[i].x);
			obstacle.footprint.push_back(-hull[i].y);
		}
		out.directObstacles.push_back(obstacle);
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

	// Include solid brush-model entities as BSP geometry at their map-start
	// transform, just like worldspawn. Non-solid trigger volumes are ignored.
	// func_breakable keeps its special behavior: trigger-only becomes an
	// obstacle, while damageable breakables are excluded entirely.
	void AddSolidEntities(const unsigned char *bsp, const Header &header, Geometry &out,
		bool directGeometry)
	{
		const char *p = reinterpret_cast<const char *>(bsp + header.lumps[LUMP_ENTITIES].offset);
		const char *end = p + header.lumps[LUMP_ENTITIES].length;
		int nextOwnerId = 1;
		while (p < end)
		{
			while (p < end && *p != '{')
				p++;
			if (p >= end)
				break;
			p++;

			std::string key, value, className, model;
			float origin[3] = { 0.0f, 0.0f, 0.0f };
			float angles[3] = { 0.0f, 0.0f, 0.0f };
			int spawnFlags = 0;
			int skin = 0;
			bool hasAnglesKey = false;
			while (NextQuoted(p, end, key) && NextQuoted(p, end, value))
			{
				if (key == "classname")
					className = value;
				else if (key == "model")
					model = value;
				else if (key == "origin")
#if defined(_MSC_VER)
					sscanf_s(value.c_str(), "%f %f %f", &origin[0], &origin[1], &origin[2]);
#else
					sscanf(value.c_str(), "%f %f %f", &origin[0], &origin[1], &origin[2]);
#endif
				else if (key == "angles")
				{
#if defined(_MSC_VER)
					hasAnglesKey = sscanf_s(value.c_str(), "%f %f %f",
						&angles[0], &angles[1], &angles[2]) == 3;
#else
					hasAnglesKey = sscanf(value.c_str(), "%f %f %f",
						&angles[0], &angles[1], &angles[2]) == 3;
#endif
				}
				else if (key == "angle")
				{
					// GoldSrc uses "angle" as a mover direction (for example,
					// -1 means upward for func_button), not as brush rotation.
					// Keep the legacy value for Recast below, but direct BSP
					// geometry does not apply it as a model transform.
					const float angle = static_cast<float>(atof(value.c_str()));
					if (angle == -1.0f) angles[0] = -90.0f;
					else if (angle == -2.0f) angles[0] = 90.0f;
					else angles[1] = angle;
				}
				else if (key == "skin")
					skin = atoi(value.c_str());
				else if (key == "spawnflags")
					spawnFlags = static_cast<int>(strtol(value.c_str(), 0, 10));
			}

			const bool hasBrushModel = model.size() > 1 && model[0] == '*';
			const bool isBreakable = className == "func_breakable";
			const bool triggerOnlyBreakable =
				isBreakable && spawnFlags == SF_BREAK_TRIGGER_ONLY;
			const int modelIndex = hasBrushModel ? atoi(model.c_str() + 1) : -1;
			const int ownerId = nextOwnerId++;
			const float *directBrushAngles =
				(directGeometry && hasAnglesKey && className == "func_pendulum") ? angles : 0;

			if (!hasBrushModel)
				continue;

			if (className == "func_water" || skin == CONTENTS_WATER_LEAF)
			{
				AddWaterModel(bsp, header, modelIndex, origin, true, out);
				if (skin == CONTENTS_WATER_LEAF || className == "func_water")
					continue; // Swimmable, not solid.
			}

			// func_button is a moving interaction surface, not static ground. Ignore it in
			// both generators so any worldspawn floor underneath remains walkable.
			if (className == "func_button")
				continue;

			if (directGeometry)
			{
				// Preserve the existing func_breakable contract.
				if (isBreakable)
				{
					if (triggerOnlyBreakable)
						AddBrushObstacle(bsp, header, modelIndex, origin, directBrushAngles, ownerId, true, out);
					continue; // Damageable breakables are ignored entirely.
				}

				// Trigger volumes and known non-solid brush entities are not floors.
				if (className == "worldspawn" ||
					className.compare(0, 8, "trigger_") == 0 ||
					className == "func_illusionary" ||
					className == "func_water" ||
					className == "func_ladder" ||
					className == "func_areaportal" ||
					className == "func_bomb_target" ||
					className == "func_buyzone" ||
					className == "func_escapezone" ||
					className == "func_hostage_rescue" ||
					className == "func_vip_safetyzone" ||
					className == "func_recharge" ||
					className == "func_healthcharger")
					continue;

				// Keep button ownership through polygon assembly so only button
				// decks participate in the worldspawn upper-surface overlay.
				if (className == "func_button")
					out.buttonOwners.insert(ownerId);

				// Remaining brush models (buttons, doors, platforms, trains,
				// conveyors, rotating brushes, walls and custom func_* models)
				// contribute walkable faces and block floors through their solid
				// volume. Their own faces are exempt from their obstacle.
				AddModel(bsp, header, modelIndex, origin, out, directBrushAngles, ownerId);
				if (className == "func_button")
					AddButtonBoundsFloor(bsp, header, modelIndex, origin, ownerId, out);
				AddBrushObstacle(bsp, header, modelIndex, origin, directBrushAngles,
					ownerId, className == "func_wall", out);
			}
			else
			{
				// Keep legacy Recast entity selection unchanged.
				const bool legacyBrush =
					className == "func_wall" || className == "func_wall_toggle" ||
					className == "func_button" || triggerOnlyBreakable;
				if (legacyBrush)
					AddModel(bsp, header, modelIndex, origin, out, angles, ownerId);
			}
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

	// Estimate the outward normal of a straight raster edge. One exposed
	// neighbour gives a cardinal normal; two adjacent exposed neighbours give
	// a diagonal normal for rotated edges. The tangent check rejects isolated
	// corners while retaining continuous, slightly rotated plank edges.
	bool GetStraightBoundaryNormal(const rcHeightfield &heightfield, int x, int z, int floor,
		float &normalX, float &normalZ)
	{
		const int offsets[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
		int missing = 0;
		int sumX = 0, sumZ = 0;

		for (int d = 0; d < 4; d++)
		{
			if (!HasWalkableSpanAtHeight(heightfield, x + offsets[d][0],
				z + offsets[d][1], floor))
			{
				missing++;
				sumX += offsets[d][0];
				sumZ += offsets[d][1];
			}
		}

		if (missing < 1 || missing > 2 || (sumX == 0 && sumZ == 0))
			return false;

		const float length = sqrtf(static_cast<float>(sumX * sumX + sumZ * sumZ));
		normalX = sumX / length;
		normalZ = sumZ / length;

		// A real edge continues along its tangent on both sides. This excludes
		// end-cap and outside-corner cells from generating diagonal shortcuts.
		const int tangentX = static_cast<int>(normalZ > 0.25f ? -1 : (normalZ < -0.25f ? 1 : 0));
		const int tangentZ = static_cast<int>(normalX > 0.25f ? 1 : (normalX < -0.25f ? -1 : 0));
		if ((tangentX == 0 && tangentZ == 0) ||
			!HasWalkableSpanAtHeight(heightfield, x + tangentX, z + tangentZ, floor) ||
			!HasWalkableSpanAtHeight(heightfield, x - tangentX, z - tangentZ, floor))
			return false;

		return true;
	}

	// A span is on an exposed edge when the adjacent cell has no walkable
	// floor at this height in the selected cardinal direction.
	bool IsExposedBoundary(const rcHeightfield &heightfield, int x, int z, int floor,
		int outwardX, int outwardZ)
	{
		return HasWalkableSpanAtHeight(heightfield, x, z, floor) &&
			!HasWalkableSpanAtHeight(heightfield, x + outwardX, z + outwardZ, floor);
	}

	// Stage a synthetic floor cell only when there is no walkable floor there
	// already and the full crouch-height clearance above it is unobstructed.
	bool QueueGapFillCell(const rcHeightfield &heightfield, int x, int z, int floor,
		int walkableHeight, std::vector<GapFill> &pending,
		std::unordered_set<unsigned long long> *uniqueCells = 0)
	{
		if (x < 0 || z < 0 || x >= heightfield.width || z >= heightfield.height)
			return false;

		if (HasWalkableSpanAtHeight(heightfield, x, z, floor))
			return true;

		for (const rcSpan *span = heightfield.spans[x + z * heightfield.width]; span; span = span->next)
		{
			// Do not bridge through a solid span or place floor inside a ceiling.
			// A vertical cliff face that terminates on the support plane can
			// rasterize one voxel above it. Treat that one-voxel contact as the
			// ledge boundary, not as a wall occupying the overhang cell.
			if ((int)span->smin < floor + walkableHeight && (int)span->smax > floor + 1)
				return false;
		}

		GapFill fill = { x, z, static_cast<unsigned short>(floor > 0 ? floor : 1) };
		if (uniqueCells)
		{
			const unsigned int cellIndex = static_cast<unsigned int>(x + z * heightfield.width);
			const unsigned long long key =
				(static_cast<unsigned long long>(cellIndex) << 16) | fill.floor;
			if (!uniqueCells->insert(key).second)
				return true;
		}
		pending.push_back(fill);
		return true;
	}

	// Only support narrow, continuous ledges. Long ordinary platform edges
	// are excluded by requiring a nearby opposing edge; tiny raster fragments
	// are excluded by requiring a minimum continuous edge length.
	const float MIN_SUPPORT_EDGE_LENGTH = 32.0f;
	const float MAX_NARROW_SUPPORT_WIDTH = 24.0f;

	bool HasLongExposedEdge(const rcHeightfield &heightfield, int x, int z, int floor,
		int outwardX, int outwardZ, float cellSize)
	{
		const int tangentX = -outwardZ;
		const int tangentZ = outwardX;
		int requiredCells = static_cast<int>(ceilf(MIN_SUPPORT_EDGE_LENGTH / cellSize));
		if (requiredCells < 2)
			requiredCells = 2;

		int runCells = 1;
		for (int direction = -1; direction <= 1; direction += 2)
		{
			for (int step = 1; runCells < requiredCells && step < requiredCells; step++)
			{
				const int sampleX = x + tangentX * step * direction;
				const int sampleZ = z + tangentZ * step * direction;
				if (!IsExposedBoundary(heightfield, sampleX, sampleZ, floor, outwardX, outwardZ))
					break;
				runCells++;
			}
		}
		return runCells >= requiredCells;
	}

	// Walk inward across contiguous floor cells. The opposite side must also
	// be an exposed edge at the same floor height, within the narrow-strip
	// width limit. This rejects broad platforms and unrelated nearby geometry.
	bool HasOpposingExposedEdge(const rcHeightfield &heightfield, int x, int z, int floor,
		int outwardX, int outwardZ, float cellSize)
	{
		const int maxSteps = static_cast<int>(ceilf(MAX_NARROW_SUPPORT_WIDTH / cellSize));
		for (int step = 1; step <= maxSteps; step++)
		{
			const int sampleX = x - outwardX * step;
			const int sampleZ = z - outwardZ * step;
			if (!HasWalkableSpanAtHeight(heightfield, sampleX, sampleZ, floor))
				return false;

			if (IsExposedBoundary(heightfield, sampleX, sampleZ, floor, -outwardX, -outwardZ))
				return true;
		}
		return false;
	}

	// Add a one-cell-wide ribbon outside only qualifying narrow ledges. The
	// ribbon follows each exposed side independently; opposite sides of a
	// narrow strip no longer cancel each other out.
	void ExpandWalkableSupportEdges(rcContext *context, rcHeightfield &heightfield,
		int walkableClimb, int walkableHeight, float cellSize, float overhang)
	{
		if (overhang <= 0.0f)
			return;

		const int radius = static_cast<int>(ceilf(overhang / cellSize));
		if (radius < 1)
			return;

		const int directions[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
		std::vector<GapFill> fills;
		std::unordered_set<unsigned long long> uniqueCells;
		for (int z = 0; z < heightfield.height; z++)
		{
			for (int x = 0; x < heightfield.width; x++)
			{
				for (const rcSpan *span = heightfield.spans[x + z * heightfield.width]; span; span = span->next)
				{
					if (span->area == RC_NULL_AREA)
						continue;

					const int floor = span->smax;
					for (int dir = 0; dir < 4; dir++)
					{
						const int outwardX = directions[dir][0];
						const int outwardZ = directions[dir][1];
						if (!IsExposedBoundary(heightfield, x, z, floor, outwardX, outwardZ) ||
							!HasLongExposedEdge(heightfield, x, z, floor, outwardX, outwardZ, cellSize) ||
							!HasOpposingExposedEdge(heightfield, x, z, floor, outwardX, outwardZ, cellSize))
							continue;

						// Follow the outward normal only. A single raster column is
						// added per distance step, so this remains a thin contour.
						for (int step = 1; step <= radius; step++)
						{
							const int fillX = x + outwardX * step;
							const int fillZ = z + outwardZ * step;
							QueueGapFillCell(heightfield, fillX, fillZ, floor,
								walkableHeight, fills, &uniqueCells);
						}
					}
				}
			}
		}

		// Several neighbouring edge spans may request the same extension cell.
		std::sort(fills.begin(), fills.end(), [](const GapFill &a, const GapFill &b)
		{
			if (a.z != b.z) return a.z < b.z;
			if (a.x != b.x) return a.x < b.x;
			return a.floor < b.floor;
		});
		for (size_t i = 0; i < fills.size(); i++)
		{
			const GapFill &fill = fills[i];
			const unsigned short bottom = fill.floor > 0 ? fill.floor - 1 : 0;
			rcAddSpan(context, heightfield, fill.x, fill.z, bottom, fill.floor,
				RC_WALKABLE_AREA, walkableClimb);
		}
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

	// Connect nearby, nearly level walkable supports regardless of their angle.
	// Only original filtered spans may act as endpoints, so newly added floor
	// cannot recursively grow across an opening. Connections obey the configured
	// world-distance and search-cell limits.
	void FillNarrowWalkableGaps(rcContext *context, rcHeightfield &heightfield,
		int walkableClimb, int walkableHeight, float cellSize,
		float maxGapDistance, int maxGapSearchCells)
	{
		std::vector<GapFill> fills;
		std::vector<GapFill> lineFills;
		lineFills.reserve(32);
		// Both limits are configurable: maxGapDistance controls world-space
		// reach while maxGapSearchCells bounds the CPU cost of the square search.
		float maxGapCells = maxGapDistance / cellSize;
		if (maxGapCells > static_cast<float>(maxGapSearchCells))
			maxGapCells = static_cast<float>(maxGapSearchCells);
		const float maxGapDistanceSquared = maxGapCells * maxGapCells;
		maxGapSearchCells = static_cast<int>(ceilf(maxGapCells));

		for (int z = 0; z < heightfield.height; z++)
		{
			for (int x = 0; x < heightfield.width; x++)
			{
				for (const rcSpan *left = heightfield.spans[x + z * heightfield.width]; left; left = left->next)
				{
					if (left->area == RC_NULL_AREA)
						continue;

					float leftNormalX = 0.0f, leftNormalZ = 0.0f;
					if (!GetStraightBoundaryNormal(heightfield, x, z, left->smax,
						leftNormalX, leftNormalZ))
						continue;

					// Visit each possible partner only once, using the positive
					// half-plane. All integer offsets are considered, not a small
					// hard-coded list of plank angles.
					for (int dz = 0; dz <= maxGapSearchCells; dz++)
					{
						for (int dx = -maxGapSearchCells; dx <= maxGapSearchCells; dx++)
						{
							if (dz == 0 && dx <= 0)
								continue;

							const int distanceSquared = dx * dx + dz * dz;
							if (distanceSquared <= 1 || static_cast<float>(distanceSquared) > maxGapDistanceSquared)
								continue;

							const int nx = x + dx;
							const int nz = z + dz;
							if (nx < 0 || nz < 0 || nx >= heightfield.width || nz >= heightfield.height)
								continue;

							for (const rcSpan *right = heightfield.spans[nx + nz * heightfield.width]; right; right = right->next)
							{
								if (right->area == RC_NULL_AREA || abs((int)left->smax - (int)right->smax) > 2)
									continue;

								float rightNormalX = 0.0f, rightNormalZ = 0.0f;
								if (!GetStraightBoundaryNormal(heightfield, nx, nz, right->smax,
									rightNormalX, rightNormalZ))
									continue;

								const float distance = sqrtf(static_cast<float>(distanceSquared));
								const float minFacing = 0.75f * distance;
								if (leftNormalX * dx + leftNormalZ * dz < minFacing ||
									rightNormalX * -dx + rightNormalZ * -dz < minFacing)
									continue;

								QueueGapConnection(heightfield, x, z, nx, nz, left->smax,
									right->smax, walkableHeight, fills, lineFills);
							}
						}
					}
				}
			}
		}

		// Many neighbouring support pairs describe the same seam. De-duplicate
		// exact cells before passing them to Recast's span merger.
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

	// A null-area span in a neighbouring column is a wall only when its
	// solid volume rises above this walkable floor. A lower floor below the
	// ledge does not count, so narrow platforms retain their full overhang.
	bool HasBlockingWallSpan(const rcHeightfield &solid, int x, int z,
		int floor, int walkableHeight)
	{
		if (x < 0 || z < 0 || x >= solid.width || z >= solid.height)
			return false;

		for (const rcSpan *span = solid.spans[x + z * solid.width]; span; span = span->next)
		{
			// Ignore a span that only reaches the floor plane. That is
			// typically the vertical side below an open ledge, not an obstacle
			// protruding into the hull's horizontal footprint.
			if (span->area == RC_NULL_AREA &&
				static_cast<int>(span->smax) > floor + 1 &&
				static_cast<int>(span->smin) < floor + walkableHeight)
				return true;
		}

		return false;
	}

	// Computes distance only from actual vertical blockers, not from every
	// boundary of the walkable area. Recast's normal distance field treats a
	// ledge and a wall identically; that erodes narrow walkways unnecessarily.
	void BuildWallDistanceField(const rcHeightfield &solid, const rcCompactHeightfield &compact,
		float cellHeight, std::vector<unsigned short> &distance)
	{
		const int width = compact.width;
		const int height = compact.height;
		distance.assign(compact.spanCount, 0xffff);

		// Seed spans whose side faces a solid wall intersecting the NPC's
		// vertical footprint. Distance 1 represents half a raster cell.
		for (int z = 0; z < height; z++)
		{
			for (int x = 0; x < width; x++)
			{
				const rcCompactCell &cell = compact.cells[x + z * width];
				for (int i = static_cast<int>(cell.index), last = i + static_cast<int>(cell.count); i < last; i++)
				{
					const unsigned char area = compact.areas[i];
					if (area == RC_NULL_AREA)
						continue;

					const int floor = compact.spans[i].y;
					const int bodyHeight = static_cast<int>(ceilf(
						(area == AREA_CROUCH ? CROUCH_HEIGHT : STAND_HEIGHT) / cellHeight));
					for (int dir = 0; dir < 4; dir++)
					{
						const int nx = x + rcGetDirOffsetX(dir);
						const int nz = z + rcGetDirOffsetY(dir);
						if (HasBlockingWallSpan(solid, nx, nz, floor, bodyHeight))
						{
							distance[i] = 1;
							break;
						}
					}
			}
		}
		}

		// Chamfer distance transform over walkable span connections. Keep
		// standing and crouching regions separate because their hull heights
		// differ. Cardinal steps cost 2; diagonals cost 3, matching Recast.
		for (int z = 0; z < height; z++)
		{
			for (int x = 0; x < width; x++)
			{
				const rcCompactCell &cell = compact.cells[x + z * width];
				for (int i = static_cast<int>(cell.index), last = i + static_cast<int>(cell.count); i < last; i++)
				{
					const unsigned char area = compact.areas[i];
					if (area == RC_NULL_AREA)
						continue;
					const rcCompactSpan &span = compact.spans[i];

					if (rcGetCon(span, 0) != RC_NOT_CONNECTED)
					{
						const int ax = x + rcGetDirOffsetX(0);
						const int az = z + rcGetDirOffsetY(0);
						const int ai = static_cast<int>(compact.cells[ax + az * width].index) + rcGetCon(span, 0);
						if (compact.areas[ai] == area && distance[ai] != 0xffff &&
							distance[ai] + 2 < distance[i])
							distance[i] = static_cast<unsigned short>(distance[ai] + 2);

						const rcCompactSpan &adjacent = compact.spans[ai];
						if (compact.areas[ai] == area && rcGetCon(adjacent, 3) != RC_NOT_CONNECTED)
						{
							const int bx = ax + rcGetDirOffsetX(3);
							const int bz = az + rcGetDirOffsetY(3);
							const int bi = static_cast<int>(compact.cells[bx + bz * width].index) + rcGetCon(adjacent, 3);
							if (compact.areas[bi] == area && distance[bi] != 0xffff &&
								distance[bi] + 3 < distance[i])
								distance[i] = static_cast<unsigned short>(distance[bi] + 3);
						}
					}

					if (rcGetCon(span, 3) != RC_NOT_CONNECTED)
					{
						const int ax = x + rcGetDirOffsetX(3);
						const int az = z + rcGetDirOffsetY(3);
						const int ai = static_cast<int>(compact.cells[ax + az * width].index) + rcGetCon(span, 3);
						if (compact.areas[ai] == area && distance[ai] != 0xffff &&
							distance[ai] + 2 < distance[i])
							distance[i] = static_cast<unsigned short>(distance[ai] + 2);

						const rcCompactSpan &adjacent = compact.spans[ai];
						if (compact.areas[ai] == area && rcGetCon(adjacent, 2) != RC_NOT_CONNECTED)
						{
							const int bx = ax + rcGetDirOffsetX(2);
							const int bz = az + rcGetDirOffsetY(2);
							const int bi = static_cast<int>(compact.cells[bx + bz * width].index) + rcGetCon(adjacent, 2);
							if (compact.areas[bi] == area && distance[bi] != 0xffff &&
								distance[bi] + 3 < distance[i])
								distance[i] = static_cast<unsigned short>(distance[bi] + 3);
						}
					}
				}
			}
		}

		for (int z = height - 1; z >= 0; z--)
		{
			for (int x = width - 1; x >= 0; x--)
			{
				const rcCompactCell &cell = compact.cells[x + z * width];
				for (int i = static_cast<int>(cell.index), last = i + static_cast<int>(cell.count); i < last; i++)
				{
					const unsigned char area = compact.areas[i];
					if (area == RC_NULL_AREA)
						continue;
					const rcCompactSpan &span = compact.spans[i];

					if (rcGetCon(span, 2) != RC_NOT_CONNECTED)
					{
						const int ax = x + rcGetDirOffsetX(2);
						const int az = z + rcGetDirOffsetY(2);
						const int ai = static_cast<int>(compact.cells[ax + az * width].index) + rcGetCon(span, 2);
						if (compact.areas[ai] == area && distance[ai] != 0xffff &&
							distance[ai] + 2 < distance[i])
							distance[i] = static_cast<unsigned short>(distance[ai] + 2);

						const rcCompactSpan &adjacent = compact.spans[ai];
						if (compact.areas[ai] == area && rcGetCon(adjacent, 1) != RC_NOT_CONNECTED)
						{
							const int bx = ax + rcGetDirOffsetX(1);
							const int bz = az + rcGetDirOffsetY(1);
							const int bi = static_cast<int>(compact.cells[bx + bz * width].index) + rcGetCon(adjacent, 1);
							if (compact.areas[bi] == area && distance[bi] != 0xffff &&
								distance[bi] + 3 < distance[i])
								distance[i] = static_cast<unsigned short>(distance[bi] + 3);
						}
					}

					if (rcGetCon(span, 1) != RC_NOT_CONNECTED)
					{
						const int ax = x + rcGetDirOffsetX(1);
						const int az = z + rcGetDirOffsetY(1);
						const int ai = static_cast<int>(compact.cells[ax + az * width].index) + rcGetCon(span, 1);
						if (compact.areas[ai] == area && distance[ai] != 0xffff &&
							distance[ai] + 2 < distance[i])
							distance[i] = static_cast<unsigned short>(distance[ai] + 2);

						const rcCompactSpan &adjacent = compact.spans[ai];
						if (compact.areas[ai] == area && rcGetCon(adjacent, 0) != RC_NOT_CONNECTED)
						{
							const int bx = ax + rcGetDirOffsetX(0);
							const int bz = az + rcGetDirOffsetY(0);
							const int bi = static_cast<int>(compact.cells[bx + bz * width].index) + rcGetCon(adjacent, 0);
							if (compact.areas[bi] == area && distance[bi] != 0xffff &&
								distance[bi] + 3 < distance[i])
								distance[i] = static_cast<unsigned short>(distance[bi] + 3);
						}
					}
				}
			}
		}
	}

	unsigned int BuildSettingsHash(const swnav::BuildSettings &settings)
	{
		unsigned int hash = 2166136261u;
		const float floats[] = {
			settings.standClearance, settings.crouchClearance, settings.cellSize,
			settings.cellHeight, settings.maxSlope, settings.edgeSupportOverhang,
			settings.contourMaxError, settings.contourMaxEdgeLength,
			settings.detailSampleDistance, settings.detailSampleMaxError,
			settings.gapFillMaxDistance, settings.bspVertexTolerance,
			settings.bspEdgeTolerance, settings.bspObstaclePadding,
			settings.generatorMode == 2 ? settings.bspFloatDistance : 0.0f
		};
		const int integers[] = {
			settings.generatorMode, settings.filterLedgeEdges, settings.maxGridCells,
			settings.regionMinArea, settings.regionMergeArea, settings.gapFillMaxSearchCells,
			settings.bspMergePasses, settings.bspMaxPolygonVertices
		};
		const unsigned char *floatBytes = reinterpret_cast<const unsigned char *>(floats);
		for (size_t i = 0; i < sizeof(floats); i++)
			hash = (hash ^ floatBytes[i]) * 16777619u;
		const unsigned char *integerBytes = reinterpret_cast<const unsigned char *>(integers);
		for (size_t i = 0; i < sizeof(integers); i++)
			hash = (hash ^ integerBytes[i]) * 16777619u;

		const bool legacyCrouchDefaults = settings.bspCrouchEnabled == 1 &&
			settings.bspCrouchCellSize == 16.0f && settings.bspCrouchHullRadius == 20.0f &&
			settings.bspCrouchMinClearance == 36.0f && settings.bspCrouchMaxClearance == 72.0f &&
			settings.bspCrouchMaxSamples == 150000 &&
			settings.bspCrouchMaxCandidateChecks == 2000000;
		if (!legacyCrouchDefaults)
		{
			const float crouchFloats[] = { settings.bspCrouchCellSize,
				settings.bspCrouchHullRadius, settings.bspCrouchMinClearance,
				settings.bspCrouchMaxClearance };
			const int crouchIntegers[] = { settings.bspCrouchEnabled,
				settings.bspCrouchMaxSamples, settings.bspCrouchMaxCandidateChecks };
			const unsigned char *crouchFloatBytes =
				reinterpret_cast<const unsigned char *>(crouchFloats);
			const unsigned char *crouchIntegerBytes =
				reinterpret_cast<const unsigned char *>(crouchIntegers);
			for (size_t i = 0; i < sizeof(crouchFloats); i++)
				hash = (hash ^ crouchFloatBytes[i]) * 16777619u;
			for (size_t i = 0; i < sizeof(crouchIntegers); i++)
				hash = (hash ^ crouchIntegerBytes[i]) * 16777619u;
		}
		return hash;
	}

	bool Fail(char *error, int errorSize, const char *text)
	{
		if (error != 0 && errorSize > 0)
		{
#if defined(_MSC_VER)
			strncpy_s(error, errorSize, text, _TRUNCATE);
#else
			snprintf(error, static_cast<size_t>(errorSize), "%s", text);
#endif
		}

		return false;
	}

	// Direct BSP floor geometry path. Upward-facing BSP triangles are retained
	// without refinement, then merged into convex Detour polygons. Partial shared
	// edges are conformed by inserting matching boundary vertices, with balanced
	// interior cuts only when a polygon boundary exceeds Detour's configured vertex limit.
	struct DirectVertexKey
	{
		int x, y, z;
		bool operator==(const DirectVertexKey &other) const
		{
			return x == other.x && y == other.y && z == other.z;
		}
	};

	struct DirectVertexHash
	{
		size_t operator()(const DirectVertexKey &key) const
		{
			size_t h = static_cast<size_t>(key.x) * 73856093u;
			h ^= static_cast<size_t>(key.y) * 19349663u;
			h ^= static_cast<size_t>(key.z) * 83492791u;
			return h;
		}
	};

	struct DirectEdgeKey
	{
		int ax, az, bx, bz;
		bool operator==(const DirectEdgeKey &other) const
		{
			return ax == other.ax && az == other.az && bx == other.bx && bz == other.bz;
		}
	};

	struct DirectEdgeHash
	{
		size_t operator()(const DirectEdgeKey &key) const
		{
			size_t h = static_cast<size_t>(key.ax) * 73856093u;
			h ^= static_cast<size_t>(key.az) * 19349663u;
			h ^= static_cast<size_t>(key.bx) * 83492791u;
			h ^= static_cast<size_t>(key.bz) * 2654435761u;
			return h;
		}
	};


	struct DirectTriangle
	{
		int v[3];
		float area;
		int ownerId;
	};

	struct DirectPolygon
	{
		std::vector<int> verts;
		float normal[3];
		float planeD;
		float area;
		int ownerId;
	};

	// Remove only redundant collinear boundary vertices. This preserves the
	// exact BSP outline while allowing long flat faces to fit Detour's six-vertex
	// polygon limit instead of fragmenting at every triangulation point.
	void RemoveCollinearDirectVertices(std::vector<int> &indices, const std::vector<float> &vertices)
	{
		bool changed = true;
		while (changed && indices.size() > 3)
		{
			changed = false;
			for (size_t i = 0; i < indices.size(); i++)
			{
				const float *a = &vertices[indices[(i + indices.size() - 1) % indices.size()] * 3];
				const float *b = &vertices[indices[i] * 3];
				const float *d = &vertices[indices[(i + 1) % indices.size()] * 3];
				const float abx = b[0] - a[0], abz = b[2] - a[2];
				const float bdx = d[0] - b[0], bdz = d[2] - b[2];
				const float cross = abx * bdz - abz * bdx;
				const float dot = abx * bdx + abz * bdz;
				const float scale = sqrtf((abx * abx + abz * abz) * (bdx * bdx + bdz * bdz));
				if (fabsf(cross) <= 0.001f * (scale + 1.0f) && dot >= -0.001f &&
					fabsf(a[1] - b[1]) <= 0.125f && fabsf(b[1] - d[1]) <= 0.125f)
				{
					indices.erase(indices.begin() + i);
					changed = true;
					break;
				}
			}
		}
	}

	bool IsConvexDirectBoundary(const std::vector<int> &indices, const std::vector<float> &vertices)
	{
		if (indices.size() < 3)
			return false;

		float sign = 0.0f;
		for (size_t i = 0; i < indices.size(); i++)
		{
			const float *a = &vertices[indices[i] * 3];
			const float *b = &vertices[indices[(i + 1) % indices.size()] * 3];
			const float *c = &vertices[indices[(i + 2) % indices.size()] * 3];
			const float cross = (b[0] - a[0]) * (c[2] - b[2]) -
				(b[2] - a[2]) * (c[0] - b[0]);
			if (fabsf(cross) <= 0.001f)
				continue;
			if (sign == 0.0f)
				sign = cross;
			else if (sign * cross < -0.001f)
				return false;
		}
		return sign != 0.0f;
	}

	bool IsConvexDirectPolygon(const std::vector<int> &indices, const std::vector<float> &vertices)
	{
		return indices.size() <= DT_VERTS_PER_POLYGON && IsConvexDirectBoundary(indices, vertices);
	}

	struct DirectEdgeRef
	{
		int poly;
		int edge;
		bool forward;
		float lowY, highY;
	};

	int QuantizeDirect(float value)
	{
		return static_cast<int>(floorf(value * 16.0f + 0.5f));
	}

	DirectEdgeKey MakeDirectEdgeKey(const float *a, const float *b, bool &forward)
	{
		const int ax = QuantizeDirect(a[0]), az = QuantizeDirect(a[2]);
		const int bx = QuantizeDirect(b[0]), bz = QuantizeDirect(b[2]);
		forward = ax < bx || (ax == bx && az < bz);
		DirectEdgeKey key;
		if (forward)
		{
			key.ax = ax; key.az = az; key.bx = bx; key.bz = bz;
		}
		else
		{
			key.ax = bx; key.az = bz; key.bx = ax; key.bz = az;
		}
		return key;
	}




	struct DirectLineKey
	{
		int dx, dz, offset;
		bool operator==(const DirectLineKey &other) const
		{
			return dx == other.dx && dz == other.dz && offset == other.offset;
		}
	};

	struct DirectLineHash
	{
		size_t operator()(const DirectLineKey &key) const
		{
			size_t h = static_cast<size_t>(key.dx) * 73856093u;
			h ^= static_cast<size_t>(key.dz) * 19349663u;
			h ^= static_cast<size_t>(key.offset) * 83492791u;
			return h;
		}
	};

	struct DirectDirectionKey
	{
		int dx, dz;
		bool operator==(const DirectDirectionKey &other) const
		{
			return dx == other.dx && dz == other.dz;
		}
	};

	struct DirectDirectionHash
	{
		size_t operator()(const DirectDirectionKey &key) const
		{
			size_t h = static_cast<size_t>(key.dx) * 73856093u;
			h ^= static_cast<size_t>(key.dz) * 19349663u;
			return h;
		}
	};

	struct DirectLineRef
	{
		int poly, edge;
		bool forward;
		float t0, t1;
	};

	struct DirectLineGroup
	{
		float dirX, dirZ;
		std::vector<DirectLineRef> edges;
		DirectLineGroup() : dirX(0.0f), dirZ(0.0f) {}
	};

	struct DirectSplitPoint
	{
		float t, x, z;
	};

	DirectLineKey MakeDirectLineKey(const float *a, const float *b, bool &forward,
		float &dirX, float &dirZ)
	{
		const float dx = b[0] - a[0], dz = b[2] - a[2];
		const float length = sqrtf(dx * dx + dz * dz);
		float ux = length > 0.001f ? dx / length : 0.0f;
		float uz = length > 0.001f ? dz / length : 0.0f;
		forward = ux > 0.000001f || (fabsf(ux) <= 0.000001f && uz >= 0.0f);
		if (!forward)
		{
			ux = -ux;
			uz = -uz;
		}

		// High precision keeps long BSP edges on the same line bucket without
		// accumulating a visible perpendicular drift.
		const int qx = static_cast<int>(floorf(ux * 2048.0f + 0.5f));
		const int qz = static_cast<int>(floorf(uz * 2048.0f + 0.5f));
		dirX = static_cast<float>(qx) / 2048.0f;
		dirZ = static_cast<float>(qz) / 2048.0f;
		const float quantizedLength = sqrtf(dirX * dirX + dirZ * dirZ);
		if (quantizedLength > 0.001f)
		{
			dirX /= quantizedLength;
			dirZ /= quantizedLength;
		}

		DirectLineKey key;
		key.dx = qx;
		key.dz = qz;
		key.offset = static_cast<int>(floorf((-dirZ * a[0] + dirX * a[2]) * 8.0f + 0.5f));
		return key;
	}

	float DirectLineParameter(const float *point, float dirX, float dirZ)
	{
		return point[0] * dirX + point[2] * dirZ;
	}

	float DirectLineOffset(const float *point, float dirX, float dirZ);

	bool DirectLineKeyLess(const DirectLineKey &a, const DirectLineKey &b)
	{
		if (a.dx != b.dx) return a.dx < b.dx;
		if (a.dz != b.dz) return a.dz < b.dz;
		return a.offset < b.offset;
	}

	typedef std::unordered_map<DirectDirectionKey, std::vector<int>, DirectDirectionHash>
		DirectLineOffsetIndex;

	void BuildDirectLineOffsetIndex(
		const std::unordered_map<DirectLineKey, DirectLineGroup, DirectLineHash> &groups,
		DirectLineOffsetIndex &index)
	{
		index.clear();
		for (std::unordered_map<DirectLineKey, DirectLineGroup, DirectLineHash>::const_iterator
			it = groups.begin(); it != groups.end(); ++it)
		{
			DirectDirectionKey direction = { it->first.dx, it->first.dz };
			index[direction].push_back(it->first.offset);
		}

		for (DirectLineOffsetIndex::iterator it = index.begin(); it != index.end(); ++it)
		{
			std::vector<int> &offsets = it->second;
			std::sort(offsets.begin(), offsets.end());
			offsets.erase(std::unique(offsets.begin(), offsets.end()), offsets.end());
		}
	}

	void DirectLineDirectionFromKey(int qx, int qz, float &dirX, float &dirZ)
	{
		dirX = static_cast<float>(qx) / 2048.0f;
		dirZ = static_cast<float>(qz) / 2048.0f;
		const float length = sqrtf(dirX * dirX + dirZ * dirZ);
		if (length > 0.001f)
		{
			dirX /= length;
			dirZ /= length;
		}
	}

	void DirectOffsetBucketRange(const float *a, const float *b,
		float dirX, float dirZ, float tolerance, int &minimum, int &maximum)
	{
		const float offsetA = DirectLineOffset(a, dirX, dirZ);
		const float offsetB = DirectLineOffset(b, dirX, dirZ);
		const float low = fminf(offsetA, offsetB) - tolerance;
		const float high = fmaxf(offsetA, offsetB) + tolerance;
		// DirectLineKey rounds offsets to the nearest 1/8 unit. Include the
		// half-bin quantization error at both ends of the search interval.
		minimum = static_cast<int>(ceilf(low * 8.0f - 0.5f));
		maximum = static_cast<int>(floorf(high * 8.0f + 0.5f));
	}

	void DirectEdgePointAtDirection(const DirectLineRef &edge, float parameter,
		float dirX, float dirZ, const std::vector<DirectPolygon> &polygons,
		const std::vector<float> &vertices, float *point)
	{
		const std::vector<int> &indices = polygons[edge.poly].verts;
		const float *a = &vertices[indices[edge.edge] * 3];
		const float *b = &vertices[indices[(edge.edge + 1) % indices.size()] * 3];
		const float t0 = DirectLineParameter(a, dirX, dirZ);
		const float t1 = DirectLineParameter(b, dirX, dirZ);
		const float fraction = (parameter - t0) / (t1 - t0);
		for (int axis = 0; axis < 3; axis++)
			point[axis] = a[axis] + (b[axis] - a[axis]) * fraction;
	}

	float DirectEdgeDirectionDot(const float *a, const float *b,
		const float *c, const float *d)
	{
		const float abx = b[0] - a[0], abz = b[2] - a[2];
		const float cdx = d[0] - c[0], cdz = d[2] - c[2];
		const float abLength = sqrtf(abx * abx + abz * abz);
		const float cdLength = sqrtf(cdx * cdx + cdz * cdz);
		if (abLength <= 0.001f || cdLength <= 0.001f)
			return 1.0f;
		return (abx * cdx + abz * cdz) / (abLength * cdLength);
	}

	float DirectLineOffset(const float *point, float dirX, float dirZ)
	{
		return -dirZ * point[0] + dirX * point[2];
	}

	void DirectEdgePointAt(const DirectLineRef &edge, float parameter,
		const std::vector<DirectPolygon> &polygons, const std::vector<float> &vertices,
		float *point)
	{
		const std::vector<int> &indices = polygons[edge.poly].verts;
		const float *a = &vertices[indices[edge.edge] * 3];
		const float *b = &vertices[indices[(edge.edge + 1) % indices.size()] * 3];
		const float fraction = (parameter - edge.t0) / (edge.t1 - edge.t0);
		for (int axis = 0; axis < 3; axis++)
			point[axis] = a[axis] + (b[axis] - a[axis]) * fraction;
	}

	void AddDirectSplitPoint(std::vector<DirectSplitPoint> &points, float parameter,
		const float *position, float tolerance)
	{
		for (size_t i = 0; i < points.size(); i++)
		{
			if (fabsf(points[i].t - parameter) <= tolerance)
				return;
		}
		DirectSplitPoint point;
		point.t = parameter;
		point.x = position[0];
		point.z = position[2];
		points.push_back(point);
	}

	float DirectPolygonArea(const std::vector<int> &indices, const std::vector<float> &vertices)
	{
		if (indices.size() < 3)
			return 0.0f;
		const float *origin = &vertices[indices[0] * 3];
		float area = 0.0f;
		for (size_t i = 1; i + 1 < indices.size(); i++)
		{
			const float *b = &vertices[indices[i] * 3];
			const float *c = &vertices[indices[i + 1] * 3];
			const float ab[3] = { b[0] - origin[0], b[1] - origin[1], b[2] - origin[2] };
			const float ac[3] = { c[0] - origin[0], c[1] - origin[1], c[2] - origin[2] };
			const float cross[3] = {
				ab[1] * ac[2] - ab[2] * ac[1],
				ab[2] * ac[0] - ab[0] * ac[2],
				ab[0] * ac[1] - ab[1] * ac[0]
			};
			area += 0.5f * sqrtf(cross[0] * cross[0] +
				cross[1] * cross[1] + cross[2] * cross[2]);
		}
		return area;
	}


	bool AppendConformingPolygonPieces(const DirectPolygon &source,
		const std::vector<int> &boundary, const std::vector<float> &vertices,
		std::vector<DirectPolygon> &output);
	bool AppendConformingPolygonTriangles(const DirectPolygon &source,
		const std::vector<int> &boundary, const std::vector<float> &vertices,
		std::vector<DirectPolygon> &output);

	struct DirectFootprintPoint
	{
		float x, z;
	};

	struct DirectFootprintBounds
	{
		float minX, minZ, maxX, maxZ;
	};

	struct DirectCutLine
	{
		float a, b, c;
	};

	float DirectFootprintSignedArea(const std::vector<DirectFootprintPoint> &polygon)
	{
		double area = 0.0;
		for (size_t i = 0; i < polygon.size(); i++)
		{
			const DirectFootprintPoint &a = polygon[i];
			const DirectFootprintPoint &b = polygon[(i + 1) % polygon.size()];
			area += static_cast<double>(a.x) * b.z -
				static_cast<double>(b.x) * a.z;
		}
		return static_cast<float>(area * 0.5);
	}

	void AppendDirectFootprintPoint(std::vector<DirectFootprintPoint> &polygon,
		const DirectFootprintPoint &point)
	{
		if (!polygon.empty())
		{
			const DirectFootprintPoint &last = polygon.back();
			const float dx = last.x - point.x, dz = last.z - point.z;
			if (dx * dx + dz * dz <= 0.00000001f)
				return;
		}
		polygon.push_back(point);
	}

	void CleanDirectFootprint(std::vector<DirectFootprintPoint> &polygon)
	{
		if (polygon.size() > 1)
		{
			const DirectFootprintPoint &first = polygon.front();
			const DirectFootprintPoint &last = polygon.back();
			const float dx = first.x - last.x, dz = first.z - last.z;
			if (dx * dx + dz * dz <= 0.00000001f)
				polygon.pop_back();
		}
		bool changed = true;
		while (changed && polygon.size() > 3)
		{
			changed = false;
			for (size_t i = 0; i < polygon.size(); i++)
			{
				const DirectFootprintPoint &a = polygon[(i + polygon.size() - 1) % polygon.size()];
				const DirectFootprintPoint &b = polygon[i];
				const DirectFootprintPoint &c = polygon[(i + 1) % polygon.size()];
				const float abx = b.x - a.x, abz = b.z - a.z;
				const float bcx = c.x - b.x, bcz = c.z - b.z;
				const float cross = abx * bcz - abz * bcx;
				const float scale = sqrtf((abx * abx + abz * abz) * (bcx * bcx + bcz * bcz));
				if (fabsf(cross) <= 0.00001f * (scale + 1.0f) &&
					abx * bcx + abz * bcz >= -0.0001f)
				{
					polygon.erase(polygon.begin() + i);
					changed = true;
					break;
				}
			}
		}
		if (polygon.size() < 3 || fabsf(DirectFootprintSignedArea(polygon)) <= 0.001f)
			polygon.clear();
	}

	float DirectCutDistance(const DirectCutLine &line, const DirectFootprintPoint &point)
	{
		return line.a * point.x + line.b * point.z + line.c;
	}

	void ClipDirectFootprintLine(const std::vector<DirectFootprintPoint> &source,
		const DirectCutLine &line, bool keepPositive,
		std::vector<DirectFootprintPoint> &output)
	{
		output.clear();
		if (source.size() < 3)
			return;
		for (size_t i = 0; i < source.size(); i++)
		{
			const DirectFootprintPoint &a = source[(i + source.size() - 1) % source.size()];
			const DirectFootprintPoint &b = source[i];
			const float da = DirectCutDistance(line, a);
			const float db = DirectCutDistance(line, b);
			const bool insideA = keepPositive ? da >= -0.0001f : da <= 0.0001f;
			const bool insideB = keepPositive ? db >= -0.0001f : db <= 0.0001f;
			if (insideA != insideB)
			{
				const float denominator = da - db;
				if (fabsf(denominator) > 0.000001f)
				{
					const float fraction = da / denominator;
					DirectFootprintPoint intersection = {
						a.x + (b.x - a.x) * fraction,
						a.z + (b.z - a.z) * fraction
					};
					AppendDirectFootprintPoint(output, intersection);
				}
			}
			if (insideB)
				AppendDirectFootprintPoint(output, b);
		}
		CleanDirectFootprint(output);
	}

	bool AddDirectCutLine(std::vector<DirectCutLine> &lines, float a, float b, float c)
	{
		const float length = sqrtf(a * a + b * b);
		if (length <= 0.000001f)
			return false;
		a /= length;
		b /= length;
		c /= length;
		if (a < -0.000001f || (fabsf(a) <= 0.000001f && b < 0.0f))
		{
			a = -a;
			b = -b;
			c = -c;
		}
		for (size_t i = 0; i < lines.size(); i++)
		{
			if (fabsf(lines[i].a - a) <= 0.00001f &&
				fabsf(lines[i].b - b) <= 0.00001f &&
				fabsf(lines[i].c - c) <= 0.001f)
				return true;
		}
		lines.push_back(DirectCutLine{ a, b, c });
		return true;
	}

	void AddDirectFootprintEdgeLine(std::vector<DirectCutLine> &lines,
		const DirectFootprintPoint &a, const DirectFootprintPoint &b)
	{
		const float dx = b.x - a.x, dz = b.z - a.z;
		AddDirectCutLine(lines, -dz, dx, dz * a.x - dx * a.z);
	}

	void GetDirectFootprintBounds(const std::vector<DirectFootprintPoint> &polygon,
		DirectFootprintBounds &bounds)
	{
		bounds.minX = bounds.maxX = polygon[0].x;
		bounds.minZ = bounds.maxZ = polygon[0].z;
		for (size_t i = 1; i < polygon.size(); i++)
		{
			bounds.minX = fminf(bounds.minX, polygon[i].x);
			bounds.maxX = fmaxf(bounds.maxX, polygon[i].x);
			bounds.minZ = fminf(bounds.minZ, polygon[i].z);
			bounds.maxZ = fmaxf(bounds.maxZ, polygon[i].z);
		}
	}

	void GetDirectPolygonFootprint(const DirectPolygon &polygon,
		const std::vector<float> &vertices, std::vector<DirectFootprintPoint> &footprint)
	{
		footprint.clear();
		footprint.reserve(polygon.verts.size());
		for (size_t i = 0; i < polygon.verts.size(); i++)
		{
			const float *point = &vertices[polygon.verts[i] * 3];
			footprint.push_back(DirectFootprintPoint{ point[0], point[2] });
		}
	}

	bool IntersectDirectFootprints(const std::vector<DirectFootprintPoint> &source,
		const std::vector<DirectFootprintPoint> &clipper,
		std::vector<DirectFootprintPoint> &intersection)
	{
		intersection = source;
		const float orientation = DirectFootprintSignedArea(clipper) >= 0.0f ? 1.0f : -1.0f;
		for (size_t edge = 0; edge < clipper.size() && !intersection.empty(); edge++)
		{
			const DirectFootprintPoint &a = clipper[edge];
			const DirectFootprintPoint &b = clipper[(edge + 1) % clipper.size()];
			const float dx = b.x - a.x, dz = b.z - a.z;
			DirectCutLine line = { -dz * orientation, dx * orientation,
				(dz * a.x - dx * a.z) * orientation };
			std::vector<DirectFootprintPoint> clipped;
			ClipDirectFootprintLine(intersection, line, true, clipped);
			intersection.swap(clipped);
		}
		return intersection.size() >= 3 &&
			fabsf(DirectFootprintSignedArea(intersection)) > 0.001f;
	}

	bool PointInsideDirectFootprint(const DirectFootprintPoint &point,
		const std::vector<DirectFootprintPoint> &polygon)
	{
		if (polygon.size() < 3)
			return false;
		const float orientation = DirectFootprintSignedArea(polygon) >= 0.0f ? 1.0f : -1.0f;
		for (size_t edge = 0; edge < polygon.size(); edge++)
		{
			const DirectFootprintPoint &a = polygon[edge];
			const DirectFootprintPoint &b = polygon[(edge + 1) % polygon.size()];
			const float cross = (b.x - a.x) * (point.z - a.z) -
				(b.z - a.z) * (point.x - a.x);
			if (cross * orientation < -0.005f)
				return false;
		}
		return true;
	}

	float DirectPolygonHeightAt(const DirectPolygon &polygon, float x, float z)
	{
		if (fabsf(polygon.normal[1]) <= 0.00001f)
			return -FLT_MAX;
		return (polygon.planeD - polygon.normal[0] * x -
			polygon.normal[2] * z) / polygon.normal[1];
	}

	bool ApplyButtonSurfaceBoolean(std::vector<DirectPolygon> &polygons,
		std::vector<float> &vertices, const Geometry &geometry,
		float vertexTolerance, char *error, int errorSize)
	{
		if (geometry.buttonOwners.empty() || polygons.empty())
			return true;

		// Overlay cuts can create narrow cells that are much smaller than the
		// source BSP weld tolerance. Keep those distinct here; the later edge
		// conformance pass is responsible for stitching near-coincident seams.
		const float overlayVertexTolerance = fminf(vertexTolerance, 0.005f);
		std::unordered_map<DirectVertexKey, int, DirectVertexHash> overlayVertexLookup;
		overlayVertexLookup.reserve(vertices.size() / 3 + 64);
		for (size_t vertex = 0; vertex < vertices.size() / 3; vertex++)
		{
			const float *position = &vertices[vertex * 3];
			const DirectVertexKey key = {
				static_cast<int>(floorf(position[0] / overlayVertexTolerance + 0.5f)),
				static_cast<int>(floorf(position[1] / overlayVertexTolerance + 0.5f)),
				static_cast<int>(floorf(position[2] / overlayVertexTolerance + 0.5f))
			};
			overlayVertexLookup.insert(std::make_pair(key, static_cast<int>(vertex)));
		}

		std::unordered_map<int, float> buttonBottoms;
		for (size_t obstacle = 0; obstacle < geometry.directObstacles.size(); obstacle++)
		{
			const DirectObstacle &bounds = geometry.directObstacles[obstacle];
			if (geometry.buttonOwners.find(bounds.ownerId) != geometry.buttonOwners.end())
				buttonBottoms[bounds.ownerId] = bounds.minZ - 0.5f;
		}
		if (buttonBottoms.empty())
			return true;

		const size_t polygonCount = polygons.size();
		std::vector<std::vector<DirectFootprintPoint> > footprints(polygonCount);
		std::vector<DirectFootprintBounds> bounds(polygonCount);
		std::vector<int> buttons, worldspawn;
		for (size_t poly = 0; poly < polygonCount; poly++)
		{
			const DirectPolygon &source = polygons[poly];
			if (source.verts.size() < 3)
				continue;
			const bool isButton =
				geometry.buttonOwners.find(source.ownerId) != geometry.buttonOwners.end();
			if (!isButton && source.ownerId != 0)
				continue;
			if (isButton && buttonBottoms.find(source.ownerId) == buttonBottoms.end())
				continue;
			GetDirectPolygonFootprint(source, vertices, footprints[poly]);
			if (footprints[poly].size() < 3)
				continue;
			GetDirectFootprintBounds(footprints[poly], bounds[poly]);
			if (isButton)
				buttons.push_back(static_cast<int>(poly));
			else
				worldspawn.push_back(static_cast<int>(poly));
		}
		if (buttons.empty() || worldspawn.empty())
			return true;

		// Build the complete overlap graph first. Both sides of every pair are
		// subdivided from the same projected footprint and equality constraint;
		// no pair is allowed to mutate the vertex layout of its neighbour later.
		std::vector<std::vector<int> > competitors(polygonCount);
		for (size_t b = 0; b < buttons.size(); b++)
		{
			const int buttonIndex = buttons[b];
			for (size_t w = 0; w < worldspawn.size(); w++)
			{
				const int worldIndex = worldspawn[w];
				const DirectFootprintBounds &buttonBounds = bounds[buttonIndex];
				const DirectFootprintBounds &worldBounds = bounds[worldIndex];
				if (buttonBounds.maxX <= worldBounds.minX + 0.001f ||
					worldBounds.maxX <= buttonBounds.minX + 0.001f ||
					buttonBounds.maxZ <= worldBounds.minZ + 0.001f ||
					worldBounds.maxZ <= buttonBounds.minZ + 0.001f)
					continue;
				std::vector<DirectFootprintPoint> overlap;
				if (!IntersectDirectFootprints(footprints[buttonIndex],
					footprints[worldIndex], overlap))
					continue;

				// Only combine geometry which reaches into the brush volume or
				// crosses the button deck. A parallel floor below the base or an
				// independent upper storey must remain a separate layer.
				const float buttonBottom = buttonBottoms[polygons[buttonIndex].ownerId];
				float minimumWorldMinusTop = FLT_MAX;
				float maximumWorldAboveBase = -FLT_MAX;
				for (size_t point = 0; point < overlap.size(); point++)
				{
					const float worldHeight = DirectPolygonHeightAt(
						polygons[worldIndex], overlap[point].x, overlap[point].z);
					const float buttonHeight = DirectPolygonHeightAt(
						polygons[buttonIndex], overlap[point].x, overlap[point].z);
					minimumWorldMinusTop = fminf(minimumWorldMinusTop,
						worldHeight - buttonHeight);
					maximumWorldAboveBase = fmaxf(maximumWorldAboveBase,
						worldHeight - buttonBottom);
				}
				if (minimumWorldMinusTop > 0.001f ||
					maximumWorldAboveBase < -0.001f)
					continue;

				competitors[buttonIndex].push_back(worldIndex);
				competitors[worldIndex].push_back(buttonIndex);
			}
		}

		bool hasOverlap = false;
		for (size_t poly = 0; poly < competitors.size(); poly++)
			hasOverlap = hasOverlap || !competitors[poly].empty();
		if (!hasOverlap)
			return true;

		std::vector<DirectPolygon> result;
		result.reserve(polygons.size() * 2);
		const size_t MAX_CUT_LINES_PER_POLYGON = 256;
		const size_t MAX_CELLS_PER_POLYGON = 4096;
		const size_t MAX_BOOLEAN_POLYGONS = 60000;

		for (size_t poly = 0; poly < polygonCount; poly++)
		{
			const DirectPolygon &source = polygons[poly];
			if (competitors[poly].empty())
			{
				result.push_back(source);
				continue;
			}
			const bool sourceIsButton =
				geometry.buttonOwners.find(source.ownerId) != geometry.buttonOwners.end();
			std::vector<DirectCutLine> cuts;
			for (size_t candidate = 0; candidate < competitors[poly].size(); candidate++)
			{
				const DirectPolygon &other = polygons[competitors[poly][candidate]];
				std::vector<DirectFootprintPoint> overlap;
				if (!IntersectDirectFootprints(footprints[poly],
					footprints[competitors[poly][candidate]], overlap))
					continue;

				// Opposing footprint boundaries partition the source into cells
				// that are either wholly inside or wholly outside that brush face.
				const std::vector<DirectFootprintPoint> &otherFootprint =
					footprints[competitors[poly][candidate]];
				for (size_t edge = 0; edge < otherFootprint.size(); edge++)
					AddDirectFootprintEdgeLine(cuts, otherFootprint[edge],
						otherFootprint[(edge + 1) % otherFootprint.size()]);

				// The intersection of two planar height fields is a line in XZ.
				// Split there so every resulting cell has an unambiguous upper face.
				const float equalA = -source.normal[0] / source.normal[1] +
					other.normal[0] / other.normal[1];
				const float equalB = -source.normal[2] / source.normal[1] +
					other.normal[2] / other.normal[1];
				const float equalC = source.planeD / source.normal[1] -
					other.planeD / other.normal[1];
				AddDirectCutLine(cuts, equalA, equalB, equalC);

				// A world floor below the button's base is a separate lower
				// storey, not part of the buried ramp volume. Its own base-height
				// contour must be a cut too, otherwise classification can differ
				// inside one output polygon.
				if (!sourceIsButton)
				{
					std::unordered_map<int, float>::const_iterator bottom =
						buttonBottoms.find(other.ownerId);
					if (bottom != buttonBottoms.end())
					{
						const float baseA = -source.normal[0] / source.normal[1];
						const float baseB = -source.normal[2] / source.normal[1];
						const float baseC = source.planeD / source.normal[1] - bottom->second;
						AddDirectCutLine(cuts, baseA, baseB, baseC);
					}
				}
			}
			if (cuts.size() > MAX_CUT_LINES_PER_POLYGON)
				return Fail(error, errorSize, "direct generator: button surface overlay exceeds the per-polygon cut-line limit");
			if (cuts.empty())
			{
				result.push_back(source);
				continue;
			}

			std::vector<std::vector<DirectFootprintPoint> > cells(1);
			cells[0] = footprints[poly];
			for (size_t cut = 0; cut < cuts.size(); cut++)
			{
				std::vector<std::vector<DirectFootprintPoint> > subdivided;
				subdivided.reserve(cells.size() + 2);
				for (size_t cell = 0; cell < cells.size(); cell++)
				{
					float minimum = FLT_MAX, maximum = -FLT_MAX;
					for (size_t point = 0; point < cells[cell].size(); point++)
					{
						const float distance = DirectCutDistance(cuts[cut], cells[cell][point]);
						minimum = fminf(minimum, distance);
						maximum = fmaxf(maximum, distance);
					}
					if (minimum < -0.001f && maximum > 0.001f)
					{
						std::vector<DirectFootprintPoint> positive, negative;
						ClipDirectFootprintLine(cells[cell], cuts[cut], true, positive);
						ClipDirectFootprintLine(cells[cell], cuts[cut], false, negative);
						if (!positive.empty())
							subdivided.push_back(positive);
						if (!negative.empty())
							subdivided.push_back(negative);
					}
					else
						subdivided.push_back(cells[cell]);
				}
				cells.swap(subdivided);
				if (cells.size() > MAX_CELLS_PER_POLYGON)
					return Fail(error, errorSize, "direct generator: button surface overlay exceeds the per-polygon subdivision limit");
			}

			for (size_t cell = 0; cell < cells.size(); cell++)
			{
				const std::vector<DirectFootprintPoint> &footprint = cells[cell];
				if (footprint.size() < 3)
					continue;
				DirectFootprintPoint sample = { 0.0f, 0.0f };
				for (size_t point = 0; point < footprint.size(); point++)
				{
					sample.x += footprint[point].x;
					sample.z += footprint[point].z;
				}
				sample.x /= static_cast<float>(footprint.size());
				sample.z /= static_cast<float>(footprint.size());
				const float sourceHeight = DirectPolygonHeightAt(source, sample.x, sample.z);
				bool hidden = false;
				for (size_t candidate = 0; candidate < competitors[poly].size(); candidate++)
				{
					const int otherIndex = competitors[poly][candidate];
					const DirectPolygon &other = polygons[otherIndex];
					if (!PointInsideDirectFootprint(sample, footprints[otherIndex]))
						continue;
					const float otherHeight = DirectPolygonHeightAt(other, sample.x, sample.z);
					if (sourceIsButton)
					{
						// A worldspawn face above the button owns this part of the
						// upper envelope. Equal-height ties stay with the button.
						if (otherHeight > sourceHeight + 0.001f)
						{
							hidden = true;
							break;
						}
					}
					else
					{
						std::unordered_map<int, float>::const_iterator bottom =
							buttonBottoms.find(other.ownerId);
						if (bottom != buttonBottoms.end() &&
							sourceHeight >= bottom->second - 0.001f &&
							otherHeight >= sourceHeight - 0.001f)
						{
							// The button wins at equal height; geometry below the
							// brush base remains untouched as a lower storey.
							hidden = true;
							break;
						}
					}
				}
				if (hidden)
					continue;

				std::vector<int> boundary;
				boundary.reserve(footprint.size());
				for (size_t point = 0; point < footprint.size(); point++)
				{
					const float position[3] = {
						footprint[point].x,
						DirectPolygonHeightAt(source, footprint[point].x, footprint[point].z),
						footprint[point].z
					};
					const DirectVertexKey key = {
						static_cast<int>(floorf(position[0] / overlayVertexTolerance + 0.5f)),
						static_cast<int>(floorf(position[1] / overlayVertexTolerance + 0.5f)),
						static_cast<int>(floorf(position[2] / overlayVertexTolerance + 0.5f))
					};
					std::unordered_map<DirectVertexKey, int, DirectVertexHash>::iterator found =
						overlayVertexLookup.find(key);
					int index = -1;
					if (found != overlayVertexLookup.end())
						index = found->second;
					else
					{
						index = static_cast<int>(vertices.size() / 3);
						overlayVertexLookup.insert(std::make_pair(key, index));
						vertices.insert(vertices.end(), position, position + 3);
					}
					if (boundary.empty() || boundary.back() != index)
						boundary.push_back(index);
				}
				if (boundary.size() > 1 && boundary.front() == boundary.back())
					boundary.pop_back();
				RemoveCollinearDirectVertices(boundary, vertices);
				if (boundary.size() < 3)
					continue;

				DirectPolygon fragment = source;
				if (!AppendConformingPolygonPieces(fragment, boundary, vertices, result))
				{
					char fragmentError[192];
					snprintf(fragmentError, sizeof(fragmentError),
						"direct generator: button surface overlay could not triangulate fragment (owner %d, cell %d, vertices %d, output %d)",
						source.ownerId, static_cast<int>(cell),
						static_cast<int>(boundary.size()), static_cast<int>(result.size()));
					return Fail(error, errorSize, fragmentError);
				}
				if (result.size() > MAX_BOOLEAN_POLYGONS)
					return Fail(error, errorSize, "direct generator: button surface overlay exceeds Detour's polygon limit");
			}
		}

		if (result.empty())
			return Fail(error, errorSize, "direct generator: button surface overlay removed all walkable polygons");
		polygons.swap(result);
		return true;
	}


	void MergeButtonOverlayFragments(std::vector<DirectPolygon> &polygons,
		const std::vector<float> &vertices, int mergePasses, int maximumVertices)
	{
		if (mergePasses < 1)
			return;
		if (maximumVertices < 3)
			maximumVertices = 3;
		if (maximumVertices > DT_VERTS_PER_POLYGON)
			maximumVertices = DT_VERTS_PER_POLYGON;

		for (int pass = 0; pass < mergePasses; pass++)
		{
			std::unordered_map<DirectEdgeKey, std::vector<DirectEdgeRef>, DirectEdgeHash> edges;
			edges.reserve(polygons.size() * 2);
			for (size_t poly = 0; poly < polygons.size(); poly++)
			{
				for (size_t edge = 0; edge < polygons[poly].verts.size(); edge++)
				{
					const float *a = &vertices[polygons[poly].verts[edge] * 3];
					const float *b = &vertices[polygons[poly].verts[
						(edge + 1) % polygons[poly].verts.size()] * 3];
					bool forward = false;
					const DirectEdgeKey key = MakeDirectEdgeKey(a, b, forward);
					if (key.ax == key.bx && key.az == key.bz)
						continue;
					DirectEdgeRef ref;
					ref.poly = static_cast<int>(poly);
					ref.edge = static_cast<int>(edge);
					ref.forward = forward;
					ref.lowY = forward ? a[1] : b[1];
					ref.highY = forward ? b[1] : a[1];
					edges[key].push_back(ref);
				}
			}

			std::vector<unsigned char> consumed(polygons.size(), 0);
			std::vector<DirectPolygon> merged;
			merged.reserve(polygons.size());
			int mergedCount = 0;
			for (size_t poly = 0; poly < polygons.size(); poly++)
			{
				if (consumed[poly])
					continue;
				bool joined = false;
				for (size_t edge = 0; edge < polygons[poly].verts.size() && !joined; edge++)
				{
					const float *a = &vertices[polygons[poly].verts[edge] * 3];
					const float *b = &vertices[polygons[poly].verts[
						(edge + 1) % polygons[poly].verts.size()] * 3];
					bool forward = false;
					const DirectEdgeKey key = MakeDirectEdgeKey(a, b, forward);
					std::unordered_map<DirectEdgeKey, std::vector<DirectEdgeRef>, DirectEdgeHash>::const_iterator
						group = edges.find(key);
					if (group == edges.end())
						continue;

					for (size_t candidate = 0; candidate < group->second.size(); candidate++)
					{
						const DirectEdgeRef &otherRef = group->second[candidate];
						if (otherRef.poly <= static_cast<int>(poly) ||
							consumed[otherRef.poly] || otherRef.forward == forward)
							continue;
						const DirectPolygon &left = polygons[poly];
						const DirectPolygon &right = polygons[otherRef.poly];
						if (left.ownerId != right.ownerId)
							continue;
						const float normalDot = left.normal[0] * right.normal[0] +
							left.normal[1] * right.normal[1] +
							left.normal[2] * right.normal[2];
						if (normalDot < 0.99999f ||
							fabsf(left.planeD - right.planeD) > 0.125f ||
							fabsf(otherRef.lowY - (forward ? a[1] : b[1])) > 0.125f ||
							fabsf(otherRef.highY - (forward ? b[1] : a[1])) > 0.125f)
							continue;

						std::vector<int> boundary;
						boundary.reserve(left.verts.size() + right.verts.size() - 2);
						for (size_t step = 1; step <= left.verts.size(); step++)
							boundary.push_back(left.verts[(edge + step) % left.verts.size()]);
						for (size_t step = 1; step + 1 < right.verts.size(); step++)
							boundary.push_back(right.verts[
								(otherRef.edge + step + 1) % right.verts.size()]);
						RemoveCollinearDirectVertices(boundary, vertices);
						if (boundary.size() > static_cast<size_t>(maximumVertices) ||
							!IsConvexDirectPolygon(boundary, vertices))
							continue;

						DirectPolygon combined;
						combined.verts.swap(boundary);
						memcpy(combined.normal, left.normal, sizeof(combined.normal));
						combined.planeD = left.planeD;
						combined.area = left.area + right.area;
						combined.ownerId = left.ownerId;
						merged.push_back(combined);
						consumed[poly] = 1;
						consumed[otherRef.poly] = 1;
						mergedCount++;
						joined = true;
						break;
					}
				}
				if (!joined && !consumed[poly])
				{
					merged.push_back(polygons[poly]);
					consumed[poly] = 1;
				}
			}
			polygons.swap(merged);
			if (mergedCount == 0)
				break;
		}
	}

	float DirectCrossXZ(const float *a, const float *b, const float *point)
	{
		return (b[0] - a[0]) * (point[2] - a[2]) -
			(b[2] - a[2]) * (point[0] - a[0]);
	}

	bool PointInsideDirectTriangleXZ(const float *point, const float *a,
		const float *b, const float *c, float orientation)
	{
		const float ab = DirectCrossXZ(a, b, point);
		const float bc = DirectCrossXZ(b, c, point);
		const float ca = DirectCrossXZ(c, a, point);
		const float epsilon = 0.001f;
		if (orientation > 0.0f)
			return ab >= -epsilon && bc >= -epsilon && ca >= -epsilon;
		return ab <= epsilon && bc <= epsilon && ca <= epsilon;
	}

	// A near-coincident BSP edge can nudge inserted T-junction vertices just
	// off the original line. If that makes the outline slightly concave, use
	// ear clipping so every original boundary segment is still represented by
	// a convex triangle instead of rejecting the whole map.
	bool AppendConformingPolygonTriangles(const DirectPolygon &source,
		const std::vector<int> &boundary, const std::vector<float> &vertices,
		std::vector<DirectPolygon> &output)
	{
		if (boundary.size() < 3)
			return false;

		double signedArea = 0.0;
		for (size_t i = 0; i < boundary.size(); i++)
		{
			const float *a = &vertices[boundary[i] * 3];
			const float *b = &vertices[boundary[(i + 1) % boundary.size()] * 3];
			signedArea += static_cast<double>(a[0]) * b[2] -
				static_cast<double>(b[0]) * a[2];
		}
		if (fabs(signedArea) <= 0.002)
			return false;
		const float orientation = signedArea > 0.0 ? 1.0f : -1.0f;

		std::vector<int> remaining(boundary);
		std::vector<DirectPolygon> pieces;
		pieces.reserve(boundary.size() - 2);
		while (remaining.size() > 3)
		{
			bool clipped = false;
			for (size_t i = 0; i < remaining.size(); i++)
			{
				const size_t previous = (i + remaining.size() - 1) % remaining.size();
				const size_t next = (i + 1) % remaining.size();
				const int aIndex = remaining[previous];
				const int bIndex = remaining[i];
				const int cIndex = remaining[next];
				const float *a = &vertices[aIndex * 3];
				const float *b = &vertices[bIndex * 3];
				const float *c = &vertices[cIndex * 3];
				if (orientation * DirectCrossXZ(a, b, c) <= 0.001f)
					continue;

				bool containsVertex = false;
				for (size_t test = 0; test < remaining.size(); test++)
				{
					if (test == previous || test == i || test == next)
						continue;
					const float *point = &vertices[remaining[test] * 3];
					if (PointInsideDirectTriangleXZ(point, a, b, c, orientation))
					{
						containsVertex = true;
						break;
					}
				}
				if (containsVertex)
					continue;

				DirectPolygon triangle = source;
				triangle.verts.clear();
				triangle.verts.push_back(aIndex);
				triangle.verts.push_back(bIndex);
				triangle.verts.push_back(cIndex);
				triangle.area = DirectPolygonArea(triangle.verts, vertices);
				if (triangle.area <= 0.001f)
					continue;
				pieces.push_back(triangle);
				remaining.erase(remaining.begin() + i);
				clipped = true;
				break;
			}

			if (!clipped || output.size() + pieces.size() >= 65534)
				return false;
		}

		DirectPolygon last = source;
		last.verts.swap(remaining);
		last.area = DirectPolygonArea(last.verts, vertices);
		if (last.area <= 0.001f)
			return false;
		pieces.push_back(last);
		if (output.size() + pieces.size() >= 65534)
			return false;

		output.insert(output.end(), pieces.begin(), pieces.end());
		return true;
	}

	bool AppendConformingPolygonPieces(const DirectPolygon &source,
		const std::vector<int> &boundary, const std::vector<float> &vertices,
		std::vector<DirectPolygon> &output)
	{
		if (boundary.size() < 3)
			return false;
		if (!IsConvexDirectBoundary(boundary, vertices))
			return AppendConformingPolygonTriangles(source, boundary, vertices, output);

		std::vector<std::vector<int> > pending;
		std::vector<DirectPolygon> pieces;
		pending.push_back(boundary);

		while (!pending.empty())
		{
			std::vector<int> current;
			current.swap(pending.back());
			pending.pop_back();

			if (current.size() < 3)
				return AppendConformingPolygonTriangles(source, boundary, vertices, output);

			if (current.size() <= DT_VERTS_PER_POLYGON)
			{
				if (!IsConvexDirectPolygon(current, vertices))
					return AppendConformingPolygonTriangles(source, boundary, vertices, output);
				DirectPolygon piece = source;
				piece.verts.swap(current);
				piece.area = DirectPolygonArea(piece.verts, vertices);
				if (piece.area <= 0.001f)
					return AppendConformingPolygonTriangles(source, boundary, vertices, output);
				pieces.push_back(piece);
				continue;
			}

			// Cut the convex polygon across a balanced diagonal. This creates
			// the fewest practical convex pieces instead of a triangle fan from
			// one corner, keeping large BSP floors visually clean.
			const int count = static_cast<int>(current.size());
			int bestStart = -1, bestDelta = -1;
			int bestMaxCount = count;
			int bestDifference = count;
			float bestDiagonalLength = -1.0f;
			for (int start = 0; start < count; start++)
			{
				for (int delta = 2; delta <= count - 2; delta++)
				{
					const int firstCount = delta + 1;
					const int secondCount = count - delta + 1;
					const int maxCount = firstCount > secondCount ? firstCount : secondCount;
					const int difference = abs(firstCount - secondCount);
					const int end = (start + delta) % count;
					std::vector<int> candidateFirst, candidateSecond;
					candidateFirst.reserve(firstCount);
					candidateSecond.reserve(secondCount);
					for (int corner = 0; corner <= delta; corner++)
						candidateFirst.push_back(current[(start + corner) % count]);
					for (int corner = delta; corner <= count; corner++)
						candidateSecond.push_back(current[(start + corner) % count]);
					// A diagonal along a run of collinear T-junction vertices
					// would create a zero-area fragment; never choose that cut.
					if (DirectPolygonArea(candidateFirst, vertices) <= 0.001f ||
						DirectPolygonArea(candidateSecond, vertices) <= 0.001f)
						continue;

					const float *a = &vertices[current[start] * 3];
					const float *b = &vertices[current[end] * 3];
					const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
					const float diagonalLength = dx * dx + dy * dy + dz * dz;
					if (maxCount < bestMaxCount ||
						(maxCount == bestMaxCount && difference < bestDifference) ||
						(maxCount == bestMaxCount && difference == bestDifference &&
							diagonalLength > bestDiagonalLength))
					{
						bestStart = start;
						bestDelta = delta;
						bestMaxCount = maxCount;
						bestDifference = difference;
						bestDiagonalLength = diagonalLength;
					}
				}
			}

			if (bestStart < 0 || bestDelta < 2)
				return AppendConformingPolygonTriangles(source, boundary, vertices, output);

			std::vector<int> first, second;
			first.reserve(bestDelta + 1);
			second.reserve(count - bestDelta + 1);
			for (int i = 0; i <= bestDelta; i++)
				first.push_back(current[(bestStart + i) % count]);
			for (int i = bestDelta; i <= count; i++)
				second.push_back(current[(bestStart + i) % count]);

			if (first.size() < 3 || second.size() < 3 ||
				first.size() >= current.size() || second.size() >= current.size())
				return AppendConformingPolygonTriangles(source, boundary, vertices, output);

			pending.push_back(second);
			pending.push_back(first);
			if (output.size() + pending.size() > 65534)
				return AppendConformingPolygonTriangles(source, boundary, vertices, output);
		}

		output.insert(output.end(), pieces.begin(), pieces.end());
		return true;
	}

	// Conform partially shared BSP boundaries before Detour adjacency is built.
	// Endpoints from a shorter opposing edge are inserted into the longer edge;
	// the polygon is cut across an interior diagonal only if the resulting
	// boundary would exceed Detour's configured vertex limit.
	bool ConformDirectPolygonEdges(std::vector<DirectPolygon> &polygons,
		std::vector<float> &vertices, float edgeTolerance)
	{
		if (edgeTolerance < 0.03125f) edgeTolerance = 0.03125f;
		if (edgeTolerance > 1.0f) edgeTolerance = 1.0f;
		std::unordered_map<DirectLineKey, DirectLineGroup, DirectLineHash> groups;
		groups.reserve(polygons.size() * 2);

		for (size_t poly = 0; poly < polygons.size(); poly++)
		{
			for (size_t edge = 0; edge < polygons[poly].verts.size(); edge++)
			{
				const float *a = &vertices[polygons[poly].verts[edge] * 3];
				const float *b = &vertices[polygons[poly].verts[(edge + 1) % polygons[poly].verts.size()] * 3];
				bool forward = false;
				float dirX = 0.0f, dirZ = 0.0f;
				const DirectLineKey key = MakeDirectLineKey(a, b, forward, dirX, dirZ);
				const float t0 = DirectLineParameter(a, dirX, dirZ);
				const float t1 = DirectLineParameter(b, dirX, dirZ);
				if (fabsf(t1 - t0) <= edgeTolerance)
					continue;

				DirectLineGroup &group = groups[key];
				if (group.edges.empty())
				{
					group.dirX = dirX;
					group.dirZ = dirZ;
				}
				DirectLineRef ref;
				ref.poly = static_cast<int>(poly);
				ref.edge = static_cast<int>(edge);
				ref.forward = forward;
				ref.t0 = t0;
				ref.t1 = t1;
				group.edges.push_back(ref);
			}
		}

		DirectLineOffsetIndex offsetsByDirection;
		BuildDirectLineOffsetIndex(groups, offsetsByDirection);

		std::vector<std::vector<std::vector<DirectSplitPoint> > > splits(polygons.size());
		for (size_t poly = 0; poly < polygons.size(); poly++)
			splits[poly].resize(polygons[poly].verts.size());

		const float MIN_DIRECTION_ALIGNMENT = 0.9999f;
		const float MIN_OPPOSING_EDGE_DOT = -0.9999f;
		for (std::unordered_map<DirectLineKey, DirectLineGroup, DirectLineHash>::const_iterator
			groupIt = groups.begin(); groupIt != groups.end(); ++groupIt)
		{
			const DirectLineKey &groupKey = groupIt->first;
			const DirectLineGroup &group = groupIt->second;
			for (size_t i = 0; i < group.edges.size(); i++)
			{
				const DirectLineRef &leftEdge = group.edges[i];
				const std::vector<int> &leftVerts = polygons[leftEdge.poly].verts;
				const float *leftA = &vertices[leftVerts[leftEdge.edge] * 3];
				const float *leftB = &vertices[leftVerts[(leftEdge.edge + 1) % leftVerts.size()] * 3];

				// A line's canonical direction changes sign at the quantizer's
				// axis boundary. Search adjacent bins around both signs so an
				// almost-vertical seam is not lost next to an exactly vertical one.
				for (int directionSign = -1; directionSign <= 1; directionSign += 2)
				{
					for (int directionDeltaX = -1; directionDeltaX <= 1; directionDeltaX++)
					{
						for (int directionDeltaZ = -1; directionDeltaZ <= 1; directionDeltaZ++)
						{
							const int directionX = directionSign * groupKey.dx + directionDeltaX;
							const int directionZ = directionSign * groupKey.dz + directionDeltaZ;
							if (directionX == 0 && directionZ == 0)
								continue;

							float candidateDirX = 0.0f, candidateDirZ = 0.0f;
						DirectLineDirectionFromKey(directionX, directionZ,
							candidateDirX, candidateDirZ);
						if (fabsf(group.dirX * candidateDirX +
							group.dirZ * candidateDirZ) < MIN_DIRECTION_ALIGNMENT)
							continue;

						DirectDirectionKey directionKey = { directionX, directionZ };
						DirectLineOffsetIndex::const_iterator offsetList =
							offsetsByDirection.find(directionKey);
						if (offsetList == offsetsByDirection.end())
							continue;

						int minimumOffset = 0, maximumOffset = -1;
						DirectOffsetBucketRange(leftA, leftB, candidateDirX,
							candidateDirZ, edgeTolerance, minimumOffset, maximumOffset);
						const std::vector<int> &candidateOffsets = offsetList->second;
						std::vector<int>::const_iterator candidateOffset =
							std::lower_bound(candidateOffsets.begin(), candidateOffsets.end(), minimumOffset);
						for (; candidateOffset != candidateOffsets.end() &&
							*candidateOffset <= maximumOffset; ++candidateOffset)
						{
							DirectLineKey otherKey = { directionX, directionZ, *candidateOffset };
							if (DirectLineKeyLess(otherKey, groupKey))
								continue;
							std::unordered_map<DirectLineKey, DirectLineGroup, DirectLineHash>::const_iterator
								otherIt = groups.find(otherKey);
							if (otherIt == groups.end())
								continue;
							const DirectLineGroup &otherGroup = otherIt->second;

							for (size_t j = 0; j < otherGroup.edges.size(); j++)
							{
								const DirectLineRef &rightEdge = otherGroup.edges[j];
								if (leftEdge.poly == rightEdge.poly ||
									(otherKey.dx == groupKey.dx && otherKey.dz == groupKey.dz &&
									otherKey.offset == groupKey.offset && i >= j))
									continue;

								const std::vector<int> &rightVerts = polygons[rightEdge.poly].verts;
								const float *rightA = &vertices[rightVerts[rightEdge.edge] * 3];
								const float *rightB = &vertices[rightVerts[
									(rightEdge.edge + 1) % rightVerts.size()] * 3];
								if (DirectEdgeDirectionDot(leftA, leftB, rightA, rightB) >
									MIN_OPPOSING_EDGE_DOT)
									continue;

								float rightDirX = otherGroup.dirX;
							float rightDirZ = otherGroup.dirZ;
							if (group.dirX * rightDirX + group.dirZ * rightDirZ < 0.0f)
							{
								rightDirX = -rightDirX;
								rightDirZ = -rightDirZ;
							}
							float commonDirX = group.dirX + rightDirX;
						float commonDirZ = group.dirZ + rightDirZ;
							const float commonLength = sqrtf(commonDirX * commonDirX +
								commonDirZ * commonDirZ);
							if (commonLength <= 0.001f)
								continue;
							commonDirX /= commonLength;
							commonDirZ /= commonLength;

							const float leftT0 = DirectLineParameter(leftA, commonDirX, commonDirZ);
							const float leftT1 = DirectLineParameter(leftB, commonDirX, commonDirZ);
							const float rightT0 = DirectLineParameter(rightA, commonDirX, commonDirZ);
							const float rightT1 = DirectLineParameter(rightB, commonDirX, commonDirZ);
							const float overlapLow = fmaxf(fminf(leftT0, leftT1),
								fminf(rightT0, rightT1));
							const float overlapHigh = fminf(fmaxf(leftT0, leftT1),
								fmaxf(rightT0, rightT1));
							if (overlapHigh - overlapLow <= edgeTolerance)
								continue;

							float leftLowPoint[3], leftHighPoint[3];
							float rightLowPoint[3], rightHighPoint[3];
							DirectEdgePointAtDirection(leftEdge, overlapLow, commonDirX,
								commonDirZ, polygons, vertices, leftLowPoint);
							DirectEdgePointAtDirection(leftEdge, overlapHigh, commonDirX,
								commonDirZ, polygons, vertices, leftHighPoint);
							DirectEdgePointAtDirection(rightEdge, overlapLow, commonDirX,
								commonDirZ, polygons, vertices, rightLowPoint);
							DirectEdgePointAtDirection(rightEdge, overlapHigh, commonDirX,
								commonDirZ, polygons, vertices, rightHighPoint);

							const float lowLateralGap = fabsf(DirectLineOffset(leftLowPoint,
								commonDirX, commonDirZ) - DirectLineOffset(rightLowPoint,
								commonDirX, commonDirZ));
							const float highLateralGap = fabsf(DirectLineOffset(leftHighPoint,
								commonDirX, commonDirZ) - DirectLineOffset(rightHighPoint,
								commonDirX, commonDirZ));
							if (fmaxf(lowLateralGap, highLateralGap) > edgeTolerance + 0.001f)
								continue;
							if (fabsf(leftLowPoint[1] - rightLowPoint[1]) > MAX_CLIMB + 0.001f ||
								fabsf(leftHighPoint[1] - rightHighPoint[1]) > MAX_CLIMB + 0.001f)
								continue;

							// Add each shorter-edge endpoint to the longer opposing edge.
							// Compute split parameters in the destination edge's own
							// quantized frame; the shared frame above is only for matching.
							const float rightCommonParameters[2] = { rightT0, rightT1 };
							const float *rightPositions[2] = { rightA, rightB };
							for (int endpoint = 0; endpoint < 2; endpoint++)
							{
								const float t = rightCommonParameters[endpoint];
								if (t <= fminf(leftT0, leftT1) + edgeTolerance * 0.5f ||
									t >= fmaxf(leftT0, leftT1) - edgeTolerance * 0.5f)
									continue;
								float localPoint[3];
								DirectEdgePointAtDirection(leftEdge, t, commonDirX,
									commonDirZ, polygons, vertices, localPoint);
								if (fabsf(localPoint[1] - rightPositions[endpoint][1]) <=
									MAX_CLIMB + 0.001f)
								{
									const float splitT = DirectLineParameter(rightPositions[endpoint],
										group.dirX, group.dirZ);
									AddDirectSplitPoint(splits[leftEdge.poly][leftEdge.edge],
										splitT, rightPositions[endpoint], edgeTolerance * 0.5f);
								}
							}

							const float leftCommonParameters[2] = { leftT0, leftT1 };
							const float *leftPositions[2] = { leftA, leftB };
							for (int endpoint = 0; endpoint < 2; endpoint++)
							{
								const float t = leftCommonParameters[endpoint];
								if (t <= fminf(rightT0, rightT1) + edgeTolerance * 0.5f ||
									t >= fmaxf(rightT0, rightT1) - edgeTolerance * 0.5f)
									continue;
								float localPoint[3];
								DirectEdgePointAtDirection(rightEdge, t, commonDirX,
									commonDirZ, polygons, vertices, localPoint);
								if (fabsf(localPoint[1] - leftPositions[endpoint][1]) <=
									MAX_CLIMB + 0.001f)
								{
									const float splitT = DirectLineParameter(leftPositions[endpoint],
										otherGroup.dirX, otherGroup.dirZ);
									AddDirectSplitPoint(splits[rightEdge.poly][rightEdge.edge],
										splitT, leftPositions[endpoint], edgeTolerance * 0.5f);
								}
							}
						}
					}
				}
			}
		}
			}
		}

		std::vector<DirectPolygon> result;
		result.reserve(polygons.size());
		for (size_t poly = 0; poly < polygons.size(); poly++)
		{
			const DirectPolygon &source = polygons[poly];
			std::vector<int> boundary;
			boundary.reserve(source.verts.size() + 8);
			for (size_t edge = 0; edge < source.verts.size(); edge++)
			{
				const int from = source.verts[edge];
				const int to = source.verts[(edge + 1) % source.verts.size()];
				boundary.push_back(from);

				std::vector<DirectSplitPoint> &edgeSplits = splits[poly][edge];
				if (edgeSplits.empty())
					continue;

				const float *a = &vertices[from * 3];
				const float *b = &vertices[to * 3];
				bool forward = false;
				float dirX = 0.0f, dirZ = 0.0f;
				MakeDirectLineKey(a, b, forward, dirX, dirZ);
				const float t0 = DirectLineParameter(a, dirX, dirZ);
				const float t1 = DirectLineParameter(b, dirX, dirZ);
				const float startY = a[1], endY = b[1];
				std::sort(edgeSplits.begin(), edgeSplits.end(),
					[forward](const DirectSplitPoint &left, const DirectSplitPoint &right)
					{ return forward ? left.t < right.t : left.t > right.t; });

				for (size_t split = 0; split < edgeSplits.size(); split++)
				{
					const DirectSplitPoint &point = edgeSplits[split];
					if (fabsf(point.t - t0) <= edgeTolerance * 0.5f ||
						fabsf(point.t - t1) <= edgeTolerance * 0.5f)
						continue;
					const float fraction = (point.t - t0) / (t1 - t0);
					if (fraction <= 0.0f || fraction >= 1.0f)
						continue;

					const int vertex = static_cast<int>(vertices.size() / 3);
					vertices.push_back(point.x);
					vertices.push_back(startY + (endY - startY) * fraction);
					vertices.push_back(point.z);
					boundary.push_back(vertex);
				}
			}

			if (boundary.size() <= DT_VERTS_PER_POLYGON)
			{
				DirectPolygon piece = source;
				piece.verts = boundary;
				piece.area = DirectPolygonArea(piece.verts, vertices);
				if (piece.area > 0.001f && IsConvexDirectPolygon(piece.verts, vertices))
					result.push_back(piece);
				else if (!AppendConformingPolygonPieces(source, boundary, vertices, result))
					result.push_back(source); // Preserve BSP coverage if this one outline is malformed.
			}
			else if (!AppendConformingPolygonPieces(source, boundary, vertices, result))
				result.push_back(source); // Do not let one malformed T-junction abort the complete map.

			if (result.size() >= 65534)
				return false;
		}

		if (result.empty())
			return false;
		polygons.swap(result);
		return true;
	}


	struct NearDirectEdgeCandidate
	{
		int leftPoly, leftEdge;
		int rightPoly, rightEdge;
		float error;
	};

	// A final adjacency pass bridges small BSP seams whose edges are almost,
	// but not bit-for-bit, coincident. Detour portals use the source edge, so
	// exact shared vertex coordinates are not required for the link itself.
	void LinkNearDirectPolygonEdges(const std::vector<DirectPolygon> &polygons,
		const std::vector<float> &vertices, float edgeTolerance,
		std::vector<std::vector<int> > &neighbours)
	{
		if (edgeTolerance < 0.03125f) edgeTolerance = 0.03125f;
		if (edgeTolerance > 1.0f) edgeTolerance = 1.0f;
		std::unordered_map<DirectLineKey, DirectLineGroup, DirectLineHash> groups;
		groups.reserve(polygons.size() * 2);

		for (size_t poly = 0; poly < polygons.size(); poly++)
		{
			for (size_t edge = 0; edge < polygons[poly].verts.size(); edge++)
			{
				const float *a = &vertices[polygons[poly].verts[edge] * 3];
				const float *b = &vertices[polygons[poly].verts[(edge + 1) % polygons[poly].verts.size()] * 3];
				bool forward = false;
				float dirX = 0.0f, dirZ = 0.0f;
				const DirectLineKey key = MakeDirectLineKey(a, b, forward, dirX, dirZ);
				const float t0 = DirectLineParameter(a, dirX, dirZ);
				const float t1 = DirectLineParameter(b, dirX, dirZ);
				if (fabsf(t1 - t0) <= 0.25f)
					continue;

				DirectLineGroup &group = groups[key];
				if (group.edges.empty())
				{
					group.dirX = dirX;
					group.dirZ = dirZ;
				}
				DirectLineRef ref;
				ref.poly = static_cast<int>(poly);
				ref.edge = static_cast<int>(edge);
				ref.forward = forward;
				ref.t0 = t0;
				ref.t1 = t1;
				group.edges.push_back(ref);
			}
		}

		DirectLineOffsetIndex offsetsByDirection;
		BuildDirectLineOffsetIndex(groups, offsetsByDirection);

		std::vector<NearDirectEdgeCandidate> candidates;
		const float MIN_DIRECTION_ALIGNMENT = 0.9999f;
		const float MIN_OPPOSING_EDGE_DOT = -0.9999f;
		for (std::unordered_map<DirectLineKey, DirectLineGroup, DirectLineHash>::const_iterator
			groupIt = groups.begin(); groupIt != groups.end(); ++groupIt)
		{
			const DirectLineKey &groupKey = groupIt->first;
			const DirectLineGroup &group = groupIt->second;
			for (size_t i = 0; i < group.edges.size(); i++)
			{
				const DirectLineRef &left = group.edges[i];
				if (neighbours[left.poly][left.edge] >= 0)
					continue;
				const std::vector<int> &leftVerts = polygons[left.poly].verts;
				const float *leftA = &vertices[leftVerts[left.edge] * 3];
				const float *leftB = &vertices[leftVerts[(left.edge + 1) % leftVerts.size()] * 3];

				for (int directionSign = -1; directionSign <= 1; directionSign += 2)
				{
					for (int directionDeltaX = -1; directionDeltaX <= 1; directionDeltaX++)
					{
						for (int directionDeltaZ = -1; directionDeltaZ <= 1; directionDeltaZ++)
						{
							const int directionX = directionSign * groupKey.dx + directionDeltaX;
							const int directionZ = directionSign * groupKey.dz + directionDeltaZ;
							if (directionX == 0 && directionZ == 0)
								continue;

							float candidateDirX = 0.0f, candidateDirZ = 0.0f;
						DirectLineDirectionFromKey(directionX, directionZ,
							candidateDirX, candidateDirZ);
						if (fabsf(group.dirX * candidateDirX +
							group.dirZ * candidateDirZ) < MIN_DIRECTION_ALIGNMENT)
							continue;

						DirectDirectionKey directionKey = { directionX, directionZ };
						DirectLineOffsetIndex::const_iterator offsetList =
							offsetsByDirection.find(directionKey);
						if (offsetList == offsetsByDirection.end())
							continue;

						int minimumOffset = 0, maximumOffset = -1;
						DirectOffsetBucketRange(leftA, leftB, candidateDirX,
							candidateDirZ, edgeTolerance, minimumOffset, maximumOffset);
						const std::vector<int> &candidateOffsets = offsetList->second;
						std::vector<int>::const_iterator candidateOffset =
							std::lower_bound(candidateOffsets.begin(), candidateOffsets.end(), minimumOffset);
						for (; candidateOffset != candidateOffsets.end() &&
							*candidateOffset <= maximumOffset; ++candidateOffset)
						{
							DirectLineKey otherKey = { directionX, directionZ, *candidateOffset };
							if (DirectLineKeyLess(otherKey, groupKey))
								continue;
							std::unordered_map<DirectLineKey, DirectLineGroup, DirectLineHash>::const_iterator
								otherIt = groups.find(otherKey);
							if (otherIt == groups.end())
								continue;
							const DirectLineGroup &otherGroup = otherIt->second;

							for (size_t j = 0; j < otherGroup.edges.size(); j++)
							{
								const DirectLineRef &right = otherGroup.edges[j];
								if (left.poly == right.poly ||
									neighbours[left.poly][left.edge] >= 0 ||
									neighbours[right.poly][right.edge] >= 0 ||
									(otherKey.dx == groupKey.dx && otherKey.dz == groupKey.dz &&
									otherKey.offset == groupKey.offset && i >= j))
									continue;

								const std::vector<int> &rightVerts = polygons[right.poly].verts;
								const float *rightA = &vertices[rightVerts[right.edge] * 3];
								const float *rightB = &vertices[rightVerts[
									(right.edge + 1) % rightVerts.size()] * 3];
								if (DirectEdgeDirectionDot(leftA, leftB, rightA, rightB) >
									MIN_OPPOSING_EDGE_DOT)
									continue;

								float rightDirX = otherGroup.dirX;
							float rightDirZ = otherGroup.dirZ;
							if (group.dirX * rightDirX + group.dirZ * rightDirZ < 0.0f)
							{
								rightDirX = -rightDirX;
								rightDirZ = -rightDirZ;
							}
							float commonDirX = group.dirX + rightDirX;
							float commonDirZ = group.dirZ + rightDirZ;
							const float commonLength = sqrtf(commonDirX * commonDirX +
								commonDirZ * commonDirZ);
							if (commonLength <= 0.001f)
								continue;
							commonDirX /= commonLength;
							commonDirZ /= commonLength;

							const float leftT0 = DirectLineParameter(leftA, commonDirX, commonDirZ);
							const float leftT1 = DirectLineParameter(leftB, commonDirX, commonDirZ);
							const float rightT0 = DirectLineParameter(rightA, commonDirX, commonDirZ);
							const float rightT1 = DirectLineParameter(rightB, commonDirX, commonDirZ);
							const float overlapLow = fmaxf(fminf(leftT0, leftT1),
								fminf(rightT0, rightT1));
							const float overlapHigh = fminf(fmaxf(leftT0, leftT1),
								fmaxf(rightT0, rightT1));
							if (overlapHigh - overlapLow < 0.5f)
								continue;

							float leftLowPoint[3], leftHighPoint[3];
							float rightLowPoint[3], rightHighPoint[3];
							DirectEdgePointAtDirection(left, overlapLow, commonDirX,
								commonDirZ, polygons, vertices, leftLowPoint);
							DirectEdgePointAtDirection(left, overlapHigh, commonDirX,
								commonDirZ, polygons, vertices, leftHighPoint);
							DirectEdgePointAtDirection(right, overlapLow, commonDirX,
								commonDirZ, polygons, vertices, rightLowPoint);
							DirectEdgePointAtDirection(right, overlapHigh, commonDirX,
								commonDirZ, polygons, vertices, rightHighPoint);

							const float lowLateralGap = fabsf(DirectLineOffset(leftLowPoint,
								commonDirX, commonDirZ) - DirectLineOffset(rightLowPoint,
								commonDirX, commonDirZ));
							const float highLateralGap = fabsf(DirectLineOffset(leftHighPoint,
								commonDirX, commonDirZ) - DirectLineOffset(rightHighPoint,
								commonDirX, commonDirZ));
							const float lateralGap = fmaxf(lowLateralGap, highLateralGap);
							if (lateralGap > edgeTolerance + 0.001f)
								continue;

							const float lowHeightGap = fabsf(leftLowPoint[1] - rightLowPoint[1]);
							const float highHeightGap = fabsf(leftHighPoint[1] - rightHighPoint[1]);
							if (lowHeightGap > MAX_CLIMB + 0.001f ||
								highHeightGap > MAX_CLIMB + 0.001f)
							continue;

							NearDirectEdgeCandidate candidate;
							candidate.leftPoly = left.poly;
							candidate.leftEdge = left.edge;
							candidate.rightPoly = right.poly;
							candidate.rightEdge = right.edge;
							candidate.error = lateralGap + fmaxf(lowHeightGap, highHeightGap) * 0.001f;
							candidates.push_back(candidate);
							if (candidates.size() > 250000)
								break;
							}
							if (candidates.size() > 250000)
								break;
						}
						if (candidates.size() > 250000)
							break;
					}
					if (candidates.size() > 250000)
						break;
				}
				if (candidates.size() > 250000)
					break;
			}
		}

		}
		std::sort(candidates.begin(), candidates.end(),
			[](const NearDirectEdgeCandidate &a, const NearDirectEdgeCandidate &b)
			{ return a.error < b.error; });
		for (size_t i = 0; i < candidates.size(); i++)
		{
			const NearDirectEdgeCandidate &candidate = candidates[i];
			if (neighbours[candidate.leftPoly][candidate.leftEdge] >= 0 ||
				neighbours[candidate.rightPoly][candidate.rightEdge] >= 0)
				continue;
			neighbours[candidate.leftPoly][candidate.leftEdge] = candidate.rightPoly;
			neighbours[candidate.rightPoly][candidate.rightEdge] = candidate.leftPoly;
		}
	}



	struct DirectStepEdgeCandidate
	{
		int upperPoly, upperEdge;
		int lowerPoly, lowerEdge;
		float horizontalOffset;
		float maximumHeightGap;
		float overlapLength;
	};

	// Link step boundaries using downward probes from the upper walkable edge.
	// The riser itself is deliberately irrelevant: vertical and inward-angled
	// wall faces are not walkable polygons and never participate here.
	//
	// All three probes (both vertices and the midpoint) must land on one
	// opposing lower polygon edge. The lower edge must cover the complete upper
	// edge, and the height difference must stay on one side of zero and within
	// GoldSrc's climb limit. This accepts a ramp-shaped height profile along the
	// edge, but rejects a pair of unrelated polygons or separate height levels
	// which happen to lie beneath different vertices.
	void LinkDirectStepEdges(const std::vector<DirectPolygon> &polygons,
		const std::vector<float> &vertices, float edgeTolerance,
		std::vector<std::vector<int> > &neighbours)
	{
		const float MAX_STEP_EDGE_OFFSET = 16.0f;
		const float MIN_STEP_EDGE_OVERLAP = 4.0f;
		const float HEIGHT_EPSILON = 0.25f;
		const int maximumOffsetBucket = static_cast<int>(ceilf(MAX_STEP_EDGE_OFFSET * 8.0f));
		const int minimumOffsetBucket = static_cast<int>(ceilf(edgeTolerance * 8.0f)) + 1;

		std::unordered_map<DirectLineKey, DirectLineGroup, DirectLineHash> groups;
		groups.reserve(polygons.size() * 2);
		for (size_t poly = 0; poly < polygons.size(); poly++)
		{
			for (size_t edge = 0; edge < polygons[poly].verts.size(); edge++)
			{
				if (neighbours[poly][edge] >= 0)
					continue;
				const float *a = &vertices[polygons[poly].verts[edge] * 3];
				const float *b = &vertices[polygons[poly].verts[(edge + 1) % polygons[poly].verts.size()] * 3];
				bool forward = false;
				float dirX = 0.0f, dirZ = 0.0f;
				const DirectLineKey key = MakeDirectLineKey(a, b, forward, dirX, dirZ);
				const float t0 = DirectLineParameter(a, dirX, dirZ);
				const float t1 = DirectLineParameter(b, dirX, dirZ);
				if (fabsf(t1 - t0) < MIN_STEP_EDGE_OVERLAP)
					continue;

				DirectLineGroup &group = groups[key];
				if (group.edges.empty())
				{
					group.dirX = dirX;
					group.dirZ = dirZ;
				}
				DirectLineRef ref;
				ref.poly = static_cast<int>(poly);
				ref.edge = static_cast<int>(edge);
				ref.forward = forward;
				ref.t0 = t0;
				ref.t1 = t1;
				group.edges.push_back(ref);
			}
		}

		std::vector<DirectLineKey> keys;
		keys.reserve(groups.size());
		for (std::unordered_map<DirectLineKey, DirectLineGroup, DirectLineHash>::const_iterator
			it = groups.begin(); it != groups.end(); ++it)
			keys.push_back(it->first);
		std::sort(keys.begin(), keys.end(), [](const DirectLineKey &a, const DirectLineKey &b)
		{
			if (a.dx != b.dx) return a.dx < b.dx;
			if (a.dz != b.dz) return a.dz < b.dz;
			return a.offset < b.offset;
		});

		std::vector<DirectStepEdgeCandidate> candidates;
		for (size_t groupIndex = 0; groupIndex < keys.size(); groupIndex++)
		{
			const DirectLineKey &leftKey = keys[groupIndex];
			const DirectLineGroup &leftGroup = groups[leftKey];
			for (size_t otherIndex = groupIndex + 1; otherIndex < keys.size(); otherIndex++)
			{
				const DirectLineKey &rightKey = keys[otherIndex];
				if (rightKey.dx != leftKey.dx || rightKey.dz != leftKey.dz)
					break;
				const int offsetDifference = rightKey.offset - leftKey.offset;
				if (offsetDifference > maximumOffsetBucket)
					break;
				if (offsetDifference <= minimumOffsetBucket)
					continue;

				const DirectLineGroup &rightGroup = groups[rightKey];
				for (size_t i = 0; i < leftGroup.edges.size(); i++)
				{
					const DirectLineRef &left = leftGroup.edges[i];
					if (neighbours[left.poly][left.edge] >= 0)
						continue;
					const float leftLow = fminf(left.t0, left.t1);
					const float leftHigh = fmaxf(left.t0, left.t1);
					for (size_t j = 0; j < rightGroup.edges.size(); j++)
					{
						const DirectLineRef &right = rightGroup.edges[j];
						if (left.poly == right.poly || left.forward == right.forward ||
							neighbours[right.poly][right.edge] >= 0)
							continue;

						const float rightLow = fminf(right.t0, right.t1);
						const float rightHigh = fmaxf(right.t0, right.t1);
						const float overlapLow = fmaxf(leftLow, rightLow);
						const float overlapHigh = fminf(leftHigh, rightHigh);
						if (overlapHigh - overlapLow < MIN_STEP_EDGE_OVERLAP)
							continue;

						const float *leftA = &vertices[polygons[left.poly].verts[left.edge] * 3];
						const float *leftB = &vertices[polygons[left.poly].verts[
							(left.edge + 1) % polygons[left.poly].verts.size()] * 3];
						const float *rightA = &vertices[polygons[right.poly].verts[right.edge] * 3];
						const float *rightB = &vertices[polygons[right.poly].verts[
							(right.edge + 1) % polygons[right.poly].verts.size()] * 3];

						float leftCentre[3] = { 0.0f, 0.0f, 0.0f };
						float rightCentre[3] = { 0.0f, 0.0f, 0.0f };
						for (size_t corner = 0; corner < polygons[left.poly].verts.size(); corner++)
						{
							const float *point = &vertices[polygons[left.poly].verts[corner] * 3];
							leftCentre[0] += point[0];
							leftCentre[2] += point[2];
						}
						for (size_t corner = 0; corner < polygons[right.poly].verts.size(); corner++)
						{
							const float *point = &vertices[polygons[right.poly].verts[corner] * 3];
							rightCentre[0] += point[0];
							rightCentre[2] += point[2];
						}
						leftCentre[0] /= static_cast<float>(polygons[left.poly].verts.size());
						leftCentre[2] /= static_cast<float>(polygons[left.poly].verts.size());
						rightCentre[0] /= static_cast<float>(polygons[right.poly].verts.size());
						rightCentre[2] /= static_cast<float>(polygons[right.poly].verts.size());

						float leftMiddle[3], rightMiddle[3];
						DirectEdgePointAt(left, (overlapLow + overlapHigh) * 0.5f,
							polygons, vertices, leftMiddle);
						DirectEdgePointAt(right, (overlapLow + overlapHigh) * 0.5f,
							polygons, vertices, rightMiddle);
						const float leftSide = DirectLineOffset(leftCentre,
							leftGroup.dirX, leftGroup.dirZ) -
							DirectLineOffset(leftMiddle, leftGroup.dirX, leftGroup.dirZ);
						const float rightSide = DirectLineOffset(rightCentre,
							leftGroup.dirX, leftGroup.dirZ) -
							DirectLineOffset(rightMiddle, leftGroup.dirX, leftGroup.dirZ);
						// The walkable interiors must face one another. This rejects
						// stacked floors whose projected boundary lines merely overlap.
						if (leftSide * rightSide >= -0.001f)
							continue;

						float leftPoints[3][3], rightPoints[3][3];
						const float sampleT[3] = {
							overlapLow, (overlapLow + overlapHigh) * 0.5f, overlapHigh
						};
						float gaps[3];
						float horizontalOffset = 0.0f;
						for (int sample = 0; sample < 3; sample++)
						{
							DirectEdgePointAt(left, sampleT[sample], polygons, vertices, leftPoints[sample]);
							DirectEdgePointAt(right, sampleT[sample], polygons, vertices, rightPoints[sample]);
							gaps[sample] = leftPoints[sample][1] - rightPoints[sample][1];
							const float dx = leftPoints[sample][0] - rightPoints[sample][0];
							const float dz = leftPoints[sample][2] - rightPoints[sample][2];
							horizontalOffset = fmaxf(horizontalOffset, sqrtf(dx * dx + dz * dz));
						}
						if (horizontalOffset > MAX_STEP_EDGE_OFFSET + 0.001f)
							continue;

						bool leftIsUpper = true, rightIsUpper = true;
						float leftMaximumGap = 0.0f, rightMaximumGap = 0.0f;
						for (int sample = 0; sample < 3; sample++)
						{
							if (gaps[sample] < -HEIGHT_EPSILON)
								leftIsUpper = false;
							if (gaps[sample] > HEIGHT_EPSILON)
								rightIsUpper = false;
							leftMaximumGap = fmaxf(leftMaximumGap, gaps[sample]);
							rightMaximumGap = fmaxf(rightMaximumGap, -gaps[sample]);
						}
						leftIsUpper = leftIsUpper && leftMaximumGap > 0.5f;
						rightIsUpper = rightIsUpper && rightMaximumGap > 0.5f;
						if (leftIsUpper == rightIsUpper)
							continue; // Equal-height or crossing height profiles are not a step.

						const DirectLineRef &upper = leftIsUpper ? left : right;
						const DirectLineRef &lower = leftIsUpper ? right : left;
						const float upperLow = fminf(upper.t0, upper.t1);
						const float upperHigh = fmaxf(upper.t0, upper.t1);
						const float lowerLow = fminf(lower.t0, lower.t1);
						const float lowerHigh = fmaxf(lower.t0, lower.t1);
						// Every upper-edge vertex ray must be supported by this one
						// lower edge. Two partial lower edges at different heights
						// cannot combine to manufacture a stair.
						if (upperLow < lowerLow - 0.5f || upperHigh > lowerHigh + 0.5f)
							continue;

						float maximumHeightGap = 0.0f;
						bool coherentHeightProfile = true;
						for (int sample = 0; sample < 3; sample++)
						{
							const float gap = leftIsUpper ? gaps[sample] : -gaps[sample];
							if (gap < -HEIGHT_EPSILON || gap > MAX_CLIMB + 0.001f)
							{
								coherentHeightProfile = false;
								break;
							}
							maximumHeightGap = fmaxf(maximumHeightGap, gap);
						}
						if (!coherentHeightProfile || maximumHeightGap <= 0.5f)
							continue;

						DirectStepEdgeCandidate candidate;
						candidate.upperPoly = upper.poly;
						candidate.upperEdge = upper.edge;
						candidate.lowerPoly = lower.poly;
						candidate.lowerEdge = lower.edge;
						candidate.horizontalOffset = horizontalOffset;
						candidate.maximumHeightGap = maximumHeightGap;
						candidate.overlapLength = upperHigh - upperLow;
						candidates.push_back(candidate);
						if (candidates.size() > 250000)
							break;
					}
					if (candidates.size() > 250000)
						break;
				}
				if (candidates.size() > 250000)
					break;
			}
			if (candidates.size() > 250000)
				break;
		}

		// Prefer the closest projected edge, then the first lower surface hit.
		// One boundary can connect to only one opposing boundary in Detour.
		std::sort(candidates.begin(), candidates.end(),
			[](const DirectStepEdgeCandidate &a, const DirectStepEdgeCandidate &b)
			{
				if (a.horizontalOffset != b.horizontalOffset)
					return a.horizontalOffset < b.horizontalOffset;
				if (a.maximumHeightGap != b.maximumHeightGap)
					return a.maximumHeightGap < b.maximumHeightGap;
				return a.overlapLength > b.overlapLength;
			});
		for (size_t candidateIndex = 0; candidateIndex < candidates.size(); candidateIndex++)
		{
			const DirectStepEdgeCandidate &candidate = candidates[candidateIndex];
			if (neighbours[candidate.upperPoly][candidate.upperEdge] >= 0 ||
				neighbours[candidate.lowerPoly][candidate.lowerEdge] >= 0)
				continue;
			neighbours[candidate.upperPoly][candidate.upperEdge] = candidate.lowerPoly;
			neighbours[candidate.lowerPoly][candidate.lowerEdge] = candidate.upperPoly;
		}
	}


	float DirectClipAreaXZ(const std::vector<float> &polygon)
	{
		double area = 0.0;
		const size_t count = polygon.size() / 3;
		for (size_t i = 0; i < count; i++)
		{
			const size_t next = (i + 1) % count;
			area += static_cast<double>(polygon[i * 3]) * polygon[next * 3 + 2] -
				static_cast<double>(polygon[next * 3]) * polygon[i * 3 + 2];
		}
		return static_cast<float>(fabs(area) * 0.5);
	}

	void AppendClipPoint(std::vector<float> &polygon, const float *point)
	{
		if (polygon.size() >= 3)
		{
			const size_t last = polygon.size() - 3;
			const float dx = polygon[last] - point[0];
			const float dy = polygon[last + 1] - point[1];
			const float dz = polygon[last + 2] - point[2];
			if (dx * dx + dy * dy + dz * dz <= 0.0000001f)
				return;
		}
		polygon.insert(polygon.end(), point, point + 3);
	}

	void ClipDirectPolygonHalfPlane(const std::vector<float> &source,
		float ax, float ay, float bx, float by, float orientation,
		float padding, bool keepInside, std::vector<float> &output)
	{
		output.clear();
		const size_t count = source.size() / 3;
		if (count < 3)
			return;
		const float edgeX = bx - ax, edgeY = by - ay;
		const float edgeLength = sqrtf(edgeX * edgeX + edgeY * edgeY);
		if (edgeLength <= 0.0001f)
		{
			output = source;
			return;
		}
		auto distance = [&](const float *point)
		{
			return orientation * (edgeX * (point[2] - ay) - edgeY * (point[0] - ax)) +
				padding * edgeLength;
		};
		for (size_t i = 0; i < count; i++)
		{
			const size_t previous = (i + count - 1) % count;
			const float *a = &source[previous * 3];
			const float *b = &source[i * 3];
			const float da = distance(a), db = distance(b);
			const bool aInside = keepInside ? da >= -0.0001f : da <= 0.0001f;
			const bool bInside = keepInside ? db >= -0.0001f : db <= 0.0001f;
			if (aInside != bInside)
			{
				const float denominator = da - db;
				if (fabsf(denominator) > 0.000001f)
				{
					const float t = da / denominator;
					float intersection[3];
					for (int axis = 0; axis < 3; axis++)
						intersection[axis] = a[axis] + (b[axis] - a[axis]) * t;
					AppendClipPoint(output, intersection);
				}
			}
			if (bInside)
				AppendClipPoint(output, b);
		}
		if (output.size() >= 9)
		{
			const size_t last = output.size() - 3;
			const float dx = output[0] - output[last];
			const float dy = output[1] - output[last + 1];
			const float dz = output[2] - output[last + 2];
			if (dx * dx + dy * dy + dz * dz <= 0.0000001f)
				output.resize(last);
		}
		if (output.size() < 9 || DirectClipAreaXZ(output) <= 0.001f)
			output.clear();
	}

	void ClipDirectPolygonHeightPlane(const std::vector<float> &source,
		float heightX, float heightZ, float heightOffset, bool keepAbove,
		std::vector<float> &output)
	{
		output.clear();
		const size_t count = source.size() / 3;
		if (count < 3)
			return;

		auto distance = [&](const float *point)
		{
			return point[1] - (heightX * point[0] + heightZ * point[2] + heightOffset);
		};
		for (size_t i = 0; i < count; i++)
		{
			const size_t previous = (i + count - 1) % count;
			const float *a = &source[previous * 3];
			const float *b = &source[i * 3];
			const float da = distance(a), db = distance(b);
			const bool aInside = keepAbove ? da >= -0.0001f : da <= 0.0001f;
			const bool bInside = keepAbove ? db >= -0.0001f : db <= 0.0001f;
			if (aInside != bInside)
			{
				const float denominator = da - db;
				if (fabsf(denominator) > 0.000001f)
				{
					const float t = da / denominator;
					float intersection[3];
					for (int axis = 0; axis < 3; axis++)
						intersection[axis] = a[axis] + (b[axis] - a[axis]) * t;
					AppendClipPoint(output, intersection);
				}
			}
			if (bInside)
				AppendClipPoint(output, b);
		}
		if (output.size() >= 9)
		{
			const size_t last = output.size() - 3;
			const float dx = output[0] - output[last];
			const float dy = output[1] - output[last + 1];
			const float dz = output[2] - output[last + 2];
			if (dx * dx + dy * dy + dz * dz <= 0.0000001f)
				output.resize(last);
		}
		if (output.size() < 9 || DirectClipAreaXZ(output) <= 0.001f)
			output.clear();
	}

	// Subtract one convex brush footprint from one convex floor fragment. The
	// outside fragments are retained in disjoint strips; the final inside
	// fragment is discarded, leaving a true hole that paths must go around.
	void SubtractDirectObstacle(const std::vector<float> &source,
		const DirectObstacle &obstacle, float padding,
		std::vector<std::vector<float> > &outsideFragments,
		swnav::CarveDebugVisitor carveDebugVisitor)
	{
		std::vector<float> inside = source;
		double signedArea = 0.0;
		const size_t count = obstacle.footprint.size() / 2;
		for (size_t i = 0; i < count; i++)
		{
			const size_t next = (i + 1) % count;
			signedArea += static_cast<double>(obstacle.footprint[i * 2]) *
				obstacle.footprint[next * 2 + 1] -
				static_cast<double>(obstacle.footprint[next * 2]) *
				obstacle.footprint[i * 2 + 1];
		}
		if (count < 3 || fabs(signedArea) <= 0.001)
		{
			outsideFragments.push_back(source);
			return;
		}
		const float orientation = signedArea > 0.0 ? 1.0f : -1.0f;
		for (size_t edge = 0; edge < count && !inside.empty(); edge++)
		{
			const size_t next = (edge + 1) % count;
			const float ax = obstacle.footprint[edge * 2];
			const float ay = obstacle.footprint[edge * 2 + 1];
			const float bx = obstacle.footprint[next * 2];
			const float by = obstacle.footprint[next * 2 + 1];
			std::vector<float> inPart, outPart;
			ClipDirectPolygonHalfPlane(inside, ax, ay, bx, by, orientation,
				padding, true, inPart);
			ClipDirectPolygonHalfPlane(inside, ax, ay, bx, by, orientation,
				padding, false, outPart);
			if (!outPart.empty())
				outsideFragments.push_back(outPart);
			inside.swap(inPart);
		}

		if (carveDebugVisitor && inside.size() >= 9)
		{
			double carvedArea = 0.0;
			const size_t carvedCount = inside.size() / 3;
			for (size_t vertex = 0; vertex < carvedCount; vertex++)
			{
				const size_t next = (vertex + 1) % carvedCount;
				carvedArea += static_cast<double>(inside[vertex * 3]) *
					inside[next * 3 + 2] -
					static_cast<double>(inside[next * 3]) * inside[vertex * 3 + 2];
			}
			if (fabs(carvedArea) > 0.001)
			{
				swnav::Point centre = { 0.0f, 0.0f, 0.0f };
				for (size_t vertex = 0; vertex < carvedCount; vertex++)
				{
					const swnav::Point point = ToGold(&inside[vertex * 3]);
					centre.x += point.x;
					centre.y += point.y;
					centre.z += point.z;
				}
				const float inverseCount = 1.0f / static_cast<float>(carvedCount);
				centre.x *= inverseCount;
				centre.y *= inverseCount;
				centre.z *= inverseCount;
				carveDebugVisitor(centre);
			}
		}
	}


	// Returns the parts of a floor area where a crouching player's origin is not
	// inside solid, with the origin raised by 'lift' above its resting height.
	bool FindFreeHullOrigins(const std::vector<float> &area, float heightX, float heightZ,
		float heightOffset, float lift, const Geometry &geometry,
		std::vector<std::vector<float> > &freeAreas)
	{
		struct Work { int node; std::vector<float> polygon; };
		std::vector<Work> pending(1);
		pending[0].node = geometry.clipRoot;
		pending[0].polygon = area;

		// A box resting on a slope touches it at its uphill corner.
		const float originHeight = heightOffset + CROUCH_HEIGHT * 0.5f +
			PLAYER_HALF_WIDTH * (fabsf(heightX) + fabsf(heightZ)) + 0.5f + lift;
		int visits = 0;
		while (!pending.empty())
		{
			const int nodeIndex = pending.back().node;
			std::vector<float> polygon;
			polygon.swap(pending.back().polygon);
			pending.pop_back();

			if (++visits > MAX_CLIP_HULL_VISITS)
				return false;
			if (nodeIndex < 0)
			{
				if (nodeIndex != CONTENTS_SOLID_LEAF)
					freeAreas.push_back(polygon);
				continue;
			}
			if (nodeIndex >= geometry.clipNodeCount)
				return false;
			const ClipNode &node = geometry.clipNodes[nodeIndex];
			if (node.plane < 0 || node.plane >= geometry.clipPlaneCount)
				return false;
			const Plane &plane = geometry.clipPlanes[node.plane];

			// Signed plane distance as a function of Recast (x, z), using
			// GoldSrc (x, y, z) = Recast (x, -z, y).
			const float a = plane.normal[0] + plane.normal[2] * heightX;
			const float b = -plane.normal[1] + plane.normal[2] * heightZ;
			const float c = plane.normal[2] * originHeight - plane.dist;
			const float lengthSquared = a * a + b * b;

			for (int side = 0; side < 2; side++) // 0 is in front of the plane.
			{
				Work next;
				next.node = node.children[side];
				if (lengthSquared <= 0.00000001f)
				{
					if ((c >= 0.0f) == (side == 0))
						next.polygon = polygon;
				}
				else
				{
					const float px = -a * c / lengthSquared, pz = -b * c / lengthSquared;
					ClipDirectPolygonHalfPlane(polygon, px, pz, px + b, pz - a,
						1.0f, 0.0f, side == 0, next.polygon);
				}
				if (!next.polygon.empty())
					pending.push_back(next);
			}
		}
		return true;
	}

	// Remove floor that only invisible collision (clip brushes) makes
	// unusable. The hull is every solid grown by the player box, so a floor
	// point is usable when a free origin lies within a half-width of it on
	// either axis. Testing that, rather than the point itself, keeps the hole
	// on the brush face instead of 16 units outside it, and leaves floor beside
	// ordinary walls alone. The second pass at step height keeps stairs under a
	// clip ramp, and low obstacles that can be stepped over.
	void CarveClipHull(const Geometry &geometry,
		swnav::CarveDebugVisitor carveDebugVisitor,
		std::vector<std::vector<float> > &fragments)
	{
		if (!geometry.clipNodes || geometry.clipRoot < 0 ||
			geometry.clipRoot >= geometry.clipNodeCount || fragments.size() != 1)
			return;

		const std::vector<float> triangle = fragments[0];
		const float *p = &triangle[0], *q = &triangle[3], *r = &triangle[6];
		const float ux = q[0] - p[0], uz = q[2] - p[2], vx = r[0] - p[0], vz = r[2] - p[2];
		const float determinant = ux * vz - vx * uz;
		if (fabsf(determinant) <= 0.000001f)
			return;
		const float heightX = ((q[1] - p[1]) * vz - (r[1] - p[1]) * uz) / determinant;
		const float heightZ = (ux * (r[1] - p[1]) - vx * (q[1] - p[1])) / determinant;
		const float heightOffset = p[1] - heightX * p[0] - heightZ * p[2];

		// Free origins just outside the triangle also keep its edges usable.
		const float x0 = fminf(p[0], fminf(q[0], r[0])) - PLAYER_HALF_WIDTH;
		const float x1 = fmaxf(p[0], fmaxf(q[0], r[0])) + PLAYER_HALF_WIDTH;
		const float z0 = fminf(p[2], fminf(q[2], r[2])) - PLAYER_HALF_WIDTH;
		const float z1 = fmaxf(p[2], fmaxf(q[2], r[2])) + PLAYER_HALF_WIDTH;
		const float corners[4][2] = { { x0, z0 }, { x1, z0 }, { x1, z1 }, { x0, z1 } };
		std::vector<float> area;
		for (int i = 0; i < 4; i++)
		{
			area.push_back(corners[i][0]);
			area.push_back(heightOffset + heightX * corners[i][0] + heightZ * corners[i][1]);
			area.push_back(corners[i][1]);
		}

		std::vector<std::vector<float> > blocked(1, triangle);
		const float lifts[2] = { 0.0f, STEP_HEIGHT };
		for (int pass = 0; pass < 2 && !blocked.empty(); pass++)
		{
			std::vector<std::vector<float> > freeAreas;
			if (!FindFreeHullOrigins(area, heightX, heightZ, heightOffset, lifts[pass],
				geometry, freeAreas))
				return; // Malformed hull: keep the floor.

			// Visible wall boundaries were inset when BSP faces were collected.
			// This pass now handles only collision-only clip geometry.
			const float square[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
			std::vector<float> footprint;
			for (int corner = 0; corner < 4; corner++)
			{
				const float point[3] = { square[corner][0] * PLAYER_HALF_WIDTH, 0.0f,
					square[corner][1] * PLAYER_HALF_WIDTH };
				footprint.insert(footprint.end(), point, point + 3);
			}

			for (size_t i = 0; i < freeAreas.size() && !blocked.empty(); i++)
			{
				// Convex hull of the free area grown by the player's footprint.
				std::vector<ObstaclePoint> points;
				for (size_t v = 0; v < freeAreas[i].size(); v += 3)
					for (size_t corner = 0; corner < footprint.size(); corner += 3)
					{
						const ObstaclePoint point = {
							freeAreas[i][v] + footprint[corner],
							freeAreas[i][v + 2] + footprint[corner + 2] };
						points.push_back(point);
					}
				std::vector<ObstaclePoint> hull;
				BuildConvexHull(points, hull);
				DirectObstacle reach;
				for (size_t v = 0; v < hull.size(); v++)
				{
					reach.footprint.push_back(hull[v].x);
					reach.footprint.push_back(hull[v].y);
				}
				std::vector<std::vector<float> > remaining;
				for (size_t b = 0; b < blocked.size(); b++)
					SubtractDirectObstacle(blocked[b], reach, 0.0f, remaining, 0);
				blocked.swap(remaining);
			}
		}

		for (size_t b = 0; b < blocked.size(); b++)
		{
			if (DirectClipAreaXZ(blocked[b]) < 1.0f)
				continue; // Numerical sliver.
			DirectObstacle hole;
			for (size_t v = 0; v < blocked[b].size(); v += 3)
			{
				hole.footprint.push_back(blocked[b][v]);
				hole.footprint.push_back(blocked[b][v + 2]);
			}
			std::vector<std::vector<float> > trimmed;
			for (size_t f = 0; f < fragments.size(); f++)
				SubtractDirectObstacle(fragments[f], hole, 0.0f, trimmed, carveDebugVisitor);
			fragments.swap(trimmed);
		}
	}


	bool BuildDirectNavData(const Geometry &geometry, const swnav::BuildSettings &settings,
		unsigned char **navDataOut, int *navSizeOut, char *error, int errorSize)
	{
		if (navDataOut) *navDataOut = 0;
		if (navSizeOut) *navSizeOut = 0;
		if (!navDataOut || !navSizeOut || geometry.verts.empty() || geometry.tris.empty())
			return Fail(error, errorSize, "direct generator: no BSP geometry");

		const float slopeCosine = cosf(settings.maxSlope * 0.01745329251994329577f);
		std::vector<float> vertices;
		std::vector<DirectTriangle> triangles;
		std::unordered_map<DirectVertexKey, int, DirectVertexHash> vertexLookup;
		vertexLookup.reserve(geometry.tris.size());

		for (size_t tri = 0; tri + 2 < geometry.tris.size(); tri += 3)
		{
			const int source[3] = {
				geometry.tris[tri], geometry.tris[tri + 1], geometry.tris[tri + 2]
			};
			if (source[0] < 0 || source[1] < 0 || source[2] < 0 ||
				static_cast<size_t>(source[0] * 3 + 2) >= geometry.verts.size() ||
				static_cast<size_t>(source[1] * 3 + 2) >= geometry.verts.size() ||
				static_cast<size_t>(source[2] * 3 + 2) >= geometry.verts.size())
				continue;

			const float *a = &geometry.verts[source[0] * 3];
			const float *b = &geometry.verts[source[1] * 3];
			const float *c = &geometry.verts[source[2] * 3];
			const float ab[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
			const float ac[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
			const float normal[3] = {
				ab[1] * ac[2] - ab[2] * ac[1],
				ab[2] * ac[0] - ab[0] * ac[2],
				ab[0] * ac[1] - ab[1] * ac[0]
			};
			const float normalLength = sqrtf(normal[0] * normal[0] +
				normal[1] * normal[1] + normal[2] * normal[2]);
			if (normalLength <= 0.001f || normal[1] / normalLength < slopeCosine)
				continue;
			if (normalLength * 0.5f < 0.0005f)
				continue;

			std::vector<std::vector<float> > fragments(1);
			fragments[0].insert(fragments[0].end(), a, a + 3);
			fragments[0].insert(fragments[0].end(), b, b + 3);
			fragments[0].insert(fragments[0].end(), c, c + 3);

			const float floorHeight = (a[1] + b[1] + c[1]) / 3.0f;
			const int triangleOwner = tri / 3 < geometry.triOwners.size() ?
				geometry.triOwners[tri / 3] : 0;
			if (triangleOwner == 0)
				CarveClipHull(geometry, settings.carveDebugVisitor, fragments);
			if (tri / 3 < geometry.deep.size())
				for (size_t i = 0; i < geometry.deep[tri / 3].size() && !fragments.empty(); i++)
				{
					DirectObstacle pool;
					pool.footprint = geometry.deep[tri / 3][i].footprint;
					std::vector<std::vector<float> > dry;
					for (size_t f = 0; f < fragments.size(); f++)
						SubtractDirectObstacle(fragments[f], pool, 0.0f, dry, 0);
					fragments.swap(dry);
				}
			for (size_t obstacleIndex = 0;
				obstacleIndex < geometry.directObstacles.size() && !fragments.empty();
				obstacleIndex++)
			{
				const DirectObstacle &obstacle = geometry.directObstacles[obstacleIndex];
				const bool floatingWorldspawnCutter = obstacle.ownerId == -1 && obstacle.hasBottomPlane;
				if ((!obstacle.carvesWorldspawn && !floatingWorldspawnCutter) || triangleOwner != 0)
					continue;
				if (floatingWorldspawnCutter &&
					(fabsf(a[1] - (obstacle.bottomHeightX * a[0] + obstacle.bottomHeightZ * a[2] + obstacle.bottomHeightOffset)) > 0.5f ||
					 fabsf(b[1] - (obstacle.bottomHeightX * b[0] + obstacle.bottomHeightZ * b[2] + obstacle.bottomHeightOffset)) > 0.5f ||
					 fabsf(c[1] - (obstacle.bottomHeightX * c[0] + obstacle.bottomHeightZ * c[2] + obstacle.bottomHeightOffset)) > 0.5f))
					continue;
				const bool isButtonObstacle =
					geometry.buttonOwners.find(obstacle.ownerId) != geometry.buttonOwners.end();
				const float minimumTriangleHeight = fminf(a[1], fminf(b[1], c[1]));
				const float maximumTriangleHeight = fmaxf(a[1], fmaxf(b[1], c[1]));
			const bool slopedWorldspawn = triangleOwner == 0 &&
				maximumTriangleHeight - minimumTriangleHeight > 0.01f;
				if (isButtonObstacle && slopedWorldspawn)
					continue; // Let the planar overlay cut sloped worldspawn faces exactly.
				bool liesOnObstacleTop = false;
				if (obstacle.hasTopPlane)
				{
					liesOnObstacleTop =
						fabsf(a[1] - (obstacle.topHeightX * a[0] + obstacle.topHeightZ * a[2] + obstacle.topHeightOffset)) <= 0.5f &&
						fabsf(b[1] - (obstacle.topHeightX * b[0] + obstacle.topHeightZ * b[2] + obstacle.topHeightOffset)) <= 0.5f &&
						fabsf(c[1] - (obstacle.topHeightX * c[0] + obstacle.topHeightZ * c[2] + obstacle.topHeightOffset)) <= 0.5f;
				}
				else
				{
					liesOnObstacleTop =
						fabsf(a[1] - obstacle.maxZ) <= 0.5f &&
						fabsf(b[1] - obstacle.maxZ) <= 0.5f &&
						fabsf(c[1] - obstacle.maxZ) <= 0.5f;
				}
				if (liesOnObstacleTop)
					continue;
				const float obstaclePadding = obstacle.padding >= 0.0f ?
					obstacle.padding : settings.bspObstaclePadding;
				std::vector<std::vector<float> > trimmed;
				if (obstacle.hasTopPlane)
				{
					const float cutterTop = obstacle.topHeightOffset +
						DIRECT_FLOAT_NAVMESH_GROUND_OFFSET;
					for (size_t fragment = 0; fragment < fragments.size(); fragment++)
					{
						std::vector<float> belowCutter, aboveCutter;
						ClipDirectPolygonHeightPlane(fragments[fragment],
							obstacle.topHeightX, obstacle.topHeightZ,
							cutterTop, false, belowCutter);
						ClipDirectPolygonHeightPlane(fragments[fragment],
							obstacle.topHeightX, obstacle.topHeightZ,
							cutterTop, true, aboveCutter);
						if (!aboveCutter.empty())
							trimmed.push_back(aboveCutter);
						if (!belowCutter.empty())
							SubtractDirectObstacle(belowCutter, obstacle,
								obstaclePadding, trimmed, settings.carveDebugVisitor);
					}
				}
				else
				{
					if (floorHeight < obstacle.minZ - 0.5f ||
						floorHeight > obstacle.maxZ + 0.5f)
						continue;
					for (size_t fragment = 0; fragment < fragments.size(); fragment++)
						SubtractDirectObstacle(fragments[fragment], obstacle,
							obstaclePadding, trimmed, settings.carveDebugVisitor);
				}
				fragments.swap(trimmed);
			}

			for (size_t fragment = 0; fragment < fragments.size(); fragment++)
			{
				const std::vector<float> &polygon = fragments[fragment];
				const size_t vertexTotal = polygon.size() / 3;
				if (vertexTotal < 3)
					continue;
				for (size_t corner = 1; corner + 1 < vertexTotal; corner++)
				{
					const float *points[3] = {
						&polygon[0], &polygon[corner * 3], &polygon[(corner + 1) * 3]
					};
					DirectTriangle output;
					output.ownerId = triangleOwner;
					const float edgeA[3] = {
						points[1][0] - points[0][0],
						points[1][1] - points[0][1],
						points[1][2] - points[0][2]
					};
					const float edgeB[3] = {
						points[2][0] - points[0][0],
						points[2][1] - points[0][1],
						points[2][2] - points[0][2]
					};
					const float fragmentCross[3] = {
						edgeA[1] * edgeB[2] - edgeA[2] * edgeB[1],
						edgeA[2] * edgeB[0] - edgeA[0] * edgeB[2],
						edgeA[0] * edgeB[1] - edgeA[1] * edgeB[0]
					};
					output.area = 0.5f * sqrtf(fragmentCross[0] * fragmentCross[0] +
						fragmentCross[1] * fragmentCross[1] + fragmentCross[2] * fragmentCross[2]);
					if (output.area <= 0.0005f)
						continue;
					for (int vertex = 0; vertex < 3; vertex++)
					{
						const float *point = points[vertex];
						const float tolerance = settings.bspVertexTolerance > 0.001f ?
							settings.bspVertexTolerance : 0.0625f;
						const DirectVertexKey key = {
							static_cast<int>(floorf(point[0] / tolerance + 0.5f)),
							static_cast<int>(floorf(point[1] / tolerance + 0.5f)),
							static_cast<int>(floorf(point[2] / tolerance + 0.5f))
						};
						std::unordered_map<DirectVertexKey, int, DirectVertexHash>::iterator found =
							vertexLookup.find(key);
						if (found != vertexLookup.end())
							output.v[vertex] = found->second;
						else
						{
							const int index = static_cast<int>(vertices.size() / 3);
							vertexLookup.insert(std::make_pair(key, index));
							vertices.insert(vertices.end(), point, point + 3);
							output.v[vertex] = index;
						}
					}
					if (output.v[0] == output.v[1] || output.v[1] == output.v[2] ||
						output.v[2] == output.v[0])
						continue;
					triangles.push_back(output);
				}
			}
		}
		if (triangles.empty())
			return Fail(error, errorSize, "direct generator: no upward-facing walkable BSP faces");

		// Keep the original BSP face triangulation intact. Subdividing here
		// creates artificial internal edges and destroys the source outline before
		// the coplanar merge has a chance to recover it.
		const size_t MAX_DIRECT_INPUT_POLYGONS = 100000;
		if (triangles.size() > MAX_DIRECT_INPUT_POLYGONS)
			return Fail(error, errorSize, "direct generator: source geometry exceeds the 100000 triangle safety limit");

		// Promote source triangles to planar polygons, then greedily merge
		// adjacent coplanar polygons while the result remains convex and has
		// no more than six vertices. This is the main density reduction.
		std::vector<DirectPolygon> polygons;
		polygons.reserve(triangles.size());
		for (size_t i = 0; i < triangles.size(); i++)
		{
			const DirectTriangle &triangle = triangles[i];
			const float *a = &vertices[triangle.v[0] * 3];
			const float *b = &vertices[triangle.v[1] * 3];
			const float *c = &vertices[triangle.v[2] * 3];
			const float ab[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
			const float ac[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
			const float cross[3] = {
				ab[1] * ac[2] - ab[2] * ac[1],
				ab[2] * ac[0] - ab[0] * ac[2],
				ab[0] * ac[1] - ab[1] * ac[0]
			};
			const float length = sqrtf(cross[0] * cross[0] + cross[1] * cross[1] + cross[2] * cross[2]);
			if (length <= 0.001f)
				continue;

			DirectPolygon polygon;
			polygon.verts.assign(triangle.v, triangle.v + 3);
			for (int axis = 0; axis < 3; axis++)
				polygon.normal[axis] = cross[axis] / length;
			polygon.planeD = polygon.normal[0] * a[0] +
				polygon.normal[1] * a[1] + polygon.normal[2] * a[2];
			polygon.area = triangle.area;
			polygon.ownerId = triangle.ownerId;
			polygons.push_back(polygon);
		}

		for (int pass = 0; pass < settings.bspMergePasses; pass++)
		{
			std::unordered_map<DirectEdgeKey, std::vector<DirectEdgeRef>, DirectEdgeHash> mergeEdges;
			mergeEdges.reserve(polygons.size() * 2);
			for (size_t poly = 0; poly < polygons.size(); poly++)
			{
				for (size_t edge = 0; edge < polygons[poly].verts.size(); edge++)
				{
					const int from = polygons[poly].verts[edge];
					const int to = polygons[poly].verts[(edge + 1) % polygons[poly].verts.size()];
					const float *a = &vertices[from * 3];
					const float *b = &vertices[to * 3];
					bool forward = false;
					const DirectEdgeKey key = MakeDirectEdgeKey(a, b, forward);
					if (key.ax == key.bx && key.az == key.bz)
						continue;
					DirectEdgeRef ref;
					ref.poly = static_cast<int>(poly);
					ref.edge = static_cast<int>(edge);
					ref.forward = forward;
					ref.lowY = forward ? a[1] : b[1];
					ref.highY = forward ? b[1] : a[1];
					mergeEdges[key].push_back(ref);
				}
			}

			std::vector<unsigned char> consumed(polygons.size(), 0);
			std::vector<DirectPolygon> mergedPolygons;
			mergedPolygons.reserve(polygons.size());
			int mergedCount = 0;

			for (size_t poly = 0; poly < polygons.size(); poly++)
			{
				if (consumed[poly])
					continue;

				bool merged = false;
				for (size_t edge = 0; edge < polygons[poly].verts.size() && !merged; edge++)
				{
					const int from = polygons[poly].verts[edge];
					const int to = polygons[poly].verts[(edge + 1) % polygons[poly].verts.size()];
					const float *a = &vertices[from * 3];
					const float *b = &vertices[to * 3];
					bool forward = false;
					const DirectEdgeKey key = MakeDirectEdgeKey(a, b, forward);
					std::unordered_map<DirectEdgeKey, std::vector<DirectEdgeRef>, DirectEdgeHash>::iterator group = mergeEdges.find(key);
					if (group == mergeEdges.end())
						continue;

					const std::vector<DirectEdgeRef> &refs = group->second;
					for (size_t candidate = 0; candidate < refs.size() && !merged; candidate++)
					{
						const DirectEdgeRef &otherRef = refs[candidate];
						if (otherRef.poly <= static_cast<int>(poly) || consumed[otherRef.poly] ||
							otherRef.forward == forward)
							continue;

						const DirectPolygon &left = polygons[poly];
						const DirectPolygon &right = polygons[otherRef.poly];
						if (left.ownerId != right.ownerId)
							continue;
						const float normalDot = left.normal[0] * right.normal[0] +
							left.normal[1] * right.normal[1] + left.normal[2] * right.normal[2];
						if (normalDot < 0.99999f ||
							fabsf(left.planeD - right.planeD) > 0.125f ||
							fabsf(otherRef.lowY - (forward ? a[1] : b[1])) > 0.125f ||
							fabsf(otherRef.highY - (forward ? b[1] : a[1])) > 0.125f)
							continue;

						std::vector<int> boundary;
						boundary.reserve(left.verts.size() + right.verts.size() - 2);
						// Follow the left polygon after the shared edge, then
						// continue around the right polygon. The common edge is omitted.
						for (size_t step = 1; step <= left.verts.size(); step++)
							boundary.push_back(left.verts[(edge + step) % left.verts.size()]);
						for (size_t step = 1; step + 1 < right.verts.size(); step++)
							boundary.push_back(right.verts[(otherRef.edge + step + 1) % right.verts.size()]);
						RemoveCollinearDirectVertices(boundary, vertices);
						if (boundary.size() > static_cast<size_t>(settings.bspMaxPolygonVertices) || !IsConvexDirectPolygon(boundary, vertices))
							continue;

						DirectPolygon combined;
						combined.verts.swap(boundary);
						memcpy(combined.normal, left.normal, sizeof(combined.normal));
						combined.planeD = left.planeD;
						combined.area = left.area + right.area;
						combined.ownerId = left.ownerId;
						mergedPolygons.push_back(combined);
						consumed[poly] = 1;
						consumed[otherRef.poly] = 1;
						mergedCount++;
						merged = true;
					}
				}

				if (!merged && !consumed[poly])
				{
					mergedPolygons.push_back(polygons[poly]);
					consumed[poly] = 1;
				}
			}

			polygons.swap(mergedPolygons);
			if (mergedCount == 0)
				break;
		}

		// Compute the button/worldspawn upper envelope from a complete planar
		// overlay. The final edge-conformance pass below propagates every cut
		// endpoint into all polygons sharing that boundary, including neighbours
		// which were not themselves part of the button overlap.
		const float booleanVertexTolerance = settings.bspVertexTolerance > 0.001f ?
			settings.bspVertexTolerance : 0.0625f;
		if (!ApplyButtonSurfaceBoolean(polygons, vertices, geometry,
			booleanVertexTolerance, error, errorSize))
			return false;

		// Rejoin adjacent cells which were split only to classify overlap. Real
		// upper-envelope boundaries have a removed cell on one side and cannot
		// be dissolved. Edge conformance runs afterward and restores any endpoint
		// that a neighbouring polygon still needs.
		MergeButtonOverlayFragments(polygons, vertices,
			settings.bspMergePasses, settings.bspMaxPolygonVertices);

		if (polygons.empty())
			return Fail(error, errorSize, "direct generator: no valid merged floor polygons");

		// Insert the endpoints of shorter shared edges into longer neighbours.
		// When this pushes a polygon past Detour's six-vertex limit, cut it
		// across balanced interior diagonals so every shared edge has a matching
		// segment and each resulting polygon remains convex.
		if (!ConformDirectPolygonEdges(polygons, vertices, settings.bspEdgeTolerance))
			return Fail(error, errorSize, "direct generator: could not conform partial BSP edges into valid convex polygons");

		// Edge conformance inserts T-junction vertices and may split polygons.
		// Dissolve the resulting coplanar fragments, then conform once more so
		// every shared edge still has matching endpoints before adjacency.
		MergeButtonOverlayFragments(polygons, vertices,
			settings.bspMergePasses, settings.bspMaxPolygonVertices);
		if (!ConformDirectPolygonEdges(polygons, vertices, settings.bspEdgeTolerance))
			return Fail(error, errorSize, "direct generator: could not reconform merged BSP polygons");
		if (polygons.size() > 60000)
			return Fail(error, errorSize, "direct generator: conforming BSP edges exceeds Detour's single-tile polygon limit");

		// Each conforming edge now matches its neighbour exactly. Store the
		// neighbour's zero-based polygon index: dtCreateNavMeshData adds +1.
		std::unordered_map<DirectEdgeKey, std::vector<DirectEdgeRef>, DirectEdgeHash> edgeMap;
		edgeMap.reserve(polygons.size() * 2);
		for (size_t poly = 0; poly < polygons.size(); poly++)
		{
			for (size_t edge = 0; edge < polygons[poly].verts.size(); edge++)
			{
				const int from = polygons[poly].verts[edge];
				const int to = polygons[poly].verts[(edge + 1) % polygons[poly].verts.size()];
				const float *a = &vertices[from * 3];
				const float *b = &vertices[to * 3];
				bool forward = false;
				const DirectEdgeKey key = MakeDirectEdgeKey(a, b, forward);
				if (key.ax == key.bx && key.az == key.bz)
					continue;
				DirectEdgeRef ref;
				ref.poly = static_cast<int>(poly);
				ref.edge = static_cast<int>(edge);
				ref.forward = forward;
				ref.lowY = forward ? a[1] : b[1];
				ref.highY = forward ? b[1] : a[1];
				edgeMap[key].push_back(ref);
			}
		}

		std::vector<std::vector<int> > neighbours(polygons.size());
		for (size_t poly = 0; poly < polygons.size(); poly++)
			neighbours[poly].assign(polygons[poly].verts.size(), -1);
		for (std::unordered_map<DirectEdgeKey, std::vector<DirectEdgeRef>, DirectEdgeHash>::iterator
			group = edgeMap.begin(); group != edgeMap.end(); ++group)
		{
			const std::vector<DirectEdgeRef> &refs = group->second;
			for (size_t i = 0; i < refs.size(); i++)
			{
				const DirectEdgeRef &left = refs[i];
				if (neighbours[left.poly][left.edge] >= 0)
					continue;
				int best = -1;
				float bestGap = MAX_CLIMB + 1.0f;
				for (size_t j = 0; j < refs.size(); j++)
				{
					if (i == j || refs[j].poly == left.poly || refs[j].forward == left.forward ||
						neighbours[refs[j].poly][refs[j].edge] >= 0)
						continue;
					const float gap = fmaxf(fabsf(left.lowY - refs[j].lowY),
						fabsf(left.highY - refs[j].highY));
					if (gap <= MAX_CLIMB + 0.001f && gap < bestGap)
					{
						bestGap = gap;
						best = static_cast<int>(j);
					}
				}
				if (best >= 0)
				{
					const DirectEdgeRef &right = refs[best];
					neighbours[left.poly][left.edge] = right.poly;
					neighbours[right.poly][right.edge] = left.poly;
				}
			}
		}

		// Then bridge small near-coincident edge seams (for example, button tops
		// meeting worldspawn floors whose BSP vertices differ by a fraction).
		LinkNearDirectPolygonEdges(polygons, vertices, settings.bspEdgeTolerance, neighbours);
		// Link nearby lower walkable edges using coherent downward edge probes.
		LinkDirectStepEdges(polygons, vertices, settings.bspEdgeTolerance, neighbours);

		// Filter tiny isolated floor islands using true polygon area.
		const float MIN_DIRECT_COMPONENT_AREA = 0.001f;
		std::vector<unsigned char> visited(polygons.size(), 0);
		std::vector<unsigned char> keep(polygons.size(), 0);
		std::vector<int> stack;
		for (size_t seed = 0; seed < polygons.size(); seed++)
		{
			if (visited[seed])
				continue;
			stack.clear();
			visited[seed] = 1;
			stack.push_back(static_cast<int>(seed));
			float componentArea = 0.0f;
			for (size_t cursor = 0; cursor < stack.size(); cursor++)
			{
				const int poly = stack[cursor];
				componentArea += polygons[poly].area;
				for (size_t edge = 0; edge < neighbours[poly].size(); edge++)
				{
					const int next = neighbours[poly][edge];
					if (next >= 0 && !visited[next])
					{
						visited[next] = 1;
						stack.push_back(next);
					}
				}
			}
			if (componentArea >= MIN_DIRECT_COMPONENT_AREA)
			{
				for (size_t i = 0; i < stack.size(); i++)
					keep[stack[i]] = 1;
			}
		}

		std::vector<int> polyRemap(polygons.size(), -1);
		std::vector<int> vertexRemap(vertices.size() / 3, -1);
		std::vector<float> keptVertices;
		std::vector<DirectPolygon> keptPolygons;
		for (size_t poly = 0; poly < polygons.size(); poly++)
		{
			if (!keep[poly])
				continue;
			DirectPolygon kept = polygons[poly];
			for (size_t corner = 0; corner < kept.verts.size(); corner++)
			{
				const int oldVertex = kept.verts[corner];
				if (vertexRemap[oldVertex] < 0)
				{
					vertexRemap[oldVertex] = static_cast<int>(keptVertices.size() / 3);
					const float *p = &vertices[oldVertex * 3];
					keptVertices.insert(keptVertices.end(), p, p + 3);
				}
				kept.verts[corner] = vertexRemap[oldVertex];
			}
			polyRemap[poly] = static_cast<int>(keptPolygons.size());
			keptPolygons.push_back(kept);
		}

		if (keptPolygons.empty())
			return Fail(error, errorSize, "direct generator: all floor geometry was below the minimum island area");
		if (keptPolygons.size() >= 0xffff || keptVertices.size() / 3 >= 0xffff)
			return Fail(error, errorSize, "direct generator: simplified map exceeds Detour's single-tile 65535 polygon/vertex limit");

		const int nvp = DT_VERTS_PER_POLYGON;
		const int polyCount = static_cast<int>(keptPolygons.size());
		const int vertexCount = static_cast<int>(keptVertices.size() / 3);
		std::vector<unsigned short> polys(polyCount * nvp * 2, 0xffff);
		std::vector<unsigned char> areas(polyCount, AREA_STAND);
		std::vector<unsigned short> flags(polyCount, 1);
		for (size_t oldPoly = 0; oldPoly < polygons.size(); oldPoly++)
		{
			const int newPoly = polyRemap[oldPoly];
			if (newPoly < 0)
				continue;
			for (size_t edge = 0; edge < neighbours[oldPoly].size(); edge++)
			{
				const int oldNeighbour = neighbours[oldPoly][edge];
				const int newNeighbour = oldNeighbour >= 0 ? polyRemap[oldNeighbour] : -1;
				if (newNeighbour >= 0)
					polys[newPoly * nvp * 2 + nvp + edge] =
						static_cast<unsigned short>(newNeighbour);
			}
		}
		for (int poly = 0; poly < polyCount; poly++)
		{
			for (size_t corner = 0; corner < keptPolygons[poly].verts.size(); corner++)
				polys[poly * nvp * 2 + corner] =
					static_cast<unsigned short>(keptPolygons[poly].verts[corner]);
		}

		float bmin[3] = { FLT_MAX, FLT_MAX, FLT_MAX };
		float bmax[3] = { -FLT_MAX, -FLT_MAX, -FLT_MAX };
		for (size_t i = 0; i < keptVertices.size(); i += 3)
		{
			for (int axis = 0; axis < 3; axis++)
			{
				if (keptVertices[i + axis] < bmin[axis]) bmin[axis] = keptVertices[i + axis];
				if (keptVertices[i + axis] > bmax[axis]) bmax[axis] = keptVertices[i + axis];
			}
		}

		const float horizontalExtent = fmaxf(bmax[0] - bmin[0], bmax[2] - bmin[2]);
		const float verticalExtent = bmax[1] - bmin[1];
		const float cs = fmaxf(0.125f, horizontalExtent / 60000.0f);
		const float ch = fmaxf(0.125f, verticalExtent / 60000.0f);
		bmin[0] = floorf(bmin[0] / cs) * cs;
		bmin[1] = floorf(bmin[1] / ch) * ch;
		bmin[2] = floorf(bmin[2] / cs) * cs;
		bmax[0] = ceilf(bmax[0] / cs) * cs;
		bmax[1] = ceilf(bmax[1] / ch) * ch + STAND_HEIGHT;
		bmax[2] = ceilf(bmax[2] / cs) * cs;

		std::vector<unsigned short> detourVerts(vertexCount * 3);
		for (int vertex = 0; vertex < vertexCount; vertex++)
		{
			const float *p = &keptVertices[vertex * 3];
			const int x = static_cast<int>(floorf((p[0] - bmin[0]) / cs + 0.5f));
			const int y = static_cast<int>(floorf((p[1] - bmin[1]) / ch + 0.5f));
			const int z = static_cast<int>(floorf((p[2] - bmin[2]) / cs + 0.5f));
			if (x < 0 || x > 0xffff || y < 0 || y > 0xffff || z < 0 || z > 0xffff)
				return Fail(error, errorSize, "direct generator: coordinate quantization overflow");
			detourVerts[vertex * 3] = static_cast<unsigned short>(x);
			detourVerts[vertex * 3 + 1] = static_cast<unsigned short>(y);
			detourVerts[vertex * 3 + 2] = static_cast<unsigned short>(z);
		}

		dtNavMeshCreateParams params;
		memset(&params, 0, sizeof(params));
		params.verts = &detourVerts[0];
		params.vertCount = vertexCount;
		params.polys = &polys[0];
		params.polyAreas = &areas[0];
		params.polyFlags = &flags[0];
		params.polyCount = polyCount;
		params.nvp = nvp;
		params.walkableHeight = CROUCH_HEIGHT;
		params.walkableRadius = 0.0f;
		params.walkableClimb = MAX_CLIMB;
		rcVcopy(params.bmin, bmin);
		rcVcopy(params.bmax, bmax);
		params.cs = cs;
		params.ch = ch;
		params.buildBvTree = true;

		if (!dtCreateNavMeshData(&params, navDataOut, navSizeOut))
			return Fail(error, errorSize, "direct generator: Detour rejected the simplified BSP polygon mesh");
		return true;
	}


	// Independent crouch overlay. The old clipping approach repeatedly split
	// source floor polygons by ceiling fragments. This version never modifies
	// navmesh geometry: it samples fixed-size cells on already-built Detour
	// polygons and stores only complete cells which lie inside walkable space.
	struct CrouchCeiling
	{
		std::vector<DirectFootprintPoint> footprint;
		float minX, maxX, minZ, maxZ;
		float heightX, heightZ, heightOffset;
		float orientation;
	};

	typedef std::unordered_map<unsigned long long, std::vector<int> > CrouchCeilingGrid;

	typedef std::unordered_map<unsigned long long, std::vector<int> > CrouchFloorGrid;

	struct CrouchFloorPolygon
	{
		const float *vertices[DT_VERTS_PER_POLYGON];
		int vertCount;
		float minX, maxX, minZ, maxZ;
		float orientation;
		float floorX, floorZ, floorOffset;
	};

	unsigned long long CrouchCellKey(int x, int z)
	{
		return (static_cast<unsigned long long>(static_cast<unsigned int>(x)) << 32) |
			static_cast<unsigned int>(z);
	}

	float CrouchFootprintCross(const DirectFootprintPoint &a,
		const DirectFootprintPoint &b, const DirectFootprintPoint &c)
	{
		return (b.x - a.x) * (c.z - a.z) - (b.z - a.z) * (c.x - a.x);
	}

	bool BuildCrouchCeiling(const float *a, const float *b, const float *c,
		float slopeCosine, float hullRadius, CrouchCeiling &out)
	{
		const float ab[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
		const float ac[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
		const float normal[3] = {
			ab[1] * ac[2] - ab[2] * ac[1],
			ab[2] * ac[0] - ab[0] * ac[2],
			ab[0] * ac[1] - ab[1] * ac[0]
		};
		const float length = sqrtf(normal[0] * normal[0] +
			normal[1] * normal[1] + normal[2] * normal[2]);
		if (length <= 0.001f || normal[1] / length > -slopeCosine)
			return false;

		const float planeD = normal[0] * a[0] + normal[1] * a[1] + normal[2] * a[2];
		out.heightX = -normal[0] / normal[1];
		out.heightZ = -normal[2] / normal[1];
		out.heightOffset = planeD / normal[1];

		// Expand each downward-facing triangle by the player's square horizontal
		// hull. The hull is used only for the overhead test; it does not change
		// the underlying Detour polygon or allow cells outside it.
		std::vector<DirectFootprintPoint> points;
		points.reserve(12);
		const float *vertices[3] = { a, b, c };
		for (int vertex = 0; vertex < 3; vertex++)
		{
			for (int corner = 0; corner < 4; corner++)
			{
				points.push_back(DirectFootprintPoint{
					vertices[vertex][0] + ((corner & 1) ? hullRadius : -hullRadius),
					vertices[vertex][2] + ((corner & 2) ? hullRadius : -hullRadius)
				});
			}
		}

		std::sort(points.begin(), points.end(),
			[](const DirectFootprintPoint &left, const DirectFootprintPoint &right)
			{
				return left.x < right.x || (left.x == right.x && left.z < right.z);
			});

		std::vector<DirectFootprintPoint> hull;
		hull.reserve(points.size() * 2);
		for (size_t i = 0; i < points.size(); i++)
		{
			while (hull.size() >= 2 &&
				CrouchFootprintCross(hull[hull.size() - 2], hull.back(), points[i]) <= 0.00001f)
				hull.pop_back();
			hull.push_back(points[i]);
		}
		const size_t lower = hull.size();
		for (size_t i = points.size() - 1; i-- > 0;)
		{
			while (hull.size() > lower &&
				CrouchFootprintCross(hull[hull.size() - 2], hull.back(), points[i]) <= 0.00001f)
				hull.pop_back();
			hull.push_back(points[i]);
		}
		if (hull.size() > 1)
			hull.pop_back();
		if (hull.size() < 3)
			return false;

		out.footprint.swap(hull);
		out.minX = out.minZ = FLT_MAX;
		out.maxX = out.maxZ = -FLT_MAX;
		double signedArea = 0.0;
		for (size_t i = 0; i < out.footprint.size(); i++)
		{
			const DirectFootprintPoint &p = out.footprint[i];
			const DirectFootprintPoint &next = out.footprint[(i + 1) % out.footprint.size()];
			out.minX = fminf(out.minX, p.x);
			out.maxX = fmaxf(out.maxX, p.x);
			out.minZ = fminf(out.minZ, p.z);
			out.maxZ = fmaxf(out.maxZ, p.z);
			signedArea += static_cast<double>(p.x) * next.z -
				static_cast<double>(next.x) * p.z;
		}
		out.orientation = signedArea >= 0.0 ? 1.0f : -1.0f;
		return true;
	}

	bool CrouchCeilingContains(const CrouchCeiling &ceiling, float x, float z)
	{
		if (x < ceiling.minX - 0.01f || x > ceiling.maxX + 0.01f ||
			z < ceiling.minZ - 0.01f || z > ceiling.maxZ + 0.01f)
			return false;

		for (size_t i = 0; i < ceiling.footprint.size(); i++)
		{
			const DirectFootprintPoint &a = ceiling.footprint[i];
			const DirectFootprintPoint &b = ceiling.footprint[(i + 1) % ceiling.footprint.size()];
			const float cross = (b.x - a.x) * (z - a.z) -
				(b.z - a.z) * (x - a.x);
			if (ceiling.orientation * cross < -0.01f)
				return false;
		}
		return true;
	}

	bool BuildDirectCrouchOverlay(const Geometry &geometry, dtNavMesh *mesh,
		const swnav::BuildSettings &settings, swnav::BuildStats &stats,
		std::vector<std::vector<swnav::Point> > &out)
	{
		out.clear();
		if (!settings.bspCrouchEnabled || !mesh || geometry.tris.empty())
			return true;

		const float slopeCosine = cosf(settings.maxSlope * 0.01745329251994329577f);
		const float cellSize = settings.bspCrouchCellSize >= 4.0f ?
			(settings.bspCrouchCellSize <= 64.0f ? settings.bspCrouchCellSize : 64.0f) : 16.0f;
		const float hullRadius = settings.bspCrouchHullRadius >= 0.0f ?
			(settings.bspCrouchHullRadius <= 48.0f ? settings.bspCrouchHullRadius : 48.0f) : 20.0f;
		const int maxSamples = settings.bspCrouchMaxSamples > 0 ?
			(settings.bspCrouchMaxSamples <= MAX_CROUCH_SAMPLES ?
				settings.bspCrouchMaxSamples : MAX_CROUCH_SAMPLES) : 1000000;
		const int maxCandidateChecks = settings.bspCrouchMaxCandidateChecks > 0 ?
			(settings.bspCrouchMaxCandidateChecks <= MAX_CROUCH_CANDIDATE_CHECKS ?
				settings.bspCrouchMaxCandidateChecks : MAX_CROUCH_CANDIDATE_CHECKS) : 10000000;
		std::vector<CrouchCeiling> ceilings;
		CrouchCeilingGrid ceilingGrid;
		std::vector<int> broadCeilings;
		size_t gridReferences = 0;

		// Build a spatial lookup once. Ceiling fan triangles remain independent,
		// but their overlaps only affect a point query: they never split polygons
		// or create additional fragments.
		for (size_t tri = 0; tri + 2 < geometry.tris.size(); tri += 3)
		{
			const int ia = geometry.tris[tri];
			const int ib = geometry.tris[tri + 1];
			const int ic = geometry.tris[tri + 2];
			if (ia < 0 || ib < 0 || ic < 0 ||
				static_cast<size_t>(ia * 3 + 2) >= geometry.verts.size() ||
				static_cast<size_t>(ib * 3 + 2) >= geometry.verts.size() ||
				static_cast<size_t>(ic * 3 + 2) >= geometry.verts.size())
				continue;

			CrouchCeiling ceiling;
			if (!BuildCrouchCeiling(&geometry.verts[ia * 3],
				&geometry.verts[ib * 3], &geometry.verts[ic * 3],
				slopeCosine, hullRadius, ceiling))
				continue;

			if (ceilings.size() >= MAX_CROUCH_CEILINGS)
			{
				stats.crouchAbortReason = 1;
				stats.crouchCeilingCount = static_cast<int>(ceilings.size());
				return false;
			}

			const int index = static_cast<int>(ceilings.size());
			ceilings.push_back(ceiling);
			stats.crouchCeilingCount = static_cast<int>(ceilings.size());
			const int x0 = static_cast<int>(floorf(ceiling.minX / 512.0f));
			const int x1 = static_cast<int>(floorf(ceiling.maxX / 512.0f));
			const int z0 = static_cast<int>(floorf(ceiling.minZ / 512.0f));
			const int z1 = static_cast<int>(floorf(ceiling.maxZ / 512.0f));
			const long long cells = static_cast<long long>(x1 - x0 + 1) *
				static_cast<long long>(z1 - z0 + 1);
			if (cells > 256)
			{
				if (broadCeilings.size() >= MAX_CROUCH_BROAD_CEILINGS)
				{
					stats.crouchAbortReason = 2;
					return false;
				}
				broadCeilings.push_back(index);
				continue;
			}

			if (gridReferences + static_cast<size_t>(cells) > MAX_CROUCH_GRID_REFERENCES)
			{
				stats.crouchAbortReason = 3;
				return false;
			}
			for (int x = x0; x <= x1; x++)
			{
				for (int z = z0; z <= z1; z++)
				{
					ceilingGrid[CrouchCellKey(x, z)].push_back(index);
					gridReferences++;
				}
			}
		}

		if (ceilings.empty())
			return true;

		const dtMeshTile *tile = static_cast<const dtNavMesh *>(mesh)->getTile(0);
		if (!tile || !tile->header || !tile->verts || !tile->polys)
		{
			stats.crouchAbortReason = 4;
			return false;
		}

		// Cache floor polygons in a coarse spatial grid. Crouch sample cells
		// may cross several adjacent Detour polygons, so test support against
		// the union of coplanar floors instead of one polygon in isolation.
		std::vector<CrouchFloorPolygon> floorPolygons;
		std::vector<int> floorIndexByPoly(tile->header->polyCount, -1);
		CrouchFloorGrid floorGrid;
		std::vector<int> broadFloors;
		size_t floorGridReferences = 0;
		for (int polyIndex = 0; polyIndex < tile->header->polyCount; polyIndex++)
		{
			const dtPoly &poly = tile->polys[polyIndex];
			if (poly.flags == 0 || poly.getType() != DT_POLYTYPE_GROUND ||
				poly.vertCount < 3 || poly.vertCount > DT_VERTS_PER_POLYGON)
				continue;

			CrouchFloorPolygon floor;
			floor.vertCount = poly.vertCount;
			floor.minX = floor.minZ = FLT_MAX;
			floor.maxX = floor.maxZ = -FLT_MAX;
			double signedArea = 0.0;
			bool valid = true;
			for (int vertex = 0; vertex < poly.vertCount; vertex++)
			{
				const int index = poly.verts[vertex];
				if (index >= tile->header->vertCount)
				{
					valid = false;
					break;
				}
				floor.vertices[vertex] = &tile->verts[index * 3];
				const float *p = floor.vertices[vertex];
				const float *next = &tile->verts[poly.verts[(vertex + 1) % poly.vertCount] * 3];
				floor.minX = fminf(floor.minX, p[0]);
				floor.maxX = fmaxf(floor.maxX, p[0]);
				floor.minZ = fminf(floor.minZ, p[2]);
				floor.maxZ = fmaxf(floor.maxZ, p[2]);
				signedArea += static_cast<double>(p[0]) * next[2] -
					static_cast<double>(next[0]) * p[2];
			}
			if (!valid || fabs(signedArea) <= 0.001)
				continue;
			floor.orientation = signedArea > 0.0 ? 1.0f : -1.0f;

			const float *planeA = floor.vertices[0];
			float normal[3] = { 0.0f, 0.0f, 0.0f };
			bool hasFloorPlane = false;
			for (int vertex = 1; vertex + 1 < floor.vertCount; vertex++)
			{
				const float *b = floor.vertices[vertex];
				const float *c = floor.vertices[vertex + 1];
				const float ab[3] = { b[0] - planeA[0], b[1] - planeA[1], b[2] - planeA[2] };
				const float ac[3] = { c[0] - planeA[0], c[1] - planeA[1], c[2] - planeA[2] };
				normal[0] = ab[1] * ac[2] - ab[2] * ac[1];
				normal[1] = ab[2] * ac[0] - ab[0] * ac[2];
				normal[2] = ab[0] * ac[1] - ab[1] * ac[0];
				if (fabsf(normal[1]) > 0.001f)
				{
					hasFloorPlane = true;
					break;
				}
			}
			if (!hasFloorPlane)
				continue;
			const float planeD = normal[0] * planeA[0] +
				normal[1] * planeA[1] + normal[2] * planeA[2];
			floor.floorX = -normal[0] / normal[1];
			floor.floorZ = -normal[2] / normal[1];
			floor.floorOffset = planeD / normal[1];

			const int floorIndex = static_cast<int>(floorPolygons.size());
			floorIndexByPoly[polyIndex] = floorIndex;
			floorPolygons.push_back(floor);

			const int x0 = static_cast<int>(floorf(floor.minX / 512.0f));
			const int x1 = static_cast<int>(floorf(floor.maxX / 512.0f));
			const int z0 = static_cast<int>(floorf(floor.minZ / 512.0f));
			const int z1 = static_cast<int>(floorf(floor.maxZ / 512.0f));
			const long long cells = static_cast<long long>(x1 - x0 + 1) *
				static_cast<long long>(z1 - z0 + 1);
			if (cells > 256 || floorGridReferences + static_cast<size_t>(cells) > MAX_CROUCH_GRID_REFERENCES)
			{
				broadFloors.push_back(floorIndex);
				continue;
			}
			for (int x = x0; x <= x1; x++)
			{
				for (int z = z0; z <= z1; z++)
				{
					floorGrid[CrouchCellKey(x, z)].push_back(floorIndex);
					floorGridReferences++;
				}
			}
		}

		std::vector<int> floorMarks(floorPolygons.size(), -1);
		std::vector<int> floorCandidates;
		floorCandidates.reserve(broadFloors.size() + 32);
		int floorSampleMark = 0;
		auto SupportsCoplanarFloor = [&](const CrouchFloorPolygon &base,
			float x, float z) -> bool
		{
			const int mark = floorSampleMark++;
			floorCandidates.clear();
			for (size_t i = 0; i < broadFloors.size(); i++)
			{
				const int index = broadFloors[i];
				if (floorMarks[index] != mark)
				{
					floorMarks[index] = mark;
					floorCandidates.push_back(index);
				}
			}
			const int queryX = static_cast<int>(floorf(x / 512.0f));
			const int queryZ = static_cast<int>(floorf(z / 512.0f));
			CrouchFloorGrid::const_iterator bucket = floorGrid.find(CrouchCellKey(queryX, queryZ));
			if (bucket != floorGrid.end())
			{
				for (size_t i = 0; i < bucket->second.size(); i++)
				{
					const int index = bucket->second[i];
					if (floorMarks[index] != mark)
					{
						floorMarks[index] = mark;
						floorCandidates.push_back(index);
					}
				}
			}

			const float baseHeight = base.floorX * x + base.floorZ * z + base.floorOffset;
			for (size_t candidate = 0; candidate < floorCandidates.size(); candidate++)
			{
				const CrouchFloorPolygon &other = floorPolygons[floorCandidates[candidate]];
				if (x < other.minX - 0.1f || x > other.maxX + 0.1f ||
					z < other.minZ - 0.1f || z > other.maxZ + 0.1f)
					continue;
				if (fabsf(other.floorX - base.floorX) > 0.001f ||
					fabsf(other.floorZ - base.floorZ) > 0.001f)
					continue;
				const float otherHeight = other.floorX * x + other.floorZ * z + other.floorOffset;
				if (fabsf(otherHeight - baseHeight) > 0.5f)
					continue;

				bool inside = true;
				for (int edge = 0; edge < other.vertCount; edge++)
				{
					const float *a = other.vertices[edge];
					const float *b = other.vertices[(edge + 1) % other.vertCount];
					const float edgeX = b[0] - a[0];
					const float edgeZ = b[2] - a[2];
					const float cross = edgeX * (z - a[2]) - edgeZ * (x - a[0]);
					const float edgeLength = sqrtf(edgeX * edgeX + edgeZ * edgeZ);
					if (other.orientation * cross < -0.05f * edgeLength)
					{
						inside = false;
						break;
					}
				}
				if (inside)
					return true;
			}
			return false;
		};

		std::vector<int> marks(ceilings.size(), -1);
		std::vector<int> candidates;
		candidates.reserve(broadCeilings.size() + 32);
		int sampleMark = 0;
		int samples = 0;
		int candidateChecks = 0;
		auto FindCrouchClearance = [&](float x, float z, float floorHeight,
			float &clearanceOut) -> bool
		{
			const int mark = sampleMark++;
			const int queryX = static_cast<int>(floorf(x / 512.0f));
			const int queryZ = static_cast<int>(floorf(z / 512.0f));
			const unsigned long long key = CrouchCellKey(queryX, queryZ);
			candidates.clear();
			for (size_t i = 0; i < broadCeilings.size(); i++)
			{
				const int index = broadCeilings[i];
				marks[index] = mark;
				candidates.push_back(index);
			}
			CrouchCeilingGrid::const_iterator bucket = ceilingGrid.find(key);
			if (bucket != ceilingGrid.end())
			{
				for (size_t i = 0; i < bucket->second.size(); i++)
				{
					const int index = bucket->second[i];
					if (marks[index] != mark)
					{
						marks[index] = mark;
						candidates.push_back(index);
					}
				}
			}

			float nearestClearance = FLT_MAX;
			for (size_t i = 0; i < candidates.size(); i++)
			{
				if (++candidateChecks > maxCandidateChecks ||
					candidateChecks > MAX_CROUCH_CANDIDATE_CHECKS)
				{
					stats.crouchCandidateCheckCount = candidateChecks;
					stats.crouchAbortReason = 6;
					return false;
				}
				stats.crouchCandidateCheckCount = candidateChecks;
				const CrouchCeiling &ceiling = ceilings[candidates[i]];
				if (!CrouchCeilingContains(ceiling, x, z))
					continue;
				const float hullSlopeAllowance = hullRadius *
					(fabsf(ceiling.heightX) + fabsf(ceiling.heightZ));
				const float ceilingHeight = ceiling.heightX * x +
					ceiling.heightZ * z + ceiling.heightOffset - hullSlopeAllowance;
				const float clearance = ceilingHeight - floorHeight;
				if (clearance > 0.5f && clearance < nearestClearance)
					nearestClearance = clearance;
			}
			if (nearestClearance == FLT_MAX)
				return false;
			clearanceOut = nearestClearance;
			return true;
		};


		struct CrouchCell
		{
			int planeX, planeZ, planeOffset;
			int x, z;
			float floorX, floorZ, floorOffset;
		};
		std::vector<CrouchCell> acceptedCells;

		for (int polyIndex = 0; polyIndex < tile->header->polyCount; polyIndex++)
		{
			const dtPoly &poly = tile->polys[polyIndex];
			if (poly.flags == 0 || poly.getType() != DT_POLYTYPE_GROUND || poly.vertCount < 3)
				continue;

			const int supportFloorIndex = floorIndexByPoly[polyIndex];
			if (supportFloorIndex < 0)
				continue;
			const CrouchFloorPolygon &supportFloor = floorPolygons[supportFloorIndex];

			const float *polyVertices[DT_VERTS_PER_POLYGON];
			float minX = FLT_MAX, maxX = -FLT_MAX;
			float minZ = FLT_MAX, maxZ = -FLT_MAX;
			double signedArea = 0.0;
			for (int vertex = 0; vertex < poly.vertCount; vertex++)
			{
				const int index = poly.verts[vertex];
				if (index >= tile->header->vertCount)
					return false;
				polyVertices[vertex] = &tile->verts[index * 3];
				const float *p = polyVertices[vertex];
				const float *next = &tile->verts[poly.verts[(vertex + 1) % poly.vertCount] * 3];
				minX = fminf(minX, p[0]);
				maxX = fmaxf(maxX, p[0]);
				minZ = fminf(minZ, p[2]);
				maxZ = fmaxf(maxZ, p[2]);
				signedArea += static_cast<double>(p[0]) * next[2] -
					static_cast<double>(next[0]) * p[2];
			}
			if (fabs(signedArea) <= 0.001)
				continue;
			const float orientation = signedArea > 0.0 ? 1.0f : -1.0f;

			// Find a non-degenerate triangle for the polygon's floor plane.
			const float *planeA = polyVertices[0];
			float normal[3] = { 0.0f, 0.0f, 0.0f };
			bool hasFloorPlane = false;
			for (int i = 1; i + 1 < poly.vertCount; i++)
			{
				const float *b = polyVertices[i];
				const float *c = polyVertices[i + 1];
				const float ab[3] = { b[0] - planeA[0], b[1] - planeA[1], b[2] - planeA[2] };
				const float ac[3] = { c[0] - planeA[0], c[1] - planeA[1], c[2] - planeA[2] };
				normal[0] = ab[1] * ac[2] - ab[2] * ac[1];
				normal[1] = ab[2] * ac[0] - ab[0] * ac[2];
				normal[2] = ab[0] * ac[1] - ab[1] * ac[0];
				if (fabsf(normal[1]) > 0.001f)
				{
					hasFloorPlane = true;
					break;
				}
			}
			if (!hasFloorPlane)
				continue;

			const float planeD = normal[0] * planeA[0] +
				normal[1] * planeA[1] + normal[2] * planeA[2];
			const float floorX = -normal[0] / normal[1];
			const float floorZ = -normal[2] / normal[1];
			const float floorOffset = planeD / normal[1];

			const int cellX0 = static_cast<int>(floorf(minX / cellSize));
			const int cellX1 = static_cast<int>(floorf(maxX / cellSize));
			const int cellZ0 = static_cast<int>(floorf(minZ / cellSize));
			const int cellZ1 = static_cast<int>(floorf(maxZ / cellSize));

			for (int cellX = cellX0; cellX <= cellX1; cellX++)
			{
				for (int cellZ = cellZ0; cellZ <= cellZ1; cellZ++)
				{
					if (++samples > maxSamples || samples > MAX_CROUCH_SAMPLES)
					{
						stats.crouchSampleCount = samples;
						stats.crouchAbortReason = 5;
						out.clear();
						return false;
					}
					stats.crouchSampleCount = samples;

					const float x0 = cellX * cellSize;
					const float x1 = x0 + cellSize;
					const float z0 = cellZ * cellSize;
					const float z1 = z0 + cellSize;
					const float centreX = (x0 + x1) * 0.5f;
					const float centreZ = (z0 + z1) * 0.5f;

					// The cell centre must sit on this navmesh polygon.
					bool centreInside = true;
					for (int edge = 0; edge < poly.vertCount; edge++)
					{
						const float *a = polyVertices[edge];
						const float *b = polyVertices[(edge + 1) % poly.vertCount];
						const float edgeX = b[0] - a[0];
						const float edgeZ = b[2] - a[2];
						const float cross = edgeX * (centreZ - a[2]) -
							edgeZ * (centreX - a[0]);
						const float edgeLength = sqrtf(edgeX * edgeX + edgeZ * edgeZ);
						if (orientation * cross < -0.05f * edgeLength)
						{
							centreInside = false;
							break;
						}
					}
					if (!centreInside)
						continue;

					// Require coverage across the full sample cell, not just its
					// centre. This keeps the bridge footprint tight at its edges.
					// Each sample can be supported by a different adjacent floor
					// polygon if those polygons form the same coplanar floor.
					const float sampleX[9] = {
						centreX, x0, centreX, x1, centreX, x0, x1, x1, x0
					};
					const float sampleZ[9] = {
						centreZ, z0, z0, z0, z1, centreZ, centreZ, z1, z1
					};
					bool validCrouchCell = true;
					for (int sample = 0; sample < 9; sample++)
					{
						const float x = sampleX[sample];
						const float z = sampleZ[sample];
						if (!SupportsCoplanarFloor(supportFloor, x, z))
						{
							validCrouchCell = false;
							break;
						}

						const float sampleFloorHeight = floorX * x + floorZ * z + floorOffset;
						float clearance = 0.0f;
						if (!FindCrouchClearance(x, z, sampleFloorHeight, clearance))
						{
							if (stats.crouchAbortReason == 6)
							{
								out.clear();
								return false;
							}
							validCrouchCell = false;
							break;
						}
						if (clearance < settings.bspCrouchMinClearance - 0.01f ||
							clearance > settings.bspCrouchMaxClearance + 0.01f)
						{
							validCrouchCell = false;
							break;
						}
					}
					if (!validCrouchCell)
						continue;
					CrouchCell accepted;
					accepted.planeX = static_cast<int>(floorf(floorX * 1000.0f + 0.5f));
					accepted.planeZ = static_cast<int>(floorf(floorZ * 1000.0f + 0.5f));
					accepted.planeOffset = static_cast<int>(floorf(floorOffset * 10.0f + 0.5f));
					accepted.x = cellX;
					accepted.z = cellZ;
					accepted.floorX = floorX;
					accepted.floorZ = floorZ;
					accepted.floorOffset = floorOffset;
					acceptedCells.push_back(accepted);
				}
			}
		}

		// Merge adjacent sample cells only when their floor planes are coplanar.
		// Plane keys tolerate tiny BSP/Detour quantization noise (0.001 slope,
		// 0.1 unit height), while the cell grid guarantees exact shared edges.
		std::sort(acceptedCells.begin(), acceptedCells.end(),
			[](const CrouchCell &a, const CrouchCell &b)
			{
				if (a.planeX != b.planeX) return a.planeX < b.planeX;
				if (a.planeZ != b.planeZ) return a.planeZ < b.planeZ;
				if (a.planeOffset != b.planeOffset) return a.planeOffset < b.planeOffset;
				if (a.z != b.z) return a.z < b.z;
				return a.x < b.x;
			});
		acceptedCells.erase(std::unique(acceptedCells.begin(), acceptedCells.end(),
			[](const CrouchCell &a, const CrouchCell &b)
			{
				return a.planeX == b.planeX && a.planeZ == b.planeZ &&
					a.planeOffset == b.planeOffset && a.x == b.x && a.z == b.z;
			}), acceptedCells.end());

		struct CrouchRun
		{
			int planeX, planeZ, planeOffset;
			int x0, x1, z0, z1;
			float floorX, floorZ, floorOffset;
		};
		std::vector<CrouchRun> mergedRuns;
		std::map<std::tuple<int, int, int, int, int>, size_t> activeRuns;
		size_t cell = 0;
		while (cell < acceptedCells.size())
		{
			const int planeX = acceptedCells[cell].planeX;
			const int planeZ = acceptedCells[cell].planeZ;
			const int planeOffset = acceptedCells[cell].planeOffset;
			const int rowZ = acceptedCells[cell].z;
			size_t rowEnd = cell;
			while (rowEnd < acceptedCells.size() &&
				acceptedCells[rowEnd].planeX == planeX &&
				acceptedCells[rowEnd].planeZ == planeZ &&
				acceptedCells[rowEnd].planeOffset == planeOffset &&
				acceptedCells[rowEnd].z == rowZ)
				rowEnd++;

			size_t run = cell;
			while (run < rowEnd)
			{
				const int x0 = acceptedCells[run].x;
				int x1 = x0 + 1;
				const float floorX = acceptedCells[run].floorX;
				const float floorZ = acceptedCells[run].floorZ;
				const float floorOffset = acceptedCells[run].floorOffset;
				size_t next = run + 1;
				while (next < rowEnd && acceptedCells[next].x == x1)
				{
					x1++;
					next++;
				}
				const std::tuple<int, int, int, int, int> key(planeX, planeZ, planeOffset, x0, x1);
				std::map<std::tuple<int, int, int, int, int>, size_t>::iterator previous = activeRuns.find(key);
				if (previous != activeRuns.end() && mergedRuns[previous->second].z1 == rowZ)
					mergedRuns[previous->second].z1 = rowZ + 1;
				else
				{
					CrouchRun merged;
					merged.planeX = planeX; merged.planeZ = planeZ; merged.planeOffset = planeOffset;
					merged.x0 = x0; merged.x1 = x1; merged.z0 = rowZ; merged.z1 = rowZ + 1;
					merged.floorX = floorX; merged.floorZ = floorZ; merged.floorOffset = floorOffset;
					mergedRuns.push_back(merged);
					activeRuns[key] = mergedRuns.size() - 1;
				}
				run = next;
			}
			cell = rowEnd;
		}

		for (size_t i = 0; i < mergedRuns.size(); i++)
		{
			if (out.size() >= MAX_CROUCH_REGIONS)
			{
				stats.crouchAbortReason = 7;
				out.clear();
				return false;
			}
			const CrouchRun &merged = mergedRuns[i];
			const float x[4] = { merged.x0 * cellSize, merged.x1 * cellSize,
				merged.x1 * cellSize, merged.x0 * cellSize };
			const float z[4] = { merged.z0 * cellSize, merged.z0 * cellSize,
				merged.z1 * cellSize, merged.z1 * cellSize };
			std::vector<swnav::Point> polygon(4);
			for (int corner = 0; corner < 4; corner++)
			{
				const float height = merged.floorX * x[corner] +
					merged.floorZ * z[corner] + merged.floorOffset;
				const float recast[3] = { x[corner], height, z[corner] };
				polygon[corner] = ToGold(recast);
			}
			out.push_back(polygon);
		}
		stats.crouchRegionCount = static_cast<int>(out.size());
		return true;
	}


	struct DirectFloatFloorTriangle
	{
		const float *a, *b, *c;
		int ownerId;
		float minX, maxX, minZ, maxZ;
		float minHeight, maxHeight;
		float heightX, heightZ, heightOffset;
	};

	


	struct DirectObstacleEdgeRef
	{
		int obstacle;
		int edge;
		bool forward;
	};

	DirectEdgeKey MakeDirectFootprintEdgeKey(float ax, float az, float bx, float bz,
		bool &forward)
	{
		const int qax = QuantizeDirect(ax), qaz = QuantizeDirect(az);
		const int qbx = QuantizeDirect(bx), qbz = QuantizeDirect(bz);
		forward = qax < qbx || (qax == qbx && qaz < qbz);
		DirectEdgeKey key;
		if (forward)
		{
			key.ax = qax; key.az = qaz; key.bx = qbx; key.bz = qbz;
		}
		else
		{
			key.ax = qbx; key.az = qbz; key.bx = qax; key.bz = qaz;
		}
		return key;
	}

	void RemoveCollinearDirectFootprintVertices(std::vector<float> &footprint)
	{
		bool changed = true;
		while (changed && footprint.size() / 2 > 3)
		{
			changed = false;
			const size_t count = footprint.size() / 2;
			for (size_t i = 0; i < count; i++)
			{
				const size_t previous = (i + count - 1) % count;
				const size_t next = (i + 1) % count;
				const float ax = footprint[previous * 2], az = footprint[previous * 2 + 1];
				const float bx = footprint[i * 2], bz = footprint[i * 2 + 1];
				const float cx = footprint[next * 2], cz = footprint[next * 2 + 1];
				const float abx = bx - ax, abz = bz - az;
				const float bcx = cx - bx, bcz = cz - bz;
				const float cross = abx * bcz - abz * bcx;
				const float dot = abx * bcx + abz * bcz;
				const float scale = sqrtf((abx * abx + abz * abz) *
					(bcx * bcx + bcz * bcz));
				if (fabsf(cross) <= 0.001f * (scale + 1.0f) && dot >= -0.001f)
				{
					footprint.erase(footprint.begin() + i * 2,
						footprint.begin() + i * 2 + 2);
					changed = true;
					break;
				}
			}
		}
	}

	bool IsConvexDirectFootprint(const std::vector<float> &footprint)
	{
		const size_t count = footprint.size() / 2;
		if (count < 3)
			return false;
		float sign = 0.0f;
		for (size_t i = 0; i < count; i++)
		{
			const size_t next = (i + 1) % count;
			const size_t after = (i + 2) % count;
			const float ax = footprint[i * 2], az = footprint[i * 2 + 1];
			const float bx = footprint[next * 2], bz = footprint[next * 2 + 1];
			const float cx = footprint[after * 2], cz = footprint[after * 2 + 1];
			const float cross = (bx - ax) * (cz - bz) - (bz - az) * (cx - bx);
			if (fabsf(cross) <= 0.001f)
				continue;
			if (sign == 0.0f)
				sign = cross;
			else if (sign * cross < -0.001f)
				return false;
		}
		return sign != 0.0f;
	}

	bool SameFloatingObstaclePlane(const DirectObstacle &left,
		const DirectObstacle &right)
	{
		return left.ownerId == -1 && right.ownerId == -1 &&
			left.hasTopPlane && right.hasTopPlane &&
			left.hasBottomPlane && right.hasBottomPlane &&
			fabsf(left.topHeightX - right.topHeightX) <= 0.001f &&
			fabsf(left.topHeightZ - right.topHeightZ) <= 0.001f &&
			fabsf(left.topHeightOffset - right.topHeightOffset) <= 0.125f &&
			fabsf(left.bottomHeightX - right.bottomHeightX) <= 0.001f &&
			fabsf(left.bottomHeightZ - right.bottomHeightZ) <= 0.001f &&
			fabsf(left.bottomHeightOffset - right.bottomHeightOffset) <= 0.125f &&
			fabsf(left.padding - right.padding) <= 0.001f;
	}

	// Triangles from one BSP face describe one continuous floating surface.
	// Join adjacent footprints before subtraction so their fan diagonals never
	// become artificial cuts in the lower floor.
	void MergeFloatingDirectObstacles(std::vector<DirectObstacle> &obstacles,
		size_t firstObstacle, int mergePasses)
	{
		if (mergePasses < 1 || firstObstacle >= obstacles.size())
			return;

		for (int pass = 0; pass < mergePasses; pass++)
		{
			std::unordered_map<DirectEdgeKey, std::vector<DirectObstacleEdgeRef>,
				DirectEdgeHash> edges;
			edges.reserve((obstacles.size() - firstObstacle) * 2);
			for (size_t obstacle = firstObstacle; obstacle < obstacles.size(); obstacle++)
			{
				const std::vector<float> &footprint = obstacles[obstacle].footprint;
				const size_t count = footprint.size() / 2;
				for (size_t edge = 0; edge < count; edge++)
				{
					const size_t next = (edge + 1) % count;
					bool forward = false;
					const DirectEdgeKey key = MakeDirectFootprintEdgeKey(
						footprint[edge * 2], footprint[edge * 2 + 1],
						footprint[next * 2], footprint[next * 2 + 1], forward);
					if (key.ax == key.bx && key.az == key.bz)
						continue;
					DirectObstacleEdgeRef ref;
					ref.obstacle = static_cast<int>(obstacle);
					ref.edge = static_cast<int>(edge);
					ref.forward = forward;
					edges[key].push_back(ref);
				}
			}

			std::vector<unsigned char> consumed(obstacles.size(), 0);
			std::vector<DirectObstacle> merged;
			merged.reserve(obstacles.size() - firstObstacle);
			int mergedCount = 0;
			for (size_t obstacle = firstObstacle; obstacle < obstacles.size(); obstacle++)
			{
				if (consumed[obstacle])
					continue;
				bool joined = false;
				const std::vector<float> &leftFootprint = obstacles[obstacle].footprint;
				const size_t leftCount = leftFootprint.size() / 2;
				for (size_t edge = 0; edge < leftCount && !joined; edge++)
				{
					const size_t next = (edge + 1) % leftCount;
					bool forward = false;
					const DirectEdgeKey key = MakeDirectFootprintEdgeKey(
						leftFootprint[edge * 2], leftFootprint[edge * 2 + 1],
						leftFootprint[next * 2], leftFootprint[next * 2 + 1], forward);
					std::unordered_map<DirectEdgeKey,
						std::vector<DirectObstacleEdgeRef>, DirectEdgeHash>::const_iterator
						group = edges.find(key);
					if (group == edges.end())
						continue;

					for (size_t candidate = 0; candidate < group->second.size(); candidate++)
					{
						const DirectObstacleEdgeRef &otherRef = group->second[candidate];
						if (otherRef.obstacle <= static_cast<int>(obstacle) ||
							consumed[otherRef.obstacle] || otherRef.forward == forward)
							continue;
						const DirectObstacle &left = obstacles[obstacle];
						const DirectObstacle &right = obstacles[otherRef.obstacle];
						if (!SameFloatingObstaclePlane(left, right))
							continue;

						const std::vector<float> &rightFootprint = right.footprint;
						const size_t rightCount = rightFootprint.size() / 2;
						std::vector<float> boundary;
						boundary.reserve(leftCount + rightCount - 2);
						for (size_t step = 1; step <= leftCount; step++)
						{
							const size_t point = (edge + step) % leftCount;
							boundary.push_back(leftFootprint[point * 2]);
							boundary.push_back(leftFootprint[point * 2 + 1]);
						}
						for (size_t step = 1; step + 1 < rightCount; step++)
						{
							const size_t point = (static_cast<size_t>(otherRef.edge) +
								step + 1) % rightCount;
							boundary.push_back(rightFootprint[point * 2]);
							boundary.push_back(rightFootprint[point * 2 + 1]);
						}
						RemoveCollinearDirectFootprintVertices(boundary);
						if (!IsConvexDirectFootprint(boundary))
							continue;

						DirectObstacle combined = left;
						combined.footprint.swap(boundary);
						combined.minZ = fminf(left.minZ, right.minZ);
						combined.maxZ = fmaxf(left.maxZ, right.maxZ);
						merged.push_back(combined);
						consumed[obstacle] = 1;
						consumed[otherRef.obstacle] = 1;
						mergedCount++;
						joined = true;
						break;
					}
				}
				if (!joined && !consumed[obstacle])
				{
					merged.push_back(obstacles[obstacle]);
					consumed[obstacle] = 1;
				}
			}

			if (mergedCount == 0)
				break;
			obstacles.erase(obstacles.begin() + firstObstacle, obstacles.end());
			obstacles.insert(obstacles.end(), merged.begin(), merged.end());
		}
	}

	// Project raised worldspawn floor faces down and carve only where a lower
	// walkable BSP face actually overlaps within the configured vertical gap.
	void AddFloatingWorldObstacles(Geometry &geometry, float maxSlope, float floatDistance,
		int mergePasses)
	{
		if (floatDistance <= 0.0f || geometry.tris.empty())
			return;

		const size_t firstFloatingObstacle = geometry.directObstacles.size();
		const float slopeCosine = cosf(maxSlope * 0.01745329251994329577f);
		const float undersideCosine = cosf(5.0f * 0.01745329251994329577f);
		std::vector<DirectFloatFloorTriangle> floors;
		floors.reserve(geometry.tris.size() / 6);
		CrouchCeilingGrid grid;
		std::vector<int> broad;
		size_t references = 0;

		// Upward-facing walkable triangles describe first-hit surfaces.
		// Entity faces can block a beam, but only worldspawn floors are cut.
		for (size_t tri = 0; tri + 2 < geometry.tris.size(); tri += 3)
		{
			if (tri / 3 >= geometry.triOwners.size())
				continue;
			const int ia = geometry.tris[tri], ib = geometry.tris[tri + 1], ic = geometry.tris[tri + 2];
			if (ia < 0 || ib < 0 || ic < 0 ||
				static_cast<size_t>(ia * 3 + 2) >= geometry.verts.size() ||
				static_cast<size_t>(ib * 3 + 2) >= geometry.verts.size() ||
				static_cast<size_t>(ic * 3 + 2) >= geometry.verts.size())
				continue;
			const float *a = &geometry.verts[ia * 3];
			const float *b = &geometry.verts[ib * 3];
			const float *c = &geometry.verts[ic * 3];
			const float ab[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
			const float ac[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
			const float n[3] = {
				ab[1] * ac[2] - ab[2] * ac[1],
				ab[2] * ac[0] - ab[0] * ac[2],
				ab[0] * ac[1] - ab[1] * ac[0]
			};
			const float length = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
			if (length <= 0.001f || n[1] / length < slopeCosine)
				continue;

			DirectFloatFloorTriangle floor;
			floor.a = a; floor.b = b; floor.c = c;
			floor.ownerId = geometry.triOwners[tri / 3];
			floor.minX = fminf(a[0], fminf(b[0], c[0]));
			floor.maxX = fmaxf(a[0], fmaxf(b[0], c[0]));
			floor.minZ = fminf(a[2], fminf(b[2], c[2]));
			floor.maxZ = fmaxf(a[2], fmaxf(b[2], c[2]));
			floor.minHeight = fminf(a[1], fminf(b[1], c[1]));
			floor.maxHeight = fmaxf(a[1], fmaxf(b[1], c[1]));
			const float planeD = n[0] * a[0] + n[1] * a[1] + n[2] * a[2];
			floor.heightX = -n[0] / n[1];
			floor.heightZ = -n[2] / n[1];
			floor.heightOffset = planeD / n[1];

			const int index = static_cast<int>(floors.size());
			floors.push_back(floor);
			const int x0 = static_cast<int>(floorf(floor.minX / 512.0f));
			const int x1 = static_cast<int>(floorf(floor.maxX / 512.0f));
			const int z0 = static_cast<int>(floorf(floor.minZ / 512.0f));
			const int z1 = static_cast<int>(floorf(floor.maxZ / 512.0f));
			const long long cells = static_cast<long long>(x1 - x0 + 1) * (z1 - z0 + 1);
			if (cells > 256 || references + static_cast<size_t>(cells) > MAX_CROUCH_GRID_REFERENCES)
			{
				broad.push_back(index);
				continue;
			}
			for (int x = x0; x <= x1; x++)
				for (int z = z0; z <= z1; z++)
				{
					grid[CrouchCellKey(x, z)].push_back(index);
					references++;
				}
		}

		std::vector<int> marks(floors.size(), -1), candidates;
		candidates.reserve(broad.size() + 32);
		int mark = 0;

		// Each downward-facing face is a vertical cutter. Its active footprint
		// is the exact intersection with walkable floor that lies within reach;
		// one nearby corner cannot activate the rest of a large BSP triangle.
		for (size_t tri = 0; tri + 2 < geometry.tris.size(); tri += 3)
		{
			if (tri / 3 >= geometry.triOwners.size() || geometry.triOwners[tri / 3] != 0)
				continue;
			const int ia = geometry.tris[tri], ib = geometry.tris[tri + 1], ic = geometry.tris[tri + 2];
			if (ia < 0 || ib < 0 || ic < 0 ||
				static_cast<size_t>(ia * 3 + 2) >= geometry.verts.size() ||
				static_cast<size_t>(ib * 3 + 2) >= geometry.verts.size() ||
				static_cast<size_t>(ic * 3 + 2) >= geometry.verts.size())
				continue;
			const float *a = &geometry.verts[ia * 3];
			const float *b = &geometry.verts[ib * 3];
			const float *c = &geometry.verts[ic * 3];
			const float ab[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
			const float ac[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
			const float n[3] = {
				ab[1] * ac[2] - ab[2] * ac[1],
				ab[2] * ac[0] - ab[0] * ac[2],
				ab[0] * ac[1] - ab[1] * ac[0]
			};
			const float length = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
			if (length <= 0.001f || n[1] / length > -undersideCosine)
				continue;

			const float planeD = n[0] * a[0] + n[1] * a[1] + n[2] * a[2];
			const float undersideHeightX = -n[0] / n[1];
			const float undersideHeightZ = -n[2] / n[1];
			const float undersideHeightOffset = planeD / n[1];
			const float minX = fminf(a[0], fminf(b[0], c[0]));
			const float maxX = fmaxf(a[0], fmaxf(b[0], c[0]));
			const float minZ = fminf(a[2], fminf(b[2], c[2]));
			const float maxZ = fmaxf(a[2], fmaxf(b[2], c[2]));

			const int x0 = static_cast<int>(floorf(minX / 512.0f));
			const int x1 = static_cast<int>(floorf(maxX / 512.0f));
			const int z0 = static_cast<int>(floorf(minZ / 512.0f));
			const int z1 = static_cast<int>(floorf(maxZ / 512.0f));
			const long long cells = static_cast<long long>(x1 - x0 + 1) * (z1 - z0 + 1);
			candidates.clear();
			if (cells > 256)
			{
				for (size_t i = 0; i < floors.size(); i++)
					candidates.push_back(static_cast<int>(i));
			}
			else
			{
				mark++;
				for (size_t i = 0; i < broad.size(); i++)
				{
					marks[broad[i]] = mark;
					candidates.push_back(broad[i]);
				}
				for (int x = x0; x <= x1; x++)
					for (int z = z0; z <= z1; z++)
					{
						CrouchCeilingGrid::const_iterator bucket =
							grid.find(CrouchCellKey(x, z));
						if (bucket == grid.end())
							continue;
						for (size_t i = 0; i < bucket->second.size(); i++)
						{
							const int index = bucket->second[i];
							if (marks[index] != mark)
							{
								marks[index] = mark;
								candidates.push_back(index);
							}
						}
					}
			}

			for (size_t candidate = 0; candidate < candidates.size(); candidate++)
			{
				const int floorIndex = candidates[candidate];
				const DirectFloatFloorTriangle &floor = floors[floorIndex];
				if (floor.ownerId != 0)
					continue;
				if (floor.maxX < minX - 0.01f || floor.minX > maxX + 0.01f ||
					floor.maxZ < minZ - 0.01f || floor.minZ > maxZ + 0.01f)
					continue;

				double signedArea = 0.0;
				const float *floorPoints[3] = { floor.a, floor.b, floor.c };
				for (int edge = 0; edge < 3; edge++)
				{
					const float *p = floorPoints[edge];
					const float *q = floorPoints[(edge + 1) % 3];
					signedArea += static_cast<double>(p[0]) * q[2] -
						static_cast<double>(q[0]) * p[2];
				}
				if (fabs(signedArea) <= 0.001)
					continue;
				const float orientation = signedArea > 0.0 ? 1.0f : -1.0f;

				std::vector<float> overlap;
				overlap.insert(overlap.end(), a, a + 3);
				overlap.insert(overlap.end(), b, b + 3);
				overlap.insert(overlap.end(), c, c + 3);
				for (int edge = 0; edge < 3 && !overlap.empty(); edge++)
				{
					const float *p = floorPoints[edge];
					const float *q = floorPoints[(edge + 1) % 3];
					std::vector<float> clipped;
					ClipDirectPolygonHalfPlane(overlap, p[0], p[2], q[0], q[2],
						orientation, 0.0f, true, clipped);
					overlap.swap(clipped);
				}
				if (overlap.empty())
					continue;

				std::vector<float> withinReach, aboveGroundOffset;
				ClipDirectPolygonHeightPlane(overlap, floor.heightX, floor.heightZ,
					floor.heightOffset + floatDistance + 0.5f, false, withinReach);
				if (withinReach.empty())
					continue;
				ClipDirectPolygonHeightPlane(withinReach, floor.heightX, floor.heightZ,
					floor.heightOffset - DIRECT_FLOAT_NAVMESH_GROUND_OFFSET,
					true, aboveGroundOffset);
				if (aboveGroundOffset.empty())
					continue;

				std::vector<std::vector<float> > visibleFragments(1, aboveGroundOffset);
				for (size_t occluder = 0;
					occluder < candidates.size() && !visibleFragments.empty(); occluder++)
				{
					const int occluderIndex = candidates[occluder];
					if (occluderIndex == floorIndex)
						continue;
					const DirectFloatFloorTriangle &higher = floors[occluderIndex];
					if (higher.maxHeight <= floor.minHeight + 0.5f ||
						higher.minHeight > fmaxf(a[1], fmaxf(b[1], c[1])) +
							DIRECT_FLOAT_NAVMESH_GROUND_OFFSET ||
						higher.maxX < floor.minX - 0.01f ||
						higher.minX > floor.maxX + 0.01f ||
						higher.maxZ < floor.minZ - 0.01f ||
						higher.minZ > floor.maxZ + 0.01f)
						continue;

					const float *higherPoints[3] = { higher.a, higher.b, higher.c };
					double higherArea = 0.0;
					for (int edge = 0; edge < 3; edge++)
					{
						const float *p = higherPoints[edge];
						const float *q = higherPoints[(edge + 1) % 3];
						higherArea += static_cast<double>(p[0]) * q[2] -
							static_cast<double>(q[0]) * p[2];
					}
					if (fabs(higherArea) <= 0.001)
						continue;
					const float higherOrientation = higherArea > 0.0f ? 1.0f : -1.0f;

					std::vector<std::vector<float> > remaining;
					for (size_t fragment = 0; fragment < visibleFragments.size(); fragment++)
					{
						std::vector<float> higherSurface = visibleFragments[fragment];
						for (size_t vertex = 0; vertex < higherSurface.size() / 3; vertex++)
						{
							float *point = &higherSurface[vertex * 3];
							point[1] = higher.heightX * point[0] +
								higher.heightZ * point[2] + higher.heightOffset;
						}
						for (int edge = 0; edge < 3 && !higherSurface.empty(); edge++)
						{
							const float *p = higherPoints[edge];
							const float *q = higherPoints[(edge + 1) % 3];
							std::vector<float> clipped;
							ClipDirectPolygonHalfPlane(higherSurface, p[0], p[2],
								q[0], q[2], higherOrientation, 0.0f, true, clipped);
							higherSurface.swap(clipped);
						}
						if (higherSurface.empty())
						{
							remaining.push_back(visibleFragments[fragment]);
							continue;
						}

						std::vector<float> aboveCurrentFloor, belowUnderside;
						ClipDirectPolygonHeightPlane(higherSurface, floor.heightX,
							floor.heightZ, floor.heightOffset + 0.5f, true,
							aboveCurrentFloor);
						if (aboveCurrentFloor.empty())
						{
							remaining.push_back(visibleFragments[fragment]);
							continue;
						}
						ClipDirectPolygonHeightPlane(aboveCurrentFloor,
							undersideHeightX, undersideHeightZ,
							undersideHeightOffset + DIRECT_FLOAT_NAVMESH_GROUND_OFFSET,
							false, belowUnderside);
						if (belowUnderside.empty())
						{
							remaining.push_back(visibleFragments[fragment]);
							continue;
						}

						DirectObstacle hiddenMask;
						for (size_t vertex = 0; vertex < belowUnderside.size() / 3; vertex++)
						{
							hiddenMask.footprint.push_back(belowUnderside[vertex * 3]);
							hiddenMask.footprint.push_back(belowUnderside[vertex * 3 + 2]);
						}
						RemoveCollinearDirectFootprintVertices(hiddenMask.footprint);
						if (!IsConvexDirectFootprint(hiddenMask.footprint))
						{
							remaining.push_back(visibleFragments[fragment]);
							continue;
						}

						std::vector<std::vector<float> > outsideHidden;
						SubtractDirectObstacle(visibleFragments[fragment], hiddenMask,
							0.0f, outsideHidden, 0);
						remaining.insert(remaining.end(), outsideHidden.begin(),
							outsideHidden.end());
					}
					visibleFragments.swap(remaining);
				}

				for (size_t fragment = 0; fragment < visibleFragments.size(); fragment++)
				{
					const std::vector<float> &visible = visibleFragments[fragment];
					DirectObstacle obstacle;
					obstacle.minZ = fminf(a[1], fminf(b[1], c[1])) - floatDistance;
					obstacle.maxZ = fmaxf(a[1], fmaxf(b[1], c[1])) +
						DIRECT_FLOAT_NAVMESH_GROUND_OFFSET;
					obstacle.ownerId = -1;
					obstacle.padding = 0.0f;
					obstacle.hasTopPlane = true;
					obstacle.topHeightX = undersideHeightX;
					obstacle.topHeightZ = undersideHeightZ;
					obstacle.topHeightOffset = undersideHeightOffset;
					obstacle.hasBottomPlane = true;
					obstacle.bottomHeightX = floor.heightX;
					obstacle.bottomHeightZ = floor.heightZ;
					obstacle.bottomHeightOffset = floor.heightOffset;
					for (size_t vertex = 0; vertex < visible.size() / 3; vertex++)
					{
						obstacle.footprint.push_back(visible[vertex * 3]);
						obstacle.footprint.push_back(visible[vertex * 3 + 2]);
					}
					RemoveCollinearDirectFootprintVertices(obstacle.footprint);
					if (!IsConvexDirectFootprint(obstacle.footprint))
						continue;
					geometry.directObstacles.push_back(obstacle);
				}
			}
		}

		MergeFloatingDirectObstacles(geometry.directObstacles,
			firstFloatingObstacle, mergePasses);
	}

	bool PointInCrouchPolygon(const std::vector<swnav::Point> &polygon,
		const swnav::Point &point, float verticalTolerance)
	{
		if (polygon.size() < 3)
			return false;

		float sign = 0.0f;
		for (size_t i = 0; i < polygon.size(); i++)
		{
			const swnav::Point &a = polygon[i];
			const swnav::Point &b = polygon[(i + 1) % polygon.size()];
			const float cross = (b.x - a.x) * (point.y - a.y) -
				(b.y - a.y) * (point.x - a.x);
			if (fabsf(cross) <= 0.001f)
				continue;
			if (sign == 0.0f)
				sign = cross;
			else if (sign * cross < -0.001f)
				return false;
		}

		const swnav::Point &a = polygon[0];
		float nx = 0.0f, ny = 0.0f, nz = 0.0f;
		for (size_t i = 1; i + 1 < polygon.size(); i++)
		{
			const swnav::Point &b = polygon[i];
			const swnav::Point &c = polygon[i + 1];
			nx = (b.y - a.y) * (c.z - a.z) - (b.z - a.z) * (c.y - a.y);
			ny = (b.z - a.z) * (c.x - a.x) - (b.x - a.x) * (c.z - a.z);
			nz = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
			if (fabsf(nz) > 0.0001f)
				break;
		}
		if (fabsf(nz) <= 0.0001f)
			return false;
		const float expectedHeight = a.z -
			(nx * (point.x - a.x) + ny * (point.y - a.y)) / nz;
		return fabsf(expectedHeight - point.z) <= verticalTolerance;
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

	bool HullSolid(const Geometry &geometry, const swnav::Point &p)
	{
		int node = geometry.clipRoot;
		for (int visits = 0; node >= 0 && visits < MAX_CLIP_HULL_VISITS; visits++)
		{
			if (!geometry.clipNodes || node >= geometry.clipNodeCount)
				return false;
			const ClipNode &current = geometry.clipNodes[node];
			if (current.plane < 0 || current.plane >= geometry.clipPlaneCount)
				return false;
			const Plane &plane = geometry.clipPlanes[current.plane];
			const float side = plane.normal[0] * p.x + plane.normal[1] * p.y +
				plane.normal[2] * p.z - plane.dist;
			node = current.children[side >= 0.0f ? 0 : 1];
		}
		return node == CONTENTS_SOLID_LEAF;
	}

	// The inset of the obstacle whose cut made this boundary point, or -1.
	float ObstacleInset(const Geometry &geometry, const swnav::Point &p, float defaultPadding)
	{
		float rc[3];
		const float gold[3] = { p.x, p.y, p.z };
		ToRecast(gold, rc);
		float result = -1.0f;
		for (size_t i = 0; i < geometry.directObstacles.size(); i++)
		{
			const DirectObstacle &obstacle = geometry.directObstacles[i];
			const bool floating = obstacle.ownerId == -1 && obstacle.hasBottomPlane;
			if (!obstacle.carvesWorldspawn && !floating)
				continue;
			const float top = obstacle.hasTopPlane ? obstacle.topHeightX * rc[0] +
				obstacle.topHeightZ * rc[2] + obstacle.topHeightOffset : obstacle.maxZ;
			if (rc[1] > top - 0.5f || rc[1] < obstacle.minZ - STAND_HEIGHT)
				continue;
			const std::vector<float> &f = obstacle.footprint;
			const size_t count = f.size() / 2;
			if (count < 3)
				continue;
			float area = 0.0f;
			for (size_t v = 0; v < count; v++)
			{
				const size_t w = (v + 1) % count;
				area += (f[v * 2] - f[0]) * (f[w * 2 + 1] - f[1]) -
					(f[w * 2] - f[0]) * (f[v * 2 + 1] - f[1]);
			}
			const float winding = area > 0.0f ? 1.0f : -1.0f;
			float outside = -FLT_MAX;
			for (size_t v = 0; v < count; v++)
			{
				const size_t w = (v + 1) % count;
				const float dx = f[w * 2] - f[v * 2], dz = f[w * 2 + 1] - f[v * 2 + 1];
				const float length = sqrtf(dx * dx + dz * dz);
				if (length <= 0.001f)
					continue;
				const float distance = winding *
					(dz * (rc[0] - f[v * 2]) - dx * (rc[2] - f[v * 2 + 1])) / length;
				outside = distance > outside ? distance : outside;
			}
			const float padding = obstacle.padding >= 0.0f ? obstacle.padding : defaultPadding;
			if (fabsf(outside - padding) <= 1.0f && padding > result)
				result = padding;
		}
		return result;
	}

	// Splits every unlinked polygon edge into the stretches with something solid
	// behind them. The rest are ledges or seams, which need no clearance.
	void CollectWalls(const dtNavMesh &mesh, const Geometry &geometry, float defaultPadding,
		std::vector<swnav::WallSegment> &walls)
	{
		walls.clear();
		const dtMeshTile *tile = mesh.getTile(0);
		if (!tile || !tile->header)
			return;
		for (int i = 0; i < tile->header->polyCount; i++)
		{
			const dtPoly &poly = tile->polys[i];
			if (poly.vertCount < 3)
				continue;
			const swnav::Point origin = ToGold(&tile->verts[poly.verts[0] * 3]);
			double area = 0.0;
			for (int v = 0; v < poly.vertCount; v++)
			{
				const swnav::Point a = ToGold(&tile->verts[poly.verts[v] * 3]);
				const swnav::Point b = ToGold(&tile->verts[poly.verts[(v + 1) % poly.vertCount] * 3]);
				area += static_cast<double>(a.x - origin.x) * (b.y - origin.y) -
					static_cast<double>(b.x - origin.x) * (a.y - origin.y);
			}
			const float winding = area > 0.0 ? 1.0f : -1.0f;
			for (int v = 0; v < poly.vertCount; v++)
			{
				if (poly.neis[v] != 0)
					continue;
				const swnav::Point a = ToGold(&tile->verts[poly.verts[v] * 3]);
				const swnav::Point b = ToGold(&tile->verts[poly.verts[(v + 1) % poly.vertCount] * 3]);
				const float dx = b.x - a.x, dy = b.y - a.y;
				const float length = sqrtf(dx * dx + dy * dy);
				if (length <= 0.05f)
					continue;
				const float outX = dy / length * winding, outY = -dx / length * winding;
				const int pieces = static_cast<int>(ceilf(length / 8.0f));
				int runStart = 0;
				float runInset = -1.0f;
				for (int piece = 0; piece <= pieces; piece++)
				{
					float inset = -1.0f;
					if (piece < pieces)
					{
						const float t = (piece + 0.5f) / pieces;
						const swnav::Point mid = { a.x + dx * t, a.y + dy * t,
							a.z + (b.z - a.z) * t };
						inset = ObstacleInset(geometry, mid, defaultPadding);
						// Origin height of a crouched hull a step above this floor.
						const float height = mid.z + CROUCH_HEIGHT * 0.5f + STEP_HEIGHT + 0.5f;
						const swnav::Point nearSide = { mid.x + outX * 2.0f, mid.y + outY * 2.0f, height };
						const swnav::Point farSide = { mid.x + outX * 18.0f, mid.y + outY * 18.0f, height };
						if (inset < 0.0f && HullSolid(geometry, nearSide) && HullSolid(geometry, farSide))
							inset = 0.0f;
					}
					if (inset == runInset)
						continue;
					if (runInset >= 0.0f)
					{
						const float t0 = static_cast<float>(runStart) / pieces;
						const float t1 = static_cast<float>(piece) / pieces;
						const swnav::WallSegment wall = {
							{ a.x + dx * t0, a.y + dy * t0, a.z + (b.z - a.z) * t0 },
							{ a.x + dx * t1, a.y + dy * t1, a.z + (b.z - a.z) * t1 }, runInset };
						walls.push_back(wall);
					}
					runStart = piece;
					runInset = inset;
				}
			}
		}
	}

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
	NavMesh::NavMesh(void) : m_mesh(0), m_query(0), m_buildStats() {}

	NavMesh::~NavMesh(void)
	{
		Clear();
	}

	bool NavMesh::Save(const char *path, float standClearance, float crouchClearance) const
	{
		BuildSettings settings;
		settings.standClearance = standClearance;
		settings.crouchClearance = crouchClearance;
		return Save(path, settings);
	}

	bool NavMesh::Load(const char *path, float standClearance, float crouchClearance)
	{
		BuildSettings settings;
		settings.standClearance = standClearance;
		settings.crouchClearance = crouchClearance;
		return Load(path, settings);
	}

	bool NavMesh::Save(const char *path, const BuildSettings &settings) const
	{
		if (!IsLoaded() || !path)
			return false;

		const dtMeshTile *tile = static_cast<const dtNavMesh *>(m_mesh)->getTile(0);
		if (!tile || !tile->header || !tile->data || tile->dataSize <= 0)
			return false;

		const unsigned int magic = 0x4D4E5753; // "SWNM"
		const unsigned int version = 63;
		const unsigned int settingsHash = BuildSettingsHash(settings);
		FILE *file = 0;
#if defined(_MSC_VER)
		fopen_s(&file, path, "wb");
#else
		file = fopen(path, "wb");
#endif
		if (!file)
			return false;

		const unsigned int regionCount = static_cast<unsigned int>(m_crouchPolygons.size());
		bool ok = regionCount <= MAX_CROUCH_REGIONS &&
			fwrite(&magic, sizeof(magic), 1, file) == 1 &&
			fwrite(&version, sizeof(version), 1, file) == 1 &&
			fwrite(&settingsHash, sizeof(settingsHash), 1, file) == 1 &&
			fwrite(&tile->dataSize, sizeof(tile->dataSize), 1, file) == 1 &&
			fwrite(tile->data, 1, tile->dataSize, file) == (size_t)tile->dataSize &&
			fwrite(&regionCount, sizeof(regionCount), 1, file) == 1;
		for (size_t i = 0; ok && i < m_crouchPolygons.size(); i++)
		{
			const std::vector<Point> &polygon = m_crouchPolygons[i];
			ok = polygon.size() == 4 &&
				fwrite(&polygon[0], sizeof(Point), polygon.size(), file) == polygon.size();
		}
		const unsigned int waterCount = static_cast<unsigned int>(m_deepWater.size());
		ok = ok && fwrite(&waterCount, sizeof(waterCount), 1, file) == 1 &&
			(!waterCount || fwrite(&m_deepWater[0], sizeof(Point), waterCount, file) == waterCount);
		const unsigned int wallCount = static_cast<unsigned int>(m_walls.size());
		ok = ok && fwrite(&wallCount, sizeof(wallCount), 1, file) == 1 &&
			(!wallCount || fwrite(&m_walls[0], sizeof(WallSegment), wallCount, file) == wallCount);
		fclose(file);
		return ok;
	}

	bool NavMesh::Load(const char *path, const BuildSettings &settings)
	{
		Clear();
		if (!path)
			return false;

		FILE *file = 0;
#if defined(_MSC_VER)
		fopen_s(&file, path, "rb");
#else
		file = fopen(path, "rb");
#endif
		if (!file)
			return false;

		unsigned int magic = 0, version = 0, savedSettingsHash = 0;
		unsigned int regionCount = 0;
		int dataSize = 0;
		bool ok = fread(&magic, sizeof(magic), 1, file) == 1 &&
			fread(&version, sizeof(version), 1, file) == 1 &&
			fread(&savedSettingsHash, sizeof(savedSettingsHash), 1, file) == 1 &&
			fread(&dataSize, sizeof(dataSize), 1, file) == 1 &&
			magic == 0x4D4E5753 && version == 63 &&
			savedSettingsHash == BuildSettingsHash(settings) &&
			dataSize > 0 && dataSize <= 64 * 1024 * 1024;

		unsigned char *data = ok ? (unsigned char *)dtAlloc(dataSize, DT_ALLOC_PERM) : 0;
		if (ok && (!data || fread(data, 1, dataSize, file) != (size_t)dataSize))
			ok = false;

		std::vector<std::vector<Point> > loadedRegions;
		if (ok && fread(&regionCount, sizeof(regionCount), 1, file) != 1)
			ok = false;
		if (ok && regionCount > MAX_CROUCH_REGIONS)
			ok = false;
		for (unsigned int i = 0; ok && i < regionCount; i++)
		{
			std::vector<Point> polygon(4);
			if (fread(&polygon[0], sizeof(Point), polygon.size(), file) != polygon.size())
			{
				ok = false;
				break;
			}
			for (size_t vertex = 0; vertex < polygon.size(); vertex++)
			{
				const Point &p = polygon[vertex];
				if (p.x != p.x || p.y != p.y || p.z != p.z ||
					fabsf(p.x) > 32768.0f || fabsf(p.y) > 32768.0f || fabsf(p.z) > 32768.0f)
					ok = false;
			}
			if (ok)
				loadedRegions.push_back(polygon);
		}
		std::vector<Point> loadedWater;
		unsigned int waterCount = 0;
		ok = ok && fread(&waterCount, sizeof(waterCount), 1, file) == 1 &&
			waterCount <= 131072 && waterCount % 2 == 0;
		if (ok && waterCount)
		{
			loadedWater.resize(waterCount);
			ok = fread(&loadedWater[0], sizeof(Point), waterCount, file) == waterCount;
		}
		std::vector<WallSegment> loadedWalls;
		unsigned int wallCount = 0;
		ok = ok && fread(&wallCount, sizeof(wallCount), 1, file) == 1 && wallCount <= 1048576;
		if (ok && wallCount)
		{
			loadedWalls.resize(wallCount);
			ok = fread(&loadedWalls[0], sizeof(WallSegment), wallCount, file) == wallCount;
		}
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
		m_crouchPolygons.swap(loadedRegions);
		m_deepWater.swap(loadedWater);
		m_walls.swap(loadedWalls);
		RebuildCrouchLookup();
		RebuildJumpLinks();
		return true;
	}


	static int QuantizeNavDebug(float value, float scale)
	{
		const float scaled = value * scale;
		return static_cast<int>(scaled >= 0.0f ? scaled + 0.5f : scaled - 0.5f);
	}

	struct NavDebugBounds
	{
		float minimum[3], maximum[3];
	};

	static bool NavDebugBoundsOverlap(const NavDebugBounds &a, const NavDebugBounds &b)
	{
		for (int axis = 0; axis < 3; axis++)
			if (a.maximum[axis] < b.minimum[axis] || a.minimum[axis] > b.maximum[axis])
				return false;
		return true;
	}

	// Clip an axis-aligned region to one side of a GoldSrc BSP plane.
	// Child zero is the front half-space (normal dot point >= dist).
	static bool ClipNavDebugBounds(const NavDebugBounds &input, const Plane &plane,
		bool front, NavDebugBounds &output)
	{
		static const int edges[12][2] = {
			{ 0, 1 }, { 0, 2 }, { 0, 4 }, { 1, 3 }, { 1, 5 }, { 2, 3 },
			{ 2, 6 }, { 3, 7 }, { 4, 5 }, { 4, 6 }, { 5, 7 }, { 6, 7 }
		};
		float corners[8][3], distances[8];
		for (int corner = 0; corner < 8; corner++)
		{
			for (int axis = 0; axis < 3; axis++)
				corners[corner][axis] = (corner & (1 << axis)) ?
					input.maximum[axis] : input.minimum[axis];
			distances[corner] = plane.normal[0] * corners[corner][0] +
				plane.normal[1] * corners[corner][1] +
				plane.normal[2] * corners[corner][2] - plane.dist;
		}
		int pointCount = 0;
		float pointMinimum[3] = { FLT_MAX, FLT_MAX, FLT_MAX };
		float pointMaximum[3] = { -FLT_MAX, -FLT_MAX, -FLT_MAX };
		for (int corner = 0; corner < 8; corner++)
		{
			const bool inside = front ? distances[corner] >= -0.001f :
				distances[corner] <= 0.001f;
			if (!inside) continue;
			pointCount++;
			for (int axis = 0; axis < 3; axis++)
			{
				pointMinimum[axis] = fminf(pointMinimum[axis], corners[corner][axis]);
				pointMaximum[axis] = fmaxf(pointMaximum[axis], corners[corner][axis]);
			}
		}
		for (int edge = 0; edge < 12; edge++)
		{
			const int a = edges[edge][0], b = edges[edge][1];
			const float da = distances[a], db = distances[b];
			if (!((da < -0.001f && db > 0.001f) ||
				(da > 0.001f && db < -0.001f)))
				continue;
			const float t = da / (da - db);
			pointCount++;
			for (int axis = 0; axis < 3; axis++)
			{
				const float value = corners[a][axis] +
					(corners[b][axis] - corners[a][axis]) * t;
				pointMinimum[axis] = fminf(pointMinimum[axis], value);
				pointMaximum[axis] = fmaxf(pointMaximum[axis], value);
			}
		}
		if (!pointCount) return false;
		for (int axis = 0; axis < 3; axis++)
		{
			output.minimum[axis] = pointMinimum[axis];
			output.maximum[axis] = pointMaximum[axis];
		}
		return true;
	}

	bool NavMesh::SaveDebugText(const char *path, const char *mapName,
		const unsigned char *bsp, int size, const BuildSettings &settings,
		const int *markedPolygonIndices, int markerCount,
		int *wallCount, int *obstacleCount, char *error, int errorSize) const
	{
		if (wallCount) *wallCount = 0;
		if (obstacleCount) *obstacleCount = 0;
		if (!IsLoaded() || !path || !path[0] || !bsp || size < static_cast<int>(sizeof(Header)))
			return Fail(error, errorSize, "debug export: navmesh or BSP unavailable");
		if (!markedPolygonIndices || markerCount <= 0)
			return Fail(error, errorSize, "debug export: mark at least one polygon first");

		Header header;
		memcpy(&header, bsp, sizeof(Header));
		if (header.version != 30)
			return Fail(error, errorSize, "debug export: not a version 30 BSP");
		for (int lump = 0; lump < LUMP_COUNT; lump++)
		{
			if (header.lumps[lump].offset < 0 || header.lumps[lump].length < 0 ||
				header.lumps[lump].offset > size - header.lumps[lump].length)
				return Fail(error, errorSize, "debug export: BSP lump out of bounds");
		}

		// Use the same BSP face extraction and entity transforms as the direct generator.
		Geometry geometry;
		const float noOffset[3] = { 0.0f, 0.0f, 0.0f };
		AddModel(bsp, header, 0, noOffset, geometry);
		AddWaterModel(bsp, header, 0, noOffset, false, geometry);
		AddSolidEntities(bsp, header, geometry, true);
		if (settings.bspFloatDistance > 0.0f)
			AddFloatingWorldObstacles(geometry, settings.maxSlope,
				settings.bspFloatDistance, settings.bspMergePasses);

		const dtNavMesh *mesh = static_cast<const dtNavMesh *>(m_mesh);
		struct DumpTile { const dtMeshTile *tile; int offset; };
		std::vector<DumpTile> tiles;
		std::unordered_map<dtPolyRef, int> polygonIds;
		std::vector<const dtPoly *> polygonPointers;
		std::vector<const dtMeshTile *> polygonOwners;
		int polygonTotal = 0;
		float minimum[3] = { FLT_MAX, FLT_MAX, FLT_MAX };
		float maximum[3] = { -FLT_MAX, -FLT_MAX, -FLT_MAX };
		for (int tileIndex = 0; tileIndex < mesh->getMaxTiles(); tileIndex++)
		{
			const dtMeshTile *tile = mesh->getTile(tileIndex);
			if (!tile || !tile->header) continue;
			DumpTile entry = { tile, polygonTotal };
			tiles.push_back(entry);
			const dtPolyRef base = mesh->getPolyRefBase(tile);
			for (int polyIndex = 0; polyIndex < tile->header->polyCount; polyIndex++)
			{
				const dtPolyRef polyRef = base | static_cast<dtPolyRef>(polyIndex);
				polygonIds[polyRef] = polygonTotal + polyIndex;
				const dtPoly &poly = tile->polys[polyIndex];
				polygonPointers.push_back(&poly);
				polygonOwners.push_back(tile);
				if (poly.getType() != DT_POLYTYPE_GROUND || !tile->verts) continue;
				for (int vertex = 0; vertex < poly.vertCount; vertex++)
				{
					const Point point = ToGold(&tile->verts[poly.verts[vertex] * 3]);
					const float values[3] = { point.x, point.y, point.z };
					for (int axis = 0; axis < 3; axis++)
					{
						minimum[axis] = fminf(minimum[axis], values[axis]);
						maximum[axis] = fmaxf(maximum[axis], values[axis]);
					}
				}
			}
			polygonTotal += tile->header->polyCount;
		}
		// Union the three-link Detour neighbourhood around every marked polygon.
		const int neighborSteps = 3;
		std::vector<unsigned char> selectedPolygons(polygonTotal, 0);
		std::vector<int> polygonDepth(polygonTotal, -1);
		std::vector<int> pendingPolygons;
		for (int marker = 0; marker < markerCount; marker++)
		{
			const int polygon = markedPolygonIndices[marker];
			if (polygon < 0 || polygon >= polygonTotal)
				return Fail(error, errorSize, "debug export: a marker refers to an invalid polygon");
			if (polygonDepth[polygon] < 0)
			{
				polygonDepth[polygon] = 0;
				selectedPolygons[polygon] = 1;
				pendingPolygons.push_back(polygon);
			}
		}
		for (size_t cursor = 0; cursor < pendingPolygons.size(); cursor++)
		{
			const int current = pendingPolygons[cursor];
			if (polygonDepth[current] >= neighborSteps) continue;
			const dtPoly *poly = polygonPointers[current];
			const dtMeshTile *tile = polygonOwners[current];
			if (!poly || !tile || !tile->links) continue;
			for (unsigned int linkIndex = poly->firstLink;
				linkIndex != DT_NULL_LINK && linkIndex < static_cast<unsigned int>(tile->header->maxLinkCount);
				linkIndex = tile->links[linkIndex].next)
			{
				const dtLink &link = tile->links[linkIndex];
				if (!link.ref) continue;
				const std::unordered_map<dtPolyRef, int>::const_iterator target = polygonIds.find(link.ref);
				if (target == polygonIds.end() || polygonDepth[target->second] >= 0) continue;
				polygonDepth[target->second] = polygonDepth[current] + 1;
				selectedPolygons[target->second] = 1;
				pendingPolygons.push_back(target->second);
			}
		}
		int selectedPolygonCount = 0;
		NavDebugBounds localBounds = { { FLT_MAX, FLT_MAX, FLT_MAX },
			{ -FLT_MAX, -FLT_MAX, -FLT_MAX } };
		for (int polygon = 0; polygon < polygonTotal; polygon++)
		{
			if (!selectedPolygons[polygon]) continue;
			selectedPolygonCount++;
			const dtPoly *poly = polygonPointers[polygon];
			const dtMeshTile *tile = polygonOwners[polygon];
			if (!poly || !tile || !tile->verts) continue;
			for (int vertex = 0; vertex < poly->vertCount; vertex++)
			{
				const Point point = ToGold(&tile->verts[poly->verts[vertex] * 3]);
				const float values[3] = { point.x, point.y, point.z };
				for (int axis = 0; axis < 3; axis++)
				{
					localBounds.minimum[axis] = fminf(localBounds.minimum[axis], values[axis]);
					localBounds.maximum[axis] = fmaxf(localBounds.maximum[axis], values[axis]);
				}
			}
		}
		if (!selectedPolygonCount || localBounds.minimum[0] == FLT_MAX)
			return Fail(error, errorSize, "debug export: marked polygon neighbourhood is empty");

		// Keep nearby BSP and collision data within a small spatial context.
		NavDebugBounds contextBounds = localBounds;
		contextBounds.minimum[0] -= 64.0f; contextBounds.maximum[0] += 64.0f;
		contextBounds.minimum[1] -= 64.0f; contextBounds.maximum[1] += 64.0f;
		contextBounds.minimum[2] -= 96.0f; contextBounds.maximum[2] += 96.0f;

		std::vector<unsigned char> includeWalls(geometry.walls.size(), 0);
		std::vector<unsigned char> includeObstacles(geometry.directObstacles.size(), 0);
		std::vector<unsigned char> includeCrouch(m_crouchPolygons.size(), 0);
		std::vector<unsigned char> includeJumps(m_jumpLinks.size(), 0);
		std::vector<unsigned char> includeDeep(m_deepWater.size() / 2, 0);
		int walls = 0, obstacles = 0, crouchCount = 0, jumpCount = 0, deepCount = 0;
		for (size_t i = 0; i < geometry.walls.size(); i++)
		{
			const DebugWall &wall = geometry.walls[i];
			NavDebugBounds bounds = { { FLT_MAX, FLT_MAX, FLT_MAX },
				{ -FLT_MAX, -FLT_MAX, -FLT_MAX } };
			const size_t count = wall.vertices.size() / 3;
			for (size_t vertex = 0; vertex < count; vertex++)
				for (int axis = 0; axis < 3; axis++)
				{
					const float value = wall.vertices[vertex * 3 + axis];
					bounds.minimum[axis] = fminf(bounds.minimum[axis], value);
					bounds.maximum[axis] = fmaxf(bounds.maximum[axis], value);
				}
			if (count && NavDebugBoundsOverlap(bounds, contextBounds))
			{
				includeWalls[i] = 1;
				walls++;
			}
		}
		for (size_t i = 0; i < geometry.directObstacles.size(); i++)
		{
			const DirectObstacle &obstacle = geometry.directObstacles[i];
			NavDebugBounds bounds = { { FLT_MAX, FLT_MAX, obstacle.minZ },
				{ -FLT_MAX, -FLT_MAX, obstacle.maxZ } };
			for (size_t vertex = 0; vertex < obstacle.footprint.size(); vertex += 2)
			{
				const float x = obstacle.footprint[vertex];
				const float y = -obstacle.footprint[vertex + 1];
				bounds.minimum[0] = fminf(bounds.minimum[0], x);
				bounds.maximum[0] = fmaxf(bounds.maximum[0], x);
				bounds.minimum[1] = fminf(bounds.minimum[1], y);
				bounds.maximum[1] = fmaxf(bounds.maximum[1], y);
			}
			if (obstacle.footprint.size() >= 6 && NavDebugBoundsOverlap(bounds, contextBounds))
			{
				includeObstacles[i] = 1;
				obstacles++;
			}
		}
		for (size_t i = 0; i < m_crouchPolygons.size(); i++)
		{
			NavDebugBounds bounds = { { FLT_MAX, FLT_MAX, FLT_MAX },
				{ -FLT_MAX, -FLT_MAX, -FLT_MAX } };
			const std::vector<Point> &polygon = m_crouchPolygons[i];
			for (size_t vertex = 0; vertex < polygon.size(); vertex++)
			{
				const float values[3] = { polygon[vertex].x, polygon[vertex].y, polygon[vertex].z };
				for (int axis = 0; axis < 3; axis++)
				{
					bounds.minimum[axis] = fminf(bounds.minimum[axis], values[axis]);
					bounds.maximum[axis] = fmaxf(bounds.maximum[axis], values[axis]);
				}
			}
			if (!polygon.empty() && NavDebugBoundsOverlap(bounds, contextBounds))
			{
				includeCrouch[i] = 1;
				crouchCount++;
			}
		}
		for (size_t i = 0; i < m_jumpLinks.size(); i++)
		{
			const int source = m_jumpLinks[i].sourcePolygonIndex;
			if (source >= 0 && source < polygonTotal && selectedPolygons[source])
			{
				includeJumps[i] = 1;
				jumpCount++;
			}
		}
		for (size_t i = 0; i + 1 < m_deepWater.size(); i += 2)
		{
			const Point &a = m_deepWater[i], &b = m_deepWater[i + 1];
			NavDebugBounds bounds = { { fminf(a.x, b.x), fminf(a.y, b.y), fminf(a.z, b.z) },
				{ fmaxf(a.x, b.x), fmaxf(a.y, b.y), fmaxf(a.z, b.z) } };
			if (NavDebugBoundsOverlap(bounds, contextBounds))
			{
				includeDeep[i / 2] = 1;
				deepCount++;
			}
		}

		FILE *file = 0;
#if defined(_MSC_VER)
		fopen_s(&file, path, "wb");
#else
		file = fopen(path, "wb");
#endif
		if (!file)
			return Fail(error, errorSize, "debug export: cannot open output file");
		bool ok = fprintf(file, "NVT3|%s|16|%d|%d|%d|%d|%d|%d|%d|%d|%d\n",
			mapName ? mapName : "?", polygonTotal, selectedPolygonCount, walls, obstacles,
			crouchCount, jumpCount, deepCount, markerCount, neighborSteps) >= 0;
		if (ok)
			ok = fprintf(file, "B|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d\n",
				settings.generatorMode, QuantizeNavDebug(settings.maxSlope, 1000.0f),
				QuantizeNavDebug(settings.bspVertexTolerance, 16.0f),
				QuantizeNavDebug(settings.bspEdgeTolerance, 16.0f),
				QuantizeNavDebug(settings.bspObstaclePadding, 16.0f),
				QuantizeNavDebug(settings.bspFloatDistance, 16.0f),
				settings.bspMergePasses, settings.bspMaxPolygonVertices,
				settings.bspCrouchEnabled, QuantizeNavDebug(settings.bspCrouchCellSize, 16.0f),
				QuantizeNavDebug(settings.bspCrouchHullRadius, 16.0f),
				QuantizeNavDebug(settings.bspCrouchMinClearance, 16.0f),
				QuantizeNavDebug(settings.bspCrouchMaxClearance, 16.0f),
				settings.bspCrouchMaxSamples, settings.bspCrouchMaxCandidateChecks) >= 0;
		if (ok)
			ok = fprintf(file, "R|%d,%d,%d|%d,%d,%d\n",
				QuantizeNavDebug(contextBounds.minimum[0], 16.0f),
				QuantizeNavDebug(contextBounds.minimum[1], 16.0f),
				QuantizeNavDebug(contextBounds.minimum[2], 16.0f),
				QuantizeNavDebug(contextBounds.maximum[0], 16.0f),
				QuantizeNavDebug(contextBounds.maximum[1], 16.0f),
				QuantizeNavDebug(contextBounds.maximum[2], 16.0f)) >= 0;

		// P records preserve every polygon and every portal edge, including partial-edge limits.
		for (size_t tileNumber = 0; ok && tileNumber < tiles.size(); tileNumber++)
		{
			const dtMeshTile *tile = tiles[tileNumber].tile;
			const int offset = tiles[tileNumber].offset;
			const dtPolyRef base = mesh->getPolyRefBase(tile);
			for (int polyIndex = 0; ok && polyIndex < tile->header->polyCount; polyIndex++)
			{
				const dtPoly &poly = tile->polys[polyIndex];
				const int globalIndex = offset + polyIndex;
				if (globalIndex < 0 || globalIndex >= polygonTotal || !selectedPolygons[globalIndex])
					continue;
				const char type = poly.getType() == DT_POLYTYPE_GROUND ? 'G' : 'O';
				ok = fprintf(file, "P|%d|%c|%u|%u|%u|", globalIndex, type,
					static_cast<unsigned int>(poly.getArea()),
					static_cast<unsigned int>(poly.flags),
					static_cast<unsigned int>(poly.vertCount)) >= 0;
				for (int vertex = 0; ok && vertex < poly.vertCount; vertex++)
				{
					const Point point = ToGold(&tile->verts[poly.verts[vertex] * 3]);
					ok = fprintf(file, "%s%d,%d,%d", vertex ? ";" : "",
						QuantizeNavDebug(point.x, 16.0f),
						QuantizeNavDebug(point.y, 16.0f),
						QuantizeNavDebug(point.z, 16.0f)) >= 0;
				}
				if (ok) ok = fputc('|', file) != EOF;
				bool firstLink = true;
				for (unsigned int linkIndex = poly.firstLink;
					ok && linkIndex != DT_NULL_LINK && linkIndex < static_cast<unsigned int>(tile->header->maxLinkCount);
					linkIndex = tile->links[linkIndex].next)
				{
					const dtLink &link = tile->links[linkIndex];
					if (!link.ref) continue;
					std::unordered_map<dtPolyRef, int>::const_iterator target = polygonIds.find(link.ref);
					const int targetId = target == polygonIds.end() ? -1 : target->second;
					ok = fprintf(file, "%s%u,%d,%u,%u", firstLink ? "" : ";",
						static_cast<unsigned int>(link.edge), targetId,
						static_cast<unsigned int>(link.bmin),
						static_cast<unsigned int>(link.bmax)) >= 0;
					firstLink = false;
				}
				if (ok && firstLink) ok = fputc('-', file) != EOF;
				if (ok) ok = fputc('\n', file) != EOF;
			}
		}

		// W records are source BSP wall faces, kept as one polygon (not fan triangles).
		for (size_t wallIndex = 0; ok && wallIndex < geometry.walls.size(); wallIndex++)
		{
			if (!includeWalls[wallIndex]) continue;
			const DebugWall &wall = geometry.walls[wallIndex];
			const size_t count = wall.vertices.size() / 3;
			ok = fprintf(file, "W|%d|%u|%d,%d,%d|", wall.ownerId,
				static_cast<unsigned int>(count),
				QuantizeNavDebug(wall.normal[0], 1000000.0f),
				QuantizeNavDebug(wall.normal[1], 1000000.0f),
				QuantizeNavDebug(wall.normal[2], 1000000.0f)) >= 0;
			for (size_t vertex = 0; ok && vertex < count; vertex++)
				ok = fprintf(file, "%s%d,%d,%d", vertex ? ";" : "",
					QuantizeNavDebug(wall.vertices[vertex * 3], 16.0f),
					QuantizeNavDebug(wall.vertices[vertex * 3 + 1], 16.0f),
					QuantizeNavDebug(wall.vertices[vertex * 3 + 2], 16.0f)) >= 0;
			if (ok) ok = fputc('\n', file) != EOF;
		}
		// O records represent solid brush volumes, including invisible trigger-only blockers.
		for (size_t obstacleIndex = 0; ok && obstacleIndex < geometry.directObstacles.size(); obstacleIndex++)
		{
			if (!includeObstacles[obstacleIndex]) continue;
			const DirectObstacle &obstacle = geometry.directObstacles[obstacleIndex];
			const size_t count = obstacle.footprint.size() / 2;
			ok = fprintf(file, "O|%d|%d|%d|%u|", obstacle.ownerId,
				QuantizeNavDebug(obstacle.minZ, 16.0f),
				QuantizeNavDebug(obstacle.maxZ, 16.0f),
				static_cast<unsigned int>(count)) >= 0;
			for (size_t vertex = 0; ok && vertex < count; vertex++)
				ok = fprintf(file, "%s%d,%d", vertex ? ";" : "",
					QuantizeNavDebug(obstacle.footprint[vertex * 2], 16.0f),
					QuantizeNavDebug(-obstacle.footprint[vertex * 2 + 1], 16.0f)) >= 0;
			if (ok) ok = fputc('\n', file) != EOF;
		}

		// Export only clip-hull branches intersecting the marker bounds.
		// Child -999 denotes an omitted branch; other negative values are CONTENTS.
		int modelCount = 0, clipNodeCount = 0, planeCount = 0;
		const Model *models = LumpData<Model>(bsp, header, LUMP_MODELS, modelCount);
		const ClipNode *clipNodes = LumpData<ClipNode>(bsp, header, LUMP_CLIPNODES, clipNodeCount);
		const Plane *planes = LumpData<Plane>(bsp, header, LUMP_PLANES, planeCount);
		struct ClipDumpNode { int hull, index, plane, front, back; };
		struct ClipPending { int hull, index; NavDebugBounds bounds; };
		std::vector<ClipDumpNode> clipDumpNodes;
		std::unordered_set<unsigned long long> seenClipNodes;
		std::unordered_set<int> seenClipPlanes;
		if (modelCount > 0)
		{
			for (int hull = 1; hull <= 3 && ok; hull++)
			{
				const int root = models[0].headNode[hull];
				ok = fprintf(file, "H|%d|%d\n", hull, root) >= 0;
				std::vector<ClipPending> pending;
				if (root >= 0)
				{
					ClipPending first = { hull, root, contextBounds };
					pending.push_back(first);
				}
				while (ok && !pending.empty())
				{
					const ClipPending current = pending.back(); pending.pop_back();
					const unsigned long long key = (static_cast<unsigned long long>(current.hull) << 32) |
						static_cast<unsigned int>(current.index);
					if (seenClipNodes.find(key) != seenClipNodes.end()) continue;
					if (current.index < 0 || current.index >= clipNodeCount) { ok = false; break; }
					seenClipNodes.insert(key);
					const ClipNode &node = clipNodes[current.index];
					if (node.plane < 0 || node.plane >= planeCount) { ok = false; break; }
					NavDebugBounds frontBounds, backBounds;
					const bool hasFront = ClipNavDebugBounds(current.bounds, planes[node.plane], true, frontBounds);
					const bool hasBack = ClipNavDebugBounds(current.bounds, planes[node.plane], false, backBounds);
					int front = -999, back = -999;
					if (hasFront)
					{
						front = static_cast<int>(node.children[0]);
						if (front >= 0)
						{
							ClipPending next = { hull, front, frontBounds };
							pending.push_back(next);
						}
					}
					if (hasBack)
					{
						back = static_cast<int>(node.children[1]);
						if (back >= 0)
						{
							ClipPending next = { hull, back, backBounds };
							pending.push_back(next);
						}
					}
					ClipDumpNode entry = { hull, current.index, node.plane, front, back };
					clipDumpNodes.push_back(entry);
					seenClipPlanes.insert(node.plane);
				}
			}
		}
		std::vector<int> clipPlaneIds(seenClipPlanes.begin(), seenClipPlanes.end());
		std::sort(clipPlaneIds.begin(), clipPlaneIds.end());
		for (size_t planeIndex = 0; ok && planeIndex < clipPlaneIds.size(); planeIndex++)
		{
			const int planeId = clipPlaneIds[planeIndex];
			const Plane &value = planes[planeId];
			ok = fprintf(file, "N|%d|%d,%d,%d,%d|%d\n", planeId,
				QuantizeNavDebug(value.normal[0], 1000000.0f),
				QuantizeNavDebug(value.normal[1], 1000000.0f),
				QuantizeNavDebug(value.normal[2], 1000000.0f),
				QuantizeNavDebug(value.dist, 16.0f), value.type) >= 0;
		}
		for (size_t node = 0; ok && node < clipDumpNodes.size(); node++)
		{
			const ClipDumpNode &value = clipDumpNodes[node];
			ok = fprintf(file, "X|%d|%d|%d|%d|%d\n", value.hull,
				value.index, value.plane, value.front, value.back) >= 0;
		}

		for (size_t region = 0; ok && region < m_crouchPolygons.size(); region++)
		{
			if (!includeCrouch[region]) continue;
			const std::vector<Point> &polygon = m_crouchPolygons[region];
			ok = fprintf(file, "C|%u|%u|", static_cast<unsigned int>(region),
				static_cast<unsigned int>(polygon.size())) >= 0;
			for (size_t vertex = 0; ok && vertex < polygon.size(); vertex++)
				ok = fprintf(file, "%s%d,%d,%d", vertex ? ";" : "",
					QuantizeNavDebug(polygon[vertex].x, 16.0f),
					QuantizeNavDebug(polygon[vertex].y, 16.0f),
					QuantizeNavDebug(polygon[vertex].z, 16.0f)) >= 0;
			if (ok) ok = fputc('\n', file) != EOF;
		}
		for (size_t link = 0; ok && link < m_jumpLinks.size(); link++)
		{
			if (!includeJumps[link]) continue;
			const JumpLinkInfo &jump = m_jumpLinks[link];
			const Point points[4] = { jump.edgeA, jump.edgeB, jump.takeoff, jump.landing };
			ok = fprintf(file, "J|%d|%d|", jump.sourcePolygonIndex, jump.sourceEdgeIndex) >= 0;
			for (int point = 0; ok && point < 4; point++)
				ok = fprintf(file, "%s%d,%d,%d", point ? ";" : "",
					QuantizeNavDebug(points[point].x, 16.0f),
					QuantizeNavDebug(points[point].y, 16.0f),
					QuantizeNavDebug(points[point].z, 16.0f)) >= 0;
			if (ok) ok = fprintf(file, "|%d\n", QuantizeNavDebug(jump.horizontalDistance, 16.0f)) >= 0;
		}
		for (size_t segment = 0; ok && segment + 1 < m_deepWater.size(); segment += 2)
		{
			if (!includeDeep[segment / 2]) continue;
			const Point &a = m_deepWater[segment], &b = m_deepWater[segment + 1];
			ok = fprintf(file, "D|%d,%d,%d|%d,%d,%d\n",
				QuantizeNavDebug(a.x, 16.0f), QuantizeNavDebug(a.y, 16.0f), QuantizeNavDebug(a.z, 16.0f),
				QuantizeNavDebug(b.x, 16.0f), QuantizeNavDebug(b.y, 16.0f), QuantizeNavDebug(b.z, 16.0f)) >= 0;
		}

		const bool closeOk = fclose(file) == 0;
		if (!ok || !closeOk)
			return Fail(error, errorSize, "debug export: write failed (BSP or disk error)");
		if (wallCount) *wallCount = walls;
		if (obstacleCount) *obstacleCount = obstacles;
		return true;
	}

	void NavMesh::Clear(void)
	{
		m_buildStats = BuildStats();
		dtFreeNavMeshQuery(m_query);
		dtFreeNavMesh(m_mesh);
		m_query = 0;
		m_mesh = 0;
		m_crouchPolygons.clear();
		m_crouchCellRefs.clear();
		m_jumpLinks.clear();
		m_deepWater.clear();
		m_walls.clear();
	}

	void NavMesh::VisitDeepWaterNear(const Point &centre, float radius, int maxSegments,
		SegmentVisitor visit) const
	{
		for (size_t i = 0; visit && i + 1 < m_deepWater.size() && maxSegments > 0; i += 2)
		{
			const Point &a = m_deepWater[i], &b = m_deepWater[i + 1];
			// Distance to the nearest point of the segment, ignoring height.
			const float dx = b.x - a.x, dy = b.y - a.y;
			const float squared = dx * dx + dy * dy;
			float t = squared > 0.0f ? ((centre.x - a.x) * dx + (centre.y - a.y) * dy) / squared : 0.0f;
			t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
			const float x = a.x + dx * t - centre.x, y = a.y + dy * t - centre.y;
			if (x * x + y * y > radius * radius)
				continue;
			visit(a, b);
			maxSegments--;
		}
	}

	bool NavMesh::Build(const unsigned char *bsp, int size, char *error, int errorSize)
	{
		const BuildSettings settings;
		return Build(bsp, size, settings, error, errorSize);
	}

	bool NavMesh::Build(const unsigned char *bsp, int size, float standClearance, float crouchClearance,
		char *error, int errorSize)
	{
		BuildSettings settings;
		settings.standClearance = standClearance;
		settings.crouchClearance = crouchClearance;
		return Build(bsp, size, settings, error, errorSize);
	}

	bool NavMesh::Build(const unsigned char *bsp, int size, const BuildSettings &settings, char *error, int errorSize)
	{
		Clear();
		const clock_t buildStart = clock();
		m_buildStats.crouchEnabled = settings.bspCrouchEnabled != 0;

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
		AddWaterModel(bsp, header, 0, noOffset, false, geometry);
		AddSolidEntities(bsp, header, geometry, settings.generatorMode == 2);
		{
			int modelCount = 0;
			const Model *models = LumpData<Model>(bsp, header, LUMP_MODELS, modelCount);
			geometry.clipNodes = LumpData<ClipNode>(bsp, header, LUMP_CLIPNODES, geometry.clipNodeCount);
			geometry.clipPlanes = LumpData<Plane>(bsp, header, LUMP_PLANES, geometry.clipPlaneCount);
			if (modelCount > 0)
				geometry.clipRoot = models[0].headNode[3]; // Crouching player hull.
		}
		if (settings.generatorMode == 2 && settings.bspFloatDistance > 0.0f)
			AddFloatingWorldObstacles(geometry, settings.maxSlope,
				settings.bspFloatDistance, settings.bspMergePasses);

		if (geometry.tris.empty())
			return Fail(error, errorSize, "no geometry");

		m_buildStats.sourceVertexCount = static_cast<int>(geometry.verts.size() / 3);
		m_buildStats.sourceTriangleCount = static_cast<int>(geometry.tris.size() / 3);
		FindDeepWaterFloor(geometry);
		BuildDeepWaterOutline(geometry, m_deepWater);

		if (settings.generatorMode == 2)
		{
			const clock_t directStart = clock();
			unsigned char *navData = 0;
			int navSize = 0;
			if (!BuildDirectNavData(geometry, settings,
				&navData, &navSize, error, errorSize))
				return false;

			m_mesh = dtAllocNavMesh();
			if (!m_mesh || dtStatusFailed(m_mesh->init(navData, navSize, DT_TILE_FREE_DATA)))
			{
				if (m_mesh)
					dtFreeNavMesh(m_mesh);
				m_mesh = 0;
				dtFree(navData);
				return Fail(error, errorSize, "direct generator: Detour mesh initialization failed");
			}

			m_query = dtAllocNavMeshQuery();
			if (!m_query || dtStatusFailed(m_query->init(m_mesh, 8192)))
			{
				Clear();
				return Fail(error, errorSize, "direct generator: Detour query initialization failed");
			}

			m_buildStats.directMeshMilliseconds = ElapsedMilliseconds(directStart);
			const dtMeshTile *builtTile = static_cast<const dtNavMesh *>(m_mesh)->getTile(0);
			if (builtTile && builtTile->header)
				m_buildStats.navPolygonCount = builtTile->header->polyCount;

			const clock_t crouchStart = clock();
			if (!BuildDirectCrouchOverlay(geometry, static_cast<dtNavMesh *>(m_mesh),
				settings, m_buildStats, m_crouchPolygons))
				m_crouchPolygons.clear();
			m_buildStats.crouchOverlayMilliseconds = ElapsedMilliseconds(crouchStart);
			m_buildStats.crouchRegionCount = static_cast<int>(m_crouchPolygons.size());
			RebuildCrouchLookup();
			CollectWalls(*m_mesh, geometry, settings.bspObstaclePadding, m_walls);
			RebuildJumpLinks();
			m_buildStats.totalBuildMilliseconds = ElapsedMilliseconds(buildStart);
			return true;
		}

		const float *verts = &geometry.verts[0];
		const int *tris = &geometry.tris[0];
		const int numVerts = static_cast<int>(geometry.verts.size() / 3);
		const int numTris = static_cast<int>(geometry.tris.size() / 3);

		float bmin[3], bmax[3];
		rcCalcBounds(verts, numVerts, bmin, bmax);
		bmax[1] += STAND_HEIGHT;

		// Make room outside the original BSP bounds for valid NPC origins whose
		// collision box still overlaps a floor near the map's outer edge.
		const float edgeSupportOverhang = settings.edgeSupportOverhang > 0.0f ?
			(settings.edgeSupportOverhang < 48.0f ? settings.edgeSupportOverhang : 48.0f) : 0.0f;
		bmin[0] -= edgeSupportOverhang;
		bmin[2] -= edgeSupportOverhang;
		bmax[0] += edgeSupportOverhang;
		bmax[2] += edgeSupportOverhang;

		// A zero cell size uses the clearance-aware automatic resolution.
		// Explicit values trade build cost for horizontal precision.
		float cellSize = settings.cellSize;
		if (cellSize <= 0.0f)
		{
			float smallestClearance = 0.0f;
			if (settings.standClearance > 0.0f && settings.crouchClearance > 0.0f)
				smallestClearance = settings.standClearance < settings.crouchClearance ?
					settings.standClearance : settings.crouchClearance;
			else if (settings.standClearance > 0.0f)
				smallestClearance = settings.standClearance;
			else if (settings.crouchClearance > 0.0f)
				smallestClearance = settings.crouchClearance;

			cellSize = smallestClearance > 0.0f ? smallestClearance : 8.0f;
			if (cellSize < 0.5f)
				cellSize = 0.5f;
			else if (cellSize > 8.0f)
				cellSize = 8.0f;
		}
		if (cellSize < 0.25f)
			cellSize = 0.25f;
		else if (cellSize > 16.0f)
			cellSize = 16.0f;

		int width = 0, height = 0;
		rcCalcGridSize(bmin, bmax, cellSize, &width, &height);
		int maxGridCells = settings.maxGridCells;
		if (maxGridCells < 10000)
			maxGridCells = 10000;
		else if (maxGridCells > 10000000)
			maxGridCells = 10000000;

		// Coarsen only as much as needed to stay within the requested memory/
		// CPU budget. Never silently build a grid larger than that budget.
		for (int attempt = 0; static_cast<double>(width) * height > maxGridCells && attempt < 16; attempt++)
		{
			cellSize *= 1.5f;
			rcCalcGridSize(bmin, bmax, cellSize, &width, &height);
		}
		if (static_cast<double>(width) * height > maxGridCells)
			return Fail(error, errorSize, "map exceeds navmesh max grid cell budget");

		float cellHeight = settings.cellHeight;
		if (cellHeight < 0.5f)
			cellHeight = 0.5f;
		else if (cellHeight > 8.0f)
			cellHeight = 8.0f;
		const int walkableHeight = static_cast<int>(ceilf(CROUCH_HEIGHT / cellHeight));
		const int walkableClimb = static_cast<int>(floorf(MAX_CLIMB / cellHeight));

		rcContext context(false);
		BuildData data;
		if (!data.solid || !data.compact || !data.contours || !data.mesh || !data.detail ||
			!rcCreateHeightfield(&context, *data.solid, width, height, bmin, bmax, cellSize, cellHeight))
			return Fail(error, errorSize, "out of memory");

		std::vector<unsigned char> areas(numTris, 0);
		rcMarkWalkableTriangles(&context, settings.maxSlope, verts, numVerts, tris, numTris, &areas[0]);
		if (!rcRasterizeTriangles(&context, verts, numVerts, tris, &areas[0], numTris, *data.solid, walkableClimb))
			return Fail(error, errorSize, "rasterization failed");

		rcFilterLowHangingWalkableObstacles(&context, walkableClimb, *data.solid);
		// Recast's standard ledge filter treats a large drop beside a floor as
		// unwalkable and removes the edge cells. This is too conservative for
		// GoldSrc NPCs: their collision box can remain supported while the
		// origin hangs over the edge. Compact-heightfield connections still
		// prevent paths from crossing the drop; movement support traces validate
		// the actual NPC footprint at runtime.
		if (settings.filterLedgeEdges)
			rcFilterLedgeSpans(&context, walkableHeight, walkableClimb, *data.solid);
		rcFilterWalkableLowHeightSpans(&context, walkableHeight, *data.solid);

		// Fill only small seams after Recast's ledge/clearance filters. Keep the
		// generated contour conservative so it cannot cut across real openings.
		FillNarrowWalkableGaps(&context, *data.solid, walkableClimb, walkableHeight, cellSize,
			settings.gapFillMaxDistance, settings.gapFillMaxSearchCells);
		// Preserve the physical floor mesh but add a limited band where the
		// NPC origin may overhang while its collision AABB still overlaps floor.
		ExpandWalkableSupportEdges(&context, *data.solid, walkableClimb, walkableHeight,
			cellSize, edgeSupportOverhang);

		if (!rcBuildCompactHeightfield(&context, walkableHeight, walkableClimb, *data.solid, *data.compact))
			return Fail(error, errorSize, "compact heightfield failed");

		// Places too low to stand in become their own area.
		for (int i = 0; i < data.compact->spanCount; i++)
		{
			if (data.compact->areas[i] != RC_NULL_AREA)
				data.compact->areas[i] = data.compact->spans[i].h * cellHeight < STAND_HEIGHT ? AREA_CROUCH : AREA_STAND;
		}

		// Deep water is swum, not walked.
		for (size_t t = 0; t < geometry.deep.size(); t++)
			for (size_t i = 0; i < geometry.deep[t].size(); i++)
			{
				const DeepRegion &region = geometry.deep[t][i];
				std::vector<float> corners;
				for (size_t v = 0; v < region.footprint.size(); v += 2)
				{
					corners.push_back(region.footprint[v]);
					corners.push_back(0.0f);
					corners.push_back(region.footprint[v + 1]);
				}
				rcMarkConvexPolyArea(&context, &corners[0], static_cast<int>(corners.size() / 3),
					region.minY - 8.0f, region.maxY + 8.0f, RC_NULL_AREA, *data.compact);
			}

		// Keep Recast's ordinary distance field for region partitioning.
		// Extra clearance is handled by a separate wall-only field below.
		if (!rcBuildDistanceField(&context, *data.compact))
			return Fail(error, errorSize, "distance field failed");

		if (settings.standClearance > 0.0f || settings.crouchClearance > 0.0f)
		{
			std::vector<unsigned short> wallDistance;
			BuildWallDistanceField(*data.solid, *data.compact, cellHeight, wallDistance);

			for (int i = 0; i < data.compact->spanCount; i++)
			{
				const unsigned char area = data.compact->areas[i];
				if (area == RC_NULL_AREA || wallDistance[i] == 0xffff)
					continue;

				const float clearance = area == AREA_CROUCH ? settings.crouchClearance : settings.standClearance;
				// The chamfer value is in half-cell units. The seed is one half
				// cell from the wall; comparing in world units preserves decimals.
				const float wallDistanceUnits = wallDistance[i] * 0.5f * cellSize;
				if (wallDistanceUnits <= clearance + 0.001f)
					data.compact->areas[i] = RC_NULL_AREA;
			}
		}

		int maxEdge = 0;
		if (settings.contourMaxEdgeLength > 0.0f)
		{
			maxEdge = static_cast<int>(ceilf(settings.contourMaxEdgeLength / cellSize));
			if (maxEdge < 1)
				maxEdge = 1;
		}
		float detailSampleDistance = settings.detailSampleDistance > 0.0f ?
			settings.detailSampleDistance : cellSize * 6.0f;
		if (!rcBuildRegions(&context, *data.compact, 0,
			settings.regionMinArea, settings.regionMergeArea) ||
			!rcBuildContours(&context, *data.compact, settings.contourMaxError, maxEdge, *data.contours) ||
			!rcBuildPolyMesh(&context, *data.contours, DT_VERTS_PER_POLYGON, *data.mesh) ||
			!rcBuildPolyMeshDetail(&context, *data.mesh, *data.compact,
				detailSampleDistance, settings.detailSampleMaxError, *data.detail))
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

		CollectWalls(*m_mesh, geometry, settings.bspObstaclePadding, m_walls);
		RebuildJumpLinks();
		return true;
	}

	int NavMesh::PolyCount(void) const
	{
		if (!m_mesh)
			return 0;

		const dtMeshTile *tile = static_cast<const dtNavMesh *>(m_mesh)->getTile(0);
		return tile->header ? tile->header->polyCount : 0;
	}

	void NavMesh::RebuildCrouchLookup(void)
	{
		m_crouchCellRefs.clear();
		m_crouchCellRefs.reserve(m_crouchPolygons.size());
		for (size_t i = 0; i < m_crouchPolygons.size(); i++)
		{
			const std::vector<Point> &polygon = m_crouchPolygons[i];
			if (polygon.size() != 4)
				continue;

			float minX = FLT_MAX, maxX = -FLT_MAX;
			float minZ = FLT_MAX, maxZ = -FLT_MAX;
			for (size_t vertex = 0; vertex < polygon.size(); vertex++)
			{
				minX = fminf(minX, polygon[vertex].x);
				maxX = fmaxf(maxX, polygon[vertex].x);
				minZ = fminf(minZ, -polygon[vertex].y);
				maxZ = fmaxf(maxZ, -polygon[vertex].y);
			}
			const int cellX0 = static_cast<int>(floorf(minX / CROUCH_CELL_SIZE));
			const int cellX1 = static_cast<int>(floorf(maxX / CROUCH_CELL_SIZE));
			const int cellZ0 = static_cast<int>(floorf(minZ / CROUCH_CELL_SIZE));
			const int cellZ1 = static_cast<int>(floorf(maxZ / CROUCH_CELL_SIZE));
			for (int cellX = cellX0; cellX <= cellX1; cellX++)
			{
				for (int cellZ = cellZ0; cellZ <= cellZ1; cellZ++)
				{
					CrouchCellRef ref;
					ref.key = CrouchCellKey(cellX, cellZ);
					ref.polygonIndex = static_cast<int>(i);
					m_crouchCellRefs.push_back(ref);
				}
			}
		}

		std::sort(m_crouchCellRefs.begin(), m_crouchCellRefs.end(),
			[](const CrouchCellRef &left, const CrouchCellRef &right)
			{
				return left.key < right.key;
			});
	}

	bool NavMesh::IsCrouchAt(const Point &position) const
	{
		if (m_crouchCellRefs.empty())
			return false;

		const int cellX = static_cast<int>(floorf(position.x / CROUCH_CELL_SIZE));
		const int cellZ = static_cast<int>(floorf(-position.y / CROUCH_CELL_SIZE));
		const unsigned long long key = CrouchCellKey(cellX, cellZ);
		std::vector<CrouchCellRef>::const_iterator it = std::lower_bound(
			m_crouchCellRefs.begin(), m_crouchCellRefs.end(), key,
			[](const CrouchCellRef &ref, unsigned long long value)
			{
				return ref.key < value;
			});
		for (; it != m_crouchCellRefs.end() && it->key == key; ++it)
		{
			if (it->polygonIndex >= 0 &&
				static_cast<size_t>(it->polygonIndex) < m_crouchPolygons.size() &&
				PointInCrouchPolygon(m_crouchPolygons[it->polygonIndex], position, 8.0f))
				return true;
		}
		return false;
	}


	bool NavMesh::IsCrouchOverlappingBounds(const Point &mins, const Point &maxs) const
	{
		if (m_crouchCellRefs.empty() || m_crouchPolygons.empty() ||
			mins.x > maxs.x || mins.y > maxs.y || mins.z > maxs.z)
			return false;

		const int minCellX = static_cast<int>(floorf(mins.x / CROUCH_CELL_SIZE));
		const int maxCellX = static_cast<int>(floorf(maxs.x / CROUCH_CELL_SIZE));
		const int minCellZ = static_cast<int>(floorf(-maxs.y / CROUCH_CELL_SIZE));
		const int maxCellZ = static_cast<int>(floorf(-mins.y / CROUCH_CELL_SIZE));
		for (int cellX = minCellX; cellX <= maxCellX; cellX++)
		{
			for (int cellZ = minCellZ; cellZ <= maxCellZ; cellZ++)
			{
				const unsigned long long key = CrouchCellKey(cellX, cellZ);
				std::vector<CrouchCellRef>::const_iterator it = std::lower_bound(
					m_crouchCellRefs.begin(), m_crouchCellRefs.end(), key,
					[](const CrouchCellRef &ref, unsigned long long value)
					{
						return ref.key < value;
					});
				for (; it != m_crouchCellRefs.end() && it->key == key; ++it)
				{
					const int index = it->polygonIndex;
					if (index < 0 || static_cast<size_t>(index) >= m_crouchPolygons.size())
						continue;
					const std::vector<Point> &polygon = m_crouchPolygons[index];
					if (polygon.size() < 3)
						continue;

					float minX = FLT_MAX, maxX = -FLT_MAX;
					float minY = FLT_MAX, maxY = -FLT_MAX;
					float minFloor = FLT_MAX, maxFloor = -FLT_MAX;
					for (size_t vertex = 0; vertex < polygon.size(); vertex++)
					{
						minX = fminf(minX, polygon[vertex].x);
						maxX = fmaxf(maxX, polygon[vertex].x);
						minY = fminf(minY, polygon[vertex].y);
						maxY = fmaxf(maxY, polygon[vertex].y);
						minFloor = fminf(minFloor, polygon[vertex].z);
						maxFloor = fmaxf(maxFloor, polygon[vertex].z);
					}

					if (maxFloor < mins.z - 8.0f || minFloor > mins.z + 8.0f)
						continue;
					if (maxX < mins.x || minX > maxs.x ||
						maxY < mins.y || minY > maxs.y)
						continue;
					return true;
				}
			}
		}
		return false;
	}

	void NavMesh::VisitCrouchPolygonsNear(const Point &centre, float radius,
		int maxPolygons, CrouchPolygonVisitor visit) const
	{
		if (!visit || radius < 0.0f || maxPolygons <= 0 ||
			m_crouchCellRefs.empty() || m_crouchPolygons.empty())
			return;
		const int minX = static_cast<int>(floorf((centre.x - radius) / CROUCH_CELL_SIZE));
		const int maxX = static_cast<int>(floorf((centre.x + radius) / CROUCH_CELL_SIZE));
		const int minZ = static_cast<int>(floorf((-centre.y - radius) / CROUCH_CELL_SIZE));
		const int maxZ = static_cast<int>(floorf((-centre.y + radius) / CROUCH_CELL_SIZE));
		const float radiusSquared = radius * radius;
		struct NearbyCrouchPolygon { int polygonIndex; float distanceSquared; };
		std::vector<unsigned char> visited(m_crouchPolygons.size(), 0);
		std::vector<NearbyCrouchPolygon> nearby;
		nearby.reserve(64);
		for (int x = minX; x <= maxX; x++)
		{
			for (int z = minZ; z <= maxZ; z++)
			{
				const unsigned long long key = CrouchCellKey(x, z);
				std::vector<CrouchCellRef>::const_iterator it = std::lower_bound(
					m_crouchCellRefs.begin(), m_crouchCellRefs.end(), key,
					[](const CrouchCellRef &ref, unsigned long long value) { return ref.key < value; });
				for (; it != m_crouchCellRefs.end() && it->key == key; ++it)
				{
					const int index = it->polygonIndex;
					if (index < 0 || static_cast<size_t>(index) >= m_crouchPolygons.size() || visited[index])
						continue;
					visited[index] = 1;
					const std::vector<Point> &polygon = m_crouchPolygons[index];
					const int count = static_cast<int>(polygon.size());
					if (count < 3) continue;
					float cz = 0.0f;
					for (int i = 0; i < count; i++)
						cz += polygon[i].z;
					cz /= static_cast<float>(count);
					if (fabsf(cz - centre.z) > 128.0f) continue;

					bool inside = false;
					float distanceSquared = FLT_MAX;
					for (int i = 0, j = count - 1; i < count; j = i++)
					{
						const Point &a = polygon[j], &b = polygon[i];
						if (((a.y > centre.y) != (b.y > centre.y)) &&
							centre.x < (b.x - a.x) * (centre.y - a.y) /
								((b.y - a.y) + 0.000001f) + a.x)
							inside = !inside;
						const float dx = b.x - a.x, dy = b.y - a.y;
						const float len2 = dx * dx + dy * dy;
						float t = len2 > 0.000001f ?
							((centre.x - a.x) * dx + (centre.y - a.y) * dy) / len2 : 0.0f;
						t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
						const float ox = a.x + dx * t - centre.x;
						const float oy = a.y + dy * t - centre.y;
						const float edgeD2 = ox * ox + oy * oy;
						if (edgeD2 < distanceSquared) distanceSquared = edgeD2;
					}
					if (inside) distanceSquared = 0.0f;
					if (distanceSquared <= radiusSquared)
					{
						NearbyCrouchPolygon candidate = { index, distanceSquared };
						nearby.push_back(candidate);
					}
				}
			}
		}
		std::sort(nearby.begin(), nearby.end(),
			[](const NearbyCrouchPolygon &a, const NearbyCrouchPolygon &b) {
				return a.distanceSquared < b.distanceSquared;
			});
		const size_t limit = nearby.size() < static_cast<size_t>(maxPolygons) ?
			nearby.size() : static_cast<size_t>(maxPolygons);
		for (size_t i = 0; i < limit; i++)
		{
			const std::vector<Point> &polygon = m_crouchPolygons[nearby[i].polygonIndex];
			visit(&polygon[0], static_cast<int>(polygon.size()));
		}
	}

	static float PointEdgeDistance2D(const Point &point, const Point &a, const Point &b);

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

		// GoldSrc Z becomes Recast Y. Start snapping stays tight; the goal
		// search is vertically broad enough for a player farther uphill on a
		// continuous ramp. Validate the resulting floor height against the
		// traced goal so it cannot silently attach to another storey.
		const float startExtents[3] = { 32.0f, 20.0f, 32.0f };
		const float goalExtents[3] = { 64.0f, 256.0f, 64.0f };
		const dtQueryFilter filter;
		dtPolyRef startRef = 0, goalRef = 0;
		m_query->findNearestPoly(from, startExtents, &filter, &startRef, nearFrom);
		m_query->findNearestPoly(to, goalExtents, &filter, &goalRef, nearTo);
		if (!startRef || !goalRef ||
			fabsf(nearFrom[1] - from[1]) > 8.0f ||
			fabsf(nearTo[1] - to[1]) > 8.0f)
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
			maxPoints < 64 ? maxPoints : 64, 0);

		Point route[64];
		unsigned long long routeRefs[64];
		for (int i = 0; i < count; i++)
		{
			route[i] = ToGold(&straight[i * 3]);
			// The goal point carries no polygon of its own.
			routeRefs[i] = refs[i] ? refs[i] : polys[numPolys - 1];
		}
		count = ClearWalls(route, routeRefs, count, maxPoints < 64 ? maxPoints : 64,
			PLAYER_HALF_WIDTH + (cornerClearance > 0.0f ? cornerClearance : 0.0f));

		PathPoint basePoints[64];
		for (int i = 0; i < count; i++)
		{
			basePoints[i].pos = route[i];
			unsigned char area = 0;
			if (routeRefs[i])
				m_mesh->getPolyArea(static_cast<dtPolyRef>(routeRefs[i]), &area);

			basePoints[i].crouch = area == AREA_CROUCH || IsCrouchAt(basePoints[i].pos);
			basePoints[i].drop = false;
			basePoints[i].jump = false;
		}

		if (m_crouchPolygons.empty())
		{
			for (int i = 0; i < count; i++)
				out[i] = basePoints[i];
			return count;
		}
		if (count <= 0)
			return 0;

		int written = 0;
		bool truncated = false;
		out[written++] = basePoints[0];
		out[0].crouch = basePoints[0].crouch || IsCrouchAt(out[0].pos);

		for (int segment = 1; segment < count && written < maxPoints; segment++)
		{
			const Point &a = basePoints[segment - 1].pos;
			const Point &b = basePoints[segment].pos;
			const float dx = b.x - a.x;
			const float dy = b.y - a.y;
			const float horizontalDistance = sqrtf(dx * dx + dy * dy);
			const int steps = horizontalDistance > 0.01f ?
				static_cast<int>(ceilf(horizontalDistance / 4.0f)) : 1;
			bool state = out[written - 1].crouch;
			float previousT = 0.0f;

			for (int sample = 1; sample <= steps && written < maxPoints; sample++)
			{
				const float t = static_cast<float>(sample) / steps;
				Point point = {
					a.x + dx * t,
					a.y + dy * t,
					a.z + (b.z - a.z) * t
				};
				const bool nextState = IsCrouchAt(point);
				if (nextState != state)
				{
					float low = previousT;
					float high = t;
					for (int iteration = 0; iteration < 10; iteration++)
					{
						const float middle = (low + high) * 0.5f;
						Point probe = {
							a.x + dx * middle,
							a.y + dy * middle,
							a.z + (b.z - a.z) * middle
						};
						if (IsCrouchAt(probe) == state)
							low = middle;
						else
							high = middle;
					}

					const float crossingT = (low + high) * 0.5f;
					PathPoint crossing;
					crossing.pos = Point{
						a.x + dx * crossingT,
						a.y + dy * crossingT,
						a.z + (b.z - a.z) * crossingT
					};
					crossing.crouch = nextState;
					crossing.drop = false;
					crossing.jump = false;
					out[written++] = crossing;
					state = nextState;
				}
				previousT = t;
			}

			if (written < maxPoints)
			{
				out[written] = basePoints[segment];
				out[written].crouch = basePoints[segment].crouch ||
					IsCrouchAt(basePoints[segment].pos);
				written++;
			}
			else
				truncated = true;

			if (written >= maxPoints && segment + 1 < count)
				truncated = true;
		}

		if (truncated && partial)
			*partial = true;
		return written;
	}

	// Distances for a square hull: the half width of the smallest square centred
	// on one shape that touches the other. A circle would let a hull's corner
	// overlap a wall it is turning round.
	static float SquarePointDistance(const Point &p, const Point &a, const Point &b)
	{
		const float x = a.x - p.x, y = a.y - p.y, dx = b.x - a.x, dy = b.y - a.y;
		// max(|x + t dx|, |y + t dy|) is convex, so its minimum is at an end or
		// where one of the two terms bends or they cross over.
		const float numerators[4] = { -x, -y, y - x, -y - x };
		const float denominators[4] = { dx, dy, dx - dy, dx + dy };
		float best = fminf(fmaxf(fabsf(x), fabsf(y)), fmaxf(fabsf(x + dx), fabsf(y + dy)));
		for (int i = 0; i < 4; i++)
		{
			if (fabsf(denominators[i]) < 0.0001f)
				continue;
			const float t = numerators[i] / denominators[i];
			if (t > 0.0f && t < 1.0f)
				best = fminf(best, fmaxf(fabsf(x + t * dx), fabsf(y + t * dy)));
		}
		return best;
	}

	static float SquareSegmentDistance(const Point &a, const Point &b, const Point &c, const Point &d)
	{
		const float abx = b.x - a.x, aby = b.y - a.y, cdx = d.x - c.x, cdy = d.y - c.y;
		const float sideC = abx * (c.y - a.y) - aby * (c.x - a.x);
		const float sideD = abx * (d.y - a.y) - aby * (d.x - a.x);
		const float sideA = cdx * (a.y - c.y) - cdy * (a.x - c.x);
		const float sideB = cdx * (b.y - c.y) - cdy * (b.x - c.x);
		if (sideC * sideD < 0.0f && sideA * sideB < 0.0f)
			return 0.0f;
		return fminf(fminf(SquarePointDistance(a, c, d), SquarePointDistance(b, c, d)),
			fminf(SquarePointDistance(c, a, b), SquarePointDistance(d, a, b)));
	}

	// How far along the segment from a to b (0..1) it stays over this polygon.
	static float PolygonExit(const dtNavMesh &mesh, dtPolyRef ref, const Point &a, const Point &b)
	{
		const dtMeshTile *tile = 0;
		const dtPoly *poly = 0;
		if (dtStatusFailed(mesh.getTileAndPolyByRef(ref, &tile, &poly)))
			return 0.0f;
		float area = 0.0f;
		const Point origin = ToGold(&tile->verts[poly->verts[0] * 3]);
		for (int v = 1; v + 1 < poly->vertCount; v++)
		{
			const Point p = ToGold(&tile->verts[poly->verts[v] * 3]);
			const Point q = ToGold(&tile->verts[poly->verts[v + 1] * 3]);
			area += (p.x - origin.x) * (q.y - origin.y) - (q.x - origin.x) * (p.y - origin.y);
		}
		const float winding = area > 0.0f ? 1.0f : -1.0f;
		float exit = 1.0f;
		for (int v = 0; v < poly->vertCount; v++)
		{
			const Point p = ToGold(&tile->verts[poly->verts[v] * 3]);
			const Point q = ToGold(&tile->verts[poly->verts[(v + 1) % poly->vertCount] * 3]);
			const float ex = q.x - p.x, ey = q.y - p.y;
			const float length = sqrtf(ex * ex + ey * ey);
			if (length <= 0.01f)
				continue;
			// Distances inside the edge, allowing for stitched vertices which
			// can leave an outline a fraction of a unit short of convex.
			const float inA = winding * (ex * (a.y - p.y) - ey * (a.x - p.x)) / length + 0.3f;
			const float inB = winding * (ex * (b.y - p.y) - ey * (b.x - p.x)) / length + 0.3f;
			if (inB < inA && inB < 0.0f)
				exit = fminf(exit, fmaxf(0.0f, inA / (inA - inB)));
		}
		return exit;
	}

	static bool OverPolygon(const dtMeshTile *tile, const dtPoly *poly, const Point &point)
	{
		bool positive = false, negative = false;
		for (int v = 0; v < poly->vertCount; v++)
		{
			const Point p = ToGold(&tile->verts[poly->verts[v] * 3]);
			const Point q = ToGold(&tile->verts[poly->verts[(v + 1) % poly->vertCount] * 3]);
			const float ex = q.x - p.x, ey = q.y - p.y;
			const float length = sqrtf(ex * ex + ey * ey);
			if (length <= 0.01f)
				continue;
			const float side = (ex * (point.y - p.y) - ey * (point.x - p.x)) / length;
			positive = positive || side > 0.3f;
			negative = negative || side < -0.3f;
		}
		return !(positive && negative);
	}

	// The polygon under 'point' reached by one link, or by two where the
	// segment passes through a corner shared by several polygons.
	// Match each linked polygon to the route's height as well as its XY footprint.
	static dtPolyRef LinkedPolygonAt(const dtNavMesh &mesh, const dtNavMeshQuery &query,
		dtPolyRef from, const Point &point, float layerTolerance)
	{
		dtPolyRef seen[64] = { from };
		int count = 1, level = 1;
		const float gold[3] = { point.x, point.y, point.z };
		float recast[3];
		ToRecast(gold, recast);
		for (int i = 0; i < level && i < count; i++)
		{
			const dtMeshTile *tile = 0;
			const dtPoly *poly = 0;
			if (dtStatusFailed(mesh.getTileAndPolyByRef(seen[i], &tile, &poly)))
				continue;
			for (unsigned int k = poly->firstLink; k != DT_NULL_LINK; k = tile->links[k].next)
			{
				const dtPolyRef next = tile->links[k].ref;
				const dtMeshTile *nextTile = 0;
				const dtPoly *nextPoly = 0;
				if (!next || count >= 64 || std::find(seen, seen + count, next) != seen + count ||
					dtStatusFailed(mesh.getTileAndPolyByRef(next, &nextTile, &nextPoly)))
					continue;
				if (OverPolygon(nextTile, nextPoly, point))
				{
					float height = 0.0f;
					if (!dtStatusFailed(query.getPolyHeight(next, recast, &height)) &&
						fabsf(height - recast[1]) <= layerTolerance)
						return next;
				}
				seen[count++] = next;
			}
			if (i == 0)
				level = count; // Also look at the neighbours' neighbours.
		}
		return 0;
	}

	// The funnel gives the shortest route through one corridor, touching walls.
	// When it does, search a graph of points standing off the wall corners for
	// the cheapest route whose every segment keeps the clearance. Tighter
	// segments are allowed at a steep price, so narrow places stay passable.
	// Only boundaries matter, never the shapes of the polygons.
	int NavMesh::ClearWalls(Point *points, unsigned long long *refs, int count, int maxPoints,
		float clearance) const
	{
		const float REACH = 160.0f, HEIGHT = 40.0f, SLACK = 0.5f;
		// XY-overlapping floors are different route layers, even when a step could bridge them.
		const float LAYER_TOLERANCE = 8.0f;
		const int MAX_CORNERS = 96, MAX_NODES = 320;
		const int LEVELS = 5;
		if (count < 2 || m_walls.empty())
			return count;

		// The second level keeps a few units spare in a passage too narrow for
		// the first: a route touching a wall exactly is one the mover catches on.
		const float spare = fmaxf(clearance - PLAYER_HALF_WIDTH, 0.0f);
		const float levels[LEVELS] = { clearance, PLAYER_HALF_WIDTH + spare * 0.25f,
			PLAYER_HALF_WIDTH, PLAYER_HALF_WIDTH * 0.5f, 0.0f };
		const float weights[LEVELS] = { 1.0f, 2.0f, 4.0f, 16.0f, 64.0f };

		Point low = points[0], high = points[0];
		for (int i = 1; i < count; i++)
		{
			low.x = fminf(low.x, points[i].x); high.x = fmaxf(high.x, points[i].x);
			low.y = fminf(low.y, points[i].y); high.y = fmaxf(high.y, points[i].y);
			low.z = fminf(low.z, points[i].z); high.z = fmaxf(high.z, points[i].z);
		}
		std::vector<const WallSegment *> walls;
		for (size_t i = 0; i < m_walls.size(); i++)
		{
			const WallSegment &w = m_walls[i];
			if (fminf(w.a.x, w.b.x) <= high.x + REACH && fmaxf(w.a.x, w.b.x) >= low.x - REACH &&
				fminf(w.a.y, w.b.y) <= high.y + REACH && fmaxf(w.a.y, w.b.y) >= low.y - REACH &&
				fminf(w.a.z, w.b.z) <= high.z + HEIGHT && fmaxf(w.a.z, w.b.z) >= low.z - HEIGHT)
				walls.push_back(&w);
		}

		// The best level a segment satisfies. A route's own ends may already be
		// close to a wall; leaving or reaching them only must not go closer.
		const auto levelOf = [&](const Point &a, const Point &b, bool fromStart, bool toGoal)
		{
			int level = 0;
			const float bottom = fminf(a.z, b.z) - HEIGHT, top = fmaxf(a.z, b.z) + HEIGHT;
			for (size_t i = 0; i < walls.size() && level < LEVELS - 1; i++)
			{
				const WallSegment &w = *walls[i];
				if (fmaxf(w.a.z, w.b.z) < bottom || fminf(w.a.z, w.b.z) > top ||
					fminf(w.a.x, w.b.x) > fmaxf(a.x, b.x) + clearance ||
					fmaxf(w.a.x, w.b.x) < fminf(a.x, b.x) - clearance ||
					fminf(w.a.y, w.b.y) > fmaxf(a.y, b.y) + clearance ||
					fmaxf(w.a.y, w.b.y) < fminf(a.y, b.y) - clearance)
					continue;
				const float distance = SquareSegmentDistance(a, b, w.a, w.b);
				float allowed = FLT_MAX;
				if (fromStart)
					allowed = SquarePointDistance(a, w.a, w.b);
				if (toGoal)
					allowed = fminf(allowed, SquarePointDistance(b, w.a, w.b));
				while (level < LEVELS - 1 && distance < fminf(levels[level] - w.inset, allowed) - SLACK)
					level++;
			}
			return level;
		};

		bool clear = true;
		for (int i = 1; i < count && clear; i++)
			clear = levelOf(points[i - 1], points[i], i == 1, i == count - 1) == 0;
		if (clear)
			return count;

		struct Node { Point pos; dtPolyRef ref; };
		std::vector<Node> nodes;
		for (int i = 0; i < count; i++)
		{
			const Node node = { points[i], static_cast<dtPolyRef>(refs[i]) };
			nodes.push_back(node);
		}
		const int goal = count - 1;

		// Wall corners, nearest the funnel route first.
		struct Corner { float distance; Point pos; float inset; Point away[2]; int sides; };
		std::vector<Corner> corners;
		for (size_t i = 0; i < walls.size(); i++)
		{
			for (int end = 0; end < 2; end++)
			{
				const Point &pos = end ? walls[i]->b : walls[i]->a;
				const Point &other = end ? walls[i]->a : walls[i]->b;
				const float dx = other.x - pos.x, dy = other.y - pos.y;
				const float length = sqrtf(dx * dx + dy * dy);
				if (length <= 0.01f)
					continue;
				const Point along = { dx / length, dy / length, 0.0f };
				size_t at = 0;
				for (; at < corners.size(); at++)
					if (fabsf(corners[at].pos.x - pos.x) < 1.0f && fabsf(corners[at].pos.y - pos.y) < 1.0f &&
						fabsf(corners[at].pos.z - pos.z) < LAYER_TOLERANCE)
						break;
				if (at < corners.size())
				{
					if (corners[at].sides == 1)
						corners[at].away[corners[at].sides++] = along;
					corners[at].inset = fminf(corners[at].inset, walls[i]->inset);
					continue;
				}
				Corner corner = { FLT_MAX, pos, walls[i]->inset, { along, along }, 1 };
				for (int s = 1; s < count; s++)
					corner.distance = fminf(corner.distance,
						PointEdgeDistance2D(pos, points[s - 1], points[s]));
				if (corner.distance <= REACH)
					corners.push_back(corner);
			}
		}
		for (size_t i = corners.size(); i-- > 0;)
		{
			// Two collinear pieces meeting are the middle of a wall, not a corner.
			const Corner &c = corners[i];
			if (c.sides == 2 && c.away[0].x * c.away[1].x + c.away[0].y * c.away[1].y < -0.999f)
				corners.erase(corners.begin() + i);
		}
		std::sort(corners.begin(), corners.end(),
			[](const Corner &a, const Corner &b) { return a.distance < b.distance; });

		const dtQueryFilter filter;
		const auto addNode = [&](const Point &wanted)
		{
			if (static_cast<int>(nodes.size()) >= MAX_NODES)
				return;
			const float gold[3] = { wanted.x, wanted.y, wanted.z };
			float recast[3], nearest[3];
			ToRecast(gold, recast);
			const float extents[3] = { 1.0f, HEIGHT, 1.0f };
			dtPolyRef ref = 0;
			m_query->findNearestPoly(recast, extents, &filter, &ref, nearest);
			if (!ref)
				return;
			const Node node = { ToGold(nearest), ref };
			if (fabsf(node.pos.x - wanted.x) > SLACK ||
				fabsf(node.pos.y - wanted.y) > SLACK ||
				fabsf(node.pos.z - wanted.z) > LAYER_TOLERANCE)
				return;
			for (size_t i = 0; i < nodes.size(); i++)
				if (fabsf(nodes[i].pos.x - node.pos.x) < 2.0f &&
					fabsf(nodes[i].pos.y - node.pos.y) < 2.0f &&
					fabsf(nodes[i].pos.z - node.pos.z) < LAYER_TOLERANCE)
					return;
			if (levelOf(node.pos, node.pos, false, false) < LEVELS - 1)
				nodes.push_back(node);
		};
		for (size_t i = 0; i < corners.size() && i < static_cast<size_t>(MAX_CORNERS); i++)
		{
			const Corner &c = corners[i];
			for (int level = 0; level < LEVELS - 1; level++)
			{
				const float need = levels[level] - c.inset;
				if (need <= 0.0f || (level && levels[level] >= levels[level - 1]))
					continue;
				// Where a square hull pivots when it goes round this vertex.
				const float reach = need + SLACK * 0.5f;
				for (int quadrant = 0; quadrant < 4; quadrant++)
				{
					const Point p = { c.pos.x + (quadrant & 1 ? reach : -reach),
						c.pos.y + (quadrant & 2 ? reach : -reach), c.pos.z };
					addNode(p);
				}
			}
		}

		// A segment is usable only if linked polygons run unbroken underneath it.
		// (dtNavMeshQuery::raycast cannot be used: where one line of a polygon is
		// split into a linked edge and a wall edge, it may report the wrong one.)
		const auto walkable = [&](const Node &a, const Node &b)
		{
			const float dx = b.pos.x - a.pos.x, dy = b.pos.y - a.pos.y;
			const float length = sqrtf(dx * dx + dy * dy);
			if (length <= 0.5f)
				return true;
			dtPolyRef current = a.ref;
			float t = 0.0f;
			for (int step = 0; step < MAX_PATH_POLYS; step++)
			{
				const float exit = PolygonExit(*m_mesh, current, a.pos, b.pos);
				if (exit >= 1.0f - SLACK / length)
				{
					// Finished on the right storey.
					float gold[3] = { b.pos.x, b.pos.y, b.pos.z }, to[3], height = 0.0f;
					ToRecast(gold, to);
					return current == b.ref || dtStatusFailed(m_query->getPolyHeight(current, to, &height)) ||
						fabsf(height - b.pos.z) <= 8.0f;
				}
				if (exit > t)
					t = exit;
				t += 0.5f / length;
				const Point beyond = {
					a.pos.x + dx * t,
					a.pos.y + dy * t,
					a.pos.z + (b.pos.z - a.pos.z) * t
				};
				current = LinkedPolygonAt(*m_mesh, *m_query, current, beyond, LAYER_TOLERANCE);
				if (!current)
					return false;
			}
			return false;
		};

		// Lazy A*: a segment is checked only when it is about to be used.
		struct Entry
		{
			float estimate, cost;
			int node, parent;
			bool checked;
			bool operator<(const Entry &o) const { return estimate > o.estimate; }
		};
		const auto length2D = [&](int a, int b)
		{
			const float dx = nodes[b].pos.x - nodes[a].pos.x, dy = nodes[b].pos.y - nodes[a].pos.y;
			return sqrtf(dx * dx + dy * dy);
		};
		const int total = static_cast<int>(nodes.size());
		std::vector<int> parents(total, -2);
		std::priority_queue<Entry> open;
		const Entry first = { length2D(0, goal), 0.0f, 0, -1, true };
		open.push(first);
		while (!open.empty() && parents[goal] == -2)
		{
			Entry entry = open.top();
			open.pop();
			if (parents[entry.node] != -2)
				continue;
			if (!entry.checked)
			{
				const int a = entry.parent, b = entry.node;
				// Neighbouring funnel corners are known to be connected.
				const bool funnel = b == a + 1 && b < count;
				if (!funnel && !walkable(nodes[a], nodes[b]))
					continue;
				const int level = levelOf(nodes[a].pos, nodes[b].pos, a == 0, b == goal);
				const float extra = length2D(a, b) * (weights[level] - 1.0f);
				entry.cost += extra;
				entry.estimate += extra;
				entry.checked = true;
				open.push(entry);
				continue;
			}
			parents[entry.node] = entry.parent;
			for (int next = 1; next < total; next++)
			{
				if (parents[next] != -2 || next == entry.node)
					continue;
				const float cost = entry.cost + length2D(entry.node, next);
				const Entry candidate = { cost + length2D(next, goal), cost, next, entry.node, false };
				open.push(candidate);
			}
		}
		if (parents[goal] == -2)
			return count;

		std::vector<int> chain;
		for (int node = goal; node >= 0; node = parents[node])
			chain.push_back(node);
		std::reverse(chain.begin(), chain.end());
		int written = 0;
		for (size_t i = 0; i < chain.size() && written < maxPoints; i++, written++)
		{
			points[written] = nodes[chain[i]].pos;
			refs[written] = nodes[chain[i]].ref;
		}
		return written;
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

	// Projects a floor-space point onto nearby walkable navmesh. Horizontal and
	// vertical limits prevent snapping through walls or onto another storey.
	bool NavMesh::ProjectPoint(const Point &position, Point &out, float horizontalRange, float verticalRange) const
	{
		if (!IsLoaded() || horizontalRange <= 0.0f || verticalRange <= 0.0f)
			return false;

		const float gold[3] = { position.x, position.y, position.z };
		float recast[3], nearest[3], closest[3];
		ToRecast(gold, recast);
		const float extents[3] = { horizontalRange, verticalRange, horizontalRange };
		const dtQueryFilter filter;
		dtPolyRef ref = 0;
		if (dtStatusFailed(m_query->findNearestPoly(recast, extents, &filter, &ref, nearest)) || !ref ||
			dtStatusFailed(m_query->closestPointOnPoly(ref, recast, closest, 0)))
			return false;

		const Point projected = ToGold(closest);
		const float dx = projected.x - position.x;
		const float dy = projected.y - position.y;
		if (dx * dx + dy * dy > horizontalRange * horizontalRange ||
			fabsf(projected.z - position.z) > verticalRange)
			return false;

		out = projected;
		return true;
	}


	static float PointDistance(const Point &a, const Point &b)
	{
		const float x = b.x - a.x, y = b.y - a.y, z = b.z - a.z;
		return sqrtf(x * x + y * y + z * z);
	}

	// True walking length of a route, following height changes between corners.
	bool NavMesh::MeasureRoute(const Point &start, const Point &goal, Route &route) const
	{
		const float goldStart[3] = { start.x, start.y, start.z };
		const float goldGoal[3] = { goal.x, goal.y, goal.z };
		float from[3], to[3], nearFrom[3], nearTo[3];
		ToRecast(goldStart, from);
		ToRecast(goldGoal, to);

		const float startExtents[3] = { 32.0f, 20.0f, 32.0f };
		const float goalExtents[3] = { 64.0f, 40.0f, 64.0f };
		const dtQueryFilter filter;
		dtPolyRef startRef = 0, goalRef = 0;
		m_query->findNearestPoly(from, startExtents, &filter, &startRef, nearFrom);
		m_query->findNearestPoly(to, goalExtents, &filter, &goalRef, nearTo);
		if (!startRef || !goalRef ||
			fabsf(nearFrom[1] - from[1]) > 8.0f ||
			fabsf(nearTo[1] - to[1]) > 8.0f)
			return false;

		dtPolyRef polys[MAX_PATH_POLYS];
		int numPolys = 0;
		const dtStatus status = m_query->findPath(startRef, goalRef, nearFrom, nearTo,
			&filter, polys, &numPolys, MAX_PATH_POLYS);
		if (numPolys <= 0)
			return false;

		route.start = ToGold(nearFrom);
		route.goal = ToGold(nearTo);
		route.complete = polys[numPolys - 1] == goalRef;
		route.truncated = !route.complete &&
			(status & (DT_BUFFER_TOO_SMALL | DT_OUT_OF_NODES)) != 0;
		if (!route.complete)
			m_query->closestPointOnPoly(polys[numPolys - 1], nearTo, nearTo, 0);

		const int maxCorners = 1024;
		std::vector<float> corners(maxCorners * 3);
		int count = 0;
		const dtStatus straight = m_query->findStraightPath(nearFrom, nearTo, polys, numPolys,
			&corners[0], 0, 0, &count, maxCorners, DT_STRAIGHTPATH_ALL_CROSSINGS);
		if (dtStatusFailed(straight) || count <= 0)
			return false;
		if (straight & DT_BUFFER_TOO_SMALL)
			route.truncated = true;

		route.length = 0.0f;
		for (int i = 1; i < count; i++)
			route.length += PointDistance(ToGold(&corners[(i - 1) * 3]), ToGold(&corners[i * 3]));
		route.end = ToGold(nearTo);
		return true;
	}

	// Cheap mesh-only filter ahead of the game's traces: walls have no lower floor.
	bool NavMesh::HasFloorBelow(const Point &edge, const Point &outward) const
	{
		const float depth = 1024.0f;
		const float gold[3] = { edge.x + outward.x * 40.0f, edge.y + outward.y * 40.0f,
			edge.z - MIN_DROP_HEIGHT - depth * 0.5f };
		float centre[3];
		ToRecast(gold, centre);
		const float extents[3] = { 16.0f, depth * 0.5f, 16.0f };
		const dtQueryFilter filter;
		dtPolyRef refs[16];
		int count = 0;
		m_query->queryPolygons(centre, extents, &filter, refs, &count, 16);
		return count > 0;
	}

	int NavMesh::FindRoute(const Point &start, const Point &goal, PathPoint *out, int maxPoints,
		float cornerClearance, DropLandingTest landingTest, void *context,
		bool *partial, DropInfo *drop) const
	{
		bool walkPartial = false;
		const int walkCount = FindPath(start, goal, out, maxPoints, cornerClearance, &walkPartial);
		if (partial)
			*partial = walkPartial;
		if (drop)
		{
			*drop = DropInfo();
			drop->walkLength = -1.0f;
		}
		if (!drop || !IsLoaded() || !out || maxPoints < 3)
			return walkCount;
		if (!landingTest)
		{
			// FindPath already returned the complete crossing sequence. Measure
			// it directly so cooldown searches do not run a second Detour query.
			if (!walkPartial && walkCount > 0)
			{
				drop->walkLength = 0.0f;
				for (int point = 1; point < walkCount; point++)
					drop->walkLength += PointDistance(out[point - 1].pos, out[point].pos);
			}
			return walkCount;
		}

		Route walk;
		if (!MeasureRoute(start, goal, walk) || walk.truncated)
			return walkCount;
		if (walk.complete)
			drop->walkLength = walk.length;
		if (walk.complete)
		{
			// Nothing can beat a route that is already nearly a straight line.
			if (walk.length - PointDistance(walk.start, walk.goal) < MIN_DROP_SAVING)
				return walkCount;
		}
		const float walkLimit = walk.complete ? walk.length - MIN_DROP_SAVING : FLT_MAX;

		struct Candidate
		{
			float bound; // No route through this takeoff can be shorter.
			Point takeoff, edge, outward;
			bool operator<(const Candidate &other) const { return bound < other.bound; }
		};
		std::vector<Candidate> candidates;
		const dtNavMesh *mesh = m_mesh;
		const dtMeshTile *tile = mesh->getTile(0);
		for (int p = 0; tile && tile->header && p < tile->header->polyCount; p++)
		{
			const dtPoly &poly = tile->polys[p];
			if (poly.getType() != DT_POLYTYPE_GROUND)
				continue;
			float middle[3] = { 0.0f, 0.0f, 0.0f };
			for (int i = 0; i < poly.vertCount; i++)
				for (int axis = 0; axis < 3; axis++)
					middle[axis] += tile->verts[poly.verts[i] * 3 + axis] / poly.vertCount;
			const Point centre = ToGold(middle);

			for (int e = 0; e < poly.vertCount; e++)
			{
				if (poly.neis[e] != 0)
					continue; // Walkable into a neighbouring polygon.
				const Point a = ToGold(&tile->verts[poly.verts[e] * 3]);
				const Point b = ToGold(&tile->verts[poly.verts[(e + 1) % poly.vertCount] * 3]);
				const float dx = b.x - a.x, dy = b.y - a.y;
				const float length = sqrtf(dx * dx + dy * dy);
				if (length < 32.0f)
					continue;
				Point outward = { dy / length, -dx / length, 0.0f };
				if (outward.x * (centre.x - (a.x + b.x) * 0.5f) +
					outward.y * (centre.y - (a.y + b.y) * 0.5f) > 0.0f)
				{
					outward.x = -outward.x;
					outward.y = -outward.y;
				}

				// Evenly spaced samples, plus where the straight line to the
				// goal crosses this edge.
				std::vector<float> samples;
				const int spaced = static_cast<int>(length / 64.0f) + 1;
				for (int i = 0; i < spaced; i++)
					samples.push_back((i + 0.5f) / spaced);
				const float gx = walk.goal.x - walk.start.x, gy = walk.goal.y - walk.start.y;
				const float cross = dx * gy - dy * gx;
				if (fabsf(cross) > 0.001f)
				{
					const float t = ((walk.start.x - a.x) * gy - (walk.start.y - a.y) * gx) / cross;
					if (t * length >= 16.0f && (1.0f - t) * length >= 16.0f)
						samples.push_back(t);
				}

				for (size_t i = 0; i < samples.size(); i++)
				{
					Candidate candidate;
					candidate.edge.x = a.x + dx * samples[i];
					candidate.edge.y = a.y + dy * samples[i];
					candidate.edge.z = a.z + (b.z - a.z) * samples[i];
					candidate.outward = outward;
					candidate.takeoff = candidate.edge;
					candidate.takeoff.x -= outward.x * DROP_TAKEOFF_INSET;
					candidate.takeoff.y -= outward.y * DROP_TAKEOFF_INSET;
					candidate.bound = PointDistance(walk.start, candidate.takeoff) +
						PointDistance(candidate.takeoff, walk.goal);
					if (candidate.bound < walkLimit)
						candidates.push_back(candidate);
				}
			}
		}
		std::sort(candidates.begin(), candidates.end());

		const float walkRemaining = walk.complete ? 0.0f : PointDistance(walk.end, walk.goal);
		float bestLength = walkLimit, bestRemaining = walkRemaining - MIN_DROP_SAVING;
		bool bestComplete = false, found = false;
		std::vector<PathPoint> best, approach(maxPoints), continuation(maxPoints);
		DropInfo chosen = *drop;
		int tested = 0;
		for (size_t i = 0; i < candidates.size() && tested < MAX_DROP_LANDING_TESTS; i++)
		{
			const Candidate &candidate = candidates[i];
			if (candidate.bound >= bestLength)
				break;

			const float goldTakeoff[3] = { candidate.takeoff.x, candidate.takeoff.y, candidate.takeoff.z };
			float centre[3], nearest[3];
			ToRecast(goldTakeoff, centre);
			const float extents[3] = { 6.0f, 8.0f, 6.0f };
			const dtQueryFilter filter;
			dtPolyRef ref = 0;
			m_query->findNearestPoly(centre, extents, &filter, &ref, nearest);
			if (!ref || !HasFloorBelow(candidate.edge, candidate.outward))
				continue;
			const Point takeoff = ToGold(nearest);

			tested++;
			Point landing;
			if (!landingTest(candidate.edge, candidate.outward, landing, context) ||
				candidate.edge.z - landing.z < MIN_DROP_HEIGHT)
				continue;

			Route before, after;
			if (!MeasureRoute(start, takeoff, before) || !before.complete ||
				!MeasureRoute(landing, goal, after) || after.truncated)
				continue;
			const float total = before.length + PointDistance(takeoff, landing) + after.length;
			const float remaining = after.complete ? 0.0f : PointDistance(after.end, after.goal);
			if (after.complete)
			{
				if (total >= bestLength)
					continue;
			}
			// Without any walking route, one drop of several may be all that
			// is possible now: it must get closer and still have further to fall.
			else if (walk.complete || bestComplete || remaining >= bestRemaining ||
				after.goal.z > after.end.z - MIN_DROP_HEIGHT)
				continue;

			bool approachPartial = false, continuationPartial = false;
			int approachCount = FindPath(start, takeoff, &approach[0], maxPoints - 1,
				cornerClearance, &approachPartial);
			const int continuationCount = FindPath(landing, goal, &continuation[0], maxPoints,
				cornerClearance, &continuationPartial);
			if (approachCount < 1 || approachPartial || continuationCount < 1 ||
				fabsf(approach[approachCount - 1].pos.x - takeoff.x) > 8.0f ||
				fabsf(approach[approachCount - 1].pos.y - takeoff.y) > 8.0f)
				continue;

			best.assign(approach.begin(), approach.begin() + approachCount);
			if (approachCount == 1)
				best.push_back(best[0]);
			best.back().pos = takeoff;
			PathPoint landed = continuation[0];
			landed.pos = landing;
			landed.drop = true;
			landed.jump = false;
			best.push_back(landed);
			// A truncated continuation is recalculated after landing.
			for (int point = 1; point < continuationCount &&
				static_cast<int>(best.size()) < maxPoints; point++)
				best.push_back(continuation[point]);

			found = true;
			if (after.complete)
			{
				bestComplete = true;
				bestLength = total;
			}
			else
				bestRemaining = remaining;
			chosen.used = true;
			chosen.takeoff = takeoff;
			chosen.edge = candidate.edge;
			chosen.landing = landing;
			chosen.dropLength = total;
		}

		if (!found)
			return walkCount;
		for (size_t i = 0; i < best.size(); i++)
			out[i] = best[i];
		*drop = chosen;
		if (partial)
			*partial = !bestComplete;
		return static_cast<int>(best.size());
	}

	static float JumpFlightTime(float takeoffZ, float landingZ, float jumpVelocity, float gravity)
	{
		if (jumpVelocity <= 0.0f || gravity <= 0.0f)
			return 0.0f;
		const float height = landingZ - takeoffZ;
		const float discriminant = jumpVelocity * jumpVelocity - 2.0f * gravity * height;
		if (discriminant < 0.0f)
			return 0.0f;
		const float time = (jumpVelocity + sqrtf(discriminant)) / gravity;
		return time > 0.0f ? time : 0.0f;
	}

	static float PointEdgeDistance2D(const Point &point, const Point &a, const Point &b)
	{
		const float dx = b.x - a.x, dy = b.y - a.y;
		const float lengthSquared = dx * dx + dy * dy;
		float t = lengthSquared > 0.0001f ?
			((point.x - a.x) * dx + (point.y - a.y) * dy) / lengthSquared : 0.0f;
		t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
		const float px = a.x + dx * t, py = a.y + dy * t;
		const float ox = point.x - px, oy = point.y - py;
		return sqrtf(ox * ox + oy * oy);
	}

	void NavMesh::RebuildJumpLinks(void)
	{
		m_jumpLinks.clear();
		if (!IsLoaded())
			return;

		const dtNavMesh *mesh = static_cast<const dtNavMesh *>(m_mesh);
		const dtQueryFilter filter;
		int globalPolygonOffset = 0;
		for (int tileIndex = 0; tileIndex < mesh->getMaxTiles() &&
			static_cast<int>(m_jumpLinks.size()) < m_jumpSettings.maxLinks; tileIndex++)
		{
			const dtMeshTile *tile = mesh->getTile(tileIndex);
			if (!tile || !tile->header)
				continue;
			if (!tile->verts || !tile->polys)
			{
				globalPolygonOffset += tile->header->polyCount;
				continue;
			}

			const dtPolyRef base = mesh->getPolyRefBase(tile);
			for (int polygonIndex = 0; polygonIndex < tile->header->polyCount &&
				static_cast<int>(m_jumpLinks.size()) < m_jumpSettings.maxLinks; polygonIndex++)
			{
				const dtPoly &poly = tile->polys[polygonIndex];
				if (poly.flags == 0 || poly.getType() != DT_POLYTYPE_GROUND || poly.vertCount < 3)
					continue;

				float centreRecast[3] = { 0.0f, 0.0f, 0.0f };
				for (int vertex = 0; vertex < poly.vertCount; vertex++)
				{
					const float *v = &tile->verts[poly.verts[vertex] * 3];
					centreRecast[0] += v[0] / poly.vertCount;
					centreRecast[1] += v[1] / poly.vertCount;
					centreRecast[2] += v[2] / poly.vertCount;
				}
				const Point centre = ToGold(centreRecast);
				const dtPolyRef sourceRef = base | static_cast<dtPolyRef>(polygonIndex);
				unsigned char sourceArea = AREA_STAND;
				mesh->getPolyArea(sourceRef, &sourceArea);
				if (sourceArea == AREA_CROUCH)
					continue;

				const auto collectNeighbors = [mesh](dtPolyRef ref,
					std::vector<dtPolyRef> &neighbors)
				{
					const dtMeshTile *neighborTile = 0;
					const dtPoly *neighborPoly = 0;
					if (dtStatusFailed(mesh->getTileAndPolyByRef(ref,
						&neighborTile, &neighborPoly)) || !neighborTile ||
						!neighborTile->header || !neighborPoly)
						return;

					for (unsigned int linkIndex = neighborPoly->firstLink;
						linkIndex != DT_NULL_LINK &&
						linkIndex < static_cast<unsigned int>(neighborTile->header->maxLinkCount);
						linkIndex = neighborTile->links[linkIndex].next)
					{
						const dtLink &link = neighborTile->links[linkIndex];
						if (!link.ref)
							continue;
						const dtMeshTile *targetTile = 0;
						const dtPoly *targetPoly = 0;
						if (dtStatusFailed(mesh->getTileAndPolyByRef(link.ref,
							&targetTile, &targetPoly)) || !targetTile || !targetPoly ||
							targetPoly->flags == 0 ||
							targetPoly->getType() != DT_POLYTYPE_GROUND)
							continue;
						neighbors.push_back(link.ref);
					}
				};
				std::vector<dtPolyRef> nearbyPolygons;
				jump_detail::CollectConnectionNeighborhood(sourceRef, 3,
					collectNeighbors, nearbyPolygons);

				for (int edgeIndex = 0; edgeIndex < poly.vertCount &&
					static_cast<int>(m_jumpLinks.size()) < m_jumpSettings.maxLinks; edgeIndex++)
				{
					if (poly.neis[edgeIndex] != 0)
						continue;

					const Point a = ToGold(&tile->verts[poly.verts[edgeIndex] * 3]);
					const Point b = ToGold(&tile->verts[poly.verts[(edgeIndex + 1) % poly.vertCount] * 3]);
					const float edgeDx = b.x - a.x, edgeDy = b.y - a.y;
					const float edgeLength = sqrtf(edgeDx * edgeDx + edgeDy * edgeDy);
					if (edgeLength < m_jumpSettings.minEdgeLength)
						continue;

					Point outward = { edgeDy / edgeLength, -edgeDx / edgeLength, 0.0f };
					const float middleX = (a.x + b.x) * 0.5f;
					const float middleY = (a.y + b.y) * 0.5f;
					if (outward.x * (centre.x - middleX) +
						outward.y * (centre.y - middleY) > 0.0f)
					{
						outward.x = -outward.x;
						outward.y = -outward.y;
					}

					const int samples = static_cast<int>(ceilf(edgeLength / m_jumpSettings.edgeSampleSpacing));
					for (int sample = 0; sample < samples &&
						static_cast<int>(m_jumpLinks.size()) < m_jumpSettings.maxLinks; sample++)
					{
						const float t = (sample + 0.5f) / samples;
						const Point edge = {
							a.x + edgeDx * t, a.y + edgeDy * t,
							a.z + (b.z - a.z) * t
						};
						const Point requestedTakeoff = {
							edge.x - outward.x * m_jumpSettings.takeoffInset,
							edge.y - outward.y * m_jumpSettings.takeoffInset, edge.z
						};
						const float goldTakeoff[3] = {
							requestedTakeoff.x, requestedTakeoff.y, requestedTakeoff.z
						};
						float recastTakeoff[3], nearestTakeoff[3];
						ToRecast(goldTakeoff, recastTakeoff);
						const float sourceExtents[3] = { m_jumpSettings.takeoffProbeHorizontal, m_jumpSettings.takeoffProbeVertical, m_jumpSettings.takeoffProbeHorizontal };
						dtPolyRef takeoffRef = 0;
						if (dtStatusFailed(m_query->findNearestPoly(recastTakeoff, sourceExtents,
							&filter, &takeoffRef, nearestTakeoff)) || takeoffRef != sourceRef)
							continue;
						const Point takeoff = ToGold(nearestTakeoff);
						if (PointEdgeDistance2D(takeoff, a, b) < m_jumpSettings.takeoffEdgeClearance)
							continue;
						const Point takeoffMins = { takeoff.x - 16.0f, takeoff.y - 16.0f, takeoff.z - 2.0f };
						const Point takeoffMaxs = { takeoff.x + 16.0f, takeoff.y + 16.0f, takeoff.z + 2.0f };
						if (IsCrouchOverlappingBounds(takeoffMins, takeoffMaxs))
							continue;

						for (float probeDistance = m_jumpSettings.probeStartDistance;
							probeDistance <= m_jumpSettings.maxDiscoveryDistance; probeDistance += m_jumpSettings.probeStep)
						{
							const float goldProbe[3] = {
								edge.x + outward.x * probeDistance,
								edge.y + outward.y * probeDistance, edge.z
							};
							float recastProbe[3], nearestLanding[3];
							ToRecast(goldProbe, recastProbe);
							const float landingExtents[3] = { m_jumpSettings.landingProbeHorizontal, m_jumpSettings.landingProbeVertical, m_jumpSettings.landingProbeHorizontal };
							dtPolyRef landingRef = 0;
							if (dtStatusFailed(m_query->findNearestPoly(recastProbe, landingExtents,
								&filter, &landingRef, nearestLanding)) || !landingRef)
								continue;
							if (std::find(nearbyPolygons.begin(), nearbyPolygons.end(),
								landingRef) != nearbyPolygons.end())
								continue;

							unsigned char landingArea = AREA_STAND;
							mesh->getPolyArea(landingRef, &landingArea);
							if (landingArea == AREA_CROUCH)
								continue;
							const dtMeshTile *landingTile = 0;
							const dtPoly *landingPoly = 0;
							if (dtStatusFailed(mesh->getTileAndPolyByRef(landingRef,
								&landingTile, &landingPoly)) || !landingTile || !landingPoly ||
								landingPoly->flags == 0 ||
								landingPoly->getType() != DT_POLYTYPE_GROUND ||
								landingPoly->vertCount < 3)
								continue;

							float targetCentreRecast[3] = { 0.0f, 0.0f, 0.0f };
							for (int vertex = 0; vertex < landingPoly->vertCount; vertex++)
							{
								const float *v = &landingTile->verts[landingPoly->verts[vertex] * 3];
								targetCentreRecast[0] += v[0] / landingPoly->vertCount;
								targetCentreRecast[1] += v[1] / landingPoly->vertCount;
								targetCentreRecast[2] += v[2] / landingPoly->vertCount;
							}
							const Point targetCentre = ToGold(targetCentreRecast);
							Point closest = ToGold(nearestLanding);
							const float inwardX = targetCentre.x - closest.x;
							const float inwardY = targetCentre.y - closest.y;
							const float inwardLength = sqrtf(inwardX * inwardX + inwardY * inwardY);
							if (inwardLength > 0.01f)
							{
								const float inset = inwardLength < m_jumpSettings.landingInset ?
									inwardLength : m_jumpSettings.landingInset;
								closest.x += inwardX / inwardLength * inset;
								closest.y += inwardY / inwardLength * inset;
							}
							const float goldLanding[3] = { closest.x, closest.y, closest.z };
							float recastLanding[3], projectedLanding[3];
							ToRecast(goldLanding, recastLanding);
							if (dtStatusFailed(m_query->closestPointOnPoly(landingRef,
								recastLanding, projectedLanding, 0)))
								continue;
							const Point landing = ToGold(projectedLanding);
							const Point landingMins = { landing.x - 16.0f, landing.y - 16.0f, landing.z - 2.0f };
							const Point landingMaxs = { landing.x + 16.0f, landing.y + 16.0f, landing.z + 2.0f };
							if (IsCrouchOverlappingBounds(landingMins, landingMaxs))
								continue;

							float minInset = FLT_MAX;
							for (int targetEdge = 0; targetEdge < landingPoly->vertCount; targetEdge++)
							{
								const Point targetA = ToGold(&landingTile->verts[
									landingPoly->verts[targetEdge] * 3]);
								const Point targetB = ToGold(&landingTile->verts[
									landingPoly->verts[(targetEdge + 1) % landingPoly->vertCount] * 3]);
								const float distance = PointEdgeDistance2D(landing, targetA, targetB);
								if (distance < minInset)
									minInset = distance;
							}
							if (minInset < m_jumpSettings.landingEdgeClearance)
								continue;

							const float dx = landing.x - takeoff.x;
							const float dy = landing.y - takeoff.y;
							const float horizontalDistance = sqrtf(dx * dx + dy * dy);
							// Only genuine jumps are represented as off-mesh links.
							if (horizontalDistance < m_jumpSettings.minDistance ||
								horizontalDistance > m_jumpSettings.maxDiscoveryDistance)
								continue;

							JumpLinkInfo link;
							link.sourcePolygonIndex = globalPolygonOffset + polygonIndex;
							link.sourceEdgeIndex = edgeIndex;
							link.edgeA = a;
							link.edgeB = b;
							link.takeoff = takeoff;
							link.landing = landing;
							link.horizontalDistance = horizontalDistance;
							// Keep the shortest real-jump landing per boundary edge.
							bool merged = false;
							for (size_t back = m_jumpLinks.size(); !merged && back > 0 &&
								m_jumpLinks[back - 1].sourcePolygonIndex == link.sourcePolygonIndex &&
								m_jumpLinks[back - 1].sourceEdgeIndex == link.sourceEdgeIndex; back--)
							{
								JumpLinkInfo &other = m_jumpLinks[back - 1];
								if (link.horizontalDistance < other.horizontalDistance)
									other = link;
								merged = true;
							}
							if (!merged)
								m_jumpLinks.push_back(link);
							break;
						}
					}
				}
			}
			globalPolygonOffset += tile->header->polyCount;
		}
	}


	int NavMesh::FilterJumpLinks(float jumpVelocity, float gravity, JumpArcTest arcTest, void *context)
	{
		if (!arcTest || jumpVelocity <= 0.0f || gravity <= 0.0f)
		{
			m_jumpLinks.clear();
			return 0;
		}

		size_t writeIndex = 0;
		for (size_t i = 0; i < m_jumpLinks.size(); i++)
		{
			JumpLinkInfo &link = m_jumpLinks[i];
			if (link.horizontalDistance < m_jumpSettings.minDistance)
				continue;
			const float flightTime = JumpFlightTime(link.takeoff.z, link.landing.z,
				jumpVelocity, gravity);
			if (flightTime <= 0.0f)
				continue;
			if (!arcTest(link.takeoff, link.landing,
				link.horizontalDistance / flightTime, context))
				continue;

			if (writeIndex != i)
				m_jumpLinks[writeIndex] = link;
			writeIndex++;
		}
		m_jumpLinks.resize(writeIndex);
		return static_cast<int>(m_jumpLinks.size());
	}


	int NavMesh::FindJumpRoute(const Point &start, const Point &goal, PathPoint *out,
		int maxPoints, float cornerClearance, float maxSpeed, float jumpVelocity,
		float gravity, float baselineRouteLength, bool *partial, JumpInfo *jump,
		JumpSearchDiagnostics *diagnostics) const
	{
		if (partial)
			*partial = false;
		if (jump)
			*jump = JumpInfo();
		if (diagnostics)
		{
			*diagnostics = JumpSearchDiagnostics();
			diagnostics->totalLinks = static_cast<int>(m_jumpLinks.size());
		}
		// Navigation currently stores at most 32 waypoints per NPC.
		if (maxPoints > 32)
			maxPoints = 32;
		if (!IsLoaded() || !out || maxPoints < 3 || !jump ||
			maxSpeed <= 0.0f || jumpVelocity <= 0.0f || gravity <= 0.0f ||
			m_jumpLinks.empty())
			return 0;

		struct Candidate
		{
			size_t index;
			float lowerBound;
		};
		Candidate candidates[MAX_JUMP_ROUTE_CANDIDATES];
		const int candidateLimit = m_jumpSettings.maxRouteCandidates < 1 ? 1 :
			(m_jumpSettings.maxRouteCandidates > MAX_JUMP_ROUTE_CANDIDATES ? MAX_JUMP_ROUTE_CANDIDATES : m_jumpSettings.maxRouteCandidates);
		int candidateCount = 0;

		// Keep only the best bounded candidate set without allocating or
		// sorting a temporary vector for every NPC route query.
		for (size_t i = 0; i < m_jumpLinks.size(); i++)
		{
			const JumpLinkInfo &link = m_jumpLinks[i];
			const float flightTime = JumpFlightTime(link.takeoff.z, link.landing.z,
				jumpVelocity, gravity);
			if (flightTime <= 0.0f)
			{
				if (diagnostics) diagnostics->otherRejected++;
				continue;
			}
			const float requiredSpeed = link.horizontalDistance / flightTime;
			if (diagnostics && requiredSpeed > diagnostics->highestRequiredSpeed)
				diagnostics->highestRequiredSpeed = requiredSpeed;
			if (link.horizontalDistance < m_jumpSettings.minDistance)
			{
				if (diagnostics) diagnostics->otherRejected++;
				continue;
			}
			if (requiredSpeed * 1.05f > maxSpeed ||
				requiredSpeed < m_jumpSettings.minHorizontalSpeed)
			{
				if (diagnostics) diagnostics->speedRejected++;
				continue;
			}

			const float lowerBound = PointDistance(start, link.takeoff) +
				link.horizontalDistance + PointDistance(link.landing, goal);
			if (baselineRouteLength >= 0.0f &&
				lowerBound >= baselineRouteLength - m_jumpSettings.routeSaving)
			{
				if (diagnostics) diagnostics->routeRejected++;
				continue;
			}

			int insert = candidateCount;
			if (insert == candidateLimit)
			{
				if (lowerBound >= candidates[insert - 1].lowerBound)
					continue;
				insert--;
			}
			else
				candidateCount++;

			while (insert > 0 && lowerBound < candidates[insert - 1].lowerBound)
			{
				candidates[insert] = candidates[insert - 1];
				insert--;
			}
			candidates[insert].index = i;
			candidates[insert].lowerBound = lowerBound;
		}

		if (diagnostics)
			diagnostics->candidateLinks = candidateCount;

		const float initialDistance = PointDistance(start, goal);
		float bestScore = baselineRouteLength >= 0.0f ?
			baselineRouteLength - m_jumpSettings.routeSaving : FLT_MAX;
		float bestRemaining = initialDistance - m_jumpSettings.routeSaving;
		bool found = false, bestPartial = true;
		PathPoint best[32], approach[32], continuation[32];
		int bestCount = 0;
		JumpInfo chosen = JumpInfo();

		// Static geometry was validated once while the navmesh was loaded/built.
		// Runtime work is limited to two bounded Detour path queries per candidate.
		for (int i = 0; i < candidateCount; i++)
		{
			if (candidates[i].lowerBound >= bestScore)
				break;

			const JumpLinkInfo &link = m_jumpLinks[candidates[i].index];
			const float flightTime = JumpFlightTime(link.takeoff.z, link.landing.z,
				jumpVelocity, gravity);
			if (flightTime <= 0.0f)
				continue;

			const float dx = link.landing.x - link.takeoff.x;
			const float dy = link.landing.y - link.takeoff.y;
			const float horizontalDistance = sqrtf(dx * dx + dy * dy);
			const float horizontalSpeed = horizontalDistance / flightTime;
			if (horizontalSpeed * 1.05f > maxSpeed ||
				horizontalSpeed < m_jumpSettings.minHorizontalSpeed)
				continue;

			bool approachPartial = false, continuationPartial = false;
			const int approachCount = FindPath(start, link.takeoff, approach,
				maxPoints - 1, cornerClearance, &approachPartial);
			if (approachCount < 1 || approachPartial)
			{
				if (diagnostics) diagnostics->approachRejected++;
				continue;
			}

			const Point &lastApproach = approach[approachCount - 1].pos;
			if (fabsf(lastApproach.x - link.takeoff.x) > 8.0f ||
				fabsf(lastApproach.y - link.takeoff.y) > 8.0f ||
				fabsf(lastApproach.z - link.takeoff.z) > 8.0f)
			{
				if (diagnostics) diagnostics->approachRejected++;
				continue;
			}

			bool crouchOnApproach = false;
			float approachLength = 0.0f;
			for (int point = 0; point < approachCount; point++)
			{
				crouchOnApproach = crouchOnApproach || approach[point].crouch;
				if (point > 0)
					approachLength += PointDistance(approach[point - 1].pos, approach[point].pos);
			}
			if (crouchOnApproach)
			{
				if (diagnostics) diagnostics->approachRejected++;
				continue;
			}

			const int continuationCount = FindPath(link.landing, goal, continuation,
				maxPoints, cornerClearance, &continuationPartial);
			if (continuationCount < 1 || continuation[0].crouch)
			{
				if (diagnostics) diagnostics->landingRejected++;
				continue;
			}

			float continuationLength = 0.0f;
			for (int point = 1; point < continuationCount; point++)
				continuationLength += PointDistance(continuation[point - 1].pos, continuation[point].pos);

			const float remaining = continuationPartial ?
				PointDistance(continuation[continuationCount - 1].pos, goal) : 0.0f;
			if (continuationPartial && remaining >= bestRemaining)
			{
				if (diagnostics) diagnostics->landingRejected++;
				continue;
			}

			const float routeScore = approachLength + horizontalDistance +
				continuationLength + remaining;
			if (routeScore >= bestScore)
			{
				if (diagnostics) diagnostics->routeRejected++;
				continue;
			}

			bestCount = 0;
			for (int point = 0; point < approachCount && bestCount < maxPoints; point++)
				best[bestCount++] = approach[point];
			if (approachCount == 1 && bestCount < maxPoints)
				best[bestCount++] = best[0];

			best[bestCount - 1].pos = link.takeoff;
			best[bestCount - 1].drop = false;
			best[bestCount - 1].jump = false;

			PathPoint landed = continuation[0];
			landed.pos = link.landing;
			landed.drop = false;
			landed.jump = true;
			if (bestCount < maxPoints)
				best[bestCount++] = landed;

			int copiedContinuation = 0;
			for (int point = 1; point < continuationCount && bestCount < maxPoints; point++)
			{
				best[bestCount++] = continuation[point];
				copiedContinuation++;
			}

			bestPartial = continuationPartial ||
				copiedContinuation < continuationCount - 1;
			bestScore = routeScore;
			bestRemaining = remaining;
			found = true;

			chosen.used = true;
			chosen.sourcePolygonIndex = link.sourcePolygonIndex;
			chosen.sourceEdgeIndex = link.sourceEdgeIndex;
			chosen.edgeA = link.edgeA;
			chosen.edgeB = link.edgeB;
			chosen.takeoff = link.takeoff;
			chosen.landing = link.landing;
			chosen.horizontalSpeed = horizontalSpeed;
			chosen.flightTime = flightTime;
			chosen.routeLength = routeScore;
		}

		if (diagnostics)
			diagnostics->accepted = found ? 1 : 0;
		if (!found)
			return 0;
		for (int i = 0; i < bestCount; i++)
			out[i] = best[i];
		*jump = chosen;
		if (partial)
			*partial = bestPartial;
		return bestCount;
	}

	// Populate the information and perimeter for a selected active ground polygon.
	static float DebugHorizontalDistanceSquared(const float *a, const float *b)
	{
		const float dx = a[0] - b[0], dz = a[2] - b[2];
		return dx * dx + dz * dz;
	}
	static void DebugPolygonCentre(const dtMeshTile *tile, const dtPoly *poly, float centre[3])
	{
		centre[0] = centre[1] = centre[2] = 0.0f;
		for (int i = 0; i < poly->vertCount; i++)
		{
			const float *v = &tile->verts[poly->verts[i] * 3];
			centre[0] += v[0]; centre[1] += v[1]; centre[2] += v[2];
		}
		const float inv = 1.0f / static_cast<float>(poly->vertCount);
		centre[0] *= inv; centre[1] *= inv; centre[2] *= inv;
	}
	static void DebugClosestPointOnEdgeXZ(const float *point, const float *a,
		const float *b, float closest[3])
	{
		const float dx = b[0] - a[0], dz = b[2] - a[2];
		const float len2 = dx * dx + dz * dz;
		float t = len2 > 0.000001f ? ((point[0] - a[0]) * dx + (point[2] - a[2]) * dz) / len2 : 0.0f;
		t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
		closest[0] = a[0] + (b[0] - a[0]) * t;
		closest[1] = a[1] + (b[1] - a[1]) * t;
		closest[2] = a[2] + (b[2] - a[2]) * t;
	}
	static bool BuildConnectionDebugEndpoints(const dtNavMesh *mesh,
		const dtMeshTile *sourceTile, const dtPoly *sourcePoly, const dtLink &link,
		Point &from, Point &to, bool &step)
	{
		const dtMeshTile *targetTile = 0;
		const dtPoly *targetPoly = 0;
		if (!link.ref || dtStatusFailed(mesh->getTileAndPolyByRef(link.ref, &targetTile, &targetPoly)) ||
			!targetTile || !targetPoly || targetPoly->flags == 0 ||
			targetPoly->getType() != DT_POLYTYPE_GROUND || targetPoly->vertCount < 3)
			return false;

		float sourceCentre[3], targetCentre[3];
		DebugPolygonCentre(sourceTile, sourcePoly, sourceCentre);
		DebugPolygonCentre(targetTile, targetPoly, targetCentre);
		float sourceMid[3], targetMid[3];
		bool matchedPortal = link.edge < sourcePoly->vertCount;
		if (matchedPortal)
		{
			const float *a = &sourceTile->verts[sourcePoly->verts[link.edge] * 3];
			const float *b = &sourceTile->verts[sourcePoly->verts[(link.edge + 1) % sourcePoly->vertCount] * 3];
			float tMin = 0.0f, tMax = 1.0f;
			if (link.side != 0xff)
			{
				tMin = static_cast<float>(link.bmin) / 255.0f;
				tMax = static_cast<float>(link.bmax) / 255.0f;
				if (tMax - tMin < 0.001f) { tMin = 0.0f; tMax = 1.0f; }
			}
			float portalA[3], portalB[3];
			for (int k = 0; k < 3; k++)
			{
				portalA[k] = a[k] + (b[k] - a[k]) * tMin;
				portalB[k] = a[k] + (b[k] - a[k]) * tMax;
			}
			float bestCost = FLT_MAX, bestA[3] = {0,0,0}, bestB[3] = {0,0,0};
			for (int edge = 0; edge < targetPoly->vertCount; edge++)
			{
				const float *ta = &targetTile->verts[targetPoly->verts[edge] * 3];
				const float *tb = &targetTile->verts[targetPoly->verts[(edge + 1) % targetPoly->vertCount] * 3];
				float pa[3], pb[3];
				DebugClosestPointOnEdgeXZ(portalA, ta, tb, pa);
				DebugClosestPointOnEdgeXZ(portalB, ta, tb, pb);
				const float cost = DebugHorizontalDistanceSquared(portalA, pa) +
					DebugHorizontalDistanceSquared(portalB, pb);
				if (cost < bestCost) { bestCost = cost; memcpy(bestA, pa, sizeof(bestA)); memcpy(bestB, pb, sizeof(bestB)); }
			}
			if (bestCost <= 4096.0f)
			{
				for (int k = 0; k < 3; k++)
				{
					sourceMid[k] = (portalA[k] + portalB[k]) * 0.5f;
					targetMid[k] = (bestA[k] + bestB[k]) * 0.5f;
				}
			}
			else matchedPortal = false;
		}
		if (!matchedPortal)
		{
			memcpy(sourceMid, sourceCentre, sizeof(sourceMid));
			memcpy(targetMid, targetCentre, sizeof(targetMid));
		}
		// Nudge each endpoint into its own polygon so a level shared portal has
		// a visible connector rather than a zero-length line.
		const float sdx = sourceCentre[0] - sourceMid[0], sdz = sourceCentre[2] - sourceMid[2];
		const float sl = sqrtf(sdx * sdx + sdz * sdz);
		if (sl > 0.001f) { sourceMid[0] += sdx * 4.0f / sl; sourceMid[2] += sdz * 4.0f / sl; }
		const float tdx = targetCentre[0] - targetMid[0], tdz = targetCentre[2] - targetMid[2];
		const float tl = sqrtf(tdx * tdx + tdz * tdz);
		if (tl > 0.001f) { targetMid[0] += tdx * 4.0f / tl; targetMid[2] += tdz * 4.0f / tl; }
		from = ToGold(sourceMid);
		to = ToGold(targetMid);
		step = fabsf(sourceMid[1] - targetMid[1]) >= 1.0f;
		return true;
	}
	static void PopulatePolygonDebugInfo(const dtNavMesh *mesh,
		const dtMeshTile *tile, const dtPoly *poly, int polygonIndex,
		const float *surfacePosition, PolygonDebugInfo &info,
		NavMesh::EdgeVisitor edgeVisit, NavMesh::PolygonVisitor polygonVisit,
		NavMesh::ConnectionVisitor connectionVisit)
	{
		info.polygonIndex = polygonIndex;
		info.vertexCount = poly->vertCount;
		info.connectedPolygons = 0;
		info.crouch = poly->getArea() == AREA_CROUCH;
		info.surfacePosition = ToGold(surfacePosition);
		std::vector<dtPolyRef> connected;
		std::vector<const dtLink *> links;
		for (unsigned int index = poly->firstLink;
			index != DT_NULL_LINK && index < static_cast<unsigned int>(tile->header->maxLinkCount);
			index = tile->links[index].next)
		{
			const dtLink &link = tile->links[index];
			if (!link.ref) continue;
			const dtMeshTile *targetTile = 0;
			const dtPoly *targetPoly = 0;
			if (dtStatusFailed(mesh->getTileAndPolyByRef(link.ref, &targetTile, &targetPoly)) ||
				!targetTile || !targetPoly || targetPoly->flags == 0 ||
				targetPoly->getType() != DT_POLYTYPE_GROUND)
				continue;
			if (std::find(connected.begin(), connected.end(), link.ref) != connected.end()) continue;
			connected.push_back(link.ref);
			links.push_back(&link);
		}
		info.connectedPolygons = static_cast<int>(connected.size());
		if (edgeVisit)
		{
			for (int edge = 0; edge < poly->vertCount; edge++)
			{
				const int a = poly->verts[edge], b = poly->verts[(edge + 1) % poly->vertCount];
				edgeVisit(ToGold(&tile->verts[a * 3]), ToGold(&tile->verts[b * 3]), info.crouch);
			}
		}
		if (polygonVisit)
		{
			Point vertices[DT_VERTS_PER_POLYGON];
			for (int i = 0; i < poly->vertCount; i++)
				vertices[i] = ToGold(&tile->verts[poly->verts[i] * 3]);
			polygonVisit(vertices, poly->vertCount);
		}
		if (connectionVisit)
		{
			for (size_t i = 0; i < links.size(); i++)
			{
				Point from, to; bool step = false;
				if (BuildConnectionDebugEndpoints(mesh, tile, poly, *links[i], from, to, step))
					connectionVisit(from, to, step);
			}
		}
	}

	// ZBot's GetNavArea equivalent: choose the highest active polygon directly
	// beneath the world trace point. The 5-unit upward bias handles small trace
	// discrepancies; the 120-unit beneath limit matches bot_nav_edit selection.
	bool NavMesh::VisitPolygonAtPoint(const Point &position, PolygonDebugInfo &info,
		EdgeVisitor visit) const
	{
		if (!IsLoaded())
			return false;

		const float gold[3] = { position.x, position.y, position.z };
		float query[3];
		ToRecast(gold, query);
		query[1] += 5.0f;

		const float lowestHeight = position.z - 120.0f;
		float highestHeight = -FLT_MAX;
		float bestSurface[3] = { 0.0f, 0.0f, 0.0f };
		const dtMeshTile *bestTile = 0;
		const dtPoly *bestPoly = 0;
		int bestIndex = -1;
		int globalPolyOffset = 0;

		const dtNavMesh *mesh = static_cast<const dtNavMesh *>(m_mesh);
		for (int tileIndex = 0; tileIndex < mesh->getMaxTiles(); tileIndex++)
		{
			const dtMeshTile *tile = mesh->getTile(tileIndex);
			if (!tile || !tile->header)
				continue;

			if (!tile->verts || !tile->polys)
			{
				globalPolyOffset += tile->header->polyCount;
				continue;
			}

			const dtPolyRef base = mesh->getPolyRefBase(tile);
			for (int polyIndex = 0; polyIndex < tile->header->polyCount; polyIndex++)
			{
				const dtPoly &poly = tile->polys[polyIndex];
				if (poly.flags == 0 || poly.getType() != DT_POLYTYPE_GROUND ||
					poly.vertCount < 3)
					continue;

				const dtPolyRef ref = base | static_cast<dtPolyRef>(polyIndex);
				float closest[3];
				bool overPoly = false;
				if (dtStatusFailed(m_query->closestPointOnPoly(
					ref, query, closest, &overPoly)) || !overPoly)
					continue;

				// The trace point may be slightly inside solid geometry. Match
				// ZBot: reject areas above the biased cursor or more than 120 below.
				if (closest[1] > query[1] || closest[1] < lowestHeight ||
					closest[1] <= highestHeight)
					continue;

				highestHeight = closest[1];
				bestSurface[0] = query[0];
				bestSurface[1] = closest[1];
				bestSurface[2] = query[2];
				bestTile = tile;
				bestPoly = &poly;
				bestIndex = globalPolyOffset + polyIndex;
			}

			globalPolyOffset += tile->header->polyCount;
		}

		if (!bestTile || !bestPoly)
			return false;

		PopulatePolygonDebugInfo(mesh, bestTile, bestPoly, bestIndex,
			bestSurface, info, visit, 0, 0);
		return true;
	}

	// ZBot's GetNearestNavArea fallback: when no area lies immediately under
	// the cursor, choose the closest polygon to the ground position, but only
	// when the game-side visibility test confirms an unobstructed line of sight.
	bool NavMesh::VisitNearestPolygon(const Point &groundPosition,
		PolygonVisibilityTest visible, PolygonDebugInfo &info, EdgeVisitor visit) const
	{
		if (!IsLoaded())
			return false;

		const Point source = {
			groundPosition.x, groundPosition.y, groundPosition.z + 36.0f
		};
		const float gold[3] = {
			groundPosition.x, groundPosition.y, groundPosition.z
		};
		float query[3];
		ToRecast(gold, query);

		const dtNavMesh *mesh = static_cast<const dtNavMesh *>(m_mesh);
		const dtMeshTile *bestTile = 0;
		const dtPoly *bestPoly = 0;
		int bestIndex = -1;
		float bestDistanceSquared = 100000000.0f;
		float bestSurface[3] = { 0.0f, 0.0f, 0.0f };
		int globalPolyOffset = 0;

		for (int tileIndex = 0; tileIndex < mesh->getMaxTiles(); tileIndex++)
		{
			const dtMeshTile *tile = mesh->getTile(tileIndex);
			if (!tile || !tile->header)
				continue;

			if (!tile->verts || !tile->polys)
			{
				globalPolyOffset += tile->header->polyCount;
				continue;
			}

			const dtPolyRef base = mesh->getPolyRefBase(tile);
			for (int polyIndex = 0; polyIndex < tile->header->polyCount; polyIndex++)
			{
				const dtPoly &poly = tile->polys[polyIndex];
				if (poly.flags == 0 || poly.getType() != DT_POLYTYPE_GROUND ||
					poly.vertCount < 3)
					continue;

				const dtPolyRef ref = base | static_cast<dtPolyRef>(polyIndex);
				float closest[3];
				if (dtStatusFailed(m_query->closestPointOnPoly(
					ref, query, closest, 0)))
					continue;

				const Point floorPoint = ToGold(closest);
				const float dx = floorPoint.x - source.x;
				const float dy = floorPoint.y - source.y;
				const float dz = floorPoint.z - source.z;
				const float distanceSquared = dx * dx + dy * dy + dz * dz;
				if (distanceSquared >= bestDistanceSquared)
					continue;

				Point target = floorPoint;
				target.z += 36.0f;
				if (visible && !visible(source, target))
					continue;

				bestDistanceSquared = distanceSquared;
				bestTile = tile;
				bestPoly = &poly;
				bestIndex = globalPolyOffset + polyIndex;
				bestSurface[0] = closest[0];
				bestSurface[1] = closest[1];
				bestSurface[2] = closest[2];
			}

			globalPolyOffset += tile->header->polyCount;
		}

		if (!bestTile || !bestPoly)
			return false;

		PopulatePolygonDebugInfo(mesh, bestTile, bestPoly, bestIndex,
			bestSurface, info, visit, 0, 0);
		return true;
	}


	
	static bool VisitPolygonDebugByIndex(const dtNavMesh *mesh, int index,
		PolygonDebugInfo &info, NavMesh::PolygonVisitor polygonVisit,
		NavMesh::ConnectionVisitor connectionVisit,
		const std::vector<JumpLinkInfo> &jumpLinks, JumpLinkVisitor jumpVisit)
	{
		if (!mesh || index < 0) return false;
		int offset = 0;
		for (int tileIndex = 0; tileIndex < mesh->getMaxTiles(); tileIndex++)
		{
			const dtMeshTile *tile = mesh->getTile(tileIndex);
			if (!tile || !tile->header) continue;
			if (index >= offset && index < offset + tile->header->polyCount)
			{
				const int local = index - offset;
				if (!tile->verts || !tile->polys) return false;
				const dtPoly *poly = &tile->polys[local];
				if (poly->flags == 0 || poly->getType() != DT_POLYTYPE_GROUND) return false;
				float surface[3];
				const float gold[3] = { info.surfacePosition.x, info.surfacePosition.y, info.surfacePosition.z };
				ToRecast(gold, surface);
				PopulatePolygonDebugInfo(mesh, tile, poly, index, surface, info, 0,
					polygonVisit, connectionVisit);
				if (jumpVisit)
				{
					for (size_t link = 0; link < jumpLinks.size(); link++)
					{
						if (jumpLinks[link].sourcePolygonIndex == index)
							jumpVisit(jumpLinks[link].edgeA, jumpLinks[link].edgeB,
								jumpLinks[link].landing);
					}
				}
				return true;
			}
			offset += tile->header->polyCount;
		}
		return false;
	}

	bool NavMesh::VisitPolygonAtPointDetailed(const Point &position, PolygonDebugInfo &info,
		PolygonVisitor polygonVisit, ConnectionVisitor connectionVisit,
		JumpLinkVisitor jumpVisit) const
	{
		if (!VisitPolygonAtPoint(position, info, 0)) return false;
		return VisitPolygonDebugByIndex(static_cast<const dtNavMesh *>(m_mesh),
			info.polygonIndex, info, polygonVisit, connectionVisit, m_jumpLinks, jumpVisit);
	}

	bool NavMesh::VisitNearestPolygonDetailed(const Point &groundPosition,
		PolygonVisibilityTest visible, PolygonDebugInfo &info,
		PolygonVisitor polygonVisit, ConnectionVisitor connectionVisit,
		JumpLinkVisitor jumpVisit) const
	{
		if (!VisitNearestPolygon(groundPosition, visible, info, 0)) return false;
		return VisitPolygonDebugByIndex(static_cast<const dtNavMesh *>(m_mesh),
			info.polygonIndex, info, polygonVisit, connectionVisit, m_jumpLinks, jumpVisit);
	}

	bool NavMesh::VisitPolygonByIndexDetailed(int polygonIndex, const Point &surfacePosition,
		PolygonVisitor polygonVisit) const
	{
		if (!IsLoaded()) return false;
		PolygonDebugInfo info;
		info.polygonIndex = polygonIndex;
		info.surfacePosition = surfacePosition;
		return VisitPolygonDebugByIndex(static_cast<const dtNavMesh *>(m_mesh),
			polygonIndex, info, polygonVisit, 0, m_jumpLinks, 0);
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
		if (!IsLoaded() || !visit || radius < 0.0f || maxEdges <= 0)
			return;

		const dtMeshTile *tile = static_cast<const dtNavMesh *>(m_mesh)->getTile(0);
		if (!tile || !tile->header)
			return;

		struct NearbyPoly
		{
			int index;
			float distanceSquared;
		};

		// Compare the requested location to the actual polygon surface, not its
		// centre. A large polygon can cover the player/crosshair while its centre
		// is hundreds of units away.
		const float goldCentre[3] = { centre.x, centre.y, centre.z };
		float query[3];
		ToRecast(goldCentre, query);
		const float radiusSquared = radius * radius;
		const dtPolyRef base = m_mesh->getPolyRefBase(tile);
		std::vector<NearbyPoly> nearby;
		nearby.reserve(tile->header->polyCount);

		for (int i = 0; i < tile->header->polyCount; i++)
		{
			const dtPoly &poly = tile->polys[i];
			if (poly.flags == 0 || poly.getType() != DT_POLYTYPE_GROUND)
				continue;

			float closest[3];
			bool overPoly = false;
			if (dtStatusFailed(m_query->closestPointOnPoly(base | static_cast<dtPolyRef>(i),
				query, closest, &overPoly)))
				continue;

			const float dx = closest[0] - query[0];
			const float dy = closest[1] - query[1];
			const float dz = closest[2] - query[2];
			const float distanceSquared = dx * dx + dy * dy + dz * dz;
			if (distanceSquared <= radiusSquared)
			{
				NearbyPoly candidate = { i, distanceSquared };
				nearby.push_back(candidate);
			}
		}

		// The edge budget now favours polygons nearest to the requested point,
		// instead of whichever polygons happen to be first in mesh storage.
		std::sort(nearby.begin(), nearby.end(), [](const NearbyPoly &a, const NearbyPoly &b)
		{
			return a.distanceSquared < b.distanceSquared;
		});

		int drawn = 0;
		for (size_t candidate = 0; candidate < nearby.size() && drawn < maxEdges; candidate++)
		{
			const dtPoly &poly = tile->polys[nearby[candidate].index];
			for (int j = 0; j < poly.vertCount && drawn < maxEdges; j++, drawn++)
			{
				visit(ToGold(&tile->verts[poly.verts[j] * 3]),
					ToGold(&tile->verts[poly.verts[(j + 1) % poly.vertCount] * 3]), poly.getArea() == AREA_CROUCH);
			}
		}
	}
	
	void NavMesh::VisitPolygonsNear(const Point &centre, float radius, int maxPolygons,
		int excludedPolygonIndex, int areaFilter, PolygonVisitor visit) const
	{
		if (!IsLoaded() || !visit || radius < 0.0f || maxPolygons <= 0) return;
		struct NearbyPolygon { const dtMeshTile *tile; int polygonIndex; int globalIndex; float distanceSquared; };
		const float goldCentre[3] = { centre.x, centre.y, centre.z };
		float query[3]; ToRecast(goldCentre, query);
		const float radiusSquared = radius * radius;
		const dtNavMesh *mesh = static_cast<const dtNavMesh *>(m_mesh);
		std::vector<NearbyPolygon> nearby;
		int globalPolyOffset = 0;
		for (int tileIndex = 0; tileIndex < mesh->getMaxTiles(); tileIndex++)
		{
			const dtMeshTile *tile = mesh->getTile(tileIndex);
			if (!tile || !tile->header) continue;
			if (!tile->verts || !tile->polys) { globalPolyOffset += tile->header->polyCount; continue; }
			const dtPolyRef base = mesh->getPolyRefBase(tile);
			for (int i = 0; i < tile->header->polyCount; i++)
			{
				const dtPoly &poly = tile->polys[i];
				if (poly.flags == 0 || poly.getType() != DT_POLYTYPE_GROUND || poly.vertCount < 3) continue;
				const bool crouch = poly.getArea() == AREA_CROUCH;
				if ((areaFilter == 0 && crouch) || (areaFilter == 1 && !crouch)) continue;
				const int globalIndex = globalPolyOffset + i;
				if (globalIndex == excludedPolygonIndex) continue;
				float closest[3];
				if (dtStatusFailed(m_query->closestPointOnPoly(
					base | static_cast<dtPolyRef>(i), query, closest, 0)))
					continue;
				const float dx = closest[0] - query[0], dy = closest[1] - query[1], dz = closest[2] - query[2];
				const float distanceSquared = dx * dx + dy * dy + dz * dz;
				if (distanceSquared <= radiusSquared)
				{
					NearbyPolygon candidate = { tile, i, globalIndex, distanceSquared };
					nearby.push_back(candidate);
				}
			}
			globalPolyOffset += tile->header->polyCount;
		}
		std::sort(nearby.begin(), nearby.end(),
			[](const NearbyPolygon &a, const NearbyPolygon &b) { return a.distanceSquared < b.distanceSquared; });
		const size_t limit = nearby.size() < static_cast<size_t>(maxPolygons) ?
			nearby.size() : static_cast<size_t>(maxPolygons);
		for (size_t candidate = 0; candidate < limit; candidate++)
		{
			const dtPoly &poly = nearby[candidate].tile->polys[nearby[candidate].polygonIndex];
			Point vertices[DT_VERTS_PER_POLYGON];
			for (int vertex = 0; vertex < poly.vertCount; vertex++)
				vertices[vertex] = ToGold(&nearby[candidate].tile->verts[poly.verts[vertex] * 3]);
			visit(vertices, poly.vertCount);
		}
	}

}
