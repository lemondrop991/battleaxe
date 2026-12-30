# Graph Report - swnpc-new  (2026-12-30)

## Corpus Check
- 167 files · ~346,768 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 77 file(s) not represented in the graph (top: .tlog 36, .sma 4, .exp 3)
- WARNING: 77 of 251 files seen (31%) have no supported extractor and are missing from this graph entirely. It may look complete while representing only part of the codebase.

## Summary
- 5620 nodes · 10578 edges · 250 communities (206 shown, 44 thin omitted)
- Extraction: 79% EXTRACTED · 21% INFERRED · 0% AMBIGUOUS · INFERRED: 2214 edges (avg confidence: 0.85)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `9b55641c`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- Bot
- entvars_s
- dtNavMesh
- NPC
- Bot::RunTask
- dtNavMeshQuery
- support.cpp
- source/amxxmodule.h
- sdk/amxxmodule.h
- Waypoint
- CBaseEntity
- basecode.cpp
- NavMesh
- NavMesh.cpp
- rcTimerLabel
- FNullEnt
- RecastAlloc.h
- Recast.cpp
- DetourCommon.h
- navigate.cpp
- api.cpp
- dtNodePool
- FNullEnt
- CBaseMonster
- DetourNavMesh.h
- RecastMesh.cpp
- Entity
- NPCControl
- rcCompactHeightfield
- source/interface.cpp
- rcCompactHeightfield
- GetEntityOrigin
- include/core.h
- engine.h
- RecastContour.cpp
- SwNPC/source/main.cpp
- RecastMeshDetail.cpp
- CBaseAnimating
- ValidateMacros_DontCallThis_Smiley
- API_TestMSG
- Engine
- ValidateMacros_DontCallThis_Smiley
- BotControl
- engine.cpp
- npc_control.cpp
- Recast.h
- npc_ai.cpp
- source/core.h
- BuildSettings
- rcContext
- Weapon
- DetourNavMeshBuilder.cpp
- CBaseToggle
- CBaseButton
- AddButtonBoundsFloor
- dtNavMeshCreateParams
- Vector
- Point
- sdk/amxxmodule.cpp
- sdk/util.h
- Map
- metamod/meta_api.h
- BuildStats
- GetRandomInt
- combat.cpp
- SyPB_API/source/base.cpp
- String
- Array
- dtFindNearestPolyQuery
- String
- Geometry
- CMultiSource
- .Build
- BOOL
- Vector
- osdep.h
- cbase.h
- cdll_int.h
- source/amxxmodule.cpp
- dtMeshHeader
- RadioList
- Client
- Tracer
- Vector
- runtime.h
- saverestore_s
- Map
- step_test.cpp
- BotTask
- common/interface.cpp
- CVector.h
- _fieldtypes
- hlsdk/util.h
- PlayerProp
- rcConfig
- cell
- PlayerProp
- hud_player_info_s
- MHook
- MRegCmd
- CGlobalState
- CRestore
- cell
- LOG_ERROR
- Path
- Client_old
- client_textmessage_s
- hudtextparms_s
- locksounds
- CSave
- NetMsg
- hudtextparms_s
- export
- String
- rcHeightfieldLayer
- Experience.cpp
- Logger
- String
- BotExperience
- platform.h
- .Instance
- Random
- NetworkMsg
- WeaponSelect
- File
- CSaveRestoreBuffer
- sdk/sdk_util.h
- MHookList
- NPCDefinition
- DirectFloatFloorTriangle
- dtNavMeshQuery::queryPolygonsInTile
- meta_globals_s
- sdk/plinfo.h
- KeyValueData_s
- MRegMsgList
- tagAMX
- dtQueryData
- tagAMX
- edict_s
- CrouchFloorPolygon
- DirectLineRef
- ConVar
- saverestore.h
- NPCControl::SpawnClass
- DirectObstacle
- hlsdk/archtypes.h
- metamod/sdk_util.h
- Localizer
- FireDelay
- PickupType
- Vector2D
- GameVars
- MRegCmdList
- MRegCvar
- rcLayerRegion
- AimDest
- ChatType
- amxx_module_info_s
- DirectEdgeKey
- DirectStepEdgeCandidate
- Face
- Model
- amx_ctof
- amxx_module_info_s
- CollisionState
- MapType
- StartMsg
- WeaponProperty
- LogMask
- engine/eiface.h
- cl_enginefuncs_s
- client_sprite_s
- SCREENINFO_s
- ForwardParam
- .ClearSelection
- Color
- DirectLineKey
- DirectVertexKey
- ForwardParam
- SyPB_API/source/main.cpp
- SayText
- RecastAssert.h
- client_data_s
- UTIL_HudMessage
- AMX_NATIVE_INFO
- DirectEdgeRef
- NearDirectEdgeCandidate
- AMX_NATIVE_INFO
- ForwardExecType
- int16
- CreateItem
- LogLevel
- SkillDef
- WaypointHeader
- cvar_s
- Project_SyPB.sln
- LibType
- Singleton
- DirectFootprintBounds
- LibType
- Vector
- Team
- Waypoint::Load
- mstudiobbox_s
- TraceIgnore
- Library
- Singleton
- memfgets
- DirectTriangle
- TexInfo
- rcLayerSweepSpan
- ClientFlags
- GraphicalMenu
- KwChat
- PathConnection
- AUTHORIZEFUNC
- AUTHORIZEFUNC
- .GetBombPoint
- Waypoint::NodesValid
- Waypoint::InitPathMatrix
- run_navmesh_test.sh
- .GetPathDistance

## God Nodes (most connected - your core abstractions)
1. `Bot` - 390 edges
2. `NPC` - 167 edges
3. `entvars_s` - 126 edges
4. `dtNavMesh` - 123 edges
5. `NPCControl` - 105 edges
6. `Waypoint` - 102 edges
7. `CBaseEntity` - 101 edges
8. `FNullEnt()` - 91 edges
9. `dtNavMeshQuery` - 82 edges
10. `GetEntityOrigin()` - 68 edges

## Surprising Connections (you probably didn't know these)
- `rcFreeDefault()` --calls--> `free`  [INFERRED]
  SwNPC/thirdparty/recastnavigation/Recast/Source/RecastAlloc.cpp → SyPB_BOT/include/engine.h
- `Meta_Attach()` --calls--> `LOG_ERROR`  [INFERRED]
  SwNPC/source/amxxmodule.cpp → SyPB_BOT/include/core.h
- `Meta_Detach()` --calls--> `LOG_ERROR`  [INFERRED]
  SwNPC/source/amxxmodule.cpp → SyPB_BOT/include/core.h
- `Meta_Attach()` --calls--> `LOG_ERROR`  [INFERRED]
  SyPB_API/sdk/amxxmodule.cpp → SyPB_BOT/include/core.h
- `Meta_Detach()` --calls--> `LOG_ERROR`  [INFERRED]
  SyPB_API/sdk/amxxmodule.cpp → SyPB_BOT/include/core.h

## Import Cycles
- None detected.

## Communities (250 total, 44 thin omitted)

### Community 0 - "Bot"
Cohesion: 0.01
Nodes (217): Bot, m_actMessageIndex, m_actualReactionTime, m_agressionLevel, m_aimFlags, m_aimSpeed, m_allAvoidEntity, m_allEnemy (+209 more)

