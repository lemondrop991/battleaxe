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
	}

	void Floor(float x0, float y0, float x1, float y1, float z)
	{
		const float q[4][3] = { { x0, y0, z }, { x1, y0, z }, { x1, y1, z }, { x0, y1, z } };
		Face(q, 0, 0, 1);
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
		int model[16] = { 0 };
		model[15] = numFaces;
		const char entities[] = "{\n\"classname\" \"worldspawn\"\n}\n";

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
		lump(0, entities, sizeof(entities));
		lump(1, planes.data(), planes.size() * 4);
		lump(3, verts.data(), verts.size() * 4);
		lump(7, faces.data(), faces.size());
		lump(12, edges.data(), edges.size() * 2);
		lump(13, surfEdges.data(), surfEdges.size() * 4);
		lump(14, model, sizeof(model));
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

static int polygonLinkCount = 0;

static void CountPolygonLink(const Point &a, const Point &b)
{
	(void)a;
	(void)b;
	polygonLinkCount++;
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
	{ // one long boundary joins four shorter, separately elevated neighbours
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
			"direct BSP: partial shared edge connects all four adjacent floor sections");
	}
	{ // step connections preserve the original ground polygon outlines
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.Floor(0, -256, 512, -160, 4);
		m.Floor(0, -96, 512, -32, 8);
		m.Floor(0, 32, 512, 96, 12);
		m.Floor(0, 160, 512, 256, 16);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Check(built && mesh.PolyCount() <= 9,
			"direct BSP: four step links do not fragment the five ground polygons");
	}
	{ // partial overlaps separated by more than the step limit stay disconnected
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.Floor(0, -256, 512, -160, 64);
		m.Floor(0, -96, 512, -32, 65);
		m.Floor(0, 32, 512, 96, 66);
		m.Floor(0, 160, 512, 256, 67);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point low = { -400, -208, 0 };
		const Point high = { 400, -208, 64 };
		const int n = Path(m, low, high, p, partial, &settings);
		Check(n == 0 || partial,
			"direct BSP: off-mesh step links reject over-height boundaries");
	}
	{ // a farther parallel floor must not bypass the nearest intermediate quad
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.Floor(4, -256, 8, 256, 8);
		m.Floor(12, -256, 512, 256, 16);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point low = { -400, 0, 0 };
		const Point high = { 400, 0, 16 };
		const int n = Path(m, low, high, p, partial, &settings);
		Check(n >= 2 && !partial,
			"direct BSP: successive step links traverse through the intermediate floor");

		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		if (built)
			mesh.Classify(AllowTestFloor, 0);
		polygonLinkCount = 0;
		Point surface = { 0, 0, 0 };
		const bool selected = built && mesh.VisitPolygonLinks(low, surface, CountPolygonLink);
		Check(selected && polygonLinkCount == 1,
			"direct BSP: first floor links only to its nearest intermediate neighbour");
	}
	{ // offset stair treads connect without splitting the source floor polygons
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.WallX(0, -256, 256, 0, 16, -1);
		m.Floor(16, -256, 512, 256, 16);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point low = { -400, 0, 0 };
		const Point high = { 400, 0, 16 };
		const int n = Path(m, low, high, p, partial, &settings);
		Check(n >= 2 && !partial,
			"direct BSP: bidirectional off-mesh link connects a horizontally offset 16-unit stair");
	}
	{ // short overlapping stair edges remain connectable
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.Floor(16, -2, 512, 2, 16);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point low = { -400, 0, 0 };
		const Point high = { 400, 0, 16 };
		const int n = Path(m, low, high, p, partial, &settings);
		Check(n >= 2 && !partial,
			"direct BSP: short four-unit overlapping step edges connect");
	}
	{ // debug visualization must expose the real off-mesh stair connection
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.WallX(0, -256, 256, 0, 16, -1);
		m.Floor(16, -256, 512, 256, 16);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		if (built)
			mesh.Classify(AllowTestFloor, 0);
		polygonLinkCount = 0;
		Point surface = { 0, 0, 0 };
		const Point low = { -400, 0, 0 };
		const bool selected = built && mesh.VisitPolygonLinks(low, surface, CountPolygonLink);
		Check(selected && polygonLinkCount > 0 && mesh.PolyCount() <= 3,
			"direct BSP: offset stair link is visible without fragmenting floor polygons");
	}
	{ // step links must still respect the horizontal and vertical climb limits
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.Floor(32, -256, 512, 256, 64);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const Point low = { -400, 0, 0 };
		const Point high = { 400, 0, 64 };
		const int n = Path(m, low, high, p, partial, &settings);
		Check(n == 0 || partial,
			"direct BSP: offset floors beyond step limits remain disconnected");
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
	{ // debug inspection reports connected polygons from the selected stair tread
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
		if (built)
			mesh.Classify(AllowTestFloor, 0);
		polygonLinkCount = 0;
		Point surface = { 0, 0, 0 };
		const Point lowFloor = { -400, 0, 0 };
		const bool selected = built && mesh.VisitPolygonLinks(lowFloor, surface, CountPolygonLink);
		Check(selected && polygonLinkCount > 0,
			"direct BSP debug: selected stair polygon exposes its connected neighbour");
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
