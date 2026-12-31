
#include "core.h"
#include "push_plan.h"
#include <vector>
#include "step_move.h"

enum NPCJumpDiagnosticState
{
	NPC_JUMP_DIAG_IDLE = 0,
	NPC_JUMP_DIAG_NO_LINKS,
	NPC_JUMP_DIAG_NO_ROUTE,
	NPC_JUMP_DIAG_WALK_ROUTE,
	NPC_JUMP_DIAG_ROUTE_READY,
	NPC_JUMP_DIAG_COMMIT_BLOCKED,
	NPC_JUMP_DIAG_LAUNCHED,
	NPC_JUMP_DIAG_WALKING,
	NPC_JUMP_DIAG_LANDED,
	NPC_JUMP_DIAG_CANCELLED
};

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

	pev->movetype = MOVETYPE_NOCLIP;
	pev->solid = SOLID_SLIDEBOX;
	pev->takedamage = DAMAGE_NO;
	pev->deadflag = DEAD_DEAD;
	pev->max_health = maxHealth;
	pev->gravity = 1.0f;
	pev->maxspeed = maxSpeed;
	m_jumpMaxSpeed = maxSpeed;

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

void NPC::ApplyLandingPush(float verticalVelocity)
{
	if (FNullEnt(m_iEntity) || pev == null || verticalVelocity <= 0.0f) return;
	if (m_worldClipVerticalVelocity < verticalVelocity) m_worldClipVerticalVelocity = verticalVelocity;
	pev->flags &= ~FL_ONGROUND;
	pev->groundentity = null;
}

void NPC::ResetNPC(void)
{
	m_enemy = null;
	m_enemyUpdateTime = -1.0f;
	m_lastEnemyOrigin = nullvec;
	m_lastEnemySeenTime = -1.0f;
	m_moveTargetEntity = null;
	m_followEntity = null;

	m_lookAt = nullvec;
	m_destOrigin = nullvec;
	m_moveSpeed = 0.0f;
	m_worldClipVerticalVelocity = 0.0f;
	m_jumpAction = false;

	m_deadActionTime = -1.0f;
	m_changeActionTime = -1.0f;
	m_setFootStepSoundTime = -1.0f;

	m_directBlockedUntil = -1.0f;
	m_directMove = false;
	m_directClear = false;
	m_directCheckTime = -1.0f;
	m_navMeshMove = false;
	m_navPathCount = 0;
	m_navPathIndex = 0;
	m_navPathTime = -1.0f;
	m_drop = swdrop::State();
	m_dropSearchTime = -1.0f;
	m_jump = swjump::State();
	m_jumpDiagnostics = swnav::JumpSearchDiagnostics();
	m_jumpDiagnosticState = NPC_JUMP_DIAG_IDLE;
	m_jumpSearchTime = -1.0f;
	m_ghost = false;
	m_jumpGhostUntil = -1.0f;
	m_debugDrawTime = -1.0f;
	m_idleTarget = nullvec;
	m_idleNextTime = -1.0f;
	m_waitLadderTime = -1.0f;

	m_asTime = 0.0f;

	m_attackCountCheck = 0;
	m_attackTime = 0.0f;
	m_attackCountTime = 0.0f;

	m_checkStuckTime = -1.0f;
	m_prevOrigin = nullvec;

	m_npcAS = ASC_IDLE;
	m_task = TASK_BASE;

	m_iDamage = false;

	m_enemyAPI = null;

	DeleteSearchNodes();
}

void NPC::Think(void)
{
	if (!g_swnpcRun || !g_navMesh.IsLoaded())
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
			m_worldClipVerticalVelocity = 0.0f;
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

		if (CVAR_GET_FLOAT("npc_debug") >= 1.0f && IsValidPlayer(g_hostEntity) && g_npcManager->g_debugNPC == this)
			DebugModeMsg();
	}
	NPCAction();

	pev->nextthink = m_nextThinkTime;
	MF_ExecuteForward(g_callThink_Post, (cell)ENTINDEX(m_iEntity));
}

namespace
{
	bool FindFuncButtonTopSupport(edict_t *self, const Vector &candidate,
		const Vector &previous, float maxDrop, float maxRise,
		Vector &supported, edict_t **groundEntity = 0)
	{
		if (FNullEnt(self))
			return false;

		const float sampleX[5] = {
			candidate.x,
			candidate.x + self->v.mins.x + 2.0f,
			candidate.x + self->v.maxs.x - 2.0f,
			candidate.x + self->v.mins.x + 2.0f,
			candidate.x + self->v.maxs.x - 2.0f
		};
		const float sampleY[5] = {
			candidate.y,
			candidate.y + self->v.mins.y + 2.0f,
			candidate.y + self->v.mins.y + 2.0f,
			candidate.y + self->v.maxs.y - 2.0f,
			candidate.y + self->v.maxs.y - 2.0f
		};

		bool found = false;
		float bestFloor = -999999.0f;
		int bestCoverage = 0;
		edict_t *bestEntity = null;
		for (int entityIndex = 1; entityIndex < gpGlobals->maxEntities; entityIndex++)
		{
			edict_t *other = INDEXENT(entityIndex);
			if (FNullEnt(other) || other == self || other->v.solid != SOLID_BSP ||
				strcmp(STRING(other->v.classname), "func_button") != 0)
				continue;

			const Vector mins = other->v.absmin;
			const Vector maxs = other->v.absmax;
			if (maxs.x <= mins.x || maxs.y <= mins.y || maxs.z <= mins.z)
				continue;

			const float floorOrigin = maxs.z - self->v.mins.z;
			const float rise = floorOrigin - previous.z;
			if (rise > maxRise + 0.5f || rise < -maxDrop)
				continue;
			if (floorOrigin < candidate.z - 0.5f ||
				floorOrigin > previous.z + maxRise + 0.5f)
				continue;

			int coverage = 0;
			for (int sample = 0; sample < 5; sample++)
			{
				if (sampleX[sample] >= mins.x && sampleX[sample] <= maxs.x &&
					sampleY[sample] >= mins.y && sampleY[sample] <= maxs.y)
					coverage++;
			}
			if (coverage <= 0)
				continue;

			if (!found || floorOrigin > bestFloor + 0.5f ||
				(fabsf(floorOrigin - bestFloor) <= 0.5f && coverage > bestCoverage))
			{
				found = true;
				bestFloor = floorOrigin;
				bestCoverage = coverage;
				bestEntity = other;
			}
		}

		if (!found)
			return false;

		supported = candidate;
		supported.z = bestFloor;
		if (groundEntity)
			*groundEntity = bestEntity;
		return true;
	}
}

void NPC::Spawn(Vector origin)
{
	pev->solid = SOLID_SLIDEBOX;
	// Keep normal floor collision during spawn placement. Switch to noclip
	// only after DROP_TO_FLOOR and navmesh/world-floor snapping are complete.
	pev->movetype = MOVETYPE_PUSHSTEP;
	m_worldClipVerticalVelocity = 0.0f;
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

	const swnav::Point spawnFoot = { pev->origin.x, pev->origin.y, pev->origin.z + pev->mins.z };
	swnav::Point spawnFloor;
	if (g_navMesh.ProjectPoint(spawnFoot, spawnFloor, 16.0f, 48.0f))
	{
		pev->origin.z = spawnFloor.z - pev->mins.z;
		SET_ORIGIN(m_iEntity, pev->origin);
		pev->flags |= FL_ONGROUND;
		pev->groundentity = INDEXENT(0);
	}
	else
	{
		Vector buttonSupport;
		edict_t *buttonEntity = null;
		if (FindFuncButtonTopSupport(m_iEntity, pev->origin, pev->origin,
			4096.0f, 72.0f, buttonSupport, &buttonEntity))
		{
			pev->origin.z = buttonSupport.z;
			SET_ORIGIN(m_iEntity, pev->origin);
			pev->flags |= FL_ONGROUND;
			pev->groundentity = buttonEntity;
		}
		else
		{
		// A spawn can be valid even when its floor is not represented in the
		// navmesh. Trace five points across the foot print so SOLID_BSP brush
		// entities (including func_button tops) can provide spawn support too.
		const float minX = pev->origin.x + pev->mins.x + 2.0f;
		const float maxX = pev->origin.x + pev->maxs.x - 2.0f;
		const float minY = pev->origin.y + pev->mins.y + 2.0f;
		const float maxY = pev->origin.y + pev->maxs.y - 2.0f;
		const float sampleX[5] = { pev->origin.x, minX, maxX, minX, maxX };
		const float sampleY[5] = { pev->origin.y, minY, minY, maxY, maxY };
		const float startZ = pev->origin.z + pev->maxs.z + 2.0f;
		const float endZ = pev->origin.z + pev->mins.z - 4096.0f;
		float floorOrigins[5];
		edict_t *floorEntities[5];
		int supportCount = 0;

		for (int sample = 0; sample < 5; sample++)
		{
			TraceResult floorTrace;
			TraceLine(Vector(sampleX[sample], sampleY[sample], startZ),
				Vector(sampleX[sample], sampleY[sample], endZ),
				ignore_monsters, m_iEntity, &floorTrace);
			if (floorTrace.fStartSolid || floorTrace.fAllSolid ||
				floorTrace.flFraction >= 1.0f || floorTrace.vecPlaneNormal.z <= 0.5f)
				continue;
			if (!FNullEnt(floorTrace.pHit) && floorTrace.pHit != INDEXENT(0) &&
				floorTrace.pHit->v.solid != SOLID_BSP)
				continue;

			const float floorOrigin = floorTrace.vecEndPos.z - pev->mins.z;
			int insert = supportCount;
			while (insert > 0 && floorOrigins[insert - 1] > floorOrigin)
			{
				floorOrigins[insert] = floorOrigins[insert - 1];
				floorEntities[insert] = floorEntities[insert - 1];
				insert--;
			}
			floorOrigins[insert] = floorOrigin;
			floorEntities[insert] = floorTrace.pHit;
			supportCount++;
		}

		if (supportCount > 0)
		{
			const int median = (supportCount - 1) / 2;
			pev->origin.z = floorOrigins[median];
			SET_ORIGIN(m_iEntity, pev->origin);
			pev->flags |= FL_ONGROUND;
			pev->groundentity = FNullEnt(floorEntities[median]) ?
				INDEXENT(0) : floorEntities[median];
		}
		}
	}

	pev->movetype = MOVETYPE_NOCLIP;
	pev->velocity = nullvec;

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

	FindEnemy();
	NPCTask();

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
	if (!FNullEnt(m_followEntity))
	{
		TaskB_FollowEntity();
		return;
	}

	if (!g_navMesh.IsLoaded())
	{
		m_destOrigin = pev->origin;
		m_moveSpeed = 0.0f;
		return;
	}

	// A new idle target must not replace a committed drop or jump.
	if (!m_drop.active && !m_jump.active &&
		(m_idleNextTime <= gpGlobals->time || m_idleTarget == nullvec))
	{
		const Vector foot = GetBottomOrigin(m_iEntity);
		const swnav::Point centre = { foot.x, foot.y, foot.z };
		swnav::Point randomPoint;
		if (g_navMesh.RandomPointAround(centre, 512.0f, randomPoint))
		{
			m_idleTarget = Vector(randomPoint.x, randomPoint.y, randomPoint.z + 36.0f);
			m_navPathTime = -1.0f;
			m_navPathCount = 0;
			m_navPathIndex = 1;
			m_idleNextTime = gpGlobals->time + RANDOM_FLOAT(5.0f, 10.0f);
		}
		else
			m_idleNextTime = gpGlobals->time + 2.0f;
	}

	if (m_idleTarget != nullvec && NavigateByMesh(m_idleTarget))
		return;

	m_destOrigin = pev->origin;
	m_moveSpeed = 0.0f;
}

