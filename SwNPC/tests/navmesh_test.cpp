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

static int g_carveDebugCount = 0;
static void CountCarveDebugPoint(const Point &point)
{
	(void)point;
	g_carveDebugCount++;
}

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
	std::string brushEntityAngle;
	int brushEntitySpawnFlags = 0;
	bool worldSolidOnPositiveX = false;
	float worldSolidNormalX = 1.0f;
	float worldSolidNormalY = 0.0f;
	float worldSolidPlaneDist = 0.0f;
	// Grown hull planes of each clip brush: outward normal x, y, z and distance.
	std::vector<std::vector<float> > clipBrushes;

	// An invisible clip brush turned 'degrees' around its centre, present only
	// in the hull 3 collision tree. Angled faces grow by 16 units in 'legacy'
	// compiles (and Valve's qcsg), or by the whole box corner otherwise.
	void ClipBrushTurned(float cx, float cy, float halfX, float halfY, float z0, float z1,
		float degrees, bool legacy)
	{
		const float radians = degrees * 3.14159265f / 180.0f;
		const float cosine = cosf(radians), sine = sinf(radians);
		const float normals[4][2] = { { cosine, sine }, { -cosine, -sine },
			{ -sine, cosine }, { sine, -cosine } };
		std::vector<float> brush;
		for (int face = 0; face < 4; face++)
		{
			const float x = normals[face][0], y = normals[face][1];
			const float grow = 16.0f * (legacy ? x * x + y * y : fabsf(x) + fabsf(y));
			const float distance = x * cx + y * cy + (face < 2 ? halfX : halfY) + grow;
			const float plane[4] = { x, y, 0.0f, distance };
			brush.insert(brush.end(), plane, plane + 4);
		}
		// Axial planes on the grown bounds; the compiler adds them as bevels.
		const float reachX = fabsf(cosine) * halfX + fabsf(sine) * halfY + 16.0f;
		const float reachY = fabsf(sine) * halfX + fabsf(cosine) * halfY + 16.0f;
		const float axial[6][4] = {
			{ 1, 0, 0, cx + reachX }, { -1, 0, 0, reachX - cx },
			{ 0, 1, 0, cy + reachY }, { 0, -1, 0, reachY - cy },
			{ 0, 0, 1, z1 + 18.0f }, { 0, 0, -1, 18.0f - z0 } };
		brush.insert(brush.end(), &axial[0][0], &axial[0][0] + 24);
		clipBrushes.push_back(brush);
	}

	void ClipBrush(float x0, float y0, float z0, float x1, float y1, float z1)
	{
		ClipBrushTurned((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (x1 - x0) * 0.5f,
			(y1 - y0) * 0.5f, z0, z1, 0.0f, true);
	}

	void Polygon(const float (*points)[3], int count, float nx, float ny, float nz)
	{
		const short plane = static_cast<short>(planes.size() / 5), side = 0;
		const float p[5] = { nx, ny, nz, 0.0f, 0.0f };
		planes.insert(planes.end(), p, p + 5);

		const int first = static_cast<int>(surfEdges.size());
		const unsigned short base = static_cast<unsigned short>(verts.size() / 3);
		for (int i = 0; i < count; i++)
		{
			verts.insert(verts.end(), points[i], points[i] + 3);
			surfEdges.push_back(static_cast<int>(edges.size() / 2));
			edges.push_back(static_cast<unsigned short>(base + i));
			edges.push_back(static_cast<unsigned short>(base + (i + 1) % count));
		}

		char face[20] = { 0 };
		const short edgeCount = static_cast<short>(count), tex = -1;
		memcpy(face, &plane, 2);
		memcpy(face + 2, &side, 2);
		memcpy(face + 4, &first, 4);
		memcpy(face + 8, &edgeCount, 2);
		memcpy(face + 10, &tex, 2);
		faces.insert(faces.end(), face, face + 20);
		numFaces++;
		if (!entityFace)
			worldFaceCount++;
	}

	void Face(const float quad[4][3], float nx, float ny, float nz)
	{
		Polygon(quad, 4, nx, ny, nz);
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

	void DownwardRampX(float x0, float y0, float x1, float y1, float z0, float z1)
	{
		const float q[4][3] = {
			{ x0, y0, z0 }, { x1, y0, z1 },
			{ x1, y1, z1 }, { x0, y1, z0 }
		};
		const float slope = (z1 - z0) / (x1 - x0);
		const float normalLength = sqrtf(slope * slope + 1.0f);
		Face(q, slope / normalLength, 0.0f, -1.0f / normalLength);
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
			entities += std::string("\"spawnflags\" \"") + spawnFlags + "\"\n}\n";
		}

		std::vector<char> nodes, leaves;
		// Hull 3 as the compiler writes it: one chain of planes per brush, and
		// axial planes always facing positive.
		std::vector<short> clipNodes;
		for (size_t brush = 0; brush < clipBrushes.size(); brush++)
		{
			const std::vector<float> &sides = clipBrushes[brush];
			const int count = static_cast<int>(sides.size() / 4);
			const short outside = brush + 1 < clipBrushes.size() ?
				static_cast<short>(clipNodes.size() / 4 + count) : -1;
			for (int side = 0; side < count; side++)
			{
				float plane[5] = { sides[side * 4], sides[side * 4 + 1],
					sides[side * 4 + 2], sides[side * 4 + 3], 0.0f };
				const bool flip = plane[0] + plane[1] + plane[2] < 0.0f &&
					(fabsf(plane[0]) == 1.0f || fabsf(plane[1]) == 1.0f || fabsf(plane[2]) == 1.0f);
				if (flip)
					for (int i = 0; i < 4; i++)
						plane[i] = -plane[i];
				const int planeIndex = static_cast<int>(planes.size() / 5);
				planes.insert(planes.end(), plane, plane + 5);
				const short inside = side == count - 1 ? -2 :
					static_cast<short>(clipNodes.size() / 4 + 1);
				short node[4] = { 0, 0, flip ? inside : outside, flip ? outside : inside };
				memcpy(node, &planeIndex, sizeof(planeIndex));
				clipNodes.insert(clipNodes.end(), node, node + 4);
			}
		}
		if (!clipBrushes.empty())
			models[12] = 0; // world model hull-3 headnode.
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
		if (!clipNodes.empty()) lump(9, clipNodes.data(), clipNodes.size() * sizeof(short));
		if (!nodes.empty()) lump(5, nodes.data(), nodes.size());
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

	{ // angled clip fences, as both kinds of compile write them
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		const float angles[] = { 15.0f, 30.0f, 45.0f, 60.0f, 135.0f };
		for (int legacy = 0; legacy < 2; legacy++)
			for (size_t i = 0; i < sizeof(angles) / sizeof(angles[0]); i++)
			{
				Map m;
				m.Floor(-256, -256, 256, 256, 0);
				m.ClipBrushTurned(0, 0, 2, 96, 0, 128, angles[i], legacy != 0);
				NavMesh mesh;
				char error[128] = "";
				const std::vector<unsigned char> bsp = m.Bsp();
				const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
					settings, error, sizeof(error));
				const float radians = angles[i] * 3.14159265f / 180.0f;
				const float nx = cosf(radians), ny = sinf(radians);
				int open = 0, lost = 0;
				for (float along = -94.0f; built && along <= 94.0f; along += 1.0f)
				{
					swnav::PolygonDebugInfo info;
					const Point centre = { -ny * along, nx * along, 0 };
					const Point front = { centre.x + nx * 12, centre.y + ny * 12, 0 };
					const Point back = { centre.x - nx * 12, centre.y - ny * 12, 0 };
					open += mesh.VisitPolygonAtPoint(centre, info, 0) ? 1 : 0;
					lost += mesh.VisitPolygonAtPoint(front, info, 0) ? 0 : 1;
					lost += mesh.VisitPolygonAtPoint(back, info, 0) ? 0 : 1;
				}
				char label[128];
				snprintf(label, sizeof(label), "clip brush: %.0f degree fence, %s compile (open %d, lost %d)",
					angles[i], legacy ? "legacy" : "simple", open, lost);
				Check(built && open == 0 && lost == 0, label);
			}
	}
	{ // clip brushes: holes follow the brush faces, not the grown hull
		struct Probe
		{
			static bool Walkable(const NavMesh &mesh, float x, float y)
			{
				swnav::PolygonDebugInfo info;
				const Point point = { x, y, 0 };
				return mesh.VisitPolygonAtPoint(point, info, 0);
			}
		};
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		char error[128] = "";

		Map m;
		m.Floor(-512, -256, -40, 256, 0);
		m.Floor(-40, -256, 40, 256, 0);
		m.Floor(40, -256, 512, 256, 0);
		m.ClipBrush(-32, -96, 0, 32, 96, 128);
		NavMesh mesh;
		std::vector<unsigned char> bsp = m.Bsp();
		bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()), settings, error, sizeof(error));
		Check(built && !Probe::Walkable(mesh, 0, 0) && !Probe::Walkable(mesh, -30, 90) &&
			!Probe::Walkable(mesh, 30, -90), "clip brush: floor inside the brush is removed");
		Check(built && Probe::Walkable(mesh, -34, 3) && Probe::Walkable(mesh, 34, 3) &&
			Probe::Walkable(mesh, 3, 98) && Probe::Walkable(mesh, 3, -98),
			"clip brush: floor just outside every face is kept");
		PathPoint around[32];
		bool incomplete = true;
		const Point from = { -200, 0, 0 }, to = { 200, 0, 0 };
		const int count = built ? mesh.FindPath(from, to, around, 32, 0.0f, &incomplete) : 0;
		Check(count > 2 && !incomplete, "clip brush: path goes around");

		struct Case { float z0, z1; bool walkable; const char *what; };
		const Case cases[] = {
			{ 0, 16, true, "clip brush: a step-height obstacle keeps the floor" },
			{ 0, 32, false, "clip brush: an obstacle too high to step on is carved" },
			{ 48, 128, true, "clip brush: crouch clearance underneath keeps the floor" },
			{ 24, 128, false, "clip brush: no crouch clearance underneath is carved" }
		};
		for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
		{
			Map one;
			one.Floor(-256, -256, 256, 256, 0);
			one.ClipBrush(-48, -48, cases[i].z0, 48, 48, cases[i].z1);
			NavMesh result;
			bsp = one.Bsp();
			built = result.Build(bsp.data(), static_cast<int>(bsp.size()), settings, error, sizeof(error));
			Check(built && Probe::Walkable(result, 3, 7) == cases[i].walkable, cases[i].what);
		}

		// The hull also contains ordinary walls; floor beside them must stay.
		Map wall;
		wall.Floor(-256, -256, 0, 256, 0);
		wall.ClipBrush(0, -256, 0, 64, 256, 128);
		NavMesh beside;
		bsp = wall.Bsp();
		built = beside.Build(bsp.data(), static_cast<int>(bsp.size()), settings, error, sizeof(error));
		Check(built && beside.PolyCount() == 1 && Probe::Walkable(beside, -2, 7),
			"clip brush: floor ending at a solid face is unchanged");
	}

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

	{ // coplanar convex faces merge beyond the former six-vertex limit without changing their outline
		Map m;
		const float right[5][3] = {
			{ -256, -64, 0 }, { -128, -192, 0 }, { 128, -192, 0 },
			{ 256, -64, 0 }, { 256, 64, 0 }
		};
		const float left[5][3] = {
			{ -256, -64, 0 }, { 256, 64, 0 }, { 128, 192, 0 },
			{ -128, 192, 0 }, { -256, 64, 0 }
		};
		m.Polygon(right, 5, 0, 0, 1);
		m.Polygon(left, 5, 0, 0, 1);

		swnav::BuildSettings fine, merged;
		fine.generatorMode = merged.generatorMode = 2;
		fine.bspCrouchEnabled = merged.bspCrouchEnabled = 0;
		fine.bspMaxPolygonVertices = 6;
		merged.bspMaxPolygonVertices = 8;
		NavMesh fineMesh, mergedMesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool fineBuilt = fineMesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			fine, error, sizeof(error));
		const bool mergedBuilt = mergedMesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			merged, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point centre = { 0, 0, 0 };
		const bool outlinePreserved = mergedBuilt &&
			mergedMesh.VisitPolygonAtPoint(centre, info, 0) && info.vertexCount == 8;
		Check(fineBuilt && mergedBuilt && fineMesh.PolyCount() == 2 &&
			mergedMesh.PolyCount() == 1 && outlinePreserved,
			"direct BSP: adjacent coplanar pentagons merge into one exact eight-vertex polygon");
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
	{ // large func_button floor overlay: many world surfaces cross one large button deck
		Map m;
		const int columns = 8, rows = 8;
		const float x0 = -2048.0f, y0 = -2048.0f, tile = 512.0f;
		for (int row = 0; row < rows; row++)
			for (int column = 0; column < columns; column++)
			{
				const float left = x0 + column * tile;
				const float front = y0 + row * tile;
				const int offset = (column * 3 + row * 5) % 6;
				// Each face crosses the deck at a different X position.
				m.RampX(left, front, left + tile, front + tile,
					60.0f + offset, 84.0f - 2.0f * offset);
			}
		m.brushEntityClass = "func_button";
		m.brushEntityAngle = "-1";
		m.BrushBox(x0, y0, 56.0f, x0 + columns * tile, y0 + rows * tile, 72.0f);

		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		NavMesh mesh;
		char error[192] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point buttonDeck = { x0 + 32.0f, y0 + 32.0f, 72.0f };
		const Point upperWorldRamp = { x0 + tile - 32.0f, y0 + 32.0f, 83.0f };
		const bool deckKept = built && mesh.VisitPolygonAtPoint(buttonDeck, info, 0) &&
			fabsf(info.surfacePosition.z - 72.0f) < 0.1f;
		const bool upperRampKept = built && mesh.VisitPolygonAtPoint(upperWorldRamp, info, 0) &&
			info.surfacePosition.z > 80.0f;
		Check(built && deckKept && upperRampKept,
			"direct BSP: large func_button floor overlays many crossing world surfaces");
	}
	{ // near-coincident ramp contours create narrow button-overlay cells
		Map m;
		const float x0 = -2048.0f, y0 = -2048.0f;
		// Both world ramps cross the button deck near its left edge. Their
		// 0.0005-unit height offset separates the equality contours by 0.002 units.
		m.RampX(x0, y0, 2048.0f, 2048.0f, 71.5f, 1095.5f);
		m.RampX(x0, y0, 2048.0f, 2048.0f, 71.5005f, 1095.5005f);
		m.brushEntityClass = "func_button";
		m.brushEntityAngle = "-1";
		m.BrushBox(x0, y0, 56.0f, 2048.0f, 2048.0f, 72.0f);

		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspVertexTolerance = 0.0001f;
		NavMesh mesh;
		char error[256] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Check(built,
			"direct BSP: near-coincident ramp contours do not break button overlay triangulation");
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

	{ // entity tops block worldspawn cutters but entity brushes never carve floors
		Map m;
		m.Floor(-256, -256, 256, 256, 0);
		m.brushEntityClass = "func_door";
		m.BrushBox(-32, -80, 0, 32, 80, 72);
		m.Ceiling(-64, -96, 64, 96, 76);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspCrouchEnabled = 0;
		settings.bspFloatDistance = 80.0f;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Point projected;
		const Point floorUnderDoor = { 0, 0, 0 };
		const Point doorTop = { 0, 0, 72 };
		Check(built &&
			mesh.ProjectPoint(floorUnderDoor, projected, 2.0f, 0.5f) &&
			mesh.ProjectPoint(doorTop, projected, 2.0f, 0.5f),
			"direct BSP: entity top blocks the beam and entity faces do not carve");
	}

	{ // trigger-only breakables carve their footprint from worldspawn floors
		Map m;
		m.Floor(-512, -256, 512, 256, 0);
		m.brushEntityClass = "func_breakable";
		m.brushEntitySpawnFlags = 1; // SF_BREAK_TRIGGER_ONLY.
		m.BrushBox(-32, -80, 0, 32, 80, 72);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspObstaclePadding = 16.0f;
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point insideBreakable = { 0, 0, 0 };
		const Point outsideBreakable = { 100, 0, 0 };
		Check(built && !mesh.VisitPolygonAtPoint(insideBreakable, info, 0) &&
			mesh.VisitPolygonAtPoint(outsideBreakable, info, 0),
			"direct BSP: trigger-only func_breakable carves only its worldspawn footprint");
	}
	{ // func_wall contributes its own top and blocks worldspawn beneath its volume
		Map m;
		m.Floor(-512, -256, 512, 256, 0);
		m.brushEntityClass = "func_wall";
		m.BrushBox(-32, -80, 0, 32, 80, 72);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point insideWall = { 0, 0, 0 };
		const Point wallTop = { 0, 0, 72 };
		const Point outsideWall = { 100, 0, 0 };
		Check(built && !mesh.VisitPolygonAtPoint(insideWall, info, 0) &&
			mesh.VisitPolygonAtPoint(wallTop, info, 0) &&
			mesh.VisitPolygonAtPoint(outsideWall, info, 0),
			"direct BSP: func_wall blocks worldspawn floor but retains its own top");
	}
	{ // additional spawnflags do not turn a breakable into trigger-only
		Map m;
		m.Floor(-256, -128, 256, 128, 0);
		m.brushEntityClass = "func_breakable";
		m.brushEntitySpawnFlags = 3;
		m.BrushBox(-32, -64, 0, 32, 64, 72);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		const Point insideBreakable = { 0, 0, 0 };
		Check(built && mesh.VisitPolygonAtPoint(insideBreakable, info, 0),
			"direct BSP: breakables with extra spawnflags are not trigger-only carvers");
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

	{ // Upward-facing worldspawn faces do not cast floating cutters.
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
		Check(built && mesh.ProjectPoint(belowRaisedFace, projected, 2.0f, 0.5f),
			"direct BSP: upward-facing platform faces do not cast cutters");
	}

	{ // A nearby underside stops at the first floor face beneath its footprint.
		Map m;
		m.Floor(-128, -128, 128, 128, 0);
		m.Floor(-128, -128, 128, 128, -16);
		m.Ceiling(-64, -64, 64, 64, 4);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspCrouchEnabled = 0;
		settings.bspFloatDistance = 5.0f;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		const int fiveUnitPolygonCount = built ? mesh.PolyCount() : 0;
		NavMesh longFloatMesh;
		settings.bspFloatDistance = 31.0f;
		const bool longFloatBuilt = longFloatMesh.Build(bsp.data(),
			static_cast<int>(bsp.size()), settings, error, sizeof(error));
		Check(longFloatBuilt && longFloatMesh.PolyCount() == fiveUnitPolygonCount,
			"direct BSP: float distance controls cutter activation, not extrusion depth");

		Point projected;
		const Point upperInside = { 0, 0, 0 };
		const Point lowerInside = { 0, 0, -16 };
		const Point upperOutside = { 96, 0, 0 };
		const Point lowerOutside = { 96, 0, -16 };
		Check(built &&
			!mesh.ProjectPoint(upperInside, projected, 2.0f, 0.5f) &&
			mesh.ProjectPoint(lowerInside, projected, 2.0f, 0.5f) &&
			mesh.ProjectPoint(upperOutside, projected, 2.0f, 0.5f) &&
			mesh.ProjectPoint(lowerOutside, projected, 2.0f, 0.5f),
			"direct BSP: underside cutter removes only the first floor face");

		NavMesh uncarved;
		settings.bspFloatDistance = 0.0f;
		const bool uncarvedBuilt = uncarved.Build(bsp.data(),
			static_cast<int>(bsp.size()), settings, error, sizeof(error));
		Check(uncarvedBuilt &&
			uncarved.ProjectPoint(upperInside, projected, 2.0f, 0.5f) &&
			uncarved.ProjectPoint(lowerInside, projected, 2.0f, 0.5f),
			"direct BSP: zero float distance disables underside cutters");
	}


	

	{ // A tiny nearby floor patch cannot activate the rest of a large underside face.
		Map m;
		m.Floor(-128, -128, 128, 128, 0);
		m.Floor(-128, -128, -64, -64, 63);
		m.Ceiling(-128, -128, 128, 128, 64);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspCrouchEnabled = 0;
		settings.bspFloatDistance = 70.0f;
		g_carveDebugCount = 0;
		settings.carveDebugVisitor = CountCarveDebugPoint;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Point projected;
		const Point insidePatch = { -96, -96, 0 };
		const Point patchTop = { -96, -96, 63 };
		const Point outsidePatch = { 96, -64, 0 };
		Check(built && g_carveDebugCount > 0 &&
			mesh.ProjectPoint(insidePatch, projected, 2.0f, 0.5f) &&
			!mesh.ProjectPoint(patchTop, projected, 2.0f, 0.5f) &&
			!mesh.ProjectPoint(outsidePatch, projected, 2.0f, 0.5f),
			"direct BSP: higher floor blocks the cutter only beneath its footprint");

		g_carveDebugCount = 0;
		NavMesh noFloat;
		settings.bspFloatDistance = 0.0f;
		const bool noFloatBuilt = noFloat.Build(bsp.data(),
			static_cast<int>(bsp.size()), settings, error, sizeof(error));
		Check(noFloatBuilt && g_carveDebugCount == 0 &&
			noFloat.ProjectPoint(insidePatch, projected, 2.0f, 0.5f) &&
			noFloat.ProjectPoint(patchTop, projected, 2.0f, 0.5f) &&
			noFloat.ProjectPoint(outsidePatch, projected, 2.0f, 0.5f),
			"direct BSP: zero float disables local underside cutters and debug markers");
	}


	{ // angled underside facets do not project cutters through crouch openings
		Map m;
		m.Floor(-128, -128, 128, 128, 0);
		m.DownwardRampX(-64, -64, 64, 64, 64, 84);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspCrouchEnabled = 0;
		settings.bspFloatDistance = 80.0f;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Point projected;
		const Point underFacet = { 0, 0, 0 };
		Check(built && mesh.ProjectPoint(underFacet, projected, 2.0f, 0.5f),
			"direct BSP: angled downward facets do not carve navmesh");
	}

	{ // Downward-facing worldspawn undersides carve nearby floors despite the ground offset.
		Map m;
		m.Floor(-128, -128, 128, 128, 0);
		m.Ceiling(-64, -64, 64, 64, -1.5f);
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
		const Point belowUnderside = { 0, 0, 0 };
		const Point outsideUnderside = { 96, 0, 0 };
		Check(built && !mesh.ProjectPoint(belowUnderside, projected, 2.0f, 0.5f) &&
			mesh.ProjectPoint(outsideUnderside, projected, 2.0f, 0.5f),
			"direct BSP: underside 1.5 units below the floor still carves only beneath its footprint");

		Map beyondOffset;
		beyondOffset.Floor(-128, -128, 128, 128, 0);
		beyondOffset.Ceiling(-64, -64, 64, 64, -2.5f);
		const std::vector<unsigned char> beyondBsp = beyondOffset.Bsp();
		NavMesh beyondMesh;
		const bool beyondBuilt = beyondMesh.Build(beyondBsp.data(),
			static_cast<int>(beyondBsp.size()), settings, error, sizeof(error));
		Check(beyondBuilt && beyondMesh.ProjectPoint(belowUnderside, projected, 2.0f, 0.5f),
			"direct BSP: underside beyond the 2-unit ground offset does not carve");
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
