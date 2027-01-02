# Graph Report - battleaxe  (2027-01-02)

## Corpus Check
- cluster-only mode — file stats not available

## Summary
- 5990 nodes · 11382 edges · 259 communities (223 shown, 36 thin omitted)
- Extraction: 80% EXTRACTED · 20% INFERRED · 0% AMBIGUOUS · INFERRED: 2300 edges (avg confidence: 0.85)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `eb22a3d4`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- Community 0
- Community 1
- Community 2
- Community 3
- Community 4
- Community 5
- Community 6
- Community 7
- Community 8
- Community 9
- Community 10
- Community 11
- Community 12
- Community 13
- Community 14
- Community 15
- Community 16
- Community 17
- Community 18
- Community 19
- Community 20
- Community 21
- Community 22
- Community 23
- Community 24
- Community 25
- Community 26
- Community 27
- Community 28
- Community 29
- Community 30
- Community 31
- Community 32
- Community 33
- Community 34
- Community 35
- Community 36
- Community 37
- Community 38
- Community 39
- Community 40
- Community 41
- Community 42
- Community 43
- Community 44
- Community 45
- Community 46
- Community 47
- Community 48
- Community 49
- Community 50
- Community 51
- Community 52
- Community 53
- Community 54
- Community 55
- Community 56
- Community 57
- Community 58
- Community 59
- Community 60
- Community 61
- Community 62
- Community 63
- Community 64
- Community 65
- Community 66
- Community 67
- Community 68
- Community 69
- Community 70
- Community 71
- Community 72
- Community 73
- Community 74
- Community 75
- Community 76
- Community 77
- Community 78
- Community 79
- Community 80
- Community 81
- Community 82
- Community 83
- Community 84
- Community 85
- Community 86
- Community 87
- Community 88
- Community 89
- Community 90
- Community 91
- Community 92
- Community 93
- Community 94
- Community 95
- Community 96
- Community 97
- Community 98
- Community 99
- Community 100
- Community 101
- Community 102
- Community 103
- Community 104
- Community 105
- Community 106
- Community 107
- Community 108
- Community 109
- Community 110
- Community 111
- Community 112
- Community 113
- Community 114
- Community 115
- Community 117
- Community 118
- Community 119
- Community 120
- Community 121
- Community 122
- Community 123
- Community 124
- Community 125
- Community 126
- Community 127
- Community 128
- Community 129
- Community 130
- Community 131
- Community 132
- Community 133
- Community 134
- Community 135
- Community 136
- Community 137
- Community 138
- Community 139
- Community 140
- Community 141
- Community 142
- Community 143
- Community 144
- Community 145
- Community 146
- Community 147
- Community 148
- Community 149
- Community 150
- Community 151
- Community 152
- Community 153
- Community 154
- Community 155
- Community 156
- Community 157
- Community 158
- Community 159
- Community 160
- Community 161
- Community 162
- Community 163
- Community 164
- Community 166
- Community 167
- Community 168
- Community 169
- Community 170
- Community 171
- Community 172
- Community 173
- Community 174
- Community 175
- Community 176
- Community 177
- Community 178
- Community 179
- Community 180
- Community 181
- Community 182
- Community 183
- Community 184
- Community 185
- Community 186
- Community 187
- Community 188
- Community 189
- Community 190
- Community 191
- Community 192
- Community 193
- Community 194
- Community 195
- Community 196
- Community 197
- Community 198
- Community 199
- Community 200
- Community 201
- Community 202
- Community 203
- Community 204
- Community 205
- Community 206
- Community 207
- Community 208
- Community 209
- Community 210
- Community 211
- Community 212
- Community 213
- Community 214
- Community 215
- Community 216
- Community 217
- Community 218
- Community 219
- Community 220
- Community 221
- Community 222
- Community 223
- Community 224
- Community 225
- Community 226
- Community 227
- Community 228
- Community 229
- Community 230
- Community 231
- Community 232
- Community 235

## God Nodes (most connected - your core abstractions)
1. `Bot` - 390 edges
2. `NPC` - 184 edges
3. `dtNavMesh` - 128 edges
4. `entvars_s` - 126 edges
5. `NPCControl` - 105 edges
6. `Waypoint` - 102 edges
7. `CBaseEntity` - 101 edges
8. `FNullEnt()` - 91 edges
9. `dtNavMeshQuery` - 87 edges
10. `Point` - 77 edges

## Surprising Connections (you probably didn't know these)
- `rcFreeDefault()` --calls--> `free`  [INFERRED]
  SwNPC/thirdparty/recastnavigation/Recast/Source/RecastAlloc.cpp → SyPB_BOT/include/engine.h
- `EMIT_SOUND()` --calls--> `EMIT_SOUND_DYN()`  [INFERRED]
  SyPB_API/sdk/hlsdk/util.h → SwNPC/source/base.cpp
- `FStrEq()` --calls--> `IsNullString()`  [INFERRED]
  SyPB_API/sdk/hlsdk/util.h → SyPB_BOT/include/core.h
- `STOP_SOUND()` --calls--> `EMIT_SOUND_DYN()`  [INFERRED]
  SyPB_API/sdk/hlsdk/util.h → SwNPC/source/base.cpp
- `Meta_Attach()` --calls--> `LOG_ERROR`  [INFERRED]
  SwNPC/source/amxxmodule.cpp → SyPB_BOT/include/core.h

## Import Cycles
- None detected.

## Communities (259 total, 36 thin omitted)

### Community 0 - "Community 0"
Cohesion: 0.01
Nodes (214): Bot, m_actMessageIndex, m_actualReactionTime, m_agressionLevel, m_aimFlags, m_aimSpeed, m_allAvoidEntity, m_allEnemy (+206 more)

### Community 1 - "Community 1"
Cohesion: 0.02
Nodes (96): NPC, m_actionSequence, m_actionTime, m_addFrags, m_addMoney, m_allEnemy, m_allEnemyDistance, m_ASName (+88 more)

### Community 2 - "Community 2"
Cohesion: 0.02
Nodes (124): entvars_s, absmax, absmin, aiment, air_finished, angles, animtime, armortype (+116 more)

### Community 3 - "Community 3"
Cohesion: 0.02
Nodes (91): clientdata_s, cvar_s, delta_s, edict_s, entity_state_s, entvars_s, netadr_s, PACKED (+83 more)

### Community 4 - "Community 4"
Cohesion: 0.02
Nodes (91): clientdata_s, cvar_s, delta_s, edict_s, entity_state_s, entvars_s, netadr_s, PACKED (+83 more)

### Community 5 - "Community 5"
Cohesion: 0.05
Nodes (54): dtAlign4(), dtGetThenAdvanceBufferPointer(), dtIlog2(), dtOppositeTile(), dtNavMesh, m_maxTiles, m_nextFree, m_orig (+46 more)

### Community 6 - "Community 6"
Cohesion: 0.08
Nodes (83): ENTINDEX(), FIND_ENTITY_BY_CLASSNAME(), FNullEnt(), INDEXENT(), Bot::AvoidEntity(), Bot::BotDebugModeMsg(), Bot::DiscardWeaponForUser(), Bot::EnemyIsThreat() (+75 more)

### Community 7 - "Community 7"
Cohesion: 0.05
Nodes (50): BuildDirectCrouchOverlay(), CollectConnectionNeighborhood(), CollectWalls(), CrouchCellKey(), HullSolid(), JumpLinkVisitor, LinkedPolygonAt(), NavMesh (+42 more)

