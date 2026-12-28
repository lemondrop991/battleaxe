// Offline test of source/step_move.h against solid boxes. From SwNPC/:
//   g++ tests/step_test.cpp -o step_test && ./step_test
#include "../source/step_move.h"

#include <math.h>
#include <stdio.h>
#include <vector>

struct Box { float mins[3], maxs[3]; };

struct World
{
	std::vector<Box> boxes;

	void Add(float x0, float y0, float z0, float x1, float y1, float z1)
	{
		const Box box = { { x0, y0, z0 }, { x1, y1, z1 } };
		boxes.push_back(box);
	}

	// Sweeps a standing hull, stopping 1/32 short of a hit like the engine.
	swstep::Hit operator()(const float *a, const float *b) const
	{
		const float half[3] = { 16, 16, 36 };
		swstep::Hit hit = { 1.0f, false, false, 0.0f, { 0, 0, 0 } };
		for (size_t i = 0; i < boxes.size(); i++)
		{
			float enter = -1e30f, leave = 1e30f, gap = 0;
			int axis = -1;
			bool inside = true, miss = false;
			for (int k = 0; k < 3; k++)
			{
				const float lo = boxes[i].mins[k] - half[k], hi = boxes[i].maxs[k] + half[k], d = b[k] - a[k];
				if (a[k] <= lo || a[k] >= hi)
					inside = false;
				if (fabsf(d) < 1e-6f)
				{
					miss = miss || a[k] <= lo || a[k] >= hi;
					continue;
				}
				const float t0 = ((d > 0 ? lo : hi) - a[k]) / d, t1 = ((d > 0 ? hi : lo) - a[k]) / d;
				if (t0 > enter)
				{
					enter = t0;
					axis = k;
					gap = 0.03125f / fabsf(d);
				}
				if (t1 < leave)
					leave = t1;
			}
			if (inside)
				hit.startSolid = true;
			else if (!miss && enter < leave && enter >= -gap && enter < hit.fraction + gap)
			{
				const float f = enter - gap > 0 ? enter - gap : 0;
				if (f < hit.fraction)
				{
					hit.fraction = f;
					hit.brush = true;
					hit.normalZ = axis == 2 && b[2] < a[2] ? 1.0f : 0.0f;
				}
			}
		}
		for (int k = 0; k < 3; k++)
			hit.end[k] = a[k] + (b[k] - a[k]) * hit.fraction;
		return hit;
	}
};

static int failures = 0;

static void Check(bool ok, const char *what)
{
	printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		failures++;
}

// Walks +x at 250 units/s the way the game does: a step check before physics,
// then a PUSHSTEP move, which stops dead against a face. Returns the final x.
static float Walk(World &world, bool stepping, float &z)
{
	float origin[3] = { -100.0f, 0.0f, 36.03125f }, velocity = 0;
	for (int frame = 0; frame < 200; frame++)
	{
		if (frame % 10 == 0)	// think: the AI sets the velocity
			velocity = 250.0f;

		float out[3];
		if (stepping && swstep::StepUp(world, origin, 1.0f, 0.0f, out))
		{
			origin[0] = out[0];
			origin[2] = out[2];
			velocity = 250.0f;
		}

		const float to[3] = { origin[0] + velocity * 0.01f, 0.0f, origin[2] };
		const swstep::Hit move = world(origin, to);
		origin[0] = move.end[0];
		if (move.fraction < 1.0f)
			velocity = 0;

		// Gravity, simplified: rest on whatever is below.
		const float down[3] = { origin[0], 0.0f, origin[2] - 64.0f };
		origin[2] = world(origin, down).end[2];
	}
	z = origin[2] - 36.0f;
	return origin[0];
}

static World Floor(void)
{
	World world;
	world.Add(-512, -256, -16, 512, 256, 0);
	return world;
}

int main()
{
	float z;
	const float heights[] = { 1, 4, 8, 16, 18, 20 };
	for (size_t i = 0; i < sizeof(heights) / sizeof(heights[0]); i++)
	{
		World world = Floor();
		world.Add(0, -256, 0, 512, 256, heights[i]);
		char what[64];
		const float x = Walk(world, true, z);
		snprintf(what, sizeof(what), "%.0f unit plank: climbed", heights[i]);
		Check(x > 200 && fabsf(z - heights[i]) < 0.2f, what);
	}
	{
		World world = Floor();
		world.Add(0, -256, 0, 512, 256, 8);
		Check(Walk(world, false, z) < -15.9f, "without stepping: stuck on an 8 unit plank");
	}
	{
		World world = Floor();
		world.Add(0, -256, 0, 512, 256, 24);
		Check(Walk(world, true, z) < -15.9f, "24 units: not a step");
	}
	{
		World world = Floor();
		for (int i = 0; i < 6; i++)
			world.Add(i * 8.0f, -256, 0, 512, 256, (i + 1) * 12.0f);
		const float x = Walk(world, true, z);
		Check(x > 200 && fabsf(z - 72) < 0.2f, "stairs with 8 unit treads: climbed");
	}
	{
		World world = Floor();
		world.Add(0, -256, 0, 512, 256, 8);
		world.Add(-512, -256, 76, 512, 256, 96);	// ceiling: 72 + 4
		Check(Walk(world, true, z) < -15.9f, "no headroom on the plank: stays put");
	}

	{
		World world = Floor();
		world.Add(0, -256, 0, 512, 256, 8);
		const float origin[3] = { -17.0f, 0.0f, 36.03125f };
		float out[3] = { 0.0f, 0.0f, 0.0f };
		const bool stepped = swstep::StepUp(world, origin, 1.0f, 0.0f, out, 2.0f);
		Check(stepped && out[2] > origin[2] + 0.1f,
			"variable two-unit noclip substep climbs a brush lip");
	}
	printf(failures ? "%d FAILED\n" : "all passed\n", failures);
	return failures ? 1 : 0;
}
