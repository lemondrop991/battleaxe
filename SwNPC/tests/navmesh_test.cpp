// Offline test: writes small synthetic BSP30 maps and checks the paths.
// Build and run from SwNPC/:  sh tests/run_navmesh_test.sh
#include "../source/follow_move.h"
#include "../source/navmesh/NavMesh.h"
#include "../source/drop_move.h"
#include "../source/push_plan.h"
#include "../source/jump_move.h"
#include "../source/step_move.h"

#include <algorithm>
#include <math.h>
#include <cfloat>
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

	// Boxes of water in the visible (hull 0) tree: x0 y0 z0 x1 y1 z1 each. With
	// waterEntity set they belong to a func_water instead of the world.
	std::vector<std::vector<float> > waterBoxes;
	bool waterEntity = false;
	void Water(float x0, float y0, float z0, float x1, float y1, float z1)
	{
		const float box[6] = { x0, y0, z0, x1, y1, z1 };
		waterBoxes.push_back(std::vector<float>(box, box + 6));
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

		if (!waterBoxes.empty())
		{
			// Leaf 0 is empty, leaf 1 solid, leaf 2 water.
			leaves.assign(84, 0);
			const int contents[3] = { -1, -2, -3 };
			for (int leaf = 0; leaf < 3; leaf++)
				memcpy(&leaves[leaf * 28], &contents[leaf], sizeof(int));
			for (size_t box = 0; box < waterBoxes.size(); box++)
				for (int side = 0; side < 6; side++)
				{
					const int axis = side % 3;
					float plane[5] = { 0, 0, 0, waterBoxes[box][side], 0 };
					plane[axis] = 1.0f;
					const int planeIndex = static_cast<int>(planes.size() / 5);
					planes.insert(planes.end(), plane, plane + 5);
					const short next = static_cast<short>(nodes.size() / 24 + 1);
					const short outside = box + 1 < waterBoxes.size() ?
						static_cast<short>((box + 1) * 6) : -1;
					const short inside = side == 5 ? -3 : next;
					// Front is above the plane: inside for the minimum sides.
					short children[2] = { side < 3 ? inside : outside, side < 3 ? outside : inside };
					char node[24] = { 0 };
					memcpy(node, &planeIndex, sizeof(planeIndex));
					memcpy(node + 4, children, sizeof(children));
					nodes.insert(nodes.end(), node, node + 24);
				}
			models[9] = 0;
			if (waterEntity)
			{
				models[9] = -1;    // The world itself is dry.
				models[16 + 9] = 0; // Model 1's hull-0 headnode.
				entities += "{\n\"classname\" \"func_water\"\n\"model\" \"*1\"\n}\n";
			}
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

static bool AcceptSyntheticDrop(const Point &edge, const Point &outward,
	Point &landing, void *context)
{
	const float landingZ = *static_cast<const float *>(context);
	landing = Point{ edge.x + outward.x * 48.0f,
		edge.y + outward.y * 48.0f, landingZ };
	return edge.z - landing.z >= 18.0f;
}

static bool RejectSyntheticDrop(const Point &edge, const Point &outward,
	Point &landing, void *context)
{
	(void)edge;
	(void)outward;
	(void)landing;
	(void)context;
	return false;
}

static bool BuildDirect(Map &m, NavMesh &mesh)
{
	swnav::BuildSettings settings;
	settings.generatorMode = 2;
	char error[128] = "";
	const std::vector<unsigned char> bsp = m.Bsp();
	const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
		settings, error, sizeof(error));
	if (!built)
		printf("      build error: %s\n", error);
	return built;
}

static int DropIndex(const PathPoint *points, int count)
{
	for (int i = 0; i < count; i++)
		if (points[i].drop)
			return i;
	return -1;
}

static void RunDropTests()
{
	const float low = 0.0f;
	{ // No walking route at all: a drop is the only way down.
		Map m;
		m.Floor(-512, -256, 0, 256, 0);
		m.Floor(32, -256, 512, 256, 64);
		NavMesh mesh;
		const bool built = BuildDirect(m, mesh);
		const Point high = { 400, 0, 64 }, goal = { -400, 0, 0 };
		PathPoint path[32];
		bool partial = false;
		swnav::DropInfo drop;
		const int count = built ? mesh.FindRoute(high, goal, path, 32, 0.0f,
			AcceptSyntheticDrop, (void *)&low, &partial, &drop) : 0;
		const int index = DropIndex(path, count);
		Check(built && drop.used && !partial && index > 0 && drop.walkLength < 0.0f &&
			drop.takeoff.x > drop.edge.x && drop.landing.x < 0.0f,
			"runtime drop: exposed edge discovers a lower landing");
		const int rejected = built ? mesh.FindRoute(high, goal, path, 32, 0.0f,
			RejectSyntheticDrop, 0, &partial, &drop) : 0;
		Check(built && !drop.used && partial && DropIndex(path, rejected) < 0,
			"runtime drop: invalid landing callback rejects the transition");
	}
	{ // A ledge whose only walking route is a ramp far away.
		Map m;
		m.Floor(-512, -256, 0, 1152, 0);
		m.Floor(-512, 1152, 0, 1280, 0);
		m.Floor(0, -256, 512, 1024, 64);
		const float ramp[4][3] = { { 0, 1024, 64 }, { 0, 1152, 0 },
			{ 512, 1152, 0 }, { 512, 1024, 64 } };
		m.Polygon(ramp, 4, 0.0f, 0.4472f, 0.8944f);
		m.Floor(0, 1152, 512, 1280, 0);
		NavMesh mesh;
		const bool built = BuildDirect(m, mesh);
		const Point high = { 200, 0, 64 }, goal = { -200, 0, 0 };
		PathPoint walk[32], path[32];
		bool partial = true;
		const int walkCount = built ? mesh.FindPath(high, goal, walk, 32, 0.0f, &partial) : 0;
		Check(walkCount >= 2 && !partial, "runtime drop: the long way down is a complete route");

		swnav::DropInfo drop;
		const int count = built ? mesh.FindRoute(high, goal, path, 32, 0.0f,
			AcceptSyntheticDrop, (void *)&low, &partial, &drop) : 0;
		const int index = DropIndex(path, count);
		Check(drop.used && !partial && drop.walkLength > 1500.0f &&
			drop.dropLength > 300.0f && drop.dropLength < 700.0f,
			"runtime drop: shorter drop beats a complete longer walk");
		Check(index > 0 && fabsf(path[index - 1].pos.x - drop.takeoff.x) < 0.1f &&
			fabsf(path[index - 1].pos.y - drop.takeoff.y) < 0.1f &&
			fabsf(path[index - 1].pos.z - 64.0f) < 4.0f &&
			fabsf(path[index].pos.z) < 0.1f && fabsf(drop.edge.z - 64.0f) < 4.0f,
			"runtime drop: takeoff, edge and landing are recorded");

		const int kept = built ? mesh.FindRoute(high, goal, path, 32, 0.0f,
			RejectSyntheticDrop, 0, &partial, &drop) : 0;
		bool same = kept == walkCount;
		for (int i = 0; same && i < kept; i++)
			same = !path[i].drop && fabsf(path[i].pos.x - walk[i].pos.x) < 0.1f &&
				fabsf(path[i].pos.y - walk[i].pos.y) < 0.1f;
		Check(same && !drop.used && !partial,
			"runtime drop: invalid drop preserves the safe walking route");

		const Point near = { 200, 300, 64 };
		built ? mesh.FindRoute(high, near, path, 32, 0.0f, AcceptSyntheticDrop,
			(void *)&low, &partial, &drop) : 0;
		Check(built && !drop.used, "runtime drop: a direct walk is never traded for a drop");
	}
	{ // Connected floor geometry must never produce a synthetic drop.
		Map m;
		m.Floor(-512, -256, 512, 256, 0);
		NavMesh mesh;
		const bool built = BuildDirect(m, mesh);
		const Point from = { -400, 0, 0 }, goal = { 400, 0, 0 };
		const float lowerZ = -64.0f;
		PathPoint path[32];
		bool partial = false;
		swnav::DropInfo drop;
		const int count = built ? mesh.FindRoute(from, goal, path, 32, 0.0f,
			AcceptSyntheticDrop, (void *)&lowerZ, &partial, &drop) : 0;
		Check(count >= 2 && !drop.used, "runtime drop: connected floor does not generate a drop");
		swnav::DropInfo walkOnly;
		const int walkOnlyCount = built ? mesh.FindRoute(from, goal, path, 32, 0.0f,
			0, 0, &partial, &walkOnly) : 0;
		Check(walkOnlyCount >= 2 && !partial && walkOnly.walkLength > 700.0f,
			"runtime route: walking length is measured when drop checks are disabled");
	}
	{ // A committed drop survives until the NPC is on the ground below.
		swdrop::State state = swdrop::State();
		state.active = true;
		state.takeoff = Point{ 20, 0, 64 };
		state.deadline = 10.0f;
		const Point high = { 100, 0, 64 }, air = { -10, 0, 40 }, floor = { -30, 0, 0 };
		const Point goal = state.goal, moved = { 500, 0, 0 };
		Check(swdrop::Update(state, high, true, 0.0f, goal, 1.0f) == swdrop::KEEP &&
			swdrop::Update(state, high, true, 0.0f, moved, 1.0f) == swdrop::CANCEL &&
			swdrop::Update(state, high, true, 0.0f, goal, 11.0f) == swdrop::CANCEL,
			"runtime drop: an approach is abandoned for a moved target or timeout");
		state.leaving = true;
		Check(swdrop::Update(state, high, true, 0.0f, moved, 1.0f) == swdrop::KEEP &&
			swdrop::Update(state, air, false, -200.0f, moved, 11.0f) == swdrop::KEEP &&
			swdrop::Update(state, floor, true, 0.0f, moved, 1.0f) == swdrop::LANDED,
			"runtime drop: no reset mid-air, then finishes on landing");
	}
}


static bool AcceptSyntheticJump(const Point &takeoff, const Point &landing,
	float horizontalSpeed, void *context)
{
	(void)context;
	return horizontalSpeed > 0.0f && fabsf(landing.z - takeoff.z) <= 48.0f;
}

static bool RejectSyntheticJump(const Point &takeoff, const Point &landing,
	float horizontalSpeed, void *context)
{
	(void)takeoff;
	(void)landing;
	(void)horizontalSpeed;
	(void)context;
	return false;
}

static int g_jumpLinkVisitCount = 0;
static void CountJumpLinkVisit(const Point &edgeA, const Point &edgeB, const Point &landing)
{
	(void)edgeA;
	(void)edgeB;
	(void)landing;
	g_jumpLinkVisitCount++;
}

static void RunRampElevationTests()
{
	Map m;
	m.RampX(-512, -256, 512, 256, 0, 120);
	NavMesh mesh;
	const bool built = BuildDirect(m, mesh);
	const Point start = { -400, 0, 13.125f };
	const Point goal = { 400, 0, 106.875f };
	PathPoint route[32];
	bool partial = false;
	const int count = built ? mesh.FindPath(start, goal, route, 32,
		0.0f, &partial) : 0;
	Check(built && count >= 2 && !partial,
		"direct BSP: a connected ramp remains pathfindable when the target is over 40 units higher");
}

static void RunCornerClearanceTests()
{
	Map m;
	m.Floor(-512, -256, 512, 256, 0);
	m.ClipBrush(-32, -96, 0, 32, 96, 128);
	NavMesh mesh;
	const bool built = BuildDirect(m, mesh);
	const Point start = { -200, 0, 0 }, goal = { 200, 0, 0 };
	PathPoint baseline[32], cleared[32];
	bool baselinePartial = false, clearedPartial = false;
	const int baselineCount = built ? mesh.FindPath(start, goal, baseline, 32,
		0.0f, &baselinePartial) : 0;
	const int clearedCount = built ? mesh.FindPath(start, goal, cleared, 32,
		16.0f, &clearedPartial) : 0;
	float nearestWall = FLT_MAX;
	for (int i = 1; i + 1 < clearedCount; i++)
	{
		const float dx = fmaxf(0.0f, fabsf(cleared[i].pos.x) - 32.0f);
		const float dy = fmaxf(0.0f, fabsf(cleared[i].pos.y) - 96.0f);
		const float distance = sqrtf(dx * dx + dy * dy);
		if (distance < nearestWall)
			nearestWall = distance;
	}
	Check(built && baselineCount > 2 && clearedCount > 2 && !baselinePartial &&
		!clearedPartial && nearestWall >= 24.0f,
		"corner clearance: intermediate turns keep hull clearance around a BSP obstacle");

	Map open;
	open.Floor(-512, -256, 512, 256, 0);
	NavMesh openMesh;
	const bool openBuilt = BuildDirect(open, openMesh);
	const int openCount = openBuilt ? openMesh.FindPath(start, goal,
		cleared, 32, 16.0f, &clearedPartial) : 0;
	Check(openBuilt && openCount == 2 && !clearedPartial &&
		fabsf(cleared[1].pos.x - goal.x) < 1.0f &&
		fabsf(cleared[1].pos.y - goal.y) < 1.0f,
		"corner clearance: open space keeps its direct route");

	Map ledge;
	ledge.Floor(-512, -128, 512, 128, 0);
	ledge.ClipBrush(-32, -64, 0, 32, 128, 128);
	NavMesh ledgeMesh;
	const bool ledgeBuilt = BuildDirect(ledge, ledgeMesh);
	const Point ledgeStart = { -200, 0, 0 }, ledgeGoal = { 200, 0, 0 };
	PathPoint ledgePath[32];
	bool ledgePartial = false;
	const int ledgeCount = ledgeBuilt ? ledgeMesh.FindPath(ledgeStart, ledgeGoal,
		ledgePath, 32, 16.0f, &ledgePartial) : 0;
	bool usedLedgeCorridor = false, stayedSupported = true;
	for (int point = 1; point + 1 < ledgeCount; point++)
	{
		if (fabsf(ledgePath[point].pos.x) <= 80.0f)
		{
			usedLedgeCorridor = true;
			stayedSupported = stayedSupported &&
				ledgePath[point].pos.y >= -130.0f &&
				ledgePath[point].pos.y <= -62.0f;
		}
	}
	Check(ledgeBuilt && ledgeCount > 2 && !ledgePartial &&
		usedLedgeCorridor && stayedSupported,
		"corner clearance: wall avoidance keeps the route on the supported ledge-side corridor");

	{ // Long, skewed convex n-gons must not rely on the vertex-average centre.
		Map irregular;
		const float outline[8][3] = {
			{ -512, -160, 0 }, { 448, -160, 0 },
			{ 512, -96, 0 }, { 512, 96, 0 },
			{ 384, 224, 0 }, { -448, 224, 0 },
			{ -512, 128, 0 }, { -512, -64, 0 }
		};
		irregular.Polygon(outline, 8, 0, 0, 1);
		irregular.ClipBrush(-48, -80, 0, 48, 80, 128);

		NavMesh irregularMesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspMaxPolygonVertices = 8;
		char error[128] = "";
		const std::vector<unsigned char> bsp = irregular.Bsp();
		const bool irregularBuilt = irregularMesh.Build(bsp.data(),
			static_cast<int>(bsp.size()), settings, error, sizeof(error));
		if (!irregularBuilt)
			printf("      build error: %s\n", error);

		swnav::PolygonDebugInfo polygonInfo;
		const Point polygonProbe = { -300, 160, 0 };
		const bool foundLargePolygon = irregularBuilt &&
			irregularMesh.VisitPolygonAtPoint(polygonProbe, polygonInfo, 0) &&
			polygonInfo.vertexCount >= 5;

		const Point obstacleCentre = { 0, 0, 0 };
		Point obstacleProjection;
		const bool obstacleCentreOnMesh = irregularBuilt &&
			irregularMesh.ProjectPoint(obstacleCentre, obstacleProjection, 1.0f, 4.0f);
		const Point irregularStart = { -320, 0, 0 };
		const Point irregularGoal = { 400, 0, 0 };
		PathPoint route[32];
		bool partial = false;
		const int count = irregularBuilt ? irregularMesh.FindPath(irregularStart,
			irregularGoal, route, 32, 16.0f, &partial) : 0;

		float minimumClearance = FLT_MAX;
		bool pointsRemainOnMesh = true;
		for (int segment = 1; segment < count; segment++)
		{
			const Point &a = route[segment - 1].pos;
			const Point &b = route[segment].pos;
			const float dx = b.x - a.x, dy = b.y - a.y;
			const int samples = static_cast<int>(ceilf(sqrtf(dx * dx + dy * dy) / 4.0f));
			for (int sample = 0; sample <= samples; sample++)
			{
				const float t = samples > 0 ? static_cast<float>(sample) / samples : 0.0f;
				const float x = a.x + dx * t, y = a.y + dy * t;
				const float outsideX = fmaxf(0.0f, fmaxf(-48.0f - x, x - 48.0f));
				const float outsideY = fmaxf(0.0f, fmaxf(-80.0f - y, y - 80.0f));
				const float distance = sqrtf(outsideX * outsideX + outsideY * outsideY);
				if (distance < minimumClearance)
					minimumClearance = distance;
			}
			Point projected;
			pointsRemainOnMesh = pointsRemainOnMesh &&
				irregularMesh.ProjectPoint(b, projected, 1.0f, 4.0f);
		}

		bool wentAroundObstacle = false;
		for (int point = 1; point + 1 < count; point++)
			wentAroundObstacle = wentAroundObstacle ||
				route[point].pos.y > 80.0f || route[point].pos.y < -80.0f;

		const bool irregularPass = irregularBuilt && foundLargePolygon && count > 2 && !partial &&
			wentAroundObstacle && pointsRemainOnMesh && !obstacleCentreOnMesh && minimumClearance >= 24.0f;
		if (!irregularPass)
		{
			printf("      irregular corner debug: built=%d largePoly=%d verts=%d count=%d partial=%d wentAround=%d onMesh=%d obstacleOpen=%d clearance=%.2f\n",
				irregularBuilt ? 1 : 0, foundLargePolygon ? 1 : 0,
				polygonInfo.vertexCount, count, partial ? 1 : 0,
				wentAroundObstacle ? 1 : 0, pointsRemainOnMesh ? 1 : 0,
				obstacleCentreOnMesh ? 1 : 0, minimumClearance);
			for (int point = 0; point < count; point++)
				printf("        route %d: %.1f %.1f %.1f\n", point,
					route[point].pos.x, route[point].pos.y, route[point].pos.z);
		}
		Check(irregularPass,
			"corner clearance: long skewed n-gons keep a supported, hull-clear route around an offset obstacle");
	}

	{ // A diagonal approach must clear the entire box corner, not only the waypoint.
		Map diagonal;
		diagonal.Floor(-512, -512, 512, 512, 0);
		diagonal.ClipBrush(-48, -80, 0, 48, 80, 128);
		NavMesh diagonalMesh;
		const bool diagonalBuilt = BuildDirect(diagonal, diagonalMesh);
		const Point diagonalStart = { -320, -240, 0 };
		const Point diagonalGoal = { 320, 240, 0 };
		PathPoint diagonalPath[32];
		bool diagonalPartial = false;
		const int diagonalCount = diagonalBuilt ? diagonalMesh.FindPath(
			diagonalStart, diagonalGoal, diagonalPath, 32, 16.0f,
			&diagonalPartial) : 0;

		float minimumSegmentClearance = FLT_MAX;
		bool stayedOnMesh = diagonalCount >= 2;
		for (int segment = 1; segment < diagonalCount; segment++)
		{
			const Point &a = diagonalPath[segment - 1].pos;
			const Point &b = diagonalPath[segment].pos;
			const float dx = b.x - a.x, dy = b.y - a.y;
			const int samples = static_cast<int>(ceilf(sqrtf(dx * dx + dy * dy) / 2.0f));
			for (int sample = 0; sample <= samples; sample++)
			{
				const float t = samples > 0 ? static_cast<float>(sample) / samples : 0.0f;
				const float x = a.x + dx * t, y = a.y + dy * t;
				const float outsideX = fmaxf(0.0f, fmaxf(-48.0f - x, x - 48.0f));
				const float outsideY = fmaxf(0.0f, fmaxf(-80.0f - y, y - 80.0f));
				const float distance = sqrtf(outsideX * outsideX + outsideY * outsideY);
				if (distance < minimumSegmentClearance)
					minimumSegmentClearance = distance;
			}
			Point projected;
			stayedOnMesh = stayedOnMesh &&
				diagonalMesh.ProjectPoint(b, projected, 1.0f, 4.0f);
		}
		bool wentAroundBox = false;
		for (int point = 1; point + 1 < diagonalCount; point++)
			wentAroundBox = wentAroundBox ||
				diagonalPath[point].pos.x > 48.0f ||
				diagonalPath[point].pos.x < -48.0f ||
				diagonalPath[point].pos.y > 80.0f ||
				diagonalPath[point].pos.y < -80.0f;
		if (!(diagonalBuilt && diagonalCount > 2 && !diagonalPartial &&
			wentAroundBox && stayedOnMesh && minimumSegmentClearance >= 24.0f))
		{
			printf("      diagonal corner debug: built=%d count=%d partial=%d around=%d onMesh=%d clearance=%.2f\\n",
				diagonalBuilt ? 1 : 0, diagonalCount, diagonalPartial ? 1 : 0,
				wentAroundBox ? 1 : 0, stayedOnMesh ? 1 : 0, minimumSegmentClearance);
			for (int point = 0; point < diagonalCount; point++)
				printf("        diagonal %d: %.1f %.1f %.1f\\n", point,
					diagonalPath[point].pos.x, diagonalPath[point].pos.y,
					diagonalPath[point].pos.z);
		}
		Check(diagonalBuilt && diagonalCount > 2 && !diagonalPartial &&
			wentAroundBox && stayedOnMesh && minimumSegmentClearance >= 24.0f,
			"corner clearance: diagonal box approach keeps the complete route outside the hull-expanded corner");
	}

}


static void RunDirectEdgeStitchTests()
{
	// A straight shared boundary on one BSP face meets two slightly skewed
	// edges on its neighbour. The upper edge lands in a different quantized
	// direction bucket and on the opposite canonical side of the vertical axis.
	// The small offset is inside bspEdgeTolerance, so this is a valid seam.
	for (int variant = 0; variant < 4; variant++)
	{
		const float topDrift = 0.04f + variant * 0.02f;
		const float middleDrift = topDrift * 0.25f;
		Map m;
		const float left[4][3] = {
			{ -512.0f, -128.0f, 0.0f }, { 0.0f, -128.0f, 0.0f },
			{ 0.0f, 128.0f, 0.0f }, { -512.0f, 128.0f, 0.0f }
		};
		const float right[5][3] = {
			{ 0.0f, -128.0f, 0.0f }, { 512.0f, -128.0f, 0.0f },
			{ 512.0f, 128.0f, 0.0f }, { topDrift, 128.0f, 0.0f },
			{ middleDrift, 0.0f, 0.0f }
		};
		m.Polygon(left, 4, 0.0f, 0.0f, 1.0f);
		m.Polygon(right, 5, 0.0f, 0.0f, 1.0f);

		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspEdgeTolerance = 0.125f;
		settings.bspMergePasses = 0;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		PathPoint route[32];
		bool partial = true;
		const Point start = { -400.0f, 0.0f, 0.0f };
		const Point goal = { 400.0f, 0.0f, 0.0f };
		const int count = built ? mesh.FindPath(start, goal, route, 32,
			0.0f, &partial) : 0;
		if (!built)
			printf("      edge-stitch build error: %s\\n", error);
		char label[128];
		snprintf(label, sizeof(label),
			"direct BSP edge stitching: near-vertical T-junction completes (variant %d)",
			variant);
		Check(built && count >= 2 && !partial, label);
	}
}

static void RunStepMovementTests()
{
	swstep::Hit ramp;
	ramp.fraction = 0.5f;
	ramp.startSolid = false;
	ramp.brush = true;
	ramp.normalZ = 0.694f; // A 46-degree ramp at the configured walkable-slope limit.
	ramp.end[0] = ramp.end[1] = ramp.end[2] = 0.0f;
	Check(!swstep::IsStepObstacle(ramp),
		"step movement: a walkable 46-degree ramp is not treated as a vertical riser");

	swstep::Hit wall = ramp;
	wall.normalZ = 0.0f;
	Check(swstep::IsStepObstacle(wall),
		"step movement: a vertical BSP face remains eligible for StepUp");

	Check(swstep::CanFollowSurfaceStep(0.0f, 16.0f, 20.0f, 32.0f) &&
		swstep::CanFollowSurfaceStep(160.0f, 176.0f, 20.0f, 32.0f),
		"direct movement: successive supported ramp rises are evaluated locally");
	Check(!swstep::CanFollowSurfaceStep(0.0f, 24.0f, 20.0f, 32.0f) &&
		!swstep::CanFollowSurfaceStep(80.0f, 40.0f, 20.0f, 32.0f),
		"direct movement: a single over-height rise or drop is rejected");
}

static void RunJumpNeighborhoodTests()
{
	struct ChainNeighbors
	{
		void operator()(int node, std::vector<int> &neighbors) const
		{
			if (node > 0)
				neighbors.push_back(node - 1);
			if (node < 4)
				neighbors.push_back(node + 1);
		}
	};

	std::vector<int> nearby;
	swnav::jump_detail::CollectConnectionNeighborhood(0, 3, ChainNeighbors(), nearby);
	Check(std::find(nearby.begin(), nearby.end(), 3) != nearby.end() &&
		std::find(nearby.begin(), nearby.end(), 4) == nearby.end(),
		"jump overlay: polygons within three ordinary connections are neighbours, the fourth is not");
	Check(swnav::jump_detail::IsHumanJumpReachable(0.0f, 160.0f, 270.0f, 800.0f, 250.0f) &&
		!swnav::jump_detail::IsHumanJumpReachable(0.0f, 200.0f, 270.0f, 800.0f, 250.0f) &&
		swnav::jump_detail::IsHumanJumpReachable(-40.0f, 120.0f, 270.0f, 800.0f, 250.0f) &&
		!swnav::jump_detail::IsHumanJumpReachable(40.0f, 120.0f, 270.0f, 800.0f, 250.0f) &&
		!swnav::jump_detail::IsHumanJumpReachable(50.0f, 32.0f, 270.0f, 800.0f, 320.0f),
		"jump overlay: links respect human speed, jump height and ability to escape");
}

static void RunJumpTests()
{
	{ // A single polygon can expose multiple independent boundary jumps.
		Map m;
		m.Floor(-128, -128, 128, 128, 0);
		m.Floor(192, -64, 320, 64, 0);
		m.Floor(-320, -64, -192, 64, 0);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspMaxPolygonVertices = 8;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		swnav::PolygonDebugInfo info;
		g_jumpLinkVisitCount = 0;
		const Point centre = { 0, 0, 0 };
		const bool selected = built && mesh.VisitPolygonAtPointDetailed(centre,
			info, 0, 0, CountJumpLinkVisit);
		Check(selected && g_jumpLinkVisitCount >= 2,
			"jump overlay: one polygon retains independent jumps on multiple boundary edges");
	}

	{ // Crouch overlay regions must never become jump takeoff or landing areas.
		Map m;
		m.Floor(-256, -128, -64, 128, 0);
		m.Floor(64, -128, 256, 128, 0);
		m.Ceiling(-256, -128, -40, 128, 48);
		NavMesh mesh;
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		settings.bspCrouchEnabled = 1;
		settings.bspMaxPolygonVertices = 8;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		const Point crouchTakeoff = { -82, 0, 0 };
		const Point mins = { -98, -16, -2 };
		const Point maxs = { -66, 16, 2 };
		Check(built && mesh.CrouchRegionCount() > 0 &&
			mesh.IsCrouchAt(crouchTakeoff) &&
			mesh.IsCrouchOverlappingBounds(mins, maxs) &&
			mesh.JumpLinkCount() == 0,
			"jump overlay: crouch-only platform footprints reject jump links in either direction");
	}

	{
		Map m;
		m.Floor(-256, -128, -64, 128, 0);
		m.Floor(64, -128, 256, 128, 0);
		NavMesh mesh;
		const bool built = BuildDirect(m, mesh);
		const int polygons = built ? mesh.PolyCount() : 0;
		const int generatedLinks = built ? mesh.JumpLinkCount() : 0;
		const int safeLinks = built ? mesh.FilterJumpLinks(270.0f, 800.0f,
			AcceptSyntheticJump, 0) : 0;
		const Point start = { -180, 0, 0 }, goal = { 180, 0, 0 };
		PathPoint ordinary[32], route[32];
		bool walkPartial = false, partial = false;
		const int walkCount = built ? mesh.FindPath(start, goal, ordinary, 32,
			0.0f, &walkPartial) : 0;
		swnav::JumpInfo jump = swnav::JumpInfo();
		swnav::JumpSearchDiagnostics routeDiagnostics;
		const int count = built ? mesh.FindJumpRoute(start, goal, route, 32,
			0.0f, 260.0f, 270.0f, 800.0f, -1.0f,
			&partial, &jump, &routeDiagnostics) : 0;
		int jumpIndex = -1;
		for (int i = 0; i < count; i++)
			if (route[i].jump) jumpIndex = i;

		Check(built && generatedLinks >= 2 && safeLinks == generatedLinks,
			"jump overlay: multiple boundary edges generate separate statically-safe jump links");
		Check(built && walkCount >= 2 && walkPartial,
			"jump overlay: base Detour path remains disconnected across the gap");
		Check(jump.used && count >= 3 && !partial && jumpIndex > 0 &&
			fabsf(jump.takeoff.z - jump.landing.z) <= 5.0f &&
			fabsf(jump.edgeA.x - jump.edgeB.x) < 0.1f,
			"jump route: valid equal-height gap creates a landing waypoint");
		Check(jump.used && jump.horizontalSpeed * 1.05f <= 260.0f,
			"jump route: per-NPC speed is sufficient with a safety margin");
		Check(routeDiagnostics.totalLinks >= safeLinks && routeDiagnostics.accepted == 1,
			"jump diagnostics: selected route reports available links and acceptance");

		swnav::JumpInfo noShortcut;
		const int noShortcutCount = built ? mesh.FindJumpRoute(start, goal, route, 32,
			0.0f, 320.0f, 270.0f, 800.0f, 300.0f, &partial, &noShortcut) : 0;
		Check(noShortcutCount == 0 && !noShortcut.used,
			"jump route: a shorter safe walking route is never traded for a jump");

		swnav::JumpInfo tooSlow = swnav::JumpInfo();
		swnav::JumpSearchDiagnostics slowDiagnostics;
		const int slowCount = built ? mesh.FindJumpRoute(start, goal, route, 32,
			0.0f, jump.horizontalSpeed, 270.0f, 800.0f, -1.0f, &partial, &tooSlow,
			&slowDiagnostics) : 0;
		Check(slowCount == 0 && !tooSlow.used && slowDiagnostics.speedRejected > 0,
			"jump diagnostics: an insufficient NPC speed is reported as rejected");

		// A 96-unit opening remains reachable at 220 speed with the current
		// vertical impulse, gravity and takeoff/landing insets.
		Map m220;
		m220.Floor(-256, -128, -48, 128, 0);
		m220.Floor(48, -128, 256, 128, 0);
		NavMesh mesh220;
		const bool built220 = BuildDirect(m220, mesh220);
		if (built220)
			mesh220.FilterJumpLinks(270.0f, 800.0f, AcceptSyntheticJump, 0);
		const Point start220 = { -180, 0, 0 }, goal220 = { 180, 0, 0 };
		swnav::JumpInfo jump220 = swnav::JumpInfo();
		swnav::JumpSearchDiagnostics diagnostics220;
		const int count220 = built220 ? mesh220.FindJumpRoute(start220, goal220, route, 32,
			0.0f, 220.0f, 270.0f, 800.0f, -1.0f, &partial, &jump220,
			&diagnostics220) : 0;
		Check(count220 >= 3 && jump220.used &&
			jump220.horizontalSpeed * 1.05f <= 220.0f,
			"jump route: a reachable gap is planned at the zombie's 220 speed");

		NavMesh rejectedMesh;
		const bool rejectedBuilt = BuildDirect(m, rejectedMesh);
		const int rejectedLinks = rejectedBuilt ? rejectedMesh.FilterJumpLinks(270.0f, 800.0f,
			RejectSyntheticJump, 0) : -1;
		swnav::JumpInfo rejected = swnav::JumpInfo();
		swnav::JumpSearchDiagnostics noLinkDiagnostics;
		const int rejectedCount = rejectedBuilt ? rejectedMesh.FindJumpRoute(start, goal, route, 32,
			0.0f, 320.0f, 270.0f, 800.0f, -1.0f, &partial, &rejected,
			&noLinkDiagnostics) : 0;
		Check(rejectedBuilt && rejectedLinks == 0 && rejectedCount == 0 && !rejected.used &&
			noLinkDiagnostics.totalLinks == 0,
			"jump diagnostics: a route with no surviving links reports no links");

		PathPoint after[32];
		bool afterPartial = false;
		const int afterCount = built ? mesh.FindPath(start, goal, after, 32,
			0.0f, &afterPartial) : 0;
		bool unchanged = afterCount == walkCount && afterPartial == walkPartial &&
			mesh.PolyCount() == polygons;
		for (int i = 0; unchanged && i < afterCount; i++)
			unchanged = fabsf(after[i].pos.x - ordinary[i].pos.x) < 0.01f &&
				fabsf(after[i].pos.y - ordinary[i].pos.y) < 0.01f &&
				fabsf(after[i].pos.z - ordinary[i].pos.z) < 0.01f;
		Check(unchanged,
			"jump overlay: path topology and polygon count are unchanged");
	}

	{ // A five-unit height difference is within the accepted tolerance.
		Map m;
		m.Floor(-256, -128, -64, 128, 0);
		m.Floor(64, -128, 256, 128, 5);
		NavMesh mesh;
		const bool built = BuildDirect(m, mesh);
		if (built)
			mesh.FilterJumpLinks(270.0f, 800.0f, AcceptSyntheticJump, 0);
		const Point start = { -180, 0, 0 }, goal = { 180, 0, 5 };
		PathPoint route[32];
		bool partial = false;
		swnav::JumpInfo jump;
		const int count = built ? mesh.FindJumpRoute(start, goal, route, 32,
			0.0f, 280.0f, 270.0f, 800.0f, -1.0f, &partial, &jump) : 0;
		Check(built && jump.used && count >= 3 &&
			fabsf(jump.takeoff.z - jump.landing.z) <= 5.0f,
			"jump overlay: a landing five units higher is accepted");
	}

	{ // Small rises are accepted when the ballistic trajectory allows them.
		Map m;
		m.Floor(-256, -128, -64, 128, 0);
		m.Floor(64, -128, 256, 128, 6);
		NavMesh mesh;
		const bool built = BuildDirect(m, mesh);
		if (built)
			mesh.FilterJumpLinks(270.0f, 800.0f, AcceptSyntheticJump, 0);
		const Point start = { -180, 0, 0 }, goal = { 180, 0, 6 };
		PathPoint route[32];
		bool partial = false;
		swnav::JumpInfo jump;
		const int count = built ? mesh.FindJumpRoute(start, goal, route, 32,
			0.0f, 320.0f, 270.0f, 800.0f, -1.0f, &partial, &jump) : 0;
		Check(built && mesh.JumpLinkCount() > 0 && count >= 3 && jump.used,
			"jump overlay: a six-unit rise is accepted by the jump trajectory");
	}

	{ // Connected floors do not create jump overlays.
		Map m;
		m.Floor(-256, -128, 256, 128, 0);
		NavMesh mesh;
		const bool built = BuildDirect(m, mesh);
		Check(built && mesh.JumpLinkCount() == 0,
			"jump overlay: continuous floor has no jump edges");
	}

	{ // A committed pre-launch jump survives target movement during approach.
		swjump::State state = swjump::State();
		state.active = true;
		state.takeoff = Point{ 0, 0, 0 };
		state.landing = Point{ 160, 0, 0 };
		state.goal = Point{ 200, 0, 0 };
		state.deadline = 10.0f;
		const Point approachingTakeoff = { 24, 0, 0 };
		const Point movedGoal = { 900, 0, 0 };
		Check(swjump::Update(state, approachingTakeoff, true, 0.0f,
			movedGoal, 1.0f) == swjump::KEEP,
			"jump state: target movement does not cancel a committed pre-launch approach");
		float horizontalSpeed = 0.0f, flightTime = 0.0f;
		const Point actualTakeoff = { -16, 0, 0 };
		Check(swjump::CalculateHorizontalSpeed(actualTakeoff, state.landing,
			270.0f, 800.0f, 320.0f, horizontalSpeed, flightTime) &&
			horizontalSpeed > 0.0f && flightTime > 0.0f,
			"jump state: launch speed is recomputed from the actual takeoff position");
	}
	{ // The jump state is not cancelled by target changes during flight.
		swjump::State state = swjump::State();
		state.active = true;
		state.launched = true;
		state.launchTime = 0.0f;
		state.takeoff = Point{ 0, 0, 0 };
		state.landing = Point{ 160, 0, 0 };
		state.goal = Point{ 200, 0, 0 };
		state.deadline = 30.0f;
		const Point airborne = { 80, 0, 60 };
		const Point landed = { 160, 0, 0 };
		const Point movedGoal = { 900, 0, 0 };
		Check(swjump::Update(state, airborne, false, -100.0f,
			movedGoal, 10.0f) == swjump::KEEP &&
			swjump::Update(state, Point{ 220, 0, 0 }, true, 0.0f,
				movedGoal, 10.0f) == swjump::LANDED,
			"jump state: touchdown at the actual position ends the committed jump");
	}
	{ // Two gaps are traversed as successive single-jump plans.
		Map m;
		m.Floor(-256, -128, -64, 128, 0);
		m.Floor(0, -128, 128, 128, 0);
		m.Floor(192, -128, 384, 128, 0);
		NavMesh mesh;
		const bool built = BuildDirect(m, mesh);
		if (built)
			mesh.FilterJumpLinks(270.0f, 800.0f, AcceptSyntheticJump, 0);
		const Point start = { -180, 0, 0 }, goal = { 300, 0, 0 };
		PathPoint firstRoute[32], secondRoute[32];
		bool firstPartial = false, secondPartial = false;
		swnav::JumpInfo firstJump = swnav::JumpInfo();
		swnav::JumpInfo secondJump = swnav::JumpInfo();
		const int firstCount = built ? mesh.FindJumpRoute(start, goal, firstRoute, 32,
			0.0f, 320.0f, 270.0f, 800.0f, -1.0f,
			&firstPartial, &firstJump) : 0;
		const int secondCount = built ? mesh.FindJumpRoute(firstJump.landing, goal,
			secondRoute, 32, 0.0f, 320.0f, 270.0f, 800.0f, -1.0f,
			&secondPartial, &secondJump) : 0;
		Check(built && firstJump.used && firstCount >= 3 && firstPartial,
			"jump route: first gap accepts a partial continuation to the next platform");
		Check(secondJump.used && secondCount >= 3,
			"jump route: replanning after landing finds the next gap");
	}

}

static int s_redEdges;
static float s_redZ, s_redMinX, s_redMaxX;
static void CountRedEdge(const Point &a, const Point &b)
{
	s_redEdges++;
	s_redZ = a.z;
	s_redMinX = fminf(s_redMinX, fminf(a.x, b.x));
	s_redMaxX = fmaxf(s_redMaxX, fmaxf(a.x, b.x));
}

static void ReadRedEdges(const NavMesh &mesh)
{
	s_redEdges = 0;
	s_redZ = -9999.0f;
	s_redMinX = 9999.0f;
	s_redMaxX = -9999.0f;
	const Point centre = { 0, 0, 0 };
	mesh.VisitDeepWaterNear(centre, 4096.0f, 4096, CountRedEdge);
}

static bool HasMeshAt(const NavMesh &mesh, float x, float y, float z)
{
	const Point at = { x, y, z };
	Point out;
	return mesh.ProjectPoint(at, out, 2.0f, 16.0f);
}

static void RunWaterTests()
{
	for (int mode = 1; mode <= 2; mode++)
		for (int entity = 0; entity < 2; entity++)
		{
			// Dry floor, a shallow strip 24 units deep, then a pool 128 deep.
			Map m;
			m.Floor(-512, -256, -128, 256, 0);
			m.Floor(-128, -256, 128, 256, -24);
			m.Floor(128, -256, 512, 256, -128);
			m.Water(-128, -256, -24, 128, 256, 0);
			m.Water(128, -256, -128, 512, 256, 0);
			m.waterEntity = entity != 0;
			swnav::BuildSettings settings;
			settings.generatorMode = mode;
			NavMesh mesh;
			char error[128] = "";
			const std::vector<unsigned char> bsp = m.Bsp();
			const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
				settings, error, sizeof(error));
			const char *kind = mode == 2 ? (entity ? "direct func_water" : "direct") :
				(entity ? "Recast func_water" : "Recast");
			char name[128];
			sprintf(name, "%s water: shallow floor stays walkable", kind);
			Check(built && HasMeshAt(mesh, -300, 0, 0) && HasMeshAt(mesh, 0, 0, -24), name);
			sprintf(name, "%s water: no mesh on the floor of a deep pool", kind);
			Check(built && !HasMeshAt(mesh, 200, 0, -128) && !HasMeshAt(mesh, 320, 100, -128) &&
				!HasMeshAt(mesh, 450, -200, -128), name);
			if (built)
				ReadRedEdges(mesh);
			sprintf(name, "%s water: red outline on the deep surface only", kind);
			Check(built && s_redEdges >= 4 && fabsf(s_redZ) < 0.5f &&
				s_redMinX > 110.0f && s_redMaxX > 480.0f, name);
			if (mode == 2 && !entity)
			{
				const char *path = "water_test.navmesh";
				NavMesh loaded;
				const bool saved = built && mesh.Save(path, settings) && loaded.Load(path, settings);
				const int edges = mesh.DeepWaterEdgeCount();
				Check(saved && edges > 0 && loaded.DeepWaterEdgeCount() == edges,
					"water: outlines survive saving and loading");
				remove(path);
			}
		}
	{ // A sloping bed is cut where the depth passes the limit.
		Map m;
		const float bed[4][3] = { { -256, -256, 0 }, { -256, 256, 0 },
			{ 256, 256, -128 }, { 256, -256, -128 } };
		m.Polygon(bed, 4, 0.2425f, 0.0f, 0.9701f);
		m.Water(-256, -256, -128, 256, 256, 0);
		swnav::BuildSettings settings;
		settings.generatorMode = 2;
		NavMesh mesh;
		char error[128] = "";
		const std::vector<unsigned char> bsp = m.Bsp();
		const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Check(built && HasMeshAt(mesh, -200, 0, -14) && HasMeshAt(mesh, -130, 0, -31.5f) &&
			!HasMeshAt(mesh, -90, 0, -41.5f) && !HasMeshAt(mesh, 100, 0, -89),
			"water: sloping bed is walkable only down to waist depth");
	}
}

