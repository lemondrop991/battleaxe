// Small, allocation-free graph used only for local collision detours.
// The engine supplies the nodes and collision-tested edges at runtime.
#ifndef SWNPC_LOCAL_DETOUR_H
#define SWNPC_LOCAL_DETOUR_H

#include <float.h>
#include <math.h>

namespace swlocal
{
	enum { MAX_NODES = 12 };

	struct Node
	{
		float x, y, z;
	};

	struct Graph
	{
		Node nodes[MAX_NODES];
		float costs[MAX_NODES][MAX_NODES];
		bool connected[MAX_NODES][MAX_NODES];
		int count;

		Graph(void) : count(0)
		{
			for (int i = 0; i < MAX_NODES; i++)
				for (int j = 0; j < MAX_NODES; j++)
				{
					costs[i][j] = 0.0f;
					connected[i][j] = false;
				}
		}
	};

	inline int AddNode(Graph &graph, const Node &node)
	{
		if (graph.count >= MAX_NODES)
			return -1;
		const int index = graph.count++;
		graph.nodes[index] = node;
		return index;
	}

	inline bool AddConnection(Graph &graph, int a, int b)
	{
		if (a < 0 || b < 0 || a >= graph.count || b >= graph.count || a == b)
			return false;
		const float dx = graph.nodes[b].x - graph.nodes[a].x;
		const float dy = graph.nodes[b].y - graph.nodes[a].y;
		const float dz = graph.nodes[b].z - graph.nodes[a].z;
		const float cost = sqrtf(dx * dx + dy * dy + dz * dz);
		if (cost <= 0.001f)
			return false;
		graph.connected[a][b] = graph.connected[b][a] = true;
		graph.costs[a][b] = graph.costs[b][a] = cost;
		return true;
	}

	// Dijkstra over the tiny, already collision-validated local graph.
	// Returns node count in path (including start and goal), or zero.
	inline int FindShortestPath(const Graph &graph, int start, int goal,
		int *path, int maxPath)
	{
		if (!path || maxPath < 2 || start < 0 || goal < 0 ||
			start >= graph.count || goal >= graph.count || start == goal)
			return 0;

		float distance[MAX_NODES];
		int previous[MAX_NODES];
		bool visited[MAX_NODES];
		for (int i = 0; i < graph.count; i++)
		{
			distance[i] = FLT_MAX;
			previous[i] = -1;
			visited[i] = false;
		}
		distance[start] = 0.0f;

		for (int iteration = 0; iteration < graph.count; iteration++)
		{
			int current = -1;
			float best = FLT_MAX;
			for (int i = 0; i < graph.count; i++)
				if (!visited[i] && distance[i] < best)
				{
					best = distance[i];
					current = i;
				}
			if (current < 0 || current == goal)
				break;

			visited[current] = true;
			for (int next = 0; next < graph.count; next++)
			{
				if (!graph.connected[current][next] || visited[next])
					continue;
				const float candidate = distance[current] + graph.costs[current][next];
				if (candidate < distance[next])
				{
					distance[next] = candidate;
					previous[next] = current;
				}
			}
		}

		if (previous[goal] < 0)
			return 0;

		int reversed[MAX_NODES];
		int count = 0;
		for (int at = goal; at >= 0 && count < MAX_NODES; at = previous[at])
		{
			reversed[count++] = at;
			if (at == start)
				break;
		}
		if (count < 2 || reversed[count - 1] != start || count > maxPath)
			return 0;

		for (int i = 0; i < count; i++)
			path[i] = reversed[count - 1 - i];
		return count;
	}
}

#endif
