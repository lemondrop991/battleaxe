
#include "core.h"

NPC::NPC(const char *className, const char *modelName, float maxHealth, float maxSpeed, int team)
{
	NewNPCSetting();

	m_iEntity = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));

	if (FNullEnt(m_iEntity))
		return;

	pev = VARS(m_iEntity);
	pev->classname = ALLOC_STRING(className);
	pev->model = MAKE_STRING(modelName);

	pev->flags |= FL_MONSTER;

	pev->movetype = MOVETYPE_PUSHSTEP;
	pev->solid = SOLID_SLIDEBOX;
	pev->takedamage = DAMAGE_NO;
	pev->deadflag = DEAD_DEAD;
	pev->max_health = maxHealth;
	pev->gravity = 1.0f;
	pev->maxspeed = maxSpeed;

	SET_MODEL(m_iEntity, (char *)STRING(pev->model));
	pev->modelindex = PRECACHE_MODEL((char*)STRING(pev->model));
	pev->framerate = 1.0;
	pev->frame = 0;

	m_npcSize[0] = Vector(-16.0f, -16.0f, -36.0f);
	m_npcSize[1] = Vector(16.0f, 16.0f, 36.0f);

	m_npcTeam = team;

	MF_ExecuteForward(g_callAddNPC, (cell)ENTINDEX(m_iEntity));
}

void NPC::Remove()
{
	m_workNPC = false;

	SetUpNPCWeapon("null");

	ReleaseHookFunction(this);

	if (pev != null && !FNullEnt(m_iEntity) && pvData == m_iEntity->pvPrivateData)
	{
		SetEntityAction(ENTINDEX(m_iEntity), -1, -1);
		REMOVE_ENTITY(m_iEntity);
	}
}

void NPC::NewNPCSetting(void)
{
	pev = null;
	m_iEntity = null;
	pvData = null;
	vtable = null;
	vFcTraceAttack = null;
	vFcTakeDamage = null;

	m_needRemove = false;
	m_workNPC = false;
	m_nextThinkTime = gpGlobals->time + 999.9f;
	m_pmodel = null;
	m_weaponModel = null;

	m_navNode = null;
	m_navNodeStart = null;

	BaseSequence();
#ifdef NON_WORK_ON_NONPLAYER_ENTITY
	m_gaitSequence[AS_IDLE] = -1;
	m_gaitSequence[AS_MOVE] = -1;
#endif

	m_needFootStep = true;

	m_findEnemyMode = 1;
	m_bloodColor = BLOOD_COLOR_RED;
	m_damageMultiples = 1.0f;
	m_missArmor = false;

	m_addFrags = 0;
	m_addMoney = 0;
	m_deadRemoveTime = 5.0f;

	m_attackDamage = 20.0f;
	m_attackCount = 1;
	m_attackDistance = 64.0f;
	m_attackDelayTime = 3.1f;

	m_npcTeam = -1;
	m_npcClass = -1;
	ResetNPC();
}

void NPC::ResetNPC(void)
{
	m_enemy = null;
	m_enemyUpdateTime = -1.0f;
	m_moveTargetEntity = null;
	m_followEntity = null;

	m_lookAt = nullvec;
	m_destOrigin = nullvec;
	m_moveSpeed = 0.0f;
	m_jumpAction = false;

	m_deadActionTime = -1.0f;
	m_changeActionTime = -1.0f;
	m_setFootStepSoundTime = -1.0f;

	m_currentWaypointIndex = -1;
	m_navRetryTime = -1.0f;
	m_directBlockedUntil = -1.0f;
	m_directMove = false;
	m_directClear = false;
	m_directCheckTime = -1.0f;
	m_navMeshMove = false;
	m_navPathCount = 0;
	m_navPathIndex = 0;
	m_navPathTime = -1.0f;
	m_blockedWaypointFrom = -1;
	m_blockedWaypointTo = -1;
	m_blockedWaypointUntil = -1.0f;
	m_waitLadderTime = -1.0f;
	m_goalWaypoint = -1;
	m_desiredVelocity = nullvec;

	m_asTime = 0.0f;

	m_attackCountCheck = 0;
	m_attackTime = 0.0f;
	m_attackCountTime = 0.0f;

	m_checkStuckTime = -1.0f;
	m_prevOrigin = nullvec;

	m_npcAS = ASC_IDLE;
	m_task = TASK_BASE;

	m_iDamage = false;

	m_goalWaypointAPI = -1;
	m_enemyAPI = null;

	DeleteSearchNodes();
}

void NPC::Think(void)
{
	if (!g_swnpcRun || g_changeWaypoint || g_numWaypoints == -1)
		return;

	if (!m_workNPC)
		return;

	if (MF_ExecuteForward(g_callThink_Pre, (cell)ENTINDEX(m_iEntity)))
		return;

	float nextThinkTime = 1.0f / 10.0f;
	nextThinkTime *= (IS_DEDICATED_SERVER() ? 1.5f : 1);
	nextThinkTime *= ((g_npcManager->g_SwNPCNum > 32 ? 1.5f : 1));

	m_frameInterval = gpGlobals->time - m_lastThinkTime;
	m_lastThinkTime = gpGlobals->time;
	m_nextThinkTime = gpGlobals->time + nextThinkTime;

	if (!IsAlive(m_iEntity))
	{
		if (m_deadActionTime == -1.0f)
		{
			m_deadActionTime = gpGlobals->time + m_deadRemoveTime;
			m_changeActionTime = -1.0f;
			m_setFootStepSoundTime = gpGlobals->time + m_deadRemoveTime;

			pev->velocity = nullvec;
			pev->takedamage = DAMAGE_NO;
			pev->solid = SOLID_NOT;

			m_npcAS |= ASC_DEAD;
			PlayNPCSound(NS_DEAD);
		}
		else if (m_changeActionTime <= gpGlobals->time)
				pev->deadflag = DEAD_DEAD;

		if (m_deadActionTime <= gpGlobals->time)
			m_needRemove = true;
	}
	else
	{
		NPCAi();

		if (static_cast<int>(CVAR_GET_FLOAT("sypb_debug")) >= DEBUG_SWNPC && IsValidPlayer(g_hostEntity) && g_npcManager->g_debugNPC == this)
			DebugModeMsg();
	}
	NPCAction();

	pev->nextthink = m_nextThinkTime;
	MF_ExecuteForward(g_callThink_Post, (cell)ENTINDEX(m_iEntity));
}

void NPC::Spawn(Vector origin)
{
	pev->solid = SOLID_SLIDEBOX;
	pev->takedamage = DAMAGE_AIM;
	pev->deadflag = DEAD_NO;
	pev->health = pev->max_health;
	pev->fixangle = true;

	m_crouchAction = false;
	m_crouchDelayTime = gpGlobals->time;
	SetNPCSize();
	SET_ORIGIN(m_iEntity, origin);
	m_pmodel = null;

	DROP_TO_FLOOR(m_iEntity);

	CheckEntityStuck(pev->origin, true);

	pev->animtime = gpGlobals->time;
	pev->nextthink = m_nextThinkTime = gpGlobals->time + 0.05f;
	m_frameInterval = gpGlobals->time;

	m_iDamage = false;
	SetEntityAction(ENTINDEX(m_iEntity), m_npcTeam, 1);

	m_workNPC = true;
}

void NPC::NPCAi(void)
{
	m_npcAS = ASC_IDLE;
	m_moveSpeed = 0.0f;
	m_deadActionTime = -1.0f;

	m_destOrigin = nullvec;
	FindWaypoint();

	FindEnemy();
	NPCTask();

	if (m_destOrigin == nullvec && m_currentWaypointIndex != -1)
	{
		m_destOrigin = m_waypointOrigin;
		m_lookAt = m_destOrigin;
		m_moveSpeed = pev->maxspeed;
	}

	if (m_iDamage)
	{
		m_changeActionTime = -1.0f;
		m_setFootStepSoundTime = gpGlobals->time + 2.0f;
		m_npcAS |= ASC_DAMAGE;
		m_iDamage = false;
	}
}

void NPC::NPCAction(void)
{
	FacePosition();
	MoveAction();

	ChangeAnim();
}

void NPC::NPCTask(void)
{
	if (m_task & TASK_ENEMY)
		TaskEnemy();
	else if (m_task & TASK_MOVETOTARGET)
		TaskMoveTarget();
	else
		TaskBase();
}

void NPC::TaskBase(void)
{
	if (m_goalWaypointAPI != -1)
	{
		if (m_goalWaypointAPI != m_goalWaypoint)
		{
			DeleteSearchNodes();
			m_goalWaypoint = m_goalWaypointAPI;
		}
	}
	else if (m_followEntity != null)
	{
		TaskB_FollowEntity();
		return;
	}

	if (DoWaypointNav())
	{
		m_goalWaypoint = -1;

		if (m_goalWaypointAPI != -1 && m_goalWaypointAPI == m_currentWaypointIndex)
			m_goalWaypointAPI = -1;
	}

	if (!GoalIsValid())
	{
		if (m_goalWaypoint == -1)
			m_goalWaypoint = RANDOM_LONG(0, g_numWaypoints - 1);

		FindWaypoint();

		DeleteSearchNodes();
		FindShortestPath(m_currentWaypointIndex, m_goalWaypoint);
	}
}

void NPC::TaskEnemy(void)
{
	if (FNullEnt(m_enemy) || !IsAlive(m_enemy))
		return;

	NavigateToEntity(m_enemy, (m_attackDistance > 8.0f) ? (m_attackDistance - 8.0f) : 0.0f);
	AttackAction();
}

void NPC::TaskMoveTarget(void)
{
	if (FNullEnt(m_moveTargetEntity) || !IsAlive(m_moveTargetEntity))
		return;

	const float stopDistance = (m_attackDistance > 8.0f) ? (m_attackDistance - 8.0f) : 0.0f;
	NavigateToEntity(m_moveTargetEntity, stopDistance);

	if (GetDistance(pev->origin, GetEntityOrigin(m_moveTargetEntity)) <= m_attackDistance &&
		IsEnemyViewable(m_moveTargetEntity))
		SetEnemy(m_moveTargetEntity);
}