### Community 1 - "entvars_s"
Cohesion: 0.02
Nodes (124): entvars_s, absmax, absmin, aiment, air_finished, angles, animtime, armortype (+116 more)

### Community 2 - "dtNavMesh"
Cohesion: 0.03
Nodes (80): dtAlign4(), dtGetThenAdvanceBufferPointer(), dtIlog2(), dtOppositeTile(), dtMeshTile, bvTree, data, dataSize (+72 more)

### Community 3 - "NPC"
Cohesion: 0.02
Nodes (84): NPC, m_actionSequence, m_actionTime, m_addFrags, m_addMoney, m_allEnemy, m_allEnemyDistance, m_ASName (+76 more)

### Community 4 - "Bot::RunTask"
Cohesion: 0.04
Nodes (41): Bot::CheckBombAudible(), Bot::CheckGrenadeThrow(), Bot::CheckRadioCommands(), Bot::CheckTasksPriorities(), Bot::ChooseAimDirection(), Bot::GetCurrentTask(), Bot::GetWalkSpeed(), Bot::MoveToPoint() (+33 more)

### Community 5 - "dtNavMeshQuery"
Cohesion: 0.05
Nodes (60): dtSqr(), dtTriArea2D(), dtVcopy(), dtVdist(), dtVdistSqr(), dtVequal(), dtVisfinite(), dtVisfinite2D() (+52 more)

### Community 6 - "support.cpp"
Cohesion: 0.06
Nodes (90): IsNullString(), ENTINDEX(), FStrEq(), FormatBuffer(), Bot::DiscardWeaponForUser(), Bot::ChatSay(), Bot::Bot(), Bot::Kick() (+82 more)

### Community 7 - "source/amxxmodule.h"
Cohesion: 0.02
Nodes (91): clientdata_s, cvar_s, delta_s, edict_s, entity_state_s, entvars_s, netadr_s, PACKED (+83 more)

### Community 8 - "sdk/amxxmodule.h"
Cohesion: 0.02
Nodes (91): clientdata_s, cvar_s, delta_s, edict_s, entity_state_s, entvars_s, netadr_s, PACKED (+83 more)

### Community 9 - "Waypoint"
Cohesion: 0.03
Nodes (41): Waypoint, m_arrowDisplayTime, m_cacheWaypointIndex, m_campPoints, m_ctPoints, m_distMatrix, m_endJumpPoint, m_facingAtIndex (+33 more)

### Community 10 - "CBaseEntity"
Cohesion: 0.03
Nodes (22): CBaseEntity, ammo_357, ammo_9mm, ammo_argrens, ammo_bolts, ammo_buckshot, ammo_hornets, ammo_rockets (+14 more)

### Community 11 - "basecode.cpp"
Cohesion: 0.04
Nodes (41): Task, canContinue, data, desire, next, prev, taskID, time (+33 more)

### Community 12 - "NavMesh"
Cohesion: 0.06
Nodes (40): BuildConnectionDebugEndpoints(), CrouchCellKey(), DebugClosestPointOnEdgeXZ(), DebugHorizontalDistanceSquared(), DebugPolygonCentre(), dtNavMesh, dtNavMeshQuery, NavMesh (+32 more)

### Community 13 - "NavMesh.cpp"
Cohesion: 0.08
Nodes (59): AddDirectCutLine(), AddDirectFootprintEdgeLine(), AddDirectSplitPoint(), AppendClipPoint(), AppendConformingPolygonPieces(), AppendConformingPolygonTriangles(), AppendDirectFootprintPoint(), ApplyButtonSurfaceBoolean() (+51 more)

### Community 14 - "rcTimerLabel"
Cohesion: 0.04
Nodes (46): rcContext, m_logEnabled, m_timerEnabled, rcIgnoreUnused(), rcLogCategory, RC_LOG_ERROR, RC_LOG_PROGRESS, RC_LOG_WARNING (+38 more)

### Community 15 - "FNullEnt"
Cohesion: 0.10
Nodes (51): ENT(), FNullEnt(), IGNORE_GLASS, IGNORE_MONSTERS, MESSAGE_BEGIN(), OFFSET(), DrawLine(), FN_TraceLine_Post() (+43 more)

### Community 16 - "RecastAlloc.h"
Cohesion: 0.06
Nodes (29): operator delete(), operator new(), rcAllocFunc, rcAllocHint, RC_ALLOC_PERM, RC_ALLOC_TEMP, rcFreeFunc, rcNewTag (+21 more)

### Community 17 - "Recast.cpp"
Cohesion: 0.05
Nodes (53): BuildData, compact, contours, detail, mesh, solid, rcContourSet, bmax (+45 more)

### Community 18 - "DetourCommon.h"
Cohesion: 0.05
Nodes (49): dtAbs(), dtIgnoreUnused(), dtMax(), dtMin(), dtSwap(), dtSwapByte(), dtSwapEndian(), dtVadd() (+41 more)

### Community 19 - "navigate.cpp"
Cohesion: 0.05
Nodes (33): MakeVectors(), AngleNormalize(), Bot::ZmCampPointAction(), Bot::CanJumpUp(), Bot::CantMoveForward(), Bot::ChangeBotEntityWaypoint(), Bot::CheckBotPointAPI(), Bot::CheckCloseAvoidance() (+25 more)

### Community 20 - "api.cpp"
Cohesion: 0.11
Nodes (54): amx_ctof(), MF_GetAmxString(), AMX_NATIVE_CALL amx_setAddMoney(), AMX_NATIVE_CALL amx_setAttackCount(), AMX_NATIVE_CALL amxx_addNPC(), AMX_NATIVE_CALL amxx_baseSequence(), AMX_NATIVE_CALL amxx_checkIsSwNPC(), AMX_NATIVE_CALL amxx_checkSwNPCMaxNum() (+46 more)

### Community 21 - "dtNodePool"
Cohesion: 0.05
Nodes (31): dtNode, cost, flags, id, pidx, pos, state, total (+23 more)

### Community 22 - "FNullEnt"
Cohesion: 0.08
Nodes (44): FIND_ENTITY_BY_CLASSNAME(), FNullEnt(), INDEXENT(), MESSAGE_BEGIN(), Bot::AvoidEntity(), Bot::BotDebugModeMsg(), Bot::EnemyIsThreat(), Bot::EntityWaypointVisible() (+36 more)

### Community 23 - "CBaseMonster"
Cohesion: 0.04
Nodes (17): CBaseMonster, m_Activity, m_afConditions, m_afMemory, m_bitsDamageType, m_bloodColor, m_flFieldOfView, m_flNextAttack (+9 more)

### Community 24 - "DetourNavMesh.h"
Cohesion: 0.04
Nodes (49): dtDetailTriEdgeFlags, DT_DETAIL_EDGE_BOUNDARY, dtFindPathOptions, DT_FINDPATH_ANY_ANGLE, dtGetDetailTriEdgeFlags(), dtLink, bmax, bmin (+41 more)

### Community 25 - "RecastMesh.cpp"
Cohesion: 0.07
Nodes (50): rcPolyMesh, areas, bmax, bmin, borderSize, ch, cs, flags (+42 more)

### Community 26 - "Entity"
Cohesion: 0.06
Nodes (9): CrossProduct(), Entity, m_ent, Vector, x, y, z, Client::GetShootingConeDeviation() (+1 more)

