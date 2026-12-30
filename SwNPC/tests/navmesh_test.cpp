// Offline test: writes small synthetic BSP30 maps and checks the paths.
// Build and run from SwNPC/:  sh tests/run_navmesh_test.sh
#include "../source/navmesh/NavMesh.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

using swnav::NavMesh;
using swnav::PathPoint;
using swnav::Point;

struct Map
{
	std::vector<float> planes, verts;
	std::vector<char> faces;
	std::vector<unsigned short> edges;
	std::vector<int> surfEdges;
	std::vector<char> clipNodes;
	int numFaces = 0;
	int worldFaceCount = 0;
	bool entityFace = false;
	std::string brushEntityClass;
	std::string brushEntityAngle;
	int brushEntitySpawnFlags = 0;
	bool worldSolidOnPositiveX = false;
	float worldSolidNormalX = 1.0f;
	float worldSolidNormalY = 0.0f;
	float worldSolidPlaneDist = 0.0f;

	void Face(const float quad[4][3], float nx, float ny, float nz)
	{
		const short plane = static_cast<short>(planes.size() / 5), side = 0;
		const float p[5] = { nx, ny, nz, 0.0f, 0.0f };
		planes.insert(planes.end(), p, p + 5);

		const int first = static_cast<int>(surfEdges.size());
		const unsigned short base = static_cast<unsigned short>(verts.size() / 3);
		for (int i = 0; i < 4; i++)
		{
			verts.insert(verts.end(), quad[i], quad[i] + 3);
			surfEdges.push_back(static_cast<int>(edges.size() / 2));
			edges.push_back(static_cast<unsigned short>(base + i));
			edges.push_back(static_cast<unsigned short>(base + (i + 1) % 4));
		}

		char face[20] = { 0 };
		const short count = 4, tex = -1;
		memcpy(face, &plane, 2);
		memcpy(face + 2, &side, 2);
		memcpy(face + 4, &first, 4);
		memcpy(face + 8, &count, 2);
		memcpy(face + 10, &tex, 2);
		faces.insert(faces.end(), face, face + 20);
		numFaces++;
		if (!entityFace)
			worldFaceCount++;
	}

	void Floor(float x0, float y0, float x1, float y1, float z)
	{
		const float q[4][3] = { { x0, y0, z }, { x1, y0, z }, { x1, y1, z }, { x0, y1, z } };
		Face(q, 0, 0, 1);
	}


	void RampX(float x0, float y0, float x1, float y1, float z0, float z1)
	{
		const float q[4][3] = {
			{ x0, y0, z0 }, { x1, y0, z1 },
			{ x1, y1, z1 }, { x0, y1, z0 }
		};
		const float slope = (z1 - z0) / (x1 - x0);
		const float normalLength = sqrtf(slope * slope + 1.0f);
		Face(q, -slope / normalLength, 0.0f, 1.0f / normalLength);
	}

	void EntityFloor(float x0, float y0, float x1, float y1, float z)
	{
		entityFace = true;
		Floor(x0, y0, x1, y1, z);
		entityFace = false;
	}

	void BrushBox(float x0, float y0, float z0, float x1, float y1, float z1)
	{
		entityFace = true;
		const float top[4][3] = { { x0,y0,z1 }, { x1,y0,z1 }, { x1,y1,z1 }, { x0,y1,z1 } };
		const float bottom[4][3] = { { x0,y0,z0 }, { x0,y1,z0 }, { x1,y1,z0 }, { x1,y0,z0 } };
		const float left[4][3] = { { x0,y0,z0 }, { x0,y0,z1 }, { x0,y1,z1 }, { x0,y1,z0 } };
		const float right[4][3] = { { x1,y0,z0 }, { x1,y1,z0 }, { x1,y1,z1 }, { x1,y0,z1 } };
		const float front[4][3] = { { x0,y0,z0 }, { x1,y0,z0 }, { x1,y0,z1 }, { x0,y0,z1 } };
		const float back[4][3] = { { x0,y1,z0 }, { x0,y1,z1 }, { x1,y1,z1 }, { x1,y1,z0 } };
		Face(top, 0, 0, 1);
		Face(bottom, 0, 0, -1);
		Face(left, -1, 0, 0);
		Face(right, 1, 0, 0);
		Face(front, 0, -1, 0);
		Face(back, 0, 1, 0);
		entityFace = false;
	}

	void BrushBoxWithoutTop(float x0, float y0, float z0, float x1, float y1, float z1)
	{
		entityFace = true;
		const float bottom[4][3] = { { x0,y0,z0 }, { x0,y1,z0 }, { x1,y1,z0 }, { x1,y0,z0 } };
		const float left[4][3] = { { x0,y0,z0 }, { x0,y0,z1 }, { x0,y1,z1 }, { x0,y1,z0 } };
		const float right[4][3] = { { x1,y0,z0 }, { x1,y1,z0 }, { x1,y1,z1 }, { x1,y0,z1 } };
		const float front[4][3] = { { x0,y0,z0 }, { x1,y0,z0 }, { x1,y0,z1 }, { x0,y0,z1 } };
		const float back[4][3] = { { x0,y1,z0 }, { x0,y1,z1 }, { x1,y1,z1 }, { x1,y1,z0 } };
		Face(bottom, 0, 0, -1);
		Face(left, -1, 0, 0);
		Face(right, 1, 0, 0);
		Face(front, 0, -1, 0);
		Face(back, 0, 1, 0);
		entityFace = false;
	}

	void WorldSolidOnPlane(float normalX, float normalY, float planeDist)
	{
		worldSolidOnPositiveX = true;
		worldSolidNormalX = normalX;
		worldSolidNormalY = normalY;
		worldSolidPlaneDist = planeDist;
	}

	void WorldSolidOnPositiveX(float splitX)
	{
		WorldSolidOnPlane(1.0f, 0.0f, splitX);
	}