void NPC::TaskB_FollowEntity(void)
{
	if (FNullEnt(m_followEntity) || !IsAlive(m_followEntity))
	{
		m_followEntity = null;
		m_directMove = false;
		return;
	}

	NavigateToEntity(m_followEntity, 72.0f);
}

void NPC::FindEnemy(void)
{
	if (m_enemyAPI != null && (FNullEnt(m_enemyAPI) || !IsAlive(m_enemyAPI) || GetTeam(m_enemyAPI) == m_npcTeam))
		m_enemyAPI = null;

	if (!FNullEnt(m_enemy))
	{
		if (!IsAlive(m_enemy) || GetTeam(m_enemy) == m_npcTeam)
			SetEnemy(null);
	}

	if (!FNullEnt(m_moveTargetEntity))
	{
		if (!IsAlive(m_moveTargetEntity) || GetTeam(m_moveTargetEntity) == m_npcTeam)
			SetMoveTarget(null);
	}

	if (m_findEnemyMode == 0)
		return;

	edict_t *targetEntity = null;
	edict_t *lastCheckEntity = null;
	float enemy_distance = 9999.9f;

	if (!FNullEnt(m_enemy))
		targetEntity = m_enemy;
	else if (!FNullEnt(m_moveTargetEntity))
		targetEntity = m_moveTargetEntity;

	if (!FNullEnt(targetEntity))
	{
		if (m_enemyUpdateTime > gpGlobals->time)
			return;

		enemy_distance = GetEntityDistance(targetEntity);
	}

	edict_t* entity = null;
	if (!FNullEnt(m_enemyAPI))
	{
		targetEntity = m_enemyAPI;
		enemy_distance = GetEntityDistance(m_enemyAPI);
	}
	else
	{
		ResetCheckEnemy();

		for (int i = 0; i < checkEnemyNum; i++)
		{
			if (m_checkEnemy[i] == null)
				continue;

			entity = m_checkEnemy[i];
			if (IsEnemyViewable(entity))
			{
				enemy_distance = m_checkEnemyDistance[i];
				targetEntity = entity;
				lastCheckEntity = entity;

				break;
			}
		}
	}

	if (!FNullEnt(m_moveTargetEntity) && m_moveTargetEntity != targetEntity)
	{
		if (m_currentWaypointIndex != g_waypoint->GetEntityWpIndex(targetEntity))
		{
			float distance = GetEntityDistance(m_moveTargetEntity);
			if (distance <= enemy_distance + 400.0f)
			{
				enemy_distance = distance;
				targetEntity = null;
			}
		}
	}

	if (!FNullEnt(targetEntity))
	{
		if (lastCheckEntity != targetEntity && !IsEnemyViewable(targetEntity))
		{
			if (targetEntity == m_enemyAPI)
			{
				SetMoveTarget(targetEntity);
				return;
			}

			targetEntity = null;
		}
	}

	if (!FNullEnt(m_enemy) && FNullEnt (targetEntity))
	{
		SetMoveTarget(m_enemy);
		return;
	}

	if (!FNullEnt(targetEntity))
	{
		if (m_attackDistance <= 300.0f)
		{
			bool moveTarget = true;
			int srcIndex = g_waypoint->GetEntityWpIndex(m_iEntity);
			const int destIndex = g_waypoint->GetEntityWpIndex(targetEntity);

			enemy_distance = GetDistance(pev->origin, GetEntityOrigin (targetEntity));

			if (srcIndex == destIndex || m_currentWaypointIndex == destIndex)
				moveTarget = false;
			else if (enemy_distance <= m_attackDistance)
				moveTarget = false;
			else if (m_attackDistance <= 120.0f)
			{
				if (targetEntity == m_moveTargetEntity && &m_navNode[0] != null)
				{
					if (m_navNode->index == destIndex)
						moveTarget = false;
				}
				else
				{
					int movePoint = 0;
					while (srcIndex != destIndex && movePoint < 99 && srcIndex >= 0 && destIndex >= 0)
					{
						srcIndex = *(g_waypoint->m_pathMatrix + (srcIndex * g_numWaypoints) + destIndex);
						if (srcIndex < 0)
							continue;

						movePoint++;
					}

					if ((enemy_distance <= 120.0f && movePoint <= 2) ||
						(targetEntity == m_moveTargetEntity && movePoint <= 1))
						moveTarget = false;
				}
			}

			if (!moveTarget)
			{
				SetEnemy(targetEntity);

				return;
			}

			SetMoveTarget(targetEntity);
		}
		else
			SetEnemy(targetEntity);
	}
}

void NPC::ResetCheckEnemy(void)
{
	int i, y, z;
	edict_t* entity = null;
	m_checkEnemyNum = 0;
	for (i = 0; i < checkEnemyNum; i++)
	{
		m_allEnemy[i] = null;
		m_allEnemyDistance[i] = 9999.9f;

		m_checkEnemy[i] = null;
		m_checkEnemyDistance[i] = 9999.9f;
	}

	for (i = 0; i < gpGlobals->maxClients; i++)
	{
		entity = INDEXENT(i + 1);
		if (!IsAlive(entity) || GetTeam(entity) == m_npcTeam || m_iEntity == entity)
			continue;

		m_allEnemy[m_checkEnemyNum] = entity;
		m_allEnemyDistance[m_checkEnemyNum] = GetEntityDistance(entity);
		m_checkEnemyNum++;
	}

	for (i = 0; i < MAX_NPC; i++)
	{
		NPC* npc = g_npcManager->IsSwNPCForNum(i);
		if (npc == null)
			continue;

		entity = npc->m_iEntity;
		if (FNullEnt(entity) || !IsAlive(entity) || GetTeam(entity) == m_npcTeam)
			continue;

		if (entity->v.effects & EF_NODRAW || entity->v.takedamage == DAMAGE_NO)
			continue;

		m_allEnemy[m_checkEnemyNum] = entity;
		m_allEnemyDistance[m_checkEnemyNum] = GetEntityDistance(entity);
		m_checkEnemyNum++;
	}

	for (i = 0; i < m_checkEnemyNum; i++)
	{
		for (y = 0; y < m_checkEnemyNum; y++)
		{
			if (m_allEnemyDistance[i] > m_checkEnemyDistance[y])
				continue;

			if (m_allEnemyDistance[i] == m_checkEnemyDistance[y])
			{
				if (GetDistance(pev->origin, GetEntityOrigin(m_allEnemy[i])) >
					GetDistance(pev->origin, GetEntityOrigin(m_checkEnemy[y])))
					continue;
			}

			for (z = m_checkEnemyNum - 1; z >= y; z--)
			{
				if (z == m_checkEnemyNum - 1)
					continue;

				if (m_checkEnemy[z] != null && (z + 1) < checkEnemyNum)
				{
					m_checkEnemy[z + 1] = m_checkEnemy[z];
					m_checkEnemyDistance[z + 1] = m_checkEnemyDistance[z];
				}
			}

			m_checkEnemy[y] = m_allEnemy[i];
			m_checkEnemyDistance[y] = m_allEnemyDistance[i];

			break;
		}
	}
}

void NPC::SetEnemy(edict_t *entity)
{
	if (FNullEnt(entity) || !IsAlive(entity))
	{
		if (!FNullEnt(m_enemy))
		{
			LoadEntityWaypointPoint(m_iEntity, m_enemy);

			m_currentWaypointIndex = -1;
			FindWaypoint();
		}

		m_enemy = null;
		m_task &= ~TASK_ENEMY;
		m_enemyUpdateTime = -1.0f;
		return;
	}

	SetMoveTarget(null);

	m_enemy = entity;
	m_task |= TASK_ENEMY;

	m_enemyUpdateTime = gpGlobals->time + 1.5f;
}

void NPC::SetMoveTarget(edict_t *entity)
{
	if (FNullEnt(entity) || !IsAlive(entity))
	{
		if (!FNullEnt(m_moveTargetEntity))
		{
			LoadEntityWaypointPoint(m_iEntity, m_moveTargetEntity);

			m_currentWaypointIndex = -1;
			FindWaypoint();
		}

		m_moveTargetEntity = null;
		m_task &= ~TASK_MOVETOTARGET;
		m_enemyUpdateTime = -1.0f;
		return;
	}

	if (!FNullEnt (m_enemy) || m_moveTargetEntity != entity)
	{
		LoadEntityWaypointPoint(entity);
		LoadEntityWaypointPoint(m_iEntity, entity);
		m_currentWaypointIndex = -1;

		FindWaypoint();
	}
	
	SetEnemy(null);

	m_moveTargetEntity = entity;
	m_task |= TASK_MOVETOTARGET;
	m_enemyUpdateTime = gpGlobals->time + 0.3f;
}

float NPC::GetEntityDistance(edict_t *entity)
{
	if (FNullEnt(entity))
		return 9999.9f;

	const float distance = GetDistance(pev->origin, GetEntityOrigin (entity));
	if (m_attackDistance >= 120.0f || distance <= 60.0f)
		return distance;

	const int srcIndex = m_currentWaypointIndex;
	const int destIndex = g_waypoint->GetEntityWpIndex(entity);

	if (srcIndex < 0 || srcIndex >= g_numWaypoints || destIndex < 0 || destIndex >= g_numWaypoints ||
		srcIndex == destIndex)
		return distance;

	for (int j = 0; j < Const_MaxPathIndex; j++)
	{
		if (g_waypoint->g_wpConnectionIndex[srcIndex][j] != destIndex)
			continue;

		if (g_waypoint->g_wpConnectionFlags[srcIndex][j] & PATHFLAG_JUMP)
			break;

		return distance;
	}

	const float wpDistance = *(g_waypoint->m_distMatrix + (srcIndex * g_numWaypoints) + destIndex);
	if (wpDistance <= distance)
		return distance;

	return wpDistance;
}