### Community 27 - "NPCControl"
Cohesion: 0.04
Nodes (11): NPCControl, g_debugNPC, g_SwNPCNum, m_definitions, m_npcs, m_selection, m_selectionCount, NPCControl::SetSelectedHealth() (+3 more)

### Community 28 - "rcCompactHeightfield"
Cohesion: 0.11
Nodes (47): BuildWallDistanceField(), rcAbs(), rcCompactHeightfield, areas, bmax, bmin, borderSize, cells (+39 more)

### Community 29 - "source/interface.cpp"
Cohesion: 0.06
Nodes (20): ClientConnect(), ClientDisconnect(), CommandHandler_NotMM(), GameDLLInit_Post(), KeyValue(), pfnAlertMessage(), pfnClientCommand(), pfnClientPrintf() (+12 more)

### Community 30 - "rcCompactHeightfield"
Cohesion: 0.08
Nodes (42): rcTempVector, push3(), addUniqueConnection(), addUniqueFloorRegion(), appendStacks(), canMergeWithRegion(), DirtyEntry, distance2 (+34 more)

### Community 31 - "GetEntityOrigin"
Cohesion: 0.07
Nodes (21): PlaySound(), Waypoint::Add(), Waypoint::AddPath(), Waypoint::CacheWaypoint(), Waypoint::ChangeZBCampPoint(), Waypoint::CreatePath(), Waypoint::Delete(), Waypoint::DeleteFlags() (+13 more)

### Community 32 - "include/core.h"
Cohesion: 0.05
Nodes (36): BurstMode, BURST_DISABLED, BURST_ENABLED, CollisionProbe, COPROBE_DUCK, COPROBE_JUMP, COPROBE_STRAFE, FightStyle (+28 more)

### Community 33 - "engine.h"
Cohesion: 0.07
Nodes (35): STOP_SOUND(), EMIT_SOUND_DYN(), ClientFlag, CLIENT_ALIVE, CLIENT_VALID, ClientTeam, CLIENT_COUNTER, CLIENT_TERRORIST (+27 more)

### Community 34 - "RecastContour.cpp"
Cohesion: 0.08
Nodes (37): rcContour, area, nrverts, nverts, reg, rverts, verts, area2() (+29 more)

### Community 35 - "SwNPC/source/main.cpp"
Cohesion: 0.06
Nodes (35): ForwardExecType, ET_CONTINUE, ET_IGNORE, ET_STOP, ET_STOP2, MF_RegisterForward(), FindSwNPCHookEntry(), MakeHookFunction() (+27 more)

### Community 36 - "RecastMeshDetail.cpp"
Cohesion: 0.09
Nodes (36): rcClamp(), rcVsub(), addEdge(), buildPolyDetail(), circumCircle(), completeFacet(), delaunayHull(), distancePtSeg() (+28 more)

### Community 37 - "CBaseAnimating"
Cohesion: 0.05
Nodes (11): CBaseAnimating, m_flFrameRate, m_flGroundSpeed, m_flLastEventCheck, m_fSequenceFinished, m_fSequenceLoops, m_SaveData, CBaseDelay (+3 more)

### Community 38 - "ValidateMacros_DontCallThis_Smiley"
Cohesion: 0.05
Nodes (37): MF_BuildPathname(), MF_BuildPathnameR(), MF_ExecuteForward(), MF_Format(), MF_GetModname(), MF_GetPlayerArmor(), MF_GetPlayerCurweapon(), MF_GetPlayerDeaths() (+29 more)

### Community 39 - "API_TestMSG"
Cohesion: 0.09
Nodes (37): AMX_NATIVE_CALL amxx_AddSyPB(), AMX_NATIVE_CALL amxx_apiVersion(), AMX_NATIVE_CALL amxx_BlockWeaponPick(), AMX_NATIVE_CALL amxx_BlockWeaponReload(), AMX_NATIVE_CALL amxx_CheckEnemy(), AMX_NATIVE_CALL amxx_CheckMoveTarget(), AMX_NATIVE_CALL amxx_GetBotNavNum(), AMX_NATIVE_CALL amxx_GetBotNavPointId() (+29 more)

### Community 40 - "Engine"
Cohesion: 0.05
Nodes (12): Engine, m_clients, m_divider, m_gameVars, m_regCount, m_regVars, m_rnd, MAX_BOTVARS (+4 more)

### Community 41 - "ValidateMacros_DontCallThis_Smiley"
Cohesion: 0.05
Nodes (36): MF_BuildPathname(), MF_BuildPathnameR(), MF_Format(), MF_GetModname(), MF_GetPlayerArmor(), MF_GetPlayerCurweapon(), MF_GetPlayerDeaths(), MF_GetPlayerEdict() (+28 more)

### Community 42 - "BotControl"
Cohesion: 0.06
Nodes (11): BotControl, m_bots, m_creationTab, m_economicsGood, m_lastWinner, m_maintainTime, m_roundCount, BotControl::AddBot() (+3 more)

### Community 43 - "engine.cpp"
Cohesion: 0.06
Nodes (18): GlobalVector, GLOBALVECTOR_FORWARD, GLOBALVECTOR_RIGHT, GLOBALVECTOR_UP, VarType, VARTYPE_NORMAL, VARTYPE_PASSWORD, VARTYPE_READONLY (+10 more)

### Community 44 - "npc_control.cpp"
Cohesion: 0.09
Nodes (33): NPCControl::BaseSequence(), NPCControl::ClearSelection(), NPCControl::GetSelectionAt(), NPCControl::GetSelectionCount(), NPCControl::IsSwNPC(), NPCControl::IsSwNPCForNum(), NPCControl::RegisterClass(), NPCControl::RemoveNPCAPI() (+25 more)

### Community 45 - "Recast.h"
Cohesion: 0.08
Nodes (31): rcBuildContoursFlags, RC_CONTOUR_TESS_AREA_EDGES, RC_CONTOUR_TESS_WALL_EDGES, rcCompactCell, count, index, rcCompactSpan, con (+23 more)

### Community 46 - "npc_ai.cpp"
Cohesion: 0.14
Nodes (26): INDEXENT(), GetDistance2D(), FindFuncButtonTopSupport(), FindNavMeshSupport(), FindWalkableSupport(), IsWalkableStepSurface(), NPC::BaseSequence(), NPC::ChangeAnim() (+18 more)

### Community 47 - "source/core.h"
Cohesion: 0.06
Nodes (32): HitBoxGroup, MakeVectors(), NPC_ActionSequence, AS_ALL, AS_ATTACK, AS_ATTACK_GUN, AS_DAMAGE, AS_DEAD (+24 more)

### Community 48 - "BuildSettings"
Cohesion: 0.06
Nodes (32): BuildSettings, bspCrouchCellSize, bspCrouchEnabled, bspCrouchHullRadius, bspCrouchMaxCandidateChecks, bspCrouchMaxClearance, bspCrouchMaxSamples, bspCrouchMinClearance (+24 more)

### Community 49 - "rcContext"
Cohesion: 0.09
Nodes (32): HasBlockingWallSpan(), rcHeightfield, bmax, bmin, ch, cs, freelist, height (+24 more)

