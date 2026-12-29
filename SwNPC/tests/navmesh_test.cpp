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
	int numFaces = 0;
	int worldFaceCount = 0;
	bool entityFace = false;
	std::string brushEntityClass;
	int brushEntitySpawnFlags = 0;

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

	std::vector<unsigned char> Bsp()
	{
		int models[32] = { 0 };
		models[15] = worldFaceCount;
		std::string entities = "{\n\"classname\" \"worldspawn\"\n}\n";
		if (numFaces > worldFaceCount && !brushEntityClass.empty())
		{
			models[30] = worldFaceCount;
			models[31] = numFaces - worldFaceCount;
			char spawnFlags[24];
			sprintf(spawnFlags, "%d", brushEntitySpawnFlags);
			entities += "{\n\"classname\" \"" + brushEntityClass +
				"\"\n\"model\" \"*1\"\n\"spawnflags\" \"" +
				spawnFlags + "\"\n}\n";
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
		lump(3, verts.data(), verts.size() * 4);
		lump(7, faces.data(), faces.size());
		lump(12, edges.data(), edges.size() * 2);
		lump(13, surfEdges.data(), surfEdges.size() * 4);
		lump(14, models, sizeof(models));
		return out;
	}
};

static unsigned char AllowTestFloor(const Point &floor, float supportLift)
{
	(void)floor;
	(void)supportLift;
	return 1; // stand
}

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

	if (settings && settings->generatorMode == 2)
		mesh.Classify(AllowTestFloor, 0); // Offline tests have no GoldSrc collision engine.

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
	{ // direct mode includes static func_wall_toggle brush geometry
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.brushEntityClass = "func_wall_toggle";
		m.EntityFloor(0, -256, 512, 256, 0);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point low = { -400, 0, 0 };
		const Point high = { 400, 0, 0 };
		const int n = Path(m, low, high, p, partial, &settings);
		Check(n >= 2 && !partial,
			"direct BSP: func_wall_toggle walkable brush faces are included");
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
		const Point insideBreakable = { 0, 0, 0 };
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
	{ // debug cursor selects only the polygon actually under its exact point
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.Floor(0, -64, 512, 64, 0);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		polygonEdgeCount = 0;
		const Point low = { -400, 0, 0 };
		const bool selected = built && mesh.VisitPolygonAtPoint(low, info, CountPolygonEdge);
		Check(selected && polygonEdgeCount == info.vertexCount && info.connectedPolygons == 1,
			"direct BSP debug: hovered polygon exposes its edges and connected neighbour count");

		const Point belowFloor = { -400, 0, -64 };
		const bool recovered = built && mesh.VisitPolygonAtPoint(belowFloor, info, 0);
		Check(recovered && fabsf(info.surfacePosition.x - belowFloor.x) < 0.01f &&
			fabsf(info.surfacePosition.y - belowFloor.y) < 0.01f &&
			fabsf(info.surfacePosition.z) < 0.5f,
			"direct BSP debug: cursor below the floor projects vertically without changing horizontal position");

		const Point justOutside = { -400, 257, 0 };
		Check(built && !mesh.VisitPolygonAtPoint(justOutside, info, 0),
			"direct BSP debug: cursor one unit outside an edge does not snap onto the polygon");
	}
	{ // debug cursor intersects the exact navmesh surface along the camera ray
		Map m;
		m.Floor(-512, -256, 512, 256, 0);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		if (built)
			mesh.Classify(AllowTestFloor, 0);
		swnav::PolygonDebugInfo info;
		polygonEdgeCount = 0;
		const Point rayStart = { -400, 0, 128 };
		const Point rayEnd = { -400, 0, -128 };
		const bool selected = built && mesh.VisitPolygonAlongRay(
			rayStart, rayEnd, info, CountPolygonEdge);
		Check(selected && fabsf(info.surfacePosition.x - rayStart.x) < 0.01f &&
			fabsf(info.surfacePosition.y - rayStart.y) < 0.01f &&
			fabsf(info.surfacePosition.z) < 0.5f &&
			polygonEdgeCount == info.vertexCount,
			"direct BSP debug: camera ray intersects and outlines the exact polygon surface");

		const Point blockedEnd = { -400, 0, 8 };
		Check(built && !mesh.VisitPolygonAlongRay(rayStart, blockedEnd, info, 0),
			"direct BSP debug: a ray ending before the floor cannot select it");
	}
	{ // a ray through an empty gap must not select either adjacent floor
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
		if (built)
			mesh.Classify(AllowTestFloor, 0);
		swnav::PolygonDebugInfo info;
		const Point rayStart = { 0, 0, 128 };
		const Point rayEnd = { 0, 0, -128 };
		Check(built && !mesh.VisitPolygonAlongRay(rayStart, rayEnd, info, 0),
			"direct BSP debug: camera ray through a horizontal gap selects no polygon");
	}
	{ // debug inspection rejects empty space instead of snapping to nearby floors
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
		const Point emptyGap = { 0, 0, 0 };
		Check(built && !mesh.VisitPolygonAtPoint(emptyGap, info, 0),
			"direct BSP debug: an empty gap is not assigned to the nearest polygon");
		const Point belowGap = { 0, 0, -64 };
		Check(built && !mesh.VisitPolygonAtPoint(belowGap, info, 0),
			"direct BSP debug: vertical correction never snaps across an empty horizontal gap");
	}
	{ // polygon hover reports its actual boundary and unique connected polygon count
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.Floor(0, -64, 512, 64, 0);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		polygonEdgeCount = 0;
		const Point inside = { -400, 0, 0 };
		const bool selected = built && mesh.VisitPolygonAtPoint(inside, info, CountPolygonEdge);
		Check(selected && info.vertexCount == polygonEdgeCount && info.vertexCount >= 3,
			"direct BSP debug: selected polygon reports and visits all of its edges");
		Check(selected && info.connectedPolygons == 1,
			"direct BSP debug: hover info counts the connected neighbouring polygon");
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
		const Point lowFloor = { -400, 0, 0 };
		const bool selected = built && mesh.VisitPolygonAtPoint(lowFloor, info, 0);
		Check(selected && info.connectedPolygons > 0,
			"direct BSP debug: selected stair polygon reports its connected neighbour");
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