Vector NPC::GetBaseSizeOrigin(void)
{
	return GetBottomOrigin(m_iEntity) + Vector (0, 0, 36);
}

void NPC::AttackAction(void)
{
	if (FNullEnt(m_enemy) || !IsAlive(m_enemy))
		return;

	if (GetDistance(pev->origin, GetEntityOrigin(m_enemy)) > m_attackDistance)
		return;

	m_moveSpeed = 0.0f;

	TraceResult tr;

	if ((m_attackTime + m_attackDelayTime) <= gpGlobals->time)
	{
		TraceLine(pev->origin, GetEntityOrigin (m_enemy), dont_ignore_monsters, ignore_glass, m_iEntity, &tr);
		if (FNullEnt (tr.pHit))
			return;

		m_attackTime = gpGlobals->time;
		m_attackCountCheck = m_attackCount;
	}

	if (m_attackCountCheck > 0 && m_attackCountTime <= gpGlobals->time)
	{
		m_attackCountTime = gpGlobals->time + (1.0f / m_attackCount);

		m_npcAS |= ASC_ATTACK;
		m_changeActionTime = -1.0f;
		m_setFootStepSoundTime = gpGlobals->time + 2.0f;
		PlayNPCSound(NS_ATTACK);

		const Vector vecDir = gpGlobals->v_forward + RANDOM_FLOAT(-1, 1) * 0.15 * gpGlobals->v_right + RANDOM_FLOAT(-1, 1) * 0.15 * gpGlobals->v_up;

		Vector vecAng;
		VEC_TO_ANGLES(GetEntityOrigin(m_enemy) - pev->origin, vecAng);
		vecAng.x *= -1.0f;
		MakeVectors(vecAng);
		const Vector aimDest = pev->origin + gpGlobals->v_forward * (m_attackDistance + 1);

		TraceLine(pev->origin, aimDest, dont_ignore_monsters, dont_ignore_glass, m_iEntity, &tr);
		TraceAttack(tr.pHit, m_iEntity, m_attackDamage, vecDir, &tr, 0);

		m_attackCountCheck--;
		if (m_attackCountCheck == 0)
			m_attackTime = gpGlobals->time;
	}

	return;
}

bool NPC::IsEnemyViewable(edict_t *entity)
{
	if (FNullEnt(entity) || !IsAlive(entity))
		return false;

	if (entity->v.takedamage == DAMAGE_NO)
		return false;

	TraceResult tr;
	TraceLine(pev->origin, GetEntityOrigin (entity), ignore_monsters, ignore_glass, m_iEntity, &tr);
	if (tr.pHit == ENT(entity) || tr.flFraction >= 1.0f)
		return true;

	return false;
}

void NPC::FacePosition(void)
{
	Vector direction = m_lookAt;
	VEC_TO_ANGLES((m_lookAt - pev->origin), direction);
	direction.x *= -1.0f;

	direction.x = 360.0f / 65536.0f * (static_cast <int> ((direction.x + 180.0f) * (65536.0f / 360.0f)) & 65535) - 180.0f;
	direction.y = 360.0f / 65536.0f * (static_cast <int> ((direction.y + 180.0f) * (65536.0f / 360.0f)) & 65535) - 180.0f;
	direction.z = 0.0f;

	pev->angles = direction;
	pev->angles.x = 0.0f;
}

void NPC::MoveAction(void)
{
	if (m_waitLadderTime > gpGlobals->time)
		return;

	if (m_currentWaypointIndex >= 0 && m_currentWaypointIndex < g_numWaypoints &&
		((g_waypoint->g_waypointPointFlag[m_currentWaypointIndex] & WAYPOINT_LADDER &&
		GetDistance2D(pev->origin, g_waypoint->g_waypointPointOrigin[m_currentWaypointIndex]) <= 10.0f) ||
		(m_oldNavIndex >= 0 && m_oldNavIndex < g_numWaypoints && g_waypoint->g_waypointPointFlag[m_oldNavIndex] & WAYPOINT_LADDER &&
			GetDistance2D(pev->origin, g_waypoint->g_waypointPointOrigin[m_oldNavIndex]) <= 10.0f)))
	{
		if (pev->movetype != MOVETYPE_FLY)
			m_setFootStepSoundTime = gpGlobals->time;

		pev->movetype = MOVETYPE_FLY;
	}
	else if (pev->movetype != MOVETYPE_PUSHSTEP)
	{
		pev->movetype = MOVETYPE_PUSHSTEP;
		m_setFootStepSoundTime = gpGlobals->time;
	}

	float oldSpeed = pev->speed;
	if (m_moveSpeed == 0.0f || !IsAlive (m_iEntity))
	{
		// Do not retain horizontal chase velocity after navigation has reached
		// its stop distance; PUSHSTEP otherwise carries the NPC past the target.
		pev->velocity.x = 0.0f;
		pev->velocity.y = 0.0f;
		if (pev->movetype == MOVETYPE_FLY)
			pev->velocity.z = 0.0f;

		pev->speed = m_moveSpeed;
		if (!IsOnLadder(m_iEntity))
			DROP_TO_FLOOR(m_iEntity);
		return;
	}

	const Vector oldVelocity = pev->velocity;
	Vector vecMove = m_destOrigin - pev->origin;
	float trueSpeed = 0.0f;

	bool ladderMove = IsOnLadder(m_iEntity);
	if (ladderMove)
	{
		if (m_destOrigin.z > pev->origin.z)
			vecMove = Vector(0, 0, pev->maxspeed);
		else if (m_destOrigin.z < pev->origin.z && IsOnFloor(m_iEntity) && GetDistance2D(m_destOrigin - pev->origin) >= 2.0f)
		{
			vecMove.z -= vecMove.z;
			ladderMove = false;
		}
	}

	if (ladderMove)
		pev->velocity = vecMove * sqrt(m_moveSpeed * m_moveSpeed / (vecMove.x * vecMove.x + vecMove.y * vecMove.y + vecMove.z * vecMove.z));
	else
	{
		Vector vecFwd, vecAng;
		VEC_TO_ANGLES(vecMove, vecAng);
		vecAng = Vector(0.0f, vecAng.y, 0.0f);
		UTIL_MakeVectorsPrivate(vecAng, vecFwd, null, null);

		pev->velocity.x = vecFwd.x * m_moveSpeed;
		pev->velocity.y = vecFwd.y * m_moveSpeed;
	} 

	Vector crouchSize = m_npcSize[1];
	if (!m_crouchAction && pev->flags & FL_DUCKING && m_crouchDelayTime < gpGlobals->time)
	{
		pev->flags &= ~FL_DUCKING;
		SetNPCSize();
		if (CheckEntityStuck(pev->origin))
			m_crouchAction = true;
	}

	if (m_crouchAction && !(pev->flags & FL_DUCKING))
	{
		crouchSize.z = 0.0f;
		SetNPCSize(m_npcSize[0], crouchSize);
		pev->flags |= FL_DUCKING;

		m_crouchDelayTime = gpGlobals->time + 0.5f;
	}

	if (m_jumpAction)
	{
		m_npcAS |= ASC_JUMP;

		if (m_desiredVelocity != nullvec)
		{
			pev->velocity = m_desiredVelocity;
			m_desiredVelocity = nullvec;
		}
		pev->velocity.z = 270.0f + ((pev->flags & FL_DUCKING) ? 36.0f : 32.0f);
	
		m_crouchAction = true;
		m_jumpAction = false;
	}

	bool onFloor = IsOnFloor(m_iEntity);
	trueSpeed = GetDistance2D(oldVelocity);

	if (onFloor && trueSpeed > 0.0f)
	{
		Vector vecAng;
		VEC_TO_ANGLES(vecMove, vecAng);
		vecAng = Vector(0.0f, vecAng.y, 0.0f);
		MakeVectors(vecAng);

		const Vector src = pev->origin;
		const Vector dest = GetBottomOrigin(m_iEntity) + gpGlobals->v_forward * 32;

		TraceResult tr;
		TraceHull(src, dest, ignore_monsters, head_hull, m_iEntity, &tr);
		if (tr.flFraction < 1.0f && !tr.fAllSolid && !tr.fStartSolid && FNullEnt(tr.pHit))
		{
			float newOriginZ = pev->origin.z + (tr.vecEndPos.z - GetBottomOrigin(m_iEntity).z) - 18;

			if (newOriginZ > pev->origin.z && (newOriginZ - pev->origin.z) < 16.1f && 
				!CheckEntityStuck(Vector(pev->origin.x, pev->origin.y, newOriginZ + 1)))
				pev->origin.z = newOriginZ + 1;
		}
	}

	CheckStuck(oldSpeed);
	pev->speed = m_moveSpeed;

	if (onFloor)
	{
		if (trueSpeed > 10.0f || trueSpeed < -10.0f)
		{
			m_npcAS |= ASC_MOVE;
			if ((trueSpeed >= (pev->maxspeed / 2) || trueSpeed <= (-pev->maxspeed / 2)))
			{
				if (m_setFootStepSoundTime <= gpGlobals->time)
				{
					m_setFootStepSoundTime = gpGlobals->time + 0.3f;
					PlayNPCSound(NS_FOOTSTEP);
				}
			}
		}
	}
	else if (pev->movetype == MOVETYPE_FLY)
	{
		if ((trueSpeed > 10.0f || trueSpeed < -10.0f) && (trueSpeed >= (pev->maxspeed / 2) || trueSpeed <= (-pev->maxspeed / 2)))
		{
			if (m_setFootStepSoundTime <= gpGlobals->time)
			{
				m_setFootStepSoundTime = gpGlobals->time + 0.2f;
				PlayNPCSound(NS_FOOTSTEP);
			}
		}
	}
}