void NPC::TaskEnemy(void)
{
	if (FNullEnt(m_enemy) || !IsAlive(m_enemy))
	{
		SetEnemy(null);
		return;
	}

	// Enemies are tracked continuously, even through walls and outside the NPC's
	// field of view. Navigation always uses the target's current live position.
	m_lastEnemyOrigin = GetEntityOrigin(m_enemy);
	m_lastEnemySeenTime = gpGlobals->time;
	NavigateToEntity(m_enemy, (m_attackDistance > 8.0f) ? (m_attackDistance - 8.0f) : 0.0f);
	if (IsEnemyViewable(m_enemy))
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
	if (!FNullEnt(m_enemyAPI) && IsAlive(m_enemyAPI))
	{
		SetEnemy(m_enemyAPI);
		return;
	}

	if (m_enemyUpdateTime > gpGlobals->time)
		return;

	m_enemyUpdateTime = gpGlobals->time + 0.3f;
	ResetCheckEnemy();

	for (int i = 0; i < m_checkEnemyNum; i++)
	{
		edict_t *candidate = m_checkEnemy[i];
		if (FNullEnt(candidate) || !IsAlive(candidate))
			continue;
		// Target selection is not visibility-gated: the NPC always knows the
		// position of every valid opposing player/NPC it can acquire.
		SetEnemy(candidate);
		return;
	}

	// Keep a valid target indefinitely. TaskEnemy refreshes its live origin
	// every think, so line-of-sight loss never discards enemy information.
	if (!FNullEnt(m_enemy) && IsAlive(m_enemy))
		return;

	if (!FNullEnt(m_enemy))
		SetEnemy(null);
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
		m_enemy = null;
		m_task &= ~TASK_ENEMY;
		m_enemyUpdateTime = -1.0f;
		return;
	}
	SetMoveTarget(null);
	m_enemy = entity;
	m_lastEnemyOrigin = GetEntityOrigin(entity);
	m_lastEnemySeenTime = gpGlobals->time;
	m_task |= TASK_ENEMY;
	m_enemyUpdateTime = gpGlobals->time + 1.5f;
}

void NPC::SetMoveTarget(edict_t *entity)
{
	if (FNullEnt(entity) || !IsAlive(entity))
	{
		m_moveTargetEntity = null;
		m_task &= ~TASK_MOVETOTARGET;
		m_enemyUpdateTime = -1.0f;
		return;
	}
	SetEnemy(null);
	m_moveTargetEntity = entity;
	m_task |= TASK_MOVETOTARGET;
	m_enemyUpdateTime = gpGlobals->time + 0.3f;
}

float NPC::GetEntityDistance(edict_t *entity)
{
	return FNullEnt(entity) ? 9999.9f : GetDistance(pev->origin, GetEntityOrigin(entity));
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

	if (pev->movetype != MOVETYPE_NOCLIP)
	{
		pev->movetype = MOVETYPE_NOCLIP;
		m_setFootStepSoundTime = gpGlobals->time;
	}

	const float oldSpeed = pev->speed;
	pev->velocity.x = 0.0f;
	pev->velocity.y = 0.0f;
	if (m_moveSpeed == 0.0f || !IsAlive(m_iEntity))
	{
		pev->speed = 0.0f;
		return;
	}

	Vector crouchSize = m_npcSize[1];
	const swnav::Point bboxMins = {
		pev->origin.x + pev->mins.x, pev->origin.y + pev->mins.y, pev->origin.z + pev->mins.z
	};
	const swnav::Point bboxMaxs = {
		pev->origin.x + pev->maxs.x, pev->origin.y + pev->maxs.y, pev->origin.z + pev->maxs.z
	};
	if (g_navMesh.IsCrouchOverlappingBounds(bboxMins, bboxMaxs))
		m_crouchAction = true;

	if (!m_crouchAction && (pev->flags & FL_DUCKING) && m_crouchDelayTime < gpGlobals->time)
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
		m_worldClipVerticalVelocity = NavMeshJumpVelocity() + ((pev->flags & FL_DUCKING) ? 36.0f : 32.0f);
		m_crouchAction = true;
		m_jumpAction = false;
	}

	const bool onFloor = IsOnFloor(m_iEntity);
	const float trueSpeed = m_moveSpeed;
	CheckStuck(oldSpeed);
	pev->speed = m_moveSpeed;
	if (onFloor && trueSpeed > 10.0f)
	{
		m_npcAS |= ASC_MOVE;
		if (trueSpeed >= pev->maxspeed / 2)
			m_setFootStepSoundTime = gpGlobals->time;
	}
}


// The NPC keeps a normal solid entity box, but its own movement does not trace
// against the world BSP. Other solid entities are still checked explicitly.
namespace
{
	void TraceNPCStepHull(edict_t *self, const Vector &from, const Vector &to, int traceFlags, TraceResult &tr);

	bool NPCOverlapsSolidEntity(edict_t *self, const Vector &origin)
	{
		const Vector mins = origin + self->v.mins;
		const Vector maxs = origin + self->v.maxs;

		for (int i = 1; i < gpGlobals->maxEntities; i++)
		{
			edict_t *other = INDEXENT(i);
			// World/BSP geometry is intentionally not a horizontal blocker.
			// The step probe uses its real hull only to climb low brush lips.
			if (FNullEnt(other) || other == self || other->v.solid < SOLID_BBOX ||
				other->v.solid == SOLID_BSP)
				continue;

			if (maxs.x <= other->v.absmin.x || mins.x >= other->v.absmax.x ||
				maxs.y <= other->v.absmin.y || mins.y >= other->v.absmax.y ||
				maxs.z <= other->v.absmin.z || mins.z >= other->v.absmax.z)
				continue;

			return true;
		}

		return false;
	}

	bool IsInHurtTrigger(edict_t *self, const Vector &origin);

	struct Blocker
	{
		edict_t *entity;
		NPC *npc; // Null for players.
		Vector destination;
	};

	struct PlayerPush
	{
		bool active;
		swpush::Spot spot;
		float strength, until;
	};
	PlayerPush s_playerPush[33];

	// Ground that players are kept off while an NPC is coming down on it.
	struct Zone
	{
		swpush::Box box;
		const void *owner;
		float footZ, until;
	};
	Zone s_zones[16];

	bool ZoneLive(const Zone &zone)
	{
		// The upper bound drops zones left over from an earlier map.
		return zone.owner && zone.until > gpGlobals->time && zone.until - gpGlobals->time < 1.0f;
	}

	void HoldZone(const void *owner, const Vector &centre, float halfWidth, float footZ)
	{
		Zone *slot = null;
		for (int i = 0; i < 16; i++)
		{
			if (s_zones[i].owner == owner) { slot = &s_zones[i]; break; }
			if (!slot && !ZoneLive(s_zones[i])) slot = &s_zones[i];
		}
		if (!slot) return;
		slot->owner = owner;
		slot->box.x = centre.x;
		slot->box.y = centre.y;
		slot->box.halfX = slot->box.halfY = halfWidth;
		slot->footZ = footZ;
		slot->until = gpGlobals->time + 0.15f;
	}

	bool OverlapsBody(edict_t *self, const Vector &origin)
	{
		const Vector mins = origin + self->v.mins - Vector(1.0f, 1.0f, 1.0f);
		const Vector maxs = origin + self->v.maxs + Vector(1.0f, 1.0f, 1.0f);
		for (int i = 1; i < gpGlobals->maxEntities; i++)
		{
			edict_t *other = INDEXENT(i);
			if (FNullEnt(other) || other == self || other->v.solid < SOLID_BBOX ||
				other->v.solid == SOLID_BSP || !IsAlive(other)) continue;
			if (!(other->v.flags & FL_CLIENT) && g_npcManager->IsSwNPC(other) == null) continue;
			if (maxs.x > other->v.absmin.x && mins.x < other->v.absmax.x &&
				maxs.y > other->v.absmin.y && mins.y < other->v.absmax.y &&
				maxs.z > other->v.absmin.z && mins.z < other->v.absmax.z)
				return true;
		}
		return false;
	}

	bool PushDestinationIsClear(edict_t *mover, const Vector &destination, edict_t *jumper,
		const std::vector<Blocker> &blockers)
	{
		const int hull = (mover->v.flags & FL_DUCKING) ? head_hull : human_hull;
		TraceResult trace;
		TraceHull(mover->v.origin, destination, ignore_monsters, hull, mover, &trace);
		if (trace.fStartSolid || trace.fAllSolid || trace.flFraction < 0.999f) return false;

		const Vector mins = destination + mover->v.mins;
		const Vector maxs = destination + mover->v.maxs;
		for (int index = 1; index < gpGlobals->maxEntities; index++)
		{
			edict_t *other = INDEXENT(index);
			if (FNullEnt(other) || other == mover || other == jumper ||
				other->v.solid < SOLID_BBOX || other->v.solid == SOLID_BSP) continue;
			bool moving = false; // Other blockers leave; their spots are kept apart.
			for (size_t i = 0; i < blockers.size(); i++)
				moving = moving || blockers[i].entity == other;
			if (moving) continue;
			if (maxs.x <= other->v.absmin.x || mins.x >= other->v.absmax.x ||
				maxs.y <= other->v.absmin.y || mins.y >= other->v.absmax.y ||
				maxs.z <= other->v.absmin.z || mins.z >= other->v.absmax.z) continue;
			return false;
		}
		return !IsInHurtTrigger(mover, destination);
	}