### Community 8 - "Community 8"
Cohesion: 0.03
Nodes (44): Waypoint, m_arrowDisplayTime, m_cacheWaypointIndex, m_campPoints, m_ctPoints, m_distMatrix, m_endJumpPoint, m_facingAtIndex (+36 more)

### Community 9 - "Community 9"
Cohesion: 0.07
Nodes (76): BuildWallDistanceField(), rcAbs(), rcCompactHeightfield, areas, bmax, bmin, borderSize, cells (+68 more)

### Community 10 - "Community 10"
Cohesion: 0.08
Nodes (60): dtSqr(), dtSwap(), dtTriArea2D(), dtVcopy(), dtVdist(), dtVdist2D(), dtVdistSqr(), dtVdot() (+52 more)

### Community 11 - "Community 11"
Cohesion: 0.05
Nodes (25): Bot::CheckBombAudible(), Bot::CheckGrenadeThrow(), Bot::CheckRadioCommands(), Bot::CheckTasksPriorities(), Bot::ChooseAimDirection(), Bot::GetCurrentTask(), Bot::MoveToPoint(), Bot::OutOfBombTimer() (+17 more)

### Community 12 - "Community 12"
Cohesion: 0.03
Nodes (19): CBaseEntity, ammo_357, ammo_9mm, ammo_argrens, ammo_bolts, ammo_buckshot, ammo_hornets, ammo_rockets (+11 more)

### Community 13 - "Community 13"
Cohesion: 0.04
Nodes (53): rcContext, m_logEnabled, m_timerEnabled, rcIgnoreUnused(), rcLogCategory, RC_LOG_ERROR, RC_LOG_PROGRESS, RC_LOG_WARNING (+45 more)

### Community 14 - "Community 14"
Cohesion: 0.04
Nodes (28): Bot::CheckMessageQueue(), Bot::GetWalkSpeed(), Bot::SelectLeaderEachTeam(), Bot::CheckReload(), Bot::CombatFight(), Bot::DoFirePause(), Bot::FireWeapon(), Bot::FocusEnemy() (+20 more)

### Community 15 - "Community 15"
Cohesion: 0.04
Nodes (33): Task, canContinue, data, desire, next, prev, taskID, time (+25 more)

### Community 16 - "Community 16"
Cohesion: 0.04
Nodes (36): Amxx_AddSyPB(), Amxx_BlockWeaponReload(), Amxx_GetBotNavNum(), Amxx_GetBotNavPointId(), Amxx_GetBotPoint(), Amxx_GetOriginPoint(), Amxx_IgnoreEnemies(), Amxx_IsSypb() (+28 more)

### Community 17 - "Community 17"
Cohesion: 0.05
Nodes (38): IsNullString(), Bot::ChatMessage(), Bot::EquipInBuyzone(), Bot::IsMorePowerfulWeaponCanBeBought(), Bot::IsRestricted(), Bot::IsRestrictedAMX(), Bot::ThinkFrame(), Bot::ChatSay() (+30 more)

### Community 18 - "Community 18"
Cohesion: 0.05
Nodes (25): operator delete(), operator new(), rcAllocFunc, rcAllocHint, RC_ALLOC_PERM, RC_ALLOC_TEMP, rcFreeFunc, rcNewTag (+17 more)

### Community 19 - "Community 19"
Cohesion: 0.05
Nodes (49): AddDirectSplitPoint(), BuildConnectionDebugEndpoints(), BuildConvexHull(), BuildCrouchCeiling(), CrouchCeilingGrid, CrouchFloorGrid, CrouchFootprintCross(), DebugClosestPointOnEdgeXZ() (+41 more)

### Community 20 - "Community 20"
Cohesion: 0.05
Nodes (50): AddBrushObstacle(), AddModel(), AddSolidEntities(), AddWaterCell(), AddWaterModel(), ClipHalfPlane(), ClipNode, children (+42 more)

### Community 21 - "Community 21"
Cohesion: 0.05
Nodes (32): dtNode, cost, flags, id, pidx, pos, state, total (+24 more)

### Community 22 - "Community 22"
Cohesion: 0.06
Nodes (54): amx_ctof(), amx_ftoc(), _AddLog, _AddSyPB, AMX_NATIVE_CALL amxx_AddSyPB(), AMX_NATIVE_CALL amxx_apiVersion(), AMX_NATIVE_CALL amxx_BlockWeaponPick(), AMX_NATIVE_CALL amxx_BlockWeaponReload() (+46 more)

### Community 23 - "Community 23"
Cohesion: 0.06
Nodes (32): MakeVectors(), AngleNormalize(), Bot::CanJumpUp(), Bot::CantMoveForward(), Bot::CheckBotPointAPI(), Bot::CheckCloseAvoidance(), Bot::CheckTerrain(), Bot::CheckWallOnLeft() (+24 more)

### Community 24 - "Community 24"
Cohesion: 0.11
Nodes (48): FNullEnt(), INDEXENT(), AMX_NATIVE_CALL amxx_setFollowEntity(), GetDistance(), GetDistance2D(), GetEntityOrigin(), IsAlive(), Blocker (+40 more)

### Community 25 - "Community 25"
Cohesion: 0.11
Nodes (53): amx_ctof(), MF_GetAmxString(), AMX_NATIVE_CALL amx_setAddMoney(), AMX_NATIVE_CALL amx_setAttackCount(), AMX_NATIVE_CALL amxx_addNPC(), AMX_NATIVE_CALL amxx_baseSequence(), AMX_NATIVE_CALL amxx_checkIsSwNPC(), AMX_NATIVE_CALL amxx_checkSwNPCMaxNum() (+45 more)

### Community 26 - "Community 26"
Cohesion: 0.06
Nodes (49): BuildData, compact, contours, detail, mesh, solid, rcContourSet, bmax (+41 more)

### Community 27 - "Community 27"
Cohesion: 0.04
Nodes (17): CBaseMonster, m_Activity, m_afConditions, m_afMemory, m_bitsDamageType, m_bloodColor, m_flFieldOfView, m_flNextAttack (+9 more)

### Community 28 - "Community 28"
Cohesion: 0.04
Nodes (47): dtSwapByte(), dtSwapEndian(), dtBVNode, bmax, bmin, i, dtDetailTriEdgeFlags, DT_DETAIL_EDGE_BOUNDARY (+39 more)

### Community 29 - "Community 29"
Cohesion: 0.08
Nodes (47): DrawLine(), ApplyBalancedNavMeshPreset(), ApplyBspFastPreset(), ApplyBspPrecisePreset(), ApplyFastNavMeshPreset(), ApplyHighNavMeshPreset(), BuildForCurrentMap(), ClampNavMeshFloat() (+39 more)

### Community 30 - "Community 30"
Cohesion: 0.07
Nodes (50): rcPolyMesh, areas, bmax, bmin, borderSize, ch, cs, flags (+42 more)

### Community 31 - "Community 31"
Cohesion: 0.05
Nodes (26): ChartPrint(), PlaySound(), Waypoint::AddGoalScore(), Waypoint::AddPath(), Waypoint::CacheWaypoint(), Waypoint::ChangeZBCampPoint(), Waypoint::CreatePath(), Waypoint::Delete() (+18 more)