static void RunPushTests()
{
	using namespace swpush;
	const Box landing = { 0, 0, 16, 16 };
	// Floor everywhere except a gap beyond x = 40.
	struct Floor
	{
		float edge;
		bool operator()(float x, float y) const { (void)y; return x <= edge; }
	} floor = { 40.0f };

	const auto options = [&](const Box &body, const Floor &ground)
	{
		std::vector<Spot> all, safe;
		Candidates(body, landing, 9.0f, 8.0f, 64.0f, 32, all);
		const Spot from = { body.x, body.y };
		for (size_t i = 0; i < all.size(); i++)
			if (SupportedPath(from, all[i], body.halfX, body.halfY, ground))
				safe.push_back(all[i]);
		return safe;
	};

	// Three players on the landing, two of them on the gap side.
	std::vector<Box> bodies;
	const Box a = { 12, 0, 16, 16 }, b = { 10, 20, 16, 16 }, c = { -12, -4, 16, 16 };
	bodies.push_back(a);
	bodies.push_back(b);
	bodies.push_back(c);
	std::vector<std::vector<Spot> > safe;
	for (size_t i = 0; i < bodies.size(); i++)
		safe.push_back(options(bodies[i], floor));
	std::vector<Spot> chosen;
	bool ok = Assign(bodies, safe, chosen);
	for (size_t i = 0; ok && i < bodies.size(); i++)
	{
		const Box here = { chosen[i].x, chosen[i].y, 16, 16 };
		ok = chosen[i].x + 12.0f <= floor.edge && !Overlaps(here, landing, 0.0f);
		for (size_t j = 0; ok && j < i; j++)
		{
			const Box there = { chosen[j].x, chosen[j].y, 16, 16 };
			ok = !Overlaps(here, there, 0.0f);
		}
	}
	Check(ok, "push: a crowd beside a gap gets separate spots on the floor");

	// A ledge barely wider than the landing has nowhere to put anyone.
	struct Ledge
	{
		bool operator()(float x, float y) const { return fabsf(x) <= 28.0f && fabsf(y) <= 28.0f; }
	};
	std::vector<Spot> all;
	Candidates(a, landing, 9.0f, 8.0f, 64.0f, 32, all);
	const Spot from = { a.x, a.y };
	bool none = !all.empty();
	for (size_t i = 0; i < all.size(); i++)
		none = none && !SupportedPath(from, all[i], 16, 16, Ledge());
	Check(none, "push: no spot on a ledge surrounded by gaps");

	const std::vector<Spot> one(1, chosen.empty() ? from : chosen[0]);
	const std::vector<std::vector<Spot> > same(2, one);
	std::vector<Spot> twice;
	Check(!Assign(std::vector<Box>(2, a), same, twice),
		"push: two players are never given the same spot");

	// Driving a player with the steering velocity, 10 ms per command.
	Spot at = { 0, 0 };
	const Spot to = { -50, 30 };
	float vx = 0, vy = 0, furthest = 0;
	bool done = false;
	for (int tick = 0; tick < 80 && !done; tick++)
	{
		done = Steer(at, to, 280.0f, vx, vy);
		at.x += vx * 0.01f;
		at.y += vy * 0.01f;
		furthest = fminf(furthest, at.x);
	}
	Check(done && fabsf(at.x - to.x) < 4.0f && fabsf(at.y - to.y) < 4.0f &&
		furthest > to.x - 4.0f && vx == 0.0f && vy == 0.0f,
		"push: a pushed player moves to the spot and stops there");
}

