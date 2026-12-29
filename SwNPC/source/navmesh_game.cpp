// Engine side of the navmesh: cvar, map loading, clip brush check, debug view.
#include "core.h"

swnav::NavMesh g_navMesh;

static char s_cvarName[] = "npc_navmesh";
static char s_cvarValue[] = "2";
static cvar_t s_cvar = { s_cvarName, s_cvarValue };

static char s_debugName[] = "npc_navmesh_debug";
static char s_debugValue[] = "0";
static cvar_t s_debugCvar = { s_debugName, s_debugValue, FCVAR_ARCHIVE };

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

// Recast generation effort controls. A zero cell size/detail distance means
// automatic; all other distance values are in GoldSrc world units.
#define NAVMESH_CVAR(name, value, symbol) \
	static char symbol##Name[] = name; \
	static char symbol##Value[] = value; \
	static cvar_t symbol##Cvar = { symbol##Name, symbol##Value }

NAVMESH_CVAR("npc_navmesh_cell_size", "0", s_cellSize);
NAVMESH_CVAR("npc_navmesh_cell_height", "4", s_cellHeight);
NAVMESH_CVAR("npc_navmesh_max_grid_cells", "2000000", s_maxGridCells);
NAVMESH_CVAR("npc_navmesh_filter_ledge_edges", "0", s_filterLedgeEdges);
NAVMESH_CVAR("npc_navmesh_edge_support_overhang", "16", s_edgeSupportOverhang);
NAVMESH_CVAR("npc_navmesh_max_slope", "46", s_maxSlope);
NAVMESH_CVAR("npc_navmesh_region_min_area", "0", s_regionMinArea);
NAVMESH_CVAR("npc_navmesh_region_merge_area", "0", s_regionMergeArea);
NAVMESH_CVAR("npc_navmesh_contour_max_error", "1.3", s_contourMaxError);
NAVMESH_CVAR("npc_navmesh_contour_max_edge_length", "256", s_contourMaxEdgeLength);
NAVMESH_CVAR("npc_navmesh_detail_sample_distance", "0", s_detailSampleDistance);
NAVMESH_CVAR("npc_navmesh_detail_sample_max_error", "4", s_detailSampleMaxError);
NAVMESH_CVAR("npc_navmesh_gap_fill_max_distance", "56", s_gapFillMaxDistance);
NAVMESH_CVAR("npc_navmesh_gap_fill_max_search_cells", "28", s_gapFillMaxSearchCells);

// Direct BSP generator tuning. Distances are GoldSrc world units.
NAVMESH_CVAR("npc_navmesh_bsp_max_slope", "46", s_bspMaxSlope);
NAVMESH_CVAR("npc_navmesh_bsp_vertex_tolerance", "0.0625", s_bspVertexTolerance);
NAVMESH_CVAR("npc_navmesh_bsp_edge_tolerance", "0.125", s_bspEdgeTolerance);
NAVMESH_CVAR("npc_navmesh_bsp_obstacle_padding", "16", s_bspObstaclePadding);
NAVMESH_CVAR("npc_navmesh_bsp_merge_passes", "12", s_bspMergePasses);
NAVMESH_CVAR("npc_navmesh_bsp_max_polygon_vertices", "6", s_bspMaxPolygonVertices);
NAVMESH_CVAR("npc_navmesh_bsp_stand_hull", "1", s_bspStandHull);
NAVMESH_CVAR("npc_navmesh_bsp_crouch_hull", "3", s_bspCrouchHull);
NAVMESH_CVAR("npc_navmesh_bsp_hull_floor_offset", "2", s_bspHullFloorOffset);

#undef NAVMESH_CVAR

static char s_generateCommand[] = "npc_navmesh_generate";
static char s_settingsCommand[] = "npc_navmesh_settings";
static char s_fastPresetCommand[] = "npc_navmesh_preset_fast";
static char s_balancedPresetCommand[] = "npc_navmesh_preset_balanced";
static char s_highPresetCommand[] = "npc_navmesh_preset_high";
static char s_bspPrecisePresetCommand[] = "npc_navmesh_bsp_preset_precise";
static bool s_commandsRegistered = false;
static void ForceNavMeshGeneration(void);
static void PrintNavMeshSettings(void);
static void ApplyFastNavMeshPreset(void);
static void ApplyBalancedNavMeshPreset(void);
static void ApplyHighNavMeshPreset(void);
static void ApplyBspPrecisePreset(void);

