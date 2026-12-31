// State of an NPC committed to walking off a ledge. Engine-independent.
#ifndef SWNPC_DROP_MOVE_H
#define SWNPC_DROP_MOVE_H

#include "navmesh/NavMesh.h"

namespace swdrop
{
	struct State
	{
		bool active;
		bool leaving; // Takeoff reached; heading over the edge.
		swnav::Point takeoff, edge, landing, goal;
		float deadline;
	};

	enum Result { KEEP, LANDED, CANCEL };

	// Decides whether the planned route must be kept. Never ends a drop mid-air.
	inline Result Update(const State &state, const swnav::Point &foot, bool grounded,
		float verticalVelocity, const swnav::Point &goal, float time)
	{
		if (!grounded || verticalVelocity < -0.1f)
			return KEEP;
		if (state.leaving && foot.z < state.takeoff.z - 17.0f)
			return LANDED;
		if (time > state.deadline)
			return CANCEL;
		const float x = goal.x - state.goal.x, y = goal.y - state.goal.y, z = goal.z - state.goal.z;
		if (!state.leaving && x * x + y * y + z * z > 96.0f * 96.0f)
			return CANCEL; // The target moved before the NPC committed to the fall.
		return KEEP;
	}
}

#endif
