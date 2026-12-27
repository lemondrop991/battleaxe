# SwNPC pathfinding overhaul: handoff

For an AI (or person) picking this up. Written 2026-12-27.

## The task

The owner wants to replace SwNPC's pathfinding rather than keep patching it.
SwNPC is an AMXX/Metamod NPC module for GoldSrc (CS 1.6), forked from SyPB's swnpc.

**Status: the owner approved the Recast/Detour design. A first implementation
is in, off by default (`swnpc_navmesh 0`). It has NOT been built with MSVC or run
in game. Next step: the owner builds and tests it.**

## Implemented

- `SwNPC/thirdparty/recastnavigation/`: unmodified Recast and Detour (zlib).
- `SwNPC/source/navmesh/`: engine-free BSP30 reader, navmesh build and queries.
- `SwNPC/source/navmesh_game.cpp`: cvar, map load, clip brush check, debug view.
- `NPC::NavigateByMesh` in `npc_ai.cpp`: used when direct chase is not possible.
  Falls back to waypoints on ladders or when there is no complete path.
- `SwNPC/tests/run_navmesh_test.sh`: synthetic-map tests. Run after changes.

`swnpc_navmesh`: 0 off, 1 on, 2 on and draw the mesh near the host (blue standing,
orange crouching). The result of the build is written to the SwNPC log.

Differences from the plan below: the navigator and locomotion layers (phases 1
and 2) were not split out; the mesh plugs into `NavigateToEntity` instead.

Known gaps: no off-mesh links (ladders, jumps, drops); doors are treated as
open; the clip brush check only tests polygon centres; waypoints are still
required for the module to run and for wandering and goal natives; no crowd
avoidance; the build runs on the game thread, so it hitches once per map.

## Working rules

- Repo: https://github.com/Lembarkii/swnpc
- Work only on branch `npc-class-registration`. Ignore all other branches.
- Scope is `SwNPC/`. `SyPB_BOT/` is the bot DLL (`sypb.dll`) that SwNPC loads.
- The source uses CRLF line endings in places. Preserve each file's endings.
- Make small commits that each leave the module working.
- Never report in-game behaviour as tested unless someone ran it.

## Current code

| File | Contents |
|---|---|
| `SwNPC/source/npc_ai.cpp` | AI, enemy choice, `MoveAction`, `NavigateToEntity`, `IsDirectPathClear`, A*, waypoint following, stuck handling |
| `SwNPC/source/waypoint.cpp` | Copy of SyPB's graph, Floyd-Warshall distance and path matrices |
| `SwNPC/source/sypbload.cpp` | Functions imported from `sypb.dll` (waypoints, entity actions, waypoint index cache) |
| `SwNPC/source/npc_control.cpp` | NPC list, classes, API setters |
| `SwNPC/source/api.cpp` | AMXX natives |

Movement: NPCs are `info_target` entities using `MOVETYPE_PUSHSTEP`
(`MOVETYPE_FLY` on ladders). Each think (0.1s, longer on dedicated servers or
with over 32 NPCs) sets `pev->velocity`. `MoveAction` climbs steps by writing
`pev->origin.z` directly.

## Recent fixes (not tested in game unless noted)

1. `9bcfbbb`: re-anchor after direct chase, stop a two-waypoint loop, face the
   direction of travel. The owner then reported: stuck in sparse waypoint areas,
   direct chase dropping out in clear sight, and no direct chase at long range.
2. `7e55507`: stepped hull walk test for direct chase (4096 units, cached 0.3s),
   route end chosen by closeness to the target. No result reported yet.

## Why replace it

- Quality depends on hand-placed waypoints. Sparse areas behave badly.
- Route state is spread over `m_currentWaypointIndex`, `m_navNode`,
  `m_goalWaypoint`, `m_oldNavIndex` and a cache inside `sypb.dll`, which can
  disagree.
- Routes follow node to node, with no smoothing.
- Target choice, path planning and movement are mixed together.

## Design: Recast and Detour

[recastnavigation](https://github.com/recastnavigation/recastnavigation): zlib
licence, C++98, no dependencies. `Recast` builds a navmesh from level
triangles, `Detour` queries it, `DetourCrowd` steers many agents.

Layers, each usable without knowing the others' internals:

1. **Goal selection** (existing AI): says where to go.
2. **Navigator**: `FindPath(from, to)` returns corner points with a type
   (walk, crouch, jump, ladder).
3. **Locomotion**: the only code that writes velocity, angles and movetype.

### Phases

| # | Work | Done when |
|---|---|---|
| 0 | Owner builds the current branch and records a few repeatable test spots | Baseline behaviour is written down |
| 1 | Put a navigator interface in front of the existing waypoint code | Behaviour is unchanged |
| 2 | Move all movement into one locomotion class | Stairs, slopes and stopping work |
| 3 | Read the map BSP, build a navmesh with Recast, draw it in game | Mesh matches walkable floor on 3 maps |
| 4 | Detour navigator with straight-path corners, chosen by a cvar | NPCs chase across a map with no waypoint file |
| 5 | Off-mesh links for ladders, jumps and drops; crouch areas | Test spots with each pass |
| 6 | Crowd avoidance, performance work, remove waypoint navigation | 32 NPCs at acceptable server FPS |

Starting agent values, to be tuned: radius 16, height 72, max climb 17,
max slope 45 degrees.

### Traps

- **Coordinates:** GoldSrc is Z-up, Recast is Y-up. Convert at one boundary and
  check triangle winding.
- **Clip brushes** are in the collision hulls but not in the rendered faces.
  A mesh built from faces can cross them. Validate the mesh with `TraceHull`
  after loading, or build from the clip hull.
- **Brush entities:** doors, breakables and `func_wall` are separate BSP models.
  `func_illusionary` is not solid. Ladders need off-mesh links.
- **Build:** the module is a 32-bit Windows DLL (`SwNPC.vcxproj`, Win32,
  toolsets v143 and v140_xp).
- **Waypoints are used beyond movement:** enemy distance, target/enemy switching
  in `FindEnemy`, crouch and ladder detection, random wandering.
- **Public natives:** `swnpc_npc_set_goal_waypoint`,
  `swnpc_npc_get_goal_waypoint` and the waypoint data native expose indices.
  Ask the owner before changing or removing them.
- **SyPB link:** removing waypoints does not remove the need for `sypb.dll`.
  `SetEntityAction` still tells bots that NPCs exist.
- **Licensing:** no LICENSE file was found at the repo root. Check the upstream
  terms before adding or copying third-party code.

## Alternatives considered

- **Keep waypoints, add path smoothing:** least work, still needs good waypoints.
- **CS `.nav` meshes (as in Condition Zero bots, reimplemented in
  ReGameDLL_CS):** made for this engine, but needs a `.nav` file per map and
  porting code with its own licence terms.

## Syntax check without Visual Studio

Not a real build, only catches compile errors. From `SwNPC/`:

```
i686-w64-mingw32-g++ -fsyntax-only -fpermissive -w -I. -Isource \
  -Isdk/engine -Isdk/common -Ipm_shared -Isdk/sdk -Isdk/pm_shared source/npc_ai.cpp
```

## Prompt to paste into a new AI session

> Read `docs/PATHFINDING_HANDOFF.md` on branch `npc-class-registration` of
> https://github.com/Lembarkii/swnpc. Check it against the current code, tell me
> what has changed. Continue from the status
> section and my test results. Update the document's
> status after each phase.
