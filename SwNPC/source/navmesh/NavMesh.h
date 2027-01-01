// Navigation mesh built from a GoldSrc BSP. No engine dependencies, so it can be
// tested outside the game. All positions are GoldSrc coordinates (Z up) and are
// floor (foot) positions.
#ifndef SWNPC_NAVMESH_H
#define SWNPC_NAVMESH_H

#include <algorithm>
#include <math.h>
#include <vector>

class dtNavMesh;
class dtNavMeshQuery;

namespace swnav
{
	struct Point
	{
		float x, y, z;
	};

	struct PathPoint
	{
		Point pos;
		bool crouch;
		bool drop; // Runtime-only landing waypoint; the NPC must touch down before advancing.
		bool jump; // Runtime-only landing waypoint; the NPC must complete the jump before advancing.
	};

	// Lightweight Detour-style corridor state. Polygon references are stored
	// as 64-bit values so this public header does not depend on Detour typedefs.
	// The NPC feeds actual engine positions back through UpdatePathCorridor().
	struct PathCorridor
	{
		enum { MAX_POLYGONS = 256 };
		unsigned long long polygons[MAX_POLYGONS];
		int count;
		bool partial;
		Point position;
		Point target;

		PathCorridor(void) : count(0), partial(false)
		{
			for (int i = 0; i < MAX_POLYGONS; i++)
				polygons[i] = 0;
			position.x = position.y = position.z = 0.0f;
			target.x = target.y = target.z = 0.0f;
		}

		void Reset(void)
		{
			count = 0;
			partial = false;
			position.x = position.y = position.z = 0.0f;
			target.x = target.y = target.z = 0.0f;
		}
	};

	typedef bool (*DropLandingTest)(const Point &edge, const Point &outward,
		Point &landing, void *context);
	typedef bool (*JumpArcTest)(const Point &takeoff, const Point &landing,
		float horizontalSpeed, void *context);
	struct JumpLinkInfo
	{
		int sourcePolygonIndex;
		int sourceEdgeIndex;
		Point edgeA, edgeB;
		Point takeoff, landing;
		float horizontalDistance;
	};

	namespace jump_detail
	{
		// Collect source plus every polygon reachable through maxDepth ordinary
		// Detour connections. Jump links inside this neighbourhood are redundant.
		template <class Ref, class NeighborProvider>
		void CollectConnectionNeighborhood(Ref source, int maxDepth,
			NeighborProvider neighbors, std::vector<Ref> &out)
		{
			struct Pending
			{
				Ref ref;
				int depth;
			};

			out.clear();
			if (maxDepth < 0)
				maxDepth = 0;
			std::vector<Pending> pending;
			pending.reserve(64);
			out.reserve(64);
			Pending first;
			first.ref = source;
			first.depth = 0;
			pending.push_back(first);
			out.push_back(source);

			for (size_t cursor = 0; cursor < pending.size(); cursor++)
			{
				const Pending current = pending[cursor];
				if (current.depth >= maxDepth)
					continue;

				std::vector<Ref> adjacent;
				neighbors(current.ref, adjacent);
				for (size_t i = 0; i < adjacent.size(); i++)
				{
					if (std::find(out.begin(), out.end(), adjacent[i]) != out.end())
						continue;
					out.push_back(adjacent[i]);
					Pending next;
					next.ref = adjacent[i];
					next.depth = current.depth + 1;
					pending.push_back(next);
				}
			}
		}

		// A link is human-reachable only when its ballistic flight and horizontal
		// speed fit the server's normal player movement cap.
		inline bool IsHumanJumpReachable(float heightDelta, float horizontalDistance,
			float jumpVelocity, float gravity, float maxHumanSpeed)
		{
			if (horizontalDistance <= 0.0f || jumpVelocity <= 0.0f ||
				gravity <= 0.0f || maxHumanSpeed <= 0.0f)
				return false;
			const float discriminant = jumpVelocity * jumpVelocity -
				2.0f * gravity * heightDelta;
			if (discriminant < 0.0f)
				return false;
			const float flightTime = (jumpVelocity + sqrtf(discriminant)) / gravity;
			if (flightTime <= 0.0f)
				return false;
			return horizontalDistance / flightTime * 1.05f <= maxHumanSpeed;
		}
	}