### Community 50 - "Weapon"
Cohesion: 0.06
Nodes (34): Weapon, WEAPON_AK47, WEAPON_AUG, WEAPON_AWP, WEAPON_C4, WEAPON_DEAGLE, WEAPON_DEFUSER, WEAPON_ELITE (+26 more)

### Community 51 - "DetourNavMeshBuilder.cpp"
Cohesion: 0.08
Nodes (17): dtClamp(), dtMathCeilf(), dtMathFloorf(), dtBVNode, bmax, bmin, i, dtAssertFailGetCustom() (+9 more)

### Community 52 - "CBaseToggle"
Cohesion: 0.06
Nodes (20): CBaseToggle, m_bitsDamageInflict, m_cTriggersLeft, m_flActivateFinished, m_flHeight, m_flLip, m_flMoveDistance, m_flTLength (+12 more)

### Community 53 - "CBaseButton"
Cohesion: 0.06
Nodes (15): CBaseButton, BUTTON_CODE, BUTTON_ACTIVATE, BUTTON_NOTHING, BUTTON_RETURN, m_bLockedSentence, m_bLockedSound, m_bUnlockedSentence (+7 more)

### Community 54 - "AddButtonBoundsFloor"
Cohesion: 0.08
Nodes (32): AddButtonBoundsFloor(), AppendButtonClipPoint(), ButtonClipPoint, x, y, ButtonClipSignedArea(), ButtonClipWork, child (+24 more)

### Community 55 - "dtNavMeshCreateParams"
Cohesion: 0.06
Nodes (32): dtNavMeshCreateParams, bmax, bmin, buildBvTree, ch, cs, detailMeshes, detailTriCount (+24 more)

### Community 56 - "Vector"
Cohesion: 0.09
Nodes (10): CrossProduct(), DotProduct(), operator*(), Vector, Vector2D, x, y, x (+2 more)

### Community 57 - "Point"
Cohesion: 0.13
Nodes (27): ApplyBalancedNavMeshPreset(), ApplyBspFastPreset(), ApplyBspPrecisePreset(), ApplyFastNavMeshPreset(), ApplyHighNavMeshPreset(), BuildForCurrentMap(), ClampNavMeshFloat(), ClampNavMeshInt() (+19 more)

### Community 58 - "sdk/amxxmodule.cpp"
Cohesion: 0.09
Nodes (18): dtFreeDefault(), AMXX_Attach(), AMXX_Query(), FixedSigned16(), FixedUnsigned16(), Mem_Allocator(), Mem_Deallocator(), Mem_MakeSourceFile() (+10 more)

### Community 59 - "sdk/util.h"
Cohesion: 0.09
Nodes (24): GetClassPtr(), CBaseEntity, CBasePlayer, CBasePlayerItem, EMIT_SOUND(), ENTINDEX(), FClassnameIs(), FIND_ENTITY_BY_CLASSNAME() (+16 more)

### Community 60 - "Map"
Cohesion: 0.11
Nodes (17): main(), Map, brushEntityAngle, brushEntityClass, brushEntitySpawnFlags, edges, entityFace, faces (+9 more)

### Community 61 - "metamod/meta_api.h"
Cohesion: 0.09
Nodes (20): PLUG_LOADTIME, Meta_Attach(), Meta_Detach(), Meta_Attach(), Meta_Detach(), GET_ENGINE_FUNCTIONS_FN, GETENTITYAPI2_FN, GETENTITYAPI_FN (+12 more)

### Community 62 - "BuildStats"
Cohesion: 0.07
Nodes (27): BuildCrouchCeiling(), BuildDirectCrouchOverlay(), BuildStats, crouchAbortReason, crouchCandidateCheckCount, crouchCeilingCount, crouchEnabled, crouchOverlayMilliseconds (+19 more)

### Community 63 - "GetRandomInt"
Cohesion: 0.10
Nodes (15): Bot::ChatMessage(), Bot::CheckMessageQueue(), Bot::EquipInBuyzone(), Bot::ThinkFrame(), Bot::ParseChat(), Bot::PrepareChatMessage(), Bot::RepliesToPlayer(), CheckKeywords() (+7 more)

### Community 64 - "combat.cpp"
Cohesion: 0.08
Nodes (9): Bot::GetEntityDistance(), Bot::GetNearbyEnemiesNearPosition(), Bot::GetNearbyFriendsNearPosition(), Bot::IsEnemyProtectedByShield(), Bot::IsGroupOfEnemies(), Bot::IsShootableThruObstacle(), Bot::SelectWeaponByName(), Bot::SelectWeaponbyNumber() (+1 more)

### Community 65 - "SyPB_API/source/base.cpp"
Cohesion: 0.07
Nodes (27): _AddLog, _AddSyPB, _BlockWeaponPick, _BlockWeaponReload, _checkEnemy, _checkMoveTarget, _GetBotNavNum, _GetBotNavPointId (+19 more)

### Community 66 - "String"
Cohesion: 0.12
Nodes (4): String, m_allocated, m_array, m_used

### Community 67 - "Array"
Cohesion: 0.11
Nodes (5): Array, m_elements, m_itemCount, m_itemSize, m_resizeStep

### Community 68 - "dtFindNearestPolyQuery"
Cohesion: 0.10
Nodes (18): dtNextPow2(), dtAlloc(), dtAllocDefault(), dtAllocSetCustom(), dtFree(), dtNavMesh::dtNavMesh(), dtFindNearestPolyQuery, m_center (+10 more)

### Community 69 - "String"
Cohesion: 0.14
Nodes (4): String, a_size, npos, v

### Community 70 - "Geometry"
Cohesion: 0.11
Nodes (23): AddBrushObstacle(), AddModel(), AddSolidEntities(), Geometry, buttonOwners, directObstacles, triOwners, tris (+15 more)

### Community 71 - "CMultiSource"
Cohesion: 0.08
Nodes (10): CMultiSource, m_globalstate, m_iTotal, m_rgEntities, m_rgTriggered, m_SaveData, CPointEntity, EHANDLE (+2 more)

### Community 72 - ".Build"
Cohesion: 0.13
Nodes (18): ElapsedMilliseconds(), ExpandWalkableSupportEdges(), FillNarrowWalkableGaps(), GapFill, floor, x, z, GetStraightBoundaryNormal() (+10 more)

### Community 73 - "BOOL"
Cohesion: 0.09
Nodes (4): CBasePlayerItem, BOOL, FStrEq(), FStringNull()

### Community 74 - "Vector"
Cohesion: 0.14
Nodes (10): CrossProduct(), DotProduct(), operator*(), Vector, Vector2D, x, y, x (+2 more)

### Community 75 - "osdep.h"
Cohesion: 0.14
Nodes (17): COND_INIT(), COND_SIGNAL(), COND_T, COND_WAIT(), DLCLOSE(), DLFUNC, DLHANDLE, DLOPEN() (+9 more)

### Community 76 - "cbase.h"
Cohesion: 0.11
Nodes (11): BlockedSet(), CCineMonster, CSound, CSquadMonster, CWorld, FunctionCheck(), locksound_t, SelAmmo (+3 more)

### Community 77 - "cdll_int.h"
Cohesion: 0.10
Nodes (19): cl_enginefunc_t, cl_entity_s, client_data_t, client_sprite_t, client_textmessage_t, clientdata_s, entity_state_s, HSPRITE (+11 more)