	// A collision-only crouch-hull wall between minX and maxX. It deliberately
	// has no visible BSP faces, so the test exercises LUMP_CLIPNODES directly.
	void CrouchClipWallX(float minX, float maxX)
	{
		const int firstPlane = static_cast<int>(planes.size() / 5);
		const float leftPlane[5] = { 1.0f, 0.0f, 0.0f, minX, 0.0f };
		const float rightPlane[5] = { 1.0f, 0.0f, 0.0f, maxX, 0.0f };
		planes.insert(planes.end(), leftPlane, leftPlane + 5);
		planes.insert(planes.end(), rightPlane, rightPlane + 5);
		const short empty = -1, solid = -2;
		const int firstNode[2] = { firstPlane, 0 };
		const short firstChildren[2] = { 1, empty };
		const int secondNode[2] = { firstPlane + 1, 0 };
		const short secondChildren[2] = { empty, solid };
		clipNodes.resize(16, 0);
		memcpy(&clipNodes[0], &firstNode[0], 4);
		memcpy(&clipNodes[4], &firstChildren[0], 4);
		memcpy(&clipNodes[8], &secondNode[0], 4);
		memcpy(&clipNodes[12], &secondChildren[0], 4);
	}

	// A collision-only crouch hull volume around a low worldspawn obstruction.
	// The bounds are already expanded for hull 3, so a feet point at z=0 maps
	// to a hull origin at z=18 and is blocked by the [-18,20] vertical interval.
	void CrouchClipBox(float minX, float maxX, float minY, float maxY,
		float minZ, float maxZ)
	{
		const int firstPlane = static_cast<int>(planes.size() / 5);
		const float boxPlanes[6][5] = {
			{ 1.0f, 0.0f, 0.0f, minX, 0.0f },
			{ -1.0f, 0.0f, 0.0f, -maxX, 0.0f },
			{ 0.0f, 1.0f, 0.0f, minY, 0.0f },
			{ 0.0f, -1.0f, 0.0f, -maxY, 0.0f },
			{ 0.0f, 0.0f, 1.0f, minZ, 0.0f },
			{ 0.0f, 0.0f, -1.0f, -maxZ, 0.0f }
		};
		for (int plane = 0; plane < 6; plane++)
			planes.insert(planes.end(), boxPlanes[plane], boxPlanes[plane] + 5);
		clipNodes.resize(6 * 8, 0);
		const short empty = -1, solid = -2;
		for (int node = 0; node < 6; node++)
		{
			const int planeIndex = firstPlane + node;
			const short children[2] = {
				node == 5 ? solid : static_cast<short>(node + 1), empty
			};
			memcpy(&clipNodes[node * 8], &planeIndex, 4);
			memcpy(&clipNodes[node * 8 + 4], children, 4);
		}
	}

	void Ceiling(float x0, float y0, float x1, float y1, float z)
	{
		const float q[4][3] = { { x0, y0, z }, { x1, y0, z }, { x1, y1, z }, { x0, y1, z } };
		Face(q, 0, 0, -1);
	}

	// A vertical face at constant x, or constant y.
	void WallX(float x, float y0, float y1, float z0, float z1, float nx)
	{
		const float q[4][3] = { { x, y0, z0 }, { x, y1, z0 }, { x, y1, z1 }, { x, y0, z1 } };
		Face(q, nx, 0, 0);
	}

	// A wall whose lower and upper walkable junctions are horizontally offset.
	// Its face is tilted, but it is not itself a walkable navmesh surface.
	void InwardWallX(float lowerX, float lowerZ, float upperX, float upperZ,
		float y0, float y1)
	{
		const float q[4][3] = {
			{ lowerX, y0, lowerZ }, { lowerX, y1, lowerZ },
			{ upperX, y1, upperZ }, { upperX, y0, upperZ }
		};
		const float dx = upperX - lowerX;
		const float dz = upperZ - lowerZ;
		const float length = sqrtf(dx * dx + dz * dz);
		Face(q, dz / length, 0.0f, -dx / length);
	}

	std::vector<unsigned char> Bsp()
	{
		int models[32] = { 0 };
		models[15] = worldFaceCount;
		if (!clipNodes.empty())
			models[12] = 0; // world model hull-3 crouch clipnode headnode.
		std::string entities = "{\n\"classname\" \"worldspawn\"\n}\n";
		if (numFaces > worldFaceCount && !brushEntityClass.empty())
		{
			models[30] = worldFaceCount;
			models[31] = numFaces - worldFaceCount;
			float modelBounds[6] = {
				1.0e30f, 1.0e30f, 1.0e30f,
				-1.0e30f, -1.0e30f, -1.0e30f
			};
			const size_t firstEntityVertex = static_cast<size_t>(worldFaceCount) * 12;
			for (size_t vertex = firstEntityVertex; vertex + 2 < verts.size(); vertex += 3)
			{
				for (int axis = 0; axis < 3; axis++)
				{
					if (verts[vertex + axis] < modelBounds[axis])
						modelBounds[axis] = verts[vertex + axis];
					if (verts[vertex + axis] > modelBounds[axis + 3])
						modelBounds[axis + 3] = verts[vertex + axis];
				}
			}
			memcpy(&models[16], modelBounds, sizeof(modelBounds));
			char spawnFlags[24];
			sprintf(spawnFlags, "%d", brushEntitySpawnFlags);
			entities += "{\n\"classname\" \"" + brushEntityClass +
				"\"\n\"model\" \"*1\"\n";
			if (!brushEntityAngle.empty())
				entities += "\"angle\" \"" + brushEntityAngle + "\"\n";
			entities += "\"spawnflags\" \"" + spawnFlags + "\"\n}\n";
		}

		std::vector<char> nodes, leaves;
		if (worldSolidOnPositiveX)
		{
			const int planeIndex = static_cast<int>(planes.size() / 5);
			const float splitPlane[5] = {
				worldSolidNormalX, worldSolidNormalY, 0.0f, worldSolidPlaneDist, 0.0f
			};
			planes.insert(planes.end(), splitPlane, splitPlane + 5);
			int node[6] = { planeIndex, -2, -1, 0, 0, 0 };
			nodes.resize(24, 0);
			memcpy(&nodes[0], &node[0], sizeof(node));
			leaves.resize(56, 0);
			const int emptyContents = -1, solidContents = -2;
			memcpy(&leaves[0], &emptyContents, sizeof(emptyContents));
			memcpy(&leaves[28], &solidContents, sizeof(solidContents));
			models[9] = 0; // world model hull-0 headnode.
		}

		std::vector<unsigned char> out(4 + 15 * 8, 0);
		const int version = 30;
		memcpy(&out[0], &version, 4);
		auto lump = [&](int index, const void *data, size_t size)
		{
			const int offset = static_cast<int>(out.size()), length = static_cast<int>(size);
			const unsigned char *bytes = static_cast<const unsigned char *>(data);
			out.insert(out.end(), bytes, bytes + size);
			while (out.size() % 4)
				out.push_back(0);
			memcpy(&out[4 + index * 8], &offset, 4);
			memcpy(&out[8 + index * 8], &length, 4);
		};
		lump(0, entities.c_str(), entities.size() + 1);
		lump(1, planes.data(), planes.size() * 4);
		if (!nodes.empty()) lump(5, nodes.data(), nodes.size());
		if (!clipNodes.empty()) lump(9, clipNodes.data(), clipNodes.size());
		if (!leaves.empty()) lump(10, leaves.data(), leaves.size());
		lump(3, verts.data(), verts.size() * 4);
		lump(7, faces.data(), faces.size());
		lump(12, edges.data(), edges.size() * 2);
		lump(13, surfEdges.data(), surfEdges.size() * 4);
		lump(14, models, sizeof(models));
		return out;
	}
};