// Walks the NPC's hull toward the destination in short steps, the way it would
// move: over slopes and stairs, but not through walls or off ledges.
bool NPC::IsDirectPathClear(Vector destination)
{
	if (FNullEnt(m_iEntity))
		return false;

	const float stepLength = 16.0f;
	const float stepHeight = 17.0f;
	const float maxDrop = 32.0f;

	Vector position = GetBaseSizeOrigin() + Vector(0.0f, 0.0f, 1.0f);
	const float distance = GetDistance2D(position, destination);
	if (distance > 4096.0f)
		return false;

	// Use the floor under the destination, so a jumping or crouching target
	// does not count as a change of height.
	TraceResult tr;
	TraceLine(destination, destination - Vector(0.0f, 0.0f, 256.0f),
		ignore_monsters, ignore_glass, m_iEntity, &tr);
	if (tr.flFraction >= 1.0f)
		return false;

	const float goalHeight = tr.vecEndPos.z + 36.0f;

	const int steps = static_cast<int>(distance / stepLength) + 1;
	Vector step = destination - position;
	step.x /= steps;
	step.y /= steps;
	step.z = 0.0f;

	for (int i = 0; i < steps; i++)
	{
		Vector next = position + step;
		TraceHull(position, next, ignore_monsters, human_hull, m_iEntity, &tr);

		if (tr.fStartSolid || tr.fAllSolid || tr.flFraction < 1.0f)
		{
			// Blocked at this height: try again from one step higher.
			const Vector raised = position + Vector(0.0f, 0.0f, stepHeight);
			next = raised + step;
			TraceHull(raised, next, ignore_monsters, human_hull, m_iEntity, &tr);
			if (tr.fStartSolid || tr.fAllSolid || tr.flFraction < 1.0f)
				return false;
		}

		// Settle onto the floor; nothing within reach means a ledge or a pit.
		const Vector below = Vector(next.x, next.y, position.z - maxDrop);
		TraceHull(next, below, ignore_monsters, human_hull, m_iEntity, &tr);
		if (tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 1.0f)
			return false;

		position = tr.vecEndPos;
	}

	return fabs(position.z - goalHeight) <= 45.0f;
}

bool NPC::NavigateToEntity(edict_t *entity, float stopDistance)
{
	if (FNullEnt(entity) || !IsAlive(entity))
		return false;

	const Vector targetOrigin = GetEntityOrigin(entity);
	const float distance = GetDistance2D(pev->origin, targetOrigin);
	Vector approachOrigin = targetOrigin;

	if (distance > stopDistance)
	{
		Vector away = pev->origin - targetOrigin;
		const float length = GetDistance2D(away);
		if (length > 0.01f)
		{
			away.x /= length;
			away.y /= length;
			approachOrigin = approachOrigin + away * stopDistance;
		}
	}

	const Vector directDestination = (distance <= stopDistance) ? targetOrigin : approachOrigin;
	// The walk test costs many traces, so reuse its result briefly.
	if (gpGlobals->time >= m_directCheckTime)
	{
		m_directClear = IsDirectPathClear(directDestination);
		m_directCheckTime = gpGlobals->time + 0.3f;
	}

	if (gpGlobals->time >= m_directBlockedUntil && m_directClear)
	{
		if (!m_directMove)
		{
			DeleteSearchNodes();
			m_goalWaypoint = -1;
			m_crouchAction = false;
		}

		m_directMove = true;
		m_navRetryTime = -1.0f;
		m_navPathTime = -1.0f; // any navmesh path is now stale
		m_lookAt = targetOrigin;

		if (distance <= stopDistance)
		{
			m_destOrigin = pev->origin;
			m_moveSpeed = 0.0f;
		}
		else
		{
			m_destOrigin = approachOrigin;
			m_moveSpeed = pev->maxspeed;
		}

		return true;
	}

	if (NavigateByMesh(targetOrigin))
		return true;

	// Waypoints are not tracked during direct or navmesh movement, so the last
	// route node may be far behind us. Re-anchor before routing again.
	if (m_directMove || m_navMeshMove)
	{
		m_directMove = false;
		m_navMeshMove = false;

		float bestAnchor = 99999999.0f;
		int anchorIndex = -1;
		for (int i = 0; i < g_numWaypoints; i++)
		{
			const float anchorDistance = GetDistance(pev->origin, g_waypoint->g_waypointPointOrigin[i]);
			if (anchorDistance < bestAnchor && IsDirectPathClear(g_waypoint->g_waypointPointOrigin[i]))
			{
				bestAnchor = anchorDistance;
				anchorIndex = i;
			}
		}

		if (anchorIndex == -1)
			anchorIndex = g_waypoint->FindNearest(pev->origin);

		m_currentWaypointIndex = anchorIndex;
		if (anchorIndex >= 0 && anchorIndex < g_numWaypoints)
		{
			SetNPCNewWaypointPoint(m_iEntity, anchorIndex);
			SetWaypointOrigin();
		}
	}

	if (g_numWaypoints <= 0)
	{
		m_destOrigin = pev->origin;
		m_moveSpeed = 0.0f;
		return false;
	}

	if (m_currentWaypointIndex < 0 || m_currentWaypointIndex >= g_numWaypoints)
	{
		m_currentWaypointIndex = g_waypoint->GetEntityWpIndex(m_iEntity);
		if (m_currentWaypointIndex >= 0 && m_currentWaypointIndex < g_numWaypoints)
		{
			SetNPCNewWaypointPoint(m_iEntity, m_currentWaypointIndex);
			SetWaypointOrigin();
		}
	}

	if (m_currentWaypointIndex < 0 || m_currentWaypointIndex >= g_numWaypoints)
	{
		m_destOrigin = pev->origin;
		m_moveSpeed = 0.0f;
		return false;
	}

	// Head for the reachable waypoint closest to the target, preferring one
	// that can see it. Route length only breaks near-ties, otherwise the node
	// we are standing on wins simply because it costs nothing to reach.
	int destinationIndex = -1;
	float bestScore = 99999999.0f;
	bool bestSeesTarget = false;
	if (g_waypoint->m_distMatrix != null)
	{
		for (int i = 0; i < g_numWaypoints; i++)
		{
			const int routeDistance = *(g_waypoint->m_distMatrix + (m_currentWaypointIndex * g_numWaypoints) + i);
			if (routeDistance >= 999999)
				continue;

			const float score = GetDistance(targetOrigin, g_waypoint->g_waypointPointOrigin[i]) +
				static_cast<float>(routeDistance) * 0.05f;
			if (bestSeesTarget && score >= bestScore)
				continue;

			bool seesTarget = false;
			if (GetDistance(targetOrigin, g_waypoint->g_waypointPointOrigin[i]) <= 512.0f)
			{
				TraceResult tr;
				TraceLine(g_waypoint->g_waypointPointOrigin[i], targetOrigin,
					ignore_monsters, ignore_glass, m_iEntity, &tr);
				seesTarget = tr.flFraction >= 1.0f;
			}

			if (!seesTarget && (bestSeesTarget || score >= bestScore))
				continue;

			bestSeesTarget = seesTarget;
			bestScore = score;
			destinationIndex = i;
		}
	}

	if (destinationIndex < 0 || destinationIndex >= g_numWaypoints)
		destinationIndex = g_waypoint->GetEntityWpIndex(entity);

	if (destinationIndex < 0 || destinationIndex >= g_numWaypoints)
	{
		m_destOrigin = pev->origin;
		m_moveSpeed = 0.0f;
		return false;
	}

	if (m_goalWaypoint == destinationIndex && m_navNode == null &&
		m_navRetryTime > gpGlobals->time)
	{
		m_destOrigin = pev->origin;
		m_moveSpeed = 0.0f;
		return false;
	}

	if (m_goalWaypoint != destinationIndex || !GoalIsValid())
	{
		DeleteSearchNodes();
		m_goalWaypoint = destinationIndex;
		FindShortestPath(m_currentWaypointIndex, m_goalWaypoint);
		if (!GoalIsValid())
		{
			m_destOrigin = pev->origin;
			m_moveSpeed = 0.0f;
			m_goalWaypoint = destinationIndex;
			m_navRetryTime = (m_blockedWaypointUntil > gpGlobals->time) ?
				m_blockedWaypointUntil : (gpGlobals->time + 1.0f);
			return false;
		}
		m_navRetryTime = -1.0f;
		SetWaypointOrigin();
	}

	const bool reachedGoal = DoWaypointNav();
	// Velocity follows m_destOrigin, so face the same way while travelling.
	m_lookAt = reachedGoal ? targetOrigin : m_waypointOrigin;

	if (reachedGoal)
	{
		m_destOrigin = pev->origin;
		m_moveSpeed = 0.0f;
	}
	else
	{
		m_destOrigin = m_waypointOrigin;
		m_moveSpeed = pev->maxspeed;
	}

	return true;
}

