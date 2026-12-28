// Engine side of the navmesh: cvar, map loading, clip brush check, debug view.
#include "core.h"

swnav::NavMesh g_navMesh;

static char s_cvarName[] = "npc_navmesh";
static char s_cvarValue[] = "1";
static cvar_t s_cvar = { s_cvarName, s_cvarValue };

// Extra horizontal clearance from vertical walls, in GoldSrc units.
// Decimal values are supported; open ledge edges are not eroded.
static char s_standClearanceName[] = "npc_navmesh_stand_clearance";
static char s_standClearanceValue[] = "0";
static cvar_t s_standClearanceCvar = { s_standClearanceName, s_standClearanceValue };

static char s_crouchClearanceName[] = "npc_navmesh_crouch_clearance";
static char s_crouchClearanceValue[] = "0";
static cvar_t s_crouchClearanceCvar = { s_crouchClearanceName, s_crouchClearanceValue };

static char s_cornerClearanceName[] = "npc_navmesh_corner_clearance";
static char s_cornerClearanceValue[] = "16";
static cvar_t s_cornerClearanceCvar = { s_cornerClearanceName, s_cornerClearanceValue };

static char s_generateCommand[] = "npc_navmesh_generate";
static bool s_commandsRegistered = false;
static void ForceNavMeshGeneration(void);

static bool s_buildTried = false;
static float s_nextDrawTime = 0.0f;

int NavMeshMode(void)
{
	return static_cast<int>(CVAR_GET_FLOAT(s_cvarName));
}

float NavMeshCornerClearance(void)
{
	return max(0.0f, min(48.0f, CVAR_GET_FLOAT(s_cornerClearanceName)));
}

void NavMeshReset(void)
{
	if (CVAR_GET_POINTER(s_cvarName) == null)
		CVAR_REGISTER(&s_cvar);
	if (CVAR_GET_POINTER(s_standClearanceName) == null)
		CVAR_REGISTER(&s_standClearanceCvar);
	if (CVAR_GET_POINTER(s_crouchClearanceName) == null)
		CVAR_REGISTER(&s_crouchClearanceCvar);
	if (CVAR_GET_POINTER(s_cornerClearanceName) == null)
		CVAR_REGISTER(&s_cornerClearanceCvar);

	if (!s_commandsRegistered)
	{
		g_engfuncs.pfnAddServerCommand(s_generateCommand, ForceNavMeshGeneration);
		s_commandsRegistered = true;
	}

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

		// Dynamic entities such as doors may move away; only world geometry blocks the mesh.
		if (!tr.fStartSolid || (!FNullEnt(tr.pHit) && ENTINDEX(tr.pHit) != 0))
			return true;
	}

	return false;
}

static void BuildForCurrentMap(bool forceBuild = false)
{
	// File I/O uses the process working directory, which may be the game root
	// rather than the active mod directory. Ask the engine for the game folder.
	char gameDir[MAX_PATH] = "";
	(*g_engfuncs.pfnGetGameDir)(gameDir);
	if (!gameDir[0])
	{
		LogToFile("[NavMesh] Cannot resolve the game directory");
		return;
	}

	char navDirectory[MAX_PATH];
	_snprintf(navDirectory, sizeof(navDirectory) - 1, "%s\\addons\\sypb\\waypoints", gameDir);
	navDirectory[sizeof(navDirectory) - 1] = 0;

	char navPath[MAX_PATH];
	_snprintf(navPath, sizeof(navPath) - 1, "%s\\%s.navmesh", navDirectory, STRING(gpGlobals->mapname));
	navPath[sizeof(navPath) - 1] = 0;

	char addonsPath[MAX_PATH];
	_snprintf(addonsPath, sizeof(addonsPath) - 1, "%s\\addons", gameDir);
	addonsPath[sizeof(addonsPath) - 1] = 0;
	char sypbPath[MAX_PATH];
	_snprintf(sypbPath, sizeof(sypbPath) - 1, "%s\\addons\\sypb", gameDir);
	sypbPath[sizeof(sypbPath) - 1] = 0;
	CreateDirectoryA(addonsPath, null);
	CreateDirectoryA(sypbPath, null);
	CreateDirectoryA(navDirectory, null);

	const float standClearance = max(0.0f, min(64.0f, CVAR_GET_FLOAT(s_standClearanceName)));
	const float crouchClearance = max(0.0f, min(64.0f, CVAR_GET_FLOAT(s_crouchClearanceName)));

	if (!forceBuild && g_navMesh.Load(navPath, standClearance, crouchClearance))
	{
		LogToFile("[NavMesh] Loaded %s: %d polygons (stand wall clearance %.2f, crouch wall clearance %.2f)",
			navPath, g_navMesh.PolyCount(), standClearance, crouchClearance);
		return;
	}

	char bspPath[128];
	_snprintf(bspPath, sizeof(bspPath) - 1, "maps/%s.bsp", STRING(gpGlobals->mapname));
	bspPath[sizeof(bspPath) - 1] = 0;

	int size = 0;
	unsigned char *bsp = LOAD_FILE_FOR_ME(bspPath, &size);
	if (bsp == null)
	{
		LogToFile("[NavMesh] Cannot read %s", bspPath);
		return;
	}

	char error[128] = "";
	const bool built = g_navMesh.Build(bsp, size, standClearance, crouchClearance, error, sizeof(error));
	FREE_FILE(bsp);

	if (!built)
	{
		LogToFile("[NavMesh] Build failed for %s: %s", bspPath, error);
		return;
	}

	const int removed = g_navMesh.Validate(HullFits);
	if (g_navMesh.Save(navPath, standClearance, crouchClearance))
		LogToFile("[NavMesh] Built and saved %s: %d polygons, %d blocked (stand wall clearance %.2f, crouch wall clearance %.2f)",
			navPath, g_navMesh.PolyCount(), removed, standClearance, crouchClearance);
	else
		LogToFile("[NavMesh] Built %s but could not save %s: %d polygons, %d blocked",
			bspPath, navPath, g_navMesh.PolyCount(), removed);
}

static void ForceNavMeshGeneration(void)
{
	g_navMesh.Clear();
	s_buildTried = true;
	LogToFile("[NavMesh] Forced regeneration requested for %s", STRING(gpGlobals->mapname));
	BuildForCurrentMap(true);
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

		// Centre the debug overlay on the surface under the crosshair,
		// rather than following the player's feet.
		const Vector eye = g_hostEntity->v.origin + g_hostEntity->v.view_ofs;
		MakeVectors(g_hostEntity->v.v_angle);
		const Vector aimEnd = eye + gpGlobals->v_forward * 8192.0f;
		TraceResult tr;
		TraceLine(eye, aimEnd, ignore_monsters, ignore_glass, g_hostEntity, &tr);
		const Vector aimPoint = tr.flFraction < 1.0f ? tr.vecEndPos : aimEnd;
		const swnav::Point centre = { aimPoint.x, aimPoint.y, aimPoint.z };
		g_navMesh.VisitEdgesNear(centre, 300.0f, 60, DrawEdge);
	}
}
