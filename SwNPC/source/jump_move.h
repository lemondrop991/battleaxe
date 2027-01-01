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

	// A 32 unit wide player falls into anything wider than this.
	const float MAX_STRIDE_GAP = 30.0f;

	// True only if the straight line has no opening a player could fall into.
	// floor(x, y, z, found) looks for ground within a step of height z under
	// one point, returning false for a miss and setting 'found' to its height.
	template <class Floor>
	bool CanStride(const swnav::Point &from, const swnav::Point &to, Floor floor,
		float maximumGap = MAX_STRIDE_GAP)
	{
		const float dx = to.x - from.x, dy = to.y - from.y;
		const float distance = sqrtf(dx * dx + dy * dy);
		const int steps = static_cast<int>(ceilf(distance / 2.0f));
		float height = from.z, lastGround = 0.0f;
		if (steps < 1 || !floor(from.x, from.y, height, height))
			return false;
		for (int i = 1; i <= steps; i++)
		{
			float found = height;
			if (!floor(from.x + dx * i / steps, from.y + dy * i / steps, height, found))
				continue;
			if (distance * i / steps - lastGround > maximumGap)
				return false;
			lastGround = distance * i / steps;
			height = found;
		}
		// The far end must be ground, at the expected level.
		return distance - lastGround < 0.5f && fabsf(height - to.z) <= 18.0f;
	}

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
			// Give up at once if the NPC ended up down in the gap.
			if (grounded && foot.z < state.landing.z - 36.0f && foot.z < state.takeoff.z - 36.0f)
				return CANCEL;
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
		// The path is committed through takeoff and landing. A moving target
		// must not invalidate the approach every time the NPC thinks; the
		// following route is refreshed once this jump has completed.
		(void)goal;
		return KEEP;
	}
}

#endif
