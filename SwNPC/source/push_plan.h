// Choosing where to shove whoever stands on a jump landing. Engine-independent.
#ifndef SWNPC_PUSH_PLAN_H
#define SWNPC_PUSH_PLAN_H

#include <math.h>
#include <stddef.h>
#include <vector>

namespace swpush
{
	struct Spot { float x, y; };
	struct Box { float x, y, halfX, halfY; };

	inline bool Overlaps(const Box &a, const Box &b, float gap)
	{
		return fabsf(a.x - b.x) < a.halfX + b.halfX + gap &&
			fabsf(a.y - b.y) < a.halfY + b.halfY + gap;
	}

	// Spots that take 'body' off 'landing', nearest first, away from it before
	// any other direction.
	inline void Candidates(const Box &body, const Box &landing, float clearance,
		float step, float radius, int attempts, std::vector<Spot> &out)
	{
		out.clear();
		float awayX = body.x - landing.x, awayY = body.y - landing.y;
		const float length = sqrtf(awayX * awayX + awayY * awayY);
		if (length > 0.01f) { awayX /= length; awayY /= length; }
		const float d = 0.70710678f;
		const float dirX[9] = { awayX, 1, -1, 0, 0, d, -d, d, -d };
		const float dirY[9] = { awayY, 0, 0, 1, -1, d, d, -d, -d };
		for (int attempt = 0; attempt < attempts; attempt++)
		{
			const float x = dirX[attempt % 9], y = dirY[attempt % 9];
			const float extra = clearance + (attempt / 9) * step;
			if ((fabsf(x) < 0.001f && fabsf(y) < 0.001f) || extra > clearance + radius)
				continue;
			// Distance along this direction until the boxes part on either axis.
			float needed = 1.0e30f;
			if (fabsf(x) > 0.001f)
				needed = (body.halfX + landing.halfX + (x > 0 ? landing.x - body.x : body.x - landing.x)) / fabsf(x);
			if (fabsf(y) > 0.001f)
			{
				const float alongY = (body.halfY + landing.halfY +
					(y > 0 ? landing.y - body.y : body.y - landing.y)) / fabsf(y);
				if (alongY < needed) needed = alongY;
			}
			const Spot spot = { body.x + x * (needed + extra), body.y + y * (needed + extra) };
			out.push_back(spot);
		}
	}

	// True if there is floor under the middle and corners of the body all the
	// way from 'from' to 'to'. floor(x, y) probes one point.
	template <class Floor> bool SupportedPath(const Spot &from, const Spot &to,
		float halfX, float halfY, Floor floor)
	{
		const float dx = to.x - from.x, dy = to.y - from.y;
		const int steps = static_cast<int>(sqrtf(dx * dx + dy * dy) / 8.0f) + 1;
		const float cornerX = halfX - 4.0f, cornerY = halfY - 4.0f;
		for (int i = 1; i <= steps; i++)
		{
			const float x = from.x + dx * i / steps, y = from.y + dy * i / steps;
			// Where the body already stands may overhang; the far end may not.
			if (!floor(x, y))
				return false;
			if (i == steps && (!floor(x - cornerX, y - cornerY) || !floor(x + cornerX, y - cornerY) ||
				!floor(x - cornerX, y + cornerY) || !floor(x + cornerX, y + cornerY)))
				return false;
		}
		return true;
	}

	namespace detail
	{
		inline bool Place(const std::vector<Box> &bodies, const std::vector<std::vector<Spot> > &options,
			std::vector<Spot> &chosen, size_t index, int &budget)
		{
			if (index == bodies.size())
				return true;
			for (size_t i = 0; i < options[index].size() && budget > 0; i++, budget--)
			{
				const Box here = { options[index][i].x, options[index][i].y,
					bodies[index].halfX, bodies[index].halfY };
				bool free = true;
				for (size_t j = 0; free && j < index; j++)
				{
					const Box there = { chosen[j].x, chosen[j].y, bodies[j].halfX, bodies[j].halfY };
					free = !Overlaps(here, there, 2.0f);
				}
				if (!free)
					continue;
				chosen[index] = options[index][i];
				if (Place(bodies, options, chosen, index + 1, budget))
					return true;
			}
			return false;
		}
	}

	// Gives every body its own safe spot, or fails without a partial answer.
	inline bool Assign(const std::vector<Box> &bodies,
		const std::vector<std::vector<Spot> > &options, std::vector<Spot> &chosen)
	{
		chosen.assign(bodies.size(), Spot());
		int budget = 4000;
		return detail::Place(bodies, options, chosen, 0, budget);
	}

	// Stops someone outside the area from walking into it, keeping any motion
	// along its side. True if the velocity was changed.
	inline bool Block(const Box &area, const Box &body, float &vx, float &vy)
	{
		if (Overlaps(area, body, 0.0f))
			return false; // Already in: steer out instead.
		const Box next = { body.x + vx * 0.1f, body.y + vy * 0.1f, body.halfX, body.halfY };
		if (!Overlaps(area, next, 0.0f))
			return false;
		bool changed = false;
		if (fabsf(body.x - area.x) >= body.halfX + area.halfX && (area.x - body.x) * vx > 0.0f)
		{
			vx = 0.0f;
			changed = true;
		}
		if (fabsf(body.y - area.y) >= body.halfY + area.halfY && (area.y - body.y) * vy > 0.0f)
		{
			vy = 0.0f;
			changed = true;
		}
		return changed;
	}

	// A spot chosen earlier is stale once the area covers it, or the player has
	// moved so that going there would mean crossing the area.
	inline bool SpotStillGood(const Box &area, const Box &body, const Spot &spot)
	{
		const Box there = { spot.x, spot.y, body.halfX, body.halfY };
		return !Overlaps(area, there, 0.0f) &&
			(spot.x - body.x) * (body.x - area.x) + (spot.y - body.y) * (body.y - area.y) >= 0.0f;
	}

	// Horizontal velocity for one player command; true once the spot is reached.
	inline bool Steer(const Spot &at, const Spot &to, float strength, float &vx, float &vy)
	{
		const float dx = to.x - at.x, dy = to.y - at.y;
		const float distance = sqrtf(dx * dx + dy * dy);
		vx = vy = 0.0f;
		if (distance < 4.0f)
			return true;
		// Ease off near the spot so momentum does not carry the player past it.
		float speed = distance * 10.0f;
		if (speed > strength) speed = strength;
		if (speed < 60.0f) speed = 60.0f;
		vx = dx / distance * speed;
		vy = dy / distance * speed;
		return false;
	}
}

#endif
