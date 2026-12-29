// Navigation mesh built from a GoldSrc BSP. No engine dependencies, so it can be
// tested outside the game. All positions are GoldSrc coordinates (Z up) and are
// floor (foot) positions.
#ifndef SWNPC_NAVMESH_H
#define SWNPC_NAVMESH_H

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
	};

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
		float bspObstaclePadding; // Expand trigger-only breakable footprints to keep NPC origins clear.
		int bspMergePasses; // More passes produce fewer, larger coplanar polygons.
		int bspMaxPolygonVertices; // 3..6; lower values keep the mesh more finely divided.
		int bspStandHull; // GoldSrc TraceHull preset: 0=point, 1=human, 2=large, 3=head.
		int bspCrouchHull; // GoldSrc TraceHull preset: 0=point, 1=human, 2=large, 3=head.
		float bspHullFloorOffset; // Raise the bottom of the test hull above the sampled floor.

		BuildSettings(void) :
			generatorMode(1), standClearance(0.0f), crouchClearance(0.0f), cellSize(0.0f), cellHeight(4.0f), maxSlope(46.0f), filterLedgeEdges(0), edgeSupportOverhang(16.0f),
			maxGridCells(2000000), regionMinArea(0), regionMergeArea(0),
			contourMaxError(1.3f), contourMaxEdgeLength(256.0f),
			detailSampleDistance(0.0f), detailSampleMaxError(4.0f),
			gapFillMaxDistance(56.0f), gapFillMaxSearchCells(28),
			bspVertexTolerance(0.0625f), bspEdgeTolerance(0.125f), bspObstaclePadding(16.0f),
			bspMergePasses(12), bspMaxPolygonVertices(6), bspStandHull(1), bspCrouchHull(3),
			bspHullFloorOffset(2.0f) {}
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
		bool IsLoaded(void) const { return m_query != 0; }
		int PolyCount(void) const;

		// Returns the number of points written, 0 if there is no path. partial is
		// set when the path stops short of the goal.
		int FindPath(const Point &start, const Point &goal, PathPoint *out, int maxPoints, float cornerClearance, bool *partial) const;
		bool RandomPointAround(const Point &centre, float radius, Point &out) const;
		bool ProjectPoint(const Point &position, Point &out, float horizontalRange, float verticalRange) const;

		// Disables every polygon whose centre fails the test. Returns how many.
		typedef bool (*PointTest)(const Point &floor, bool crouch);
		int Validate(PointTest test);

		// Direct-geometry validation: return 0=blocked, 1=stand, 2=crouch.
		// supportLiftScale is the per-unit slope correction; the classifier applies
		// the selected GoldSrc hull's horizontal half-width.
		typedef unsigned char (*PointClassifier)(const Point &floor, float supportLiftScale);
		int Classify(PointClassifier classifier, int *crouchCount);
		int ClassifyBatch(PointClassifier classifier, int startPoly, int maxPolys,
			int *removedCount, int *crouchCount);

		typedef void (*EdgeVisitor)(const Point &a, const Point &b, bool crouch);
		typedef bool (*PolygonVisibilityTest)(const Point &from, const Point &to);
		void VisitEdgesNear(const Point &centre, float radius, int maxEdges, EdgeVisitor visit) const;
		// Select the highest active polygon directly beneath a world trace point
		// (5 units above, at most 120 units below), like ZBot's GetNavArea.
		bool VisitPolygonAtPoint(const Point &position, PolygonDebugInfo &info, EdgeVisitor visit) const;
		// Fallback matching ZBot's GetNearestNavArea: nearest visible polygon from
		// a ground position, with visibility supplied by the game engine.
		bool VisitNearestPolygon(const Point &groundPosition, PolygonVisibilityTest visible,
			PolygonDebugInfo &info, EdgeVisitor visit) const;

	private:
		NavMesh(const NavMesh &);
		NavMesh &operator=(const NavMesh &);

		dtNavMesh *m_mesh;
		dtNavMeshQuery *m_query;
	};
}

#endif