	// Floor no more than a step below one point of a body's footprint.
	struct PushFloor
	{
		edict_t *mover;
		float foot; // Own floor, or the landing's for someone in the air.
		bool operator()(float x, float y) const
		{
			TraceResult trace;
			TraceLine(Vector(x, y, foot + 8.0f), Vector(x, y, foot - 19.0f),
				ignore_monsters, ignore_glass, mover, &trace);
			if (trace.fStartSolid || trace.flFraction >= 1.0f || trace.vecPlaneNormal.z < 0.7f)
				return false;
			const int contents = POINT_CONTENTS(trace.vecEndPos + Vector(0.0f, 0.0f, 1.0f));
			return contents != CONTENTS_LAVA && contents != CONTENTS_SLIME;
		}
	};

	swpush::Box BodyBox(edict_t *entity)
	{
		const swpush::Box box = { entity->v.origin.x, entity->v.origin.y,
			(entity->v.maxs.x - entity->v.mins.x) * 0.5f, (entity->v.maxs.y - entity->v.mins.y) * 0.5f };
		return box;
	}

	// Collision-free, floor-supported places that take 'other' off 'area'.
	void SafeSpots(edict_t *other, const swpush::Box &area, float areaFootZ, edict_t *jumper,
		const std::vector<Blocker> &blockers, std::vector<swpush::Spot> &out)
	{
		const float clearance = fmaxf(0.0f, fminf(64.0f, CVAR_GET_FLOAT("npc_navmesh_jump_push_clearance")));
		const float radius = fmaxf(0.0f, fminf(256.0f, CVAR_GET_FLOAT("npc_navmesh_jump_push_search_radius")));
		const float step = fmaxf(1.0f, fminf(32.0f, CVAR_GET_FLOAT("npc_navmesh_jump_push_search_step")));
		int attempts = static_cast<int>(CVAR_GET_FLOAT("npc_navmesh_jump_push_attempts") + 0.5f);
		if (attempts < 1) attempts = 1;
		if (attempts > 32) attempts = 32;

		const swpush::Box body = BodyBox(other);
		std::vector<swpush::Spot> spots;
		swpush::Candidates(body, area, clearance + 1.0f, step, radius, attempts, spots);
		const swpush::Spot from = { body.x, body.y };
		const PushFloor floor = { other, (other->v.flags & FL_ONGROUND) ?
			other->v.origin.z + other->v.mins.z : areaFootZ };
		out.clear();
		for (size_t j = 0; j < spots.size(); j++)
			if (PushDestinationIsClear(other, Vector(spots[j].x, spots[j].y, other->v.origin.z),
					jumper, blockers) &&
				swpush::SupportedPath(from, spots[j], body.halfX, body.halfY, floor))
				out.push_back(spots[j]);
	}

	// Finds a separate safe spot for everyone on the landing. False means the
	// jump must not be made: somebody cannot be moved off it safely.
	bool PlanLandingPush(edict_t *self, const Vector &origin, std::vector<Blocker> &blockers)
	{
		blockers.clear();
		if (FNullEnt(self)) return false;
		if (CVAR_GET_FLOAT("npc_navmesh_jump_push_enabled") < 0.5f) return true;
		const bool pushPlayers = CVAR_GET_FLOAT("npc_navmesh_jump_push_players") >= 0.5f;
		const bool pushNPCs = CVAR_GET_FLOAT("npc_navmesh_jump_push_npcs") >= 0.5f;

		const Vector mins = origin + self->v.mins;
		const Vector maxs = origin + self->v.maxs;
		const swpush::Box landing = { (mins.x + maxs.x) * 0.5f, (mins.y + maxs.y) * 0.5f,
			(maxs.x - mins.x) * 0.5f, (maxs.y - mins.y) * 0.5f };
		for (int index = 1; index < gpGlobals->maxEntities; index++)
		{
			edict_t *other = INDEXENT(index);
			if (FNullEnt(other) || other == self || other->v.solid < SOLID_BBOX ||
				other->v.solid == SOLID_BSP) continue;
			if (maxs.x <= other->v.absmin.x || mins.x >= other->v.absmax.x ||
				maxs.y <= other->v.absmin.y || mins.y >= other->v.absmax.y ||
				maxs.z <= other->v.absmin.z || mins.z >= other->v.absmax.z) continue;
			const bool player = (other->v.flags & FL_CLIENT) != 0;
			NPC *npc = (!player && g_npcManager != null) ? g_npcManager->IsSwNPC(other) : null;
			if (!IsAlive(other) || (player && !pushPlayers) || (!player && (!npc || !pushNPCs)))
				return false;
			const Blocker blocker = { other, npc, other->v.origin };
			blockers.push_back(blocker);
		}
		if (blockers.empty()) return true;
		if (blockers.size() > 8) return false;

		std::vector<swpush::Box> bodies;
		std::vector<std::vector<swpush::Spot> > options(blockers.size());
		for (size_t i = 0; i < blockers.size(); i++)
		{
			edict_t *other = blockers[i].entity;
			bodies.push_back(BodyBox(other));
			SafeSpots(other, landing, mins.z, self, blockers, options[i]);
			if (options[i].empty()) return false;
		}
		std::vector<swpush::Spot> chosen;
		if (!swpush::Assign(bodies, options, chosen)) return false;
		for (size_t i = 0; i < blockers.size(); i++)
		{
			blockers[i].destination.x = chosen[i].x;
			blockers[i].destination.y = chosen[i].y;
		}
		return true;
	}

	// Called as the NPC takes off, while nothing overlaps the players yet, so
	// ordinary player movement can walk them clear before it lands.
	void StartPlayerPushes(const std::vector<Blocker> &blockers)
	{
		const float strength = fmaxf(0.0f, fminf(1000.0f, CVAR_GET_FLOAT("npc_navmesh_jump_push_strength")));
		const float upward = fmaxf(0.0f, fminf(500.0f, CVAR_GET_FLOAT("npc_navmesh_jump_push_player_upward")));
		if (strength < 1.0f) return;
		for (size_t i = 0; i < blockers.size(); i++)
		{
			const int index = ENTINDEX(blockers[i].entity);
			if (blockers[i].npc != null || index < 1 || index > 32) continue;
			PlayerPush &push = s_playerPush[index];
			push.active = true;
			push.spot.x = blockers[i].destination.x;
			push.spot.y = blockers[i].destination.y;
			push.strength = strength;
			push.until = gpGlobals->time + 0.8f;
			if (blockers[i].entity->v.velocity.z < upward)
				blockers[i].entity->v.velocity.z = upward;
		}
	}

	// On touchdown NPC blockers are placed on their spots. Players are steered
	// by their own movement; the jumper stays non-solid until they are clear.
	void PushJumpLandingBlockers(edict_t *self, const Vector &origin)
	{
		std::vector<Blocker> blockers;
		if (!PlanLandingPush(self, origin, blockers)) return;
		const float npcUpward = fmaxf(0.0f, fminf(500.0f, CVAR_GET_FLOAT("npc_navmesh_jump_push_npc_upward")));
		for (size_t i = 0; i < blockers.size(); i++)
		{
			if (blockers[i].npc == null) continue;
			SET_ORIGIN(blockers[i].entity, blockers[i].destination);
			if (npcUpward > 0.0f) blockers[i].npc->ApplyLandingPush(npcUpward);
		}
		StartPlayerPushes(blockers);
	}

	bool IsWalkableStepSurface(const TraceResult &tr);

	// A downward monster-hull trace follows world and BSP entity surfaces.
	// Starting one step height above the candidate lets the NPC climb a curb
	// and remain supported while walking across func_button / func_wall tops.
	// Sample the actual foot footprint instead of a single center hull.
	// Bridge planks can have small air seams that are narrower than the NPC;
	// one ray may fall through a seam even though the remaining footprint is
	// still supported. As with target support, use center plus four inner corners.
	bool FindWalkableSupport(edict_t *self, const Vector &candidate, const Vector &previous,
		Vector &supported, float maxDrop = 32.0f, float maxRise = 17.0f)
	{
		const float stepHeight = maxRise;

		const float minX = candidate.x + self->v.mins.x + 2.0f;
		const float maxX = candidate.x + self->v.maxs.x - 2.0f;
		const float minY = candidate.y + self->v.mins.y + 2.0f;
		const float maxY = candidate.y + self->v.maxs.y - 2.0f;
		const float sampleX[5] = {
			candidate.x, minX, maxX, minX, maxX
		};
		const float sampleY[5] = {
			candidate.y, minY, minY, maxY, maxY
		};

		const float startZ = candidate.z + self->v.maxs.z + 2.0f;
		const float endZ = candidate.z + self->v.mins.z - maxDrop;
		float floorHeights[5];
		float lowerFloorHeights[5];
		int supportCount = 0;
		int lowerSupportCount = 0;

		// Prefer the footprint's majority floor when the NPC is leaving a
		// raised brush. A full-hull downward trace reports the highest surface
		// touched by any part of the hull, so a small overlap with a func_button
		// can otherwise keep the whole NPC at button height indefinitely.
		for (int sample = 0; sample < 5; sample++)
		{
			TraceResult tr;
			const Vector rayStart(sampleX[sample], sampleY[sample], startZ);
			const Vector rayEnd(sampleX[sample], sampleY[sample], endZ);
			TraceLine(rayStart, rayEnd, ignore_monsters, ignore_glass, self, &tr);

			if (tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 1.0f ||
				!IsWalkableStepSurface(tr))
				continue;

			const float floorOriginZ = tr.vecEndPos.z - self->v.mins.z;
			const float rise = floorOriginZ - previous.z;
			if (rise > stepHeight + 0.5f || rise < -maxDrop)
				continue;

			int insert = supportCount;
			while (insert > 0 && floorHeights[insert - 1] > floorOriginZ)
			{
				floorHeights[insert] = floorHeights[insert - 1];
				insert--;
			}
			floorHeights[insert] = floorOriginZ;
			supportCount++;

			// Track samples that have reached a lower floor separately. During
			// an edge transition, the remaining part of the hull can still touch
			// the raised brush and make the full-hull trace report its top.
			if (floorOriginZ < previous.z - 1.0f)
			{
				int lowerInsert = lowerSupportCount;
				while (lowerInsert > 0 && lowerFloorHeights[lowerInsert - 1] > floorOriginZ)
				{
					lowerFloorHeights[lowerInsert] = lowerFloorHeights[lowerInsert - 1];
					lowerInsert--;
				}
				lowerFloorHeights[lowerInsert] = floorOriginZ;
				lowerSupportCount++;
			}
		}

		// Begin descending when the leading part of the footprint has found
		// lower ground and no more than two samples still support the old level.
		// The full-hull fallback sees any trailing overlap with the raised brush
		// and can otherwise pin the NPC at its old height.
		const int nonLowerSupportCount = supportCount - lowerSupportCount;
		if (lowerSupportCount >= 1 && nonLowerSupportCount <= 2)
		{
			supported = candidate;
			supported.z = lowerFloorHeights[(lowerSupportCount - 1) / 2];
			return true;
		}

		// Three of the five samples establish a majority. Use their lower
		// median so one or two samples still touching the upper button/plank
		// cannot pin the NPC above the lower floor.
		if (supportCount >= 3)
		{
			supported = candidate;
			supported.z = floorHeights[(supportCount - 1) / 2];
			return true;
		}

		// Sparse point samples can all miss narrow bridge planks or seams.
		// Keep the full-hull trace as a fallback for those cases, not as the
		// first choice when most of the footprint already sees a lower floor.
		TraceResult hullSupport;
		TraceNPCStepHull(self, candidate + Vector(0.0f, 0.0f, stepHeight),
			candidate - Vector(0.0f, 0.0f, maxDrop), ignore_monsters, hullSupport);
		if (!hullSupport.fStartSolid && !hullSupport.fAllSolid &&
			hullSupport.flFraction < 1.0f && IsWalkableStepSurface(hullSupport))
		{
			const float rise = hullSupport.vecEndPos.z - previous.z;
			if (rise <= stepHeight + 0.5f && rise >= -maxDrop)
			{
				supported = hullSupport.vecEndPos;
				return true;
			}
		}

		if (supportCount <= 0)
			return false;

		supported = candidate;
		supported.z = floorHeights[(supportCount - 1) / 2];
		return true;
	}