static bool AcceptArc(const Point &, const Point &, float, void *) { return true; }
static void RunKeepOutTests()
{
	using namespace swpush;
	const Box area = { 0, 0, 24, 24 };
	// A player holding forward into the area, then pushed out of it.
	float x = -90.0f;
	const float y = 0.0f;
	bool entered = false;
	for (int tick = 0; tick < 100; tick++)
	{
		const Box body = { x, y, 16, 16 };
		float vx = 250.0f, vy = 0.0f;
		Block(area, body, vx, vy);
		x += (vx + 12.0f) * 0.01f; // Their own input adds a little back.
		entered = entered || x > -24.0f;
	}
	Check(!entered, "keep out: running at a landing does not get onto it");

	float vx = 200.0f, vy = 200.0f;
	const Box beside = { -44, -10, 16, 16 };
	Check(Block(area, beside, vx, vy) && vx == 0.0f && vy == 200.0f,
		"keep out: movement along the side is kept");

	const Spot west = { -70, 0 };
	const Box stillWest = { -20, 0, 16, 16 }, crossed = { 20, 0, 16, 16 };
	Check(SpotStillGood(area, stillWest, west) && !SpotStillGood(area, crossed, west),
		"keep out: a player who crossed over gets a new spot");
}

static void RunDirectChaseTests()
{
	Check(swfollow::DirectChaseAllowed(true, true, true, 1024.0f, 1024.0f, 20.0f, 20.0f),
		"direct chase: visible grounded target within range and one step up is allowed");
	Check(!swfollow::DirectChaseAllowed(true, true, true, 1024.1f, 1024.0f, 0.0f, 20.0f),
		"direct chase: targets beyond the configured range are rejected");
	Check(!swfollow::DirectChaseAllowed(false, true, true, 100.0f, 1024.0f, 0.0f, 20.0f),
		"direct chase: targets outside direct line of sight are rejected");
	Check(!swfollow::DirectChaseAllowed(true, true, true, 100.0f, 1024.0f, 20.6f, 20.0f),
		"direct chase: targets more than one step above or below are rejected");
	Check(!swfollow::DirectChaseAllowed(true, false, true, 100.0f, 1024.0f, 0.0f, 20.0f),
		"direct chase: an airborne NPC uses navigation instead");
	Check(!swfollow::DirectChaseAllowed(true, true, false, 100.0f, 1024.0f, 0.0f, 20.0f),
		"direct chase: an airborne target uses navigation instead");
	Check(!swfollow::DirectChaseAllowed(true, true, true, 100.0f, 0.0f, 0.0f, 20.0f),
		"direct chase: a zero distance limit disables the shortcut");
}