// Follows a navmesh path. Returns false to leave the job to the waypoints:
// navmesh off, on a ladder, or no complete path (ladders and jumps are not in
// the mesh yet).
bool NPC::NavigateByMesh(const Vector &targetOrigin)
{
	if (NavMeshMode() <= 0 || !g_navMesh.IsLoaded() || IsOnLadder(m_iEntity))
		return false;

	const Vector foot = GetBottomOrigin(m_iEntity);

	if (m_navPathTime <= gpGlobals->time)
	{
		// Stagger NPCs so they do not all search on the same frame.
		m_navPathTime = gpGlobals->time + RANDOM_FLOAT(0.3f, 0.5f);
		m_navPathCount = 0;
		m_navPathIndex = 1;

		// The floor under the target, in case it is jumping.
		TraceResult tr;
		TraceLine(targetOrigin, targetOrigin - Vector(0.0f, 0.0f, 256.0f),
			ignore_monsters, ignore_glass, m_iEntity, &tr);

		const swnav::Point start = { foot.x, foot.y, foot.z };
		const swnav::Point goal = { tr.vecEndPos.x, tr.vecEndPos.y, tr.vecEndPos.z };

		bool partial = false;
		const int count = g_navMesh.FindPath(start, goal, m_navPath, 32, &partial);
		if (!partial && count >= 2)
			m_navPathCount = count;
	}

	if (m_navPathCount == 0)
		return false;

	while (m_navPathIndex < m_navPathCount - 1 &&
		GetDistance2D(foot, Vector(m_navPath[m_navPathIndex].pos.x, m_navPath[m_navPathIndex].pos.y, foot.z)) < 20.0f)
		m_navPathIndex++;

	const swnav::PathPoint &next = m_navPath[m_navPathIndex];
	const Vector destination(next.pos.x, next.pos.y, next.pos.z + 36.0f);

	if (!m_navMeshMove)
	{
		DeleteSearchNodes();
		m_goalWaypoint = -1;
		m_navMeshMove = true;
		m_directMove = false;
	}

	// Keeps the waypoint code (ladder detection, fallback heading) out of the way.
	m_currentWaypointIndex = -1;
	m_oldNavIndex = -1;
	m_jumpAction = false;
	m_crouchAction = next.crouch || m_navPath[m_navPathIndex - 1].crouch;

	const bool arrived = m_navPathIndex == m_navPathCount - 1 && GetDistance2D(pev->origin, destination) < 20.0f;
	m_destOrigin = arrived ? pev->origin : destination;
	m_lookAt = arrived ? targetOrigin : destination;
	m_moveSpeed = arrived ? 0.0f : pev->maxspeed;

	return true;
}

void NPC::CheckStuck(float oldSpeed)
{
	if (m_checkStuckTime > gpGlobals->time)
		return;

	m_checkStuckTime = gpGlobals->time + 0.2f;

	const float moveDistance = GetDistance(pev->origin, m_prevOrigin);
	m_prevOrigin = pev->origin;

	if (oldSpeed < 10.0f || pev->speed < 10.0f || moveDistance > 2.0f)
		return;

	if (!m_crouchAction && m_currentWaypointIndex >= 0 && m_currentWaypointIndex < g_numWaypoints)
	{
		if (g_waypoint->g_waypointPointFlag[m_currentWaypointIndex] & WAYPOINT_CROUCH)
		{
			m_crouchAction = true;
			return;
		}
	}

	MakeVectors(pev->angles);

	TraceResult tr;
	const Vector dest = pev->origin + Vector(0, 0, 36);
	const Vector src = pev->origin + gpGlobals->v_forward * 36;

	TraceHull(dest, src, dont_ignore_monsters, head_hull, m_iEntity, &tr);
	if (tr.flFraction > 0.0f && tr.flFraction != 1.0f && FNullEnt(tr.pHit))
	{
		const float newOriginZ = pev->origin.z + (tr.vecEndPos.z - GetBottomOrigin(m_iEntity).z) - 36;
		if (newOriginZ > pev->origin.z && (newOriginZ - pev->origin.z) <= 36)
		{
			pev->velocity.z = (270.0f * pev->gravity) + 36.0f;
			m_jumpAction = false;
		}
	}

	// Remember the route edge that failed. The next path search will try to
	// route around it for a short period instead of selecting the same edge.
	if (m_navNode != null && m_navNode->next != null)
	{
		m_blockedWaypointFrom = m_navNode->index;
		m_blockedWaypointTo = m_navNode->next->index;
		m_blockedWaypointUntil = gpGlobals->time + 10.0f;
	}

	// Search again from where we are.
	m_navPathTime = -1.0f;

	// A direct chase can be blocked by a dynamic obstacle after its trace test.
	// Temporarily force waypoint navigation instead of repeating the same push.
	if (m_directMove)
	{
		m_directMove = false;
		m_directBlockedUntil = gpGlobals->time + 2.0f;
	}

	// Re-anchor the route at a nearby waypoint, but keep the original goal so
	// the next think can calculate a fresh route instead of forgetting the task.
	int nearest = g_waypoint->FindNearest(pev->origin, 256.0f);
	if (nearest < 0 || nearest >= g_numWaypoints)
		nearest = g_waypoint->GetEntityWpIndex(m_iEntity);

	DeleteSearchNodes();
	m_currentWaypointIndex = nearest;

	if (m_currentWaypointIndex >= 0 && m_currentWaypointIndex < g_numWaypoints)
	{
		SetNPCNewWaypointPoint(m_iEntity, m_currentWaypointIndex);
		SetWaypointOrigin();
	}

}

bool NPC::CheckEntityStuck(Vector checkOrigin, bool tryUnstuck)
{
	TraceResult tr;
	TraceHull(checkOrigin, checkOrigin, dont_ignore_monsters, dont_ignore_glass, human_hull, m_iEntity, &tr);
	if (tr.fAllSolid || tr.fStartSolid)
	{
		if (tryUnstuck)
		{
			Vector tryOrigin = nullvec;
			int x, y, z;

			for (x = -5; x <= 5; x++)
			{
				for (y = -5; y <= 5; y++)
				{
					for (z = -5; z <= 5; z++)
					{
						tryOrigin.x = pev->origin.x - pev->mins.x * x;
						tryOrigin.y = pev->origin.y - pev->mins.y * y;
						tryOrigin.z = pev->origin.z - pev->mins.z * z;


						TraceHull(tryOrigin, tryOrigin, dont_ignore_monsters, dont_ignore_glass, head_hull, m_iEntity, &tr);
						if (!tr.fAllSolid && !tr.fStartSolid)
						{
							SET_ORIGIN(m_iEntity, tryOrigin);
							return false;
						}
					}
				}
			}
		}

		return true;
	}

	return false;
}

void NPC::ChangeAnim()
{
	SetUpPModel();
	if (m_pmodel == null)
		return;

#ifdef NON_WORK_ON_NONPLAYER_ENTITY
	int gaitSequence;
	if ((m_npcAS & ASC_DEAD))
		gaitSequence = m_gaitSequence[AS_IDLE];
	else
	{
		float speed = GetDistance2D(pev->velocity);
		if (speed > 10)
			gaitSequence = m_gaitSequence[AS_MOVE];
		else
			gaitSequence = m_gaitSequence[AS_IDLE];
	}

	if (gaitSequence != -1 && pev->gaitsequence != gaitSequence)
		pev->gaitsequence = gaitSequence;
#endif
		
	if (m_changeActionTime > gpGlobals->time)
		return;

	m_changeActionTime = gpGlobals->time + 0.02f;

	const int assAction = (pev->flags & FL_DUCKING) ? ASS_DUCK : ASS_UP;

	int animDesired = 0;
	if (m_npcAS & ASC_DEAD && m_actionSequence[AS_DEAD][assAction] != -1)
		animDesired = m_actionSequence[AS_DEAD][assAction];
	else if (m_npcAS & ASC_JUMP && m_actionSequence[AS_JUMP][assAction] != -1)
		animDesired = m_actionSequence[AS_JUMP][assAction];
	else if (m_npcAS & ASC_ATTACK && m_actionSequence[AS_ATTACK][assAction] != -1)
	{
		animDesired = m_actionSequence[AS_ATTACK][assAction];
		m_changeActionTime = gpGlobals->time + m_actionTime[AS_ATTACK][assAction];

		if (m_attackDistance >= 300.0f && m_actionSequence[AS_ATTACK_GUN][assAction] != -1)
		{
			animDesired = m_actionSequence[AS_ATTACK_GUN][assAction];
			m_changeActionTime = gpGlobals->time + m_actionTime[AS_ATTACK_GUN][assAction];
		}
	}
	else if (m_npcAS & ASC_DAMAGE && m_actionSequence[AS_DAMAGE][assAction] != -1)
	{
		animDesired = m_actionSequence[AS_DAMAGE][assAction];
		m_changeActionTime = gpGlobals->time + m_actionTime[AS_DAMAGE][assAction];
	}
	else if (m_npcAS & ASC_MOVE && m_actionSequence[AS_MOVE][assAction] != -1)
		animDesired = m_actionSequence[AS_MOVE][assAction];
	else if (m_actionSequence[AS_IDLE][assAction] != -1)
		animDesired = m_actionSequence[AS_IDLE][assAction];

	m_changeActionTime -= 0.01f;

	if (pev->sequence == animDesired)
		return;

	pev->frame = 0;
	pev->sequence = animDesired;
	pev->animtime = gpGlobals->time;
	pev->framerate = 1.0;
}