static bool s_buildTried = false;
static float s_nextDrawTime = 0.0f;
static const float NAVMESH_DEBUG_UPDATE_INTERVAL = 0.1f; // 10 Hz; keeps beam traffic below the client temp-entity budget.
static const int NAVMESH_DEBUG_BEAM_LIFE = 2; // 0.2 seconds; one update interval of overlap.
static const int NAVMESH_DEBUG_MAX_EDGES = 96;
static const int NAVMESH_TE_TEXTMESSAGE = 29;
static int s_lastDebugPolygon = -2;
static float s_nextDebugInfoTime = 0.0f;
static int s_activeNavMeshMode = -1;
static bool s_directClassificationPending = false;
static int s_directClassificationCursor = 0;
static int s_directClassificationTotal = 0;
static int s_directClassificationRemoved = 0;
static int s_directClassificationCrouch = 0;
static int s_directClassificationLastLog = 0;
static char s_directPendingNavPath[MAX_PATH] = "";
static swnav::BuildSettings s_directPendingSettings;

static float ClampNavMeshFloat(float value, float minimum, float maximum)
{
	if (value < minimum)
		return minimum;
	if (value > maximum)
		return maximum;
	return value;
}

static int ClampNavMeshInt(float value, int minimum, int maximum)
{
	if (value < static_cast<float>(minimum))
		return minimum;
	if (value > static_cast<float>(maximum))
		return maximum;
	return static_cast<int>(value + 0.5f);
}

static swnav::BuildSettings ReadNavMeshBuildSettings(void)
{
	swnav::BuildSettings settings;
	settings.generatorMode = NavMeshMode();
	settings.standClearance = ClampNavMeshFloat(CVAR_GET_FLOAT(s_standClearanceName), 0.0f, 64.0f);
	settings.crouchClearance = ClampNavMeshFloat(CVAR_GET_FLOAT(s_crouchClearanceName), 0.0f, 64.0f);
	settings.cellSize = ClampNavMeshFloat(CVAR_GET_FLOAT(s_cellSizeName), 0.0f, 16.0f);
	settings.cellHeight = ClampNavMeshFloat(CVAR_GET_FLOAT(s_cellHeightName), 0.5f, 8.0f);
	settings.maxGridCells = ClampNavMeshInt(CVAR_GET_FLOAT(s_maxGridCellsName), 10000, 10000000);
	settings.filterLedgeEdges = CVAR_GET_FLOAT(s_filterLedgeEdgesName) >= 0.5f ? 1 : 0;
	settings.edgeSupportOverhang = ClampNavMeshFloat(CVAR_GET_FLOAT(s_edgeSupportOverhangName), 0.0f, 48.0f);
	settings.maxSlope = settings.generatorMode == 2 ?
		ClampNavMeshFloat(CVAR_GET_FLOAT(s_bspMaxSlopeName), 1.0f, 89.0f) :
		ClampNavMeshFloat(CVAR_GET_FLOAT(s_maxSlopeName), 1.0f, 89.0f);
	settings.regionMinArea = ClampNavMeshInt(CVAR_GET_FLOAT(s_regionMinAreaName), 0, 100000);
	settings.regionMergeArea = ClampNavMeshInt(CVAR_GET_FLOAT(s_regionMergeAreaName), 0, 200000);
	if (settings.regionMergeArea < settings.regionMinArea)
		settings.regionMergeArea = settings.regionMinArea;
	settings.contourMaxError = ClampNavMeshFloat(CVAR_GET_FLOAT(s_contourMaxErrorName), 0.1f, 10.0f);
	settings.contourMaxEdgeLength = ClampNavMeshFloat(CVAR_GET_FLOAT(s_contourMaxEdgeLengthName), 0.0f, 4096.0f);
	settings.detailSampleDistance = ClampNavMeshFloat(CVAR_GET_FLOAT(s_detailSampleDistanceName), 0.0f, 512.0f);
	settings.detailSampleMaxError = ClampNavMeshFloat(CVAR_GET_FLOAT(s_detailSampleMaxErrorName), 0.1f, 32.0f);
	settings.gapFillMaxDistance = ClampNavMeshFloat(CVAR_GET_FLOAT(s_gapFillMaxDistanceName), 0.0f, 128.0f);
	settings.gapFillMaxSearchCells = ClampNavMeshInt(CVAR_GET_FLOAT(s_gapFillMaxSearchCellsName), 1, 128);
	settings.bspVertexTolerance = ClampNavMeshFloat(CVAR_GET_FLOAT(s_bspVertexToleranceName), 0.005f, 1.0f);
	settings.bspEdgeTolerance = ClampNavMeshFloat(CVAR_GET_FLOAT(s_bspEdgeToleranceName), 0.03125f, 1.0f);
	settings.bspObstaclePadding = ClampNavMeshFloat(CVAR_GET_FLOAT(s_bspObstaclePaddingName), 0.0f, 48.0f);
	settings.bspMergePasses = ClampNavMeshInt(CVAR_GET_FLOAT(s_bspMergePassesName), 1, 32);
	settings.bspMaxPolygonVertices = ClampNavMeshInt(CVAR_GET_FLOAT(s_bspMaxPolygonVerticesName), 3, 6);
	settings.bspStandHull = ClampNavMeshInt(CVAR_GET_FLOAT(s_bspStandHullName), 0, 3);
	settings.bspCrouchHull = ClampNavMeshInt(CVAR_GET_FLOAT(s_bspCrouchHullName), 0, 3);
	settings.bspHullFloorOffset = ClampNavMeshFloat(CVAR_GET_FLOAT(s_bspHullFloorOffsetName), 0.0f, 16.0f);
	return settings;
}

