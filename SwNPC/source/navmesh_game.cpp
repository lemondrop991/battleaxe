// Engine side of the navmesh: cvar, map loading, clip brush check, debug view.
#include "core.h"

#include <algorithm>
#include <stdio.h>
#include <string.h>
#include <utility>
#include <vector>

swnav::NavMesh g_navMesh;

static char s_cvarName[] = "npc_navmesh";
static char s_cvarValue[] = "2";
static cvar_t s_cvar = { s_cvarName, s_cvarValue };

static char s_debugName[] = "npc_navmesh_debug";
static char s_debugValue[] = "1";
static cvar_t s_debugCvar = { s_debugName, s_debugValue, FCVAR_ARCHIVE };

static char s_debugRadiusName[] = "npc_navmesh_debug_radius";
static char s_debugRadiusValue[] = "1024";
static cvar_t s_debugRadiusCvar = { s_debugRadiusName, s_debugRadiusValue, FCVAR_ARCHIVE };
static char s_debugMaxBeamsName[] = "npc_navmesh_debug_max_beams";
static char s_debugMaxBeamsValue[] = "64";
static cvar_t s_debugMaxBeamsCvar = { s_debugMaxBeamsName, s_debugMaxBeamsValue, FCVAR_ARCHIVE };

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

static char s_directChaseDistanceName[] = "npc_navmesh_direct_chase_distance";
static char s_directChaseDistanceValue[] = "1024";
static cvar_t s_directChaseDistanceCvar = {
	s_directChaseDistanceName, s_directChaseDistanceValue, FCVAR_ARCHIVE };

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
NAVMESH_CVAR("npc_navmesh_bsp_float_distance", "5", s_bspFloatDistance);
NAVMESH_CVAR("npc_navmesh_bsp_merge_passes", "12", s_bspMergePasses);
NAVMESH_CVAR("npc_navmesh_bsp_max_polygon_vertices", "8", s_bspMaxPolygonVertices);
NAVMESH_CVAR("npc_navmesh_bsp_crouch", "1", s_bspCrouchEnabled);
NAVMESH_CVAR("npc_navmesh_bsp_crouch_cell_size", "16", s_bspCrouchCellSize);
NAVMESH_CVAR("npc_navmesh_bsp_crouch_hull_radius", "20", s_bspCrouchHullRadius);
NAVMESH_CVAR("npc_navmesh_bsp_crouch_min_clearance", "36", s_bspCrouchMinClearance);
NAVMESH_CVAR("npc_navmesh_bsp_crouch_max_clearance", "72", s_bspCrouchMaxClearance);
NAVMESH_CVAR("npc_navmesh_bsp_crouch_max_samples", "1000000", s_bspCrouchMaxSamples);
NAVMESH_CVAR("npc_navmesh_bsp_crouch_max_checks", "10000000", s_bspCrouchMaxChecks);

#undef NAVMESH_CVAR

#define NAVMESH_JUMP_CVAR(name, value, symbol) \
	static char symbol##Name[] = name; \
	static char symbol##Value[] = value; \
	static cvar_t symbol##Cvar = { symbol##Name, symbol##Value, FCVAR_ARCHIVE }

NAVMESH_JUMP_CVAR("npc_navmesh_jump_max_discovery_distance", "320", s_jumpMaxDiscoveryDistance);
NAVMESH_JUMP_CVAR("npc_navmesh_jump_velocity", "270", s_jumpVelocity);
NAVMESH_JUMP_CVAR("npc_navmesh_jump_push_enabled", "1", s_jumpPushEnabled);
#undef NAVMESH_JUMP_CVAR

static char s_generateCommand[] = "npc_navmesh_generate";
static char s_settingsCommand[] = "npc_navmesh_settings";
static char s_fastPresetCommand[] = "npc_navmesh_preset_fast";
static char s_balancedPresetCommand[] = "npc_navmesh_preset_balanced";
static char s_highPresetCommand[] = "npc_navmesh_preset_high";
static char s_bspPrecisePresetCommand[] = "npc_navmesh_bsp_preset_precise";
static char s_bspFastPresetCommand[] = "npc_navmesh_bsp_preset_fast";
static char s_jumpRebuildCommand[] = "npc_navmesh_jump_rebuild";
static char s_dumpCommand[] = "npc_navmesh_dump";
static char s_markCommand[] = "npc_navmesh_mark";
static char s_clearMarkersCommand[] = "npc_navmesh_clear_markers";
static bool s_commandsRegistered = false;
static void ForceNavMeshGeneration(void);
static void PrintNavMeshSettings(void);
static void ApplyFastNavMeshPreset(void);
static void ApplyBalancedNavMeshPreset(void);
static void ApplyHighNavMeshPreset(void);
static void ApplyBspPrecisePreset(void);
static void ApplyBspFastPreset(void);
static void PrintJumpSettings(void);
static void RebuildJumpLinksCommand(void);
static void DumpNavMeshDebugCommand(void);
static void MarkSelectedNavMeshPolygon(void);
static void ClearNavMeshMarkers(void);

static bool s_buildTried = false;
static float s_nextDrawTime = 0.0f;
static const float NAVMESH_DEBUG_UPDATE_INTERVAL = 0.1f; // 10 Hz; keeps beam traffic below the client temp-entity budget.
static const int NAVMESH_DEBUG_BEAM_LIFE = 2; // 0.2 seconds; one update interval of overlap.
static int s_debugBeamsRemaining = 0;
static int s_debugBeamsDrawn = 0;
static std::vector<swnav::Point> s_navMeshCarveDebugPoints;

static void CollectNavMeshCarveDebugPoint(const swnav::Point &point)
{
	s_navMeshCarveDebugPoints.push_back(point);
}

static bool ConsumeNavMeshDebugBeam(void)
{
	if (s_debugBeamsRemaining <= 0)
		return false;
	--s_debugBeamsRemaining;
	++s_debugBeamsDrawn;
	return true;
}
static const int NAVMESH_TE_TEXTMESSAGE = 29;
static int s_lastDebugPolygon = -2;
static float s_nextDebugInfoTime = 0.0f;
static int s_activeNavMeshMode = -1;