### Community 32 - "Community 32"
Cohesion: 0.07
Nodes (47): AppendConformingPolygonPieces(), AppendConformingPolygonTriangles(), BuildDirectLineOffsetIndex(), BuildDirectNavData(), ConformDirectPolygonEdges(), DirectCrossXZ(), DirectEdgeDirectionDot(), DirectEdgePointAt() (+39 more)

### Community 33 - "Community 33"
Cohesion: 0.04
Nodes (11): NPCControl, g_debugNPC, g_SwNPCNum, m_definitions, m_npcs, m_selection, m_selectionCount, NPCControl::SetSelectedHealth() (+3 more)

### Community 34 - "Community 34"
Cohesion: 0.07
Nodes (47): AddButtonBoundsFloor(), AddFloatingWorldObstacles(), AppendButtonClipPoint(), AppendClipPoint(), BuildDeepWaterOutline(), ButtonClipPoint, x, y (+39 more)

### Community 35 - "Community 35"
Cohesion: 0.06
Nodes (6): Entity, m_ent, Vector, x, y, z

### Community 36 - "Community 36"
Cohesion: 0.11
Nodes (37): IGNORE_GLASS, IGNORE_MONSTERS, DrawSprite(), FN_TraceLine_Post(), GetBottomOrigin(), GetEntityName(), GetTeam(), GetTopOrigin() (+29 more)

### Community 37 - "Community 37"
Cohesion: 0.05
Nodes (17): BotControl, m_bots, m_creationTab, m_economicsGood, m_lastWinner, m_maintainTime, m_roundCount, CreateItem (+9 more)

### Community 38 - "Community 38"
Cohesion: 0.09
Nodes (39): rcClamp(), rcVdist(), rcVsub(), rcSqrt(), addEdge(), buildPolyDetail(), circumCircle(), completeFacet() (+31 more)

### Community 39 - "Community 39"
Cohesion: 0.07
Nodes (36): HasBlockingWallSpan(), rcHeightfield, bmax, bmin, ch, cs, freelist, height (+28 more)

### Community 40 - "Community 40"
Cohesion: 0.05
Nodes (40): AUTHORIZEFUNC, MF_BuildPathname(), MF_BuildPathnameR(), MF_ExecuteForward(), MF_Format(), MF_GetModname(), MF_GetPlayerArmor(), MF_GetPlayerCurweapon() (+32 more)

### Community 41 - "Community 41"
Cohesion: 0.05
Nodes (39): AUTHORIZEFUNC, MF_BuildPathname(), MF_BuildPathnameR(), MF_Format(), MF_GetModname(), MF_GetPlayerArmor(), MF_GetPlayerCurweapon(), MF_GetPlayerDeaths() (+31 more)

### Community 42 - "Community 42"
Cohesion: 0.08
Nodes (37): rcContour, area, nrverts, nverts, reg, rverts, verts, area2() (+29 more)

### Community 43 - "Community 43"
Cohesion: 0.06
Nodes (34): ClientFlag, CLIENT_ALIVE, CLIENT_VALID, ClientTeam, CLIENT_COUNTER, CLIENT_TERRORIST, CLIENT_UNASSIGNED, CrossProduct() (+26 more)

### Community 44 - "Community 44"
Cohesion: 0.06
Nodes (36): dtAbs(), dtIgnoreUnused(), dtVadd(), dtVlenSqr(), dtMeshTile, bvTree, data, dataSize (+28 more)

### Community 45 - "Community 45"
Cohesion: 0.05
Nodes (11): CBaseAnimating, m_flFrameRate, m_flGroundSpeed, m_flLastEventCheck, m_fSequenceFinished, m_fSequenceLoops, m_SaveData, CBaseDelay (+3 more)

### Community 46 - "Community 46"
Cohesion: 0.11
Nodes (32): FormatBuffer(), BotControl::CheckBotNum(), Amxx_ZombieModGameStart(), CommandHandler_NotMM(), GameDLLInit(), GameDLLInit_Post(), InitConfig(), pfnCmd_Argv() (+24 more)

### Community 47 - "Community 47"
Cohesion: 0.05
Nodes (12): Engine, m_clients, m_divider, m_gameVars, m_regCount, m_regVars, m_rnd, MAX_BOTVARS (+4 more)

### Community 48 - "Community 48"
Cohesion: 0.06
Nodes (10): dtNavMeshQuery, m_nav, m_nodePool, m_openList, m_query, m_tinyNodePool, dtNavMeshQuery::finalizeSlicedFindPath(), dtNavMeshQuery::finalizeSlicedFindPathPartial() (+2 more)

### Community 49 - "Community 49"
Cohesion: 0.08
Nodes (27): dtClamp(), dtMax(), dtMin(), dtNextPow2(), dtOverlapBounds(), dtOverlapQuantBounds(), dtVdot2D(), dtVmax() (+19 more)

### Community 50 - "Community 50"
Cohesion: 0.09
Nodes (30): GetClassPtr(), CBaseEntity, CBasePlayer, CBasePlayerItem, EMIT_SOUND(), ENT(), ENTINDEX(), FClassnameIs() (+22 more)

### Community 51 - "Community 51"
Cohesion: 0.07
Nodes (14): GlobalVector, GLOBALVECTOR_FORWARD, GLOBALVECTOR_RIGHT, GLOBALVECTOR_UP, Client::GetOrigin(), Client::GetShootingConeDeviation(), Client::IsInViewCone(), Client::IsVisible() (+6 more)

### Community 52 - "Community 52"
Cohesion: 0.08
Nodes (30): FindSwNPCHookEntry(), MakeHookFunction(), ReleaseHookFunction(), SwNPCHookEntry, originalTakeDamage, originalTraceAttack, references, takeDamageHooked (+22 more)

### Community 53 - "Community 53"
Cohesion: 0.09
Nodes (32): NPCControl::BaseSequence(), NPCControl::ClearSelection(), NPCControl::GetSelectionAt(), NPCControl::GetSelectionCount(), NPCControl::IsSwNPC(), NPCControl::IsSwNPCForNum(), NPCControl::RegisterClass(), NPCControl::RemoveNPCAPI() (+24 more)

### Community 54 - "Community 54"
Cohesion: 0.06
Nodes (33): BuildSettings, bspCrouchCellSize, bspCrouchEnabled, bspCrouchHullRadius, bspCrouchMaxCandidateChecks, bspCrouchMaxClearance, bspCrouchMaxSamples, bspCrouchMinClearance (+25 more)

### Community 55 - "Community 55"
Cohesion: 0.06
Nodes (31): DropInfo, dropLength, edge, landing, takeoff, used, walkLength, DropLandingTest (+23 more)

### Community 56 - "Community 56"
Cohesion: 0.06
Nodes (29): BurstMode, BURST_DISABLED, BURST_ENABLED, ClientFlags, CFLAG_ALIVE, CFLAG_OWNER, CFLAG_USED, FightStyle (+21 more)

### Community 57 - "Community 57"
Cohesion: 0.06
Nodes (34): Weapon, WEAPON_AK47, WEAPON_AUG, WEAPON_AWP, WEAPON_C4, WEAPON_DEAGLE, WEAPON_DEFUSER, WEAPON_ELITE (+26 more)

### Community 58 - "Community 58"
Cohesion: 0.08
Nodes (15): LineType, LINE_ARROW, LINE_SIMPLE, DWORD, float32, float64, HINSTANCE, int64 (+7 more)