int NavMeshMode(void)
{
	const int mode = static_cast<int>(CVAR_GET_FLOAT(s_cvarName));
	return mode < 0 ? 0 : (mode > 2 ? 2 : mode);
}

float NavMeshCornerClearance(void)
{
	return ClampNavMeshFloat(CVAR_GET_FLOAT(s_cornerClearanceName), 0.0f, 48.0f);
}

static const char *GoldSrcHullName(int hull)
{
	switch (hull)
	{
	case 0: return "point";
	case 1: return "human";
	case 2: return "large";
	case 3: return "head";
	default: return "unknown";
	}
}

static void PrintNavMeshSettings(void)
{
	const swnav::BuildSettings s = ReadNavMeshBuildSettings();
	ALERT(at_console, "[NavMesh] generator %s (npc_navmesh 0=off, 1=legacy Recast, 2=direct BSP floors), debug %d\n",
		s.generatorMode == 2 ? "direct BSP" : "Recast", CVAR_GET_FLOAT(s_debugName) >= 0.5f ? 1 : 0);
	if (s.generatorMode == 2)
	{
		ALERT(at_console, "[NavMesh] direct BSP: trigger-only breakable footprints are clipped from floor faces; paths wrap around their expanded solid area. GoldSrc hull traces validate.\n");
		ALERT(at_console, "[NavMesh] bsp_max_slope %.1f degrees\n", s.maxSlope);
		ALERT(at_console, "[NavMesh] bsp_vertex_tolerance %.4f, bsp_edge_tolerance %.4f, bsp_obstacle_padding %.1f\n",
			s.bspVertexTolerance, s.bspEdgeTolerance, s.bspObstaclePadding);
		ALERT(at_console, "[NavMesh] bsp_merge_passes %d, bsp_max_polygon_vertices %d (3=finest, 6=largest)\n",
			s.bspMergePasses, s.bspMaxPolygonVertices);
		ALERT(at_console, "[NavMesh] hull tests: stand %d (%s), crouch %d (%s), floor offset %.1f\n",
			s.bspStandHull, GoldSrcHullName(s.bspStandHull),
			s.bspCrouchHull, GoldSrcHullName(s.bspCrouchHull), s.bspHullFloorOffset);
		ALERT(at_console, "[NavMesh] hull IDs: 0=point, 1=human, 2=large, 3=head\n");
	}
	else
	{
		ALERT(at_console, "[NavMesh] cell_size %.2f (0=auto), cell_height %.2f, max_grid_cells %d, max_slope %.1f\n",
			s.cellSize, s.cellHeight, s.maxGridCells, s.maxSlope);
		ALERT(at_console, "[NavMesh] filter_ledge_edges %d (0=allow collision-supported edges)\n",
			s.filterLedgeEdges);
		ALERT(at_console, "[NavMesh] edge_support_overhang %.1f units (0=disabled)\n",
			s.edgeSupportOverhang);
		ALERT(at_console, "[NavMesh] stand_clearance %.2f, crouch_clearance %.2f, corner_clearance %.2f\n",
			s.standClearance, s.crouchClearance, NavMeshCornerClearance());
		ALERT(at_console, "[NavMesh] region_min_area %d, region_merge_area %d, contour_error %.2f, contour_edge_length %.1f\n",
			s.regionMinArea, s.regionMergeArea, s.contourMaxError, s.contourMaxEdgeLength);
		ALERT(at_console, "[NavMesh] detail_sample_distance %.1f (0=auto), detail_sample_max_error %.2f\n",
			s.detailSampleDistance, s.detailSampleMaxError);
		ALERT(at_console, "[NavMesh] gap_fill_max_distance %.1f, gap_fill_max_search_cells %d\n",
			s.gapFillMaxDistance, s.gapFillMaxSearchCells);
	}
}

static void SetNavMeshPresetValue(const char *name, float value)
{
	g_engfuncs.pfnCVarSetFloat(name, value);
}