### Community 78 - "source/amxxmodule.cpp"
Cohesion: 0.12
Nodes (13): AMXX_Attach(), AMXX_Query(), Mem_Allocator(), Mem_Deallocator(), Mem_MakeSourceFile(), Mem_Reallocator(), Mem_ResetGlobals(), Mem_SetOwner() (+5 more)

### Community 79 - "dtMeshHeader"
Cohesion: 0.09
Nodes (22): dtMeshHeader, bmax, bmin, bvNodeCount, bvQuantFactor, detailMeshCount, detailTriCount, detailVertCount (+14 more)

### Community 80 - "RadioList"
Cohesion: 0.09
Nodes (22): RadioList, Radio_Affirmative, Radio_CoverMe, Radio_EnemyDown, Radio_EnemySpotted, Radio_Fallback, Radio_FollowMe, Radio_GetInPosition (+14 more)

### Community 81 - "Client"
Cohesion: 0.09
Nodes (11): Client, m_flags, m_safeOrigin, m_team, PrintType, PRINT_CENTER, PRINT_CHAT, PRINT_CONSOLE (+3 more)

### Community 82 - "Tracer"
Cohesion: 0.10
Nodes (13): Tracer, m_allSolid, m_end, m_fraction, m_glass, m_hit, m_hitEndPos, m_hullNumber (+5 more)

### Community 83 - "Vector"
Cohesion: 0.14
Nodes (5): operator *(), Vector, x, y, z

### Community 84 - "runtime.h"
Cohesion: 0.10
Nodes (10): AngleMod(), Color, alpha, blue, green, red, MakePair(), Pair (+2 more)

### Community 85 - "saverestore_s"
Cohesion: 0.10
Nodes (18): saverestore_s, bufferSize, connectionCount, currentIndex, fUseLandmark, levelList, pBaseData, pCurrentData (+10 more)

### Community 86 - "Map"
Cohesion: 0.12
Nodes (7): Map, HashItem, index, next, m_hashSize, m_mapTable, m_table

### Community 87 - "step_test.cpp"
Cohesion: 0.15
Nodes (16): Hit, brush, end, fraction, normalZ, startSolid, StepUp(), Box (+8 more)

### Community 88 - "BotTask"
Cohesion: 0.10
Nodes (21): BotTask, TASK_ACTIONFORENEMY, TASK_BLINDED, TASK_CAMP, TASK_DEFUSEBOMB, TASK_DESTROYBREAKABLE, TASK_DOUBLEJUMP, TASK_ESCAPEFROMBOMB (+13 more)

### Community 89 - "common/interface.cpp"
Cohesion: 0.14
Nodes (16): CreateInterfaceFn, HINTERFACEMODULE, HInterfaceModule_t, IBaseInterface, IBaseInterface *CreateInterface( const char *pName, int *pReturnCode )(), InstantiateInterfaceFn, InterfaceReg, InterfaceReg::InterfaceReg() (+8 more)

### Community 90 - "CVector.h"
Cohesion: 0.16
Nodes (10): at(), back(), begin(), end(), erase(), front(), insert(), iterAt() (+2 more)

### Community 91 - "_fieldtypes"
Cohesion: 0.10
Nodes (20): _fieldtypes, FIELD_BOOLEAN, FIELD_CHARACTER, FIELD_CLASSPTR, FIELD_EDICT, FIELD_EHANDLE, FIELD_ENTITY, FIELD_EVARS (+12 more)

### Community 92 - "hlsdk/util.h"
Cohesion: 0.23
Nodes (15): EOFFSET, EMIT_SOUND(), ENT(), ENTINDEX(), FClassnameIs(), FIND_ENTITY_BY_CLASSNAME(), FIND_ENTITY_BY_TARGET(), FIND_ENTITY_BY_TARGETNAME() (+7 more)

### Community 93 - "PlayerProp"
Cohesion: 0.10
Nodes (20): PlayerProp, Player_Aiming, Player_Authorized, Player_CurrentWeapon, Player_Deaths, Player_Flags, Player_Ingame, Player_Ip (+12 more)

### Community 94 - "rcConfig"
Cohesion: 0.10
Nodes (20): rcConfig, bmax, bmin, borderSize, ch, cs, detailSampleDist, detailSampleMaxError (+12 more)

### Community 95 - "cell"
Cohesion: 0.13
Nodes (19): amx_ftoc(), cell, MF_AmxExec(), MF_AmxPush(), MF_CopyAmxMemory(), MF_FindScriptByAmx(), MF_FormatAmxString(), MF_GetAmxAddr() (+11 more)

### Community 96 - "PlayerProp"
Cohesion: 0.10
Nodes (20): PlayerProp, Player_Aiming, Player_Authorized, Player_CurrentWeapon, Player_Deaths, Player_Flags, Player_Ingame, Player_Ip (+12 more)

### Community 97 - "hud_player_info_s"
Cohesion: 0.11
Nodes (18): hud_player_info_s, bottomcolor, model, name, packetloss, ping, spectator, thisplayer (+10 more)

### Community 98 - "MHook"
Cohesion: 0.12
Nodes (14): event_args_t, event_func_t, event_player_t, game_event_t, hook_t, logmatch_func_t, MHook, event (+6 more)

### Community 99 - "MRegCmd"
Cohesion: 0.12
Nodes (13): MRegCmd, index, name, pfnCmd, plugid, status, MRegCvar, data (+5 more)

### Community 100 - "CGlobalState"
Cohesion: 0.11
Nodes (4): CGlobalState, m_listCount, m_pList, m_SaveData

### Community 101 - "CRestore"
Cohesion: 0.11
Nodes (3): CRestore, m_global, m_precache

### Community 102 - "cell"
Cohesion: 0.13
Nodes (18): amx_ftoc(), cell, MF_AmxExec(), MF_AmxPush(), MF_CopyAmxMemory(), MF_FindScriptByAmx(), MF_FormatAmxString(), MF_GetAmxAddr() (+10 more)

### Community 103 - "LOG_ERROR"
Cohesion: 0.14
Nodes (13): GetEngineFunctions(), GetEngineFunctions_Post(), GetEntityAPI2(), GetEntityAPI2_Post(), GetNewDLLFunctions(), GetNewDLLFunctions_Post(), GetEngineFunctions(), GetEngineFunctions_Post() (+5 more)

### Community 104 - "Path"
Cohesion: 0.11
Nodes (19): uint16, Path, campEndX, campEndY, campStartX, campStartY, connectionFlags, connectionVelocity (+11 more)

### Community 105 - "Client_old"
Cohesion: 0.11
Nodes (19): Client_old, ent, flags, getWpOrigin, getWPTime, headHitBoxes, headOrigin, hearingDistance (+11 more)

### Community 106 - "client_textmessage_s"
Cohesion: 0.11
Nodes (18): client_textmessage_s, a1, a2, b1, b2, effect, fadein, fadeout (+10 more)

### Community 107 - "hudtextparms_s"
Cohesion: 0.11
Nodes (17): hudtextparms_s, a1, a2, b1, b2, channel, effect, fadeinTime (+9 more)

### Community 108 - "locksounds"
Cohesion: 0.12
Nodes (16): locksounds, bEOFLocked, bEOFUnlocked, flwaitSentence, flwaitSound, iLockedSentence, iUnlockedSentence, sLockedSentence (+8 more)