### Community 59 - "Community 59"
Cohesion: 0.06
Nodes (20): CBaseToggle, m_bitsDamageInflict, m_cTriggersLeft, m_flActivateFinished, m_flHeight, m_flLip, m_flMoveDistance, m_flTLength (+12 more)

### Community 60 - "Community 60"
Cohesion: 0.06
Nodes (15): CBaseButton, BUTTON_CODE, BUTTON_ACTIVATE, BUTTON_NOTHING, BUTTON_RETURN, m_bLockedSentence, m_bLockedSound, m_bUnlockedSentence (+7 more)

### Community 61 - "Community 61"
Cohesion: 0.06
Nodes (32): dtNavMeshCreateParams, bmax, bmin, buildBvTree, ch, cs, detailMeshes, detailTriCount (+24 more)

### Community 62 - "Community 62"
Cohesion: 0.09
Nodes (9): KwChat, keywords, replies, usedReplies, Array, m_elements, m_itemCount, m_itemSize (+1 more)

### Community 63 - "Community 63"
Cohesion: 0.09
Nodes (10): CrossProduct(), DotProduct(), operator*(), Vector, Vector2D, x, y, x (+2 more)

### Community 64 - "Community 64"
Cohesion: 0.12
Nodes (29): PlayerPush, active, spot, strength, until, PlayerPushThink(), Zone, box (+21 more)

### Community 65 - "Community 65"
Cohesion: 0.09
Nodes (19): hudtextparms_t, AMXX_Attach(), AMXX_Query(), FixedSigned16(), FixedUnsigned16(), Mem_Allocator(), Mem_Deallocator(), Mem_MakeSourceFile() (+11 more)

### Community 66 - "Community 66"
Cohesion: 0.09
Nodes (24): rcBuildContoursFlags, RC_CONTOUR_TESS_AREA_EDGES, RC_CONTOUR_TESS_WALL_EDGES, rcCompactCell, count, index, rcCompactSpan, con (+16 more)

### Community 67 - "Community 67"
Cohesion: 0.09
Nodes (16): dtPolyQuery, dtCollectPolysQuery, m_maxPolys, m_numCollected, m_overflow, m_polys, dtFindNearestPolyQuery, m_center (+8 more)

### Community 68 - "Community 68"
Cohesion: 0.10
Nodes (16): AMXX_Attach(), AMXX_Query(), FixedSigned16(), FixedUnsigned16(), Mem_Allocator(), Mem_Deallocator(), Mem_MakeSourceFile(), Mem_Reallocator() (+8 more)

### Community 69 - "Community 69"
Cohesion: 0.12
Nodes (5): operator *(), String, m_allocated, m_array, m_used

### Community 70 - "Community 70"
Cohesion: 0.09
Nodes (18): event_args_t, event_func_t, event_player_t, game_event_t, hook_t, logmatch_func_t, MHook, event (+10 more)

### Community 71 - "Community 71"
Cohesion: 0.19
Nodes (12): BuildDirect(), Check(), main(), Path(), RunCornerClearanceTests(), RunDirectEdgeStitchTests(), RunDropTests(), RunFollowTests() (+4 more)

### Community 72 - "Community 72"
Cohesion: 0.08
Nodes (22): GET_ENGINE_FUNCTIONS_FN, GETENTITYAPI2_FN, GETENTITYAPI_FN, GETNEWDLLFUNCTIONS_FN, META_ATTACH_FN, META_DETACH_FN, meta_globals_s, mres (+14 more)

### Community 73 - "Community 73"
Cohesion: 0.13
Nodes (19): CanFollowSurfaceStep(), Hit, brush, end, fraction, normalZ, startSolid, IsStepObstacle() (+11 more)

### Community 74 - "Community 74"
Cohesion: 0.08
Nodes (10): CMultiSource, m_globalstate, m_iTotal, m_rgEntities, m_rgTriggered, m_SaveData, CPointEntity, EHANDLE (+2 more)

### Community 75 - "Community 75"
Cohesion: 0.14
Nodes (25): AddDirectCutLine(), AddDirectFootprintEdgeLine(), AppendDirectFootprintPoint(), ApplyButtonSurfaceBoolean(), CleanDirectFootprint(), ClipDirectFootprintLine(), DirectCutDistance(), DirectCutLine (+17 more)

### Community 76 - "Community 76"
Cohesion: 0.08
Nodes (23): JumpSettings, arcHullOffset, arcSampleSpacing, edgeSampleSpacing, jumpVelocity, landingEdgeClearance, landingInset, landingProbeHorizontal (+15 more)

### Community 77 - "Community 77"
Cohesion: 0.15
Nodes (4): String, a_size, npos, v

### Community 78 - "Community 78"
Cohesion: 0.09
Nodes (4): CBasePlayerItem, BOOL, FStrEq(), FStringNull()

### Community 79 - "Community 79"
Cohesion: 0.13
Nodes (10): CrossProduct(), DotProduct(), operator*(), Vector, Vector2D, x, y, x (+2 more)

### Community 80 - "Community 80"
Cohesion: 0.11
Nodes (11): BlockedSet(), CCineMonster, CSound, CSquadMonster, CWorld, FunctionCheck(), locksound_t, SelAmmo (+3 more)

### Community 81 - "Community 81"
Cohesion: 0.10
Nodes (19): cl_enginefunc_t, cl_entity_s, client_data_t, client_sprite_t, client_textmessage_t, clientdata_s, entity_state_s, HSPRITE (+11 more)

### Community 82 - "Community 82"
Cohesion: 0.10
Nodes (19): Map, brushEntityAngle, brushEntityClass, brushEntitySpawnFlags, clipBrushes, edges, entityFace, faces (+11 more)

### Community 83 - "Community 83"
Cohesion: 0.09
Nodes (22): dtMeshHeader, bmax, bmin, bvNodeCount, bvQuantFactor, detailMeshCount, detailTriCount, detailVertCount (+14 more)

### Community 84 - "Community 84"
Cohesion: 0.09
Nodes (22): RadioList, Radio_Affirmative, Radio_CoverMe, Radio_EnemyDown, Radio_EnemySpotted, Radio_Fallback, Radio_FollowMe, Radio_GetInPosition (+14 more)

### Community 85 - "Community 85"
Cohesion: 0.10
Nodes (13): Tracer, m_allSolid, m_end, m_fraction, m_glass, m_hit, m_hitEndPos, m_hullNumber (+5 more)

### Community 86 - "Community 86"
Cohesion: 0.10
Nodes (18): saverestore_s, bufferSize, connectionCount, currentIndex, fUseLandmark, levelList, pBaseData, pCurrentData (+10 more)

### Community 87 - "Community 87"
Cohesion: 0.15
Nodes (12): rcVectorBase<T, H>::assign(), at(), back(), begin(), end(), erase(), front(), insert() (+4 more)

### Community 88 - "Community 88"
Cohesion: 0.12
Nodes (7): Map, HashItem, index, next, m_hashSize, m_mapTable, m_table

### Community 89 - "Community 89"
Cohesion: 0.11
Nodes (12): MRegCmd, index, name, pfnCmd, plugid, status, MRegCmdList, endlist (+4 more)

### Community 90 - "Community 90"
Cohesion: 0.10
Nodes (21): BotTask, TASK_ACTIONFORENEMY, TASK_BLINDED, TASK_CAMP, TASK_DEFUSEBOMB, TASK_DESTROYBREAKABLE, TASK_DOUBLEJUMP, TASK_ESCAPEFROMBOMB (+13 more)