static void ApplyFastNavMeshPreset(void)
{
	SetNavMeshPresetValue(s_cellSizeName, 4.0f);
	SetNavMeshPresetValue(s_cellHeightName, 4.0f);
	SetNavMeshPresetValue(s_maxGridCellsName, 750000.0f);
	SetNavMeshPresetValue(s_filterLedgeEdgesName, 0.0f);
	SetNavMeshPresetValue(s_edgeSupportOverhangName, 16.0f);
	SetNavMeshPresetValue(s_regionMinAreaName, 32.0f);
	SetNavMeshPresetValue(s_regionMergeAreaName, 128.0f);
	SetNavMeshPresetValue(s_contourMaxErrorName, 2.0f);
	SetNavMeshPresetValue(s_contourMaxEdgeLengthName, 512.0f);
	SetNavMeshPresetValue(s_detailSampleDistanceName, 72.0f);
	SetNavMeshPresetValue(s_detailSampleMaxErrorName, 8.0f);
	SetNavMeshPresetValue(s_gapFillMaxDistanceName, 40.0f);
	SetNavMeshPresetValue(s_gapFillMaxSearchCellsName, 20.0f);
	ALERT(at_console, "[NavMesh] Fast preset applied. Run npc_navmesh_generate to rebuild.\n");
}

static void ApplyBalancedNavMeshPreset(void)
{
	SetNavMeshPresetValue(s_cellSizeName, 0.0f);
	SetNavMeshPresetValue(s_cellHeightName, 4.0f);
	SetNavMeshPresetValue(s_maxGridCellsName, 2000000.0f);
	SetNavMeshPresetValue(s_filterLedgeEdgesName, 0.0f);
	SetNavMeshPresetValue(s_edgeSupportOverhangName, 16.0f);
	SetNavMeshPresetValue(s_regionMinAreaName, 0.0f);
	SetNavMeshPresetValue(s_regionMergeAreaName, 0.0f);
	SetNavMeshPresetValue(s_contourMaxErrorName, 1.3f);
	SetNavMeshPresetValue(s_contourMaxEdgeLengthName, 256.0f);
	SetNavMeshPresetValue(s_detailSampleDistanceName, 0.0f);
	SetNavMeshPresetValue(s_detailSampleMaxErrorName, 4.0f);
	SetNavMeshPresetValue(s_gapFillMaxDistanceName, 56.0f);
	SetNavMeshPresetValue(s_gapFillMaxSearchCellsName, 28.0f);
	ALERT(at_console, "[NavMesh] Balanced preset applied. Run npc_navmesh_generate to rebuild.\n");
}

static void ApplyHighNavMeshPreset(void)
{
	SetNavMeshPresetValue(s_cellSizeName, 1.0f);
	SetNavMeshPresetValue(s_cellHeightName, 2.0f);
	SetNavMeshPresetValue(s_maxGridCellsName, 8000000.0f);
	SetNavMeshPresetValue(s_filterLedgeEdgesName, 0.0f);
	SetNavMeshPresetValue(s_edgeSupportOverhangName, 16.0f);
	SetNavMeshPresetValue(s_regionMinAreaName, 0.0f);
	SetNavMeshPresetValue(s_regionMergeAreaName, 0.0f);
	SetNavMeshPresetValue(s_contourMaxErrorName, 0.7f);
	SetNavMeshPresetValue(s_contourMaxEdgeLengthName, 128.0f);
	SetNavMeshPresetValue(s_detailSampleDistanceName, 24.0f);
	SetNavMeshPresetValue(s_detailSampleMaxErrorName, 2.0f);
	SetNavMeshPresetValue(s_gapFillMaxDistanceName, 56.0f);
	SetNavMeshPresetValue(s_gapFillMaxSearchCellsName, 56.0f);
	ALERT(at_console, "[NavMesh] High-quality preset applied. This costs more CPU/memory. Run npc_navmesh_generate to rebuild.\n");
}


static void ApplyBspPrecisePreset(void)
{
	SetNavMeshPresetValue(s_bspMaxSlopeName, 46.0f);
	SetNavMeshPresetValue(s_bspVertexToleranceName, 0.03125f);
	SetNavMeshPresetValue(s_bspEdgeToleranceName, 0.125f);
	SetNavMeshPresetValue(s_bspObstaclePaddingName, 16.0f);
	SetNavMeshPresetValue(s_bspMergePassesName, 12.0f);
	SetNavMeshPresetValue(s_bspMaxPolygonVerticesName, 6.0f);
	SetNavMeshPresetValue(s_bspStandHullName, 1.0f);
	SetNavMeshPresetValue(s_bspCrouchHullName, 3.0f);
	SetNavMeshPresetValue(s_bspHullFloorOffsetName, 2.0f);
	ALERT(at_console, "[NavMesh] Precise direct BSP preset applied. Run npc_navmesh_generate to rebuild.\n");
}