static void RunStackedFloorTests()
{
	// Both levels have an obstacle with the same XY outline. They are less than
	// ClearWalls' old 40-unit grouping height apart, but remain separate floors.
	Map m;
	m.Floor(-512, -256, 512, 256, 0.0f);
	m.Floor(-512, -256, 512, 256, 32.0f);
	m.ClipBrush(-32, -96, 0.0f, 32, 96, 0.0f);
	m.ClipBrush(-32, -96, 32.0f, 32, 96, 32.0f);
	NavMesh mesh;
	const bool built = BuildDirect(m, mesh);
	PathPoint route[32];
	bool partial = false;
	const Point upperStart = { -200, 0, 32.0f };
	const Point upperGoal = { 200, 0, 32.0f };
	const int upperCount = built ? mesh.FindPath(upperStart, upperGoal,
		route, 32, 16.0f, &partial) : 0;
	bool staysUpper = upperCount >= 3 && !partial;
	for (int point = 0; point < upperCount; point++)
		staysUpper = staysUpper && fabsf(route[point].pos.z - 32.0f) <= 8.0f;
	if (!staysUpper)
	{
		printf("      stacked upper diagnostic: built=%d count=%d partial=%d", built ? 1 : 0, upperCount, partial ? 1 : 0);
		for (int point = 0; point < upperCount; point++)
			printf(" (%.1f,%.1f,%.1f)", route[point].pos.x, route[point].pos.y, route[point].pos.z);
		printf("\\n");
	}
	Check(built && staysUpper,
		"stacked floors: wall-clearance routing never drops an upper-floor path to the lower floor");

	const Point lowerStart = { -200, 0, 0.0f };
	const Point lowerGoal = { 200, 0, 0.0f };
	partial = false;
	const int lowerCount = built ? mesh.FindPath(lowerStart, lowerGoal,
		route, 32, 16.0f, &partial) : 0;
	bool staysLower = lowerCount >= 3 && !partial;
	for (int point = 0; point < lowerCount; point++)
		staysLower = staysLower && fabsf(route[point].pos.z) <= 8.0f;
	Check(built && staysLower,
		"stacked floors: wall-clearance routing keeps the lower path on its own floor");

	partial = false;
	const Point ambiguousStart = { -200, 0, 16.0f };
	Check(built && mesh.FindPath(ambiguousStart, upperGoal, route, 32,
		16.0f, &partial) == 0,
		"stacked floors: reject a start point equidistant from two storeys");
	partial = false;
	Check(built && mesh.FindPath(upperStart, Point{ 200, 0, 16.0f }, route, 32,
		16.0f, &partial) == 0,
		"stacked floors: reject a goal point equidistant from two storeys");
}