	struct JumpInfo
	{
		bool used;
		int sourcePolygonIndex;
		int sourceEdgeIndex;
		Point edgeA, edgeB, takeoff, landing;
		float horizontalSpeed;
		float flightTime;
		float routeLength;
	};

	struct JumpSearchDiagnostics
	{
		int totalLinks, candidateLinks;
		int speedRejected, approachRejected, landingRejected;
		int routeRejected, otherRejected, accepted;
		float highestRequiredSpeed;
		JumpSearchDiagnostics(void) :
			totalLinks(0), candidateLinks(0),
			speedRejected(0), approachRejected(0), landingRejected(0),
			routeRejected(0), otherRejected(0), accepted(0),
			highestRequiredSpeed(0.0f) {}
	};

	struct JumpSettings
	{
		float minEdgeLength, minDistance, maxDiscoveryDistance;
		float takeoffInset, landingInset, edgeSampleSpacing;
		float probeStartDistance, probeStep, routeSaving;
		float jumpVelocity, arcSampleSpacing, arcHullOffset;
		float takeoffEdgeClearance, landingEdgeClearance;
		float takeoffProbeHorizontal, takeoffProbeVertical;
		float landingProbeHorizontal, landingProbeVertical;
		float minHorizontalSpeed, speedScale;
		int maxLinks, maxRouteCandidates;
		JumpSettings(void) :
			minEdgeLength(24.0f), minDistance(72.0f), maxDiscoveryDistance(320.0f),
			takeoffInset(18.0f), landingInset(20.0f), edgeSampleSpacing(8.0f),
			probeStartDistance(40.0f), probeStep(8.0f), routeSaving(8.0f),
			jumpVelocity(270.0f), arcSampleSpacing(20.0f), arcHullOffset(38.0f),
			takeoffEdgeClearance(12.0f), landingEdgeClearance(20.0f),
			takeoffProbeHorizontal(8.0f), takeoffProbeVertical(6.0f),
			landingProbeHorizontal(12.0f), landingProbeVertical(48.0f),
			minHorizontalSpeed(0.0f), speedScale(1.0f), maxLinks(16384), maxRouteCandidates(16) {}
	};

	typedef void (*JumpLinkVisitor)(const Point &edgeA, const Point &edgeB,
		const Point &landing);

	struct PolygonDebugInfo
	{
		int polygonIndex;
		int vertexCount;
		int connectedPolygons;
		bool crouch;
		Point surfacePosition; // Selected navmesh surface position beneath or nearest the world hit.
	};

	// Legacy Recast generation controls. Kept in the API but not registered
	// in the game console while NavMesh 2 is the active generator.
	typedef void (*CarveDebugVisitor)(const Point &centre);

	struct BuildSettings
	{
		int generatorMode; // 1=Recast heightfield, 2=direct BSP floor geometry.
		float standClearance;
		float crouchClearance;
		float cellSize; // 0 selects automatic horizontal resolution.
		float cellHeight; // Vertical raster resolution in world units.
		float maxSlope;
		int filterLedgeEdges; // 0 keeps floor edges; movement hull support decides if they are usable.
		float edgeSupportOverhang; // Extends valid NPC origins beyond supporting floor edges.
		int maxGridCells;
		int regionMinArea;
		int regionMergeArea;
		float contourMaxError;
		float contourMaxEdgeLength; // 0 disables the edge-length limit.
		float detailSampleDistance; // 0 selects six raster cells.
		float detailSampleMaxError;
		float gapFillMaxDistance;
		int gapFillMaxSearchCells;

		// Direct BSP generator controls. All distances are GoldSrc units.
		float bspVertexTolerance; // Quantization width for welding near-coincident source vertices.
		float bspEdgeTolerance; // Maximum perpendicular separation when matching partial edges.
		float bspObstaclePadding; // Extra clearance beyond the exact NPC-hull expansion for brush-model obstacles
		float bspFloatDistance; // Vertical projection reach for raised faces and nearby worldspawn undersides.
		int bspMergePasses; // More passes produce fewer, larger coplanar polygons.
		int bspMaxPolygonVertices; // 3..8; lower values keep the mesh more finely divided.
		int bspCrouchEnabled;
		float bspCrouchCellSize;
		float bspCrouchHullRadius;
		float bspCrouchMinClearance;
		float bspCrouchMaxClearance;
		int bspCrouchMaxSamples;
		int bspCrouchMaxCandidateChecks;
		CarveDebugVisitor carveDebugVisitor; // Optional callback for actual removed floor regions.

