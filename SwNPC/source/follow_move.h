// Keeping an NPC's real trajectory as wide as its route. The mover is a square
// hull that the engine slides along whatever it touches, its velocity only
// changes when it thinks, and a corner cut by a few units catches it.
//
// No engine dependencies, so it can be tested outside the game.
#ifndef SWNPC_FOLLOW_MOVE_H
#define SWNPC_FOLLOW_MOVE_H

#include <math.h>

namespace swfollow
{
	const float ARRIVE_RADIUS = 4.0f;	// On the waypoint.
	const float NEAR_RADIUS = 10.0f;	// Close enough, if the way on is clear.
	const float PASSED_RADIUS = 24.0f;	// Overshot, if the way on is clear.
	const float MIN_TURN_SPEED = 60.0f;

	// Direct chase is a short-range grounded shortcut, never a substitute for
	// navigation to a different floor or through an obstructed sight line.
	inline bool DirectChaseAllowed(bool visible, bool npcGrounded, bool targetGrounded,
		float distance, float maximumDistance, float groundDelta, float maxStepHeight)
	{
		return visible && npcGrounded && targetGrounded &&
			maximumDistance > 0.0f && distance >= 0.0f && distance <= maximumDistance &&
			fabsf(groundDelta) <= maxStepHeight + 0.5f;
	}

	// True if strips 'margin' to either side of the line are as clear as the
	// line itself. sweep(fromX, fromY, toX, toY) moves the mover's hull and
	// returns false if it touches anything.
	template <class Sweep>
	bool SidesClear(float fromX, float fromY, float toX, float toY, float margin, Sweep sweep)
	{
		const float dx = toX - fromX, dy = toY - fromY;
		const float length = sqrtf(dx * dx + dy * dy);
		if (margin <= 0.0f || length < 0.01f)
			return true;
		const float sideX = -dy / length * margin, sideY = dx / length * margin;
		return sweep(fromX + sideX, fromY + sideY, toX + sideX, toY + sideY) &&
			sweep(fromX - sideX, fromY - sideY, toX - sideX, toY - sideY);
	}

	// Whether to turn from the current waypoint toward the next one. Turning
	// early cuts the corner, so the hull must get there from where it now is.
	template <class Sweep>
	bool WaypointReached(float x, float y, float previousX, float previousY,
		float currentX, float currentY, float nextX, float nextY, Sweep sweep)
	{
		const float dx = x - currentX, dy = y - currentY;
		const float distance = sqrtf(dx * dx + dy * dy);
		if (distance < ARRIVE_RADIUS)
			return true;
		const bool passed = dx * (currentX - previousX) + dy * (currentY - previousY) > 0.0f;
		return (distance < NEAR_RADIUS || (passed && distance < PASSED_RADIUS)) &&
			sweep(x, y, nextX, nextY);
	}

	// Whether the route bends enough at 'current' to be worth slowing for.
	inline bool IsTurn(float previousX, float previousY, float currentX, float currentY,
		float nextX, float nextY)
	{
		const float ax = currentX - previousX, ay = currentY - previousY;
		const float bx = nextX - currentX, by = nextY - currentY;
		const float lengths = sqrtf((ax * ax + ay * ay) * (bx * bx + by * by));
		return lengths > 0.01f && ax * bx + ay * by < 0.94f * lengths;
	}

	// Fast enough to reach the turn by the next think and no faster.
	inline float TurnSpeed(float distance, float thinkInterval, float maxSpeed)
	{
		if (thinkInterval <= 0.0f)
			return maxSpeed;
		float speed = distance / thinkInterval;
		if (speed < MIN_TURN_SPEED)
			speed = MIN_TURN_SPEED;
		return speed < maxSpeed ? speed : maxSpeed;
	}
}

#endif