void NavMeshReset(void)
{
	if (CVAR_GET_POINTER(s_cvarName) == null)
		CVAR_REGISTER(&s_cvar);
	if (CVAR_GET_POINTER(s_debugName) == null)
		CVAR_REGISTER(&s_debugCvar);
	// Recast-only stand/crouch clearance cvars are archived and not registered.
	if (CVAR_GET_POINTER(s_cornerClearanceName) == null)
		CVAR_REGISTER(&s_cornerClearanceCvar);

	// Recast cvars remain in source for later reactivation, but are intentionally
	// not registered in the console while NavMesh 2 is the active generator.
	if (CVAR_GET_POINTER(s_bspMaxSlopeName) == null) CVAR_REGISTER(&s_bspMaxSlopeCvar);
	if (CVAR_GET_POINTER(s_bspVertexToleranceName) == null) CVAR_REGISTER(&s_bspVertexToleranceCvar);
	if (CVAR_GET_POINTER(s_bspEdgeToleranceName) == null) CVAR_REGISTER(&s_bspEdgeToleranceCvar);
	if (CVAR_GET_POINTER(s_bspObstaclePaddingName) == null) CVAR_REGISTER(&s_bspObstaclePaddingCvar);
	if (CVAR_GET_POINTER(s_bspMergePassesName) == null) CVAR_REGISTER(&s_bspMergePassesCvar);
	if (CVAR_GET_POINTER(s_bspMaxPolygonVerticesName) == null) CVAR_REGISTER(&s_bspMaxPolygonVerticesCvar);
	if (CVAR_GET_POINTER(s_bspStandHullName) == null) CVAR_REGISTER(&s_bspStandHullCvar);
	if (CVAR_GET_POINTER(s_bspCrouchHullName) == null) CVAR_REGISTER(&s_bspCrouchHullCvar);
	if (CVAR_GET_POINTER(s_bspHullFloorOffsetName) == null) CVAR_REGISTER(&s_bspHullFloorOffsetCvar);

	if (!s_commandsRegistered)
	{
		g_engfuncs.pfnAddServerCommand(s_generateCommand, ForceNavMeshGeneration);
		g_engfuncs.pfnAddServerCommand(s_settingsCommand, PrintNavMeshSettings);
		// Legacy Recast presets stay implemented but are not exposed as console commands.
		g_engfuncs.pfnAddServerCommand(s_bspPrecisePresetCommand, ApplyBspPrecisePreset);
		s_commandsRegistered = true;
	}

	g_navMesh.Clear();
	s_buildTried = false;
	s_nextDrawTime = 0.0f;
	s_activeNavMeshMode = -1;
	s_directClassificationPending = false;
	s_directClassificationCursor = 0;
	s_directClassificationTotal = 0;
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

// GoldSrc TraceHull presets. These are engine-defined shapes; TraceHull does
// not accept arbitrary mins/maxs, so the console selects one of its four presets.
static float GoldSrcHullBottomExtent(int hull)
{
	switch (hull)
	{
	case 1: return 36.0f; // human
	case 2: return 32.0f; // large
	case 3: return 18.0f; // head
	default: return 0.0f; // point
	}
}

static float GoldSrcHullHalfWidth(int hull)
{
	switch (hull)
	{
	case 1:
	case 3:
		return 16.0f;
	case 2:
		return 32.0f;
	default:
		return 0.0f;
	}
}

// Direct generator validation uses the selected GoldSrc standing/crouching hull.
// The hull bottom is placed just above the BSP floor; ramp support lift scales
// with the chosen hull footprint. Active collisions on the test hull block it.
static bool DirectHullFits(const swnav::Point &floor, int hull, float supportLiftScale,
	float floorOffset)
{
	const float supportLift = GoldSrcHullHalfWidth(hull) * supportLiftScale;
	const float bottomExtent = GoldSrcHullBottomExtent(hull);
	const Vector centre(floor.x, floor.y,
		floor.z + bottomExtent + floorOffset + supportLift);
	TraceResult tr;
	TraceHull(centre, centre, ignore_monsters, hull, null, &tr);
	return !tr.fStartSolid && !tr.fAllSolid;
}

static unsigned char ClassifyHullArea(const swnav::Point &floor, float supportLiftScale)
{
	const swnav::BuildSettings &settings = s_directPendingSettings;
	if (DirectHullFits(floor, settings.bspStandHull, supportLiftScale,
		settings.bspHullFloorOffset))
		return 1; // stand
	if (DirectHullFits(floor, settings.bspCrouchHull, supportLiftScale,
		settings.bspHullFloorOffset))
		return 2; // crouch
	return 0; // blocked by GoldSrc world/static brush hulls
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
	_snprintf(navPath, sizeof(navPath) - 1, "%s\\%s%s.navmesh", navDirectory,
		STRING(gpGlobals->mapname), NavMeshMode() == 2 ? ".direct" : "");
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

	const swnav::BuildSettings settings = ReadNavMeshBuildSettings();

	if (!forceBuild && g_navMesh.Load(navPath, settings))
	{
		LogToFile("[NavMesh] Loaded %s: %d polygons (%s, stand/crouch clearance %.2f/%.2f)",
			navPath, g_navMesh.PolyCount(), settings.generatorMode == 2 ? "direct BSP" : "Recast",
			settings.standClearance, settings.crouchClearance);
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
	const bool built = g_navMesh.Build(bsp, size, settings, error, sizeof(error));
	FREE_FILE(bsp);

	if (!built)
	{
		LogToFile("[NavMesh] Build failed for %s: %s", bspPath, error);
		return;
	}

	if (settings.generatorMode == 2)
	{
		// GoldSrc hull traces are engine calls and must not run in one giant
		// server-command burst. Schedule direct-mesh classification in bounded
		// frame batches; save only after every polygon has been classified.
		s_directPendingSettings = settings;
		strncpy_s(s_directPendingNavPath, sizeof(s_directPendingNavPath), navPath, _TRUNCATE);
		s_directClassificationPending = true;
		s_directClassificationCursor = 0;
		s_directClassificationTotal = g_navMesh.PolyCount();
		s_directClassificationRemoved = 0;
		s_directClassificationCrouch = 0;
		s_directClassificationLastLog = 0;
		LogToFile("[NavMesh] Direct BSP geometry built: %d polygons; starting incremental GoldSrc hull validation",
			s_directClassificationTotal);
		return;
	}

	const int removed = g_navMesh.Validate(HullFits);
	if (g_navMesh.Save(navPath, settings))
		LogToFile("[NavMesh] Built and saved %s: %d polygons, %d blocked (Recast, slope %.1f)",
			navPath, g_navMesh.PolyCount(), removed, settings.maxSlope);
	else
		LogToFile("[NavMesh] Built %s but could not save %s: %d polygons, %d blocked",
			bspPath, navPath, g_navMesh.PolyCount(), removed);
}

static void ForceNavMeshGeneration(void)
{
	g_navMesh.Clear();
	s_directClassificationPending = false;
	s_directClassificationCursor = 0;
	s_directClassificationTotal = 0;
	s_activeNavMeshMode = NavMeshMode();
	s_buildTried = true;
	LogToFile("[NavMesh] Forced regeneration requested for %s", STRING(gpGlobals->mapname));
	BuildForCurrentMap(true);
}

static void DrawEdge(const swnav::Point &a, const swnav::Point &b, bool crouch)
{
	DrawLine(g_hostEntity, Vector(a.x, a.y, a.z + 2.0f), Vector(b.x, b.y, b.z + 2.0f),
		crouch ? Color(255, 160, 0, 200) : Color(0, 200, 255, 200), 5, 0, 0, NAVMESH_DEBUG_BEAM_LIFE, LINE_SIMPLE);
}

static void DrawAimCross(const Vector &point, bool onNavMesh)
{
	const Color color = onNavMesh ? Color(0, 255, 0, 255) : Color(255, 0, 0, 255);
	const float size = 6.0f;
	const Vector centre(point.x, point.y, point.z + 2.0f);
	DrawLine(g_hostEntity, centre - Vector(size, 0.0f, 0.0f),
		centre + Vector(size, 0.0f, 0.0f), color, 8, 0, 0, NAVMESH_DEBUG_BEAM_LIFE, LINE_SIMPLE);
	DrawLine(g_hostEntity, centre - Vector(0.0f, size, 0.0f),
		centre + Vector(0.0f, size, 0.0f), color, 8, 0, 0, NAVMESH_DEBUG_BEAM_LIFE, LINE_SIMPLE);
	DrawLine(g_hostEntity, centre - Vector(0.0f, 0.0f, size),
		centre + Vector(0.0f, 0.0f, size), color, 8, 0, 0, NAVMESH_DEBUG_BEAM_LIFE, LINE_SIMPLE);
}

// ZBot's ground-height fallback ignores doors and damageable breakables,
// then finds the walkable floor below a cursor that may be pointing at a wall.
static bool IsNavMeshDebugWalkThroughEntity(edict_t *entity)
{
	if (!entity)
		return false;

	const char *className = STRING(entity->v.classname);
	if (!strcmp(className, "func_door") || !strcmp(className, "func_door_rotating"))
		return true;
	return !strcmp(className, "func_breakable") &&
		entity->v.takedamage == DAMAGE_YES;
}

static bool GetNavMeshDebugGroundPosition(const Vector &position, Vector &ground)
{
	Vector to(position.x, position.y, position.z - 9999.9f);
	edict_t *ignore = null;
	float layerHeights[16];
	int layerCount = 0;

	for (float offset = 1.0f; offset < 100.0f; offset += 10.0f)
	{
		const Vector from = position + Vector(0.0f, 0.0f, offset);
		TraceResult result;
		TraceLine(from, to, ignore_monsters, dont_ignore_glass, ignore, &result);

		if (result.flFraction != 1.0f && result.pHit &&
			IsNavMeshDebugWalkThroughEntity(result.pHit))
		{
			ignore = result.pHit;
			continue;
		}

		if (!result.fStartSolid &&
			(layerCount == 0 || result.vecEndPos.z > layerHeights[layerCount - 1]))
		{
			if (layerCount < 16)
				layerHeights[layerCount++] = result.vecEndPos.z;
		}
	}

	if (layerCount == 0)
		return false;

	int selectedLayer = layerCount - 1;
	for (int i = 0; i + 1 < layerCount; i++)
	{
		if (layerHeights[i + 1] - layerHeights[i] >= 36.0f)
		{
			selectedLayer = i;
			break;
		}
	}

	ground = Vector(position.x, position.y, layerHeights[selectedLayer]);
	return true;
}

static bool NavMeshDebugLineOfSight(const swnav::Point &from, const swnav::Point &to)
{
	const Vector start(from.x, from.y, from.z);
	const Vector end(to.x, to.y, to.z);
	TraceResult result;
	TraceLine(start, end, ignore_monsters, ignore_glass, null, &result);
	return result.flFraction == 1.0f;
}

static void DrawSelectedPolygonEdge(const swnav::Point &a, const swnav::Point &b, bool crouch)
{
	(void)crouch;
	DrawLine(g_hostEntity, Vector(a.x, a.y, a.z + 3.0f), Vector(b.x, b.y, b.z + 3.0f),
		Color(0, 255, 0, 255), 8, 0, 0, NAVMESH_DEBUG_BEAM_LIFE, LINE_SIMPLE);
}

static void DrawPolygonInfo(bool onPolygon, const swnav::PolygonDebugInfo &info)
{
	const int polygonId = onPolygon ? info.polygonIndex : -1;
	if (polygonId == s_lastDebugPolygon && gpGlobals->time < s_nextDebugInfoTime)
		return;

	char message[160];
	if (onPolygon)
	{
		_snprintf(message, sizeof(message) - 1,
			"POLYGON #%d\nCONNECTED: %d\nVERTICES: %d  %s",
			info.polygonIndex + 1, info.connectedPolygons,
			info.vertexCount, info.crouch ? "CROUCH" : "STAND");
		message[sizeof(message) - 1] = 0;
	}
	else
	{
		strcpy(message, "NO NAVMESH POLYGON");
	}

	// TE_TEXTMESSAGE uses 13.3 screen coordinates and 8.8 time values.
	// Keep it in the top-left so it never covers the aim point.
	g_engfuncs.pfnMessageBegin(MSG_ONE_UNRELIABLE, SVC_TEMPENTITY, null, g_hostEntity);
	g_engfuncs.pfnWriteByte(NAVMESH_TE_TEXTMESSAGE);
	g_engfuncs.pfnWriteByte(3); // Dedicated debug channel.
	g_engfuncs.pfnWriteShort(820); // X = 0.10.
	g_engfuncs.pfnWriteShort(820); // Y = 0.10.
	g_engfuncs.pfnWriteByte(0); // Fade in/out.
	g_engfuncs.pfnWriteByte(onPolygon ? 170 : 255);
	g_engfuncs.pfnWriteByte(onPolygon ? 255 : 110);
	g_engfuncs.pfnWriteByte(onPolygon ? 170 : 110);
	g_engfuncs.pfnWriteByte(255);
	g_engfuncs.pfnWriteByte(0);
	g_engfuncs.pfnWriteByte(0);
	g_engfuncs.pfnWriteByte(0);
	g_engfuncs.pfnWriteByte(0);
	g_engfuncs.pfnWriteShort(13);  // 0.05s fade in.
	g_engfuncs.pfnWriteShort(51);  // 0.20s fade out.
	g_engfuncs.pfnWriteShort(256); // 1.00s hold; refresh twice per second.
	g_engfuncs.pfnWriteString(message);
	g_engfuncs.pfnMessageEnd();

	s_lastDebugPolygon = polygonId;
	s_nextDebugInfoTime = gpGlobals->time + 0.5f;
}

void NavMeshFrame(void)
{
	const int mode = NavMeshMode();
	if (mode <= 0)
	{
		if (s_activeNavMeshMode != 0)
		{
			g_navMesh.Clear();
			s_buildTried = false;
			s_activeNavMeshMode = 0;
			s_directClassificationPending = false;
			s_directClassificationCursor = 0;
			s_directClassificationTotal = 0;
		}
		return;
	}

	// Changing npc_navmesh from 1 to 2 (or back) swaps generators immediately.
	if (mode != s_activeNavMeshMode)
	{
		g_navMesh.Clear();
		s_buildTried = false;
		s_activeNavMeshMode = mode;
		s_directClassificationPending = false;
		s_directClassificationCursor = 0;
		s_directClassificationTotal = 0;
	}

	if (!s_buildTried)
	{
		s_buildTried = true;
		BuildForCurrentMap();
	}

	if (s_directClassificationPending)
	{
		int removed = 0;
		int crouch = 0;
		const int next = g_navMesh.ClassifyBatch(ClassifyHullArea,
			s_directClassificationCursor, 32, &removed, &crouch);
		if (next <= s_directClassificationCursor)
		{
			s_directClassificationPending = false;
			LogToFile("[NavMesh] Direct BSP hull classification stopped: navmesh is no longer available");
		}
		else
		{
			s_directClassificationCursor = next;
			s_directClassificationRemoved += removed;
			s_directClassificationCrouch += crouch;

			if (s_directClassificationCursor - s_directClassificationLastLog >= 1024)
			{
				s_directClassificationLastLog = s_directClassificationCursor;
				LogToFile("[NavMesh] Direct BSP hull validation: %d/%d polygons",
					s_directClassificationCursor, s_directClassificationTotal);
			}

			if (s_directClassificationCursor >= s_directClassificationTotal)
			{
				s_directClassificationPending = false;
				if (g_navMesh.Save(s_directPendingNavPath, s_directPendingSettings))
					LogToFile("[NavMesh] Built and saved %s: %d polygons, %d blocked, %d crouch (direct BSP)",
						s_directPendingNavPath, g_navMesh.PolyCount(),
						s_directClassificationRemoved, s_directClassificationCrouch);
				else
					LogToFile("[NavMesh] Direct BSP mesh classified but could not save %s",
						s_directPendingNavPath);
			}
		}
	}

	if (CVAR_GET_FLOAT(s_debugName) >= 0.5f && !s_directClassificationPending &&
		s_nextDrawTime <= gpGlobals->time && IsValidPlayer(g_hostEntity))
	{
		s_nextDrawTime = gpGlobals->time + NAVMESH_DEBUG_UPDATE_INTERVAL;

		// Match ZBot bot_nav_edit: trace to the world hit, then find the nav
		// polygon immediately beneath it. If none overlaps that point, find the
		// nearest polygon visible from the ground below the cursor.
		const Vector eye = g_hostEntity->v.origin + g_hostEntity->v.view_ofs;
		MakeVectors(g_hostEntity->v.v_angle);
		const Vector aimEnd = eye + gpGlobals->v_forward * 1000.0f;
		TraceResult tr;
		TraceLine(eye, aimEnd, ignore_monsters, ignore_glass, g_hostEntity, &tr);
		const bool traceHit = tr.flFraction < 1.0f && !tr.fStartSolid && !tr.fAllSolid;
		const Vector aimPoint = traceHit ? tr.vecEndPos : eye + gpGlobals->v_forward * 512.0f;
		const swnav::Point hitPoint = { aimPoint.x, aimPoint.y, aimPoint.z };

		swnav::PolygonDebugInfo polygonInfo;
		bool onNavMesh = traceHit && g_navMesh.VisitPolygonAtPoint(
			hitPoint, polygonInfo, DrawSelectedPolygonEdge);

		if (traceHit && !onNavMesh)
		{
			Vector groundPosition;
			if (GetNavMeshDebugGroundPosition(aimPoint, groundPosition))
			{
				const swnav::Point groundPoint = {
					groundPosition.x, groundPosition.y, groundPosition.z
				};
				onNavMesh = g_navMesh.VisitNearestPolygon(groundPoint,
					NavMeshDebugLineOfSight, polygonInfo, DrawSelectedPolygonEdge);
			}
		}

		const Vector cursorPoint = onNavMesh ?
			Vector(polygonInfo.surfacePosition.x, polygonInfo.surfacePosition.y,
				polygonInfo.surfacePosition.z) : aimPoint;
		const swnav::Point edgeCentre = {
			cursorPoint.x, cursorPoint.y, cursorPoint.z
		};
		g_navMesh.VisitEdgesNear(edgeCentre, 1024.0f, NAVMESH_DEBUG_MAX_EDGES, DrawEdge);
		DrawAimCross(cursorPoint, onNavMesh);
		DrawPolygonInfo(onNavMesh, polygonInfo);
	}
}
