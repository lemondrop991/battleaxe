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
		swnav::Point takeoff, landing, goal;
		float horizontalSpeed;
		float deadline;
		float launchTime;
	};

	enum Result { KEEP, LANDED, CANCEL };

	inline Result Update(const State &state, const swnav::Point &foot,
		bool grounded, float verticalVelocity, const swnav::Point &goal, float time)
	{
		if (!state.active)
			return CANCEL;

		// A committed jump is not cancelled by target motion or a slightly
		// inaccurate landing point. Replan from the actual floor after touchdown.
		if (state.launched)
		{
			if (!grounded || verticalVelocity > 0.1f)
				return time > state.deadline + 5.0f ? CANCEL : KEEP;
			if (time < state.launchTime + 0.15f)
				return KEEP;
			return LANDED;
		}

		if (!grounded)
			return CANCEL;
		if (time > state.deadline)
			return CANCEL;
		// The path is committed through takeoff and landing. A moving target
		// must not invalidate the approach every time the NPC thinks; the
		// following route is refreshed once this jump has completed.
		(void)goal;
		return KEEP;
	}

	inline bool CalculateHorizontalSpeed(const swnav::Point &takeoff,
		const swnav::Point &landing, float jumpVelocity, float gravity,
		float maxSpeed, float &horizontalSpeed, float &flightTime)
	{
		const float dx = landing.x - takeoff.x;
		const float dy = landing.y - takeoff.y;
		const float distance = sqrtf(dx * dx + dy * dy);
		const float height = landing.z - takeoff.z;
		const float discriminant = jumpVelocity * jumpVelocity - 2.0f * gravity * height;
		if (distance <= 0.01f || jumpVelocity <= 0.0f || gravity <= 0.0f ||
			maxSpeed <= 0.0f || discriminant < 0.0f)
			return false;
		flightTime = (jumpVelocity + sqrtf(discriminant)) / gravity;
		if (flightTime <= 0.0f)
			return false;
		horizontalSpeed = distance / flightTime;
		return horizontalSpeed * 1.05f <= maxSpeed;
	}
}

#endif