void NPC::SetUpPModel(void)
{
	void *pModel = null;
	if (!FNullEnt(m_iEntity))
		pModel = GET_MODEL_PTR(m_iEntity);

	if (pModel == null)
	{
		for (int i = 0; i < AS_ALL; i++)
		{
			m_actionSequence[i][ASS_UP] = -1;
			m_actionTime[i][ASS_UP] = -1.0f;

#ifdef NON_WORK_ON_NONPLAYER_ENTITY
			m_actionSequence[i][ASS_DUCK] = -1;
			m_actionTime[i][ASS_DUCK] = -1.0f;
#endif
		}

#ifdef NON_WORK_ON_NONPLAYER_ENTITY
		m_gaitSequence[AS_IDLE] = -1;
		m_gaitSequence[AS_MOVE] = -1;
#endif
	}
	else if (pModel != m_pmodel)
	{
#ifdef NON_WORK_ON_NONPLAYER_ENTITY
		MakeVectors(pev->angles);
		SetController(pModel, pev, 0, (*g_engfuncs.pfnVecToYaw)(gpGlobals->v_forward));
		SetController(pModel, pev, 1, 0);
		SetController(pModel, pev, 2, 0);
		SetController(pModel, pev, 3, 0);
		SetController(pModel, pev, 4, 0);
#endif

		for (int i = 0; i < AS_ALL; i++)
		{
			if (strcmp(m_ASName[i][ASS_UP], "null") == 0)
				m_actionSequence[i][ASS_UP] = -1;
			else if (strcmp(m_ASName[i][ASS_UP], "setfor_id") != 0)
				m_actionSequence[i][ASS_UP] = LookupSequence(pModel, m_ASName[i][ASS_UP]);

			m_actionTime[i][ASS_UP] = LookupActionTime(pModel, m_actionSequence[i][ASS_UP]);

			if (strcmp(m_ASName[i][ASS_DUCK], "null") == 0)
				m_actionSequence[i][ASS_DUCK] = -1;
			else if (strcmp(m_ASName[i][ASS_DUCK], "setfor_id") != 0)
				m_actionSequence[i][ASS_DUCK] = LookupSequence(pModel, m_ASName[i][ASS_DUCK]);

			m_actionTime[i][ASS_DUCK] = LookupActionTime(pModel, m_actionSequence[i][ASS_DUCK]);
		}

#ifdef NON_WORK_ON_NONPLAYER_ENTITY
		m_gaitSequence[AS_IDLE] = LookupActivity(pModel, pev, m_actionSequence[AS_IDLE][ASS_UP]);
		m_gaitSequence[AS_MOVE] = LookupActivity(pModel, pev, m_actionSequence[AS_MOVE][ASS_UP]);
#endif
	}

	m_pmodel = pModel;
}

void NPC::PlayNPCSound(int soundClass)
{
	if (soundClass == NS_FOOTSTEP && !m_needFootStep)
		return;

	int soundChannel = CHAN_VOICE;
	if (soundClass == NS_ATTACK)
		soundChannel = CHAN_WEAPON;
	else if (soundClass == NS_FOOTSTEP)
		soundChannel = CHAN_BODY;

	if (MF_ExecuteForward(g_callPlaySound_Pre, (cell)ENTINDEX(m_iEntity), (cell)soundClass, (cell)soundChannel))
		return;

	char playSound[80];
	if (soundClass == NS_ATTACK)
	{
		if (m_attackDistance < 300.0f)
			sprintf(playSound, "weapons/knife_slash1.wav");
		else
			sprintf(playSound, "weapons/mp5-1.wav");
	}
	else if (soundClass == NS_DAMAGE)
		sprintf(playSound, "player/bhit_flesh-1.wav");
	else if (soundClass == NS_DEAD)
		sprintf(playSound, "player/die3.wav");
	else if (soundClass == NS_FOOTSTEP && pev->movetype == MOVETYPE_FLY)
	{
		if (RANDOM_LONG(0, 1))
			sprintf(playSound, "player/pl_ladder1.wav");
		else
			sprintf(playSound, "player/pl_ladder2.wav");
	}
	else if(soundClass == NS_FOOTSTEP && pev->movetype != MOVETYPE_FLY)
	{
		const char *pTextureName;
		const Vector src = GetBottomOrigin(m_iEntity);
		const Vector dest = src - Vector (0, 0, 10.0f);
		pTextureName = (*g_engfuncs.pfnTraceTexture) (0, dest, src);
		char szBuffer[64];
		char chTextureType;
		chTextureType = '\0';

		if (pTextureName)
		{
			// strip leading '-0' or '+0~' or '{' or '!'
			if (*pTextureName == '-' || *pTextureName == '+')
				pTextureName += 2;

			if (*pTextureName == '{' || *pTextureName == '!' || *pTextureName == '~' || *pTextureName == ' ')
				pTextureName++;

			// '}}'
			strcpy(szBuffer, pTextureName);
			szBuffer[MAX_TEXTURENAME_LENGHT - 1] = '\0';

			// get texture type
			chTextureType = TEXTURETYPE_Find(szBuffer);
		}

		switch (chTextureType)
		{
		default:
		case CHAR_TEX_CONCRETE:
			sprintf(playSound, "player/pl_step1.wav");
			break;
		case CHAR_TEX_METAL:
			sprintf(playSound, "player/pl_metal1.wav");
			break;
		case CHAR_TEX_DIRT:
			sprintf(playSound, "player/pl_dirt1.wav");
			break;
		case CHAR_TEX_VENT:
			sprintf(playSound, "player/pl_duct1.wav");
			break;
		case CHAR_TEX_GRATE:
			sprintf(playSound, "player/pl_grate1.wav");
			break;
		case CHAR_TEX_TILE:
			sprintf(playSound, "player/pl_tile1.wav");
			break;
		case CHAR_TEX_SLOSH:
			sprintf(playSound, "player/pl_slosh1.wav");
			break;
		case CHAR_TEX_SNOW:
			sprintf(playSound, "player/pl_snow1.wav");
			break;
		}
	}
	EMIT_SOUND(m_iEntity, soundChannel, playSound, VOL_NORM, ATTN_NORM);
}

void NPC::SetUpNPCWeapon(const char* pmodelName)
{
	if (strcmp(pmodelName, "null") == 0)
	{
		if (!FNullEnt(m_weaponModel))
			REMOVE_ENTITY(m_weaponModel);

		m_weaponModel = null;
		return;
	}

	if (!FNullEnt(m_weaponModel))
	{
		VARS(m_weaponModel)->model = MAKE_STRING(pmodelName);
		SET_MODEL(m_weaponModel, (char*)STRING(VARS(m_weaponModel)->model));
		return;
	}

	m_weaponModel = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	if (FNullEnt(m_weaponModel))
	{
		m_weaponModel = null;
		return;
	}

	VARS(m_weaponModel)->classname = ALLOC_STRING("SwNPC_WeaponEntity");

	VARS(m_weaponModel)->model = MAKE_STRING(pmodelName);
	SET_MODEL(m_weaponModel, (char*)STRING(VARS(m_weaponModel)->model));

	VARS(m_weaponModel)->movetype = MOVETYPE_FOLLOW;
	VARS(m_weaponModel)->aiment = m_iEntity;
	VARS(m_weaponModel)->owner = m_iEntity;
}

void NPC::DeleteSearchNodes(void)
{
	PathNode *deletingNode = null;
	PathNode *node = m_navNodeStart;

	while (node != null)
	{
		deletingNode = node->next;
		delete node;

		node = deletingNode;
	}
	m_navNodeStart = null;
	m_navNode = null;
	m_oldNavIndex = -1;
	m_navRetryTime = -1.0f;
}

void NPC::FindShortestPath(int srcIndex, int destIndex)
{
	DeleteSearchNodes();

	if (g_numWaypoints <= 0 || g_numWaypoints > Const_MaxWaypoints || srcIndex < 0 || srcIndex >= g_numWaypoints ||
		destIndex < 0 || destIndex >= g_numWaypoints)
	{
		m_goalWaypoint = -1;
		return;
	}

	struct AStarNode
	{
		float g;
		int parent;
		bool open;
		bool closed;
	};

	AStarNode nodes[Const_MaxWaypoints];
	for (int i = 0; i < g_numWaypoints; i++)
	{
		nodes[i].g = 99999999.0f;
		nodes[i].parent = -1;
		nodes[i].open = false;
		nodes[i].closed = false;
	}

	const bool avoidBlockedEdge = (m_blockedWaypointUntil > gpGlobals->time &&
		m_blockedWaypointFrom >= 0 && m_blockedWaypointFrom < g_numWaypoints &&
		m_blockedWaypointTo >= 0 && m_blockedWaypointTo < g_numWaypoints);

	if (m_blockedWaypointUntil <= gpGlobals->time)
	{
		m_blockedWaypointFrom = -1;
		m_blockedWaypointTo = -1;
		m_blockedWaypointUntil = -1.0f;
	}

	nodes[srcIndex].g = 0.0f;
	nodes[srcIndex].open = true;

	bool pathFound = false;
	for (int iteration = 0; iteration < g_numWaypoints; iteration++)
	{
		int current = -1;
		float bestCost = 99999999.0f;

		// The graph is small (1024 nodes max). A bounded open-set scan keeps
		// this implementation allocation-free and deterministic.
		for (int i = 0; i < g_numWaypoints; i++)
		{
			if (!nodes[i].open)
				continue;

			const float heuristic = GetDistance(g_waypoint->g_waypointPointOrigin[i],
				g_waypoint->g_waypointPointOrigin[destIndex]) * 0.5f;
			const float cost = nodes[i].g + heuristic;
			if (cost < bestCost)
			{
				bestCost = cost;
				current = i;
			}
		}

		if (current == -1)
			break;

		if (current == destIndex)
		{
			pathFound = true;
			break;
		}

		nodes[current].open = false;
		nodes[current].closed = true;

		for (int edge = 0; edge < Const_MaxPathIndex; edge++)
		{
			const int next = g_waypoint->g_wpConnectionIndex[current][edge];
			if (next < 0 || next >= g_numWaypoints)
				continue;

			if (avoidBlockedEdge &&
				((current == m_blockedWaypointFrom && next == m_blockedWaypointTo) ||
				 (current == m_blockedWaypointTo && next == m_blockedWaypointFrom)))
				continue;

			float edgeCost = g_waypoint->g_wpConnectionDistance[current][edge];
			if (edgeCost <= 0.0f)
				edgeCost = GetDistance(g_waypoint->g_waypointPointOrigin[current],
					g_waypoint->g_waypointPointOrigin[next]);

			if (g_waypoint->g_waypointPointFlag[current] & WAYPOINT_CROUCH ||
				g_waypoint->g_waypointPointFlag[next] & WAYPOINT_CROUCH)
				edgeCost *= 50.0f;

			const float newCost = nodes[current].g + edgeCost;
			if (newCost >= nodes[next].g)
				continue;

			nodes[next].g = newCost;
			nodes[next].parent = current;
			nodes[next].open = true;
			nodes[next].closed = false;
		}
	}

	// If there was no temporary edge exclusion, retain the legacy Floyd path
	// as a safety fallback for unusual or incomplete waypoint connection data.
	if (!pathFound && !avoidBlockedEdge && g_waypoint->m_pathMatrix != null)
	{
		int current = srcIndex;
		int reversePath[Const_MaxWaypoints];
		int count = 0;

		while (current != destIndex && count < g_numWaypoints)
		{
			reversePath[count++] = current;
			current = *(g_waypoint->m_pathMatrix + (current * g_numWaypoints) + destIndex);
			if (current < 0 || current >= g_numWaypoints)
				break;
		}

		if (current == destIndex)
		{
			reversePath[count++] = destIndex;
			PathNode *tail = null;
			for (int i = 0; i < count; i++)
			{
				PathNode *node = new PathNode;
				if (node == null)
				{
					DeleteSearchNodes();
					m_goalWaypoint = -1;
					return;
				}

				node->index = reversePath[i];
				node->next = null;
				if (m_navNodeStart == null)
					m_navNodeStart = node;
				else
					tail->next = node;
				tail = node;
			}

			m_navNode = m_navNodeStart;
			return;
		}
	}

	if (!pathFound)
	{
		m_goalWaypoint = -1;
		return;
	}

	// Reconstruct the A* route from destination back to source, then build
	// the linked list in forward order.
	int reversePath[Const_MaxWaypoints];
	int count = 0;
	int current = destIndex;
	while (current != -1 && count < g_numWaypoints)
	{
		reversePath[count++] = current;
		if (current == srcIndex)
			break;
		current = nodes[current].parent;
	}

	if (count == 0 || reversePath[count - 1] != srcIndex)
	{
		m_goalWaypoint = -1;
		return;
	}

	PathNode *tail = null;
	for (int i = count - 1; i >= 0; i--)
	{
		PathNode *node = new PathNode;
		if (node == null)
		{
			DeleteSearchNodes();
			m_goalWaypoint = -1;
			return;
		}

		node->index = reversePath[i];
		node->next = null;
		if (m_navNodeStart == null)
			m_navNodeStart = node;
		else
			tail->next = node;
		tail = node;
	}

	m_navNode = m_navNodeStart;
}