static int failures = 0;

static void Check(bool ok, const char *what)
{
	printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		failures++;
}

static int polygonEdgeCount = 0;

static void CountPolygonEdge(const Point &a, const Point &b, bool crouch)
{
	(void)a;
	(void)b;
	(void)crouch;
	polygonEdgeCount++;
}

static bool AlwaysVisible(const Point &from, const Point &to)
{
	(void)from;
	(void)to;
	return true;
}

static bool NeverVisible(const Point &from, const Point &to)
{
	(void)from;
	(void)to;
	return false;
}

static int Path(Map &map, Point a, Point b, PathPoint *points, bool &partial,
	const swnav::BuildSettings *settings = 0)
{
	NavMesh mesh;
	char error[128] = "";
	const std::vector<unsigned char> bsp = map.Bsp();
	const bool built = settings ?
		mesh.Build(bsp.data(), static_cast<int>(bsp.size()), *settings, error, sizeof(error)) :
		mesh.Build(bsp.data(), static_cast<int>(bsp.size()), error, sizeof(error));
	if (!built)
	{
		printf("      build error: %s\n", error);
		return 0;
	}

	return mesh.FindPath(a, b, points, 32, 0.0f, &partial);
}

int main()
{
	const Point a = { -400, 0, 0 }, b = { 400, 0, 0 };
	PathPoint p[32];
	bool partial = false;

	{ // open floor
		Map m;
		m.Floor(-512, -256, 512, 256, 0);
		const int n = Path(m, a, b, p, partial);
		Check(n == 2 && !partial && fabs(p[1].pos.x - 400) < 16 && fabs(p[1].pos.z) < 8, "open floor: straight line");
	}
	{ // narrow cliffside strip: NPC hull may overhang the supporting floor
		Map m;
		m.Floor(-512, -2, 512, 2, 0);
		m.Floor(-512, -256, 512, -2, -128);
		m.Floor(-512, 2, 512, 256, -128);

		swnav::BuildSettings settings;
		settings.cellSize = 2.0f;
		settings.cellHeight = 2.0f;
		settings.regionMinArea = 0;
		settings.regionMergeArea = 0;
		settings.filterLedgeEdges = 0;
		settings.edgeSupportOverhang = 0.0f;
		const Point overhangingA = { -400, 10, 0 };
		const Point overhangingB = { 400, 10, 0 };

		const int unexpanded = Path(m, overhangingA, overhangingB, p, partial, &settings);
		Check(unexpanded >= 2 && !partial && fabs(p[0].pos.y - 10.0f) > 4.0f,
			"narrow cliffside: without support expansion origins snap back onto the strip");

		settings.edgeSupportOverhang = 10.0f;
		const int expanded = Path(m, overhangingA, overhangingB, p, partial, &settings);
		Check(expanded >= 2 && !partial && fabs(p[0].pos.y - 10.0f) < 4.0f,
			"narrow cliffside: 10-unit support ribbon preserves overhanging origins");

		settings.filterLedgeEdges = 1;
		const int conservative = Path(m, overhangingA, overhangingB, p, partial, &settings);
		Check(conservative == 0 || partial,
			"narrow cliffside: conservative filter still removes source edge spans");
	}

	{ // broad platform perimeter is not an origin-overhang ledge
		Map m;
		m.Floor(-512, -256, 512, 256, 0);
		swnav::BuildSettings settings;
		settings.cellSize = 2.0f;
		settings.cellHeight = 2.0f;
		settings.regionMinArea = 0;
		settings.regionMergeArea = 0;
		settings.edgeSupportOverhang = 16.0f;
		const Point edgeA = { -400, 266, 0 };
		const Point edgeB = { 400, 266, 0 };
		const int n = Path(m, edgeA, edgeB, p, partial, &settings);
		Check(n < 2 || (fabs(p[0].pos.y - 266.0f) > 4.0f &&
			fabs(p[n - 1].pos.y - 266.0f) > 4.0f),
			"support contour: broad platform edges are not expanded");
	}
	{ // tiny raster ledge: narrow but too short to qualify as a real edge
		Map m;
		m.Floor(-8, -2, 8, 2, 0);
		m.Floor(-256, -256, 256, -2, -128);
		m.Floor(-256, 2, 256, 256, -128);
		m.Floor(-256, -2, -8, 2, -128);
		m.Floor(8, -2, 256, 2, -128);
		swnav::BuildSettings settings;
		settings.cellSize = 2.0f;
		settings.cellHeight = 2.0f;
		settings.regionMinArea = 0;
		settings.regionMergeArea = 0;
		settings.edgeSupportOverhang = 16.0f;
		const Point edgeA = { -4, 10, 0 };
		const Point edgeB = { 4, 10, 0 };
		const int n = Path(m, edgeA, edgeB, p, partial, &settings);
		Check(n < 2 || (fabs(p[0].pos.y - 10.0f) > 4.0f &&
			fabs(p[n - 1].pos.y - 10.0f) > 4.0f),
			"support contour: tiny pixel ledges are ignored");
	}




	{ // two coplanar BSP triangles from one quad merge into one convex polygon
		Map m;
		m.Floor(-64, -64, 64, 64, 0);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Check(built && mesh.PolyCount() == 1,
			"direct BSP: coplanar source triangles merge into one convex polygon");
	}

	{ // dense direct BSP face is simplified into a small set of convex polygons
		Map m;
		m.Floor(-512, -512, 512, 512, 0);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Check(built && mesh.PolyCount() > 0 && mesh.PolyCount() <= 128,
			"direct BSP: large coplanar floor simplifies to at most 128 polygons");
	}

	{ // direct BSP polygon vertex limit controls coplanar merge density
		Map m;
		m.Floor(-512, -256, 512, 256, 0);
		NavMesh fineMesh, mergedMesh;
		swnav::BuildSettings fine, merged;
		fine.generatorMode = merged.generatorMode = 2;
		fine.bspMaxPolygonVertices = 3;
		merged.bspMaxPolygonVertices = 6;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool fineBuilt = fineMesh.Build(bsp.data(), static_cast<int>(bsp.size()), fine, error, sizeof(error));
		const bool mergedBuilt = mergedMesh.Build(bsp.data(), static_cast<int>(bsp.size()), merged, error, sizeof(error));
		Check(fineBuilt && mergedBuilt && fineMesh.PolyCount() >= mergedMesh.PolyCount(),
			"direct BSP: max polygon vertices tunes polygon simplification");
	}

	{ // direct BSP geometry: open floor is triangulated without Recast rasterization
		Map m;
		m.Floor(-512, -256, 512, 256, 0);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.edgeSupportOverhang = 0.0f;
		const int n = Path(m, a, b, p, partial, &settings);
		Check(n == 2 && !partial && fabs(p[1].pos.x - 400) < 2.0f &&
			fabs(p[1].pos.z) < 2.0f, "direct BSP: original floor geometry builds a path");
	}
	{ // direct BSP neighbour indices must resolve to the actual adjacent polygon
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.WallX(0, -256, 256, 0, 16, -1);
		m.Floor(0, -256, 512, 256, 16);
		m.Floor(1024, -256, 1280, 256, 16); // unrelated polygon follows the real neighbour
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point low = { -400, 0, 0 };
		const Point high = { 400, 0, 16 };
		const int connected = Path(m, low, high, p, partial, &settings);
		Check(connected >= 2 && !partial,
			"direct BSP: encoded neighbour index reaches the immediately adjacent polygon");

		const Point isolated = { 1100, 0, 16 };
		bool isolatedPartial = false;
		const int disconnected = Path(m, low, isolated, p, isolatedPartial, &settings);
		Check(disconnected == 0 || isolatedPartial,
			"direct BSP: neighbour index does not jump to the following unrelated polygon");
	}
	{ // generic solid brush entities add top faces and clip geometry through their volume
		Map m;
		m.Floor(-512, -256, 512, 256, 0);
		m.brushEntityClass = "func_button";
		m.brushEntityAngle = "-1"; // GoldSrc: move upward; this is not a model pitch.
		m.BrushBox(-32, -80, 0, 32, 80, 72);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspObstaclePadding = 16.0f;
		const Point low = { -400, 0, 0 };
		const Point high = { 400, 0, 0 };
		const int n = Path(m, low, high, p, partial, &settings);
		bool wrapsAround = false;
		for (int i = 1; i + 1 < n; i++)
			wrapsAround = wrapsAround || fabs(p[i].pos.y) >= 95.0f;
		Check(n >= 3 && !partial && wrapsAround,
			"direct BSP: func_button solid volume removes the underlying floor path");

		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point buttonTop = { 0, 0, 72 };
		Check(built && mesh.VisitPolygonAtPoint(buttonTop, info, 0) &&
			fabsf(info.surfacePosition.z - 72.0f) < 0.1f,
			"direct BSP: func_button top face is retained as walkable ground");
	}
	{ // func_button still contributes its model-bounds top when its upper faces were omitted
		Map m;
		m.brushEntityClass = "func_button";
		m.brushEntityAngle = "-1";
		m.BrushBoxWithoutTop(-128, -128, 0, 128, 128, 72);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point buttonTop = { 0, 0, 72 };
		Check(built && mesh.VisitPolygonAtPoint(buttonTop, info, 0) &&
			fabsf(info.surfacePosition.z - 72.0f) < 0.1f,
			"direct BSP: func_button model bounds synthesize a missing top floor face");
	}
	{ // button bounds fallback is sculpted by intersecting worldspawn solid geometry
		Map m;
		m.brushEntityClass = "func_button";
		m.brushEntityAngle = "-1";
		m.BrushBoxWithoutTop(-64, -64, 0, 64, 64, 72);
		m.WorldSolidOnPositiveX(0.0f);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point clearTop = { -32, 0, 72 };
		const Point worldWallTop = { 32, 0, 72 };
		Check(built && mesh.VisitPolygonAtPoint(clearTop, info, 0) &&
			!mesh.VisitPolygonAtPoint(worldWallTop, info, 0),
			"direct BSP: synthesized func_button top is sculpted around worldspawn walls");
	}
	{ // a diagonal world BSP cut stays polygonal instead of becoming a staircase grid
		Map m;
		m.brushEntityClass = "func_button";
		m.brushEntityAngle = "-1";
		m.BrushBoxWithoutTop(-64, -64, 0, 64, 64, 72);
		const float diagonal = 0.70710678f;
		m.WorldSolidOnPlane(diagonal, diagonal, 0.0f);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point clearTop = { -32, -32, 72 };
		const Point solidTop = { 32, 32, 72 };
		Check(built && mesh.PolyCount() <= 2 &&
			mesh.VisitPolygonAtPoint(clearTop, info, 0) &&
			!mesh.VisitPolygonAtPoint(solidTop, info, 0),
			"direct BSP: diagonal func_button clipping remains exact and low-density");
	}
	{ // a near-coincident button/worldspawn seam links without requiring identical vertices
		Map m;
		m.Floor(64.1f, -64.0f, 256.0f, 64.0f, 72.0f);
		m.brushEntityClass = "func_button";
		m.brushEntityAngle = "-1";
		m.BrushBoxWithoutTop(-64, -64, 0, 64, 64, 72);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point low = { 0, 0, 72 };
		const Point high = { 180, 0, 72 };
		bool partial = false;
		int pathCount = 0;
		pathCount = Path(m, low, high, p, partial, &settings);
		Check(built && pathCount >= 2 && !partial &&
			mesh.VisitPolygonAtPoint(low, info, 0) && info.connectedPolygons > 0,
			"direct BSP: button top connects to a slightly offset worldspawn floor edge");
	}

	{ // button/ramp upper-envelope boolean also conforms vertices into affected neighbours
		Map m;
		// The long lower strip shares a partial edge with two shorter upper
		// strips. The boolean's new cut vertex lands on that T-junction.
		m.RampX(-256, -128, 256, 0, 48, 96);
		m.RampX(-256, 0, 0, 128, 48, 72);
		m.RampX(0, 0, 256, 128, 72, 96);
		m.brushEntityClass = "func_button";
		m.brushEntityAngle = "-1";
		m.BrushBox(-64, -64, 0, 64, 64, 72);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point buttonSide = { -32, 0, 100 };
		const Point rampSide = { 32, 0, 100 };
		const Point buriedRamp = { -32, 0, 70 };
		const bool buttonWins = built && mesh.VisitPolygonAtPoint(buttonSide, info, 0) &&
			fabsf(info.surfacePosition.z - 72.0f) < 0.1f;
		const bool rampWins = built && mesh.VisitPolygonAtPoint(rampSide, info, 0) &&
			fabsf(info.surfacePosition.z - 75.0f) < 0.1f;
		const bool buriedRampReplaced = built && mesh.VisitPolygonAtPoint(buriedRamp, info, 0) &&
			fabsf(info.surfacePosition.z - 72.0f) < 0.1f;
		Check(buttonWins && rampWins && buriedRampReplaced && mesh.PolyCount() <= 32,
			"direct BSP: button/ramp overlay keeps the upper surface without fragmenting the deck");

		const Point rampStart = { -160, 0, 57 };
		const Point rampEnd = { 160, 0, 87 };
		const int pathCount = Path(m, rampStart, rampEnd, p, partial, &settings);
		Check(pathCount >= 2 && !partial,
			"direct BSP: path crosses the boolean intersection without a detached seam");
	}

	{ // a lower floor below the button base remains a separate storey
		Map m;
		m.Floor(-512, -256, 512, 256, -32);
		m.brushEntityClass = "func_button";
		m.brushEntityAngle = "-1";
		m.BrushBoxWithoutTop(-64, -64, 0, 64, 64, 72);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point lowerFloor = { 0, 0, -32 };
		Check(built && mesh.VisitPolygonAtPoint(lowerFloor, info, 0) &&
			fabsf(info.surfacePosition.z + 32.0f) < 0.1f,
			"direct BSP: boolean preserves a floor below the button's brush base");
	}


	{ // an independent upper storey above a button does not participate in its surface union
		Map m;
		m.Floor(-128, -128, 128, 128, 96);
		m.brushEntityClass = "func_button";
		m.brushEntityAngle = "-1";
		m.BrushBoxWithoutTop(-64, -64, 0, 64, 64, 72);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point buttonDeck = { 0, 0, 80 };
		const Point upperFloor = { 0, 0, 100 };
		Check(built && mesh.VisitPolygonAtPoint(buttonDeck, info, 0) &&
			fabsf(info.surfacePosition.z - 72.0f) < 0.1f &&
			mesh.VisitPolygonAtPoint(upperFloor, info, 0) &&
			fabsf(info.surfacePosition.z - 96.0f) < 0.1f,
			"direct BSP: an upper storey above the button remains independent");
	}

	{ // platforms and other func_* brush models can provide ground; triggers cannot
		Map platform;
		platform.brushEntityClass = "func_plat";
		platform.EntityFloor(-128, -128, 128, 128, 64);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = platform.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point platformTop = { 0, 0, 64 };
		Check(built && mesh.VisitPolygonAtPoint(platformTop, info, 0) &&
			fabsf(info.surfacePosition.z - 64.0f) < 0.1f,
			"direct BSP: func_plat brush model contributes walkable top geometry");

		Map trigger;
		trigger.brushEntityClass = "trigger_multiple";
		trigger.EntityFloor(-128, -128, 128, 128, 64);
		const std::vector<unsigned char> triggerBsp = trigger.Bsp();
		NavMesh triggerMesh;
		Check(!triggerMesh.Build(triggerBsp.data(), static_cast<int>(triggerBsp.size()),
			settings, error, sizeof(error)),
			"direct BSP: non-solid trigger brush volumes do not become walkable ground");
	}
	{ // trigger-only breakables become solid navmesh holes and paths wrap around them
		Map m;
		m.Floor(-512, -256, 512, 256, 0);
		m.brushEntityClass = "func_breakable";
		m.brushEntitySpawnFlags = 1; // SF_BREAK_TRIGGER_ONLY.
		m.BrushBox(-32, -80, 0, 32, 80, 72);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspObstaclePadding = 16.0f;
		const Point low = { -400, 0, 0 };
		const Point high = { 400, 0, 0 };
		const int n = Path(m, low, high, p, partial, &settings);
		bool wrapsAround = false;
		for (int i = 1; i + 1 < n; i++)
			wrapsAround = wrapsAround || fabs(p[i].pos.y) >= 95.0f;
		Check(n >= 3 && !partial && wrapsAround,
			"direct BSP: trigger-only func_breakable footprint is removed and path wraps around");
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point insideBreakable = { 0, 0, 64 };
		Check(built && !mesh.VisitPolygonAtPoint(insideBreakable, info, 0),
			"direct BSP: no floor polygon remains beneath a trigger-only breakable");
	}
	{ // breakables damaged by bullets or other damage are not navmesh geometry
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.brushEntityClass = "func_breakable";
		m.brushEntitySpawnFlags = 0;
		m.EntityFloor(0, -256, 512, 256, 0);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point low = { -400, 0, 0 };
		const Point high = { 400, 0, 0 };
		const int n = Path(m, low, high, p, partial, &settings);
		Check(n == 0 || partial,
			"direct BSP: damageable func_breakable is ignored entirely");
	}
	{ // one large quad connects to a smaller quad sharing only part of its edge
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.Floor(0, -64, 512, 64, 0);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point low = { -400, 0, 0 };
		const Point high = { 400, 0, 0 };
		const int n = Path(m, low, high, p, partial, &settings);
		Check(n >= 2 && !partial,
			"direct BSP: a long quad edge is split to connect the smaller adjacent quad");

		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Check(built && mesh.PolyCount() == 2,
			"direct BSP: one partial edge match keeps the original two floor polygons");
	}
	{ // partially shared edges in adjacent line buckets still conform
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.Floor(0.12f, -64, 512, 64, 0);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point low = { -400, 0, 0 };
		const Point high = { 400, 0, 0 };
		const int n = Path(m, low, high, p, partial, &settings);
		Check(n >= 2 && !partial,
			"direct BSP: partial edge matches across adjacent line quantization buckets");
	}
	{ // direct BSP edge tolerance bridges a small near-coincident floor seam
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.Floor(0.2f, -64, 512, 64, 0);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspEdgeTolerance = 0.25f;
		const Point low = { -400, 0, 0 };
		const Point high = { 400, 0, 0 };
		const int n = Path(m, low, high, p, partial, &settings);
		Check(n >= 2 && !partial,
			"direct BSP: increased edge tolerance connects a small near-coincident floor seam");
	}

	{ // one long edge is conformed to several smaller stepped neighbours
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.Floor(0, -256, 512, -160, 4);
		m.Floor(0, -96, 512, -32, 8);
		m.Floor(0, 32, 512, 96, 12);
		m.Floor(0, 160, 512, 256, 16);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point starts[4] = {
			{ -400, -208, 0 }, { -400, -64, 0 },
			{ -400, 64, 0 }, { -400, 208, 0 }
		};
		const Point goals[4] = {
			{ 400, -208, 4 }, { 400, -64, 8 },
			{ 400, 64, 12 }, { 400, 208, 16 }
		};
		bool allConnected = true;
		for (int neighbour = 0; neighbour < 4; neighbour++)
		{
			bool stepPartial = false;
			const int n = Path(m, starts[neighbour], goals[neighbour], p, stepPartial, &settings);
			if (n < 2 || stepPartial)
				allConnected = false;
		}
		Check(allConnected,
			"direct BSP: conforming split edges connect every smaller stepped neighbour");

		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Check(built && mesh.PolyCount() <= 8,
			"direct BSP: balanced interior cuts keep split polygons compact");
	}
	{ // alternating near-coincident partial edges can make a concave T-junction outline
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.Floor(0.03f, -256, 512, -96, 0);
		m.Floor(-0.03f, -96, 512, 96, 0);
		m.Floor(0.03f, 96, 512, 256, 0);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Check(built && mesh.PolyCount() >= 4,
			"direct BSP: concave partial-edge outline is triangulated instead of aborting the map");
		const Point low = { -400, 0, 0 };
		const Point high = { 400, 0, 0 };
		const int n = Path(m, low, high, p, partial, &settings);
		Check(n >= 2 && !partial,
			"direct BSP: triangulated T-junction outline remains connected");
	}

	{ // small shared edges are not ignored
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.Floor(0, -2, 512, 2, 0);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point low = { -400, 0, 0 };
		const Point high = { 400, 0, 0 };
		const int n = Path(m, low, high, p, partial, &settings);
		Check(n >= 2 && !partial,
			"direct BSP: four-unit shared edge connects the adjacent floor");
	}
	{ // excessive vertical separation is not repaired into a walkable connection
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.Floor(0, -64, 512, 64, 64);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point low = { -400, 0, 0 };
		const Point high = { 400, 0, 64 };
		const int n = Path(m, low, high, p, partial, &settings);
		Check(n == 0 || partial,
			"direct BSP: partial edge matching never connects across a 64-unit ledge");
	}
	{ // ZBot-style direct selection accepts a nav polygon beneath the trace hit
		Map m;
		m.Floor(-512, -256, 512, 256, 0);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		polygonEdgeCount = 0;
		const Point hitAboveFloor = { -400, 0, 64 };
		const bool selected = built && mesh.VisitPolygonAtPoint(
			hitAboveFloor, info, CountPolygonEdge);
		Check(selected && polygonEdgeCount == info.vertexCount &&
			info.connectedPolygons == 0 &&
			fabsf(info.surfacePosition.x + 400.0f) < 0.01f &&
			fabsf(info.surfacePosition.y) < 0.01f &&
			fabsf(info.surfacePosition.z) < 0.01f,
			"direct BSP debug: trace hit selects the highest polygon directly beneath it");

		const Point tooFarAbove = { -400, 0, 121 };
		Check(built && !mesh.VisitPolygonAtPoint(tooFarAbove, info, 0),
			"direct BSP debug: direct selection respects ZBot's 120-unit beneath limit");

		const Point outside = { -400, 257, 64 };
		Check(built && !mesh.VisitPolygonAtPoint(outside, info, 0),
			"direct BSP debug: direct selection does not snap outside polygon footprint");
	}
	{ // exact world hit in an empty gap selects no nearby polygon
		Map m;
		m.Floor(-512, -256, -64, 256, 0);
		m.Floor(64, -256, 512, 256, 0);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point gapHit = { 0, 0, 64 };
		Check(built && !mesh.VisitPolygonAtPoint(gapHit, info, 0),
			"direct BSP debug: direct-under lookup rejects an empty gap");
	}

	{ // ZBot-style nearest-area fallback chooses the closest visible polygon only
		Map m;
		m.Floor(-512, -256, 512, 256, 0);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point outsideGround = { -400, 300, 0 };
		const bool visibleSelection = built && mesh.VisitNearestPolygon(
			outsideGround, AlwaysVisible, info, 0);
		Check(visibleSelection && info.surfacePosition.y <= 256.1f &&
			info.surfacePosition.y >= 255.9f,
			"direct BSP debug: nearest fallback selects the nearest visible polygon edge");

		Check(built && !mesh.VisitNearestPolygon(
			outsideGround, NeverVisible, info, 0),
			"direct BSP debug: nearest fallback rejects polygons blocked by line of sight");
	}
	{ // direct BSP geometry links walkable GoldSrc 16-unit steps
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.WallX(0, -256, 256, 0, 16, -1);
		m.Floor(0, -256, 512, 256, 16);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point high = { 400, 0, 16 };
		const int n = Path(m, a, high, p, partial, &settings);
		Check(n >= 2 && !partial, "direct BSP: 16-unit GoldSrc step connects");
	}
	{ // debug inspection reports the connected neighbour on a selected stair tread
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.WallX(0, -256, 256, 0, 16, -1);
		m.Floor(0, -256, 512, 256, 16);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point lowFloorHit = { -400, 0, 8 };
		const bool selected = built && mesh.VisitPolygonAtPoint(lowFloorHit, info, 0);
		Check(selected && info.connectedPolygons > 0,
			"direct BSP debug: selected stair polygon reports its connected neighbour");
	}

	{ // an inward-angled riser is ignored; the walkable ramp edge provides the step
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.RampX(-8, -256, 512, 256, 16, 32);
		m.InwardWallX(0, 0, -8, 16, -256, 256);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point lower = { -400, 0, 0 };
		const Point ramp = { 400, 0, 32 };
		const int n = Path(m, lower, ramp, p, partial, &settings);
		Check(n >= 2 && !partial,
			"direct BSP: inward-angled riser links to a walkable ramp without using wall geometry");
	}
	{ // two partial lower polygons at different heights cannot combine into one step hit
		Map m;
		m.Floor(-512, -256, 0, -32, 0);
		m.Floor(-512, 32, 0, 256, 8);
		m.RampX(-8, -256, 512, 256, 16, 32);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point lower = { -400, -128, 0 };
		const Point ramp = { 400, -128, 20 };
		const int n = Path(m, lower, ramp, p, partial, &settings);
		Check(n == 0 || partial,
			"direct BSP: downward probes hitting different lower polygons or height levels do not create a false step");
	}

	{ // direct BSP geometry does not link a 64-unit drop
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.WallX(0, -256, 256, 0, 64, -1);
		m.Floor(0, -256, 512, 256, 64);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point high = { 400, 0, 64 };
		const int n = Path(m, a, high, p, partial, &settings);
		Check(n == 0 || partial, "direct BSP: 64-unit ledge remains disconnected");
	}
	{ // direct BSP geometry retains small but valid disconnected floor regions
		Map m;
		m.Floor(-2, -2, 2, 2, 0);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point tinyA = { -1, 0, 0 };
		const Point tinyB = { 1, 0, 0 };
		const int n = Path(m, tinyA, tinyB, p, partial, &settings);
		Check(n >= 2 && !partial, "direct BSP: small valid isolated floor island is retained");
	}

	{ // wall with a gap at +y
		Map m;
		m.Floor(-512, -256, 512, 256, 0);
		m.WallX(-8, -256, 128, 0, 128, -1);
		m.WallX(8, -256, 128, 0, 128, 1);
		const int n = Path(m, a, b, p, partial);
		bool aroundGap = false;
		for (int i = 0; i < n; i++)
			aroundGap = aroundGap || (p[i].pos.y > 136 && fabs(p[i].pos.x) < 64);
		Check(n > 2 && !partial && aroundGap, "wall: path goes through the gap");
	}
	{ // 16 unit step up is walkable
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.WallX(0, -256, 256, 0, 16, -1);
		m.Floor(0, -256, 512, 256, 16);
		const Point high = { 400, 0, 16 };
		const int n = Path(m, a, high, p, partial);
		Check(n >= 2 && !partial, "16 unit step: walkable");
	}
	{ // 64 unit ledge is not
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.WallX(0, -256, 256, 0, 64, -1);
		m.Floor(0, -256, 512, 256, 64);
		const Point high = { 400, 0, 64 };
		const int n = Path(m, a, high, p, partial);
		Check(n == 0 || partial, "64 unit ledge: no full path");
	}

	{ // A 1-2 unit raised worldspawn box still blocks crouched clearance.
		Map m;
		m.Floor(-256, -256, 256, 256, 0);
		m.CrouchClipBox(-96, 96, -96, 96, -18, 20);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspCrouchEnabled = 0;
		settings.bspFloatDistance = 31.0f;
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Point projected;
		const Point underBox = { 0, 0, 0 };
		const Point outsideBox = { 160, 0, 0 };
		Check(built && !mesh.ProjectPoint(underBox, projected, 2.0f, 2.0f) &&
			mesh.ProjectPoint(outsideBox, projected, 2.0f, 2.0f),
			"direct BSP: crouch clip hull removes floor below a low worldspawn obstruction");
	}

	{ // Collision-only CLIP geometry blocks navmesh and prevents thin-wall links.
		Map m;
		m.Floor(-512, -256, 512, 256, 0);
		m.CrouchClipWallX(-24, 24);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspCrouchEnabled = 0;
		settings.bspFloatDistance = 0.0f;
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Point projected;
		const Point left = { -400, 0, 0 };
		const Point blocked = { 0, 0, 0 };
		const Point right = { 400, 0, 0 };
		const bool leftExists = built && mesh.ProjectPoint(left, projected, 2.0f, 2.0f);
		const bool blockedExists = built && mesh.ProjectPoint(blocked, projected, 2.0f, 2.0f);
		const bool rightExists = built && mesh.ProjectPoint(right, projected, 2.0f, 2.0f);
		PathPoint route[32];
		bool routePartial = false;
		const int pathCount = built ? mesh.FindPath(left, right, route, 32, 0.0f, &routePartial) : 0;
		Check(leftExists && rightExists && !blockedExists,
			"direct BSP: collision-only crouch clip hull removes the blocked floor strip");
		Check(pathCount == 0 || routePartial,
			"direct BSP: floor polygons on opposite sides of a thin clip wall remain disconnected");
	}

	{ // Raised worldspawn faces carve lower floor only beneath their footprint.
		Map m;
		m.Floor(-128, -128, 128, 128, 0);
		m.Floor(-64, -64, 64, 64, 4);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspCrouchEnabled = 0;
		settings.bspFloatDistance = 5.0f;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Point projected;
		const Point belowRaisedFace = { 0, 0, 0 };
		const Point outsideRaisedFace = { 96, 0, 0 };
		Check(built && !mesh.ProjectPoint(belowRaisedFace, projected, 2.0f, 0.5f) &&
			mesh.ProjectPoint(outsideRaisedFace, projected, 2.0f, 0.5f),
			"direct BSP: floating face carves the lower floor only under its footprint");
		NavMesh uncarved;
		settings.bspFloatDistance = 0.0f;
		const bool uncarvedBuilt = uncarved.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Check(uncarvedBuilt && uncarved.ProjectPoint(belowRaisedFace, projected, 2.0f, 0.5f),
			"direct BSP: zero float distance disables floating-face carving");
	}

	{ // Direct BSP crouch cells remain separate from optimized Detour polygons.
		Map m;
		m.Floor(-128, -128, 128, 128, 0);
		m.Ceiling(-64, -64, 64, 64, 48);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		// Keep the two triangles of this quad as separate Detour polygons.
		settings.bspMaxPolygonVertices = 3;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		const Point underBridge = { 0, 0, 0 };
		const Point hullOverhang = { 72, 0, 0 };
		const Point beyondHull = { 88, 0, 0 };
		const Point bboxOverlapMins = { 60, -12, 0 };
		const Point bboxOverlapMaxs = { 92, 12, 72 };
		Check(built && mesh.IsCrouchOverlappingBounds(bboxOverlapMins, bboxOverlapMaxs),
			"direct BSP crouch overlay: bbox overlap triggers before centre enters zone");
		Check(built && mesh.CrouchRegionCount() > 0 && mesh.IsCrouchAt(underBridge),
			"direct BSP crouch overlay: builds independent cells for 48-unit clearance");
		const Point acrossFloorSeam = { 8, -8, 0 };
		Check(built && mesh.IsCrouchAt(acrossFloorSeam),
			"direct BSP crouch overlay: cells cross adjacent coplanar Detour polygon seams");
		Check(built && mesh.IsCrouchAt(hullOverhang) && !mesh.IsCrouchAt(beyondHull),
			"direct BSP crouch overlay: ceiling footprint expands by NPC hull width");

		PathPoint route[32];
		bool routePartial = false;
		const Point routeStart = { -120, 0, 0 };
		const Point routeGoal = { 120, 0, 0 };
		const int count = built ? mesh.FindPath(routeStart, routeGoal,
			route, 32, 0.0f, &routePartial) : 0;
		bool sawStand = false, sawCrouch = false;
		for (int i = 0; i < count; i++)
		{
			sawStand = sawStand || !route[i].crouch;
			sawCrouch = sawCrouch || route[i].crouch;
		}
		Check(count >= 2 && !routePartial && sawStand && sawCrouch &&
			!route[count - 1].crouch,
			"direct BSP crouch overlay: path inserts crouch entry and exit points");
	}
	{ // 48 unit high tunnel section needs crouching
		Map m;
		m.Floor(-512, -256, 512, 256, 0);
		m.Ceiling(-64, -256, 64, 256, 48);
		const int n = Path(m, a, b, p, partial);
		bool crouch = false;
		for (int i = 0; i < n; i++)
			crouch = crouch || p[i].crouch;
		Check(n >= 2 && !partial && crouch, "low ceiling: path marked crouch");
	}
	{ // bad input is rejected
		NavMesh mesh;
		const unsigned char junk[200] = { 29 };
		char error[64];
		Check(!mesh.Build(junk, sizeof(junk), error, sizeof(error)) && !mesh.IsLoaded(), "bad file rejected");
	}

	printf(failures ? "%d FAILED\n" : "all passed\n", failures);
	return failures ? 1 : 0;
}