### Community 110 - "NetMsg"
Cohesion: 0.12
Nodes (17): NetMsg, NETMSG_AMMOPICK, NETMSG_AMMOX, NETMSG_BARTIME, NETMSG_CURWEAPON, NETMSG_DAMAGE, NETMSG_HLTV, NETMSG_MONEY (+9 more)

### Community 111 - "hudtextparms_s"
Cohesion: 0.12
Nodes (17): hudtextparms_s, a1, a2, b1, b2, channel, effect, fadeinTime (+9 more)

### Community 112 - "export"
Cohesion: 0.15
Nodes (10): GetEngineFunctions(), GetEngineFunctions_Post(), GetEntityAPI2(), GetEntityAPI2_Post(), GetNewDLLFunctions(), GiveFnptrsToDll(), Meta_Init(), Server_GetBlendingInterface() (+2 more)

### Community 113 - "String"
Cohesion: 0.16
Nodes (7): LineType, LINE_ARROW, LINE_SIMPLE, OnPluginsLoaded(), NameItem, name, usedBy

### Community 114 - "rcHeightfieldLayer"
Cohesion: 0.12
Nodes (16): rcHeightfieldLayer, areas, bmax, bmin, ch, cons, cs, height (+8 more)

### Community 115 - "Experience.cpp"
Cohesion: 0.17
Nodes (5): BotExperience::CollectValidDamage(), BotExperience::CollectValue(), BotExperience::DrawLines(), BotExperience::DrawText(), BotExperience::UpdateGlobalKnowledge()

### Community 116 - "Logger"
Cohesion: 0.19
Nodes (4): ILoggerEngine, Logger, m_logFile, m_logger

### Community 119 - "BotExperience"
Cohesion: 0.13
Nodes (3): BotExperience, m_data, m_history

### Community 120 - "platform.h"
Cohesion: 0.14
Nodes (6): BlendAPI_t, EntityAPI_t, EntityPtr_t, FuncPointers_t, _lrotl(), NewEntityAPI_t

### Community 121 - ".Instance"
Cohesion: 0.18
Nodes (3): CBaseMonster, operator delete(), GET_PRIVATE()

### Community 122 - "Random"
Cohesion: 0.25
Nodes (5): uint32, uint64, Random, div_, state_

### Community 123 - "NetworkMsg"
Cohesion: 0.14
Nodes (6): NetworkMsg, m_bot, m_message, m_registerdMessages, m_state, NetworkMsg::HandleMessageIfRequired()

### Community 124 - "WeaponSelect"
Cohesion: 0.14
Nodes (14): WeaponSelect, buyGroup, buySelect, id, minPrimaryAmmo, modelName, newBuySelectCT, newBuySelectT (+6 more)

### Community 125 - "File"
Cohesion: 0.14
Nodes (3): File, m_handle, m_size

### Community 127 - "sdk/sdk_util.h"
Cohesion: 0.23
Nodes (6): ENTINDEX(), ENTITY_KEYVALUE(), ENTITY_SET_KEYVALUE(), LOCALINFO(), SERVERINFO(), SET_SERVERINFO()

### Community 128 - "MHookList"
Cohesion: 0.15
Nodes (5): MHookList, endlist, hlist, mx_hlist, size

### Community 129 - "NPCDefinition"
Cohesion: 0.15
Nodes (13): NPCDefinition, attackCount, attackDamage, attackDelayTime, attackDistance, className, deadRemoveTime, maxHealth (+5 more)

### Community 130 - "DirectFloatFloorTriangle"
Cohesion: 0.15
Nodes (13): AddFloatingWorldObstacles(), DirectFloatFloorTriangle, a, b, c, heightOffset, heightX, heightZ (+5 more)

### Community 131 - "dtNavMeshQuery::queryPolygonsInTile"
Cohesion: 0.18
Nodes (10): dtOverlapBounds(), dtOverlapQuantBounds(), dtPolyQuery, dtNavMesh::queryPolygonsInTile(), dtCollectPolysQuery, m_maxPolys, m_numCollected, m_overflow (+2 more)

### Community 132 - "meta_globals_s"
Cohesion: 0.15
Nodes (13): meta_globals_s, mres, orig_ret, override_ret, prev_mres, status, META_RES, meta_globals_s (+5 more)

### Community 133 - "sdk/plinfo.h"
Cohesion: 0.18
Nodes (4): PL_UNLOAD_REASON, plid_t, plugin_info_t, Meta_Query()

### Community 134 - "KeyValueData_s"
Cohesion: 0.17
Nodes (12): KeyValueData_s, fHandled, szClassName, szKeyName, szValue, int32, KeyValueData_s, fHandled (+4 more)

### Community 135 - "MRegMsgList"
Cohesion: 0.17
Nodes (9): MRegMsg, index, msgid, name, size, MRegMsgList, endlist, mlist (+1 more)

### Community 136 - "tagAMX"
Cohesion: 0.17
Nodes (10): tagAMX, callback, PACKED, paramcount, reloc_size, reset_hea, reset_stk, sysreq_d (+2 more)

### Community 137 - "dtQueryData"
Cohesion: 0.17
Nodes (11): dtQueryData, endPos, endRef, filter, lastBestNode, lastBestNodeCost, options, raycastLimitSqr (+3 more)

### Community 138 - "tagAMX"
Cohesion: 0.17
Nodes (10): tagAMX, callback, PACKED, paramcount, reloc_size, reset_hea, reset_stk, sysreq_d (+2 more)

### Community 139 - "edict_s"
Cohesion: 0.18
Nodes (9): edict_s, area, freetime, headnode, leafnums, num_leafs, pvPrivateData, serialnumber (+1 more)

### Community 140 - "CrouchFloorPolygon"
Cohesion: 0.18
Nodes (11): CrouchFloorPolygon, floorOffset, floorX, floorZ, maxX, maxZ, minX, minZ (+3 more)

### Community 141 - "DirectLineRef"
Cohesion: 0.18
Nodes (10): DirectLineGroup, dirX, dirZ, edges, DirectLineRef, edge, forward, poly (+2 more)

### Community 144 - "saverestore.h"
Cohesion: 0.24
Nodes (9): CBaseEntity, globalentity_s, levelName, name, pNext, state, globalentity_t, GLOBALESTATE (+1 more)

### Community 145 - "NPCControl::SpawnClass"
Cohesion: 0.20
Nodes (3): NPCControl::SetSelectedAttackDamage(), NPCControl::SetSize(), NPCControl::SpawnClass()

### Community 146 - "DirectObstacle"
Cohesion: 0.20
Nodes (10): DirectObstacle, footprint, hasTopPlane, maxZ, minZ, ownerId, padding, topHeightOffset (+2 more)

### Community 147 - "hlsdk/archtypes.h"
Cohesion: 0.20
Nodes (9): DWORD, float32, float64, HINSTANCE, int64, int8, uint, uint8 (+1 more)

### Community 148 - "metamod/sdk_util.h"
Cohesion: 0.29
Nodes (6): INDEXENT(), ENTITY_KEYVALUE(), ENTITY_SET_KEYVALUE(), LOCALINFO(), SERVERINFO(), SET_SERVERINFO()