bool NPC::GoalIsValid(void)
{
	const int goal = m_goalWaypoint;

	if (goal == -1)
		return false;
	else if (goal == m_currentWaypointIndex)
		return true;
	else if (m_navNode == null)
		return false;

	PathNode *node = m_navNode;

	while (node->next != null)
		node = node->next;

	if (node->index == goal)
		return true;

	return false;
}

bool NPC::DoWaypointNav (void)
{
	if (g_numWaypoints <= 0)
		return false;

	if (m_currentWaypointIndex < 0 || m_currentWaypointIndex >= g_numWaypoints)
		FindWaypoint();

	if (m_currentWaypointIndex < 0 || m_currentWaypointIndex >= g_numWaypoints)
		return false;

	const float waypointDistance = GetDistance(GetBaseSizeOrigin(), m_waypointOrigin);
	float desiredDistance = g_waypoint->g_waypointPointRadius[m_currentWaypointIndex];
	
	if (desiredDistance < 16.0f && waypointDistance < 30.0f)
	{
		Vector nextFrameOrigin = GetBaseSizeOrigin() + (pev->velocity * m_frameInterval);

		if (GetDistance(nextFrameOrigin, m_waypointOrigin) >= waypointDistance)
			desiredDistance = waypointDistance + 1.0f;
	}
	
	if (waypointDistance < desiredDistance)
	{
		if (m_goalWaypoint == m_currentWaypointIndex)
			return true;
		else if (m_navNode == null)
			return false;

		HeadTowardWaypoint();
		return false;
	}

	return false;
}

void NPC::HeadTowardWaypoint(void)
{
	FindWaypoint();
	if (m_navNode == null)
		return;

	int ladderPoint = -1;
	bool waitOtherEntityUseLadder = false;

	m_crouchAction = false;
	m_testValue = false;

	if (m_navNode->next != null)
	{
		int i;
		const int destIndex = m_navNode->next->index;

		if (g_waypoint->g_waypointPointFlag[destIndex] & WAYPOINT_LADDER)
			ladderPoint = destIndex;
		else if (m_navNode->next->next != null && g_waypoint->g_waypointPointFlag[m_navNode->next->next->index] & WAYPOINT_LADDER)
			ladderPoint = m_navNode->next->next->index;

		if (ladderPoint != -1 && pev->solid != SOLID_NOT && !IsOnLadder(m_iEntity))
		{
			edict_t* entity = null;
			for (i = 0; (i < gpGlobals->maxClients && !waitOtherEntityUseLadder); i++)
			{
				entity = INDEXENT(i + 1);
				if (!IsAlive(entity) || entity->v.solid == SOLID_NOT || !IsOnLadder(entity))
					continue;

				if (GetDistance2D(g_waypoint->g_waypointPointOrigin[ladderPoint] - entity->v.origin) <= 10.0f)
					waitOtherEntityUseLadder = true;
			}

			const bool goUP = (g_waypoint->g_waypointPointOrigin[ladderPoint].z > pev->origin.z);
			for (i = 0; (i < MAX_NPC && !waitOtherEntityUseLadder); i++)
			{
				NPC* npc = g_npcManager->IsSwNPCForNum(i);
				if (npc == null || npc == this)
					continue;

				entity = npc->m_iEntity;
				if (!IsAlive(entity) || entity->v.solid == SOLID_NOT || !IsOnLadder(entity))
					continue;
				
				if (GetDistance2D(g_waypoint->g_waypointPointOrigin[ladderPoint] - entity->v.origin) > 10.0f)
					continue;

				if (npc->m_destOrigin != nullvec)
				{
					if (goUP && npc->m_destOrigin.z > entity->v.origin.z)
						continue;

					if (!goUP && npc->m_destOrigin.z < entity->v.origin.z)
						continue;
				}

				waitOtherEntityUseLadder = true;
			}

			m_testValue = waitOtherEntityUseLadder;

			if (waitOtherEntityUseLadder)
			{
				const float waitTime = RANDOM_FLOAT(0.8f, 1.3f);
				m_waitLadderTime = gpGlobals->time + waitTime;
				return;
			}
		}

		if (g_waypoint->g_waypointPointFlag[destIndex] & WAYPOINT_CROUCH)
			m_crouchAction = true;

		for (i = 0; i < Const_MaxPathIndex; i++)
		{
			if (g_waypoint->g_wpConnectionIndex[m_navNode->index][i] != destIndex)
				continue;

			m_desiredVelocity = g_waypoint->g_wpConnectionVelocity[m_navNode->index][i];
			if (g_waypoint->g_wpConnectionFlags[m_navNode->index][i] & PATHFLAG_JUMP)
				m_jumpAction = true;

			break;
		}
	}

	m_oldNavIndex = m_navNode->index;
	m_navNode = m_navNode->next;

	if (m_navNode != null)
	{
		m_currentWaypointIndex = m_navNode->index;
		SetNPCNewWaypointPoint(m_iEntity, m_navNode->index);
	}

	SetWaypointOrigin();
}

bool NPC::FindWaypoint(void)
{
	bool needFindWaypont = false;
	if (g_numWaypoints <= 0)
		return false;

	if (m_currentWaypointIndex < 0 || m_currentWaypointIndex >= g_numWaypoints)
		needFindWaypont = true;
	 
	if (needFindWaypont)
	{
		DeleteSearchNodes();
		m_currentWaypointIndex = g_waypoint->GetEntityWpIndex(m_iEntity);
		SetWaypointOrigin();
	}

	return needFindWaypont;
}

void NPC::SetWaypointOrigin(void)
{
	if (m_currentWaypointIndex < 0 || m_currentWaypointIndex >= g_numWaypoints)
	{
		m_waypointOrigin = pev != null ? pev->origin : nullvec;
		return;
	}

	const Vector baseOrigin = g_waypoint->g_waypointPointOrigin[m_currentWaypointIndex];
	m_waypointOrigin = baseOrigin;

	const float radius = g_waypoint->g_waypointPointRadius[m_currentWaypointIndex];
	if (radius <= 0.0f || m_navNode == null || m_navNode->next == null)
		return;

	const int nextIndex = m_navNode->next->index;
	if (nextIndex < 0 || nextIndex >= g_numWaypoints)
		return;

	float bestDistance = 999999.0f;
	Vector bestOrigin = baseOrigin;
	bool foundCandidate = false;

	for (int i = 0; i < 5; i++)
	{
		Vector candidate = baseOrigin;
		candidate.x += RANDOM_FLOAT(-radius, radius);
		candidate.y += RANDOM_FLOAT(-radius, radius);

		TraceResult tr;
		TraceHull(candidate, candidate, ignore_monsters, ignore_glass, human_hull, m_iEntity, &tr);
		if (tr.fStartSolid || tr.fAllSolid)
			continue;

		// Ordinary ground waypoints must still have floor beneath the candidate.
		// Ladder points are exempt because their valid position may be airborne.
		if (!(g_waypoint->g_waypointPointFlag[m_currentWaypointIndex] & WAYPOINT_LADDER))
		{
			const Vector candidateBottom = candidate + (GetBottomOrigin(m_iEntity) - GetEntityOrigin(m_iEntity));
			TraceLine(candidateBottom + Vector(0.0f, 0.0f, 20.0f),
				candidateBottom - Vector(0.0f, 0.0f, 40.0f),
				ignore_monsters, ignore_glass, m_iEntity, &tr);

			if (tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 1.0f ||
				fabs(tr.vecEndPos.z - candidateBottom.z) > 24.0f)
				continue;
		}

		const float distance = GetDistance2D(pev->origin, candidate) +
			GetDistance2D(candidate, g_waypoint->g_waypointPointOrigin[nextIndex]);

		if (distance < bestDistance)
		{
			bestDistance = distance;
			bestOrigin = candidate;
			foundCandidate = true;
		}
	}

	if (foundCandidate)
		m_waypointOrigin = bestOrigin;
}