	// Synthetic navmesh support samples the NPC foot footprint. This is only
	// used after physical world/BSP support fails.
	bool FindNavMeshSupport(edict_t *self, const Vector &candidate, Vector &supported,
		float verticalRange = 12.0f, float maxRise = 17.5f, float maxDrop = 32.0f)
	{
		const float minX = candidate.x + self->v.mins.x + 2.0f;
		const float maxX = candidate.x + self->v.maxs.x - 2.0f;
		const float minY = candidate.y + self->v.mins.y + 2.0f;
		const float maxY = candidate.y + self->v.maxs.y - 2.0f;
		const float sampleX[5] = { candidate.x, minX, maxX, minX, maxX };
		const float sampleY[5] = { candidate.y, minY, minY, maxY, maxY };
		const float candidateFootZ = candidate.z + self->v.mins.z;
		float floorOrigins[5];
		int supportCount = 0;
		for (int sample = 0; sample < 5; sample++)
		{
			const swnav::Point foot = { sampleX[sample], sampleY[sample], candidateFootZ };
			swnav::Point floor;
			if (!g_navMesh.ProjectPoint(foot, floor, 2.0f, verticalRange))
				continue;
			const float rise = floor.z - candidateFootZ;
			if (rise > maxRise || rise < -maxDrop)
				continue;
			int insert = supportCount;
			while (insert > 0 && floorOrigins[insert - 1] > floor.z)
			{
				floorOrigins[insert] = floorOrigins[insert - 1];
				insert--;
			}
			floorOrigins[insert] = floor.z;
			supportCount++;
		}
		if (supportCount == 0)
			return false;
		supported = candidate;
		supported.z = floorOrigins[(supportCount - 1) / 2] - self->v.mins.z;
		return true;
	}

	// Trace the actual NPC hull so both world curbs and SOLID_BSP entities
	// can trigger a step. Ordinary movement remains world-noclip; this probe is
	// only used to recognize a low riser and move onto its top.
	void TraceNPCStepHull(edict_t *self, const Vector &from, const Vector &to, int traceFlags, TraceResult &tr)
	{
		const float start[3] = { from.x, from.y, from.z };
		const float end[3] = { to.x, to.y, to.z };
		tr.pHit = null;
		g_engfuncs.pfnTraceMonsterHull(self, start, end, traceFlags, self, &tr);
	}

	bool IsWalkableStepSurface(const TraceResult &tr)
	{
		return tr.vecPlaneNormal.z > 0.5f &&
			(FNullEnt(tr.pHit) || tr.pHit == INDEXENT(0) || tr.pHit->v.solid == SOLID_BSP);
	}

	// Adapt the archived branch's tested StepUp probe to the noclip mover.
	// Terrain-only traces deliberately ignore monsters; actor collision remains
	// a separate explicit check after the step has been resolved.
	struct NPCStepTrace
	{
		edict_t *entity;

		swstep::Hit operator()(const float *from, const float *to) const
		{
			TraceResult tr;
			tr.pHit = null;
			g_engfuncs.pfnTraceMonsterHull(entity, from, to, ignore_monsters, entity, &tr);

			swstep::Hit hit;
			hit.fraction = tr.flFraction;
			hit.startSolid = tr.fStartSolid != 0 || tr.fAllSolid != 0;
			hit.brush = tr.pHit != null && tr.pHit->v.solid == SOLID_BSP;
			hit.normalZ = tr.vecPlaneNormal.z;
			hit.end[0] = tr.vecEndPos.x;
			hit.end[1] = tr.vecEndPos.y;
			hit.end[2] = tr.vecEndPos.z;
			return hit;
		}
	};

	bool TryStepUpBrush(edict_t *self, const Vector &from, const Vector &offset,
		Vector &stepped, bool ignoreDynamicEntities)
	{
		const float distance = GetDistance2D(offset);
		if (distance <= 0.01f)
			return false;

		const float origin[3] = { from.x, from.y, from.z };
		float out[3];
		NPCStepTrace trace = { self };
		if (!swstep::StepUp(trace, origin, offset.x / distance, offset.y / distance, out, distance))
			return false;

		stepped = Vector(out[0], out[1], out[2]);
		Vector footprintSupport;
		if (!FindWalkableSupport(self, stepped, from, footprintSupport,
			32.0f, swstep::STEP_HEIGHT))
			return false;
		stepped = footprintSupport;
		return ignoreDynamicEntities || !NPCOverlapsSolidEntity(self, stepped);
	}


	bool IsInHurtTrigger(edict_t *self, const Vector &origin)
	{
		const Vector mins = origin + self->v.mins;
		const Vector maxs = origin + self->v.maxs;
		for (int i = 1; i < gpGlobals->maxEntities; i++)
		{
			edict_t *other = INDEXENT(i);
			if (FNullEnt(other) || other->v.solid != SOLID_TRIGGER || other->v.dmg <= 0.0f ||
				strcmp(STRING(other->v.classname), "trigger_hurt") != 0)
				continue;
			if (mins.x < other->v.absmax.x && maxs.x > other->v.absmin.x &&
				mins.y < other->v.absmax.y && maxs.y > other->v.absmin.y &&
				mins.z < other->v.absmax.z && maxs.z > other->v.absmin.z)
				return true;
		}
		return false;
	}

	bool FindNPCDropLanding(const swnav::Point &edge, const swnav::Point &outward,
		swnav::Point &landing, void *context)
	{
		edict_t *self = static_cast<edict_t *>(context);
		if (FNullEnt(self))
			return false;

		const float offsets[] = { 28.0f, 36.0f, 44.0f, 52.0f };
		for (size_t offsetIndex = 0; offsetIndex < sizeof(offsets) / sizeof(offsets[0]); offsetIndex++)
		{
			const Vector sample(edge.x + outward.x * offsets[offsetIndex],
				edge.y + outward.y * offsets[offsetIndex], edge.z);
			TraceResult floorTrace;
			TraceLine(sample + Vector(0.0f, 0.0f, 4.0f),
				sample - Vector(0.0f, 0.0f, 1024.0f),
				ignore_monsters, ignore_glass, self, &floorTrace);
			if (floorTrace.fStartSolid || floorTrace.fAllSolid ||
				floorTrace.flFraction >= 1.0f || !IsWalkableStepSurface(floorTrace) ||
				floorTrace.vecPlaneNormal.z <= 0.5f)
				continue;
			if (edge.z - floorTrace.vecEndPos.z < 18.0f)
			{
				// Floor carries on right past the edge: this is not a ledge.
				if (offsetIndex == 0)
					break;
				continue;
			}

			const int contents = POINT_CONTENTS(floorTrace.vecEndPos + Vector(0.0f, 0.0f, 1.0f));
			if (contents == CONTENTS_LAVA || contents == CONTENTS_SLIME)
				continue;

			const swnav::Point floorPoint = {
				floorTrace.vecEndPos.x, floorTrace.vecEndPos.y, floorTrace.vecEndPos.z
			};
			swnav::Point projected;
			if (!g_navMesh.ProjectPoint(floorPoint, projected, 16.0f, 12.0f) ||
				fabsf(projected.z - floorPoint.z) > 8.0f ||
				edge.z - projected.z < 18.0f)
				continue;

			const float sampleX[5] = {
				projected.x,
				projected.x + self->v.mins.x + 2.0f,
				projected.x + self->v.maxs.x - 2.0f,
				projected.x + self->v.mins.x + 2.0f,
				projected.x + self->v.maxs.x - 2.0f
			};
			const float sampleY[5] = {
				projected.y,
				projected.y + self->v.mins.y + 2.0f,
				projected.y + self->v.mins.y + 2.0f,
				projected.y + self->v.maxs.y - 2.0f,
				projected.y + self->v.maxs.y - 2.0f
			};
			int supportCount = 0;
			for (int sampleIndex = 0; sampleIndex < 5; sampleIndex++)
			{
				TraceResult supportTrace;
				TraceLine(Vector(sampleX[sampleIndex], sampleY[sampleIndex], floorPoint.z + 8.0f),
					Vector(sampleX[sampleIndex], sampleY[sampleIndex], floorPoint.z - 20.0f),
					ignore_monsters, ignore_glass, self, &supportTrace);
				if (!supportTrace.fStartSolid && !supportTrace.fAllSolid &&
					supportTrace.flFraction < 1.0f && IsWalkableStepSurface(supportTrace) &&
					supportTrace.vecPlaneNormal.z > 0.5f &&
					fabsf(supportTrace.vecEndPos.z - floorPoint.z) <= 8.0f)
					supportCount++;
			}
			if (supportCount < 3)
				continue;

			const Vector landingOrigin(projected.x, projected.y, projected.z - self->v.mins.z);
			if (NPCOverlapsSolidEntity(self, landingOrigin))
				continue;

			// The upper-height sweep rejects a wall or overhang between the
			// takeoff edge and landing footprint before accepting the transition.
			const Vector takeoffOrigin(edge.x - outward.x * 20.0f,
				edge.y - outward.y * 20.0f, edge.z - self->v.mins.z + 1.0f);
			const Vector landingSweepEnd(projected.x, projected.y, takeoffOrigin.z);
			TraceResult clearance;
			TraceNPCStepHull(self, takeoffOrigin, landingSweepEnd, ignore_monsters, clearance);
			if (clearance.fStartSolid || clearance.fAllSolid || clearance.flFraction < 1.0f)
				continue;

			// Validate the NPC's current hull at the landing position without
			// imposing a standing-height requirement on crouch-capable NPCs.
			TraceNPCStepHull(self, landingOrigin + Vector(0.0f, 0.0f, 2.0f),
				landingOrigin + Vector(0.0f, 0.0f, 2.0f), ignore_monsters, clearance);
			if (clearance.fStartSolid || clearance.fAllSolid)
				continue;

			// Sweep the fall itself for anything that would catch the NPC.
			TraceNPCStepHull(self, landingSweepEnd, landingOrigin + Vector(0.0f, 0.0f, 2.0f),
				ignore_monsters, clearance);
			if (clearance.fStartSolid || clearance.fAllSolid ||
				(clearance.flFraction < 1.0f && clearance.vecEndPos.z > landingOrigin.z + 8.0f))
				continue;

			if (IsInHurtTrigger(self, landingOrigin))
				continue;

			landing = projected;
			return true;
		}

		return false;
	}