struct Box { float x0, y0, x1, y1; };

static bool HullSweep(const std::vector<Box> &boxes, float ax, float ay, float bx, float by)
{
	for (size_t i = 0; i < boxes.size(); i++)
	{
		const float low[2] = { boxes[i].x0 - 15.9f, boxes[i].y0 - 15.9f };
		const float high[2] = { boxes[i].x1 + 15.9f, boxes[i].y1 + 15.9f };
		const float from[2] = { ax, ay }, delta[2] = { bx - ax, by - ay };
		float enter = 0.0f, leave = 1.0f;
		for (int axis = 0; axis < 2; axis++)
		{
			if (fabsf(delta[axis]) < 0.0001f)
			{
				if (from[axis] <= low[axis] || from[axis] >= high[axis])
					leave = -1.0f;
				continue;
			}
			const float t0 = (low[axis] - from[axis]) / delta[axis];
			const float t1 = (high[axis] - from[axis]) / delta[axis];
			enter = fmaxf(enter, fminf(t0, t1));
			leave = fminf(leave, fmaxf(t0, t1));
		}
		if (enter < leave)
			return false;
	}
	return true;
}

// Returns the number of physics frames the hull was blocked, or -1 if it never
// arrived. 'careful' false is the behaviour before follow_move.h.
static int Walk(const NavMesh &mesh, const std::vector<Box> &boxes, Point position,
	Point goal, float think, bool careful, float goalSpeedY = 0.0f)
{
	const float maxSpeed = 220.0f, margin = careful ? 16.0f : 0.0f, frame = 0.01f;
	const auto sweep = [&](float ax, float ay, float bx, float by)
	{ return HullSweep(boxes, ax, ay, bx, by); };
	PathPoint path[32];
	int count = 0, index = 1, contacts = 0;
	float velocityX = 0.0f, velocityY = 0.0f, nextThink = 0.0f, nextPath = 0.0f, nextDirect = 0.0f;
	bool direct = false;
	for (float time = 0.0f; time < 12.0f; time += frame)
	{
		if (time < 2.0f)
			goal.y += goalSpeedY * frame; // A target strafing behind a corner.
		if (hypotf(goal.x - position.x, goal.y - position.y) < 12.0f)
			return contacts;
		if (time >= nextThink)
		{
			nextThink = time + think;
			if (time >= nextDirect)
			{
				nextDirect = time + 0.3f;
				direct = sweep(position.x, position.y, goal.x, goal.y) &&
					swfollow::SidesClear(position.x, position.y, goal.x, goal.y, margin, sweep);
			}
			Point target = goal;
			float speed = maxSpeed;
			if (direct)
				count = 0;
			else
			{
				if (!count || time >= nextPath)
				{
					bool partial = false;
					count = mesh.FindPath(position, goal, path, 32, 16.0f, &partial);
					index = 1;
					nextPath = time + 1.0f;
				}
				if (count < 2)
					return -1;
				while (index < count - 1)
				{
					const Point &p = path[index - 1].pos, &q = path[index].pos, &n = path[index + 1].pos;
					if (careful ? !swfollow::WaypointReached(position.x, position.y,
						p.x, p.y, q.x, q.y, n.x, n.y, sweep) :
						hypotf(position.x - q.x, position.y - q.y) >= 10.0f)
						break;
					index++;
				}
				target = path[index].pos;
				if (careful && index < count - 1 && swfollow::IsTurn(path[index - 1].pos.x,
					path[index - 1].pos.y, target.x, target.y, path[index + 1].pos.x, path[index + 1].pos.y))
					speed = swfollow::TurnSpeed(hypotf(target.x - position.x, target.y - position.y),
						think, maxSpeed);
			}
			const float length = hypotf(target.x - position.x, target.y - position.y);
			velocityX = length > 0.01f ? (target.x - position.x) / length * speed : 0.0f;
			velocityY = length > 0.01f ? (target.y - position.y) / length * speed : 0.0f;
		}
		velocityX *= 1.0f - 4.0f * frame; // sv_friction 4
		velocityY *= 1.0f - 4.0f * frame;
		const float x = position.x + velocityX * frame, y = position.y + velocityY * frame;
		if (sweep(position.x, position.y, x, y))
		{
			position.x = x;
			position.y = y;
			continue;
		}
		contacts++;
		if (sweep(position.x, position.y, x, position.y))
			position.x = x;
		else if (sweep(position.x, position.y, position.x, y))
			position.y = y;
	}
	return -1;
}