int NPC::GetNavDataAPI(int data)
{
	PathNode *navid = &m_navNode[0];
	int pointNum = 0;

	while (navid != null)
	{
		pointNum++;
		if (pointNum == data)
			return navid->index;

		navid = navid->next;
	}

	if (data == -1)
		return pointNum;

	return -1;
}

void NPC::BaseSequence()
{
	m_pmodel = null;
	m_ASName[AS_IDLE][ASS_UP] = "idle1";
	m_ASName[AS_MOVE][ASS_UP] = "run";
	m_ASName[AS_ATTACK][ASS_UP] = "ref_shoot_knife";
	m_ASName[AS_ATTACK_GUN][ASS_UP] = "ref_shoot_mp5";
	m_ASName[AS_DAMAGE][ASS_UP] = "gut_flinch";
	m_ASName[AS_DEAD][ASS_UP] = "death1";
	m_ASName[AS_JUMP][ASS_UP] = "jump";

	m_ASName[AS_IDLE][ASS_DUCK] = "crouch_idle";
	m_ASName[AS_MOVE][ASS_DUCK] = "crouchrun";
	m_ASName[AS_ATTACK][ASS_DUCK] = "crouch_shoot_knife";
	m_ASName[AS_ATTACK_GUN][ASS_DUCK] = "crouch_shoot_mp5";
	m_ASName[AS_DAMAGE][ASS_DUCK] = "null";
	m_ASName[AS_DEAD][ASS_DUCK] = "crouch_die";
	m_ASName[AS_JUMP][ASS_DUCK] = "jump";
}

void NPC::SetSequence(int ASClass, int ASSClass, const char *ASName, int asModelId)
{
	m_ASName[ASClass][ASSClass] = (char*)ASName;
	m_actionSequence[ASClass][ASSClass] = asModelId;
	m_pmodel = null;
}

void NPC::SetNPCSize(Vector mins, Vector maxs)
{
	if (mins == nullvec)
		mins = m_npcSize[0];
	if (maxs == nullvec)
		maxs = m_npcSize[1];

	SET_SIZE(m_iEntity, mins, maxs);
}

void NPC::DebugModeMsg(void)
{
	if (IsValidPlayer(INDEXENT(g_hostEntity->v.iuser2)))
		return;

	char gamemodName[80];
	switch (g_gameMode)
	{
	case MODE_BASE:
		sprintf(gamemodName, "Normal");
		break;

	case MODE_DM:
		printf(gamemodName, "DeathMatch");
		break;

	case MODE_ZP:
		sprintf(gamemodName, "Zombie");
		break;

	case MODE_NOTEAM:
		sprintf(gamemodName, "No Team");
		break;

	case MODE_ZH:
		sprintf(gamemodName, "Zombie Hell");
		break;

	default:
		sprintf(gamemodName, "UNKNOWN MODE");
	}

	char taskName[80];
	if (m_task & TASK_ENEMY)
		sprintf(taskName, "TASK_ENEMY");
	else if (m_task & TASK_MOVETOTARGET)
		sprintf(taskName, "TASK_MOVETOTARGET");
	else
		sprintf(taskName, "TASK_NORMAL");

	char enemyName[80];

	// SyPB Pro P.42 - small improve
	if (!FNullEnt(m_enemy))
		sprintf(enemyName, "[E]: %s", GetEntityName(m_enemy));
	else if (!FNullEnt(m_moveTargetEntity))
		sprintf(enemyName, "[MT]: %s", GetEntityName(m_moveTargetEntity));
	else
		sprintf(enemyName, ": %s", GetEntityName(null));


	// P.45 - Debugs Mode improve
	char npcTeam[33];
	if (m_npcTeam == 0)
		sprintf(npcTeam, "TR");
	else if (m_npcTeam == 1)
		sprintf(npcTeam, "CT");
	else
		sprintf(npcTeam, "Team-%d", m_npcTeam);

	int navIndex[2] = { -1, -1 };
	PathNode *navid = &m_navNode[0];
	while (navid != null)
	{
		if (navIndex[0] == -1)
			navIndex[0] = navid->index;
		else if (navIndex[1] == -1)
		{
			navIndex[1] = navid->index;
			break;
		}

		navid = navid->next;
	}

	char outputBuffer[1024];
	sprintf(outputBuffer, "\n\n\n\n\n\n\n Game Mode: %s NPC Count: %d/%d"
		"\n [%s] ID: %d \n Health: %.0f/%.0f Team: %s\n"
		"Attack_ Damage: %.0f Count: %d Discount: %.0f Time: %.0f\n"
		"Task: %s \nEnemy%s\n\n"

		"CWI: %d  GI: %d\n"
		"Nav: %d  Next Nav :%d\n"
		"Move Speed: %.2f  Speed: %.2f\n"
		"Crouch: %s Jump: %s\n"
		"On Floor: %s On Ladder: %s\n"
		"Testing: %s", 
		gamemodName, g_npcManager->g_SwNPCNum, MAX_NPC, 
		GetEntityName(m_iEntity), ENTINDEX (m_iEntity), pev->health, pev->max_health, npcTeam,
		m_attackDamage, m_attackCount, m_attackDistance, m_attackDelayTime,
		taskName, enemyName,
		m_currentWaypointIndex, m_goalWaypoint,
		navIndex[0], navIndex[1],
		m_moveSpeed, GetDistance2D(pev->velocity),
		//m_crouchAction ? "Yes" : "No", m_jumpAction ? "Yes" : "No",
		(pev->flags & FL_DUCKING) ? "Yes" : "No", m_jumpAction ? "Yes" : "No",
		IsOnFloor (m_iEntity) ? "Yes" : "No", IsOnLadder (m_iEntity) ? "Yes" : "No",
		m_testValue ? "Yes" : "No");

	MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, SVC_TEMPENTITY, null, g_hostEntity);
	WRITE_BYTE(TE_TEXTMESSAGE);
	WRITE_BYTE(1);
	WRITE_SHORT(FixedSigned16(-1, 1 << 13));
	WRITE_SHORT(FixedSigned16(0, 1 << 13));
	WRITE_BYTE(0);
	WRITE_BYTE(255);
	WRITE_BYTE(100);
	WRITE_BYTE(255);
	WRITE_BYTE(0);
	WRITE_BYTE(255);
	WRITE_BYTE(255);
	WRITE_BYTE(255);
	WRITE_BYTE(0);
	WRITE_SHORT(FixedUnsigned16(0, 1 << 8));
	WRITE_SHORT(FixedUnsigned16(0, 1 << 8));
	WRITE_SHORT(FixedUnsigned16(1.0, 1 << 8));
	WRITE_STRING(const_cast <const char *> (&outputBuffer[0]));
	MESSAGE_END();

	if (!FNullEnt(m_enemy))
		DrawLine(g_hostEntity, pev->origin, GetEntityOrigin(m_enemy), Color(255, 0, 0, 200), 10, 0, 5, 1, LINE_SIMPLE);

	if (!FNullEnt (m_moveTargetEntity))
		DrawLine(g_hostEntity, pev->origin, GetEntityOrigin (m_moveTargetEntity), Color(0, 255, 0, 200), 10, 0, 5, 1, LINE_SIMPLE);

	PathNode *node = &m_navNode[0];
	Vector src = nullvec;

	while (node != null)
	{
		int wpIndex = node->index;

		src = g_waypoint->g_waypointPointOrigin[node->index];
		node = node->next;

		if (node != null)
		{
			bool jumpPoint = false;
			for (int j = 0; j < Const_MaxPathIndex; j++)
			{
				if (g_waypoint->g_wpConnectionIndex[wpIndex][j] != node->index)
					continue;

				if (g_waypoint->g_wpConnectionFlags[wpIndex][j] & PATHFLAG_JUMP)
				{
					jumpPoint = true;
					break;
				}
			}

			if (!jumpPoint)
				DrawLine(g_hostEntity, src, g_waypoint->g_waypointPointOrigin[node->index],
					Color(255, 100, 55, 20), 15, 0, 8, 1, LINE_SIMPLE);
			else
				DrawLine(g_hostEntity, src, g_waypoint->g_waypointPointOrigin[node->index],
					Color(255, 0, 0, 20), 15, 0, 8, 1, LINE_SIMPLE);
		}
		else
			DrawLine(g_hostEntity, src, src + Vector(0, 0, 40),
				Color(255, 255, 255, 100), 15, 0, 8, 1, LINE_SIMPLE);
	}

	if (g_waypoint->GetEntityWpIndex(m_iEntity) != -1)
	{
		src = g_waypoint->g_waypointPointOrigin[g_waypoint->GetEntityWpIndex(m_iEntity)];
		DrawLine(g_hostEntity, src, src + Vector(0, 0, 40),
			Color(255, 0, 0, 100), 15, 0, 8, 1, LINE_SIMPLE);
	}

	if (m_currentWaypointIndex != -1)
	{
		src = g_waypoint->g_waypointPointOrigin[m_currentWaypointIndex];
		DrawLine(g_hostEntity, src, src + Vector(0, 0, 40),
			Color(0, 255, 0, 100), 15, 0, 8, 1, LINE_SIMPLE);
	}

	if (m_waypointOrigin != nullvec)
	{
		src = m_waypointOrigin;
		DrawLine(g_hostEntity, src, src + Vector(0, 0, 40),
			Color(255, 0, 255, 100), 15, 0, 8, 1, LINE_SIMPLE);
	}

	if (m_goalWaypoint != -1)
	{
		src = g_waypoint->g_waypointPointOrigin[m_goalWaypoint];
		DrawLine(g_hostEntity, src, src + Vector(0, 0, 40),
			Color(0, 0, 255, 100), 15, 0, 8, 1, LINE_SIMPLE);
	}
}  