		BuildSettings(void) :
			generatorMode(1), standClearance(0.0f), crouchClearance(0.0f), cellSize(0.0f), cellHeight(4.0f), maxSlope(46.0f), filterLedgeEdges(0), edgeSupportOverhang(16.0f),
			maxGridCells(2000000), regionMinArea(0), regionMergeArea(0),
			contourMaxError(1.3f), contourMaxEdgeLength(256.0f),
			detailSampleDistance(0.0f), detailSampleMaxError(4.0f),
			gapFillMaxDistance(56.0f), gapFillMaxSearchCells(28),
			bspVertexTolerance(0.0625f), bspEdgeTolerance(0.125f), bspObstaclePadding(0.0f), bspFloatDistance(5.0f),
			bspMergePasses(12), bspMaxPolygonVertices(8),
			bspCrouchEnabled(1), bspCrouchCellSize(16.0f), bspCrouchHullRadius(20.0f),
			bspCrouchMinClearance(36.0f), bspCrouchMaxClearance(72.0f),
			bspCrouchMaxSamples(1000000), bspCrouchMaxCandidateChecks(10000000), carveDebugVisitor(0) {}
	};

	struct BuildStats
	{
		unsigned int totalBuildMilliseconds;
		unsigned int directMeshMilliseconds;
		unsigned int crouchOverlayMilliseconds;
		int sourceVertexCount;
		int sourceTriangleCount;
		int navPolygonCount;
		int crouchCeilingCount;
		int crouchSampleCount;
		int crouchCandidateCheckCount;
		int crouchRegionCount;
		int crouchAbortReason;
		bool crouchEnabled;

		BuildStats(void) : totalBuildMilliseconds(0), directMeshMilliseconds(0),
			crouchOverlayMilliseconds(0), sourceVertexCount(0), sourceTriangleCount(0),
			navPolygonCount(0), crouchCeilingCount(0), crouchSampleCount(0),
			crouchCandidateCheckCount(0), crouchRegionCount(0), crouchAbortReason(0),
			crouchEnabled(false) {}
	};

	// The drop chosen by FindRoute, if any. Lengths are in units.
	struct DropInfo
	{
		bool used;
		Point takeoff; // Last point walked to on the upper floor.
		Point edge;    // The ledge the NPC walks off.
		Point landing;
		float walkLength; // Walking route without the drop; negative if there is none.
		float dropLength; // Approach, fall and continuation.
	};

	class NavMesh
	{
	public:
		NavMesh(void);
		~NavMesh(void);

		bool Build(const unsigned char *bsp, int size, const BuildSettings &settings, char *error, int errorSize);
		bool Build(const unsigned char *bsp, int size, float standClearance, float crouchClearance, char *error, int errorSize);
		bool Build(const unsigned char *bsp, int size, char *error, int errorSize);
		bool Save(const char *path, const BuildSettings &settings) const;
		bool Load(const char *path, const BuildSettings &settings);
		bool Save(const char *path, float standClearance, float crouchClearance) const;
		bool Load(const char *path, float standClearance, float crouchClearance);
		void Clear(void);
		void SetJumpSettings(const JumpSettings &settings) { m_jumpSettings = settings; }
		bool IsLoaded(void) const { return m_query != 0; }
		int PolyCount(void) const;
		const BuildStats &GetBuildStats(void) const { return m_buildStats; }

		// Returns the number of points written, 0 if there is no path. partial is
		// set when the path stops short of the goal.
		int FindPath(const Point &start, const Point &goal, PathPoint *out, int maxPoints,
			float cornerClearance, bool *partial, PathCorridor *corridor = 0) const;
		// Reconcile the actual GoldSrc position with the retained Detour corridor.
		// Returns false when the movement left the corridor and a new A* search is needed.
		bool UpdatePathCorridor(PathCorridor &corridor, const Point &actualPosition,
			float maxDeviation = 24.0f) const;
		// FindPath that also looks for a shortcut off a ledge. landingTest
		// validates the real fall; without it only walking is considered. A drop
		// route has its takeoff followed by a waypoint flagged 'drop' at the
		// landing. No connection is stored in the mesh.
		int FindRoute(const Point &start, const Point &goal, PathPoint *out, int maxPoints,
			float cornerClearance, DropLandingTest landingTest, void *context,
			bool *partial, DropInfo *drop, PathCorridor *corridor = 0) const;
		// Jump links are a separate overlay: they never add Detour polygons or links.
		int FindJumpRoute(const Point &start, const Point &goal, PathPoint *out, int maxPoints,
			float cornerClearance, float maxSpeed, float jumpVelocity, float gravity,
			float baselineRouteLength, bool *partial, JumpInfo *jump,
			JumpSearchDiagnostics *diagnostics = 0) const;
		int JumpLinkCount(void) const { return static_cast<int>(m_jumpLinks.size()); }
		// Refresh after external polygon validation, then apply one-time static-world arc tests.
		void RebuildJumpLinks(void);
		int FilterJumpLinks(float jumpVelocity, float gravity, JumpArcTest arcTest, void *context);
		bool RandomPointAround(const Point &centre, float radius, Point &out) const;
		bool ProjectPoint(const Point &position, Point &out, float horizontalRange, float verticalRange) const;

