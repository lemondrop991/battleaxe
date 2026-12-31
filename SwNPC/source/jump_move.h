// State for a committed, standard standing jump. Engine-independent for tests.
#ifndef SWNPC_JUMP_MOVE_H
#define SWNPC_JUMP_MOVE_H

#include "navmesh/NavMesh.h"
#include <math.h>

namespace swjump
{
	struct State
	{
		bool active;
		bool launched;
		bool landingPushed;
		bool walk; // A gap narrow enough to walk over: no leap.
		swnav::Point takeoff, landing, goal;
		float horizontalSpeed;
		float deadline;
	};

	enum Result { KEEP, LANDED, CANCEL };

	inline Result Update(const State &state, const swnav::Point &foot,
		bool grounded, float verticalVelocity, const swnav::Point &goal, float time)
	{
		if (!state.active)
			return CANCEL;

		// Never tear down a jump after launch. The NPC must reach a floor first.
		if (state.launched && state.walk)
		{
			const float dx = foot.x - state.landing.x;
			const float dy = foot.y - state.landing.y;
			if (grounded && fabsf(foot.z - state.landing.z) <= 18.0f &&
				dx * dx + dy * dy < 16.0f * 16.0f)
				return LANDED;
			return time > state.deadline ? CANCEL : KEEP;
		}
		if (state.launched)
		{
			if (!grounded || verticalVelocity > 0.1f)
				return KEEP;
			const float dx = foot.x - state.landing.x;
			const float dy = foot.y - state.landing.y;
			if (fabsf(foot.z - state.landing.z) <= 12.0f &&
				dx * dx + dy * dy < 32.0f * 32.0f)
				return LANDED;
			return CANCEL;
		}

		if (!grounded)
			return CANCEL;
		if (time > state.deadline)
			return CANCEL;
		const float dx = goal.x - state.goal.x;
		const float dy = goal.y - state.goal.y;
		const float dz = goal.z - state.goal.z;
		if (dx * dx + dy * dy + dz * dz > 96.0f * 96.0f)
			return CANCEL;
		return KEEP;
	}
}

#endif