### Community 91 - "Community 91"
Cohesion: 0.14
Nodes (16): CreateInterfaceFn, HINTERFACEMODULE, HInterfaceModule_t, IBaseInterface, IBaseInterface *CreateInterface( const char *pName, int *pReturnCode )(), InstantiateInterfaceFn, InterfaceReg, InterfaceReg::InterfaceReg() (+8 more)

### Community 92 - "Community 92"
Cohesion: 0.12
Nodes (19): jobs, navmesh-tests, windows-build, name, runs-on, steps, on, pull_request (+11 more)

### Community 93 - "Community 93"
Cohesion: 0.10
Nodes (20): _fieldtypes, FIELD_BOOLEAN, FIELD_CHARACTER, FIELD_CLASSPTR, FIELD_EDICT, FIELD_EHANDLE, FIELD_ENTITY, FIELD_EVARS (+12 more)

### Community 94 - "Community 94"
Cohesion: 0.10
Nodes (20): PlayerProp, Player_Aiming, Player_Authorized, Player_CurrentWeapon, Player_Deaths, Player_Flags, Player_Ingame, Player_Ip (+12 more)

### Community 95 - "Community 95"
Cohesion: 0.10
Nodes (20): rcConfig, bmax, bmin, borderSize, ch, cs, detailSampleDist, detailSampleMaxError (+12 more)

### Community 96 - "Community 96"
Cohesion: 0.10
Nodes (20): PlayerProp, Player_Aiming, Player_Authorized, Player_CurrentWeapon, Player_Deaths, Player_Flags, Player_Ingame, Player_Ip (+12 more)

### Community 97 - "Community 97"
Cohesion: 0.15
Nodes (4): Vector, x, y, z

### Community 98 - "Community 98"
Cohesion: 0.11
Nodes (6): AngleMod(), MakePair(), Pair, first, second, Singleton

### Community 99 - "Community 99"
Cohesion: 0.12
Nodes (12): GetEngineFunctions(), GetEngineFunctions_Post(), GetEntityAPI2(), GetEntityAPI2_Post(), GetNewDLLFunctions(), GiveFnptrsToDll(), Meta_Detach(), Meta_Init() (+4 more)

### Community 100 - "Community 100"
Cohesion: 0.16
Nodes (13): COND_INIT(), COND_SIGNAL(), COND_T, COND_WAIT(), DLCLOSE(), DLFUNC, DLHANDLE, DLOPEN() (+5 more)

### Community 101 - "Community 101"
Cohesion: 0.11
Nodes (18): hud_player_info_s, bottomcolor, model, name, packetloss, ping, spectator, thisplayer (+10 more)

### Community 102 - "Community 102"
Cohesion: 0.11
Nodes (4): CGlobalState, m_listCount, m_pList, m_SaveData

### Community 103 - "Community 103"
Cohesion: 0.11
Nodes (3): CRestore, m_global, m_precache

### Community 104 - "Community 104"
Cohesion: 0.13
Nodes (18): amx_ftoc(), cell, MF_AmxExec(), MF_AmxPush(), MF_CopyAmxMemory(), MF_FindScriptByAmx(), MF_FormatAmxString(), MF_GetAmxAddr() (+10 more)

### Community 105 - "Community 105"
Cohesion: 0.14
Nodes (13): GetEngineFunctions(), GetEngineFunctions_Post(), GetEntityAPI2(), GetEntityAPI2_Post(), GetNewDLLFunctions(), GetNewDLLFunctions_Post(), GetEngineFunctions(), GetEngineFunctions_Post() (+5 more)

### Community 106 - "Community 106"
Cohesion: 0.13
Nodes (18): cell, MF_AmxExec(), MF_AmxPush(), MF_CopyAmxMemory(), MF_FindScriptByAmx(), MF_FormatAmxString(), MF_GetAmxAddr(), MF_GetAmxString() (+10 more)

### Community 107 - "Community 107"
Cohesion: 0.11
Nodes (19): Client_old, ent, flags, getWpOrigin, getWPTime, headHitBoxes, headOrigin, hearingDistance (+11 more)

### Community 108 - "Community 108"
Cohesion: 0.12
Nodes (15): AcceptArc(), AcceptSyntheticDrop(), AcceptSyntheticJump(), AlwaysVisible(), CountCarveDebugPoint(), CountJumpLinkVisit(), CountPolygonEdge(), CountRedEdge() (+7 more)

### Community 109 - "Community 109"
Cohesion: 0.11
Nodes (18): client_textmessage_s, a1, a2, b1, b2, effect, fadein, fadeout (+10 more)

### Community 110 - "Community 110"
Cohesion: 0.26
Nodes (13): EOFFSET, EMIT_SOUND(), ENT(), FClassnameIs(), FIND_ENTITY_BY_CLASSNAME(), FIND_ENTITY_BY_TARGET(), FIND_ENTITY_BY_TARGETNAME(), FNullEnt() (+5 more)

### Community 111 - "Community 111"
Cohesion: 0.11
Nodes (17): hudtextparms_s, a1, a2, b1, b2, channel, effect, fadeinTime (+9 more)

### Community 112 - "Community 112"
Cohesion: 0.11
Nodes (16): HitBoxGroup, MakeVectors(), NPC_ActionStand, ASS_ALL, ASS_DUCK, ASS_UP, NPC_Sound, NS_ALL (+8 more)

### Community 113 - "Community 113"
Cohesion: 0.10
Nodes (16): BuildStats, crouchAbortReason, crouchCandidateCheckCount, crouchCeilingCount, crouchEnabled, crouchOverlayMilliseconds, crouchRegionCount, crouchSampleCount (+8 more)

### Community 114 - "Community 114"
Cohesion: 0.15
Nodes (10): dtAllocDefault(), dtAllocSetCustom(), addUnique(), contains(), overlapRange(), rcBuildHeightfieldLayers(), rcLayerSweepSpan, id (+2 more)

### Community 115 - "Community 115"
Cohesion: 0.12
Nodes (16): jobs, update-graph, name, on, push, permissions, contents, branches (+8 more)

### Community 117 - "Community 117"
Cohesion: 0.12
Nodes (16): locksounds, bEOFLocked, bEOFUnlocked, flwaitSentence, flwaitSound, iLockedSentence, iUnlockedSentence, sLockedSentence (+8 more)

### Community 118 - "Community 118"
Cohesion: 0.13
Nodes (9): MHookList, endlist, hlist, mx_hlist, size, MUTEX_INIT(), MUTEX_LOCK(), MUTEX_T (+1 more)

### Community 119 - "Community 119"
Cohesion: 0.12
Nodes (9): MRegCvar, data, index, plugid, status, MRegCvarList, endlist, size (+1 more)

### Community 121 - "Community 121"
Cohesion: 0.13
Nodes (16): CalculateHorizontalSpeed(), Result, CANCEL, KEEP, LANDED, State, active, deadline (+8 more)

### Community 122 - "Community 122"
Cohesion: 0.12
Nodes (17): NetMsg, NETMSG_AMMOPICK, NETMSG_AMMOX, NETMSG_BARTIME, NETMSG_CURWEAPON, NETMSG_DAMAGE, NETMSG_HLTV, NETMSG_MONEY (+9 more)