### Community 149 - "Localizer"
Cohesion: 0.22
Nodes (5): LanguageItem, original, translated, Localizer, m_langTab

### Community 150 - "FireDelay"
Cohesion: 0.20
Nodes (10): FireDelay, maxFireBullets, minBurstPauseFactor, primaryBaseDelay, primaryMaxDelay, primaryMinDelay, secondaryBaseDelay, secondaryMaxDelay (+2 more)

### Community 151 - "PickupType"
Cohesion: 0.20
Nodes (10): PickupType, PICKTYPE_BUTTON, PICKTYPE_DEFUSEKIT, PICKTYPE_DROPPEDC4, PICKTYPE_GETENTITY, PICKTYPE_HOSTAGE, PICKTYPE_NONE, PICKTYPE_PLANTEDC4 (+2 more)

### Community 152 - "Vector2D"
Cohesion: 0.27
Nodes (5): DotProduct(), operator*(), Vector2D, x, y

### Community 153 - "GameVars"
Cohesion: 0.20
Nodes (10): GameVars, GVAR_BUYTIME, GVAR_C4TIMER, GVAR_DEVELOPER, GVAR_FOOTSTEPS, GVAR_FREEZETIME, GVAR_FRIENDLYFIRE, GVAR_GRAVITY (+2 more)

### Community 154 - "MRegCmdList"
Cohesion: 0.22
Nodes (4): MRegCmdList, endlist, mlist, size

### Community 155 - "MRegCvar"
Cohesion: 0.22
Nodes (4): MRegCvarList, endlist, size, vlist

### Community 156 - "rcLayerRegion"
Cohesion: 0.22
Nodes (9): rcLayerRegion, base, layerId, layers, neis, nlayers, nneis, ymax (+1 more)

### Community 157 - "AimDest"
Cohesion: 0.22
Nodes (9): AimDest, AIM_CAMP, AIM_ENEMY, AIM_ENTITY, AIM_GRENADE, AIM_LASTENEMY, AIM_NAVPOINT, AIM_OVERRIDE (+1 more)

### Community 158 - "ChatType"
Cohesion: 0.22
Nodes (9): ChatType, CHAT_DEAD, CHAT_HELLO, CHAT_KILL, CHAT_NOKW, CHAT_NUM, CHAT_PLANTBOMB, CHAT_TEAMATTACK (+1 more)

### Community 159 - "amxx_module_info_s"
Cohesion: 0.25
Nodes (8): amxx_module_info_s, author, libclass, library, logtag, name, reload, version

### Community 160 - "DirectEdgeKey"
Cohesion: 0.25
Nodes (6): DirectEdgeHash, DirectEdgeKey, ax, az, bx, bz

### Community 161 - "DirectStepEdgeCandidate"
Cohesion: 0.25
Nodes (8): DirectStepEdgeCandidate, horizontalOffset, lowerEdge, lowerPoly, maximumHeightGap, overlapLength, upperEdge, upperPoly

### Community 162 - "Face"
Cohesion: 0.25
Nodes (8): Face, firstEdge, lightOffset, numEdges, plane, side, styles, texInfo

### Community 163 - "Model"
Cohesion: 0.25
Nodes (8): Model, firstFace, headNode, maxs, mins, numFaces, origin, visLeafs

### Community 164 - "amx_ctof"
Cohesion: 0.29
Nodes (6): amx_ctof(), AMX_NATIVE_CALL amxx_GetOriginPoint(), AMX_NATIVE_CALL amxx_SetBotLookAt(), AMX_NATIVE_CALL amxx_SetEnemy(), Amxx_GetOriginPoint(), Amxx_SetBotLookAt()

### Community 165 - "amxx_module_info_s"
Cohesion: 0.25
Nodes (8): amxx_module_info_s, author, libclass, library, logtag, name, reload, version

### Community 166 - "CollisionState"
Cohesion: 0.25
Nodes (8): CollisionState, COSTATE_DUCK, COSTATE_JUMP, COSTATE_NOMOVE, COSTATE_PROBING, COSTATE_STRAFELEFT, COSTATE_STRAFERIGHT, COSTATE_UNDECIDED

### Community 167 - "MapType"
Cohesion: 0.25
Nodes (8): MapType, MAP_AS, MAP_AWP, MAP_CS, MAP_DE, MAP_ES, MAP_FY, MAP_KA

### Community 168 - "StartMsg"
Cohesion: 0.25
Nodes (8): StartMsg, CMENU_BUY, CMENU_CLASS, CMENU_IDLE, CMENU_RADIO, CMENU_SAY, CMENU_TEAM, CMENU_TEAMSAY

### Community 169 - "WeaponProperty"
Cohesion: 0.25
Nodes (8): WeaponProperty, ammo1, ammo1Max, className, flags, id, position, slotID

### Community 170 - "LogMask"
Cohesion: 0.25
Nodes (8): LogMask, LM_ASSERT, LM_CONSOLE, LM_CRITICAL, LM_DEFAULT, LM_ERROR, LM_NOTICE, LM_WARNING

### Community 173 - "cl_enginefuncs_s"
Cohesion: 0.29
Nodes (7): cl_enginefuncs_s, pDemoAPI, pEfxAPI, pEventAPI, pNetAPI, pTriAPI, pVoiceTweak

### Community 174 - "client_sprite_s"
Cohesion: 0.29
Nodes (6): client_sprite_s, hspr, iRes, rc, szName, szSprite

### Community 175 - "SCREENINFO_s"
Cohesion: 0.29
Nodes (7): SCREENINFO_s, charWidths, iCharHeight, iFlags, iHeight, iSize, iWidth

### Community 176 - "ForwardParam"
Cohesion: 0.29
Nodes (7): ForwardParam, FP_ARRAY, FP_CELL, FP_DONE, FP_FLOAT, FP_STRING, FP_STRINGEX

### Community 177 - ".ClearSelection"
Cohesion: 0.29
Nodes (5): NPCControl::RemoveAll(), NPCControl::RemoveNPC(), NPCControl::SelectAll(), NPCControl::SelectClass(), NPCControl::SelectTeam()

### Community 178 - "Color"
Cohesion: 0.29
Nodes (5): Color, alpha, blue, green, red

### Community 179 - "DirectLineKey"
Cohesion: 0.29
Nodes (5): DirectLineHash, DirectLineKey, dx, dz, offset

### Community 180 - "DirectVertexKey"
Cohesion: 0.29
Nodes (5): DirectVertexHash, DirectVertexKey, x, y, z

### Community 181 - "ForwardParam"
Cohesion: 0.29
Nodes (7): ForwardParam, FP_ARRAY, FP_CELL, FP_DONE, FP_FLOAT, FP_STRING, FP_STRINGEX

### Community 182 - "SyPB_API/source/main.cpp"
Cohesion: 0.29
Nodes (7): AMX_NATIVE_CALL amxx_runSypb(), LogToFile(), SyPBDataLoad(), ErrorWindows(), Amxx_AddLog(), Amxx_APIVersion(), Amxx_RunSypb()

### Community 183 - "SayText"
Cohesion: 0.29
Nodes (7): SayText, chatDelay, chatProbability, entityIndex, lastUsedSentences, sayText, timeNextChat

### Community 185 - "client_data_s"
Cohesion: 0.33
Nodes (5): client_data_s, fov, iWeaponBits, origin, viewangles