	bool ResolveNPCMove(edict_t *self, const Vector &from, const Vector &offset,
		bool wasGrounded, bool ignoreDynamicEntities, bool allowUnsupported,
		Vector &result, bool &isGrounded)
	{
		const Vector candidate = from + offset;
		result = candidate;
		isGrounded = false;

		bool stepped = false;
		if (wasGrounded)
		{
			// Preserve the custom step-up probe, but do not let failed support
			// checks turn a normal grounded walk into an unplanned fall.
			Vector stepResult;
			if (TryStepUpBrush(self, from, offset, stepResult, ignoreDynamicEntities))
			{
				result = stepResult;
				isGrounded = true;
				stepped = true;
			}
		}

		if (!stepped)
		{
			// MOVETYPE_NOCLIP remains for custom vertical physics, but each
			// horizontal substep now sweeps the real NPC hull against BSP geometry.
			// The caller's axis fallback provides wall sliding around corners.
			TraceResult worldTrace;
			TraceNPCStepHull(self, from + Vector(0.0f, 0.0f, 1.0f),
				candidate + Vector(0.0f, 0.0f, 1.0f), ignore_monsters, worldTrace);
			if (worldTrace.fStartSolid || worldTrace.fAllSolid || worldTrace.flFraction < 0.999f)
				return false;

			if (wasGrounded)
			{
				// Ordinary travel follows real floor support, with navmesh support
				// retained only for narrow synthetic seams.
				isGrounded = FindWalkableSupport(self, candidate, from, result,
					17.0f, 17.0f);
				if (!isGrounded)
					isGrounded = FindFuncButtonTopSupport(self, candidate, from,
						17.0f, 17.0f, result);
				if (!isGrounded && FindNavMeshSupport(self, candidate, result,
					12.0f, 17.5f, 17.0f))
					isGrounded = true;
				if (!swstep::CanContinueWithoutSupport(wasGrounded, isGrounded, allowUnsupported))
					return false;
			}
		}
		if (!ignoreDynamicEntities && NPCOverlapsSolidEntity(self, result))
			return false;

		return true;
	}
	}