### Community 123 - "Community 123"
Cohesion: 0.12
Nodes (8): ConVar, m_eptr, VarType, VARTYPE_NORMAL, VARTYPE_PASSWORD, VARTYPE_READONLY, ConVar::ConVar(), Engine::RegisterVariable()

### Community 124 - "Community 124"
Cohesion: 0.12
Nodes (17): hudtextparms_s, a1, a2, b1, b2, channel, effect, fadeinTime (+9 more)

### Community 125 - "Community 125"
Cohesion: 0.12
Nodes (16): rcHeightfieldLayer, areas, bmax, bmin, ch, cons, cs, height (+8 more)

### Community 126 - "Community 126"
Cohesion: 0.17
Nodes (5): BotExperience::CollectValidDamage(), BotExperience::CollectValue(), BotExperience::DrawLines(), BotExperience::DrawText(), BotExperience::UpdateGlobalKnowledge()

### Community 127 - "Community 127"
Cohesion: 0.19
Nodes (4): ILoggerEngine, Logger, m_logFile, m_logger

### Community 128 - "Community 128"
Cohesion: 0.19
Nodes (6): ENTINDEX(), ENTITY_KEYVALUE(), ENTITY_SET_KEYVALUE(), LOCALINFO(), SERVERINFO(), SET_SERVERINFO()

### Community 129 - "Community 129"
Cohesion: 0.15
Nodes (11): dtRaycastHit, hitEdgeIndex, hitNormal, maxPath, path, pathCost, pathCount, t (+3 more)

### Community 130 - "Community 130"
Cohesion: 0.13
Nodes (15): Path, campEndX, campEndY, campStartX, campStartY, connectionFlags, connectionVelocity, distances (+7 more)

### Community 132 - "Community 132"
Cohesion: 0.13
Nodes (3): BotExperience, m_data, m_history

### Community 133 - "Community 133"
Cohesion: 0.14
Nodes (6): BlendAPI_t, EntityAPI_t, EntityPtr_t, FuncPointers_t, _lrotl(), NewEntityAPI_t

### Community 134 - "Community 134"
Cohesion: 0.18
Nodes (3): CBaseMonster, operator delete(), GET_PRIVATE()

### Community 135 - "Community 135"
Cohesion: 0.16
Nodes (13): Result, CANCEL, KEEP, LANDED, State, active, deadline, edge (+5 more)

### Community 136 - "Community 136"
Cohesion: 0.14
Nodes (14): DirectFloatFloorTriangle, a, b, c, heightOffset, heightX, heightZ, maxHeight (+6 more)

### Community 137 - "Community 137"
Cohesion: 0.14
Nodes (6): NetworkMsg, m_bot, m_message, m_registerdMessages, m_state, NetworkMsg::HandleMessageIfRequired()

### Community 138 - "Community 138"
Cohesion: 0.14
Nodes (14): WeaponSelect, buyGroup, buySelect, id, minPrimaryAmmo, modelName, newBuySelectCT, newBuySelectT (+6 more)

### Community 139 - "Community 139"
Cohesion: 0.14
Nodes (3): File, m_handle, m_size

### Community 141 - "Community 141"
Cohesion: 0.21
Nodes (9): PLUG_LOADTIME, Meta_Attach(), Meta_Detach(), Meta_Attach(), Meta_Detach(), gamedll_funcs_t, meta_globals_t, metamod_funcs_t (+1 more)

### Community 142 - "Community 142"
Cohesion: 0.15
Nodes (13): NPCDefinition, attackCount, attackDamage, attackDelayTime, attackDistance, className, deadRemoveTime, maxHealth (+5 more)

### Community 143 - "Community 143"
Cohesion: 0.22
Nodes (11): IsTurn(), SidesClear(), TurnSpeed(), WaypointReached(), Box, x0, x1, y0 (+3 more)

### Community 144 - "Community 144"
Cohesion: 0.28
Nodes (5): uint32, uint64, Random, div_, state_

### Community 145 - "Community 145"
Cohesion: 0.15
Nodes (5): Client, m_flags, m_safeOrigin, m_team, Engine::GetClientByIndex()

### Community 146 - "Community 146"
Cohesion: 0.17
Nodes (12): KeyValueData_s, fHandled, szClassName, szKeyName, szValue, int32, KeyValueData_s, fHandled (+4 more)

### Community 147 - "Community 147"
Cohesion: 0.17
Nodes (9): MRegMsg, index, msgid, name, size, MRegMsgList, endlist, mlist (+1 more)

### Community 148 - "Community 148"
Cohesion: 0.17
Nodes (10): tagAMX, callback, PACKED, paramcount, reloc_size, reset_hea, reset_stk, sysreq_d (+2 more)

### Community 149 - "Community 149"
Cohesion: 0.17
Nodes (11): dtQueryData, endPos, endRef, filter, lastBestNode, lastBestNodeCost, options, raycastLimitSqr (+3 more)

### Community 150 - "Community 150"
Cohesion: 0.17
Nodes (10): tagAMX, callback, PACKED, paramcount, reloc_size, reset_hea, reset_stk, sysreq_d (+2 more)

### Community 151 - "Community 151"
Cohesion: 0.29
Nodes (7): ENT(), FClassnameIs(), MESSAGE_BEGIN(), OFFSET(), VARS(), Bot::CheckToss(), DecalTrace()

### Community 152 - "Community 152"
Cohesion: 0.18
Nodes (9): edict_s, area, freetime, headnode, leafnums, num_leafs, pvPrivateData, serialnumber (+1 more)

### Community 153 - "Community 153"
Cohesion: 0.18
Nodes (11): CrouchCeiling, footprint, heightOffset, heightX, heightZ, maxX, maxZ, minX (+3 more)

### Community 154 - "Community 154"
Cohesion: 0.18
Nodes (11): CrouchFloorPolygon, floorOffset, floorX, floorZ, maxX, maxZ, minX, minZ (+3 more)

### Community 155 - "Community 155"
Cohesion: 0.18
Nodes (10): JumpSearchDiagnostics, accepted, approachRejected, candidateLinks, highestRequiredSpeed, landingRejected, otherRejected, routeRejected (+2 more)

### Community 156 - "Community 156"
Cohesion: 0.25
Nodes (7): ENTINDEX(), INDEXENT(), ENTITY_KEYVALUE(), ENTITY_SET_KEYVALUE(), LOCALINFO(), SERVERINFO(), SET_SERVERINFO()

### Community 157 - "Community 157"
Cohesion: 0.24
Nodes (9): CBaseEntity, globalentity_s, levelName, name, pNext, state, globalentity_t, GLOBALESTATE (+1 more)

### Community 158 - "Community 158"
Cohesion: 0.20
Nodes (3): NPCControl::SetSelectedAttackDamage(), NPCControl::SetSize(), NPCControl::SpawnClass()

### Community 159 - "Community 159"
Cohesion: 0.22
Nodes (7): LogToFile(), SyPBDataLoad(), ErrorWindows(), OnPluginsLoaded(), Amxx_AddLog(), Amxx_APIVersion(), Amxx_RunSypb()

### Community 160 - "Community 160"
Cohesion: 0.22
Nodes (5): LanguageItem, original, translated, Localizer, m_langTab

### Community 161 - "Community 161"
Cohesion: 0.20
Nodes (10): FireDelay, maxFireBullets, minBurstPauseFactor, primaryBaseDelay, primaryMaxDelay, primaryMinDelay, secondaryBaseDelay, secondaryMaxDelay (+2 more)

