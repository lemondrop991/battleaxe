// Engine side of the navmesh: cvar, map loading, clip brush check, debug view.
#include "core.h"

swnav::NavMesh g_navMesh;

static char s_cvarName[] = "swnpc_navmesh";
static char s_cvarValue[] = "0";
static cvar_t s_cvar = { s_cvarName, s_cvarValue };

static bool s_buildTried = false;
static float s_nextDrawTime = 0.0f;

int NavMeshMode(void)
{
	return static_cast<int>(CVAR_GET_FLOAT(s_cvarName));
}

void NavMeshReset(void)
{
	if (CVAR_GET_POINTER(s_cvarName) == null)
		CVAR_REGISTER(&s_cvar);

	g_navMesh.Clear();
	s_buildTried = false;
	s_nextDrawTime = 0.0f;
}

// The mesh is built from visible faces, which do not include clip brushes, so
// drop polygons where the engine says a hull does not fit.
static bool HullFits(const swnav::Point &floor, bool crouch)
{
	const float halfHeight = crouch ? 18.0f : 36.0f;

	for (float lift = 2.0f; lift <= 18.0f; lift += 8.0f)
	{
		const Vector centre(floor.x, floor.y, floor.z + halfHeight + lift);

		TraceResult tr;
		TraceHull(centre, centre, ignore_monsters, crouch ? head_hull : human_hull, null, &tr);

		// Entities such as closed doors may move away; only the world counts.
		if (!tr.fStartSolid || !FNullEnt(tr.pHit))
			return true;
	}

	return false;
}

static void BuildForCurrentMap(void)
{
	char path[128];
	_snprintf(path, sizeof(path) - 1, "maps/%s.bsp", STRING(gpGlobals->mapname));
	path[sizeof(path) - 1] = 0;

	int size = 0;
	unsigned char *bsp = LOAD_FILE_FOR_ME(path, &size);
	if (bsp == null)
	{
		LogToFile("[NavMesh] Cannot read %s", path);
		return;
	}

	char error[128] = "";
	const bool built = g_navMesh.Build(bsp, size, error, sizeof(error));
	FREE_FILE(bsp);

	if (!built)
	{
		LogToFile("[NavMesh] Build failed for %s: %s (using waypoints)", path, error);
		return;
	}

	const int removed = g_navMesh.Validate(HullFits);
	LogToFile("[NavMesh] %s ready: %d polygons, %d blocked", path, g_navMesh.PolyCount(), removed);
}

static void DrawEdge(const swnav::Point &a, const swnav::Point &b, bool crouch)
{
	DrawLine(g_hostEntity, Vector(a.x, a.y, a.z + 2.0f), Vector(b.x, b.y, b.z + 2.0f),
		crouch ? Color(255, 160, 0, 200) : Color(0, 200, 255, 200), 5, 0, 0, 10, LINE_SIMPLE);
}

void NavMeshFrame(void)
{
	const int mode = NavMeshMode();
	if (mode <= 0)
		return;

	// Built once per map, the first time the cvar is on.
	if (!s_buildTried)
	{
		s_buildTried = true;
		BuildForCurrentMap();
	}

	if (mode >= 2 && s_nextDrawTime <= gpGlobals->time && IsValidPlayer(g_hostEntity))
	{
		s_nextDrawTime = gpGlobals->time + 1.0f;

		const Vector origin = GetBottomOrigin(g_hostEntity);
		const swnav::Point centre = { origin.x, origin.y, origin.z };
		g_navMesh.VisitEdgesNear(centre, 300.0f, 60, DrawEdge);
	}
}