static void RunFollowTests()
{
	struct Scene { const char *name; std::vector<Box> boxes; Point a, b; };
	Scene scenes[4];
	// A block whose corner the straight line to the target only just misses.
	scenes[0].name = "a line grazing a corner";
	scenes[0].boxes.push_back(Box{ -32, -96, 32, 96 });
	scenes[0].a = Point{ -200, 60, 0 };
	scenes[0].b = Point{ 200, 165, 0 };
	scenes[1].name = "a route around a block";
	scenes[1].boxes.push_back(Box{ -32, -96, 32, 96 });
	scenes[1].a = Point{ -200, 20, 0 };
	scenes[1].b = Point{ 200, 10, 0 };
	// An L shaped corridor 80 wide turning round an inside corner.
	scenes[2].name = "a tight L corridor";
	scenes[2].boxes.push_back(Box{ -320, 40, 40, 320 });
	scenes[2].boxes.push_back(Box{ -320, -320, 120, -40 });
	scenes[2].boxes.push_back(Box{ 120, -320, 320, 320 });
	scenes[2].a = Point{ -200, 0, 0 };
	scenes[2].b = Point{ 80, 200, 0 };

	// The same turn in a corridor only 44 wide, so the route must run close.
	scenes[3].name = "a 44 unit L corridor";
	scenes[3].boxes.push_back(Box{ -320, 22, 40, 320 });
	scenes[3].boxes.push_back(Box{ -320, -320, 84, -22 });
	scenes[3].boxes.push_back(Box{ 84, -320, 320, 320 });
	scenes[3].a = Point{ -200, 0, 0 };
	scenes[3].b = Point{ 62, 200, 0 };

	int oldContacts = 0;
	for (int i = 0; i < 4; i++)
	{
		Map m;
		m.Floor(-384, -384, 384, 384, 0);
		for (size_t w = 0; w < scenes[i].boxes.size(); w++)
		{
			const Box &b = scenes[i].boxes[w];
			m.ClipBrush(b.x0, b.y0, 0, b.x1, b.y1, 128);
		}
		NavMesh mesh;
		const bool built = BuildDirect(m, mesh);
		for (int way = 0; way < 2; way++)
		{
			bool pass = built;
			for (int rate = 0; built && rate < 2; rate++)
			{
				const Point &from = way ? scenes[i].b : scenes[i].a;
				const Point &to = way ? scenes[i].a : scenes[i].b;
				const float think = rate ? 0.15f : 0.1f;
				const int contacts = Walk(mesh, scenes[i].boxes, from, to, think, true);
				const int before = Walk(mesh, scenes[i].boxes, from, to, think, false);
				oldContacts += before != 0;
				if (contacts != 0)
					printf("      %s way %d think %.2f: %d blocked frames\n",
						scenes[i].name, way, think, contacts);
				pass = pass && contacts == 0;
			}
			char label[128];
			snprintf(label, sizeof(label), "hull following: %s, direction %d, never touches a wall",
				scenes[i].name, way + 1);
			Check(pass, label);
		}
	}
	char label[128];
	snprintf(label, sizeof(label), "hull following: the old steering catches in %d of these 16 walks", oldContacts);
	Check(oldContacts > 0, label);

	// A direct chase must not swing the line into a corner between looks.
	Map m;
	m.Floor(-384, -384, 384, 384, 0);
	m.ClipBrush(-32, -96, 0, 32, 96, 128);
	NavMesh mesh;
	const bool built = BuildDirect(m, mesh);
	int careful = 0, before = 0;
	for (int rate = 0; built && rate < 2; rate++)
		for (int side = -1; side <= 1; side += 2)
		{
			const Point from = { -200.0f, 150.0f * side, 0 }, to = { 200.0f, 150.0f * side, 0 };
			const float think = rate ? 0.15f : 0.1f;
			careful += Walk(mesh, scenes[0].boxes, from, to, think, true, -60.0f * side) != 0;
			before += Walk(mesh, scenes[0].boxes, from, to, think, false, -60.0f * side) != 0;
		}
	printf("      strafing target: old steering catches in %d of 4 chases, new in %d\n", before, careful);
	Check(built && careful == 0, "hull following: chasing a strafing target past a corner never touches it");
}