### Community 162 - "Community 162"
Cohesion: 0.20
Nodes (10): PickupType, PICKTYPE_BUTTON, PICKTYPE_DEFUSEKIT, PICKTYPE_DROPPEDC4, PICKTYPE_GETENTITY, PICKTYPE_HOSTAGE, PICKTYPE_NONE, PICKTYPE_PLANTEDC4 (+2 more)

### Community 163 - "Community 163"
Cohesion: 0.20
Nodes (6): PrintType, PRINT_CENTER, PRINT_CHAT, PRINT_CONSOLE, Engine::MaintainClients(), Engine::PrintAllClients()

### Community 164 - "Community 164"
Cohesion: 0.20
Nodes (10): GameVars, GVAR_BUYTIME, GVAR_C4TIMER, GVAR_DEVELOPER, GVAR_FOOTSTEPS, GVAR_FREEZETIME, GVAR_FRIENDLYFIRE, GVAR_GRAVITY (+2 more)

### Community 166 - "Community 166"
Cohesion: 0.22
Nodes (9): NPC_ActionSequence, AS_ALL, AS_ATTACK, AS_ATTACK_GUN, AS_DAMAGE, AS_DEAD, AS_IDLE, AS_JUMP (+1 more)

### Community 167 - "Community 167"
Cohesion: 0.22
Nodes (9): NPCJumpDiagnosticState, NPC_JUMP_DIAG_CANCELLED, NPC_JUMP_DIAG_COMMIT_BLOCKED, NPC_JUMP_DIAG_IDLE, NPC_JUMP_DIAG_LANDED, NPC_JUMP_DIAG_LAUNCHED, NPC_JUMP_DIAG_NO_LINKS, NPC_JUMP_DIAG_NO_ROUTE (+1 more)

### Community 168 - "Community 168"
Cohesion: 0.22
Nodes (9): rcLayerRegion, base, layerId, layers, neis, nlayers, nneis, ymax (+1 more)

### Community 169 - "Community 169"
Cohesion: 0.22
Nodes (9): AimDest, AIM_CAMP, AIM_ENEMY, AIM_ENTITY, AIM_GRENADE, AIM_LASTENEMY, AIM_NAVPOINT, AIM_OVERRIDE (+1 more)

### Community 170 - "Community 170"
Cohesion: 0.22
Nodes (9): ChatType, CHAT_DEAD, CHAT_HELLO, CHAT_KILL, CHAT_NOKW, CHAT_NUM, CHAT_PLANTBOMB, CHAT_TEAMATTACK (+1 more)

### Community 171 - "Community 171"
Cohesion: 0.25
Nodes (8): amxx_module_info_s, author, libclass, library, logtag, name, reload, version

### Community 172 - "Community 172"
Cohesion: 0.25
Nodes (8): DirectStepEdgeCandidate, horizontalOffset, lowerEdge, lowerPoly, maximumHeightGap, overlapLength, upperEdge, upperPoly

### Community 173 - "Community 173"
Cohesion: 0.25
Nodes (8): Face, firstEdge, lightOffset, numEdges, plane, side, styles, texInfo

### Community 174 - "Community 174"
Cohesion: 0.25
Nodes (8): Leaf, ambient, contents, firstMarkSurface, maxs, mins, numMarkSurfaces, visofs

### Community 175 - "Community 175"
Cohesion: 0.25
Nodes (8): Model, firstFace, headNode, maxs, mins, numFaces, origin, visLeafs

### Community 176 - "Community 176"
Cohesion: 0.25
Nodes (8): amxx_module_info_s, author, libclass, library, logtag, name, reload, version

### Community 177 - "Community 177"
Cohesion: 0.25
Nodes (8): CollisionState, COSTATE_DUCK, COSTATE_JUMP, COSTATE_NOMOVE, COSTATE_PROBING, COSTATE_STRAFELEFT, COSTATE_STRAFERIGHT, COSTATE_UNDECIDED

### Community 178 - "Community 178"
Cohesion: 0.25
Nodes (8): MapType, MAP_AS, MAP_AWP, MAP_CS, MAP_DE, MAP_ES, MAP_FY, MAP_KA

### Community 179 - "Community 179"
Cohesion: 0.25
Nodes (8): StartMsg, CMENU_BUY, CMENU_CLASS, CMENU_IDLE, CMENU_RADIO, CMENU_SAY, CMENU_TEAM, CMENU_TEAMSAY

### Community 180 - "Community 180"
Cohesion: 0.25
Nodes (8): WeaponProperty, ammo1, ammo1Max, className, flags, id, position, slotID

### Community 181 - "Community 181"
Cohesion: 0.25
Nodes (8): LogMask, LM_ASSERT, LM_CONSOLE, LM_CRITICAL, LM_DEFAULT, LM_ERROR, LM_NOTICE, LM_WARNING

### Community 183 - "Community 183"
Cohesion: 0.29
Nodes (7): cl_enginefuncs_s, pDemoAPI, pEfxAPI, pEventAPI, pNetAPI, pTriAPI, pVoiceTweak

### Community 184 - "Community 184"
Cohesion: 0.29
Nodes (6): client_sprite_s, hspr, iRes, rc, szName, szSprite

### Community 185 - "Community 185"
Cohesion: 0.29
Nodes (7): SCREENINFO_s, charWidths, iCharHeight, iFlags, iHeight, iSize, iWidth

### Community 186 - "Community 186"
Cohesion: 0.29
Nodes (3): UTIL_MakeVectorsPrivate(), NavMeshJumpVelocity(), NPC::MoveAction()

### Community 187 - "Community 187"
Cohesion: 0.29
Nodes (7): ForwardParam, FP_ARRAY, FP_CELL, FP_DONE, FP_FLOAT, FP_STRING, FP_STRINGEX

### Community 188 - "Community 188"
Cohesion: 0.29
Nodes (7): NPC_AS_Action, ASC_ATTACK, ASC_DAMAGE, ASC_DEAD, ASC_IDLE, ASC_JUMP, ASC_MOVE

### Community 189 - "Community 189"
Cohesion: 0.29
Nodes (5): NPCControl::RemoveAll(), NPCControl::RemoveNPC(), NPCControl::SelectAll(), NPCControl::SelectClass(), NPCControl::SelectTeam()

### Community 190 - "Community 190"
Cohesion: 0.29
Nodes (5): Color, alpha, blue, green, red

### Community 191 - "Community 191"
Cohesion: 0.29
Nodes (5): DirectVertexHash, DirectVertexKey, x, y, z

### Community 192 - "Community 192"
Cohesion: 0.29
Nodes (7): Route, complete, end, goal, length, start, truncated

### Community 193 - "Community 193"
Cohesion: 0.29
Nodes (7): Node, children, firstFace, maxs, mins, numFaces, plane

### Community 194 - "Community 194"
Cohesion: 0.29
Nodes (7): dtNavMeshParams, maxPolys, maxTiles, orig, tileHeight, tileWidth, dtNavMesh::getParams()

### Community 195 - "Community 195"
Cohesion: 0.29
Nodes (7): ForwardParam, FP_ARRAY, FP_CELL, FP_DONE, FP_FLOAT, FP_STRING, FP_STRINGEX

### Community 196 - "Community 196"
Cohesion: 0.29
Nodes (7): SayText, chatDelay, chatProbability, entityIndex, lastUsedSentences, sayText, timeNextChat