struct NavMeshPolygonMarker
{
	int id;
	int polygonIndex;
	swnav::Point position;
};
static std::vector<NavMeshPolygonMarker> s_navMeshMarkers;
static int s_nextNavMeshMarkerId = 1;
static int s_selectedDebugPolygon = -1;
static swnav::Point s_selectedDebugPosition = { 0.0f, 0.0f, 0.0f };
static const int NAVMESH_MAX_MARKERS = 64;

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

static swnav::JumpSettings ReadJumpSettings(void)
{
	swnav::JumpSettings s;
	// These two values are the only exposed jump-physics controls. All
	// geometry sampling and route-search tolerances use the safe defaults.
	s.maxDiscoveryDistance = ClampNavMeshFloat(CVAR_GET_FLOAT(s_jumpMaxDiscoveryDistanceName), 32.0f, 1024.0f);
	s.jumpVelocity = ClampNavMeshFloat(CVAR_GET_FLOAT(s_jumpVelocityName), 50.0f, 270.0f);
	return s;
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
	settings.bspFloatDistance = CVAR_GET_FLOAT(s_bspFloatDistanceName);
	if (!(settings.bspFloatDistance >= 0.0f)) settings.bspFloatDistance = 0.0f;
	settings.bspMergePasses = ClampNavMeshInt(CVAR_GET_FLOAT(s_bspMergePassesName), 1, 32);
	settings.bspMaxPolygonVertices = ClampNavMeshInt(CVAR_GET_FLOAT(s_bspMaxPolygonVerticesName), 3, 8);
	settings.bspCrouchEnabled = CVAR_GET_FLOAT(s_bspCrouchEnabledName) >= 0.5f ? 1 : 0;
	settings.bspCrouchCellSize = ClampNavMeshFloat(CVAR_GET_FLOAT(s_bspCrouchCellSizeName), 4.0f, 64.0f);
	settings.bspCrouchHullRadius = ClampNavMeshFloat(CVAR_GET_FLOAT(s_bspCrouchHullRadiusName), 0.0f, 48.0f);
	settings.bspCrouchMinClearance = ClampNavMeshFloat(CVAR_GET_FLOAT(s_bspCrouchMinClearanceName), 36.0f, 72.0f);
	settings.bspCrouchMaxClearance = ClampNavMeshFloat(CVAR_GET_FLOAT(s_bspCrouchMaxClearanceName), 36.0f, 128.0f);
	if (settings.bspCrouchMaxClearance <= settings.bspCrouchMinClearance)
		settings.bspCrouchMaxClearance = settings.bspCrouchMinClearance + 1.0f;
	settings.bspCrouchMaxSamples = ClampNavMeshInt(CVAR_GET_FLOAT(s_bspCrouchMaxSamplesName), 1000, 1000000);
	settings.bspCrouchMaxCandidateChecks = ClampNavMeshInt(CVAR_GET_FLOAT(s_bspCrouchMaxChecksName), 10000, 20000000);
	return settings;
}

float NavMeshJumpVelocity(void) { return ReadJumpSettings().jumpVelocity; }
float NavMeshJumpMaxSpeedScale(void) { return ReadJumpSettings().speedScale; }

int NavMeshMode(void)
{
	const int mode = static_cast<int>(CVAR_GET_FLOAT(s_cvarName));
	return mode < 0 ? 0 : (mode > 2 ? 2 : mode);
}

float NavMeshCornerClearance(void)
{
	return ClampNavMeshFloat(CVAR_GET_FLOAT(s_cornerClearanceName), 0.0f, 48.0f);
}

static void PrintJumpSettings(void)
{
	const swnav::JumpSettings s = ReadJumpSettings();
	ALERT(at_console, "[NavMesh Jump] max_distance %.1f, velocity %.1f, links %d\\n",
		s.maxDiscoveryDistance, s.jumpVelocity, g_navMesh.JumpLinkCount());
	ALERT(at_console, "[NavMesh Jump] push_enabled %d\\n",
		ClampNavMeshInt(CVAR_GET_FLOAT(s_jumpPushEnabledName), 0, 1));
}

