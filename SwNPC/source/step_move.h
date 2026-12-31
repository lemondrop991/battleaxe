// Stepping up onto low obstacles. MOVETYPE_PUSHSTEP never does this itself:
// the engine only slides along what it hits, and a head-on hit leaves the
// velocity at zero.
//
// No engine dependencies, so it can be tested outside the game.
#ifndef SWNPC_STEP_MOVE_H
#define SWNPC_STEP_MOVE_H

namespace swstep
{
	// Keep the archived mover's small margin above GoldSrc's usual 18-unit
	// step height; bridge and navmesh surfaces may be 20 units apart.
	const float STEP_HEIGHT = 20.0f;
	// How far onto the lip one step goes. Small, so that on stairs with short
	// treads the probe does not reach the riser after next.
	const float STEP_FORWARD = 4.0f;

	// Unsupported horizontal movement is legal only after an explicit route
	// commitment (a validated short-gap crossing or a planned drop).
	inline bool CanContinueWithoutSupport(bool wasGrounded, bool hasSupport,
		bool committedGapOrDrop)
	{
		return !wasGrounded || hasSupport || committedGapOrDrop;
	}

	struct Hit
	{
		float fraction;
		bool startSolid;
		bool brush;		// hit the world or a brush entity
		float normalZ;
		float end[3];
	};

	// trace(from, to) sweeps the mover's own hull and returns a Hit.
	// (dirX, dirY) is the unit direction the mover wants to go. On success out
	// is the origin standing on top of the obstacle.
	template <class Trace>
	bool StepUp(Trace &trace, const float *origin, float dirX, float dirY, float *out,
		float forwardDistance = STEP_FORWARD)
	{
		if (forwardDistance <= 0.0f)
			return false;

		const float ahead[3] = { origin[0] + dirX * forwardDistance, origin[1] + dirY * forwardDistance, origin[2] };

		// Only when something solid and too steep to slide up is in the way.
		const Hit flat = trace(origin, ahead);
		if (flat.startSolid || flat.fraction >= 1.0f || !flat.brush || flat.normalZ > 0.7f)
			return false;

		// Only from the ground, never in mid-air.
		const float below[3] = { origin[0], origin[1], origin[2] - 2.0f };
		const Hit ground = trace(origin, below);
		if (ground.startSolid || ground.fraction >= 1.0f)
			return false;

		// Up (as far as the ceiling allows), forward, and back down.
		const float above[3] = { origin[0], origin[1], origin[2] + STEP_HEIGHT };
		const Hit up = trace(origin, above);
		if (up.startSolid)
			return false;

		const float raised[3] = { ahead[0], ahead[1], up.end[2] };
		const Hit over = trace(up.end, raised);
		if (over.startSolid || over.fraction < 1.0f)
			return false;

		const Hit down = trace(raised, ahead);
		if (down.startSolid || down.fraction >= 1.0f || down.normalZ <= 0.7f || down.end[2] - origin[2] <= 0.1f)
			return false;

		out[0] = down.end[0];
		out[1] = down.end[1];
		out[2] = down.end[2];
		return true;
	}
}

#endif