### Community 197 - "Community 197"
Cohesion: 0.29
Nodes (7): SensingState, STATE_HEARENEMY, STATE_PICKUPITEM, STATE_SEEINGENEMY, STATE_THROWEXPLODE, STATE_THROWFLASH, STATE_THROWSMOKE

### Community 198 - "Community 198"
Cohesion: 0.29
Nodes (5): Color, alpha, blue, green, red

### Community 200 - "Community 200"
Cohesion: 0.33
Nodes (5): client_data_s, fov, iWeaponBits, origin, viewangles

### Community 201 - "Community 201"
Cohesion: 0.33
Nodes (6): AMX_NATIVE_INFO, MF_AddNatives(), MF_AddNewNatives(), MF_AmxReRegister(), MF_OverrideNatives(), OnAmxxAttach()

### Community 202 - "Community 202"
Cohesion: 0.33
Nodes (6): ForwardExecType, ET_CONTINUE, ET_IGNORE, ET_STOP, ET_STOP2, MF_RegisterForward()

### Community 203 - "Community 203"
Cohesion: 0.33
Nodes (6): DirectEdgeRef, edge, forward, highY, lowY, poly

### Community 204 - "Community 204"
Cohesion: 0.33
Nodes (6): NearDirectEdgeCandidate, error, leftEdge, leftPoly, rightEdge, rightPoly

### Community 205 - "Community 205"
Cohesion: 0.33
Nodes (6): AMX_NATIVE_INFO, MF_AddNatives(), MF_AddNewNatives(), MF_AmxReRegister(), MF_OverrideNatives(), OnAmxxAttach()

### Community 206 - "Community 206"
Cohesion: 0.33
Nodes (6): ForwardExecType, ET_CONTINUE, ET_IGNORE, ET_STOP, ET_STOP2, MF_RegisterForward()

### Community 207 - "Community 207"
Cohesion: 0.33
Nodes (5): int16, ExpData, damage, danger, value

### Community 208 - "Community 208"
Cohesion: 0.33
Nodes (6): LogLevel, LOG_DEFAULT, LOG_FATAL, LOG_IGNORE, LOG_MAKEWAYPOINT, LOG_WARNING

### Community 209 - "Community 209"
Cohesion: 0.33
Nodes (6): SkillDef, campEndDelay, campStartDelay, maxSurpriseTime, minSurpriseTime, recoilAmount

### Community 210 - "Community 210"
Cohesion: 0.33
Nodes (6): WaypointHeader, author, fileVersion, header, mapName, pointNumber

### Community 211 - "Community 211"
Cohesion: 0.33
Nodes (6): cvar_s, flags, name, next, string, value

### Community 212 - "Community 212"
Cohesion: 0.40
Nodes (3): 3.SwNPC, 2.SyPB API, 1.SyPB Bot

### Community 213 - "Community 213"
Cohesion: 0.40
Nodes (5): LibType, LibType_Class, LibType_Library, MF_AddLibraries(), MF_FindLibrary()

### Community 215 - "Community 215"
Cohesion: 0.40
Nodes (5): dtSegInterval, ref, tmax, tmin, insertInterval()

### Community 216 - "Community 216"
Cohesion: 0.40
Nodes (4): DirtyEntry, distance2, index, region

### Community 217 - "Community 217"
Cohesion: 0.40
Nodes (5): rcSweepSpan, id, nei, ns, rid

### Community 218 - "Community 218"
Cohesion: 0.40
Nodes (5): LibType, LibType_Class, LibType_Library, MF_AddLibraries(), MF_FindLibrary()

### Community 219 - "Community 219"
Cohesion: 0.40
Nodes (5): uint16, Vis_t, crouch, stand, FixedUnsigned16()

### Community 220 - "Community 220"
Cohesion: 0.40
Nodes (5): Team, TEAM_COUNT, TEAM_COUNTER, TEAM_TERRORIST, BotControl::RemoveFromTeam()

### Community 221 - "Community 221"
Cohesion: 0.40
Nodes (5): mstudiobbox_s, bbmax, bbmin, bone, group

### Community 223 - "Community 223"
Cohesion: 0.50
Nodes (4): DirectTriangle, area, ownerId, v

### Community 224 - "Community 224"
Cohesion: 0.50
Nodes (4): TexInfo, flags, mipTex, vecs

### Community 225 - "Community 225"
Cohesion: 0.50
Nodes (3): PushFloor, foot, mover

### Community 226 - "Community 226"
Cohesion: 0.50
Nodes (4): CollisionProbe, COPROBE_DUCK, COPROBE_JUMP, COPROBE_STRAFE

### Community 227 - "Community 227"
Cohesion: 0.50
Nodes (4): GraphicalMenu, GMENU_COUNTER, GMENU_TEAM, GMENU_TERRORIST

### Community 228 - "Community 228"
Cohesion: 0.50
Nodes (4): ReloadState, RSTATE_NONE, RSTATE_PRIMARY, RSTATE_SECONDARY

### Community 230 - "Community 230"
Cohesion: 0.50
Nodes (4): TraceTarget, HULL_HEAD, HULL_IGNORE, HULL_POINT

### Community 231 - "Community 231"
Cohesion: 0.67
Nodes (3): EGON_FIRESTATE, FIRE_CHARGE, FIRE_OFF

### Community 232 - "Community 232"
Cohesion: 0.67
Nodes (3): dtPolyState, area, flags

## Knowledge Gaps
- **2101 isolated node(s):** `m_actMessageIndex`, `m_actualReactionTime`, `m_agressionLevel`, `m_aimFlags`, `m_aimSpeed` (+2096 more)
  These have ≤1 connection - possible missing edges. (Counts symbols only; 3269 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **36 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `Bot` connect `Community 0` to `Community 6`, `Community 11`, `Community 14`, `Community 15`, `Community 17`, `Community 23`, `Community 37`, `Community 56`, `Community 137`, `Community 151`, `Community 162`, `Community 177`, `Community 196`?**
  _High betweenness centrality (0.108) - this node is a cross-community bridge._
- **Are the 7 inferred relationships involving `NPC` (e.g. with `TakeDamage()` and `NPCControl::AddNPC()`) actually correct?**
  _`NPC` has 7 INFERRED edges - model-reasoned connections that need verification._
- **What connects `m_actMessageIndex`, `m_actualReactionTime`, `m_agressionLevel` to the rest of the system?**
  _2101 weakly-connected nodes found - possible missing edges._
- **Should `Community 0` be split into smaller, more focused modules?**
  _Cohesion score 0.008517156862745097 - nodes in this community are weakly interconnected._
- **Why does `BOOL` connect `Community 78` to `Community 6`, `Community 24`, `Community 36`, `Community 43`, `Community 45`, `Community 50`, `Community 52`, `Community 60`, `Community 103`, `Community 110`, `Community 134`, `Community 151`, `Community 229`?**
  _High betweenness centrality (0.062) - this node is a cross-community bridge._
- **Are the 37 inferred relationships involving `dtNavMesh` (e.g. with `BuildConnectionDebugEndpoints()` and `CollectWalls()`) actually correct?**
  _`dtNavMesh` has 37 INFERRED edges - model-reasoned connections that need verification._
- **Should `Community 1` be split into smaller, more focused modules?**
  _Cohesion score 0.017805232558139535 - nodes in this community are weakly interconnected._