		// Legacy Recast validator; direct BSP meshes are built active without hull pruning.
		typedef bool (*PointTest)(const Point &floor, bool crouch);
		int Validate(PointTest test);

		typedef void (*EdgeVisitor)(const Point &a, const Point &b, bool crouch);
		typedef void (*PolygonVisitor)(const Point *vertices, int count);
		typedef void (*ConnectionVisitor)(const Point &from, const Point &to, bool step);
		typedef bool (*PolygonVisibilityTest)(const Point &from, const Point &to);
		typedef void (*CrouchPolygonVisitor)(const Point *vertices, int count);
		void VisitEdgesNear(const Point &centre, float radius, int maxEdges, EdgeVisitor visit) const;
		void VisitPolygonsNear(const Point &centre, float radius, int maxPolygons,
			int excludedPolygonIndex, int areaFilter, PolygonVisitor visit) const;
		bool IsCrouchAt(const Point &position) const;
		bool IsCrouchOverlappingBounds(const Point &mins, const Point &maxs) const;
		void VisitCrouchPolygonsNear(const Point &centre, float radius,
			int maxPolygons, CrouchPolygonVisitor visit) const;
		// Outline of the surfaces over water too deep to walk in.
		typedef void (*SegmentVisitor)(const Point &a, const Point &b);
		void VisitDeepWaterNear(const Point &centre, float radius, int maxSegments, SegmentVisitor visit) const;
		int DeepWaterEdgeCount(void) const { return static_cast<int>(m_deepWater.size() / 2); }
		int CrouchRegionCount(void) const { return static_cast<int>(m_crouchPolygons.size()); }
		// Original edge visitors remain for existing callers and tests.
		bool VisitPolygonAtPoint(const Point &position, PolygonDebugInfo &info, EdgeVisitor visit) const;
		bool VisitNearestPolygon(const Point &groundPosition, PolygonVisibilityTest visible,
			PolygonDebugInfo &info, EdgeVisitor visit) const;
		// Detailed variants draw the complete selected outline and linked portals.
		bool VisitPolygonAtPointDetailed(const Point &position, PolygonDebugInfo &info,
			PolygonVisitor polygonVisit, ConnectionVisitor connectionVisit,
			JumpLinkVisitor jumpVisit = 0) const;
		bool VisitNearestPolygonDetailed(const Point &groundPosition, PolygonVisibilityTest visible,
			PolygonDebugInfo &info, PolygonVisitor polygonVisit, ConnectionVisitor connectionVisit,
			JumpLinkVisitor jumpVisit = 0) const;

	private:
		struct Route { float length; bool complete, truncated; Point start, goal, end; };
		bool MeasureRoute(const Point &start, const Point &goal, Route &route) const;
		bool HasFloorBelow(const Point &edge, const Point &outward) const;
		NavMesh(const NavMesh &);
		NavMesh &operator=(const NavMesh &);

		struct CrouchCellRef
		{
			unsigned long long key;
			int polygonIndex;
		};

		void RebuildCrouchLookup(void);

		dtNavMesh *m_mesh;
		dtNavMeshQuery *m_query;
		BuildStats m_buildStats;
		std::vector<std::vector<Point> > m_crouchPolygons;
		std::vector<CrouchCellRef> m_crouchCellRefs;
		std::vector<JumpLinkInfo> m_jumpLinks;
		std::vector<Point> m_deepWater; // Pairs of segment ends.
		JumpSettings m_jumpSettings;
	};
}

#endif