### Community 186 - "UTIL_HudMessage"
Cohesion: 0.40
Nodes (5): hudtextparms_t, FixedSigned16(), FixedUnsigned16(), UTIL_HudMessage(), SendNPCDebugPanel()

### Community 187 - "AMX_NATIVE_INFO"
Cohesion: 0.33
Nodes (6): AMX_NATIVE_INFO, MF_AddNatives(), MF_AddNewNatives(), MF_AmxReRegister(), MF_OverrideNatives(), OnAmxxAttach()

### Community 188 - "DirectEdgeRef"
Cohesion: 0.33
Nodes (6): DirectEdgeRef, edge, forward, highY, lowY, poly

### Community 189 - "NearDirectEdgeCandidate"
Cohesion: 0.33
Nodes (6): NearDirectEdgeCandidate, error, leftEdge, leftPoly, rightEdge, rightPoly

### Community 190 - "AMX_NATIVE_INFO"
Cohesion: 0.33
Nodes (6): AMX_NATIVE_INFO, MF_AddNatives(), MF_AddNewNatives(), MF_AmxReRegister(), MF_OverrideNatives(), OnAmxxAttach()

### Community 191 - "ForwardExecType"
Cohesion: 0.33
Nodes (6): ForwardExecType, ET_CONTINUE, ET_IGNORE, ET_STOP, ET_STOP2, MF_RegisterForward()

### Community 192 - "int16"
Cohesion: 0.33
Nodes (5): int16, ExpData, damage, danger, value

### Community 193 - "CreateItem"
Cohesion: 0.33
Nodes (6): CreateItem, member, name, personality, skill, team

### Community 194 - "LogLevel"
Cohesion: 0.33
Nodes (6): LogLevel, LOG_DEFAULT, LOG_FATAL, LOG_IGNORE, LOG_MAKEWAYPOINT, LOG_WARNING

### Community 195 - "SkillDef"
Cohesion: 0.33
Nodes (6): SkillDef, campEndDelay, campStartDelay, maxSurpriseTime, minSurpriseTime, recoilAmount

### Community 196 - "WaypointHeader"
Cohesion: 0.33
Nodes (6): WaypointHeader, author, fileVersion, header, mapName, pointNumber

### Community 197 - "cvar_s"
Cohesion: 0.33
Nodes (6): cvar_s, flags, name, next, string, value

### Community 198 - "Project_SyPB.sln"
Cohesion: 0.40
Nodes (3): 3.SwNPC, 2.SyPB API, 1.SyPB Bot

### Community 199 - "LibType"
Cohesion: 0.40
Nodes (5): LibType, LibType_Class, LibType_Library, MF_AddLibraries(), MF_FindLibrary()

### Community 201 - "DirectFootprintBounds"
Cohesion: 0.40
Nodes (5): DirectFootprintBounds, maxX, maxZ, minX, minZ

### Community 202 - "LibType"
Cohesion: 0.40
Nodes (5): LibType, LibType_Class, LibType_Library, MF_AddLibraries(), MF_FindLibrary()

### Community 204 - "Team"
Cohesion: 0.40
Nodes (5): Team, TEAM_COUNT, TEAM_COUNTER, TEAM_TERRORIST, BotControl::RemoveFromTeam()

### Community 206 - "mstudiobbox_s"
Cohesion: 0.40
Nodes (5): mstudiobbox_s, bbmax, bbmin, bone, group

### Community 207 - "TraceIgnore"
Cohesion: 0.40
Nodes (5): TraceIgnore, NO_BOTH, NO_GLASS, NO_MONSTERS, NO_NOTHING

### Community 210 - "memfgets"
Cohesion: 0.50
Nodes (3): memfgets(), TEXTURETYPE_Init(), NPCControl::NPCControl()

### Community 211 - "DirectTriangle"
Cohesion: 0.50
Nodes (4): DirectTriangle, area, ownerId, v

### Community 212 - "TexInfo"
Cohesion: 0.50
Nodes (4): TexInfo, flags, mipTex, vecs

### Community 213 - "rcLayerSweepSpan"
Cohesion: 0.50
Nodes (4): rcLayerSweepSpan, id, nei, ns

### Community 214 - "ClientFlags"
Cohesion: 0.50
Nodes (4): ClientFlags, CFLAG_ALIVE, CFLAG_OWNER, CFLAG_USED

### Community 215 - "GraphicalMenu"
Cohesion: 0.50
Nodes (4): GraphicalMenu, GMENU_COUNTER, GMENU_TEAM, GMENU_TERRORIST

### Community 216 - "KwChat"
Cohesion: 0.50
Nodes (4): KwChat, keywords, replies, usedReplies

### Community 217 - "PathConnection"
Cohesion: 0.50
Nodes (4): PathConnection, PATHCON_BOTHWAYS, PATHCON_INCOMING, PATHCON_OUTGOING

### Community 218 - "AUTHORIZEFUNC"
Cohesion: 0.67
Nodes (3): AUTHORIZEFUNC, MF_RegAuthFunc(), MF_UnregAuthFunc()

### Community 219 - "AUTHORIZEFUNC"
Cohesion: 0.67
Nodes (3): AUTHORIZEFUNC, MF_RegAuthFunc(), MF_UnregAuthFunc()

## Knowledge Gaps
- **1931 isolated node(s):** `m_actMessageIndex`, `m_actualReactionTime`, `m_agressionLevel`, `m_aimFlags`, `m_aimSpeed` (+1926 more)
  These have ≤1 connection - possible missing edges. (Counts symbols only; 3066 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **44 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `Bot` connect `Bot` to `Bot::RunTask`, `support.cpp`, `basecode.cpp`, `navigate.cpp`, `FNullEnt`, `include/core.h`, `BotControl`, `GetRandomInt`, `combat.cpp`, `hlsdk/util.h`, `NetworkMsg`, `PickupType`, `CollisionState`, `SayText`, `Vector`?**
  _High betweenness centrality (0.114) - this node is a cross-community bridge._
- **Are the 6 inferred relationships involving `NPC` (e.g. with `TakeDamage()` and `NPCControl::BaseSequence()`) actually correct?**
  _`NPC` has 6 INFERRED edges - model-reasoned connections that need verification._
- **What connects `m_actMessageIndex`, `m_actualReactionTime`, `m_agressionLevel` to the rest of the system?**
  _1931 weakly-connected nodes found - possible missing edges._
- **Should `Bot` be split into smaller, more focused modules?**
  _Cohesion score 0.0085060175549724 - nodes in this community are weakly interconnected._
- **Why does `BOOL` connect `BOOL` to `support.cpp`, `FNullEnt`, `FNullEnt`, `engine.h`, `SwNPC/source/main.cpp`, `CBaseAnimating`, `CBaseButton`, `sdk/util.h`, `hlsdk/util.h`, `CRestore`, `.Instance`?**
  _High betweenness centrality (0.071) - this node is a cross-community bridge._
- **Are the 32 inferred relationships involving `dtNavMesh` (e.g. with `BuildConnectionDebugEndpoints()` and `.Build()`) actually correct?**
  _`dtNavMesh` has 32 INFERRED edges - model-reasoned connections that need verification._
- **Should `entvars_s` be split into smaller, more focused modules?**
  _Cohesion score 0.016 - nodes in this community are weakly interconnected._