// Custom substep movement keeps noclip vertical physics, but hull-traces
// horizontal movement against BSP geometry and resolves low steps explicitly.
void NPC::MoveIgnoringWorld(void)
{
	if (!m_workNPC || FNullEnt(m_iEntity) || !IsAlive(m_iEntity))
		return;

	pev->movetype = MOVETYPE_NOCLIP;
	pev->velocity.x = 0.0f;
	pev->velocity.y = 0.0f;

	float frameTime = gpGlobals->frametime;
	if (frameTime < 0.0f)
		frameTime = 0.0f;
	if (frameTime > 0.1f)
		frameTime = 0.1f;

	Vector position = pev->origin;
	bool grounded = (pev->flags & FL_ONGROUND) != 0 && m_worldClipVerticalVelocity <= 0.1f;
	const bool leaping = m_jump.active && m_jump.launched && !m_jump.walk;
	const bool ignoreDynamicEntities = leaping || m_ghost;
	const bool allowUnsupported = (m_jump.active && m_jump.launched && m_jump.walk) ||
		(m_drop.active && m_drop.leaving);

	if (frameTime > 0.0f && m_moveSpeed > 0.0f && m_waitLadderTime <= gpGlobals->time)
	{
		Vector direction = m_destOrigin - position;
		direction.z = 0.0f;
		const float distance = GetDistance2D(direction);
		if (distance > 0.5f)
		{
			const float desiredTravel = m_moveSpeed * frameTime;
			const float travel = desiredTravel < distance ? desiredTravel : distance;
			const float dx = direction.x / distance * travel;
			const float dy = direction.y / distance * travel;
			// Keep each actual substep at four world units or less so the
			// archived four-unit step probe cannot skip a narrow stair tread.
			int steps = static_cast<int>(ceilf(travel / 4.0f));
			if (steps < 1)
				steps = 1;

			const Vector step(dx / steps, dy / steps, 0.0f);
			for (int i = 0; i < steps; i++)
			{
				Vector candidate;
				bool candidateGrounded = false;
				bool moved = ResolveNPCMove(m_iEntity, position, step, grounded, ignoreDynamicEntities, allowUnsupported, candidate, candidateGrounded);

				if (!moved)
				{
					const Vector xStep(step.x, 0.0f, 0.0f);
					const Vector yStep(0.0f, step.y, 0.0f);
					Vector xCandidate, yCandidate;
					bool xGrounded = false, yGrounded = false;
					const bool xClear = fabsf(step.x) > 0.001f &&
						ResolveNPCMove(m_iEntity, position, xStep, grounded, ignoreDynamicEntities, allowUnsupported, xCandidate, xGrounded);
					const bool yClear = fabsf(step.y) > 0.001f &&
						ResolveNPCMove(m_iEntity, position, yStep, grounded, ignoreDynamicEntities, allowUnsupported, yCandidate, yGrounded);

					if (xClear && yClear)
					{
						if (fabsf(step.x) >= fabsf(step.y))
						{
							candidate = xCandidate;
							candidateGrounded = xGrounded;
						}
						else
						{
							candidate = yCandidate;
							candidateGrounded = yGrounded;
						}
					}
					else if (xClear)
					{
						candidate = xCandidate;
						candidateGrounded = xGrounded;
					}
					else if (yClear)
					{
						candidate = yCandidate;
						candidateGrounded = yGrounded;
					}
					else
						break;
				}

				position = candidate;
				grounded = candidateGrounded;
			}
		}
	}

	if (!grounded && frameTime > 0.0f)
	{
		const float gravity = CVAR_GET_FLOAT("sv_gravity") * pev->gravity;
		const float oldFoot = position.z + pev->mins.z;
		const float newVelocity = m_worldClipVerticalVelocity - gravity * frameTime;
		Vector falling = position;
		falling.z += (m_worldClipVerticalVelocity + newVelocity) * 0.5f * frameTime;
		const float newFoot = falling.z + pev->mins.z;

		if (newVelocity <= 0.0f)
		{
			// Sweep only the actual falling segment. This keeps the NPC attached
			// to ramp planes and thin brush tops instead of snapping to a nearby
			// navmesh polygon at the wrong height.
			TraceResult floorTrace;
			TraceNPCStepHull(m_iEntity, position + Vector(0.0f, 0.0f, 1.0f),
				falling - Vector(0.0f, 0.0f, 1.0f), ignore_monsters, floorTrace);
			if (!floorTrace.fStartSolid && !floorTrace.fAllSolid &&
				floorTrace.flFraction < 1.0f && floorTrace.vecPlaneNormal.z > 0.5f)
			{
				falling = floorTrace.vecEndPos;
				m_worldClipVerticalVelocity = 0.0f;
				grounded = true;
			}
			else
			{
				// If the center hull misses a button/plank seam, sample the
				// entire foot print against world and SOLID_BSP surfaces before
				// falling back to synthetic navmesh support.
				Vector supported;
				const float fallDistance = fabsf(newVelocity * frameTime) + 16.0f;
				const float verticalRange = fallDistance > 48.0f ? fallDistance : 48.0f;
				bool foundSupport = FindWalkableSupport(m_iEntity, falling,
					position, supported, verticalRange);
				if (!foundSupport ||
					supported.z + pev->mins.z > oldFoot + 0.5f ||
					supported.z + pev->mins.z < newFoot - 0.5f)
				{
					foundSupport = FindFuncButtonTopSupport(m_iEntity, falling,
						position, verticalRange, 17.0f, supported);
				}
				if (foundSupport &&
					supported.z + pev->mins.z <= oldFoot + 0.5f &&
					supported.z + pev->mins.z >= newFoot - 0.5f)
				{
					falling.z = supported.z;
					m_worldClipVerticalVelocity = 0.0f;
					grounded = true;
				}
				else if (FindNavMeshSupport(m_iEntity, falling, supported,
					verticalRange, verticalRange, verticalRange) &&
					supported.z + pev->mins.z <= oldFoot + 0.5f &&
					supported.z + pev->mins.z >= newFoot - 0.5f)
				{
					falling.z = supported.z;
					m_worldClipVerticalVelocity = 0.0f;
					grounded = true;
				}
			}
		}

		// Dynamic entity overlap is not floor support. In particular, touching
		// the side of another SwNPC must not zero vertical velocity and set
		// FL_ONGROUND; only the world/BSP floor traces above can land this mover.
		if (!grounded)
			m_worldClipVerticalVelocity = newVelocity;

		position = falling;
	}
	else if (grounded)
		m_worldClipVerticalVelocity = 0.0f;

	// Somebody under or in a jumping NPC would leave both stuck, so it is not
	// solid until they are apart. SET_ORIGIN relinks it either way.
	if (leaping)
		m_jumpGhostUntil = gpGlobals->time + 0.5f;
	const bool recent = gpGlobals->time < m_jumpGhostUntil;
	const bool ghost = (recent || m_ghost) && OverlapsBody(m_iEntity, position);
	if (ghost != m_ghost)
	{
		m_ghost = ghost;
		pev->solid = ghost ? SOLID_NOT : SOLID_SLIDEBOX;
	}
	if (leaping)
		HoldZone(this, Vector(m_jump.landing.x, m_jump.landing.y, 0.0f),
			pev->maxs.x + 8.0f, m_jump.landing.z);
	else if ((recent || m_ghost) && CVAR_GET_FLOAT("npc_navmesh_jump_push_enabled") >= 0.5f)
		HoldZone(this, position, pev->maxs.x + 8.0f, position.z + pev->mins.z);

	SET_ORIGIN(m_iEntity, position);
	pev->velocity.z = 0.0f;
	if (grounded)
	{
		pev->flags |= FL_ONGROUND;
		pev->groundentity = INDEXENT(0);
	}
	else
	{
		pev->flags &= ~FL_ONGROUND;
		pev->groundentity = null;
	}

	if (m_jump.active && m_jump.launched && grounded && !m_jump.landingPushed)
	{
		const float landingDx = position.x - m_jump.landing.x;
		const float landingDy = position.y - m_jump.landing.y;
		const float landingFootZ = position.z + pev->mins.z;
		if (landingDx * landingDx + landingDy * landingDy < 32.0f * 32.0f &&
			fabsf(landingFootZ - m_jump.landing.z) <= 12.0f)
		{
			PushJumpLandingBlockers(m_iEntity, position);
			m_jump.landingPushed = true;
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
	const float stepHeight = swstep::STEP_HEIGHT;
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

	const int goalContents = POINT_CONTENTS(tr.vecEndPos + Vector(0.0f, 0.0f, 1.0f));
	if (goalContents == CONTENTS_LAVA || goalContents == CONTENTS_SLIME)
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
		TraceNPCStepHull(m_iEntity, position, next, ignore_monsters, tr);

		if (tr.fStartSolid || tr.fAllSolid || tr.flFraction < 1.0f)
		{
			// Match the archived path check: try incremental lift heights.
			// A single full-height retry can fail under low ceilings or on
			// irregular bridge lips even when a smaller step is traversable.
			bool stepped = false;
			for (float lift = 4.0f; lift <= stepHeight; lift += 2.0f)
			{
				const Vector raised = position + Vector(0.0f, 0.0f, lift);
				const Vector raisedNext = raised + step;
				TraceNPCStepHull(m_iEntity, raised, raisedNext, ignore_monsters, tr);
				if (!tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 1.0f)
				{
					next = raisedNext;
					stepped = true;
					break;
				}
			}
			if (!stepped)
				return false;
		}

		// Settle onto the floor using the same hull as the live noclip mover.
		const Vector below = Vector(next.x, next.y, position.z - maxDrop);
		TraceNPCStepHull(m_iEntity, next, below, ignore_monsters, tr);
		if (tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 1.0f)
			return false;

		position = tr.vecEndPos;
		const int floorContents = POINT_CONTENTS(position - Vector(0.0f, 0.0f, 35.0f));
		if (floorContents == CONTENTS_LAVA || floorContents == CONTENTS_SLIME)
			return false;
		// Water above the waist from a floor 36 units down is too deep to walk.
		if (floorContents == CONTENTS_WATER && POINT_CONTENTS(position + Vector(0.0f, 0.0f, 1.0f)) == CONTENTS_WATER)
			return false;
	}

	return fabs(position.z - goalHeight) <= 45.0f;
}

bool NPC::NavigateToEntity(edict_t *entity, float stopDistance)
{
	if (FNullEnt(entity) || !IsAlive(entity) || !g_navMesh.IsLoaded())
	{
		m_destOrigin = pev->origin;
		m_moveSpeed = 0.0f;
		return false;
	}

	const Vector targetOrigin = GetEntityOrigin(entity);
	const float distance = GetDistance2D(pev->origin, targetOrigin);
	Vector approachOrigin = targetOrigin;
	if (distance > stopDistance && distance > 0.01f)
	{
		Vector away = pev->origin - targetOrigin;
		const float length = GetDistance2D(away);
		if (length > 0.01f)
		{
			away.x /= length;
			away.y /= length;
			approachOrigin = targetOrigin + away * stopDistance;
		}
	}

	// Direct movement must not interrupt a committed drop or jump.
	if ((m_drop.active || m_jump.active) && m_navPathCount > 0)
	{
		m_directMove = false;
		if (NavigateByMesh(targetOrigin))
			return true;
	}

	const Vector destination = distance <= stopDistance ? targetOrigin : approachOrigin;
	if (gpGlobals->time >= m_directCheckTime)
	{
		m_directClear = IsDirectPathClear(destination);
		m_directCheckTime = gpGlobals->time + 0.3f;
	}

	if (gpGlobals->time >= m_directBlockedUntil && m_directClear)
	{
		m_navPathCount = 0;
		m_drop.active = false;
		m_jump.active = false;
		m_navMeshMove = false;
		m_directMove = true;
		m_lookAt = targetOrigin;
		m_destOrigin = distance <= stopDistance ? pev->origin : destination;
		m_moveSpeed = distance <= stopDistance ? 0.0f : pev->maxspeed;
		return true;
	}

	const bool wasDirectMove = m_directMove;
	m_directMove = false;
	if (wasDirectMove)
	{
		// Compute a fresh corridor on a direct-to-mesh handoff instead of
		// waiting on the stagger timer from an older path.
		m_navPathTime = -1.0f;
		m_navPathCount = 0;
		m_navPathIndex = 1;
	}
	if (NavigateByMesh(targetOrigin))
		return true;

	m_navMeshMove = false;
	m_destOrigin = pev->origin;
	m_moveSpeed = 0.0f;
	return false;
}

// Follows a complete path over the SwNPC-owned navmesh. Off-mesh links are not implemented yet.
bool NPC::NavigateByMesh(const Vector &targetOrigin)
{
	if (NavMeshMode() <= 0 || !g_navMesh.IsLoaded() || IsOnLadder(m_iEntity))
		return false;

	const Vector foot = GetBottomOrigin(m_iEntity);
	const bool grounded = (pev->flags & FL_ONGROUND) != 0;

	if (m_drop.active && m_navPathCount == 0)
		m_drop.active = false;
	if (m_jump.active && m_navPathCount == 0)
		m_jump.active = false;

	if (m_drop.active)
	{
		const swnav::Point feet = { foot.x, foot.y, foot.z };
		const swnav::Point wanted = { targetOrigin.x, targetOrigin.y, targetOrigin.z };
		const swdrop::Result result = swdrop::Update(m_drop, feet,
			grounded, m_worldClipVerticalVelocity, wanted, gpGlobals->time);
		if (result == swdrop::LANDED)
		{
			m_drop.active = false;
			const bool onTarget = fabsf(foot.z - m_drop.landing.z) <= 12.0f &&
				GetDistance2D(foot, Vector(m_drop.landing.x, m_drop.landing.y, foot.z)) < 32.0f;
			m_navPathTime = onTarget ? gpGlobals->time + 0.5f : -1.0f;
		}
		else if (result == swdrop::CANCEL)
		{
			if (gpGlobals->time > m_drop.deadline)
				m_dropSearchTime = gpGlobals->time + 5.0f;
			m_drop.active = false;
			m_navPathTime = -1.0f;
		}
	}

	if (m_jump.active)
	{
		const swnav::Point feet = { foot.x, foot.y, foot.z };
		const swnav::Point wanted = { targetOrigin.x, targetOrigin.y, targetOrigin.z };
		const swjump::Result result = swjump::Update(m_jump, feet,
			grounded, m_worldClipVerticalVelocity, wanted, gpGlobals->time);
		if (result == swjump::LANDED)
		{
			if (!m_jump.walk && !m_jump.landingPushed)
				PushJumpLandingBlockers(m_iEntity, pev->origin);
			m_jumpDiagnosticState = NPC_JUMP_DIAG_LANDED;
			m_npcAS &= ~ASC_JUMP;
			m_jump.active = false;
			m_navPathTime = gpGlobals->time + 0.5f;
		}
		else if (result == swjump::CANCEL)
		{
			m_jumpDiagnosticState = NPC_JUMP_DIAG_CANCELLED;
			m_jump.active = false;
			m_npcAS &= ~ASC_JUMP;
			m_navPathTime = -1.0f;
			m_jumpSearchTime = gpGlobals->time + 0.5f;
		}
	}

	if (!m_drop.active && !m_jump.active && m_navPathTime <= gpGlobals->time)
	{
		// Stagger NPCs so they do not all search on the same frame.
		m_navPathTime = gpGlobals->time + RANDOM_FLOAT(0.9f, 1.2f);
		m_navPathCount = 0;
		m_navPathIndex = 1;

		// Resolve support from the target's bbox footprint, not a single ray
		// through its origin. A player can be held by a ledge while the origin
		// itself is already horizontally over the drop.
		TraceResult tr;
		bool foundSupport = false;
		Vector support = targetOrigin;
		edict_t *targetEntity = !FNullEnt(m_enemy) ? m_enemy :
			(!FNullEnt(m_moveTargetEntity) ? m_moveTargetEntity : null);
		if (!FNullEnt(targetEntity))
		{
			const Vector mins = targetEntity->v.absmin;
			const Vector maxs = targetEntity->v.absmax;
			const float sampleX[5] = { (mins.x + maxs.x) * 0.5f, mins.x + 2.0f, maxs.x - 2.0f,
				mins.x + 2.0f, maxs.x - 2.0f };
			const float sampleY[5] = { (mins.y + maxs.y) * 0.5f, mins.y + 2.0f, mins.y + 2.0f,
				maxs.y - 2.0f, maxs.y - 2.0f };
			float bestZ = -1.0e30f;
			for (int sample = 0; sample < 5; sample++)
			{
				const Vector rayStart(sampleX[sample], sampleY[sample], maxs.z + 2.0f);
				const Vector rayEnd(sampleX[sample], sampleY[sample], mins.z - 256.0f);
				TraceLine(rayStart, rayEnd, ignore_monsters, ignore_glass, m_iEntity, &tr);
				if (tr.flFraction < 1.0f && tr.vecEndPos.z <= maxs.z + 2.0f &&
					tr.vecEndPos.z > bestZ)
				{
					bestZ = tr.vecEndPos.z;
					support = tr.vecEndPos;
					foundSupport = true;
				}
			}
		}
		if (!foundSupport)
		{
			TraceLine(targetOrigin + Vector(0.0f, 0.0f, 8.0f),
				targetOrigin - Vector(0.0f, 0.0f, 256.0f),
				ignore_monsters, ignore_glass, m_iEntity, &tr);
			foundSupport = tr.flFraction < 1.0f;
			support = tr.vecEndPos;
		}

		const swnav::Point start = { foot.x, foot.y, foot.z };
		const swnav::Point goal = { support.x, support.y, support.z };

		if (foundSupport)
		{
			const bool searchDrop = m_dropSearchTime <= gpGlobals->time && grounded;
			const bool searchJump = m_jumpSearchTime <= gpGlobals->time && grounded &&
				!(pev->flags & FL_DUCKING) && !m_crouchAction;
			swnav::DropInfo drop;
			const int count = g_navMesh.FindRoute(start, goal, m_navPath, 32,
				NavMeshCornerClearance(), searchDrop ? FindNPCDropLanding : 0,
				m_iEntity, 0, &drop);
			if (count >= 2)
				m_navPathCount = count;

			if (drop.used && count >= 2)
			{
				const float approach = GetDistance2D(foot,
					Vector(drop.takeoff.x, drop.takeoff.y, foot.z));
				const float speed = pev->maxspeed > 50.0f ? pev->maxspeed : 50.0f;
				m_drop.active = true;
				m_drop.leaving = false;
				m_drop.takeoff = drop.takeoff;
				m_drop.edge = drop.edge;
				m_drop.landing = drop.landing;
				m_drop.goal.x = targetOrigin.x;
				m_drop.goal.y = targetOrigin.y;
				m_drop.goal.z = targetOrigin.z;
				m_drop.deadline = gpGlobals->time + 5.0f +
					2.0f * (drop.dropLength > approach ? drop.dropLength : approach) / speed;
			}
			else if (searchDrop)
				m_dropSearchTime = gpGlobals->time + 1.0f;

			if (searchJump)
			{
				const float baselineLength = drop.used ? drop.dropLength : drop.walkLength;
				const float gravity = CVAR_GET_FLOAT("sv_gravity") * pev->gravity;
				swnav::PathPoint jumpPath[32];
				swnav::JumpInfo jump;
				bool jumpPartial = false;
				const int jumpCount = gravity > 1.0f ?
					g_navMesh.FindJumpRoute(start, goal, jumpPath, 32,
						NavMeshCornerClearance(), m_jumpMaxSpeed * NavMeshJumpMaxSpeedScale(),
						NavMeshJumpVelocity(),
						gravity, baselineLength, &jumpPartial, &jump, &m_jumpDiagnostics) : 0;
				if (gravity <= 1.0f)
					m_jumpDiagnostics = swnav::JumpSearchDiagnostics();
				// Don't select a jump landing on actors who have nowhere safe to move.
				std::vector<Blocker> blockers;
				const bool jumpRouteFound = jump.used && jumpCount >= 2;
				bool landingSafe = jumpRouteFound && jump.walk;
				if (jumpRouteFound && !jump.walk)
					landingSafe = PlanLandingPush(m_iEntity,
						Vector(jump.landing.x, jump.landing.y, jump.landing.z - pev->mins.z), blockers);
				if (jumpRouteFound && landingSafe)
				{
					m_jumpDiagnosticState = jump.walk ? NPC_JUMP_DIAG_WALK_ROUTE : NPC_JUMP_DIAG_ROUTE_READY;
					for (int point = 0; point < jumpCount; point++)
						m_navPath[point] = jumpPath[point];
					m_navPathCount = jumpCount;
					m_drop.active = false;
					m_jump.active = true;
					m_jump.launched = false;
					m_jump.landingPushed = jump.walk;
					m_jump.walk = jump.walk;
					m_jump.takeoff = jump.takeoff;
					m_jump.landing = jump.landing;
					m_jump.goal.x = targetOrigin.x;
					m_jump.goal.y = targetOrigin.y;
					m_jump.goal.z = targetOrigin.z;
					m_jump.horizontalSpeed = jump.horizontalSpeed;
					m_jumpSearchTime = gpGlobals->time + 1.0f;
					const float approach = GetDistance2D(foot,
						Vector(jump.takeoff.x, jump.takeoff.y, foot.z));
					m_jump.deadline = gpGlobals->time + 5.0f +
						2.0f * (approach + jump.horizontalSpeed * jump.flightTime) /
							(pev->maxspeed > 50.0f ? pev->maxspeed : 50.0f);
				}
				else
				{
					m_jumpDiagnosticState = jumpRouteFound ? NPC_JUMP_DIAG_COMMIT_BLOCKED :
						(m_jumpDiagnostics.totalLinks == 0 ? NPC_JUMP_DIAG_NO_LINKS : NPC_JUMP_DIAG_NO_ROUTE);
					m_jumpSearchTime = gpGlobals->time + 1.0f;
				}
			}
		}
	}

	if (m_navPathCount == 0)
		return false;

	while (m_navPathIndex < m_navPathCount - 1)
	{
		const swnav::PathPoint &current = m_navPath[m_navPathIndex];
		if ((current.drop && m_drop.active) || (current.jump && m_jump.active))
			break;

		if (m_jump.active && m_navPathIndex + 1 < m_navPathCount &&
			m_navPath[m_navPathIndex + 1].jump &&
			(!(pev->flags & FL_ONGROUND) || fabsf(foot.z - current.pos.z) > 8.0f))
			break;

		if (GetDistance2D(foot,
			Vector(current.pos.x, current.pos.y, foot.z)) >= 10.0f)
			break;
		m_navPathIndex++;
	}

	const swnav::PathPoint &next = m_navPath[m_navPathIndex];
	if (m_drop.active && next.drop)
		m_drop.leaving = true;

	Vector destination(next.pos.x, next.pos.y, next.pos.z + 36.0f);
	float navigationSpeed = pev->maxspeed;
	if (m_jump.active && next.jump)
	{
		if (!m_jump.launched)
		{
			destination = Vector(m_jump.takeoff.x, m_jump.takeoff.y, m_jump.takeoff.z + 36.0f);
			const bool atTakeoff = (pev->flags & FL_ONGROUND) &&
				fabsf(foot.z - m_jump.takeoff.z) <= 8.0f &&
				GetDistance2D(foot, Vector(m_jump.takeoff.x, m_jump.takeoff.y, foot.z)) < 12.0f;
			std::vector<Blocker> blockers;
			if (atTakeoff && !m_jump.walk && !PlanLandingPush(m_iEntity, Vector(m_jump.landing.x, m_jump.landing.y,
				m_jump.landing.z - pev->mins.z), blockers))
			{
				// No safe room: walk another way, or wait here and look again.
				m_jump.active = false;
				m_jumpDiagnosticState = NPC_JUMP_DIAG_COMMIT_BLOCKED;
				m_jumpSearchTime = gpGlobals->time + 4.0f;
				m_navPathTime = -1.0f;
				m_destOrigin = pev->origin;
				m_moveSpeed = 0.0f;
				return true;
			}
			if (atTakeoff)
			{
				m_jump.launched = true;
				m_jumpDiagnosticState = m_jump.walk ? NPC_JUMP_DIAG_WALKING : NPC_JUMP_DIAG_LAUNCHED;
				if (!m_jump.walk)
				{
					StartPlayerPushes(blockers);
					m_worldClipVerticalVelocity = NavMeshJumpVelocity();
					pev->flags &= ~FL_ONGROUND;
					pev->groundentity = null;
				}
			}
		}
		if (m_jump.launched)
		{
			destination = Vector(m_jump.landing.x, m_jump.landing.y, m_jump.landing.z + 36.0f);
			if (!m_jump.walk)
			{
				navigationSpeed = m_jump.horizontalSpeed;
				m_npcAS |= ASC_JUMP;
			}
		}
	}

	if (!m_navMeshMove)
	{
		DeleteSearchNodes();
		m_navMeshMove = true;
		m_directMove = false;
	}

	m_jumpAction = false;
	m_crouchAction = next.crouch || m_navPath[m_navPathIndex - 1].crouch;
	if (m_jump.active && next.jump)
		m_crouchAction = false;

	const bool arrived = !m_drop.active && !m_jump.active &&
		m_navPathIndex == m_navPathCount - 1 &&
		GetDistance2D(pev->origin, destination) < 12.0f;
	m_destOrigin = arrived ? pev->origin : destination;
	m_lookAt = arrived ? targetOrigin : destination;
	m_moveSpeed = arrived ? 0.0f : navigationSpeed;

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

	if (m_drop.active)
	{
		if (!(pev->flags & FL_ONGROUND))
			return; // Never discard the route mid-fall.
		m_drop.active = false;
		m_dropSearchTime = gpGlobals->time + 5.0f;
	}
	if (m_jump.active)
	{
		if (m_jump.launched)
			return; // A committed jump must finish before stuck recovery can reset it.
		m_jump.active = false;
		m_jumpSearchTime = gpGlobals->time + 5.0f;
	}

	// BSP walls are resolved with step-up and axis sliding. If fully blocked,
	// stuck recovery invalidates the current route and replans; walls are not gaps.
	m_navPathTime = -1.0f;
	m_navPathCount = 0;
	m_navMeshMove = false;
	if (m_directMove)
	{
		m_directClear = false;
		m_directBlockedUntil = gpGlobals->time + 2.0f;
		m_directCheckTime = m_directBlockedUntil;
	}
	m_directMove = false;
}

bool NPC::CheckEntityStuck(Vector checkOrigin, bool tryUnstuck)
{
	if (!NPCOverlapsSolidEntity(m_iEntity, checkOrigin))
		return false;

	if (tryUnstuck)
	{
		Vector tryOrigin = nullvec;
		for (int x = -5; x <= 5; x++)
		{
			for (int y = -5; y <= 5; y++)
			{
				for (int z = -5; z <= 5; z++)
				{
					tryOrigin.x = pev->origin.x - pev->mins.x * x;
					tryOrigin.y = pev->origin.y - pev->mins.y * y;
					tryOrigin.z = pev->origin.z - pev->mins.z * z;
					if (!NPCOverlapsSolidEntity(m_iEntity, tryOrigin))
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
	// Navigation state is owned directly by the navmesh path buffer.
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

static void SendNPCDebugPanel(int channel, float y, const char *text)
{
	MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, SVC_TEMPENTITY, null, g_hostEntity);
	WRITE_BYTE(TE_TEXTMESSAGE);
	WRITE_BYTE(channel);
	WRITE_SHORT(FixedSigned16(-1, 1 << 13));
	WRITE_SHORT(FixedSigned16(y, 1 << 13));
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
	WRITE_STRING(text);
	MESSAGE_END();
}

void NPC::DebugModeMsg(void)
{
	if (!IsValidPlayer(g_hostEntity))
		return;

	const char *taskName = (m_task & TASK_ENEMY) ? "ENEMY" :
		((m_task & TASK_MOVETOTARGET) ? "MOVE TARGET" : "IDLE");
	const char *movement = m_directMove ? "DIRECT" : (m_navMeshMove ? "NAVMESH" : "STOPPED");
	const char *enemyName = !FNullEnt(m_enemy) ? GetEntityName(m_enemy) : "none";
	const Vector velocity(pev->velocity.x, pev->velocity.y, m_worldClipVerticalVelocity);
	const Vector mins = pev->mins;
	const Vector maxs = pev->maxs;
	const Vector nextPoint = (m_navPathCount > 0 && m_navPathIndex < m_navPathCount) ?
		Vector(m_navPath[m_navPathIndex].pos.x, m_navPath[m_navPathIndex].pos.y, m_navPath[m_navPathIndex].pos.z) : nullvec;
	const Vector enemyOrigin = !FNullEnt(m_enemy) ? GetEntityOrigin(m_enemy) : nullvec;
	const float targetDistance = !FNullEnt(m_enemy) ? GetDistance(pev->origin, enemyOrigin) : -1.0f;
	const float waypointDistance = (m_navPathCount > 0 && m_navPathIndex < m_navPathCount) ?
		GetDistance2D(GetBottomOrigin(m_iEntity), nextPoint) : -1.0f;

	char panel[4][256];
	_snprintf(panel[0], sizeof(panel[0]) - 1,
		"NPC DEBUG | %s #%d | %d/%d | %s\nTask: %s | Move: %s | Class: %d | Team: %d",
		GetEntityName(m_iEntity), ENTINDEX(m_iEntity), g_npcManager->g_SwNPCNum, MAX_NPC,
		IsAlive(m_iEntity) ? "ALIVE" : "DEAD", taskName, movement, m_npcClass, m_npcTeam);
	_snprintf(panel[1], sizeof(panel[1]) - 1,
		"HP: %.1f/%.1f | Speed cap: %.1f | Move: %.1f\nPos: %.0f %.0f %.0f | Vel: %.1f %.1f %.1f",
		pev->health, pev->max_health, pev->maxspeed, m_moveSpeed,
		pev->origin.x, pev->origin.y, pev->origin.z, velocity.x, velocity.y, velocity.z);
	_snprintf(panel[2], sizeof(panel[2]) - 1,
		"Bounds: min %.0f %.0f %.0f | max %.0f %.0f %.0f\nGround: %s | Duck: %s | Enemy: %s #%d | Dist: %.1f",
		mins.x, mins.y, mins.z, maxs.x, maxs.y, maxs.z,
		IsOnFloor(m_iEntity) ? "yes" : "no", (pev->flags & FL_DUCKING) ? "yes" : "no",
		enemyName, !FNullEnt(m_enemy) ? ENTINDEX(m_enemy) : 0, targetDistance);
	const char *jumpState = "idle";
	switch (m_jumpDiagnosticState)
	{
	case NPC_JUMP_DIAG_NO_LINKS: jumpState = "no links"; break;
	case NPC_JUMP_DIAG_NO_ROUTE: jumpState = "route rejected"; break;
	case NPC_JUMP_DIAG_WALK_ROUTE: jumpState = "walk route"; break;
	case NPC_JUMP_DIAG_ROUTE_READY: jumpState = "jump planned"; break;
	case NPC_JUMP_DIAG_COMMIT_BLOCKED: jumpState = "commit blocked"; break;
	case NPC_JUMP_DIAG_LAUNCHED: jumpState = "jump launched"; break;
	case NPC_JUMP_DIAG_WALKING: jumpState = "walking gap"; break;
	case NPC_JUMP_DIAG_LANDED: jumpState = "landed"; break;
	case NPC_JUMP_DIAG_CANCELLED: jumpState = "cancelled"; break;
	default: break;
	}
	_snprintf(panel[3], sizeof(panel[3]) - 1,
		"Enemy vis: %s | Pos: %.0f %.0f %.0f | Memory: %.0f %.0f %.0f\nNav: %s %d polys | Path %d/%d | Jump %s L%d W%d S%d A%d D%d R%.0f",
		!FNullEnt(m_enemy) && IsEnemyViewable(m_enemy) ? "yes" : "no",
		enemyOrigin.x, enemyOrigin.y, enemyOrigin.z,
		m_lastEnemyOrigin.x, m_lastEnemyOrigin.y, m_lastEnemyOrigin.z,
		g_navMesh.IsLoaded() ? "ready" : "missing", g_navMesh.PolyCount(),
		m_navPathIndex, m_navPathCount, jumpState, m_jumpDiagnostics.totalLinks,
		m_jumpDiagnostics.walkableLinks, m_jumpDiagnostics.speedRejected,
		m_jumpDiagnostics.approachRejected, m_jumpDiagnostics.landingRejected,
		m_jumpDiagnostics.highestRequiredSpeed);

	for (int i = 0; i < 4; i++)
	{
		panel[i][sizeof(panel[i]) - 1] = 0;
		SendNPCDebugPanel(i, 0.02f + i * 0.105f, panel[i]);
	}

	if (!FNullEnt(m_enemy))
		DrawLine(g_hostEntity, pev->origin, enemyOrigin, Color(255, 0, 0, 200), 10, 0, 5, 1, LINE_SIMPLE);
	if (!FNullEnt(m_moveTargetEntity))
		DrawLine(g_hostEntity, pev->origin, GetEntityOrigin(m_moveTargetEntity), Color(0, 255, 0, 200), 10, 0, 5, 1, LINE_SIMPLE);
	DebugDrawPath();
}

// The remaining route: walking in blue, the drop in orange, with a sprite on
// the ledge the NPC will walk off.
void NPC::DebugDrawPath(void)
{
	// Temp entities are unreliable messages; don't flood the client each think.
	if (m_debugDrawTime > gpGlobals->time || m_navPathCount <= 0 ||
		m_navPathIndex >= m_navPathCount)
		return;
	m_debugDrawTime = gpGlobals->time + 0.1f;

	const Color walk(0, 180, 255, 220), fall(255, 140, 0, 255);
	const Vector lift(0.0f, 0.0f, 4.0f);
	Vector from = GetBottomOrigin(m_iEntity) + lift;
	for (int i = m_navPathIndex; i < m_navPathCount; i++)
	{
		const Vector to = Vector(m_navPath[i].pos.x, m_navPath[i].pos.y, m_navPath[i].pos.z) + lift;
		if (m_navPath[i].drop && m_drop.active)
		{
			const Vector edge = Vector(m_drop.edge.x, m_drop.edge.y, m_drop.edge.z) + lift;
			if (!(m_drop.leaving && i == m_navPathIndex))
				DrawLine(g_hostEntity, from, edge, walk, 8, 0, 0, 2, LINE_SIMPLE);
			DrawLine(g_hostEntity, edge, to, fall, 12, 0, 0, 2, LINE_SIMPLE);
			DrawSprite(g_hostEntity, edge + lift, g_modelIndexDropMarker, 5, 255);
		}
		else if (m_navPath[i].jump && m_jump.active)
		{
			const Vector takeoff(m_jump.takeoff.x, m_jump.takeoff.y, m_jump.takeoff.z + 4.0f);
			DrawLine(g_hostEntity, from, takeoff, walk, 8, 0, 0, 2, LINE_SIMPLE);
			DrawLine(g_hostEntity, takeoff, to, Color(66, 245, 158, 255), 12, 0, 0, 2, LINE_SIMPLE);
		}
		else
			DrawLine(g_hostEntity, from, to, walk, 8, 0, 0, 2, LINE_SIMPLE);
		from = to;
	}
}

// Runs before the engine moves a player, so the velocity goes through normal
// player movement and collision.
void PlayerPushThink(edict_t *player)
{
	const int index = ENTINDEX(player);
	if (index < 1 || index > 32) return;
	PlayerPush &push = s_playerPush[index];
	// The second test drops pushes left over from an earlier map.
	if (push.active && (!IsAlive(player) || push.until - gpGlobals->time > 1.0f))
		push.active = false;
	if (!IsAlive(player)) return;

	const bool enabled = CVAR_GET_FLOAT("npc_navmesh_jump_push_enabled") >= 0.5f &&
		CVAR_GET_FLOAT("npc_navmesh_jump_push_players") >= 0.5f;
	const float strength = fmaxf(0.0f, fminf(1000.0f, CVAR_GET_FLOAT("npc_navmesh_jump_push_strength")));
	const swpush::Box body = BodyBox(player);
	const float foot = player->v.origin.z + player->v.mins.z;
	float vx = player->v.velocity.x, vy = player->v.velocity.y;
	bool changed = false;

	for (int i = 0; enabled && strength >= 1.0f && i < 16; i++)
	{
		const Zone &zone = s_zones[i];
		if (!ZoneLive(zone) || fabsf(foot - zone.footZ) >= 72.0f) continue;
		if (!swpush::Overlaps(zone.box, body, 0.0f))
		{
			changed = swpush::Block(zone.box, body, vx, vy) || changed;
			continue;
		}
		// Inside: aim again from where the player is now.
		if (!push.active || !swpush::SpotStillGood(zone.box, body, push.spot))
		{
			std::vector<swpush::Spot> spots;
			SafeSpots(player, zone.box, zone.footZ, null, std::vector<Blocker>(), spots);
			push.active = !spots.empty();
			if (!push.active) continue;
			push.spot = spots[0];
			push.strength = strength;
		}
		push.until = gpGlobals->time + 0.8f;
	}

	if (push.active)
	{
		const swpush::Spot at = { body.x, body.y };
		if (gpGlobals->time > push.until || swpush::Steer(at, push.spot, push.strength, vx, vy))
		{
			push.active = false;
			vx = vy = 0.0f;
		}
		changed = true;
	}

	if (changed)
	{
		player->v.velocity.x = vx;
		player->v.velocity.y = vy;
	}
}