int main(int argc, char **argv)
{
	RunWaterTests();
	RunPushTests();
	RunKeepOutTests();
	RunRampElevationTests();
	RunCornerClearanceTests();
	RunStackedFloorTests();
	RunDirectChaseTests();
	RunFollowTests();
	RunDirectEdgeStitchTests();
	RunStepMovementTests();
	RunJumpNeighborhoodTests();

	if (argc > 1 && strcmp(argv[1], "--drop-tests-only") == 0)
	{
		RunDropTests();
		RunJumpTests();
		printf(failures ? "%d FAILED\n" : "all passed\n", failures);
		return failures ? 1 : 0;
	}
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


		// Distant diagonal clip planes are traversed in the BSP tree, but must
		// not shrink the support footprint at an unrelated room corner.
		Map corner;
		corner.Floor(0, 0, 256, 256, 0);
		corner.ClipBrush(-16, -512, 0, 0, 512, 128);
		corner.ClipBrush(-512, -16, 0, 512, 0, 128);
		NavMesh cornerBase;
		bsp = corner.Bsp();
		built = cornerBase.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		const Point cornerSupport = { 4, 2, 0 };
		const bool baseCornerWalkable = built &&
			Probe::Walkable(cornerBase, cornerSupport.x, cornerSupport.y);

		Map cornerWithRemoteDiagonal = corner;
		cornerWithRemoteDiagonal.ClipBrushTurned(1024, 1024, 16, 96,
			0, 128, 45.0f, true);
		NavMesh remoteDiagonal;
		bsp = cornerWithRemoteDiagonal.Bsp();
		built = remoteDiagonal.Build(bsp.data(), static_cast<int>(bsp.size()),
			settings, error, sizeof(error));
		Check(baseCornerWalkable && built &&
			Probe::Walkable(remoteDiagonal, cornerSupport.x, cornerSupport.y),
			"clip brush: distant diagonal planes do not carve unrelated floor corners");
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
	{ // func_button surfaces are ignored and the underlying worldspawn floor stays walkable
		const int generatorModes[] = { 0, 2 };
		for (size_t mode = 0; mode < sizeof(generatorModes) / sizeof(generatorModes[0]); mode++)
		{
			Map m;
			m.Floor(-512, -256, 512, 256, 0);
			m.brushEntityClass = "func_button";
			m.brushEntityAngle = "-1";
			m.BrushBox(-32, -80, 0, 32, 80, 72);

			swnav::BuildSettings settings;
			settings.generatorMode = generatorModes[mode];
			NavMesh mesh;
			char error[128] = "";
			const std::vector<unsigned char> bsp = m.Bsp();
			const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
				settings, error, sizeof(error));
			swnav::PolygonDebugInfo info;
			const Point aboveButton = { 0, 0, 72 };
			const bool worldspawnBelow = built &&
				mesh.VisitPolygonAtPoint(aboveButton, info, 0) &&
				fabsf(info.surfacePosition.z) < 0.1f;
			const Point from = { -400, 0, 0 }, to = { 400, 0, 0 };
			bool incomplete = false;
			const int pathCount = built ?
				mesh.FindPath(from, to, p, 32, 0.0f, &incomplete) : 0;
			char label[128];
			snprintf(label, sizeof(label),
				"%s: func_button is ignored and underlying worldspawn stays walkable",
				generatorModes[mode] == 2 ? "direct BSP" : "Recast BSP");
			Check(built && worldspawnBelow && pathCount >= 2 && !incomplete, label);
		}
	}
	{ // func_button faces and synthesized bounds cannot create walkable ground
		const int generatorModes[] = { 0, 2 };
		for (size_t mode = 0; mode < sizeof(generatorModes) / sizeof(generatorModes[0]); mode++)
		{
			for (int omitTop = 0; omitTop < 2; omitTop++)
			{
				Map m;
				m.brushEntityClass = "func_button";
				m.brushEntityAngle = "-1";
				if (omitTop)
					m.BrushBoxWithoutTop(-128, -128, 0, 128, 128, 72);
				else
					m.BrushBox(-128, -128, 0, 128, 128, 72);

				swnav::BuildSettings settings;
				settings.generatorMode = generatorModes[mode];
				NavMesh mesh;
				char error[128] = "";
				const std::vector<unsigned char> bsp = m.Bsp();
				const bool built = mesh.Build(bsp.data(), static_cast<int>(bsp.size()),
					settings, error, sizeof(error));
				char label[128];
				snprintf(label, sizeof(label), "%s: %s func_button surface is ignored without worldspawn",
					generatorModes[mode] == 2 ? "direct BSP" : "Recast BSP",
					omitTop ? "synthesized" : "BSP");
				Check(!built, label);
			}
		}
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

	RunDropTests();
	RunJumpTests();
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