static void PrintNavMeshSettings(void)
{
	const swnav::BuildSettings s = ReadNavMeshBuildSettings();
	ALERT(at_console, "[NavMesh] generator %s (npc_navmesh 0=off, 1=legacy Recast, 2=direct BSP floors), debug mode %d (1=walkable, 2=crouch, 3=both), radius %.0f, max_beams %d\n",
		s.generatorMode == 2 ? "direct BSP" : "Recast",
		ClampNavMeshInt(CVAR_GET_FLOAT(s_debugName), 1, 3),
		ClampNavMeshFloat(CVAR_GET_FLOAT(s_debugRadiusName), 64.0f, 4096.0f),
		ClampNavMeshInt(CVAR_GET_FLOAT(s_debugMaxBeamsName), 24, 128));
	if (s.generatorMode == 2)
	{
		ALERT(at_console, "[NavMesh] direct BSP: solid brush entities add walkable faces and clip floors through their occupied volumes; trigger-only breakables remain obstacles; damageable breakables are ignored. No hull filtering.\n");
		ALERT(at_console, "[NavMesh] bsp_max_slope %.1f degrees\n", s.maxSlope);
		ALERT(at_console, "[NavMesh] bsp_vertex_tolerance %.4f, bsp_edge_tolerance %.4f, bsp_obstacle_padding %.1f\n",
			s.bspVertexTolerance, s.bspEdgeTolerance, s.bspObstaclePadding);
		ALERT(at_console, "[NavMesh] bsp_merge_passes %d, bsp_max_polygon_vertices %d (3=finest, 8=largest)\n",
			s.bspMergePasses, s.bspMaxPolygonVertices);
		ALERT(at_console, "[NavMesh] bsp_crouch %d, cell_size %.1f (larger=faster/coarser), hull_radius %.1f, clearance %.1f..%.1f\n",
			s.bspCrouchEnabled, s.bspCrouchCellSize, s.bspCrouchHullRadius,
			s.bspCrouchMinClearance, s.bspCrouchMaxClearance);
		ALERT(at_console, "[NavMesh] bsp_crouch_max_samples %d, bsp_crouch_max_checks %d\n",
			s.bspCrouchMaxSamples, s.bspCrouchMaxCandidateChecks);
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
	PrintJumpSettings();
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
	SetNavMeshPresetValue(s_bspMaxPolygonVerticesName, 8.0f);
	ALERT(at_console, "[NavMesh] Precise direct BSP preset applied. Run npc_navmesh_generate to rebuild.\n");
}

static void ApplyBspFastPreset(void)
{
	SetNavMeshPresetValue(s_bspVertexToleranceName, 0.125f);
	SetNavMeshPresetValue(s_bspEdgeToleranceName, 0.25f);
	SetNavMeshPresetValue(s_bspMergePassesName, 4.0f);
	SetNavMeshPresetValue(s_bspMaxPolygonVerticesName, 8.0f);
	SetNavMeshPresetValue(s_bspCrouchCellSizeName, 32.0f);
	SetNavMeshPresetValue(s_bspCrouchMaxSamplesName, 100000.0f);
	SetNavMeshPresetValue(s_bspCrouchMaxChecksName, 1000000.0f);
	ALERT(at_console, "[NavMesh] Fast direct BSP preset applied (crouch state unchanged). Run npc_navmesh_generate to rebuild.\n");
}

void NavMeshReset(void)
{
	if (CVAR_GET_POINTER(s_cvarName) == null)
		CVAR_REGISTER(&s_cvar);
	if (CVAR_GET_POINTER(s_debugName) == null)
		CVAR_REGISTER(&s_debugCvar);
	if (CVAR_GET_POINTER(s_debugRadiusName) == null)
		CVAR_REGISTER(&s_debugRadiusCvar);
	if (CVAR_GET_POINTER(s_debugMaxBeamsName) == null)
		CVAR_REGISTER(&s_debugMaxBeamsCvar);
	// Recast-only stand/crouch clearance cvars are archived and not registered.
	if (CVAR_GET_POINTER(s_cornerClearanceName) == null)
		CVAR_REGISTER(&s_cornerClearanceCvar);
	if (CVAR_GET_POINTER(s_directChaseDistanceName) == null)
		CVAR_REGISTER(&s_directChaseDistanceCvar);

	// Recast cvars remain in source for later reactivation, but are intentionally
	// not registered in the console while NavMesh 2 is the active generator.
	if (CVAR_GET_POINTER(s_bspMaxSlopeName) == null) CVAR_REGISTER(&s_bspMaxSlopeCvar);
	if (CVAR_GET_POINTER(s_bspVertexToleranceName) == null) CVAR_REGISTER(&s_bspVertexToleranceCvar);
	if (CVAR_GET_POINTER(s_bspEdgeToleranceName) == null) CVAR_REGISTER(&s_bspEdgeToleranceCvar);
	if (CVAR_GET_POINTER(s_bspObstaclePaddingName) == null) CVAR_REGISTER(&s_bspObstaclePaddingCvar);
	if (CVAR_GET_POINTER(s_bspFloatDistanceName) == null) CVAR_REGISTER(&s_bspFloatDistanceCvar);
	if (CVAR_GET_POINTER(s_bspMergePassesName) == null) CVAR_REGISTER(&s_bspMergePassesCvar);
	if (CVAR_GET_POINTER(s_bspMaxPolygonVerticesName) == null) CVAR_REGISTER(&s_bspMaxPolygonVerticesCvar);
	if (CVAR_GET_POINTER(s_bspCrouchEnabledName) == null) CVAR_REGISTER(&s_bspCrouchEnabledCvar);
	if (CVAR_GET_POINTER(s_bspCrouchCellSizeName) == null) CVAR_REGISTER(&s_bspCrouchCellSizeCvar);
	if (CVAR_GET_POINTER(s_bspCrouchHullRadiusName) == null) CVAR_REGISTER(&s_bspCrouchHullRadiusCvar);
	if (CVAR_GET_POINTER(s_bspCrouchMinClearanceName) == null) CVAR_REGISTER(&s_bspCrouchMinClearanceCvar);
	if (CVAR_GET_POINTER(s_bspCrouchMaxClearanceName) == null) CVAR_REGISTER(&s_bspCrouchMaxClearanceCvar);
	if (CVAR_GET_POINTER(s_bspCrouchMaxSamplesName) == null) CVAR_REGISTER(&s_bspCrouchMaxSamplesCvar);
	if (CVAR_GET_POINTER(s_bspCrouchMaxChecksName) == null) CVAR_REGISTER(&s_bspCrouchMaxChecksCvar);

#define REGISTER_JUMP_CVAR(symbol) if (CVAR_GET_POINTER(symbol##Name) == null) CVAR_REGISTER(&symbol##Cvar)
	REGISTER_JUMP_CVAR(s_jumpMaxDiscoveryDistance);
	REGISTER_JUMP_CVAR(s_jumpVelocity);
	REGISTER_JUMP_CVAR(s_jumpPushEnabled);
#undef REGISTER_JUMP_CVAR
	g_navMesh.SetJumpSettings(ReadJumpSettings());

	if (!s_commandsRegistered)
	{
		g_engfuncs.pfnAddServerCommand(s_generateCommand, ForceNavMeshGeneration);
		g_engfuncs.pfnAddServerCommand(s_settingsCommand, PrintNavMeshSettings);
		g_engfuncs.pfnAddServerCommand(s_jumpRebuildCommand, RebuildJumpLinksCommand);
		g_engfuncs.pfnAddServerCommand(s_dumpCommand, DumpNavMeshDebugCommand);
		g_engfuncs.pfnAddServerCommand(s_markCommand, MarkSelectedNavMeshPolygon);
		g_engfuncs.pfnAddServerCommand(s_clearMarkersCommand, ClearNavMeshMarkers);
		// Legacy Recast presets stay implemented but are not exposed as console commands.
		g_engfuncs.pfnAddServerCommand(s_bspPrecisePresetCommand, ApplyBspPrecisePreset);
		g_engfuncs.pfnAddServerCommand(s_bspFastPresetCommand, ApplyBspFastPreset);
		s_commandsRegistered = true;
	}

	g_navMesh.Clear();
	s_navMeshMarkers.clear();
	s_nextNavMeshMarkerId = 1;
	s_selectedDebugPolygon = -1;
	s_buildTried = false;
	s_nextDrawTime = 0.0f;
	s_activeNavMeshMode = -1;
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

struct StaticJumpArcContext
{
	float gravity;
	float jumpVelocity;
	float maxHumanSpeed;
	float sampleSpacing;
	float hullOffset;
};

static bool TraceHumanJumpArc(const swnav::Point &takeoff,
	const swnav::Point &landing, float horizontalSpeed,
	const StaticJumpArcContext &settings)
{
	const float dx = landing.x - takeoff.x;
	const float dy = landing.y - takeoff.y;
	const float distance = sqrtf(dx * dx + dy * dy);
	const float height = landing.z - takeoff.z;
	const float discriminant = settings.jumpVelocity * settings.jumpVelocity -
		2.0f * settings.gravity * height;
	if (distance <= 0.01f || discriminant < 0.0f ||
		horizontalSpeed <= 0.0f || settings.sampleSpacing <= 0.0f)
		return false;

	const float flightTime = (settings.jumpVelocity + sqrtf(discriminant)) /
		settings.gravity;
	if (flightTime <= 0.0f ||
		fabsf(horizontalSpeed * flightTime - distance) > 2.0f)
		return false;

	const float directionX = dx / distance;
	const float directionY = dy / distance;
	const int steps = static_cast<int>(ceilf(distance / settings.sampleSpacing));
	Vector previous(takeoff.x, takeoff.y, takeoff.z + settings.hullOffset);
	TraceResult trace;
	TraceHull(previous, previous, ignore_monsters, human_hull, null, &trace);
	if (trace.fStartSolid || trace.fAllSolid)
		return false;

	for (int step = 1; step <= steps; step++)
	{
		const float time = flightTime * static_cast<float>(step) / steps;
		const Vector current(
			takeoff.x + directionX * horizontalSpeed * time,
			takeoff.y + directionY * horizontalSpeed * time,
			takeoff.z + settings.jumpVelocity * time -
				0.5f * settings.gravity * time * time + settings.hullOffset);
		TraceHull(previous, current, ignore_monsters, human_hull, null, &trace);
		if (trace.fStartSolid || trace.fAllSolid || trace.flFraction < 0.999f)
			return false;
		previous = current;
	}

	// The landing must leave a standing-human hull free of static geometry.
	TraceHull(previous, previous, ignore_monsters, human_hull, null, &trace);
	return !trace.fStartSolid && !trace.fAllSolid;
}

static bool ValidateStaticJumpArc(const swnav::Point &takeoff,
	const swnav::Point &landing, float horizontalSpeed, void *context)
{
	const StaticJumpArcContext *settings = static_cast<const StaticJumpArcContext *>(context);
	if (!settings || settings->gravity <= 1.0f || settings->jumpVelocity <= 0.0f ||
		horizontalSpeed <= 0.0f || settings->sampleSpacing <= 0.0f)
		return false;

	const float height = landing.z - takeoff.z;
	const float dx = landing.x - takeoff.x;
	const float dy = landing.y - takeoff.y;
	const float distance = sqrtf(dx * dx + dy * dy);
	const float jumpVelocity = settings->jumpVelocity;
	const float gravity = settings->gravity;
	if (distance <= 0.01f ||
		!swnav::jump_detail::IsHumanJumpReachable(height, distance,
			jumpVelocity, gravity, settings->maxHumanSpeed) ||
		// A landing must also be reachable back to the takeoff area. This
		// removes one-way drops into pockets a normal player cannot leave.
		!swnav::jump_detail::IsHumanJumpReachable(-height, distance,
			jumpVelocity, gravity, settings->maxHumanSpeed))
		return false;

	const float forwardDiscriminant = jumpVelocity * jumpVelocity - 2.0f * gravity * height;
	const float reverseDiscriminant = jumpVelocity * jumpVelocity + 2.0f * gravity * height;
	if (forwardDiscriminant < 0.0f || reverseDiscriminant < 0.0f)
		return false;
	const float forwardTime = (jumpVelocity + sqrtf(forwardDiscriminant)) / gravity;
	const float reverseTime = (jumpVelocity + sqrtf(reverseDiscriminant)) / gravity;
	if (forwardTime <= 0.0f || reverseTime <= 0.0f ||
		fabsf(horizontalSpeed * forwardTime - distance) > 2.0f)
		return false;

	// Check the standing-human hull in both directions. A route that can be
	// entered but not escaped is not a valid generated human jump.
	return TraceHumanJumpArc(takeoff, landing, distance / forwardTime, *settings) &&
		TraceHumanJumpArc(landing, takeoff, distance / reverseTime, *settings);
}

static int FilterStaticJumpLinks(void)
{
	const swnav::JumpSettings jump = ReadJumpSettings();
	StaticJumpArcContext context;
	context.gravity = CVAR_GET_FLOAT("sv_gravity");
	context.jumpVelocity = jump.jumpVelocity;
	context.maxHumanSpeed = CVAR_GET_FLOAT("sv_maxspeed");
	if (context.maxHumanSpeed < 100.0f || context.maxHumanSpeed > 600.0f)
		context.maxHumanSpeed = 320.0f;
	context.sampleSpacing = jump.arcSampleSpacing;
	context.hullOffset = jump.arcHullOffset;
	if (context.gravity <= 1.0f) return 0;
	return g_navMesh.FilterJumpLinks(context.jumpVelocity, context.gravity, ValidateStaticJumpArc, &context);
}

static void BuildForCurrentMap(bool forceBuild = false)
{
	g_navMesh.SetJumpSettings(ReadJumpSettings());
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

	s_navMeshCarveDebugPoints.clear();
	swnav::BuildSettings settings = ReadNavMeshBuildSettings();
	if (forceBuild && settings.generatorMode == 2 && CVAR_GET_FLOAT(s_debugName) >= 0.5f)
		settings.carveDebugVisitor = CollectNavMeshCarveDebugPoint;

	if (!forceBuild)
	{
		if (g_navMesh.Load(navPath, settings))
		{
			const int jumpLinks = FilterStaticJumpLinks();
			LogToFile("[NavMesh] Loaded %s: %d polygons (%s, crouch regions %d, safe jump links %d)",
				navPath, g_navMesh.PolyCount(), settings.generatorMode == 2 ? "direct BSP" : "Recast",
				g_navMesh.CrouchRegionCount(), jumpLinks);
		}
		else
		{
			LogToFile("[NavMesh] No compatible cached mesh for %s. Automatic generation is disabled; run npc_navmesh_generate to build it.",
				STRING(gpGlobals->mapname));
		}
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
		s_navMeshCarveDebugPoints.clear();
		LogToFile("[NavMesh] Build failed for %s: %s", bspPath, error);
		ALERT(at_console, "[NavMesh] Build failed: %s\n", error);
		return;
	}

	if (settings.generatorMode == 2)
	{
		const swnav::BuildStats &stats = g_navMesh.GetBuildStats();
		const unsigned int accounted = stats.directMeshMilliseconds + stats.crouchOverlayMilliseconds;
		const unsigned int other = stats.totalBuildMilliseconds > accounted ?
			stats.totalBuildMilliseconds - accounted : 0;
		ALERT(at_console, "[NavMesh] Build cost: total %u ms; BSP mesh %u ms; BSP parse/other %u ms.\n",
			stats.totalBuildMilliseconds, stats.directMeshMilliseconds, other);
		ALERT(at_console, "[NavMesh] Input: %d vertices, %d triangles -> %d nav polygons.\n",
			stats.sourceVertexCount, stats.sourceTriangleCount, stats.navPolygonCount);
		if (!stats.crouchEnabled)
			ALERT(at_console, "[NavMesh] Crouch overlay disabled.\n");
		else
			ALERT(at_console, "[NavMesh] Crouch: %u ms; %d ceilings, %d cell samples, %d ceiling checks, %d regions%s.\n",
				stats.crouchOverlayMilliseconds, stats.crouchCeilingCount, stats.crouchSampleCount,
				stats.crouchCandidateCheckCount, stats.crouchRegionCount,
				stats.crouchAbortReason ? " (aborted by work/safety limit)" : "");
		if (stats.crouchAbortReason)
		{
			const char *reason = "unknown";
			switch (stats.crouchAbortReason)
			{
			case 1: reason = "too many ceiling triangles"; break;
			case 2: reason = "too many very large ceiling footprints"; break;
			case 3: reason = "ceiling spatial-grid reference limit"; break;
			case 4: reason = "Detour tile unavailable"; break;
			case 5: reason = "crouch cell-sample budget"; break;
			case 6: reason = "crouch ceiling-check budget"; break;
			case 7: reason = "crouch region limit"; break;
			}
			ALERT(at_console, "[NavMesh] Crouch overlay skipped: %s. Navmesh itself is still valid.\n", reason);
		}
	}
	if (settings.generatorMode == 2)
	{
		// Direct BSP polygons are enabled during mesh creation. Do not run a
		// second collision-hull pass that discards narrow gaps or crevasses.
		const int jumpLinks = FilterStaticJumpLinks();
		if (g_navMesh.Save(navPath, settings))
			LogToFile("[NavMesh] Built and saved %s: %d polygons (direct BSP, %d safe jump links)",
				navPath, g_navMesh.PolyCount(), jumpLinks);
		else
			LogToFile("[NavMesh] Built direct BSP mesh (%d polygons, %d safe jump links) but could not save %s",
				g_navMesh.PolyCount(), jumpLinks, navPath);
		return;
	}

	const int removed = g_navMesh.Validate(HullFits);
	g_navMesh.RebuildJumpLinks();
	const int jumpLinks = FilterStaticJumpLinks();
	if (g_navMesh.Save(navPath, settings))
		LogToFile("[NavMesh] Built and saved %s: %d polygons, %d blocked, %d safe jump links (Recast, slope %.1f)",
			navPath, g_navMesh.PolyCount(), removed, jumpLinks, settings.maxSlope);
	else
		LogToFile("[NavMesh] Built %s but could not save %s: %d polygons, %d blocked",
			bspPath, navPath, g_navMesh.PolyCount(), removed);
}

static void RebuildJumpLinksCommand(void)
{
	if (!g_navMesh.IsLoaded())
	{
		ALERT(at_console, "[NavMesh] No navmesh is loaded; cannot rebuild jump links.\n");
		return;
	}
	g_navMesh.SetJumpSettings(ReadJumpSettings());
	g_navMesh.RebuildJumpLinks();
	const int links = FilterStaticJumpLinks();
	LogToFile("[NavMesh] Rebuilt jump links: %d safe links", links);
	ALERT(at_console, "[NavMesh] Rebuilt jump links: %d safe links.\n", links);
}


static int QuantizeNavMeshDumpCoordinate(float value)
{
	const float scaled = value * 16.0f;
	return static_cast<int>(scaled >= 0.0f ? scaled + 0.5f : scaled - 0.5f);
}

static void MarkSelectedNavMeshPolygon(void)
{
	if (!g_navMesh.IsLoaded() || s_selectedDebugPolygon < 0 ||
		CVAR_GET_FLOAT(s_debugName) < 0.5f || !IsValidPlayer(g_hostEntity))
	{
		ALERT(at_console, "[NavMesh] Aim at a selected polygon with npc_navmesh_debug enabled before marking.\n");
		return;
	}
	if (s_navMeshMarkers.size() >= NAVMESH_MAX_MARKERS)
	{
		ALERT(at_console, "[NavMesh] Marker limit reached (%d). Clear markers before adding more.\n", NAVMESH_MAX_MARKERS);
		return;
	}
	NavMeshPolygonMarker marker;
	marker.id = s_nextNavMeshMarkerId++;
	marker.polygonIndex = s_selectedDebugPolygon;
	marker.position = s_selectedDebugPosition;
	s_navMeshMarkers.push_back(marker);
	ALERT(at_console, "[NavMesh] marker_%d -> polygon #%d at %.1f %.1f %.1f\n",
		marker.id, marker.polygonIndex + 1,
		marker.position.x, marker.position.y, marker.position.z);
}

static void ClearNavMeshMarkers(void)
{
	const int removed = static_cast<int>(s_navMeshMarkers.size());
	s_navMeshMarkers.clear();
	s_nextNavMeshMarkerId = 1;
	ALERT(at_console, "[NavMesh] Cleared %d polygon markers.\n", removed);
}

static void DumpNavMeshDebugCommand(void)
{
	if (!g_navMesh.IsLoaded())
	{
		ALERT(at_console, "[NavMesh] No navmesh is loaded; cannot export debug geometry.\n");
		return;
	}
	if (s_navMeshMarkers.empty())
	{
		ALERT(at_console, "[NavMesh] Mark one or more polygons with npc_navmesh_mark before dumping.\n");
		return;
	}
	char gameDir[MAX_PATH] = "";
	(*g_engfuncs.pfnGetGameDir)(gameDir);
	if (!gameDir[0])
	{
		ALERT(at_console, "[NavMesh] Cannot resolve game directory.\n");
		return;
	}

	char navDirectory[MAX_PATH], outputPath[MAX_PATH], bspPath[128];
	_snprintf(navDirectory, sizeof(navDirectory) - 1, "%s\\addons\\sypb\\waypoints", gameDir);
	navDirectory[sizeof(navDirectory) - 1] = 0;
	_snprintf(outputPath, sizeof(outputPath) - 1, "%s\\%s.navmesh.txt",
		navDirectory, STRING(gpGlobals->mapname));
	outputPath[sizeof(outputPath) - 1] = 0;
	_snprintf(bspPath, sizeof(bspPath) - 1, "maps/%s.bsp", STRING(gpGlobals->mapname));
	bspPath[sizeof(bspPath) - 1] = 0;
	char addonsPath[MAX_PATH], sypbPath[MAX_PATH];
	_snprintf(addonsPath, sizeof(addonsPath) - 1, "%s\\addons", gameDir);
	_snprintf(sypbPath, sizeof(sypbPath) - 1, "%s\\addons\\sypb", gameDir);
	CreateDirectoryA(addonsPath, null);
	CreateDirectoryA(sypbPath, null);
	CreateDirectoryA(navDirectory, null);

	int bspSize = 0;
	unsigned char *bsp = LOAD_FILE_FOR_ME(bspPath, &bspSize);
	if (!bsp)
	{
		ALERT(at_console, "[NavMesh] Cannot read %s.\n", bspPath);
		return;
	}
	int wallCount = 0, obstacleCount = 0;
	char error[160] = "";
	const swnav::BuildSettings settings = ReadNavMeshBuildSettings();
	std::vector<int> markerPolygons;
	markerPolygons.reserve(s_navMeshMarkers.size());
	for (size_t i = 0; i < s_navMeshMarkers.size(); i++)
		markerPolygons.push_back(s_navMeshMarkers[i].polygonIndex);
	const bool saved = g_navMesh.SaveDebugText(outputPath, STRING(gpGlobals->mapname),
		bsp, bspSize, settings, &markerPolygons[0], static_cast<int>(markerPolygons.size()),
		&wallCount, &obstacleCount, error, sizeof(error));
	FREE_FILE(bsp);
	if (!saved)
	{
		ALERT(at_console, "[NavMesh] Debug export failed: %s\n", error);
		return;
	}

	FILE *file = 0;
#if defined(_MSC_VER)
	fopen_s(&file, outputPath, "ab");
#else
	file = fopen(outputPath, "ab");
#endif
	if (!file)
	{
		ALERT(at_console, "[NavMesh] Wrote geometry but could not append markers to %s.\n", outputPath);
		return;
	}
	for (size_t i = 0; i < s_navMeshMarkers.size(); i++)
	{
		const NavMeshPolygonMarker &marker = s_navMeshMarkers[i];
		if (fprintf(file, "M|marker_%d|%d|%d,%d,%d\n", marker.id,
			marker.polygonIndex, QuantizeNavMeshDumpCoordinate(marker.position.x),
			QuantizeNavMeshDumpCoordinate(marker.position.y),
			QuantizeNavMeshDumpCoordinate(marker.position.z)) < 0)
		{
			fclose(file);
			ALERT(at_console, "[NavMesh] Failed while appending markers to dump.\n");
			return;
		}
	}
	const int markerCount = static_cast<int>(s_navMeshMarkers.size());
	const int footerResult = fprintf(file, "E|%d\n", markerCount);
	const int closeResult = fclose(file);
	if (footerResult < 0 || closeResult != 0)
	{
		ALERT(at_console, "[NavMesh] Debug dump write did not complete.\n");
		return;
	}
	ALERT(at_console, "[NavMesh] Debug dump: %s\n", outputPath);
	ALERT(at_console, "[NavMesh] %d polygons, %d BSP walls, %d brush obstacles, %d crouch regions, %d jump links, %d markers.\n",
		g_navMesh.PolyCount(), wallCount, obstacleCount, g_navMesh.CrouchRegionCount(),
		g_navMesh.JumpLinkCount(), markerCount);
}

static void ForceNavMeshGeneration(void)
{
	g_navMesh.Clear();
	s_navMeshMarkers.clear();
	s_nextNavMeshMarkerId = 1;
	s_selectedDebugPolygon = -1;
	s_activeNavMeshMode = NavMeshMode();
	s_buildTried = true;
	LogToFile("[NavMesh] Forced regeneration requested for %s", STRING(gpGlobals->mapname));
	BuildForCurrentMap(true);
}

static void DrawPolygonOutline(const swnav::Point *vertices, int count,
	const Color &color, int width, float heightOffset)
{
	if (!vertices || count < 3 || count > s_debugBeamsRemaining) return;
	s_debugBeamsRemaining -= count;
	s_debugBeamsDrawn += count;
	for (int edge = 0; edge < count; edge++)
	{
		const swnav::Point &a = vertices[edge], &b = vertices[(edge + 1) % count];
		DrawLine(g_hostEntity, Vector(a.x, a.y, a.z + heightOffset),
			Vector(b.x, b.y, b.z + heightOffset), color, width, 0, 0,
			NAVMESH_DEBUG_BEAM_LIFE, LINE_SIMPLE);
	}
}
static void DrawCrouchOverlayPolygon(const swnav::Point *vertices, int count)
{
	DrawPolygonOutline(vertices, count, Color(255, 128, 0, 230), 6, 1.0f);
}
static void DrawNearbyCrouchPolygon(const swnav::Point *vertices, int count)
{
	DrawPolygonOutline(vertices, count, Color(255, 145, 0, 220), 5, 1.5f);
}
static void DrawNearbyNavMeshPolygon(const swnav::Point *vertices, int count)
{
	DrawPolygonOutline(vertices, count, Color(0, 150, 255, 210), 4, 2.0f);
}
static void DrawSelectedNavMeshPolygon(const swnav::Point *vertices, int count)
{
	DrawPolygonOutline(vertices, count, Color(0, 255, 0, 255), 9, 4.0f);
}
static void DrawMarkedNavMeshPolygon(const swnav::Point *vertices, int count)
{
	DrawPolygonOutline(vertices, count, Color(255, 40, 220, 255), 8, 7.0f);
}
static void DrawMarkedNavMeshPolygons(void)
{
	for (size_t markerIndex = 0; markerIndex < s_navMeshMarkers.size(); markerIndex++)
	{
		if (s_debugBeamsRemaining < 3) break;
		const NavMeshPolygonMarker &marker = s_navMeshMarkers[markerIndex];
		g_navMesh.VisitPolygonByIndexDetailed(marker.polygonIndex,
			marker.position, DrawMarkedNavMeshPolygon);
		if (ConsumeNavMeshDebugBeam())
			DrawSprite(g_hostEntity, Vector(marker.position.x, marker.position.y,
				marker.position.z + 10.0f), g_modelIndexDropMarker, 3, 220);
	}
}
static void DrawNavMeshConnection(const swnav::Point &from, const swnav::Point &to, bool step)
{
	if (!ConsumeNavMeshDebugBeam()) return;
	const Color color = step ? Color(255, 65, 190, 255) : Color(255, 220, 0, 255);
	DrawLine(g_hostEntity, Vector(from.x, from.y, from.z + 3.0f),
		Vector(to.x, to.y, to.z + 3.0f), color, 8, 0, 0,
		NAVMESH_DEBUG_BEAM_LIFE, LINE_SIMPLE);
}

static void DrawNavMeshJumpLink(const swnav::Point &edgeA, const swnav::Point &edgeB,
	const swnav::Point &landing)
{
	const Color jumpColor(66, 245, 158, 255);
	if (!ConsumeNavMeshDebugBeam())
		return;
	DrawLine(g_hostEntity, Vector(edgeA.x, edgeA.y, edgeA.z + 4.0f),
		Vector(edgeB.x, edgeB.y, edgeB.z + 4.0f), jumpColor, 14, 0, 0,
		NAVMESH_DEBUG_BEAM_LIFE, LINE_SIMPLE);

	if (!ConsumeNavMeshDebugBeam())
		return;
	const Vector midpoint((edgeA.x + edgeB.x) * 0.5f,
		(edgeA.y + edgeB.y) * 0.5f, (edgeA.z + edgeB.z) * 0.5f + 4.0f);
	DrawLine(g_hostEntity, midpoint,
		Vector(landing.x, landing.y, landing.z + 4.0f), jumpColor, 9, 0, 0,
		NAVMESH_DEBUG_BEAM_LIFE, LINE_SIMPLE);
}
static void DrawDeepWaterEdge(const swnav::Point &a, const swnav::Point &b)
{
	if (s_debugBeamsRemaining <= 0) return;
	s_debugBeamsRemaining--;
	s_debugBeamsDrawn++;
	DrawLine(g_hostEntity, Vector(a.x, a.y, a.z + 2.0f), Vector(b.x, b.y, b.z + 2.0f),
		Color(255, 0, 0, 255), 10, 0, 0, NAVMESH_DEBUG_BEAM_LIFE, LINE_SIMPLE);
}

static void DrawAimCross(const Vector &point)
{
	const Color color(255, 255, 255, 245);
	const float size = 8.0f;
	const Vector centre(point.x, point.y, point.z + 2.0f);
	if (ConsumeNavMeshDebugBeam())
		DrawLine(g_hostEntity, centre - Vector(size, 0.0f, 0.0f),
			centre + Vector(size, 0.0f, 0.0f), color, 9, 0, 0, NAVMESH_DEBUG_BEAM_LIFE, LINE_SIMPLE);
	if (ConsumeNavMeshDebugBeam())
		DrawLine(g_hostEntity, centre - Vector(0.0f, size, 0.0f),
			centre + Vector(0.0f, size, 0.0f), color, 9, 0, 0, NAVMESH_DEBUG_BEAM_LIFE, LINE_SIMPLE);
	if (ConsumeNavMeshDebugBeam())
		DrawLine(g_hostEntity, centre - Vector(0.0f, 0.0f, size),
			centre + Vector(0.0f, 0.0f, size), color, 9, 0, 0, NAVMESH_DEBUG_BEAM_LIFE, LINE_SIMPLE);
}

static void DrawNearbyNavMeshCarveDebugPoints(const swnav::Point &centre, float radius)
{
	if (radius <= 0.0f || s_navMeshCarveDebugPoints.empty() || s_debugBeamsRemaining <= 0)
		return;

	std::vector<std::pair<float, size_t> > nearby;
	const float radiusSquared = radius * radius;
	for (size_t i = 0; i < s_navMeshCarveDebugPoints.size(); i++)
	{
		const swnav::Point &point = s_navMeshCarveDebugPoints[i];
		const float dx = point.x - centre.x;
		const float dy = point.y - centre.y;
		const float dz = point.z - centre.z;
		const float distanceSquared = dx * dx + dy * dy + dz * dz;
		if (distanceSquared <= radiusSquared)
			nearby.push_back(std::make_pair(distanceSquared, i));
	}
	std::sort(nearby.begin(), nearby.end());

	const Color carveColor(255, 0, 255, 255);
	for (size_t i = 0; i < nearby.size() && s_debugBeamsRemaining > 0; i++)
	{
		const swnav::Point &point = s_navMeshCarveDebugPoints[nearby[i].second];
		if (!ConsumeNavMeshDebugBeam())
			break;
		const Vector start(point.x, point.y, point.z + 3.0f);
		DrawLine(g_hostEntity, start, start + Vector(0.0f, 0.0f, 36.0f),
			carveColor, 14, 0, 0, NAVMESH_DEBUG_BEAM_LIFE, LINE_SIMPLE);
	}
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



static void DrawPolygonInfo(bool onPolygon, const swnav::PolygonDebugInfo &info)
{
	const int polygonId = onPolygon ? info.polygonIndex : -1;
	if (polygonId == s_lastDebugPolygon && gpGlobals->time < s_nextDebugInfoTime)
		return;

	char message[256];
	char markerLine[112] = "MARKERS:";
	for (size_t i = 0; i < s_navMeshMarkers.size() && i < 4; i++)
	{
		const NavMeshPolygonMarker &marker = s_navMeshMarkers[i];
		const size_t used = strlen(markerLine);
		_snprintf(markerLine + used, sizeof(markerLine) - used, " marker_%d=#%d",
			marker.id, marker.polygonIndex + 1);
	}
	if (onPolygon)
	{
		_snprintf(message, sizeof(message) - 1,
			"POLYGON #%d\nCONNECTED: %d\nVERTICES: %d  %s\nBEAMS: %d\n%s",
			info.polygonIndex + 1, info.connectedPolygons,
			info.vertexCount, info.crouch ? "CROUCH" : "STAND", s_debugBeamsDrawn, markerLine);
		message[sizeof(message) - 1] = 0;
	}
	else
	{
		_snprintf(message, sizeof(message) - 1,
			"NO NAVMESH POLYGON\nBEAMS: %d\n%s", s_debugBeamsDrawn, markerLine);
		message[sizeof(message) - 1] = 0;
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
			s_navMeshCarveDebugPoints.clear();
			s_navMeshMarkers.clear();
			s_nextNavMeshMarkerId = 1;
			s_selectedDebugPolygon = -1;
			s_buildTried = false;
			s_activeNavMeshMode = 0;
		}
		return;
	}

	// Changing npc_navmesh from 1 to 2 (or back) swaps generators immediately.
	if (mode != s_activeNavMeshMode)
	{
		g_navMesh.Clear();
		s_navMeshCarveDebugPoints.clear();
		s_navMeshMarkers.clear();
		s_nextNavMeshMarkerId = 1;
		s_selectedDebugPolygon = -1;
		s_buildTried = false;
		s_activeNavMeshMode = mode;
	}

	if (!s_buildTried)
	{
		s_buildTried = true;
		BuildForCurrentMap();
	}

	if (CVAR_GET_FLOAT(s_debugName) >= 0.5f &&
		s_nextDrawTime <= gpGlobals->time && IsValidPlayer(g_hostEntity))
	{
		s_nextDrawTime = gpGlobals->time + NAVMESH_DEBUG_UPDATE_INTERVAL;
		const int debugMode = ClampNavMeshInt(CVAR_GET_FLOAT(s_debugName), 1, 3);
		const float debugRadius = ClampNavMeshFloat(CVAR_GET_FLOAT(s_debugRadiusName), 64.0f, 4096.0f);
		const int maxBeams = ClampNavMeshInt(CVAR_GET_FLOAT(s_debugMaxBeamsName), 24, 128);
		s_debugBeamsRemaining = maxBeams;
		s_debugBeamsDrawn = 0;

		const Vector eye = g_hostEntity->v.origin + g_hostEntity->v.view_ofs;
		MakeVectors(g_hostEntity->v.v_angle);
		const Vector aimEnd = eye + gpGlobals->v_forward * 1000.0f;
		TraceResult tr;
		TraceLine(eye, aimEnd, ignore_monsters, ignore_glass, g_hostEntity, &tr);
		const bool traceHit = tr.flFraction < 1.0f && !tr.fStartSolid && !tr.fAllSolid;
		const Vector aimPoint = traceHit ? tr.vecEndPos : eye + gpGlobals->v_forward * 512.0f;
		const swnav::Point hitPoint = { aimPoint.x, aimPoint.y, aimPoint.z };
		DrawAimCross(aimPoint);
		DrawMarkedNavMeshPolygons();
		DrawNearbyNavMeshCarveDebugPoints(hitPoint, debugRadius);
		// Before the polygons, which would otherwise use up the beam budget.
		g_navMesh.VisitDeepWaterNear(hitPoint, debugRadius, maxBeams / 2, DrawDeepWaterEdge);

		swnav::PolygonDebugInfo polygonInfo;
		const bool showWalkable = debugMode == 1 || debugMode == 3;
		const bool showCrouch = debugMode == 2 || debugMode == 3;

		// Crouch-only mode spends all available geometry budget on orange
		// regions. Combined mode reserves room for the selected walkable polygon.
		if (showCrouch)
		{
			const int initialBudget = s_debugBeamsRemaining;
			const int selectedReserve = showWalkable ?
				(maxBeams / 3 > 8 ? maxBeams / 3 : 8) : 0;
			const int crouchBudget = initialBudget > selectedReserve ?
				initialBudget - selectedReserve : initialBudget;
			s_debugBeamsRemaining = crouchBudget;

			g_navMesh.VisitCrouchPolygonsNear(hitPoint, debugRadius,
				g_navMesh.CrouchRegionCount(), DrawCrouchOverlayPolygon);
			g_navMesh.VisitPolygonsNear(hitPoint, debugRadius, maxBeams * 2,
				-1, 1, DrawNearbyCrouchPolygon);

			const int crouchUsed = crouchBudget - s_debugBeamsRemaining;
			s_debugBeamsRemaining = initialBudget - crouchUsed;
		}

		bool onNavMesh = false;
		s_selectedDebugPolygon = -1;
		if (traceHit)
		{
			// In crouch-only mode, resolve the polygon for the preserved text
			// display without spending beams on green selection or connections.
			onNavMesh = g_navMesh.VisitPolygonAtPointDetailed(
				hitPoint, polygonInfo,
				showWalkable ? DrawSelectedNavMeshPolygon : 0,
				showWalkable ? DrawNavMeshConnection : 0,
				showWalkable ? DrawNavMeshJumpLink : 0);
			if (!onNavMesh)
			{
				Vector groundPosition;
				if (GetNavMeshDebugGroundPosition(aimPoint, groundPosition))
				{
					const swnav::Point groundPoint = {
						groundPosition.x, groundPosition.y, groundPosition.z
					};
					onNavMesh = g_navMesh.VisitNearestPolygonDetailed(groundPoint,
						NavMeshDebugLineOfSight, polygonInfo,
						showWalkable ? DrawSelectedNavMeshPolygon : 0,
						showWalkable ? DrawNavMeshConnection : 0,
						showWalkable ? DrawNavMeshJumpLink : 0);
				}
			}
		}

		if (onNavMesh)
		{
			s_selectedDebugPolygon = polygonInfo.polygonIndex;
			s_selectedDebugPosition = polygonInfo.surfacePosition;
		}

		if (showWalkable)
		{
			g_navMesh.VisitPolygonsNear(hitPoint, debugRadius, maxBeams * 2,
				onNavMesh ? polygonInfo.polygonIndex : -1, 0, DrawNearbyNavMeshPolygon);
		}
		DrawPolygonInfo(onNavMesh, polygonInfo);
	}
}
